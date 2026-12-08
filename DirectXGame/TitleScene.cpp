#define NOMINMAX
#include "TitleScene.h"
#include "3d/AxisIndicator.h"
#include <algorithm>
#include <cmath>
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

TitleScene::~TitleScene() {
	if (audio_ && titleBgmVoiceHandle_ != UINT32_MAX) {
		audio_->StopWave(titleBgmVoiceHandle_);
		titleBgmVoiceHandle_ = UINT32_MAX;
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
	delete modelTitleFont_;
	delete modelFontSpace_;

	// ★ 設定看板関連モデルの解放
	delete modelFontCamera_;
	delete modelFontExplanation_;
	delete modelArrow_;
	delete modelFontA_;
	delete modelFontD_;
	delete modelFontTab_;
	delete settingsBarModel_;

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

	// カメラコントローラの生成と初期化（初期視点: ThirdPerson）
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

	// TitleFont.obj と FontSPACE.obj の読み込み・初期化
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

	// ★ 設定看板用フォント・矢印・バーの読み込みと初期化（GameSceneと同一）
	modelFontCamera_ = Model::CreateFromOBJ("FontCamera");
	modelFontExplanation_ = Model::CreateFromOBJ("FontExplanation");
	modelArrow_ = Model::CreateFromOBJ("Arrow");
	modelFontA_ = Model::CreateFromOBJ("A");
	modelFontD_ = Model::CreateFromOBJ("D");
	modelFontTab_ = Model::CreateFromOBJ("FontTAB");
	if (modelFontTab_) {
		lighting_->Apply(modelFontTab_);
	}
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

	fontTabTransform_.Initialize();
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
	selectedBarIndex_ = static_cast<int>(cameraController_->GetMode());
	isSettingsOpen_ = false;
	settingsEaseT_ = 0.0f;
	settingsPage_ = 0;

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

void TitleScene::UpdateFontTabHud() {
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

void TitleScene::UpdateSettingsSignboard() {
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

void TitleScene::Update() {
	// ★ TAB / ESC で設定看板の開閉
	if (input_->TriggerKey(DIK_TAB) || input_->TriggerKey(DIK_ESCAPE)) {
		isSettingsOpen_ = !isSettingsOpen_;
		if (isSettingsOpen_) {
			settingsPage_ = 0;
			selectedBarIndex_ = static_cast<int>(cameraController_->GetMode());
		}
	}

	constexpr float kEaseSpeed = 1.0f / 22.0f;
	if (isSettingsOpen_) {
		settingsEaseT_ = std::min(1.0f, settingsEaseT_ + kEaseSpeed);
	} else {
		settingsEaseT_ = std::max(0.0f, settingsEaseT_ - kEaseSpeed);
	}

	// ★ 設定看板が開いている間は操作を受け付け、SPACEでのゲーム開始をブロック
	if (isSettingsOpen_) {
		if (input_->TriggerKey(DIK_LEFT) || input_->TriggerKey(DIK_RIGHT)) {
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
	} else if (settingsEaseT_ <= 0.0f) {
		// 設定看板が完全に閉じている時のみ SPACE キーでゲームシーンへ遷移
		if (input_->TriggerKey(DIK_SPACE)) {
			isFinished_ = true;
		}
	}

	// プレイヤーを動かさないため UpdateMatrix のみ実行
	player_->UpdateMatrix();

	// カメラ更新（設定操作や1/2/3キーで切り替えた視点にも追従する）
	cameraController_->Update();
	camera_.matView = cameraController_->GetCamera().matView;
	camera_.matProjection = cameraController_->GetCamera().matProjection;
	camera_.TransferMatrix();

	// タイトルロゴ・SPACEフォント・設定看板・TAB案内の配置更新
	UpdateTitleUi();
	UpdateSettingsSignboard();
	UpdateFontTabHud();

	// 天球・ステージ・ライティング・背景の更新（プレイヤー位置基準で配置）
	Vector3 playerPos = player_->GetWorldPosition();
	skydome_->SetPosition({0.0f, 0.0f, playerPos.z});
	skydome_->Update();
	stage_->Update(playerPos.z, playerPos.y);
	lighting_->Update(playerPos);
	background_->Update(playerPos, lighting_->GetLightGroup());
	lighting_->SetMoonLightPosition(background_->GetMoonCenterWorldPosition());
}

void TitleScene::Draw() {
	Model::PreDraw();

	skydome_->Draw();
	background_->Draw(camera_);
	stage_->Draw(camera_);
	player_->Draw(&camera_);

	Model::PostDraw();

	// GPUパーティクル（雨）
	rain_->Draw(camera_, player_->GetWorldPosition());

	// タイトルUI・設定看板・TAB案内を最前面に描画
	Model::PreDraw(Model::CullingMode::kNone);

	// タイトルロゴ・SPACE表示（設定看板が完全に閉じている時のみ表示して重なりを防止）
	if (!isSettingsOpen_ && settingsEaseT_ <= 0.0f) {
		if (modelTitleFont_) {
			modelTitleFont_->Draw(titleFontTransform_, camera_);
		}
		if (modelFontSpace_) {
			modelFontSpace_->Draw(fontSpaceTransform_, camera_);
		}
	}

	// 設定看板（開閉中〜表示中）
	if (isSettingsOpen_ || settingsEaseT_ > 0.0f) {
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
	}

	// 左上TAB案内フォント
	if (modelFontTab_) {
		modelFontTab_->Draw(fontTabTransform_, camera_);
	}

	Model::PostDraw();
}