#define NOMINMAX
#include "GameScene.h"
#include "3d/AxisIndicator.h"
#include "EffectParticleSystem.h"
#include "Matrix4x4.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#ifdef _DEBUG
#include <imgui.h>
#endif
#include <string>
using namespace KamataEngine;

namespace {
// EaseOutCubic（上から下へ滑らかに減速して着地するイージング）
float EaseOutCubic(float t) {
	float inv = 1.0f - t;
	return 1.0f - inv * inv * inv;
}

// カメラ基底ベクトル（frameRight, frameUp, frameForward）と位置・スケールからワールド行列を構築
Matrix4x4 MakeBillboardWorldMatrix(const Vector3& frameRight, const Vector3& frameUp, const Vector3& frameForward, const Vector3& pos, const Vector3& scale, bool flipHorizontal = false) {
	const float dirX = flipHorizontal ? -1.0f : 1.0f;
	const float dirZ = flipHorizontal ? -1.0f : 1.0f;

	Matrix4x4 world{};
	world.m[0][0] = frameRight.x * scale.x * dirX;
	world.m[0][1] = frameRight.y * scale.x * dirX;
	world.m[0][2] = frameRight.z * scale.x * dirX;
	world.m[0][3] = 0.0f;

	world.m[1][0] = frameUp.x * scale.y;
	world.m[1][1] = frameUp.y * scale.y;
	world.m[1][2] = frameUp.z * scale.y;
	world.m[1][3] = 0.0f;

	world.m[2][0] = frameForward.x * scale.z * dirZ;
	world.m[2][1] = frameForward.y * scale.z * dirZ;
	world.m[2][2] = frameForward.z * scale.z * dirZ;
	world.m[2][3] = 0.0f;

	world.m[3][0] = pos.x;
	world.m[3][1] = pos.y;
	world.m[3][2] = pos.z;
	world.m[3][3] = 1.0f;
	return world;
}
} // namespace

GameScene::~GameScene() {
	// ★ 最初にBGMを安全に停止する
	if (audio_ && gamePlayBgmVoiceHandle_ != UINT32_MAX) {
		audio_->StopWave(gamePlayBgmVoiceHandle_);
		gamePlayBgmVoiceHandle_ = UINT32_MAX;
	}

	// ★ player_ を先に解放してから model_ を解放する
	delete player_;
	delete model_;
	delete debugCamera_;

	for (Enemy* enemy : enemies_) {
		delete enemy;
	}
	delete enemyModel_;

	delete enemyBulletModel_;

	// ★ 衝突マネージャの解放を忘れずに実行
	delete collisionManager_;

	// 天球の解放
	delete skydome_;
	delete modelSkydome_;

	// デストラクタ
	delete cameraController_;

	delete effectParticles_; // ★ 追加
	delete rain_;
	delete background_;
	delete stage_;
	delete lighting_;
	delete modelParticle_;
	delete modelFrame_;
	delete modelFontCamera_;      // ★ 追加
	delete modelFontExplanation_; // ★ 追加
	delete modelArrow_;           // ★ 追加
	delete modelFontA_;
	delete modelFontD_;
	delete modelFontTab_; // ★ 追加
	delete settingsBarModel_;
	delete modelStar_;
	delete modelMoon_;

	PlayerBullet::StaticFinalize();
	EnemyBullet::StaticFinalize();

	for (Model* model : modelGalaxy_) {
		delete model;
	}
}

void GameScene::Initialize() {
	input_ = Input::GetInstance();
	camera_.Initialize();

	// 最初の通常の視角を上から見下ろす角度（X軸90度回転 = 1.57079f。+Z が画面の上）に設定
	camera_.rotation_ = {1.5707963f, 0.0f, 0.0f};
	// 上から見下ろしたときに見えやすいよう初期位置の高さ(Y)を調整
	camera_.translation_ = {0.0f, 30.0f, 0.0f};

	debugCamera_ = new KamataEngine::DebugCamera(WinApp::kWindowWidth, WinApp::kWindowHeight);

	AxisIndicator::GetInstance()->SetVisible(false);
	AxisIndicator::GetInstance()->SetTargetCamera(&camera_);

	playerTex_ = TextureManager::Load("uvChecker.png");
	model_ = Model::Create();

	player_ = new Player();
	player_->Initialize(model_, playerTex_);

	enemyTextureHandle_ = TextureManager::Load("cube.jpg");
	bomberTextureHandle_ = TextureManager::Load("white1x1.png");
	slowShooterTextureHandle_ = TextureManager::Load("uvChecker.png");
	enemyModel_ = Model::CreateFromOBJ("star1");
	enemyBulletModel_ = Model::Create();

	srand(static_cast<unsigned>(time(nullptr))); // スポーン角度用

	// ★ 衝突マネージャの生成
	collisionManager_ = new CollisionManager();

	// 3Dモデルの生成
	modelSkydome_ = Model::CreateFromOBJ("skydome", true);
	// 天球の生成と初期化
	skydome_ = new Skydome();
	skydome_->Initialize(modelSkydome_, &camera_);

	// レールカメラの生成と初期化
	cameraController_ = new CameraController();
	cameraController_->Initialize();
	cameraController_->SetTarget(player_);
	cameraController_->Reset();

	// ライティング（夜）。天球以外の全モデルに適用
	lighting_ = new LightingManager();
	lighting_->Initialize();
	lighting_->Apply(model_);
	lighting_->Apply(enemyModel_);
	lighting_->Apply(enemyBulletModel_);
	player_->SetLightGroup(lighting_->GetLightGroup());

	// ★ cgltf スキンアニメーションモデルの初期化
	animModel_ = std::make_unique<AnimatedModel>();
	animModelTransform_.Initialize();
	animModelTransform_.translation_ = {0.0f, 0.0f, 0.0f};
	animModelTransform_.scale_ = {1.0f, 1.0f, 1.0f};
	animModelTransform_.TransferMatrix();

	const std::string kAnimModelPath = "Resources/player/player.glb";
	isAnimModelReady_ = animModel_->LoadFromFile(kAnimModelPath);
	if (isAnimModelReady_) {
		animModel_->SetLightGroup(lighting_->GetLightGroup());
		if (animModel_->GetAnimationCount() > 0) {
			animModel_->PlayByIndex(0, true, true);
		}
	}

	// ステージ（galaxy1〜3）。隙間を空けて並べ、ステージだけがZ軸（前後）へ移動する
	for (int i = 0; i < 3; ++i) {
		modelGalaxy_[i] = Model::CreateFromOBJ("galaxy" + std::to_string(i + 1));
		lighting_->ApplyToStage(modelGalaxy_[i]);
	}
	stage_ = new StageManager();
	stage_->Initialize({modelGalaxy_[0], modelGalaxy_[1], modelGalaxy_[2]});
	player_->SetStage(stage_);

	// ★ プレイヤーに自動ロックオン用の敵リストを設定
	player_->SetEnemies(&enemies_);

	// 背景（板4枚の箱＋銀河1〜3＋星＋月）＋設定看板（PictureFrame）
	modelFrame_ = Model::CreateFromOBJ("PictureFrame");
	modelStar_ = Model::CreateFromOBJ("star2");
	modelMoon_ = Model::CreateFromOBJ("moon");
	lighting_->Apply(modelFrame_);
	lighting_->Apply(modelStar_);
	lighting_->Apply(modelMoon_);
	background_ = new BackgroundBox();
	background_->Initialize(modelFrame_, modelStar_, modelMoon_, {modelGalaxy_[0], modelGalaxy_[1], modelGalaxy_[2]});

	// ★ 設定画面用見出しフォント（FontCamera.obj）、操作説明フォント（FontExplanation.obj）、左右矢印（Arrow.obj）、A/Dフォントの読み込み
	modelFontCamera_ = Model::CreateFromOBJ("FontCamera");
	modelFontExplanation_ = Model::CreateFromOBJ("FontExplanation");
	modelArrow_ = Model::CreateFromOBJ("Arrow");
	modelFontA_ = Model::CreateFromOBJ("A"); // ★ 追加
	modelFontD_ = Model::CreateFromOBJ("D"); // ★ 追加
	modelFontTab_ = Model::CreateFromOBJ("FontTAB");
	if (modelFontTab_) {
		lighting_->Apply(modelFontTab_);
	}
	fontTabTransform_.Initialize();
	if (modelFontCamera_) {
		lighting_->Apply(modelFontCamera_);
	}
	if (modelFontExplanation_) {
		lighting_->Apply(modelFontExplanation_);
	}
	if (modelArrow_) {
		lighting_->Apply(modelArrow_);
	}
	if (modelFontA_) { // ★ 追加
		lighting_->Apply(modelFontA_);
	}
	if (modelFontD_) { // ★ 追加
		lighting_->Apply(modelFontD_);
	}

	// ★ 設定看板・見出し・操作説明・矢印・A/Dフォント用のワールド変換を初期化
	settingsSignboardTransform_.Initialize();
	fontCameraTransform_.Initialize();
	fontExplanationTransform_.Initialize();
	arrowTransforms_[0].Initialize();
	arrowTransforms_[1].Initialize();
	fontATransform_.Initialize();
	fontDTransform_.Initialize();

	// ★ 追加: Tab設定画面用の上中下3つの長方形バーを初期化
	settingsBarTexture_ = TextureManager::Load("white1x1.png");
	settingsBarModel_ = Model::Create();
	lighting_->Apply(settingsBarModel_); // ★ 追加
	for (int i = 0; i < 3; ++i) {
		settingsBarTransforms_[i].Initialize();
		settingsBarColors_[i] = std::make_unique<ObjectColor>();
		settingsBarColors_[i]->Initialize();
		settingsBarColors_[i]->SetColor({1.0f, 0.72f, 0.40f, 1.0f}); // 薄いオレンジ色
	}
	selectedBarIndex_ = 0;

	// ★ 追加: 右上HP表示用の正方形5個を初期化
	hpSquareColor_ = std::make_unique<ObjectColor>();
	hpSquareColor_->Initialize();
	hpSquareColor_->SetColor({1.0f, 1.0f, 1.0f, 1.0f}); // 白色
	for (int i = 0; i < Player::kMaxHp; ++i) {
		hpSquareTransforms_[i].Initialize();
	}

	// ★ 1. まずパーティクル用モデルを読み込む
	modelParticle_ = Model::CreateFromOBJ("particle");

	// ★ 2. GPUパーティクル（雨）の初期化
	rain_ = new ParticleSystem();
	rain_->Initialize(modelParticle_);

	// ★ 3. 外部シェーダ＋Resources/particleを使ったエフェクトパーティクルの初期化（stage_・player_生成後に行う）
	effectParticles_ = new EffectParticleSystem();
	effectParticles_->Initialize(modelParticle_);
	stage_->SetEffectParticleSystem(effectParticles_);
	player_->SetEffectParticleSystem(effectParticles_);

	wasPlayerOnGround_ = false;
	isSettingsOpen_ = false;
	settingsEaseT_ = 0.0f;
	settingsPage_ = 0;

	audio_ = Audio::GetInstance();
	if (audio_) {
		gamePlayBgmHandle_ = audio_->LoadWave("Sound/GamePlayBGM.mp3");
		if (gamePlayBgmHandle_ != UINT32_MAX) {
			gamePlayBgmVoiceHandle_ = audio_->PlayWave(gamePlayBgmHandle_, true, 0.45f);
		}
	}
}

void GameScene::UpdateFontTabHud() {
	if (!modelFontTab_) {
		return;
	}

	const Matrix4x4& v = camera_.matView;
	const Vector3 right = {v.m[0][0], v.m[1][0], v.m[2][0]};
	const Vector3 up = {v.m[0][1], v.m[1][1], v.m[2][1]};
	const Vector3 forward = {v.m[0][2], v.m[1][2], v.m[2][2]};

	// ビュー行列からカメラのワールド座標を復元
	const Vector3 camPos = {
	    -(v.m[3][0] * right.x + v.m[3][1] * up.x + v.m[3][2] * forward.x), -(v.m[3][0] * right.y + v.m[3][1] * up.y + v.m[3][2] * forward.y),
	    -(v.m[3][0] * right.z + v.m[3][1] * up.z + v.m[3][2] * forward.z)};

	// フォントの正面がカメラ側を向く基底ベクトル
	const Vector3 frameRight = {-right.x, -right.y, -right.z};
	const Vector3 frameUp = up;
	const Vector3 frameForward = {-forward.x, -forward.y, -forward.z};

	// カメラ前方 fontTabDistance_ の平面上で左上へオフセット配置
	const Vector3 hudPos = {
	    camPos.x + forward.x * fontTabDistance_ + right.x * fontTabOffsetX_ + up.x * fontTabOffsetY_, camPos.y + forward.y * fontTabDistance_ + right.y * fontTabOffsetX_ + up.y * fontTabOffsetY_,
	    camPos.z + forward.z * fontTabDistance_ + right.z * fontTabOffsetX_ + up.z * fontTabOffsetY_};

	fontTabTransform_.scale_ = {fontTabScale_, fontTabScale_, fontTabScale_};
	fontTabTransform_.translation_ = hudPos;
	fontTabTransform_.matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, hudPos, fontTabTransform_.scale_);
	fontTabTransform_.TransferMatrix();
}

void GameScene::UpdateSettingsSignboard() {
	// 現在のビュー行列からカメラの右・上・前ベクトルとワールド座標を取り出し、カメラ正面に看板を配置する
	const Matrix4x4& v = camera_.matView;
	const Vector3 right = {v.m[0][0], v.m[1][0], v.m[2][0]};
	const Vector3 up = {v.m[0][1], v.m[1][1], v.m[2][1]};
	const Vector3 forward = {v.m[0][2], v.m[1][2], v.m[2][2]};

	// ビュー行列の平行移動成分からカメラのワールド座標を復元
	const Vector3 camPos = {
	    -(v.m[3][0] * right.x + v.m[3][1] * up.x + v.m[3][2] * forward.x), -(v.m[3][0] * right.y + v.m[3][1] * up.y + v.m[3][2] * forward.y),
	    -(v.m[3][0] * right.z + v.m[3][1] * up.z + v.m[3][2] * forward.z)};

	// PictureFrame のローカル正面(+Z)がカメラ側(-forward)を向くように基底ベクトルを構成
	const Vector3 frameRight = {-right.x, -right.y, -right.z};
	const Vector3 frameUp = up;
	const Vector3 frameForward = {-forward.x, -forward.y, -forward.z};

	// ★ 上から下へのイージングオフセット（easeT=0 で上空 +settingsDropHeight_、easeT=1 で 0.0f）
	const float eased = EaseOutCubic(settingsEaseT_);
	const float dropOffsetY = settingsDropHeight_ * (1.0f - eased);
	const float currentBaseY = signboardOffsetY_ + dropOffsetY;

	// 1. 設定看板（PictureFrame）
	const Vector3 pos = {
	    camPos.x + forward.x * signboardDistance_ + up.x * currentBaseY, camPos.y + forward.y * signboardDistance_ + up.y * currentBaseY,
	    camPos.z + forward.z * signboardDistance_ + up.z * currentBaseY};

	settingsSignboardTransform_.scale_ = {signboardScale_, signboardScale_, signboardScale_};
	settingsSignboardTransform_.translation_ = pos;
	settingsSignboardTransform_.matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, pos, settingsSignboardTransform_.scale_);
	settingsSignboardTransform_.TransferMatrix();

	// 2. 解説見出しフォント（FontCamera.obj）を看板上部（barDistance_ 平面）に配置
	const float fontY = currentBaseY + fontCameraOffsetY_;
	const Vector3 fontPos = {camPos.x + forward.x * barDistance_ + up.x * fontY, camPos.y + forward.y * barDistance_ + up.y * fontY, camPos.z + forward.z * barDistance_ + up.z * fontY};
	fontCameraTransform_.scale_ = {fontCameraScale_, fontCameraScale_, fontCameraScale_};
	fontCameraTransform_.translation_ = fontPos;
	fontCameraTransform_.matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, fontPos, fontCameraTransform_.scale_);
	fontCameraTransform_.TransferMatrix();

	// 2-2. 操作説明フォント（FontExplanation.obj）を看板中央〜やや上部（barDistance_ 平面）に配置
	const float explanationY = currentBaseY + fontExplanationOffsetY_;
	const Vector3 explanationPos = {
	    camPos.x + forward.x * barDistance_ + up.x * explanationY, camPos.y + forward.y * barDistance_ + up.y * explanationY, camPos.z + forward.z * barDistance_ + up.z * explanationY};
	fontExplanationTransform_.scale_ = {fontExplanationScale_, fontExplanationScale_, fontExplanationScale_};
	fontExplanationTransform_.translation_ = explanationPos;
	fontExplanationTransform_.matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, explanationPos, fontExplanationTransform_.scale_);
	fontExplanationTransform_.TransferMatrix();

	// 3. 左右切り替え矢印（Arrow.obj）を設定画面の下部左右両端に2個配置
	const float arrowY = currentBaseY + arrowOffsetY_;
	for (int side = 0; side < 2; ++side) {
		// side == 0: 左端 (-arrowOffsetX_), side == 1: 右端 (+arrowOffsetX_)
		const float sideSign = (side == 0) ? -1.0f : 1.0f;
		const Vector3 arrowPos = {
		    camPos.x + forward.x * barDistance_ + up.x * arrowY + frameRight.x * (arrowOffsetX_ * sideSign),
		    camPos.y + forward.y * barDistance_ + up.y * arrowY + frameRight.y * (arrowOffsetX_ * sideSign),
		    camPos.z + forward.z * barDistance_ + up.z * arrowY + frameRight.z * (arrowOffsetX_ * sideSign)};

		arrowTransforms_[side].scale_ = {arrowScale_, arrowScale_, arrowScale_};
		arrowTransforms_[side].translation_ = arrowPos;
		// 右矢印(side==1)をベース向きとし、左矢印(side==0)は水平反転させる
		const bool flipLeft = (side == 0);
		arrowTransforms_[side].matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, arrowPos, arrowTransforms_[side].scale_, flipLeft);
		arrowTransforms_[side].TransferMatrix();
	}

	// 4. 上・中・下の3つの長方形バーをカメラ正面に配置（横幅は各カメラ視角の距離値に連動）
	for (int i = 0; i < 3; ++i) {
		float scaleVal = cameraController_ ? cameraController_->GetModeDistanceScale(i) : 1.0f;
		// 0.25 ～ 3.0 の値を 0.15 ～ 1.0 のバー長比率へ変換
		float ratio = 0.15f + 0.85f * ((scaleVal - 0.25f) / (3.0f - 0.25f));
		float currentWidth = barWidth_ * ratio;

		// 左端を基準に右へ伸びるようにX方向位置を補正
		float alignOffsetX = (barWidth_ - currentWidth) * 0.5f;

		// i = 0: 上 (+barSpacing_), i = 1: 中 (0.0f), i = 2: 下 (-barSpacing_)
		const float offsetY = currentBaseY + (1 - i) * barSpacing_;
		const Vector3 barPos = {
		    camPos.x + forward.x * barDistance_ + up.x * offsetY + frameRight.x * alignOffsetX,
		    camPos.y + forward.y * barDistance_ + up.y * offsetY + frameRight.y * alignOffsetX,
		    camPos.z + forward.z * barDistance_ + up.z * offsetY + frameRight.z * alignOffsetX,
		};

		settingsBarTransforms_[i].scale_ = {currentWidth, barHeight_, barDepth_};
		settingsBarTransforms_[i].translation_ = barPos;
		settingsBarTransforms_[i].matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, barPos, settingsBarTransforms_[i].scale_);
		settingsBarTransforms_[i].TransferMatrix();

		// ★ 選択されている長方形の左右両端に A / D モデルを配置（バーの長さ変更に追従）
		if (i == selectedBarIndex_) {
			// Model::Create() の半幅は 1.0 のため、ワールド上の半幅は currentWidth
			const float halfBarWidth = currentWidth;
			// A.obj / D.obj のローカル幅(約0.70)・高さ(約0.70)を考慮して位置を補正
			constexpr float kGlyphWidth = 0.70f;
			constexpr float kGlyphHeight = 0.70f;
			const float glyphCenterOffsetY = -0.5f * kGlyphHeight * keyFontScale_;

			// 左端（A）: バー左端(-halfBarWidth) から余白と文字幅分だけ左へ
			const float leftOffsetX = -halfBarWidth - keyFontMargin_ - (kGlyphWidth * keyFontScale_);
			const Vector3 posA = {
			    barPos.x + frameRight.x * leftOffsetX + up.x * glyphCenterOffsetY,
			    barPos.y + frameRight.y * leftOffsetX + up.y * glyphCenterOffsetY,
			    barPos.z + frameRight.z * leftOffsetX + up.z * glyphCenterOffsetY,
			};
			fontATransform_.scale_ = {keyFontScale_, keyFontScale_, keyFontScale_};
			fontATransform_.translation_ = posA;
			fontATransform_.matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, posA, fontATransform_.scale_);
			fontATransform_.TransferMatrix();

			// 右端（D）: バー右端(+halfBarWidth) から余白分だけ右へ
			const float rightOffsetX = halfBarWidth + keyFontMargin_;
			const Vector3 posD = {
			    barPos.x + frameRight.x * rightOffsetX + up.x * glyphCenterOffsetY,
			    barPos.y + frameRight.y * rightOffsetX + up.y * glyphCenterOffsetY,
			    barPos.z + frameRight.z * rightOffsetX + up.z * glyphCenterOffsetY,
			};
			fontDTransform_.scale_ = {keyFontScale_, keyFontScale_, keyFontScale_};
			fontDTransform_.translation_ = posD;
			fontDTransform_.matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, posD, fontDTransform_.scale_);
			fontDTransform_.TransferMatrix();
		}
	}
}

void GameScene::DrawSettingsWindow() {
#ifdef _DEBUG
	// 画面左上に常に押せる設定ボタンを表示
	ImGui::SetNextWindowPos(ImVec2(12.0f, 12.0f), ImGuiCond_Always);
	ImGui::SetNextWindowBgAlpha(0.75f);
	ImGui::Begin("##SettingsToggleBar", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
	if (ImGui::Button(isSettingsOpen_ ? "Close Settings [TAB]" : "Settings [TAB]")) {
		isSettingsOpen_ = !isSettingsOpen_;
		if (isSettingsOpen_) {
			settingsPage_ = 0;
		}
	}

	ImGui::SliderFloat("HP Offset X", &hpHudOffsetX_, 0.0f, 15.0f);
	ImGui::SliderFloat("HP Offset Y", &hpHudOffsetY_, 0.0f, 10.0f);
	ImGui::SliderFloat("HP Size", &hpHudSize_, 0.1f, 2.0f);
	ImGui::SliderFloat("HP Spacing", &hpHudSpacing_, 0.2f, 3.0f);

	ImGui::End();

	if (!isSettingsOpen_) {
		return;
	}

	// 設定看板（PictureFrame）の枠内に収まるよう画面中央に設定UIを配置
	const float panelW = 380.0f;
	const float panelH = 420.0f;
	ImGui::SetNextWindowPos(ImVec2((WinApp::kWindowWidth - panelW) * 0.5f, (WinApp::kWindowHeight - panelH) * 0.5f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(panelW, panelH), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowBgAlpha(0.65f);
	if (ImGui::Begin("Settings", &isSettingsOpen_)) {
		// ページ切り替えヘッダー（左右矢印キーでも切り替え可能）
		ImGui::Text("Page: %d / 2  [Left / Right Arrow]", settingsPage_ + 1);
		if (ImGui::Button("< Prev")) {
			settingsPage_ = (settingsPage_ + 1) % 2;
		}
		ImGui::SameLine();
		if (ImGui::Button("Next >")) {
			settingsPage_ = (settingsPage_ + 1) % 2;
		}
		ImGui::Separator();

		if (settingsPage_ == 0) {
			// 1ページ目: カメラの数値設定
			if (cameraController_) {
				cameraController_->DrawSettingsImGui();
			}
			ImGui::Separator();
			if (ImGui::CollapsingHeader("Signboard / Font / Arrow Layout")) {
				ImGui::SliderFloat("Signboard Scale", &signboardScale_, 0.1f, 1.5f);
				ImGui::SliderFloat("Signboard Distance", &signboardDistance_, 5.0f, 60.0f);
				ImGui::SliderFloat("Signboard Offset Y", &signboardOffsetY_, -20.0f, 20.0f);
				ImGui::SliderFloat("FontCamera Scale", &fontCameraScale_, 0.1f, 4.0f);
				ImGui::SliderFloat("FontCamera Offset Y", &fontCameraOffsetY_, -10.0f, 15.0f);
				ImGui::SliderFloat("Arrow Scale", &arrowScale_, 0.1f, 3.0f);
				ImGui::SliderFloat("Arrow Offset X", &arrowOffsetX_, 0.5f, 15.0f);
				ImGui::SliderFloat("Arrow Offset Y", &arrowOffsetY_, -15.0f, 5.0f);
				ImGui::SliderFloat("Bar Width", &barWidth_, 1.0f, 20.0f);
				ImGui::SliderFloat("Bar Height", &barHeight_, 0.1f, 3.0f);
				ImGui::SliderFloat("Bar Spacing", &barSpacing_, 0.5f, 8.0f);
				ImGui::SliderFloat("Bar Distance", &barDistance_, 5.0f, 60.0f);
			}
		} else {
			// 2ページ目: 操作説明画面
			ImGui::Text("=== Controls ===");
			ImGui::Spacing();
			ImGui::BulletText("WASD / Left Stick : Move");
			ImGui::BulletText("SPACE             : Jump");
			ImGui::BulletText("Left Click / Z    : Shoot");
			ImGui::BulletText("1 / 2 / 3         : Switch Camera View");
			ImGui::BulletText("TAB / ESC         : Open / Close Settings");
			ImGui::BulletText("Left / Right      : Switch Settings Page");
		}

		ImGui::Separator();
		if (ImGui::Button("Close Settings")) {
			isSettingsOpen_ = false;
		}
	}
	ImGui::End();
#endif
}

void GameScene::DrawAnimatedModelImGui() {
#ifdef _DEBUG
	if (!isAnimModelReady_ || !animModel_) {
		return;
	}

	ImGui::Begin("AnimatedModel (cgltf)");
	ImGui::DragFloat3("Position", &animModelTransform_.translation_.x, 0.1f);
	ImGui::DragFloat3("Rotation", &animModelTransform_.rotation_.x, 0.05f);
	ImGui::DragFloat3("Scale", &animModelTransform_.scale_.x, 0.05f);

	if (ImGui::SliderFloat("Speed", &animSpeed_, 0.0f, 3.0f)) {
		animModel_->SetPlaybackSpeed(animSpeed_);
	}
	ImGui::Checkbox("Loop", &isAnimLoop_);

	const size_t clipCount = animModel_->GetAnimationCount();
	ImGui::Text("Clips: %zu | Time: %.2f / %.2f%s", clipCount, animModel_->GetCurrentTime(), animModel_->GetDuration(), animModel_->IsFinished() ? " (Finished)" : "");

	for (size_t i = 0; i < clipCount; ++i) {
		const std::string label = std::to_string(i) + ": " + animModel_->GetAnimationName(i);
		if (ImGui::Button(label.c_str())) {
			selectedAnimClip_ = static_cast<int>(i);
			animModel_->PlayByIndex(i, isAnimLoop_, true);
		}
	}
	ImGui::End();
#endif
}

void GameScene::Update() {
	// TABキーまたはESCキーで設定画面を開閉
	if (input_->TriggerKey(DIK_TAB) || input_->TriggerKey(DIK_ESCAPE)) {
		isSettingsOpen_ = !isSettingsOpen_;
		if (isSettingsOpen_) {
			settingsPage_ = 0; // 開いた直後は1ページ目（カメラ数値設定）から開始
		}
	}

	// 設定画面の開閉イージング進行度の更新（約0.35秒で上から下へ降りる）
	constexpr float kEaseSpeed = 1.0f / 22.0f;
	if (isSettingsOpen_) {
		settingsEaseT_ = std::min(1.0f, settingsEaseT_ + kEaseSpeed);
	} else {
		settingsEaseT_ = std::max(0.0f, settingsEaseT_ - kEaseSpeed);
	}

	// 設定画面UIを描画
	DrawSettingsWindow();

#ifdef _DEBUG
	if (input_->TriggerKey(DIK_P)) {
		isDebugCameraActive_ = !isDebugCameraActive_;
	}

	// ★ ゲーム終了条件（仮：Enterキーでエンドシーンへ遷移）
	if (input_->TriggerKey(DIK_RETURN)) {
		isFinished_ = true;
	}

	if (background_) {
		background_->DrawImGui();
	}

	if (cameraController_) {
		cameraController_->DrawDebugImGui();
	}

	DrawAnimatedModelImGui();
#endif

	// 設定画面が開いている（または閉じるアニメーション中）間はゲーム進行を一時停止
	if (isSettingsOpen_ || settingsEaseT_ > 0.0f) {
		if (isSettingsOpen_) {
			// ★ 左右矢印キーのトリガーで設定画面のページ切り替え（0: カメラ数値設定, 1: 操作説明）
			if (input_->TriggerKey(DIK_LEFT)) {
				settingsPage_ = (settingsPage_ + 1) % 2;
			}
			if (input_->TriggerKey(DIK_RIGHT)) {
				settingsPage_ = (settingsPage_ + 1) % 2;
			}

			// ページ0（カメラの数値設定）のときのみ上下バー選択とカメラ距離調整を有効化
			if (settingsPage_ == 0) {
				// 上下矢印キーで操作するバー（0:TopDown, 1:ThirdPerson, 2:RightSide）を切り替え
				if (input_->TriggerKey(DIK_UP)) {
					selectedBarIndex_ = (selectedBarIndex_ + 2) % 3;
					cameraController_->SetMode(static_cast<CameraMode>(selectedBarIndex_));
				}
				if (input_->TriggerKey(DIK_DOWN)) {
					selectedBarIndex_ = (selectedBarIndex_ + 1) % 3;
					cameraController_->SetMode(static_cast<CameraMode>(selectedBarIndex_));
				}

				// A / D キー長押しで選択中カメラの距離倍率（0.25 ～ 3.0）を調整
				constexpr float kAdjustSpeed = 0.02f;
				float currentScale = cameraController_->GetModeDistanceScale(selectedBarIndex_);
				if (input_->PushKey(DIK_A)) {
					cameraController_->SetModeDistanceScale(selectedBarIndex_, currentScale - kAdjustSpeed);
				}
				if (input_->PushKey(DIK_D)) {
					cameraController_->SetModeDistanceScale(selectedBarIndex_, currentScale + kAdjustSpeed);
				}

				// 選択中のバーはやや鮮やかな薄いオレンジ、非選択は淡い薄いオレンジにする
				for (int i = 0; i < 3; ++i) {
					if (i == selectedBarIndex_) {
						settingsBarColors_[i]->SetColor({1.0f, 0.65f, 0.25f, 1.0f});
					} else {
						settingsBarColors_[i]->SetColor({1.0f, 0.82f, 0.58f, 1.0f});
					}
				}
			}
		}

		camera_.matView = cameraController_->GetCamera().matView;
		camera_.matProjection = cameraController_->GetCamera().matProjection;
		camera_.TransferMatrix();
		UpdateSettingsSignboard();
		UpdateFontTabHud();
		UpdateHpHud();

		// ★ HPが0になったらエンドシーンへ遷移
		if (player_->IsDead()) {
			isFinished_ = true;
		}

		return;
	}

	// レールカメラの更新
	cameraController_->Update(); // railCamera_->Update(); を置き換え

	// マウスホイールによる遠近変更処理（ホイールの回転量を反映）
	int32_t wheel = input_->GetWheel();
	if (wheel != 0) {
		// ホイールの回転方向に応じて距離を増減（感度は 0.01f で調整）
		camera_.translation_.y -= wheel * 0.01f; // 見下ろし視点時に近づくよう調整（高さ）
		camera_.translation_.z -= wheel * 0.01f; // 後ろ(-Z)側から近づく
	}

	if (isDebugCameraActive_) {
		// マウス左長押し中にデバッグカメラの更新処理（移動・回転等）を行う
		if (input_->IsPressMouse(0)) {
			debugCamera_->Update();
		}

		// Cキーを押すと視角が元の角度に直すようにしてほしい、そして元の角度を上から見下ろすようにしてほしい
		if (input_->TriggerKey(DIK_C)) {
			// 読み取り専用制約を回避するため、一度デバッグカメラのメモリを破棄して再生成
			delete debugCamera_;
			debugCamera_ = new KamataEngine::DebugCamera(WinApp::kWindowWidth, WinApp::kWindowHeight);

			// 再初期化後に一度強制更新をかけてビュー行列を作成する
			debugCamera_->Update();

			// Cキーを押した後のカメラの回転角を真上からの見下ろしに強制リセット
			camera_.rotation_ = {1.5707963f, 0.0f, 0.0f};
			camera_.translation_ = {0.0f, 30.0f, 0.0f};
			camera_.UpdateMatrix();
		} else {
			// Cキーが押されていない通常時はデバッグカメラの行列をそのまま適用
			camera_.matView = debugCamera_->GetCamera().matView;
			camera_.matProjection = debugCamera_->GetCamera().matProjection;
			camera_.TransferMatrix();
		}
	} else {
		// レールカメラで計算したビュー行列とプロジェクション行列をコピーする
		camera_.matView = cameraController_->GetCamera().matView;
		camera_.matProjection = cameraController_->GetCamera().matProjection;
		camera_.TransferMatrix();
	}

	// 天球の更新
	skydome_->SetPosition({0.0f, 0.0f, player_->GetWorldPosition().z}); // 前後(Z)だけ追従
	skydome_->Update();

	// ステージの生成とZ軸移動(先にやる：プレイヤーが足場を参照する)
	stage_->Update(player_->GetWorldPosition().z, player_->GetWorldPosition().y, player_->GetScrollSpeed());

	player_->Update();

	// ★ 1. プレイヤーが被弾または落下ダメージを受けた瞬間にカメラを揺らす
	if (player_->ConsumeDamagedTrigger()) {
		cameraController_->PlayDamageShake(0.9f, 18);
	}

	// ★ 2. HPが0になったら即終了せず、死亡カメラ演出を再生してからエンドシーンへ遷移
	if (player_->IsDead()) {
		cameraController_->PlayDeathZoom(75);
		if (cameraController_->IsDeathSequenceFinished()) {
			isFinished_ = true;
		}
	}

	// ★ cgltf スキンアニメーションモデルの更新
	if (isAnimModelReady_ && animModel_) {
		animModel_->Update(1.0f / 60.0f);

		// WorldTransform のワールド行列を計算して転送
		animModelTransform_.matWorld_ = MakeAffineMatrix(animModelTransform_.scale_, animModelTransform_.rotation_, animModelTransform_.translation_);

		animModelTransform_.TransferMatrix();
	}

	// ★ 追加: プレイヤーがジャンプ後にステージへ着地した瞬間を検知して上下揺れ＆裏面パーティクル発生
	bool isOnGround = player_->IsOnGround();
	if (isOnGround && !wasPlayerOnGround_) {
		stage_->TriggerLandingShake(player_->GetWorldPosition().z);
	}
	wasPlayerOnGround_ = isOnGround;

	lighting_->Update(player_->GetWorldPosition());
	background_->Update(player_->GetWorldPosition(), lighting_->GetLightGroup());
	lighting_->SetMoonLightPosition(background_->GetMoonCenterWorldPosition());

	// 撃破・離脱した敵を削除
	enemies_.remove_if([](Enemy* enemy) {
		if (enemy->IsDead()) {
			delete enemy;
			return true;
		}
		return false;
	});

	// 全方位スポーン: 自機を中心とした円周上のランダムな角度に出現
	if (--spawnTimer_ <= 0) {
		spawnTimer_ = kSpawnInterval;
		const float kSpawnRadius = 30.0f; // 画面外になる距離
		float angle = static_cast<float>(rand()) / RAND_MAX * 6.2831853f;
		Vector3 p = player_->GetWorldPosition();
		// 地面と平行な面(X: 左右・Z: 前後)の円周上。高さ(Y)は、足場の上の一定の高さ（旧: Z = 0 の面）
		const float kEnemyHeight = 0.0f;
		Vector3 pos = {p.x + std::cos(angle) * kSpawnRadius, kEnemyHeight, p.z + std::sin(angle) * kSpawnRadius};

		// 敵の種類を抽選: 通常50% / 自爆25% / スロー弾15% / ジャンプ封印弾10%
		const int roll = rand() % 100;
		EnemyType type = EnemyType::Normal;
		if (roll >= 90) {
			type = EnemyType::SealShooter;
		} else if (roll >= 75) {
			type = EnemyType::SlowShooter;
		} else if (roll >= 50) {
			type = EnemyType::Bomber;
		}

		Enemy* enemy = new Enemy();
		enemy->Initialize(enemyModel_, modelParticle_, player_, pos, type);
		enemy->SetEffectParticleSystem(effectParticles_); // 爆発パーティクル用
		enemies_.push_back(enemy);
	}

	for (Enemy* enemy : enemies_) {
		enemy->Update();
	}

	// ----------------------------------------------------
	// ★ 衝突判定マネージョへの委託処理 (毎フレーム実行)
	// ----------------------------------------------------

	// 1. 前フレームの情報を一度クリアする
	collisionManager_->ClearColliders();

	// 2. 自キャラの登録
	collisionManager_->AddCollider(player_);

	// 3. 自弾リストの登録
	const std::list<PlayerBullet*>& playerBullets = player_->GetBullets();
	for (PlayerBullet* bullet : playerBullets) {
		if (!bullet->IsDead()) {
			collisionManager_->AddCollider(bullet);
		}
	}

	// 4. 敵キャラと敵弾の登録（★ ClearColliders() の後に置く！）
	for (Enemy* enemy : enemies_) {
		collisionManager_->AddCollider(enemy);
		for (EnemyBullet* bullet : enemy->GetBullets()) {
			if (!bullet->IsDead()) {
				collisionManager_->AddCollider(bullet);
			}
		}
	}

	// 6. マネージャに集約したコライダー全体の当たり判定を一括実行
	collisionManager_->CheckAllCollisions();

	UpdateFontTabHud();
	UpdateHpHud(); // ★ 追加：通常プレイ中も毎フレーム行列を更新

	//// ★ 追加：HPが0になったらエンドシーンへ遷移
	//if (player_->IsDead()) {
	//	isFinished_ = true;
	//}

	// ★ エフェクトパーティクル用 ImGui パネル更新（カメラオフセットを渡す）
	if (effectParticles_) {
		effectParticles_->UpdateImGui(player_->GetWorldPosition(), cameraController_->GetTargetOffset());
	}
}

void GameScene::UpdateHpHud() {
	const Matrix4x4& v = camera_.matView;
	const Vector3 right = {v.m[0][0], v.m[1][0], v.m[2][0]};
	const Vector3 up = {v.m[0][1], v.m[1][1], v.m[2][1]};
	const Vector3 forward = {v.m[0][2], v.m[1][2], v.m[2][2]};

	const Vector3 camPos = {
	    -(v.m[3][0] * right.x + v.m[3][1] * up.x + v.m[3][2] * forward.x), -(v.m[3][0] * right.y + v.m[3][1] * up.y + v.m[3][2] * forward.y),
	    -(v.m[3][0] * right.z + v.m[3][1] * up.z + v.m[3][2] * forward.z)};

	const Vector3 frameRight = {-right.x, -right.y, -right.z};
	const Vector3 frameUp = up;
	const Vector3 frameForward = {-forward.x, -forward.y, -forward.z};

	// 右端から左方向へ 5個並べる
	for (int i = 0; i < Player::kMaxHp; ++i) {
		const float offsetX = hpHudOffsetX_ - static_cast<float>(i) * hpHudSpacing_;
		const Vector3 hudPos = {
		    camPos.x + forward.x * hpHudDistance_ + right.x * offsetX + up.x * hpHudOffsetY_, camPos.y + forward.y * hpHudDistance_ + right.y * offsetX + up.y * hpHudOffsetY_,
		    camPos.z + forward.z * hpHudDistance_ + right.z * offsetX + up.z * hpHudOffsetY_};

		hpSquareTransforms_[i].scale_ = {hpHudSize_, hpHudSize_, 0.05f};
		hpSquareTransforms_[i].translation_ = hudPos;
		hpSquareTransforms_[i].matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, hudPos, hpSquareTransforms_[i].scale_);
		hpSquareTransforms_[i].TransferMatrix();
	}
}

void GameScene::Draw() {
	// 1. 天球を先に描画（独自ライトを使うため、他のモデル描画と分離する）
	Model::PreDraw();
	skydome_->Draw();
	Model::PostDraw();

	// 2. 同じ lighting_ を使う背景・ステージ・プレイヤー・敵を順に描画
	background_->Draw(camera_);
	stage_->Draw(camera_);
	player_->Draw(&camera_);

	// ★ cgltf スキンアニメーションモデルの描画（独自PSOを使うため Model::PreDraw の外で呼ぶ）
	if (isAnimModelReady_ && animModel_) {
		animModel_->Draw(animModelTransform_, camera_);
	}

	Model::PreDraw();
	AxisIndicator::GetInstance()->Draw();
	Model::PostDraw();

	// ★ 敵本体（Model::Draw）＋ 半透明オーブ弾（独自PSO）
	for (Enemy* enemy : enemies_) {
		enemy->Draw(camera_);
	}

	// GPUパーティクル（雨）
	rain_->Draw(camera_, player_->GetWorldPosition());

	// ★ 外部シェーダパーティクル（ステージ裏面着地・弾命中）
	Vector3 effectCenter = effectParticles_->IsUseCameraOffsetPos() ? effectParticles_->GetDebugSpawnPos() : player_->GetWorldPosition();
	effectParticles_->Draw(camera_, effectCenter);

	// ★ 設定画面が開いている（またはイージングアニメーション中の）間は最前面に描画
	if (isSettingsOpen_ || settingsEaseT_ > 0.0f) {
		Model::PreDraw(Model::CullingMode::kNone);

		// 設定看板（PictureFrame）
		if (modelFrame_) {
			modelFrame_->Draw(settingsSignboardTransform_, camera_);
		}

		// 下部左右両端の切り替え矢印（Arrow.obj）を2個描画
		if (modelArrow_) {
			modelArrow_->Draw(arrowTransforms_[0], camera_);
			modelArrow_->Draw(arrowTransforms_[1], camera_);
		}

		// ページ0（カメラの数値設定）のときのみ見出しフォント（FontCamera）と3本の調整バー、および選択中バー両端の A / D を描画
		if (settingsPage_ == 0) {
			if (modelFontCamera_) {
				modelFontCamera_->Draw(fontCameraTransform_, camera_);
			}
			if (settingsBarModel_) {
				for (int i = 0; i < 3; ++i) {
					settingsBarModel_->Draw(settingsBarTransforms_[i], camera_, settingsBarTexture_, settingsBarColors_[i].get());
				}
			}
			if (modelFontA_) {
				modelFontA_->Draw(fontATransform_, camera_);
			}
			if (modelFontD_) {
				modelFontD_->Draw(fontDTransform_, camera_);
			}
		} else if (settingsPage_ == 1) {
			// ★ ページ1（操作説明状態）のときは操作説明フォント（FontExplanation）を看板に描画
			if (modelFontExplanation_) {
				modelFontExplanation_->Draw(fontExplanationTransform_, camera_);
			}
		}

		Model::PostDraw();
	}

	// ★ 常時描画するHUD（左上TABキー案内フォント ＋ 右上HP正方形5個）
	Model::PreDraw(Model::CullingMode::kNone);
	if (modelFontTab_) {
		modelFontTab_->Draw(fontTabTransform_, camera_);
	}
	if (settingsBarModel_ && player_) {
		const int currentHp = std::clamp(player_->GetHp(), 0, Player::kMaxHp);
		for (int i = 0; i < currentHp; ++i) {
			settingsBarModel_->Draw(hpSquareTransforms_[i], camera_, settingsBarTexture_, hpSquareColor_.get());
		}
	}
	Model::PostDraw();
}