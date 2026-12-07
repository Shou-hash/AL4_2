#pragma once
#include "3d/DebugCamera.h"
#include "AnimatedModel.h" // ★ 追加
#include "Collider.h"
#include "Kamataengine.h"
#include "PlayerBullet.h"
#include "StatusEffect.h"
#include <list>
#include <memory> // ★ 追加

class StageManager;
class Enemy;
class EnemyBullet;
class EffectParticleSystem;

class Player : public Collider {
public:
	~Player();

	void Initialize(KamataEngine::Model* model, uint32_t textureHandle);
	void Update();
	void UpdateMatrix();
	void Draw(KamataEngine::Camera* camera);

	KamataEngine::Vector3 GetWorldPosition() const override;
	void OnCollision() override;

	const std::list<PlayerBullet*>& GetBullets() const { return bullets_; }
	void SetStage(StageManager* stage) { stage_ = stage; }
	float GetScrollSpeed() const;
	void SetEnemies(const std::list<Enemy*>* enemies) { enemies_ = enemies; }
	void SetEffectParticleSystem(EffectParticleSystem* effectParticles) { effectParticles_ = effectParticles; }
	bool IsOnGround() const { return onGround_; }

	void ApplyStatus(StatusEffect effect, int32_t frames);
	void Knockback(const KamataEngine::Vector3& impulse);
	void SetLightGroup(const KamataEngine::LightGroup* lightGroup); // ★ 追加

	// ★ 追加: HP関連
	static constexpr int kMaxHp = 5;
	int GetHp() const { return hp_; }
	bool IsDead() const { return hp_ <= 0; }
	void TakeDamage(int amount = 1);

private:
	void Attack();
	void FireNormalBullet();
	void FireSkillBullet();

private:
	KamataEngine::WorldTransform worldTransform_;
	KamataEngine::Model* model_ = nullptr;
	uint32_t textureHandle_ = 0u;

	KamataEngine::Input* input_ = nullptr;
	std::list<PlayerBullet*> bullets_;
	StageManager* stage_ = nullptr;
	const std::list<Enemy*>* enemies_ = nullptr;
	EffectParticleSystem* effectParticles_ = nullptr;

	float velocityZ_ = 0.0f;
	bool onGround_ = false;

	bool prevLeftMouse_ = false;
	bool prevRightMouse_ = false;
	int32_t skillCooldown_ = 0;
	bool skillCurveRight_ = true;

	int32_t slowTimer_ = 0;
	int32_t jumpSealTimer_ = 0;

	// ★ 追加: fish.glb 用
	std::unique_ptr<AnimatedModel> animModel_;
	uint32_t fishTextureHandle_ = 0u;
	bool isAnimModelReady_ = false;

	int hp_ = kMaxHp;
	int32_t invincibleTimer_ = 0;
};