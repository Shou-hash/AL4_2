#pragma once
#include "BackgroundBox.h"
#include "CameraController.h"
#include "KamataEngine.h"
#include "LightingManager.h"
#include "ParticleSystem.h"
#include "Player.h"
#include "Skydome.h"
#include "StageManager.h"
#include <memory>

/// <summary>
/// タイトルシーンクラス（ゲーム画面と同じ背景・ステージを表示し、プレイヤーと敵は静止）
/// </summary>
class TitleScene {
public:
	~TitleScene();

	// 初期化
	void Initialize();

	// 更新
	void Update();

	// 描画
	void Draw();

	// ★ シーン終了フラグの取得
	bool IsFinished() const { return isFinished_; }

private:
	// タイトルロゴ・SPACEフォントのカメラ正面配置更新
	void UpdateTitleUi();
	// 設定看板および関連UIの更新
	void UpdateSettingsSignboard();
	// 左上TAB案内フォントの更新
	void UpdateFontTabHud();

private:
	KamataEngine::Camera camera_;
	KamataEngine::Input* input_ = nullptr;
	KamataEngine::Audio* audio_ = nullptr;

	// プレイヤー（静止表示用）
	Player* player_ = nullptr;
	uint32_t playerTex_ = 0;
	KamataEngine::Model* model_ = nullptr;

	// 天球
	Skydome* skydome_ = nullptr;
	KamataEngine::Model* modelSkydome_ = nullptr;

	// カメラコントローラ
	CameraController* cameraController_ = nullptr;

	// ライティング / ステージ / 背景 / GPUパーティクル
	LightingManager* lighting_ = nullptr;
	StageManager* stage_ = nullptr;
	BackgroundBox* background_ = nullptr;
	ParticleSystem* rain_ = nullptr;
	KamataEngine::Model* modelGalaxy_[3] = {};
	KamataEngine::Model* modelFrame_ = nullptr;
	KamataEngine::Model* modelStar_ = nullptr;
	KamataEngine::Model* modelMoon_ = nullptr;
	KamataEngine::Model* modelParticle_ = nullptr;

	// タイトルフォント・SPACEフォント
	KamataEngine::Model* modelTitleFont_ = nullptr;
	KamataEngine::Model* modelFontSpace_ = nullptr;
	KamataEngine::WorldTransform titleFontTransform_;
	KamataEngine::WorldTransform fontSpaceTransform_;
	float uiDistance_ = 16.0f;
	float titleOffsetY_ = 2.6f;
	float titleScale_ = 1.6f;
	float spaceOffsetY_ = -2.8f;
	float spaceScale_ = 1.0f;
	float blinkTimer_ = 0.0f;

	// ★ 設定看板用のワールド変換（GameSceneと同一）
	KamataEngine::WorldTransform settingsSignboardTransform_;
	float signboardDistance_ = 18.0f;
	float signboardOffsetY_ = 0.0f;
	float signboardScale_ = 0.35f;

	// ★ 設定画面見出しフォントと左右切替矢印
	KamataEngine::Model* modelFontCamera_ = nullptr;
	KamataEngine::Model* modelArrow_ = nullptr;
	KamataEngine::WorldTransform fontCameraTransform_;
	KamataEngine::WorldTransform arrowTransforms_[2];
	float fontCameraScale_ = 1.2f;
	float fontCameraOffsetY_ = 4.2f;
	float arrowScale_ = 1.4f;
	float arrowOffsetX_ = 6.2f;
	float arrowOffsetY_ = -4.5f;

	// ★ 操作説明ページ用フォント
	KamataEngine::Model* modelFontExplanation_ = nullptr;
	KamataEngine::WorldTransform fontExplanationTransform_;
	float fontExplanationScale_ = 1.2f;
	float fontExplanationOffsetY_ = 0.3f;

	// ★ 選択中バーの左右両端に描画する操作説明フォント
	KamataEngine::Model* modelFontA_ = nullptr;
	KamataEngine::Model* modelFontD_ = nullptr;
	KamataEngine::WorldTransform fontATransform_;
	KamataEngine::WorldTransform fontDTransform_;
	float keyFontScale_ = 0.8f;
	float keyFontMargin_ = 0.35f;

	// ★ 設定画面の上から下へのイージング演出とページ管理
	float settingsEaseT_ = 0.0f;
	float settingsDropHeight_ = 18.0f;
	int settingsPage_ = 0;

	// ★ Tab設定画面用の上中下3つの長方形バー
	KamataEngine::Model* settingsBarModel_ = nullptr;
	uint32_t settingsBarTexture_ = 0;
	KamataEngine::WorldTransform settingsBarTransforms_[3];
	std::unique_ptr<KamataEngine::ObjectColor> settingsBarColors_[3];
	int selectedBarIndex_ = 0;
	float barWidth_ = 8.0f;
	float barHeight_ = 0.45f;
	float barDepth_ = 0.1f;
	float barSpacing_ = 2.4f;
	float barDistance_ = 16.0f;

	bool isSettingsOpen_ = false;

	// ★ 左上に常時表示するTABキー案内フォント
	KamataEngine::Model* modelFontTab_ = nullptr;
	KamataEngine::WorldTransform fontTabTransform_;
	float fontTabDistance_ = 15.0f;
	float fontTabOffsetX_ = -8.2f;
	float fontTabOffsetY_ = 4.6f;
	float fontTabScale_ = 0.75f;

	// タイトルBGMハンドル
	uint32_t titleBgmHandle_ = UINT32_MAX;
	uint32_t titleBgmVoiceHandle_ = UINT32_MAX;

	// シーン終了フラグ
	bool isFinished_ = false;
};