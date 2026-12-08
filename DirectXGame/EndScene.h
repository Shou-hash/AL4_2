#pragma once
#include "BackgroundBox.h"
#include "CameraController.h"
#include "KamataEngine.h"
#include "LightingManager.h"
#include "ParticleSystem.h"
#include "Player.h"
#include "Skydome.h"
#include "StageManager.h"

/// <summary>
/// エンドシーンクラス（ゲーム画面と同じ背景・ステージを表示し、プレイヤーと敵は静止）
/// </summary>
class EndScene {
public:
	~EndScene();

	// 初期化（isClear = true なら GameClearBGM、false なら GameOverBGM を再生）
	void Initialize(bool isClear = false);

	// 更新
	void Update();

	// 描画
	void Draw();

	// ★ シーン終了フラグの取得
	bool IsFinished() const { return isFinished_; }

private:
	// ★ 追加: エンドシーン・リトライフォントのカメラ正面配置更新
	void UpdateEndUi();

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

	// カメラコントローラ（2番目の視点固定）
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

	// ★ 追加: エンドシーン・リトライフォント
	KamataEngine::Model* modelFontEndScene_ = nullptr;
	KamataEngine::Model* modelFontRetry_ = nullptr;
	KamataEngine::WorldTransform fontEndSceneTransform_;
	KamataEngine::WorldTransform fontRetryTransform_;
	float uiDistance_ = 16.0f;
	float endOffsetY_ = 2.6f;
	float endScale_ = 1.5f;
	float retryOffsetY_ = -2.8f;
	float retryScale_ = 1.0f;
	float blinkTimer_ = 0.0f;

	// ★ 追加: エンドBGMハンドル
	uint32_t endBgmHandle_ = UINT32_MAX;
	uint32_t endBgmVoiceHandle_ = UINT32_MAX;

	// シーン終了フラグ
	bool isFinished_ = false;
};