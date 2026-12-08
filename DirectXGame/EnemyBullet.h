#pragma once
#include "3d/Model.h"
#include "3d/WorldTransform.h"
#include "Collider.h"
#include "KamataEngine.h"
#include "StatusEffect.h"
#include <d3d12.h>
#include <wrl.h>

class Player;
class EffectParticleSystem;

/// <summary>
/// 敵の弾（半透明オーブ＋風の気流シェーダ＋星トレイル）
/// </summary>
class EnemyBullet : public Collider {
public:
	static const int32_t kLifeTime = 60 * 5;

	// ★ 共有シェーダパイプラインの初期化・解放（GameSceneのInitialize/デストラクタで1回呼ぶ）
	static void StaticInitialize();
	static void StaticFinalize();

	void Initialize(KamataEngine::Model* quadModel, const KamataEngine::Vector3& position, const KamataEngine::Vector3& velocity);
	void Update();
	// ★ 独自PSO（半透明ブレンド）で描画するため、Model::PreDraw()/PostDraw() の外で呼ぶ
	void Draw(const KamataEngine::Camera& camera);

	bool IsDead() const { return isDead_; }

	void SetPlayer(Player* player) { player_ = player; }
	void SetEffectParticleSystem(EffectParticleSystem* effectParticles) { effectParticles_ = effectParticles; }

	// 当たったプレイヤーに与える効果（弾の色も自動で黄色・オレンジ・うすい緑に変わる）
	void SetEffect(StatusEffect effect);
	StatusEffect GetEffect() const { return effect_; }

	void OnCollision() override;
	KamataEngine::Vector3 GetWorldPosition() const override;

private:
	struct OrbConstantBuffer {
		KamataEngine::Matrix4x4 world;
		KamataEngine::Matrix4x4 viewProjection;
		KamataEngine::Vector4 baseColor;
		KamataEngine::Vector3 glowColor;
		float time;
		float seed;
		float pad[3];
	};

	static Microsoft::WRL::ComPtr<ID3D12RootSignature> sRootSignature_;
	static Microsoft::WRL::ComPtr<ID3D12PipelineState> sPipelineState_;

	KamataEngine::WorldTransform worldTransform_;
	KamataEngine::Model* model_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> constantBuffer_;

	KamataEngine::Vector3 velocity_;
	int32_t deathTimer_ = kLifeTime;
	bool isDead_ = false;
	float time_ = 0.0f;
	float seed_ = 0.0f;
	int32_t trailSpawnCounter_ = 0;

	// ★ 追加: プレイヤーの周囲を回り続けるのを防ぐ追尾制御
	int32_t homingTimer_ = 0;
	bool isHomingActive_ = true;

	// 弾の色（デフォルトは黄色）
	KamataEngine::Vector3 orbColor_{1.00f, 0.88f, 0.18f};
	KamataEngine::Vector3 glowColor_{1.00f, 0.98f, 0.65f};
	float visualScale_ = 1.6f;

	Player* player_ = nullptr;
	EffectParticleSystem* effectParticles_ = nullptr;
	StatusEffect effect_ = StatusEffect::None;
};