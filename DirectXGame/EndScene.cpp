#include "EndScene.h"
#include "3d/AxisIndicator.h"
#include <cmath>
#include <string>

using namespace KamataEngine;

namespace {
Matrix4x4 MakeBillboardWorldMatrix(const Vector3& frameRight, const Vector3& frameUp, const Vector3& frameForward, const Vector3& pos, const Vector3& scale) {
	Matrix4x4 world{};
	world.m[0][0] = frameRight.x * scale.x;
	world.m[0][1] = frameRight.y * scale.x;
	world.m[0][2] = frameRight.z * scale.x;
	world.m[1][0] = frameUp.x * scale.y;
	world.m[1][1] = frameUp.y * scale.y;
	world.m[1][2] = frameUp.z * scale.y;
	world.m[2][0] = frameForward.x * scale.z;
	world.m[2][1] = frameForward.y * scale.z;
	world.m[2][2] = frameForward.z * scale.z;
	world.m[3][0] = pos.x;
	world.m[3][1] = pos.y;
	world.m[3][2] = pos.z;
	world.m[3][3] = 1.0f;
	return world;
}
} // namespace

EndScene::~EndScene() {
	// ★ エンドBGMを安全に停止
	if (audio_ && endBgmVoiceHandle_ != UINT32_MAX) {
		audio_->StopWave(endBgmVoiceHandle_);
		endBgmVoiceHandle_ = UINT32_MAX;
	}

	delete player_;
	player_ = nullptr;
	delete model_;
	model_ = nullptr;

	// 天球の解放
	delete skydome_;
	delete modelSkydome_;

	// カメラコントローラの解放
	delete cameraController_;

	delete rain_;
	delete background_;
	delete stage_;
	delete lighting_;
	delete modelParticle_;
	delete modelFrame_;
	delete modelStar_;
	delete modelMoon_;
	delete modelFontEndScene_; // ★ 追加
	delete modelFontRetry_;    // ★ 追加
	for (Model* model : modelGalaxy_) {
		delete model;
	}
}

void EndScene::Initialize(bool isClear) {
	input_ = Input::GetInstance();
	audio_ = Audio::GetInstance();
	camera_.Initialize();

	AxisIndicator::GetInstance()->SetVisible(false);

	// プレイヤーの生成と初期化（静止状態にするため Update は呼ばない）
	playerTex_ = TextureManager::Load("uvChecker.png");
	model_ = Model::Create();
	player_ = new Player();
	player_->Initialize(model_, playerTex_);
	player_->UpdateMatrix();

	// 天球の生成と初期化
	modelSkydome_ = Model::CreateFromOBJ("skydome", true);
	skydome_ = new Skydome();
	skydome_->Initialize(modelSkydome_, &camera_);

	// ★ カメラコントローラの生成と初期化（2番目の視点: ThirdPerson に固定）
	cameraController_ = new CameraController();
	cameraController_->Initialize();
	cameraController_->SetTarget(player_);
	cameraController_->SetMode(CameraMode::ThirdPerson);
	cameraController_->Reset();

	// ライティング（夜）
	lighting_ = new LightingManager();
	lighting_->Initialize();
	lighting_->Apply(model_);
	player_->SetLightGroup(lighting_->GetLightGroup()); // ★ これを必ず追加

	// ステージ（galaxy1〜3）
	for (int i = 0; i < 3; ++i) {
		modelGalaxy_[i] = Model::CreateFromOBJ("galaxy" + std::to_string(i + 1));
		lighting_->ApplyToStage(modelGalaxy_[i]);
	}
	stage_ = new StageManager();
	stage_->Initialize({modelGalaxy_[0], modelGalaxy_[1], modelGalaxy_[2]});
	player_->SetStage(stage_);

	// 背景（板4枚の箱＋銀河1〜3＋星＋月）＋設定看板（PictureFrame）
	modelFrame_ = Model::CreateFromOBJ("PictureFrame");
	modelStar_ = Model::CreateFromOBJ("star2");
	modelMoon_ = Model::CreateFromOBJ("moon");
	lighting_->Apply(modelFrame_);
	lighting_->Apply(modelStar_);
	lighting_->Apply(modelMoon_);
	background_ = new BackgroundBox();
	background_->Initialize(modelFrame_, modelStar_, modelMoon_, {modelGalaxy_[0], modelGalaxy_[1], modelGalaxy_[2]});

	// ★ 追加: FontEndScene.obj と FontRetry.obj の読み込み・初期化
	modelFontEndScene_ = Model::CreateFromOBJ("FontEndScene");
	modelFontRetry_ = Model::CreateFromOBJ("FontRetry");
	if (modelFontEndScene_) {
		lighting_->Apply(modelFontEndScene_);
	}
	if (modelFontRetry_) {
		lighting_->Apply(modelFontRetry_);
	}
	fontEndSceneTransform_.Initialize();
	fontRetryTransform_.Initialize();

	// GPUパーティクル（雨）
	modelParticle_ = Model::CreateFromOBJ("particle");
	rain_ = new ParticleSystem();
	rain_->Initialize(modelParticle_);

	// ★ 追加: BGM読み込みとループ再生（GameOverBGM.mp3 / GameClearBGM.mp3）
	if (audio_) {
		if (isClear) {
			endBgmHandle_ = audio_->LoadWave("Sound/GameClearBGM.mp3");
		} else {
			endBgmHandle_ = audio_->LoadWave("Sound/GameOverBGM.mp3");
		}
		if (endBgmHandle_ != UINT32_MAX) {
			endBgmVoiceHandle_ = audio_->PlayWave(endBgmHandle_, true, 0.5f);
		}
	}
}

void EndScene::UpdateEndUi() {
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

	// エンドシーン文字（上部中央）
	const Vector3 endPos = {camPos.x + forward.x * uiDistance_ + up.x * endOffsetY_, camPos.y + forward.y * uiDistance_ + up.y * endOffsetY_, camPos.z + forward.z * uiDistance_ + up.z * endOffsetY_};
	fontEndSceneTransform_.scale_ = {endScale_, endScale_, endScale_};
	fontEndSceneTransform_.translation_ = endPos;
	fontEndSceneTransform_.matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, endPos, fontEndSceneTransform_.scale_);
	fontEndSceneTransform_.TransferMatrix();

	// リトライ文字（下部中央・ゆっくり脈動）
	blinkTimer_ += 0.08f;
	const float pulse = 1.0f + 0.08f * std::sin(blinkTimer_);
	const float s = retryScale_ * pulse;
	const Vector3 retryPos = {
	    camPos.x + forward.x * uiDistance_ + up.x * retryOffsetY_, camPos.y + forward.y * uiDistance_ + up.y * retryOffsetY_, camPos.z + forward.z * uiDistance_ + up.z * retryOffsetY_};
	fontRetryTransform_.scale_ = {s, s, s};
	fontRetryTransform_.translation_ = retryPos;
	fontRetryTransform_.matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, retryPos, fontRetryTransform_.scale_);
	fontRetryTransform_.TransferMatrix();
}

void EndScene::Update() {
	// SPACEキーでタイトルシーンへ戻る
	if (input_->TriggerKey(DIK_SPACE)) {
		isFinished_ = true;
	}

	// ★ プレイヤーを動かさないため UpdateMatrix のみ実行
	player_->UpdateMatrix();

	// ★ カメラの視点を常に2番目（ThirdPerson）に固定して更新
	cameraController_->SetMode(CameraMode::ThirdPerson);
	cameraController_->Update();
	camera_.matView = cameraController_->GetCamera().matView;
	camera_.matProjection = cameraController_->GetCamera().matProjection;
	camera_.TransferMatrix();

	// ★ エンドシーン・リトライフォントの配置更新
	UpdateEndUi();

	// 天球・ステージ・ライティング・背景の更新（プレイヤー位置基準で配置）
	Vector3 playerPos = player_->GetWorldPosition();
	skydome_->SetPosition({0.0f, 0.0f, playerPos.z}); // 前後(Z)だけ追従
	skydome_->Update();
	stage_->Update(playerPos.z, playerPos.y);
	lighting_->Update(playerPos);
	background_->Update(playerPos, lighting_->GetLightGroup());
	lighting_->SetMoonLightPosition(background_->GetMoonCenterWorldPosition());

	// ★ 敵の生成・更新および player_->Update() は行わない
}

void EndScene::Draw() {
	// 1. 天球を先に描画
	Model::PreDraw();
	skydome_->Draw();
	Model::PostDraw();

	// 2. 背景・ステージ・プレイヤー（内部で独自PSOやPreDraw/PostDrawを管理）
	background_->Draw(camera_);
	stage_->Draw(camera_);
	player_->Draw(&camera_);

	// GPUパーティクル（雨）
	rain_->Draw(camera_, player_->GetWorldPosition());

	// 3. エンドシーン・リトライフォントを最前面に描画
	Model::PreDraw(Model::CullingMode::kNone);
	if (modelFontEndScene_) {
		modelFontEndScene_->Draw(fontEndSceneTransform_, camera_);
	}
	if (modelFontRetry_) {
		modelFontRetry_->Draw(fontRetryTransform_, camera_);
	}
	Model::PostDraw();
}