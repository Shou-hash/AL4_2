#include "GameScene.h"
#include "3d/AxisIndicator.h"
#include "EffectParticleSystem.h"
#include "Matrix4x4.h"
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <imgui.h>
#include <string>

using namespace KamataEngine;

GameScene::~GameScene() {
	delete model_;
	delete player_;
	delete debugCamera_;

	for (Enemy* enemy : enemies_) {
		delete enemy;
	}
	delete enemyModel_;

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
	delete modelStar_;
	delete modelMoon_;
	for (Model* model : modelGalaxy_) {
		delete model;
	}
}

void GameScene::Initialize() {
	input_ = Input::GetInstance();
	camera_.Initialize();

	// 最初の通常の視角を上から見下ろす角度（X軸90度回転 = 1.57079f）に設定
	camera_.rotation_ = {0.0f, 0.0f, 0.0f};
	// 上から見下ろしたときに見えやすいよう初期位置の高さ(Y)と奥行き(Z)を少し調整
	camera_.translation_ = {0.0f, 0.0f, -30.0f};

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
	enemyModel_ = Model::Create();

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
	cameraController_->SetMode(CameraMode::ThirdPerson);
	cameraController_->Reset();

	// ライティング（夜）。天球以外の全モデルに適用
	lighting_ = new LightingManager();
	lighting_->Initialize();
	lighting_->Apply(model_);
	lighting_->Apply(enemyModel_);

	// ステージ（galaxy1〜3）。隙間を空けて並べ、ステージだけがY軸移動する
	for (int i = 0; i < 3; ++i) {
		modelGalaxy_[i] = Model::CreateFromOBJ("galaxy" + std::to_string(i + 1));
		lighting_->ApplyToStage(modelGalaxy_[i]);
	}
	stage_ = new StageManager();
	stage_->Initialize({modelGalaxy_[0], modelGalaxy_[1], modelGalaxy_[2]});
	player_->SetStage(stage_);

	// ★ プレイヤーに自動ロックオン用の敵リストを設定
	player_->SetEnemies(&enemies_);

	// 背景（板4枚の箱＋星＋月）＋設定看板（PictureFrame）
	modelFrame_ = Model::CreateFromOBJ("PictureFrame");
	modelStar_ = Model::CreateFromOBJ("star2");
	modelMoon_ = Model::CreateFromOBJ("moon");
	lighting_->Apply(modelFrame_);
	lighting_->Apply(modelStar_);
	lighting_->Apply(modelMoon_); // ★ 月にも、ライト（月のポイントライト・平行光）を適用する
	background_ = new BackgroundBox();
	background_->Initialize(modelFrame_, modelStar_, modelMoon_);

	// ★ 設定看板用のワールド変換を初期化
	settingsSignboardTransform_.Initialize();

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
}

void GameScene::UpdateSettingsSignboard() {
	// 現在のビュー行列からカメラの右・上・前ベクトルとワールド座標を取り出し、カメラ正面に看板を配置する
	const Matrix4x4& v = camera_.matView;
	const Vector3 right = {v.m[0][0], v.m[1][0], v.m[2][0]};
	const Vector3 up = {v.m[0][1], v.m[1][1], v.m[2][1]};
	const Vector3 forward = {v.m[0][2], v.m[1][2], v.m[2][2]};

	// ビュー行列の平行移動成分からカメラのワールド座標を復元
	const Vector3 camPos = {
	    -(v.m[3][0] * right.x + v.m[3][1] * up.x + v.m[3][2] * forward.x),
	    -(v.m[3][0] * right.y + v.m[3][1] * up.y + v.m[3][2] * forward.y),
	    -(v.m[3][0] * right.z + v.m[3][1] * up.z + v.m[3][2] * forward.z)};

	// PictureFrame のローカル正面(+Z)がカメラ側(-forward)を向くように基底ベクトルを構成
	const Vector3 frameRight = {-right.x, -right.y, -right.z};
	const Vector3 frameUp = up;
	const Vector3 frameForward = {-forward.x, -forward.y, -forward.z};

	const Vector3 pos = {
	    camPos.x + forward.x * signboardDistance_ + up.x * signboardOffsetY_,
	    camPos.y + forward.y * signboardDistance_ + up.y * signboardOffsetY_,
	    camPos.z + forward.z * signboardDistance_ + up.z * signboardOffsetY_};

	Matrix4x4 world{};
	world.m[0][0] = frameRight.x * signboardScale_;
	world.m[0][1] = frameRight.y * signboardScale_;
	world.m[0][2] = frameRight.z * signboardScale_;
	world.m[0][3] = 0.0f;

	world.m[1][0] = frameUp.x * signboardScale_;
	world.m[1][1] = frameUp.y * signboardScale_;
	world.m[1][2] = frameUp.z * signboardScale_;
	world.m[1][3] = 0.0f;

	world.m[2][0] = frameForward.x * signboardScale_;
	world.m[2][1] = frameForward.y * signboardScale_;
	world.m[2][2] = frameForward.z * signboardScale_;
	world.m[2][3] = 0.0f;

	world.m[3][0] = pos.x;
	world.m[3][1] = pos.y;
	world.m[3][2] = pos.z;
	world.m[3][3] = 1.0f;

	settingsSignboardTransform_.scale_ = {signboardScale_, signboardScale_, signboardScale_};
	settingsSignboardTransform_.translation_ = pos;
	settingsSignboardTransform_.matWorld_ = world;
	settingsSignboardTransform_.TransferMatrix();
}

void GameScene::DrawSettingsWindow() {
	// 画面左上に常に押せる設定ボタンを表示
	ImGui::SetNextWindowPos(ImVec2(12.0f, 12.0f), ImGuiCond_Always);
	ImGui::SetNextWindowBgAlpha(0.75f);
	ImGui::Begin("##SettingsToggleBar", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
	if (ImGui::Button(isSettingsOpen_ ? "Close Settings [TAB]" : "Settings [TAB]")) {
		isSettingsOpen_ = !isSettingsOpen_;
	}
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
		if (cameraController_) {
			cameraController_->DrawSettingsImGui();
		}
		ImGui::Separator();
		if (ImGui::CollapsingHeader("Signboard (PictureFrame)")) {
			ImGui::SliderFloat("Signboard Scale", &signboardScale_, 0.1f, 1.5f);
			ImGui::SliderFloat("Signboard Distance", &signboardDistance_, 5.0f, 60.0f);
			ImGui::SliderFloat("Signboard Offset Y", &signboardOffsetY_, -20.0f, 20.0f);
		}
		ImGui::Separator();
		if (ImGui::Button("Close Settings")) {
			isSettingsOpen_ = false;
		}
	}
	ImGui::End();
}

void GameScene::Update() {
	// TABキーまたはESCキーで設定画面を開閉
	if (input_->TriggerKey(DIK_TAB) || input_->TriggerKey(DIK_ESCAPE)) {
		isSettingsOpen_ = !isSettingsOpen_;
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
#endif

	// 設定画面が開いている間はカメラ反映と設定看板の更新のみ行い、ゲーム進行を一時停止
	if (isSettingsOpen_) {
		camera_.matView = cameraController_->GetCamera().matView;
		camera_.matProjection = cameraController_->GetCamera().matProjection;
		camera_.TransferMatrix();
		UpdateSettingsSignboard();
		return;
	}

	// レールカメラの更新
	cameraController_->Update(); // railCamera_->Update(); を置き換え

	// マウスホイールによる遠近変更処理（ホイールの回転量を反映）
	int32_t wheel = input_->GetWheel();
	if (wheel != 0) {
		// ホイールの回転方向に応じて距離を増減（感度は 0.01f で調整）
		camera_.translation_.z += wheel * 0.01f;
		camera_.translation_.y -= wheel * 0.01f; // 見下ろし視点時に近づくよう調整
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
			camera_.rotation_ = {0.0f, 0.0f, 0.0f};
			camera_.translation_ = {0.0f, 0.0f, -30.0f};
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
	skydome_->SetPosition({0.0f, player_->GetWorldPosition().y, 0.0f});
	skydome_->Update();

	// ステージの生成とY軸移動(先にやる：プレイヤーが足場を参照する)
	stage_->Update(player_->GetWorldPosition().y, player_->GetWorldPosition().z, player_->GetScrollSpeed());

	player_->Update();

	// ★ 追加: プレイヤーがジャンプ後にステージへ着地した瞬間を検知して上下揺れ＆裏面パーティクル発生
	bool isOnGround = player_->IsOnGround();
	if (isOnGround && !wasPlayerOnGround_) {
		stage_->TriggerLandingShake(player_->GetWorldPosition().y);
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
		Vector3 pos = {p.x + std::cos(angle) * kSpawnRadius, p.y + std::sin(angle) * kSpawnRadius, 0.0f};

		// 敵の種類を抽選: 通常50% / 自爆25% / スロー弾15% / ジャンプ封印弾10%
		const int roll = rand() % 100;
		EnemyType type = EnemyType::Normal;
		uint32_t texture = enemyTextureHandle_;
		if (roll >= 90) {
			type = EnemyType::SealShooter;
		} else if (roll >= 75) {
			type = EnemyType::SlowShooter;
			texture = slowShooterTextureHandle_;
		} else if (roll >= 50) {
			type = EnemyType::Bomber;
			texture = bomberTextureHandle_;
		}

		Enemy* enemy = new Enemy();
		enemy->Initialize(enemyModel_, texture, player_, pos, type);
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

	// 4. 敵キャラと敵弾の登録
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

	// ★ 追加: エフェクトパーティクル用 ImGui パネル更新
	// ★ エフェクトパーティクル用 ImGui パネル更新（カメラオフセットを渡す）
	if (effectParticles_) {
		effectParticles_->UpdateImGui(player_->GetWorldPosition(), cameraController_->GetTargetOffset());
	}

	// ----------------------------------------------------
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

	Model::PreDraw();
	for (Enemy* enemy : enemies_) {
		enemy->Draw(camera_);
	}
	AxisIndicator::GetInstance()->Draw();
	Model::PostDraw();

	// GPUパーティクル（雨）
	rain_->Draw(camera_, player_->GetWorldPosition());

	// ★ 外部シェーダパーティクル（ステージ裏面着地・弾命中）
	Vector3 effectCenter = effectParticles_->IsUseCameraOffsetPos() ? effectParticles_->GetDebugSpawnPos() : player_->GetWorldPosition();
	effectParticles_->Draw(camera_, effectCenter);

	// ★ 設定画面が開いている間は最前面に設定看板（PictureFrame）を描画
	if (isSettingsOpen_ && modelFrame_) {
		Model::PreDraw(Model::CullingMode::kNone);
		modelFrame_->Draw(settingsSignboardTransform_, camera_);
		Model::PostDraw();
	}
}