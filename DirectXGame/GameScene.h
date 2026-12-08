#pragma once
#include "3d/DebugCamera.h"
#include "BackgroundBox.h"
#include "CameraController.h"
#include "Collider.h"
#include "CollisionManager.h"
#include "EffectParticleSystem.h"
#include "Enemy.h"
#include "GameResult.h"
#include "KamataEngine.h"
#include "LightingManager.h"
#include "ParticleSystem.h"
#include "Player.h"
#include "Skydome.h"
#include "StageManager.h"
#include "MoonBoss.h"
#include <list>
#include <memory>

class GameScene {
public:
	~GameScene();

	// 初期化
	void Initialize();

	// 更新
	void Update();

	// 描画
	void Draw();

	/// <summary>
	/// 衝突判定と応答
	/// </summary>
	void CheckAllCollisions();

	// シーン終了フラグの取得
	bool IsFinished() const { return isFinished_; }

	// エンドシーンへ渡すリザルト情報の取得
	const GameResult& GetGameResult() const { return gameResult_; }

private:
	void CheckCollisionPair(Collider* colliderA, Collider* colliderB);
	void DrawSettingsWindow();
	void UpdateSettingsSignboard();
	void UpdateFontTabHud();
	void UpdateHpHud();

	// ★ 事前確保済み WorldTransform 配列を使って数字を描画（毎フレーム GPU リソース生成しない）
	void DrawNumber3D(
	    int32_t value, KamataEngine::WorldTransform* transforms, int maxDigits, const KamataEngine::Vector3& rightEndPos, float scale, float spacing, const KamataEngine::Vector3& frameRight,
	    const KamataEngine::Vector3& frameUp, const KamataEngine::Vector3& frameForward, KamataEngine::ObjectColor* color);

private:
	// 敵（全方位から次々出現する）
	std::list<Enemy*> enemies_;
	int32_t spawnTimer_ = 0;
	static inline const int32_t kSpawnInterval = 120;
	KamataEngine::Model* enemyModel_ = nullptr;
	KamataEngine::Model* enemyBulletModel_ = nullptr;
	uint32_t enemyTextureHandle_ = 0;
	uint32_t bomberTextureHandle_ = 0;
	uint32_t slowShooterTextureHandle_ = 0;

	KamataEngine::Camera camera_;

	Player* player_ = nullptr;
	uint32_t playerTex_ = 0;
	KamataEngine::Model* model_ = nullptr;

	// 右上に常時表示するPlayerのHP（white1x1.png の正方形5個）
	KamataEngine::WorldTransform hpSquareTransforms_[Player::kMaxHp];
	std::unique_ptr<KamataEngine::ObjectColor> hpSquareColor_;
	float hpHudDistance_ = 15.0f;
	float hpHudOffsetX_ = 10.2f;
	float hpHudOffsetY_ = 5.8f;
	float hpHudSize_ = 0.30f;
	float hpHudSpacing_ = 0.85f;

	// 0〜9数字3Dモデル（Resources/0 〜 Resources/9）
	KamataEngine::Model* modelDigits_[10] = {};
	static constexpr int kMaxHudDigits = 8;
	KamataEngine::WorldTransform comboDigitTransforms_[kMaxHudDigits];
	KamataEngine::WorldTransform timerDigitTransforms_[kMaxHudDigits];
	std::unique_ptr<KamataEngine::ObjectColor> comboDigitColor_;
	std::unique_ptr<KamataEngine::ObjectColor> timerDigitColor_;

	// コンボシステム＆生存時間＆撃破数集計
	GameResult gameResult_{};
	int32_t currentCombo_ = 0;
	int32_t comboTimer_ = 0;
	static constexpr int32_t kComboDurationFrames = 240;
	float comboPopScale_ = 1.0f;

	KamataEngine::DebugCamera* debugCamera_ = nullptr;
	bool isDebugCameraActive_ = false;

	KamataEngine::Input* input_ = nullptr;
	CollisionManager* collisionManager_ = nullptr;

	// 天球
	Skydome* skydome_ = nullptr;
	KamataEngine::Model* modelSkydome_ = nullptr;

	// レールカメラ
	CameraController* cameraController_ = nullptr;

	// ライティング / ステージ / 背景 / GPUパーティクル
	LightingManager* lighting_ = nullptr;
	StageManager* stage_ = nullptr;
	BackgroundBox* background_ = nullptr;
	ParticleSystem* rain_ = nullptr;
	EffectParticleSystem* effectParticles_ = nullptr;
	KamataEngine::Model* modelGalaxy_[3] = {};
	KamataEngine::Model* modelFrame_ = nullptr;
	KamataEngine::Model* modelStar_ = nullptr;
	KamataEngine::Model* modelMoon_ = nullptr;
	KamataEngine::Model* modelParticle_ = nullptr;

	// 設定看板用のワールド変換
	KamataEngine::WorldTransform settingsSignboardTransform_;
	float signboardDistance_ = 18.0f;
	float signboardOffsetY_ = 0.0f;
	float signboardScale_ = 0.35f;

	// 設定画面見出しフォントと左右切替矢印
	KamataEngine::Model* modelFontCamera_ = nullptr;
	KamataEngine::Model* modelArrow_ = nullptr;
	KamataEngine::WorldTransform fontCameraTransform_;
	KamataEngine::WorldTransform arrowTransforms_[2];
	float fontCameraScale_ = 1.2f;
	float fontCameraOffsetY_ = 4.2f;
	float arrowScale_ = 1.4f;
	float arrowOffsetX_ = 6.2f;
	float arrowOffsetY_ = -4.5f;

	// 操作説明ページ用フォント
	KamataEngine::Model* modelFontExplanation_ = nullptr;
	KamataEngine::WorldTransform fontExplanationTransform_;
	float fontExplanationScale_ = 1.2f;
	float fontExplanationOffsetY_ = 0.3f;

	// 選択中バーの左右両端に描画する操作説明フォント
	KamataEngine::Model* modelFontA_ = nullptr;
	KamataEngine::Model* modelFontD_ = nullptr;
	KamataEngine::WorldTransform fontATransform_;
	KamataEngine::WorldTransform fontDTransform_;
	float keyFontScale_ = 0.8f;
	float keyFontMargin_ = 0.35f;

	// 設定画面の上から下へのイージング演出とページ管理
	float settingsEaseT_ = 0.0f;
	float settingsDropHeight_ = 18.0f;
	int settingsPage_ = 0;

	// Tab設定画面用の上中下3つの長方形バー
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

	bool wasPlayerOnGround_ = false;
	bool isSettingsOpen_ = false;

	// ゲーム画面左上に常時表示するTABキー案内フォント
	KamataEngine::Model* modelFontTab_ = nullptr;
	KamataEngine::WorldTransform fontTabTransform_;
	float fontTabDistance_ = 15.0f;
	float fontTabOffsetX_ = -8.2f;
	float fontTabOffsetY_ = 4.6f;
	float fontTabScale_ = 0.75f;

	// シーン終了フラグ
	bool isFinished_ = false;

	KamataEngine::Audio* audio_ = nullptr;
	uint32_t gamePlayBgmHandle_ = UINT32_MAX;
	uint32_t gamePlayBgmVoiceHandle_ = UINT32_MAX;

	MoonBoss* moonBoss_ = nullptr;
};