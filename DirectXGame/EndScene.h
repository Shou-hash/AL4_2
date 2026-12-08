#pragma once
#include "BackgroundBox.h"
#include "CameraController.h"
#include "GameResult.h"
#include "KamataEngine.h"
#include "LightingManager.h"
#include "ParticleSystem.h"
#include "Player.h"
#include "Skydome.h"
#include "StageManager.h"
#include <memory>

/// <summary>
/// エンドシーンクラス（ゲーム画面と同じ背景・ステージを表示し、清算結果を表示）
/// </summary>
class EndScene {
public:
	~EndScene();

	void Initialize(bool isClear = false, const GameResult& result = GameResult{});
	void Update();
	void Draw();

	bool IsFinished() const { return isFinished_; }

private:
	void UpdateEndUi();

	// ★ 事前確保済み WorldTransform 配列を使って数字を描画
	void DrawNumber3D(
	    int32_t value, KamataEngine::WorldTransform* transforms, int maxDigits, const KamataEngine::Vector3& rightEndPos, float scale, float spacing, const KamataEngine::Vector3& frameRight,
	    const KamataEngine::Vector3& frameUp, const KamataEngine::Vector3& frameForward, KamataEngine::ObjectColor* color);

private:
	KamataEngine::Camera camera_;
	KamataEngine::Input* input_ = nullptr;
	KamataEngine::Audio* audio_ = nullptr;

	GameResult result_{};

	Player* player_ = nullptr;
	uint32_t playerTex_ = 0;
	KamataEngine::Model* model_ = nullptr;

	Skydome* skydome_ = nullptr;
	KamataEngine::Model* modelSkydome_ = nullptr;

	CameraController* cameraController_ = nullptr;

	LightingManager* lighting_ = nullptr;
	StageManager* stage_ = nullptr;
	BackgroundBox* background_ = nullptr;
	ParticleSystem* rain_ = nullptr;
	KamataEngine::Model* modelGalaxy_[3] = {};
	KamataEngine::Model* modelFrame_ = nullptr;
	KamataEngine::Model* modelStar_ = nullptr;
	KamataEngine::Model* modelMoon_ = nullptr;
	KamataEngine::Model* modelParticle_ = nullptr;

	KamataEngine::WorldTransform resultBoardTransform_;
	KamataEngine::Model* modelEnemyIcon_ = nullptr;
	KamataEngine::WorldTransform enemyIconTransforms_[4];
	std::unique_ptr<KamataEngine::ObjectColor> enemyIconColors_[4];

	KamataEngine::Model* modelDigits_[10] = {};
	static constexpr int kMaxResultDigits = 8;
	KamataEngine::WorldTransform killDigitTransforms_[4][kMaxResultDigits];
	KamataEngine::WorldTransform totalDigitTransforms_[kMaxResultDigits];
	KamataEngine::WorldTransform comboDigitTransforms_[kMaxResultDigits];
	KamataEngine::WorldTransform timeDigitTransforms_[kMaxResultDigits];

	std::unique_ptr<KamataEngine::ObjectColor> digitWhiteColor_;
	std::unique_ptr<KamataEngine::ObjectColor> digitGoldColor_;
	std::unique_ptr<KamataEngine::ObjectColor> digitCyanColor_;

	KamataEngine::Model* modelFontEndScene_ = nullptr;
	KamataEngine::Model* modelFontRetry_ = nullptr;
	KamataEngine::WorldTransform fontEndSceneTransform_;
	KamataEngine::WorldTransform fontRetryTransform_;
	float uiDistance_ = 16.0f;
	float endOffsetY_ = 4.6f;
	float endScale_ = 1.35f;
	float retryOffsetY_ = -4.6f;
	float retryScale_ = 0.95f;
	float blinkTimer_ = 0.0f;

	uint32_t endBgmHandle_ = UINT32_MAX;
	uint32_t endBgmVoiceHandle_ = UINT32_MAX;

	bool isFinished_ = false;
};