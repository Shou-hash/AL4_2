#define NOMINMAX
#include "EndScene.h"
#include "3d/AxisIndicator.h"
#include <algorithm>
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
	if (audio_ && endBgmVoiceHandle_ != UINT32_MAX) {
		audio_->StopWave(endBgmVoiceHandle_);
		endBgmVoiceHandle_ = UINT32_MAX;
	}

	delete player_;
	player_ = nullptr;
	delete model_;
	model_ = nullptr;

	delete skydome_;
	delete modelSkydome_;
	delete cameraController_;

	delete rain_;
	delete background_;
	delete stage_;
	delete lighting_;
	delete modelParticle_;
	delete modelFrame_;
	delete modelStar_;
	delete modelMoon_;
	delete modelEnemyIcon_;
	delete modelFontEndScene_;
	delete modelFontRetry_;

	for (int i = 0; i < 10; ++i) {
		delete modelDigits_[i];
		modelDigits_[i] = nullptr;
	}

	for (Model* model : modelGalaxy_) {
		delete model;
	}
}

void EndScene::Initialize(bool isClear, const GameResult& result) {
	input_ = Input::GetInstance();
	audio_ = Audio::GetInstance();
	result_ = result;
	camera_.Initialize();

	AxisIndicator::GetInstance()->SetVisible(false);

	playerTex_ = TextureManager::Load("uvChecker.png");
	model_ = Model::Create();
	player_ = new Player();
	player_->Initialize(model_, playerTex_);
	player_->UpdateMatrix();

	modelSkydome_ = Model::CreateFromOBJ("skydome", true);
	skydome_ = new Skydome();
	skydome_->Initialize(modelSkydome_, &camera_);

	cameraController_ = new CameraController();
	cameraController_->Initialize();
	cameraController_->SetTarget(player_);
	cameraController_->SetMode(CameraMode::ThirdPerson);
	cameraController_->Reset();

	lighting_ = new LightingManager();
	lighting_->Initialize();
	lighting_->Apply(model_);
	player_->SetLightGroup(lighting_->GetLightGroup());

	for (int i = 0; i < 3; ++i) {
		modelGalaxy_[i] = Model::CreateFromOBJ("galaxy" + std::to_string(i + 1));
		lighting_->ApplyToStage(modelGalaxy_[i]);
	}
	stage_ = new StageManager();
	stage_->Initialize({modelGalaxy_[0], modelGalaxy_[1], modelGalaxy_[2]});
	player_->SetStage(stage_);

	modelFrame_ = Model::CreateFromOBJ("PictureFrame");
	modelStar_ = Model::CreateFromOBJ("star2");
	modelMoon_ = Model::CreateFromOBJ("moon");
	lighting_->Apply(modelFrame_);
	lighting_->Apply(modelStar_);
	lighting_->Apply(modelMoon_);
	background_ = new BackgroundBox();
	background_->Initialize(modelFrame_, modelStar_, modelMoon_, {modelGalaxy_[0], modelGalaxy_[1], modelGalaxy_[2]});

	resultBoardTransform_.Initialize();

	modelEnemyIcon_ = Model::CreateFromOBJ("star1");
	if (modelEnemyIcon_) {
		lighting_->Apply(modelEnemyIcon_);
	}
	const Vector4 kEnemyColors[4] = {
	    {1.0f,  0.92f, 0.45f, 1.0f}, // Normal
	    {1.0f,  0.25f, 0.15f, 1.0f}, // Bomber
	    {0.35f, 0.78f, 1.0f,  1.0f}, // SlowShooter
	    {0.88f, 0.35f, 1.0f,  1.0f}, // SealShooter
	};
	for (int i = 0; i < 4; ++i) {
		enemyIconTransforms_[i].Initialize();
		enemyIconColors_[i] = std::make_unique<ObjectColor>();
		enemyIconColors_[i]->Initialize();
		enemyIconColors_[i]->SetColor(kEnemyColors[i]);
	}

	for (int i = 0; i < 10; ++i) {
		modelDigits_[i] = Model::CreateFromOBJ(std::to_string(i));
		if (modelDigits_[i]) {
			lighting_->Apply(modelDigits_[i]);
		}
	}

	// ★ 初期化時に1回だけ数字用 WorldTransform を Initialize() する
	for (int d = 0; d < kMaxResultDigits; ++d) {
		for (int row = 0; row < 4; ++row) {
			killDigitTransforms_[row][d].Initialize();
		}
		totalDigitTransforms_[d].Initialize();
		comboDigitTransforms_[d].Initialize();
		timeDigitTransforms_[d].Initialize();
	}

	digitWhiteColor_ = std::make_unique<ObjectColor>();
	digitWhiteColor_->Initialize();
	digitWhiteColor_->SetColor({1.0f, 1.0f, 1.0f, 1.0f});

	digitGoldColor_ = std::make_unique<ObjectColor>();
	digitGoldColor_->Initialize();
	digitGoldColor_->SetColor({1.0f, 0.85f, 0.25f, 1.0f});

	digitCyanColor_ = std::make_unique<ObjectColor>();
	digitCyanColor_->Initialize();
	digitCyanColor_->SetColor({0.55f, 0.92f, 1.0f, 1.0f});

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

	modelParticle_ = Model::CreateFromOBJ("particle");
	rain_ = new ParticleSystem();
	rain_->Initialize(modelParticle_);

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

	const Vector3 endPos = {camPos.x + forward.x * uiDistance_ + up.x * endOffsetY_, camPos.y + forward.y * uiDistance_ + up.y * endOffsetY_, camPos.z + forward.z * uiDistance_ + up.z * endOffsetY_};
	fontEndSceneTransform_.scale_ = {endScale_, endScale_, endScale_};
	fontEndSceneTransform_.translation_ = endPos;
	fontEndSceneTransform_.matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, endPos, fontEndSceneTransform_.scale_);
	fontEndSceneTransform_.TransferMatrix();

	const float boardDistance = uiDistance_ + 1.5f;
	const Vector3 boardPos = {camPos.x + forward.x * boardDistance, camPos.y + forward.y * boardDistance, camPos.z + forward.z * boardDistance};
	resultBoardTransform_.scale_ = {0.34f, 0.30f, 0.30f};
	resultBoardTransform_.translation_ = boardPos;
	resultBoardTransform_.matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, boardPos, resultBoardTransform_.scale_);
	resultBoardTransform_.TransferMatrix();

	for (int i = 0; i < 4; ++i) {
		const float rowY = 2.0f - static_cast<float>(i) * 1.15f;
		const float iconX = -2.6f;
		const Vector3 iconPos = {
		    camPos.x + forward.x * uiDistance_ + frameRight.x * iconX + up.x * rowY, camPos.y + forward.y * uiDistance_ + frameRight.y * iconX + up.y * rowY,
		    camPos.z + forward.z * uiDistance_ + frameRight.z * iconX + up.z * rowY};
		enemyIconTransforms_[i].scale_ = {0.32f, 0.32f, 0.32f};
		enemyIconTransforms_[i].translation_ = iconPos;
		enemyIconTransforms_[i].matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, iconPos, enemyIconTransforms_[i].scale_);
		enemyIconTransforms_[i].TransferMatrix();
	}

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

void EndScene::DrawNumber3D(
    int32_t value, WorldTransform* transforms, int maxDigits, const Vector3& rightEndPos, float scale, float spacing, const Vector3& frameRight, const Vector3& frameUp, const Vector3& frameForward,
    ObjectColor* color) {
	if (value < 0) {
		value = 0;
	}
	std::string str = std::to_string(value);
	const int len = std::min(static_cast<int>(str.size()), maxDigits);

	for (int i = 0; i < len; ++i) {
		int digit = str[static_cast<int>(str.size()) - 1 - i] - '0';
		if (digit < 0 || digit > 9 || !modelDigits_[digit]) {
			continue;
		}
		const float offset = static_cast<float>(i) * spacing;
		Vector3 pos = {rightEndPos.x + frameRight.x * offset, rightEndPos.y + frameRight.y * offset, rightEndPos.z + frameRight.z * offset};

		transforms[i].scale_ = {scale, scale, scale};
		transforms[i].translation_ = pos;
		transforms[i].matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, pos, transforms[i].scale_);
		transforms[i].TransferMatrix();

		modelDigits_[digit]->Draw(transforms[i], camera_, color);
	}
}

void EndScene::Update() {
	if (input_->TriggerKey(DIK_SPACE)) {
		isFinished_ = true;
	}

	player_->UpdateMatrix();

	cameraController_->SetMode(CameraMode::ThirdPerson);
	cameraController_->Update();
	camera_.matView = cameraController_->GetCamera().matView;
	camera_.matProjection = cameraController_->GetCamera().matProjection;
	camera_.TransferMatrix();

	UpdateEndUi();

	Vector3 playerPos = player_->GetWorldPosition();
	skydome_->SetPosition({0.0f, 0.0f, playerPos.z});
	skydome_->Update();
	stage_->Update(playerPos.z, playerPos.y);
	lighting_->Update(playerPos);
	background_->Update(playerPos, lighting_->GetLightGroup());
	lighting_->SetMoonLightPosition(background_->GetMoonCenterWorldPosition());
}

void EndScene::Draw() {
	Model::PreDraw();
	skydome_->Draw();
	Model::PostDraw();

	background_->Draw(camera_);
	stage_->Draw(camera_);
	player_->Draw(&camera_);

	rain_->Draw(camera_, player_->GetWorldPosition());

	Model::PreDraw(Model::CullingMode::kNone);

	if (modelFrame_) {
		modelFrame_->Draw(resultBoardTransform_, camera_);
	}

	if (modelFontEndScene_) {
		modelFontEndScene_->Draw(fontEndSceneTransform_, camera_);
	}
	if (modelFontRetry_) {
		modelFontRetry_->Draw(fontRetryTransform_, camera_);
	}

	const int32_t kills[4] = {
	    result_.defeatedNormal,
	    result_.defeatedBomber,
	    result_.defeatedSlowShooter,
	    result_.defeatedSealShooter,
	};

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

	for (int i = 0; i < 4; ++i) {
		if (modelEnemyIcon_) {
			modelEnemyIcon_->Draw(enemyIconTransforms_[i], camera_, enemyIconColors_[i].get());
		}
		const float rowY = 2.0f - static_cast<float>(i) * 1.15f;
		const Vector3 numPos = {
		    camPos.x + forward.x * uiDistance_ + frameRight.x * (-1.5f) + up.x * rowY, camPos.y + forward.y * uiDistance_ + frameRight.y * (-1.5f) + up.y * rowY,
		    camPos.z + forward.z * uiDistance_ + frameRight.z * (-1.5f) + up.z * rowY};
		DrawNumber3D(kills[i], killDigitTransforms_[i], kMaxResultDigits, numPos, 0.65f, 0.58f, frameRight, frameUp, frameForward, digitWhiteColor_.get());
	}

	// 例：Total / MaxCombo / Time（3.1f → 1.8f にすると一番右の位置が右へ寄る）
	{
		const Vector3 totalPos = {
		    camPos.x + forward.x * uiDistance_ + frameRight.x * 1.8f + up.x * 1.8f, camPos.y + forward.y * uiDistance_ + frameRight.y * 1.8f + up.y * 1.8f,
		    camPos.z + forward.z * uiDistance_ + frameRight.z * 1.8f + up.z * 1.8f};
		DrawNumber3D(result_.GetTotalDefeated(), totalDigitTransforms_, kMaxResultDigits, totalPos, 0.85f, 0.75f, frameRight, frameUp, frameForward, digitGoldColor_.get());
	}

	{
		const Vector3 comboPos = {
		    camPos.x + forward.x * uiDistance_ + frameRight.x * 3.1f + up.x * 0.2f, camPos.y + forward.y * uiDistance_ + frameRight.y * 3.1f + up.y * 0.2f,
		    camPos.z + forward.z * uiDistance_ + frameRight.z * 3.1f + up.z * 0.2f};
		DrawNumber3D(result_.maxCombo, comboDigitTransforms_, kMaxResultDigits, comboPos, 0.85f, 0.75f, frameRight, frameUp, frameForward, digitGoldColor_.get());
	}

	{
		const int32_t survivalSecInt = static_cast<int32_t>(result_.survivalSeconds);
		const Vector3 timePos = {
		    camPos.x + forward.x * uiDistance_ + frameRight.x * 3.1f + up.x * (-1.4f), camPos.y + forward.y * uiDistance_ + frameRight.y * 3.1f + up.y * (-1.4f),
		    camPos.z + forward.z * uiDistance_ + frameRight.z * 3.1f + up.z * (-1.4f)};
		DrawNumber3D(survivalSecInt, timeDigitTransforms_, kMaxResultDigits, timePos, 0.85f, 0.75f, frameRight, frameUp, frameForward, digitCyanColor_.get());
	}

	Model::PostDraw();
}