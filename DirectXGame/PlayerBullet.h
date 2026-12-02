#pragma once
#include "3d/Model.h"
#include "3d/WorldTransform.h"
#include "Collider.h"
#include "KamataEngine.h"

class EffectParticleSystem;

/// <summary>
/// 自キャラの弾（Colliderを継承）
/// </summary>
class PlayerBullet : public Collider {
public:
	virtual ~PlayerBullet() = default;

	// 寿命<frm>
	static const int32_t kLifeTime = 60 * 5;

	/// <summary>
	/// 初期化
	/// </summary>
	void Initialize(KamataEngine::Model* model, const KamataEngine::Vector3& position, const KamataEngine::Vector3& velocity);

	// 命中パーティクル発生用のエフェクトシステムを設定
	void SetEffectParticleSystem(EffectParticleSystem* effectParticles) { effectParticles_ = effectParticles; }

	/// <summary>
	/// 更新
	/// </summary>
	virtual void Update();

	/// <summary>
	/// 描画
	/// </summary>
	void Draw(const KamataEngine::Camera& camera);

	// デスフラグの getter
	bool IsDead() const { return isDead_; }

	// ★ Colliderの関数をオーバーライド
	void OnCollision() override;
	KamataEngine::Vector3 GetWorldPosition() const override;

protected: // スキル弾(SkillBullet)が派生して使う
	KamataEngine::WorldTransform worldTransform_;
	KamataEngine::Model* model_ = nullptr;
	uint32_t textureHandle_ = 0u;
	EffectParticleSystem* effectParticles_ = nullptr;

	// 速度
	KamataEngine::Vector3 velocity_;

	// デスタイマー
	int32_t deathTimer_ = kLifeTime;

	// デスフラグ
	bool isDead_ = false;
};