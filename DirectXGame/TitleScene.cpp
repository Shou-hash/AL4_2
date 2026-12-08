#include "TitleScene.h"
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

TitleScene::~TitleScene() {
	// ★ タイトルBGMを安全に停止
	if (audio_ && titleBgmVoiceHandle_ != UINT32_MAX) {
		audio_->StopWave(titleBgmVoiceHandle_);
		titleBgmVoiceHandle_ = UINT32_MAX;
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
	delete modelTitleFont_; // ★ 追加
	delete modelFontSpace_; // ★ 追加
	for (Model* model : modelGalaxy_) {
		delete model;
	}
}

void TitleScene::Initialize() {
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
	player_->SetLightGroup(lighting_->GetLightGroup());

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

	// ★ 追加: TitleFont.obj と FontSPACE.obj の読み込み・初期化
	modelTitleFont_ = Model::CreateFromOBJ("TitleFont");
	modelFontSpace_ = Model::CreateFromOBJ("FontSPACE");
	if (modelTitleFont_) {
		lighting_->Apply(modelTitleFont_);
	}
	if (modelFontSpace_) {
		lighting_->Apply(modelFontSpace_);
	}
	titleFontTransform_.Initialize();
	fontSpaceTransform_.Initialize();

	// GPUパーティクル（雨）
	modelParticle_ = Model::CreateFromOBJ("particle");
	rain_ = new ParticleSystem();
	rain_->Initialize(modelParticle_);

	if (audio_) {
		titleBgmHandle_ = audio_->LoadWave("Sound/TitleBGM.mp3");
		if (titleBgmHandle_ != UINT32_MAX) {
			titleBgmVoiceHandle_ = audio_->PlayWave(titleBgmHandle_, true, 0.5f);
		}
	}
}

void TitleScene::UpdateTitleUi() {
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

	// タイトル名（上部中央）
	const Vector3 titlePos = {
	    camPos.x + forward.x * uiDistance_ + up.x * titleOffsetY_, camPos.y + forward.y * uiDistance_ + up.y * titleOffsetY_, camPos.z + forward.z * uiDistance_ + up.z * titleOffsetY_};
	titleFontTransform_.scale_ = {titleScale_, titleScale_, titleScale_};
	titleFontTransform_.translation_ = titlePos;
	titleFontTransform_.matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, titlePos, titleFontTransform_.scale_);
	titleFontTransform_.TransferMatrix();

	// SPACEフォント（下部中央・ゆっくり脈動）
	blinkTimer_ += 0.08f;
	const float pulse = 1.0f + 0.08f * std::sin(blinkTimer_);
	const float s = spaceScale_ * pulse;
	const Vector3 spacePos = {
	    camPos.x + forward.x * uiDistance_ + up.x * spaceOffsetY_, camPos.y + forward.y * uiDistance_ + up.y * spaceOffsetY_, camPos.z + forward.z * uiDistance_ + up.z * spaceOffsetY_};
	fontSpaceTransform_.scale_ = {s, s, s};
	fontSpaceTransform_.translation_ = spacePos;
	fontSpaceTransform_.matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, spacePos, fontSpaceTransform_.scale_);
	fontSpaceTransform_.TransferMatrix();
}

void TitleScene::Update() {
	// SPACEキーでゲームシーンへ遷移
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

	// ★ タイトルロゴ・SPACEフォントの配置更新
	UpdateTitleUi();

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

void TitleScene::Draw() {
	Model::PreDraw();

	// 天球の描画
	skydome_->Draw();

	background_->Draw(camera_);
	stage_->Draw(camera_);

	// 静止したプレイヤーの描画
	player_->Draw(&camera_);

	Model::PostDraw();

	// GPUパーティクル（雨）
	rain_->Draw(camera_, player_->GetWorldPosition());

	// ★ 追加: タイトル名・SPACEフォントを最前面に描画
	Model::PreDraw(Model::CullingMode::kNone);
	if (modelTitleFont_) {
		modelTitleFont_->Draw(titleFontTransform_, camera_);
	}
	if (modelFontSpace_) {
		modelFontSpace_->Draw(fontSpaceTransform_, camera_);
	}
	Model::PostDraw();
}