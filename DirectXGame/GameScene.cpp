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
float EaseOutCubic(float t) {
	float inv = 1.0f - t;
	return 1.0f - inv * inv * inv;
}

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
	if (audio_ && gamePlayBgmVoiceHandle_ != UINT32_MAX) {
		audio_->StopWave(gamePlayBgmVoiceHandle_);
		gamePlayBgmVoiceHandle_ = UINT32_MAX;
	}

	delete player_;
	delete model_;
	delete debugCamera_;

	for (Enemy* enemy : enemies_) {
		delete enemy;
	}
	delete enemyModel_;
	delete enemyBulletModel_;
	delete collisionManager_;

	delete skydome_;
	delete modelSkydome_;
	delete cameraController_;

	delete effectParticles_;
	delete rain_;
	delete background_;
	delete stage_;
	delete lighting_;
	delete modelParticle_;
	delete modelFrame_;
	delete modelFontCamera_;
	delete modelFontExplanation_;
	delete modelArrow_;
	delete modelFontA_;
	delete modelFontD_;
	delete modelFontTab_;
	delete settingsBarModel_;
	delete modelStar_;
	delete modelMoon_;

	for (int i = 0; i < 10; ++i) {
		delete modelDigits_[i];
		modelDigits_[i] = nullptr;
	}

	delete moonBoss_;
	Enemy::StaticFinalize();
	MoonBoss::StaticFinalize();

	PlayerBullet::StaticFinalize();
	EnemyBullet::StaticFinalize();

	for (Model* model : modelGalaxy_) {
		delete model;
	}
}

void GameScene::Initialize() {
	input_ = Input::GetInstance();
	camera_.Initialize();

	camera_.rotation_ = {1.5707963f, 0.0f, 0.0f};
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

	srand(static_cast<unsigned>(time(nullptr)));

	collisionManager_ = new CollisionManager();

	modelSkydome_ = Model::CreateFromOBJ("skydome", true);
	skydome_ = new Skydome();
	skydome_->Initialize(modelSkydome_, &camera_);

	cameraController_ = new CameraController();
	cameraController_->Initialize();
	cameraController_->SetTarget(player_);
	cameraController_->Reset();

	lighting_ = new LightingManager();
	lighting_->Initialize();
	lighting_->Apply(model_);
	lighting_->Apply(enemyModel_);
	lighting_->Apply(enemyBulletModel_);
	player_->SetLightGroup(lighting_->GetLightGroup());

	// 0〜9数字3Dモデルの読み込み（Resources/0 〜 Resources/9）
	for (int i = 0; i < 10; ++i) {
		modelDigits_[i] = Model::CreateFromOBJ(std::to_string(i));
		if (modelDigits_[i]) {
			lighting_->Apply(modelDigits_[i]);
		}
	}
	// ★ 初期化時に1回だけ WorldTransform を Initialize() する（毎フレーム生成しない）
	for (int i = 0; i < kMaxHudDigits; ++i) {
		comboDigitTransforms_[i].Initialize();
		timerDigitTransforms_[i].Initialize();
	}
	comboDigitColor_ = std::make_unique<ObjectColor>();
	comboDigitColor_->Initialize();
	comboDigitColor_->SetColor({1.0f, 0.85f, 0.25f, 1.0f});

	timerDigitColor_ = std::make_unique<ObjectColor>();
	timerDigitColor_->Initialize();
	timerDigitColor_->SetColor({0.75f, 0.92f, 1.0f, 1.0f});

	gameResult_ = GameResult{};
	currentCombo_ = 0;
	comboTimer_ = 0;
	comboPopScale_ = 1.0f;

	for (int i = 0; i < 3; ++i) {
		modelGalaxy_[i] = Model::CreateFromOBJ("galaxy" + std::to_string(i + 1));
		lighting_->ApplyToStage(modelGalaxy_[i]);
	}
	stage_ = new StageManager();
	stage_->Initialize({modelGalaxy_[0], modelGalaxy_[1], modelGalaxy_[2]});
	player_->SetStage(stage_);
	player_->SetEnemies(&enemies_);

	modelFrame_ = Model::CreateFromOBJ("PictureFrame");
	modelStar_ = Model::CreateFromOBJ("star2");
	modelMoon_ = Model::CreateFromOBJ("moon");
	lighting_->Apply(modelFrame_);
	lighting_->Apply(modelStar_);
	lighting_->Apply(modelMoon_);
	background_ = new BackgroundBox();
	background_->Initialize(modelFrame_, modelStar_, modelMoon_, {modelGalaxy_[0], modelGalaxy_[1], modelGalaxy_[2]});

	modelFontCamera_ = Model::CreateFromOBJ("FontCamera");
	modelFontExplanation_ = Model::CreateFromOBJ("FontExplanation");
	modelArrow_ = Model::CreateFromOBJ("Arrow");
	modelFontA_ = Model::CreateFromOBJ("A");
	modelFontD_ = Model::CreateFromOBJ("D");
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
	if (modelFontA_) {
		lighting_->Apply(modelFontA_);
	}
	if (modelFontD_) {
		lighting_->Apply(modelFontD_);
	}

	settingsSignboardTransform_.Initialize();
	fontCameraTransform_.Initialize();
	fontExplanationTransform_.Initialize();
	arrowTransforms_[0].Initialize();
	arrowTransforms_[1].Initialize();
	fontATransform_.Initialize();
	fontDTransform_.Initialize();

	settingsBarTexture_ = TextureManager::Load("white1x1.png");
	settingsBarModel_ = Model::Create();
	lighting_->Apply(settingsBarModel_);
	for (int i = 0; i < 3; ++i) {
		settingsBarTransforms_[i].Initialize();
		settingsBarColors_[i] = std::make_unique<ObjectColor>();
		settingsBarColors_[i]->Initialize();
		settingsBarColors_[i]->SetColor({1.0f, 0.72f, 0.40f, 1.0f});
	}
	selectedBarIndex_ = 0;

	hpSquareColor_ = std::make_unique<ObjectColor>();
	hpSquareColor_->Initialize();
	hpSquareColor_->SetColor({1.0f, 1.0f, 1.0f, 1.0f});
	for (int i = 0; i < Player::kMaxHp; ++i) {
		hpSquareTransforms_[i].Initialize();
	}

	modelParticle_ = Model::CreateFromOBJ("particle");

	rain_ = new ParticleSystem();
	rain_->Initialize(modelParticle_);

	effectParticles_ = new EffectParticleSystem();
	effectParticles_->Initialize(modelParticle_);
	stage_->SetEffectParticleSystem(effectParticles_);
	player_->SetEffectParticleSystem(effectParticles_);

	moonBoss_ = new MoonBoss();
	moonBoss_->Initialize(modelMoon_, modelParticle_, player_);
	moonBoss_->SetEffectParticleSystem(effectParticles_);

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

	const Vector3 camPos = {
	    -(v.m[3][0] * right.x + v.m[3][1] * up.x + v.m[3][2] * forward.x), -(v.m[3][0] * right.y + v.m[3][1] * up.y + v.m[3][2] * forward.y),
	    -(v.m[3][0] * right.z + v.m[3][1] * up.z + v.m[3][2] * forward.z)};

	const Vector3 frameRight = {-right.x, -right.y, -right.z};
	const Vector3 frameUp = up;
	const Vector3 frameForward = {-forward.x, -forward.y, -forward.z};

	const Vector3 hudPos = {
	    camPos.x + forward.x * fontTabDistance_ + right.x * fontTabOffsetX_ + up.x * fontTabOffsetY_, camPos.y + forward.y * fontTabDistance_ + right.y * fontTabOffsetX_ + up.y * fontTabOffsetY_,
	    camPos.z + forward.z * fontTabDistance_ + right.z * fontTabOffsetX_ + up.z * fontTabOffsetY_};

	fontTabTransform_.scale_ = {fontTabScale_, fontTabScale_, fontTabScale_};
	fontTabTransform_.translation_ = hudPos;
	fontTabTransform_.matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, hudPos, fontTabTransform_.scale_);
	fontTabTransform_.TransferMatrix();
}

void GameScene::UpdateSettingsSignboard() {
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

	const float eased = EaseOutCubic(settingsEaseT_);
	const float dropOffsetY = settingsDropHeight_ * (1.0f - eased);
	const float currentBaseY = signboardOffsetY_ + dropOffsetY;

	const Vector3 pos = {
	    camPos.x + forward.x * signboardDistance_ + up.x * currentBaseY, camPos.y + forward.y * signboardDistance_ + up.y * currentBaseY,
	    camPos.z + forward.z * signboardDistance_ + up.z * currentBaseY};

	settingsSignboardTransform_.scale_ = {signboardScale_, signboardScale_, signboardScale_};
	settingsSignboardTransform_.translation_ = pos;
	settingsSignboardTransform_.matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, pos, settingsSignboardTransform_.scale_);
	settingsSignboardTransform_.TransferMatrix();

	const float fontY = currentBaseY + fontCameraOffsetY_;
	const Vector3 fontPos = {camPos.x + forward.x * barDistance_ + up.x * fontY, camPos.y + forward.y * barDistance_ + up.y * fontY, camPos.z + forward.z * barDistance_ + up.z * fontY};
	fontCameraTransform_.scale_ = {fontCameraScale_, fontCameraScale_, fontCameraScale_};
	fontCameraTransform_.translation_ = fontPos;
	fontCameraTransform_.matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, fontPos, fontCameraTransform_.scale_);
	fontCameraTransform_.TransferMatrix();

	const float explanationY = currentBaseY + fontExplanationOffsetY_;
	const Vector3 explanationPos = {
	    camPos.x + forward.x * barDistance_ + up.x * explanationY, camPos.y + forward.y * barDistance_ + up.y * explanationY, camPos.z + forward.z * barDistance_ + up.z * explanationY};
	fontExplanationTransform_.scale_ = {fontExplanationScale_, fontExplanationScale_, fontExplanationScale_};
	fontExplanationTransform_.translation_ = explanationPos;
	fontExplanationTransform_.matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, explanationPos, fontExplanationTransform_.scale_);
	fontExplanationTransform_.TransferMatrix();

	const float arrowY = currentBaseY + arrowOffsetY_;
	for (int side = 0; side < 2; ++side) {
		const float sideSign = (side == 0) ? -1.0f : 1.0f;
		const Vector3 arrowPos = {
		    camPos.x + forward.x * barDistance_ + up.x * arrowY + frameRight.x * (arrowOffsetX_ * sideSign),
		    camPos.y + forward.y * barDistance_ + up.y * arrowY + frameRight.y * (arrowOffsetX_ * sideSign),
		    camPos.z + forward.z * barDistance_ + up.z * arrowY + frameRight.z * (arrowOffsetX_ * sideSign)};

		arrowTransforms_[side].scale_ = {arrowScale_, arrowScale_, arrowScale_};
		arrowTransforms_[side].translation_ = arrowPos;
		const bool flipLeft = (side == 0);
		arrowTransforms_[side].matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, arrowPos, arrowTransforms_[side].scale_, flipLeft);
		arrowTransforms_[side].TransferMatrix();
	}

	for (int i = 0; i < 3; ++i) {
		float scaleVal = cameraController_ ? cameraController_->GetModeDistanceScale(i) : 1.0f;
		float ratio = 0.15f + 0.85f * ((scaleVal - 0.25f) / (3.0f - 0.25f));
		float currentWidth = barWidth_ * ratio;
		float alignOffsetX = (barWidth_ - currentWidth) * 0.5f;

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

		if (i == selectedBarIndex_) {
			const float halfBarWidth = currentWidth;
			constexpr float kGlyphWidth = 0.70f;
			constexpr float kGlyphHeight = 0.70f;
			const float glyphCenterOffsetY = -0.5f * kGlyphHeight * keyFontScale_;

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
	ImGui::Text("Time: %.1fs | Combo: %d (Max: %d)", gameResult_.survivalSeconds, currentCombo_, gameResult_.maxCombo);
	ImGui::Text("Kills N:%d B:%d Slow:%d Seal:%d", gameResult_.defeatedNormal, gameResult_.defeatedBomber, gameResult_.defeatedSlowShooter, gameResult_.defeatedSealShooter);

	ImGui::End();

	if (!isSettingsOpen_) {
		return;
	}

	const float panelW = 380.0f;
	const float panelH = 420.0f;
	ImGui::SetNextWindowPos(ImVec2((WinApp::kWindowWidth - panelW) * 0.5f, (WinApp::kWindowHeight - panelH) * 0.5f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(panelW, panelH), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowBgAlpha(0.65f);
	if (ImGui::Begin("Settings", &isSettingsOpen_)) {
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

void GameScene::Update() {
	if (input_->TriggerKey(DIK_TAB) || input_->TriggerKey(DIK_ESCAPE)) {
		isSettingsOpen_ = !isSettingsOpen_;
		if (isSettingsOpen_) {
			settingsPage_ = 0;
		}
	}

	constexpr float kEaseSpeed = 1.0f / 22.0f;
	if (isSettingsOpen_) {
		settingsEaseT_ = std::min(1.0f, settingsEaseT_ + kEaseSpeed);
	} else {
		settingsEaseT_ = std::max(0.0f, settingsEaseT_ - kEaseSpeed);
	}

	DrawSettingsWindow();

#ifdef _DEBUG
	if (input_->TriggerKey(DIK_P)) {
		isDebugCameraActive_ = !isDebugCameraActive_;
	}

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

	if (isSettingsOpen_ || settingsEaseT_ > 0.0f) {
		if (isSettingsOpen_) {
			if (input_->TriggerKey(DIK_LEFT)) {
				settingsPage_ = (settingsPage_ + 1) % 2;
			}
			if (input_->TriggerKey(DIK_RIGHT)) {
				settingsPage_ = (settingsPage_ + 1) % 2;
			}

			if (settingsPage_ == 0) {
				if (input_->TriggerKey(DIK_UP)) {
					selectedBarIndex_ = (selectedBarIndex_ + 2) % 3;
					cameraController_->SetMode(static_cast<CameraMode>(selectedBarIndex_));
				}
				if (input_->TriggerKey(DIK_DOWN)) {
					selectedBarIndex_ = (selectedBarIndex_ + 1) % 3;
					cameraController_->SetMode(static_cast<CameraMode>(selectedBarIndex_));
				}

				constexpr float kAdjustSpeed = 0.02f;
				float currentScale = cameraController_->GetModeDistanceScale(selectedBarIndex_);
				if (input_->PushKey(DIK_A)) {
					cameraController_->SetModeDistanceScale(selectedBarIndex_, currentScale - kAdjustSpeed);
				}
				if (input_->PushKey(DIK_D)) {
					cameraController_->SetModeDistanceScale(selectedBarIndex_, currentScale + kAdjustSpeed);
				}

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

		if (player_->IsDead()) {
			isFinished_ = true;
		}

		return;
	}

	if (!player_->IsDead()) {
		gameResult_.survivalSeconds += 1.0f / 60.0f;
	}

	if (comboTimer_ > 0) {
		--comboTimer_;
		if (comboTimer_ <= 0) {
			currentCombo_ = 0;
		}
	}
	comboPopScale_ += (1.0f - comboPopScale_) * 0.18f;

	cameraController_->Update();

	int32_t wheel = input_->GetWheel();
	if (wheel != 0) {
		camera_.translation_.y -= wheel * 0.01f;
		camera_.translation_.z -= wheel * 0.01f;
	}

	if (isDebugCameraActive_) {
		if (input_->IsPressMouse(0)) {
			debugCamera_->Update();
		}

		if (input_->TriggerKey(DIK_C)) {
			delete debugCamera_;
			debugCamera_ = new KamataEngine::DebugCamera(WinApp::kWindowWidth, WinApp::kWindowHeight);
			debugCamera_->Update();

			camera_.rotation_ = {1.5707963f, 0.0f, 0.0f};
			camera_.translation_ = {0.0f, 30.0f, 0.0f};
			camera_.UpdateMatrix();
		} else {
			camera_.matView = debugCamera_->GetCamera().matView;
			camera_.matProjection = debugCamera_->GetCamera().matProjection;
			camera_.TransferMatrix();
		}
	} else {
		camera_.matView = cameraController_->GetCamera().matView;
		camera_.matProjection = cameraController_->GetCamera().matProjection;
		camera_.TransferMatrix();
	}

	skydome_->SetPosition({0.0f, 0.0f, player_->GetWorldPosition().z});
	skydome_->Update();

	stage_->Update(player_->GetWorldPosition().z, player_->GetWorldPosition().y, player_->GetScrollSpeed());

	player_->Update();

	if (player_->ConsumeDamagedTrigger()) {
		cameraController_->PlayDamageShake(0.9f, 18);
		currentCombo_ = 0;
		comboTimer_ = 0;
	}

	if (player_->IsDead()) {
		cameraController_->PlayDeathZoom(75);
		if (cameraController_->IsDeathSequenceFinished()) {
			isFinished_ = true;
		}
	}

	bool isOnGround = player_->IsOnGround();
	if (isOnGround && !wasPlayerOnGround_) {
		stage_->TriggerLandingShake(player_->GetWorldPosition().z);
	}
	wasPlayerOnGround_ = isOnGround;

	lighting_->Update(player_->GetWorldPosition());
	background_->Update(player_->GetWorldPosition(), lighting_->GetLightGroup());
	lighting_->SetMoonLightPosition(background_->GetMoonCenterWorldPosition());

	enemies_.remove_if([this](Enemy* enemy) {
		if (enemy->IsDead()) {
			if (enemy->IsDefeatedByPlayer()) {
				switch (enemy->GetType()) {
				case EnemyType::Normal:
					++gameResult_.defeatedNormal;
					break;
				case EnemyType::Bomber:
					++gameResult_.defeatedBomber;
					break;
				case EnemyType::SlowShooter:
					++gameResult_.defeatedSlowShooter;
					break;
				case EnemyType::SealShooter:
					++gameResult_.defeatedSealShooter;
					break;
				}
				++currentCombo_;
				comboTimer_ = kComboDurationFrames;
				comboPopScale_ = 1.45f;
				gameResult_.maxCombo = std::max(gameResult_.maxCombo, currentCombo_);
			}
			delete enemy;
			return true;
		}
		return false;
	});

	if (--spawnTimer_ <= 0) {
		spawnTimer_ = kSpawnInterval;
		const float kSpawnRadius = 30.0f;
		float angle = static_cast<float>(rand()) / RAND_MAX * 6.2831853f;
		Vector3 p = player_->GetWorldPosition();
		const float kEnemyHeight = 0.0f;
		Vector3 pos = {p.x + std::cos(angle) * kSpawnRadius, kEnemyHeight, p.z + std::sin(angle) * kSpawnRadius};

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
		enemy->SetEffectParticleSystem(effectParticles_);
		enemies_.push_back(enemy);
	}

	for (Enemy* enemy : enemies_) {
		enemy->Update();
	}

	if (moonBoss_) {
		moonBoss_->Update(enemies_);
		if (moonBoss_->ConsumeDefeatedTrigger()) {
			++gameResult_.defeatedMoonBoss;
			currentCombo_ += 5;
			comboTimer_ = kComboDurationFrames;
			comboPopScale_ = 1.6f;
			gameResult_.maxCombo = std::max(gameResult_.maxCombo, currentCombo_);
		}
		moonBoss_->DrawImGui();
	}

	collisionManager_->ClearColliders();
	collisionManager_->AddCollider(player_);

	const std::list<PlayerBullet*>& playerBullets = player_->GetBullets();
	for (PlayerBullet* bullet : playerBullets) {
		if (!bullet->IsDead()) {
			collisionManager_->AddCollider(bullet);
		}
	}

	for (Enemy* enemy : enemies_) {
		collisionManager_->AddCollider(enemy);
		for (EnemyBullet* bullet : enemy->GetBullets()) {
			if (!bullet->IsDead()) {
				collisionManager_->AddCollider(bullet);
			}
		}
	}

	if (moonBoss_) {
		if (!moonBoss_->IsDead()) {
			collisionManager_->AddCollider(moonBoss_);
		}
		for (EnemyBullet* bullet : moonBoss_->GetBullets()) {
			if (!bullet->IsDead()) {
				collisionManager_->AddCollider(bullet);
			}
		}
	}

	collisionManager_->CheckAllCollisions();

	UpdateFontTabHud();
	UpdateHpHud();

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

void GameScene::DrawNumber3D(
    int32_t value, WorldTransform* transforms, int maxDigits, const Vector3& rightEndPos, float scale, float spacing,
    const Vector3& frameRight, const Vector3& frameUp, const Vector3& frameForward, ObjectColor* color) {
	if (value < 0) {
		value = 0;
	}
	std::string str = std::to_string(value);
	const int len = std::min(static_cast<int>(str.size()), maxDigits);

	// ★ 事前に Initialize() 済みの WorldTransform を使い回すため GPU リソースリーク・デバイスロストしない
	for (int i = 0; i < len; ++i) {
		int digit = str[static_cast<int>(str.size()) - 1 - i] - '0';
		if (digit < 0 || digit > 9 || !modelDigits_[digit]) {
			continue;
		}
		const float offset = -static_cast<float>(i) * spacing;
		Vector3 pos = {rightEndPos.x + frameRight.x * offset, rightEndPos.y + frameRight.y * offset, rightEndPos.z + frameRight.z * offset};

		transforms[i].scale_ = {scale, scale, scale};
		transforms[i].translation_ = pos;
		transforms[i].matWorld_ = MakeBillboardWorldMatrix(frameRight, frameUp, frameForward, pos, transforms[i].scale_);
		transforms[i].TransferMatrix();

		modelDigits_[digit]->Draw(transforms[i], camera_, color);
	}
}

void GameScene::Draw() {
	Model::PreDraw();
	skydome_->Draw();
	Model::PostDraw();

	background_->Draw(camera_);
	stage_->Draw(camera_);
	player_->Draw(&camera_);

	Model::PreDraw();
	AxisIndicator::GetInstance()->Draw();
	Model::PostDraw();

	for (Enemy* enemy : enemies_) {
		enemy->Draw(camera_);
	}

	if (moonBoss_) {
		moonBoss_->Draw(camera_);
		moonBoss_->DrawEffects(camera_);
	}

	rain_->Draw(camera_, player_->GetWorldPosition());

	Vector3 effectCenter = effectParticles_->IsUseCameraOffsetPos() ? effectParticles_->GetDebugSpawnPos() : player_->GetWorldPosition();
	effectParticles_->Draw(camera_, effectCenter);

	if (isSettingsOpen_ || settingsEaseT_ > 0.0f) {
		Model::PreDraw(Model::CullingMode::kNone);

		if (modelFrame_) {
			modelFrame_->Draw(settingsSignboardTransform_, camera_);
		}

		if (modelArrow_) {
			modelArrow_->Draw(arrowTransforms_[0], camera_);
			modelArrow_->Draw(arrowTransforms_[1], camera_);
		}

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
			if (modelFontExplanation_) {
				modelFontExplanation_->Draw(fontExplanationTransform_, camera_);
			}
		}

		Model::PostDraw();
	}

	// 常時描画するHUD（左上TAB案内 ＋ 右上HP正方形 ＋ 右上コンボ数＆生存時間[秒]）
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

	{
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

		const int32_t survivalSecInt = static_cast<int32_t>(gameResult_.survivalSeconds);
		const Vector3 timerPos = {
		    camPos.x + forward.x * hpHudDistance_ + right.x * hpHudOffsetX_ + up.x * (hpHudOffsetY_ - 1.2f),
		    camPos.y + forward.y * hpHudDistance_ + right.y * hpHudOffsetX_ + up.y * (hpHudOffsetY_ - 1.2f),
		    camPos.z + forward.z * hpHudDistance_ + right.z * hpHudOffsetX_ + up.z * (hpHudOffsetY_ - 1.2f)};
		DrawNumber3D(survivalSecInt, timerDigitTransforms_, kMaxHudDigits, timerPos, 0.55f, 0.50f, frameRight, frameUp, frameForward, timerDigitColor_.get());

		if (currentCombo_ >= 2) {
			const Vector3 comboPos = {
			    camPos.x + forward.x * hpHudDistance_ + right.x * hpHudOffsetX_ + up.x * (hpHudOffsetY_ - 2.4f),
			    camPos.y + forward.y * hpHudDistance_ + right.y * hpHudOffsetX_ + up.y * (hpHudOffsetY_ - 2.4f),
			    camPos.z + forward.z * hpHudDistance_ + right.z * hpHudOffsetX_ + up.z * (hpHudOffsetY_ - 2.4f)};
			DrawNumber3D(currentCombo_, comboDigitTransforms_, kMaxHudDigits, comboPos, 0.70f * comboPopScale_, 0.62f * comboPopScale_, frameRight, frameUp, frameForward, comboDigitColor_.get());
		}
	}

	Model::PostDraw();
}