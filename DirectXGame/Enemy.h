#pragma once
#include "3d/AxisIndicator.h"
#include "3d/DebugCamera.h"
#include "Collider.h"
#include "EnemyBullet.h"
#include "TimedCall.h"
#include <KamataEngine.h>
#include <functional>
#include <list>
#include <memory> // ★ 追加

// 自機クラスの前方宣言
class Player;
class BaseEnemyState;
class EffectParticleSystem;

// 敵の種類
enum class EnemyType {
	Normal,      // 通常: 自機狙いのホーミング弾を撃つ
	Bomber,      // 自爆: 高速で近づき、導火線のあとに爆発して爆風で自機を吹き飛ばす
	SlowShooter, // スロー弾: 当たると自機が遅くなる弾を撃つ
	SealShooter, // 封印弾: 当たるとジャンプできなくなる弾を撃つ
};

/// <summary>
/// 敵クラス（Colliderを継承）
/// </summary>
class Enemy : public Collider {
public:
	static const uint32_t kFireInterval = 60;

	~Enemy();

	// ★ bulletModel を追加（敵本体は star1.obj、弾は従来のキューブモデルを使用）
	void Initialize(KamataEngine::Model* model, KamataEngine::Model* bulletModel, Player* player, const KamataEngine::Vector3& position, EnemyType type = EnemyType::Normal);
	void Update();
	void Draw(const KamataEngine::Camera& camera);
	void ChangeState(BaseEnemyState* newState);

	void InitializeApproachPhase();
	void FireAndReset();
	void ClearTimedCalls();
	void Fire();

	// Player の Setter
	void SetPlayer(Player* player) { player_ = player; }
	Player* GetPlayer() const { return player_; }

	// 命中・爆発パーティクル用
	void SetEffectParticleSystem(EffectParticleSystem* effectParticles) { effectParticles_ = effectParticles; }

	// 種類ごとの設定（ステートが参照する）
	EnemyType GetType() const { return type_; }
	float GetBaseScale() const { return baseScale_; }
	float GetApproachSpeed() const; // 接近の速さ
	float GetLeaveDistance() const; // この距離まで近づいたら次のステートへ

	// ★ 追加: 導火線点滅（EnemyStateExplode から使用）
	void SetFuseFlash(float flashT);

	// 自爆（爆風で自機を吹き飛ばし、自分は消える）
	void Explode();

	// デスフラグ（撃破された/画面外へ離脱した）
	bool IsDead() const { return isDead_; }

	// ★ Colliderの関数をオーバーライド
	void OnCollision() override;
	KamataEngine::Vector3 GetWorldPosition() const override;

	// 敵弾リストを取得する getter（const参照渡し）
	const std::list<EnemyBullet*>& GetBullets() const { return bullets_; }

	KamataEngine::WorldTransform& GetWorldTransform() { return worldTransform_; }

	void OnHitByPlayerBullet() { isDead_ = true; }

	bool IsFusing() const { return isFusing_; }
	void StartFuse() { isFusing_ = true; }

private:
	KamataEngine::WorldTransform worldTransform_;
	KamataEngine::Model* model_ = nullptr;
	KamataEngine::Model* bulletModel_ = nullptr;                 // ★ 追加: 弾用モデル
	std::unique_ptr<KamataEngine::ObjectColor> objectColor_;     // ★ 追加: 種類別の色・発光調
	KamataEngine::Vector4 baseColor_ = {1.0f, 1.0f, 1.0f, 1.0f}; // ★ 追加: 種類ごとの基準カラー
	float rotSpeedZ_ = 0.03f;                                    // ★ 追加: Z軸回転速度
	BaseEnemyState* state_ = nullptr;

	// 自機キャラのポインタ（所有権は持たない）
	Player* player_ = nullptr;

	bool isDead_ = false;
	bool exploded_ = false;

	EnemyType type_ = EnemyType::Normal;
	float baseScale_ = 1.0f;
	uint32_t fireInterval_ = kFireInterval;
	EffectParticleSystem* effectParticles_ = nullptr;

	std::list<EnemyBullet*> bullets_;
	std::list<TimedCall*> timedCalls_;

	bool isFusing_ = false;

	uint32_t enemyAttackSeHandle_ = 0u;
};