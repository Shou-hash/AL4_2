#pragma once
#include "3d/AxisIndicator.h"
#include "3d/DebugCamera.h"
#include "Collider.h"
#include "EnemyBullet.h"
#include "TimedCall.h"
#include <KamataEngine.h>
#include <d3d12.h>
#include <functional>
#include <list>
#include <memory>
#include <wrl.h>

class Player;
class BaseEnemyState;
class EffectParticleSystem;

enum class EnemyType {
	Normal,
	Bomber,
	SlowShooter,
	SealShooter,
};

class Enemy : public Collider {
public:
	static const uint32_t kFireInterval = 60;

	// ★ 追加: 半透明シールドシェーダPSOの初期化・解放
	static void StaticInitialize();
	static void StaticFinalize();

	~Enemy();

	void Initialize(KamataEngine::Model* model, KamataEngine::Model* bulletModel, Player* player, const KamataEngine::Vector3& position, EnemyType type = EnemyType::Normal);
	void Update();
	void Draw(const KamataEngine::Camera& camera);
	void ChangeState(BaseEnemyState* newState);

	void InitializeApproachPhase();
	void FireAndReset();
	void ClearTimedCalls();
	void Fire();

	void SetPlayer(Player* player) { player_ = player; }
	Player* GetPlayer() const { return player_; }
	void SetEffectParticleSystem(EffectParticleSystem* effectParticles) { effectParticles_ = effectParticles; }

	EnemyType GetType() const { return type_; }
	float GetBaseScale() const { return baseScale_; }
	float GetApproachSpeed() const;
	float GetLeaveDistance() const;

	void SetFuseFlash(float flashT);
	void Explode();

	bool IsDead() const { return isDead_; }
	bool IsDefeatedByPlayer() const { return isDefeatedByPlayer_; }

	// 月ボスから付与される「1回攻撃無効化シールド」
	void ApplyShield();
	bool HasShield() const { return hasShield_; }

	void OnCollision() override;
	KamataEngine::Vector3 GetWorldPosition() const override;

	const std::list<EnemyBullet*>& GetBullets() const { return bullets_; }
	KamataEngine::WorldTransform& GetWorldTransform() { return worldTransform_; }

	void OnHitByPlayerBullet() {
		if (hasShield_) {
			BreakShield();
			return;
		}
		isDead_ = true;
		isDefeatedByPlayer_ = true;
	}

	bool IsFusing() const { return isFusing_; }
	void StartFuse() { isFusing_ = true; }

private:
	void BreakShield();
	void DrawShield(const KamataEngine::Camera& camera);

private:
	struct ShieldConstantBuffer {
		KamataEngine::Matrix4x4 world;
		KamataEngine::Matrix4x4 viewProjection;
		KamataEngine::Vector4 baseColor;
		KamataEngine::Vector4 rimColor;
		float time;
		float castProgress;
		float flashAmount;
		float seed;
	};

	static Microsoft::WRL::ComPtr<ID3D12RootSignature> sShieldRootSignature_;
	static Microsoft::WRL::ComPtr<ID3D12PipelineState> sShieldPipelineState_;

	KamataEngine::WorldTransform worldTransform_;
	KamataEngine::Model* model_ = nullptr;
	KamataEngine::Model* bulletModel_ = nullptr;
	std::unique_ptr<KamataEngine::ObjectColor> objectColor_;
	KamataEngine::Vector4 baseColor_ = {1.0f, 1.0f, 1.0f, 1.0f};
	float rotSpeedZ_ = 0.03f;
	BaseEnemyState* state_ = nullptr;

	Player* player_ = nullptr;

	bool isDead_ = false;
	bool isDefeatedByPlayer_ = false;
	bool exploded_ = false;

	// シールド用パラメータ
	bool hasShield_ = false;
	float shieldTime_ = 0.0f;
	float shieldCastProgress_ = 1.0f;
	float shieldFlash_ = 0.0f;
	float shieldSeed_ = 0.0f;
	Microsoft::WRL::ComPtr<ID3D12Resource> shieldConstantBuffer_;

	EnemyType type_ = EnemyType::Normal;
	float baseScale_ = 1.0f;
	uint32_t fireInterval_ = kFireInterval;
	EffectParticleSystem* effectParticles_ = nullptr;

	std::list<EnemyBullet*> bullets_;
	std::list<TimedCall*> timedCalls_;

	bool isFusing_ = false;
	uint32_t enemyAttackSeHandle_ = 0u;
};