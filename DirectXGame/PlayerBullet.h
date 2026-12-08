#pragma once
#include "3d/Model.h"
#include "3d/WorldTransform.h"
#include "Collider.h"
#include "KamataEngine.h"
#include <d3d12.h>
#include <wrl.h>

class EffectParticleSystem;

class PlayerBullet : public Collider {
public:
	virtual ~PlayerBullet() = default;

	static const int32_t kLifeTime = 60 * 5;

	// ★ 独自シェーダ・PSOの静的初期化／終了（GameScene で呼ぶ）
	static void StaticInitialize();
	static void StaticFinalize();

	void Initialize(KamataEngine::Model* model, const KamataEngine::Vector3& position, const KamataEngine::Vector3& velocity);
	void SetEffectParticleSystem(EffectParticleSystem* effectParticles) { effectParticles_ = effectParticles; }

	virtual void Update();
	void Draw(const KamataEngine::Camera& camera);

	bool IsDead() const { return isDead_; }

	void OnCollision() override;
	KamataEngine::Vector3 GetWorldPosition() const override;

protected:
	KamataEngine::WorldTransform worldTransform_;
	KamataEngine::Model* model_ = nullptr;
	uint32_t textureHandle_ = 0u;
	EffectParticleSystem* effectParticles_ = nullptr;

	KamataEngine::Vector3 velocity_;
	int32_t deathTimer_ = kLifeTime;
	bool isDead_ = false;
	float elapsedTime_ = 0.0f;
	int32_t trailTimer_ = 0;

private:
	struct BulletVertex {
		KamataEngine::Vector4 position;
		KamataEngine::Vector2 texcoord;
		KamataEngine::Vector3 normal;
	};
	struct BulletCBData {
		KamataEngine::Matrix4x4 wvp;
		KamataEngine::Vector4 color;
		float time;
		float pad[3];
	};

	Microsoft::WRL::ComPtr<ID3D12Resource> constBuffer_;
	BulletCBData* constMap_ = nullptr;

	static Microsoft::WRL::ComPtr<ID3D12RootSignature> sRootSignature_;
	static Microsoft::WRL::ComPtr<ID3D12PipelineState> sPipelineState_;
	static Microsoft::WRL::ComPtr<ID3D12Resource> sVertexBuffer_;
	static D3D12_VERTEX_BUFFER_VIEW sVbView_;
};