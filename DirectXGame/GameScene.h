#pragma once
#include "3d/DebugCamera.h"
#include "AnimatedModel.h"
#include "BackgroundBox.h"
#include "CameraController.h" // RailCameraController.h を置き換え
#include "Collider.h"
#include "CollisionManager.h"
#include "EffectParticleSystem.h" // ★ 追加
#include "Enemy.h"
#include "KamataEngine.h"
#include "LightingManager.h"
#include "ParticleSystem.h"
#include "Player.h"
#include "Skydome.h"
#include "StageManager.h"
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

	// ★ シーン終了フラグの取得
	bool IsFinished() const { return isFinished_; }

private:
	/// <summary>
	/// コライダーペア間の衝突判定と応答
	/// </summary>
	void CheckCollisionPair(Collider* colliderA, Collider* colliderB);

	// ★ 追加: 設定画面（ImGui）の描画
	void DrawSettingsWindow();

	// ★ 追加: 設定看板（PictureFrame）および関連UIモデルの行列更新
	void UpdateSettingsSignboard();

	void UpdateFontTabHud(); // 左上TABキーHUDの行列更新

	void UpdateHpHud();      // ★ 追加: 右上HP正方形HUDの行列更新

	// ★ 追加: スキンアニメーションモデル用デバッグUI
	void DrawAnimatedModelImGui();

private:
	// 敵（全方位から次々出現する）
	std::list<Enemy*> enemies_;
	int32_t spawnTimer_ = 0;
	static inline const int32_t kSpawnInterval = 120;
	KamataEngine::Model* enemyModel_ = nullptr;       // ★ star1.obj を読み込み
	KamataEngine::Model* enemyBulletModel_ = nullptr; // ★ 追加: 敵弾用キューブモデル
	uint32_t enemyTextureHandle_ = 0;
	uint32_t bomberTextureHandle_ = 0;      // 自爆型
	uint32_t slowShooterTextureHandle_ = 0; // スロー弾型

	KamataEngine::Camera camera_;

	Player* player_ = nullptr;
	uint32_t playerTex_ = 0;
	KamataEngine::Model* model_ = nullptr;

	// ★ 追加: cgltf スキンアニメーションモデル
	std::unique_ptr<AnimatedModel> animModel_;
	KamataEngine::WorldTransform animModelTransform_;
	bool isAnimModelReady_ = false;
	int selectedAnimClip_ = 0;
	bool isAnimLoop_ = true;
	float animSpeed_ = 1.0f;

	// ★ 追加: 右上に常時表示するPlayerのHP（white1x1.png の正方形5個）
	KamataEngine::WorldTransform hpSquareTransforms_[Player::kMaxHp];
	std::unique_ptr<KamataEngine::ObjectColor> hpSquareColor_;
	float hpHudDistance_ = 15.0f; // カメラからの距離
	float hpHudOffsetX_ = 10.2f;   // 右端の基準Xオフセット（正の値で右へ）
	float hpHudOffsetY_ = 5.8f;   // 上端の基準Yオフセット（正の値で上へ）
	float hpHudSize_ = 0.30f;     // 正方形1辺の半サイズ
	float hpHudSpacing_ = 0.85f;  // 正方形同士の横間隔

	KamataEngine::DebugCamera* debugCamera_ = nullptr;
	bool isDebugCameraActive_ = false;

	KamataEngine::Input* input_ = nullptr;

	// 衝突マネージャ
	CollisionManager* collisionManager_ = nullptr;

	// 天球
	Skydome* skydome_ = nullptr;
	// 3Dモデル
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

	// ★ 追加: 設定看板用のワールド変換（modelFrame_ = PictureFrame を使用）
	KamataEngine::WorldTransform settingsSignboardTransform_;
	float signboardDistance_ = 18.0f; // カメラからの距離
	float signboardOffsetY_ = 0.0f;   // 上下位置オフセット
	float signboardScale_ = 0.35f;    // 看板の拡大率

	// ★ 追加: 設定画面見出しフォント（FontCamera.obj）と左右切替矢印（Arrow.obj）
	KamataEngine::Model* modelFontCamera_ = nullptr;
	KamataEngine::Model* modelArrow_ = nullptr;
	KamataEngine::WorldTransform fontCameraTransform_;
	KamataEngine::WorldTransform arrowTransforms_[2]; // 0: 左端, 1: 右端
	float fontCameraScale_ = 1.2f;
	float fontCameraOffsetY_ = 4.2f;
	float arrowScale_ = 1.4f;
	float arrowOffsetX_ = 6.2f;
	float arrowOffsetY_ = -4.5f;

	// ★ 追加: 操作説明ページ用フォント（FontExplanation.obj）
	KamataEngine::Model* modelFontExplanation_ = nullptr;
	KamataEngine::WorldTransform fontExplanationTransform_;
	float fontExplanationScale_ = 1.2f;
	float fontExplanationOffsetY_ = 0.3f;

	// ★ 追加: 選択中バーの左右両端に描画する操作説明フォント（A.obj / D.obj）
	KamataEngine::Model* modelFontA_ = nullptr;
	KamataEngine::Model* modelFontD_ = nullptr;
	KamataEngine::WorldTransform fontATransform_;
	KamataEngine::WorldTransform fontDTransform_;
	float keyFontScale_ = 0.8f;   // A / D モデルの拡大率
	float keyFontMargin_ = 0.35f; // 長方形の左右両端からの余白距離

	// ★ 追加: 設定画面の上から下へのイージング演出とページ管理
	float settingsEaseT_ = 0.0f;       // 0.0(非表示/上空) ～ 1.0(表示完了/定位置)
	float settingsDropHeight_ = 18.0f; // 出現開始時の上方向オフセット量
	int settingsPage_ = 0;             // 0: カメラの数値設定, 1: 操作説明

	// ★ 追加: Tab設定画面用の上中下3つの長方形バー（white1x1.png）
	KamataEngine::Model* settingsBarModel_ = nullptr;
	uint32_t settingsBarTexture_ = 0;
	KamataEngine::WorldTransform settingsBarTransforms_[3];
	std::unique_ptr<KamataEngine::ObjectColor> settingsBarColors_[3]; // ★ 追加: 薄いオレンジ色用
	int selectedBarIndex_ = 0;                                        // ★ 追加: 選択中のバー（0:上, 1:中, 2:下）
	float barWidth_ = 8.0f;                                           // バーの横幅
	float barHeight_ = 0.45f;                                         // バーの縦幅
	float barDepth_ = 0.1f;                                           // バーの厚み
	float barSpacing_ = 2.4f;                                         // 上中下の縦間隔
	float barDistance_ = 16.0f;                                       // カメラからの距離（看板より少し手前）

	// ★ 追加: プレイヤーの着地検知用フラグ
	bool wasPlayerOnGround_ = false;

	// ★ 追加: 設定画面の開閉フラグ（TAB / ESC または画面上のボタンで切り替え）
	bool isSettingsOpen_ = false;

	// ★ 追加: ゲーム画面左上に常時表示するTABキー案内フォント（FontTAB.obj）
	KamataEngine::Model* modelFontTab_ = nullptr;
	KamataEngine::WorldTransform fontTabTransform_;
	float fontTabDistance_ = 15.0f; // カメラからの距離
	float fontTabOffsetX_ = -8.2f;  // 画面左方向へのオフセット（負の値で左へ）
	float fontTabOffsetY_ = 4.6f;   // 画面上方向へのオフセット（正の値で上へ）
	float fontTabScale_ = 0.75f;    // 拡大率

	// シーン終了フラグ
	bool isFinished_ = false;

	KamataEngine::Audio* audio_ = nullptr;
	uint32_t gamePlayBgmHandle_ = UINT32_MAX;
	uint32_t gamePlayBgmVoiceHandle_ = UINT32_MAX;
};