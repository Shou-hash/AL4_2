#define NOMINMAX
#include "Enemy.h"
#include "BaseEnemyState.h"
#include "CollisionConfig.h"
#include "EffectParticleSystem.h"
#include "EnemyStateApproach.h"
#include "EnemyStateExplode.h"
#include "Matrix4x4.h"
#include "Player.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <d3dcompiler.h>
#include <filesystem>

#pragma comment(lib, "d3dcompiler.lib")

using namespace KamataEngine;
using Microsoft::WRL::ComPtr;

ComPtr<ID3D12RootSignature> Enemy::sShieldRootSignature_;
ComPtr<ID3D12PipelineState> Enemy::sShieldPipelineState_;

namespace {
std::wstring ResolveShieldShaderPath(const std::wstring& fileName) {
	const std::wstring candidates[] = {L"Resources/shaders/" + fileName, L"shaders/" + fileName, fileName};
	for (const auto& path : candidates) {
		if (std::filesystem::exists(path)) {
			return path;
		}
	}
	return candidates[0];
}

ComPtr<ID3DBlob> CompileShieldShader(const std::wstring& fileName, const char* entry, const char* target) {
	std::wstring path = ResolveShieldShaderPath(fileName);
	ComPtr<ID3DBlob> blob;
	ComPtr<ID3DBlob> err;
	HRESULT hr = D3DCompileFromFile(path.c_str(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, entry, target, D3DCOMPILE_ENABLE_STRICTNESS, 0, &blob, &err);
	if (FAILED(hr)) {
		if (err) {
			OutputDebugStringA(static_cast<const char*>(err->GetBufferPointer()));
		}
		assert(false && "EnemyShield シェーダのコンパイルに失敗しました");
	}
	return blob;
}

inline Vector3 Normalize(const Vector3& v) {
	float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
	if (len != 0.0f) {
		return {v.x / len, v.y / len, v.z / len};
	}
	return {0.0f, 0.0f, 0.0f};
}
} // namespace

void Enemy::StaticInitialize() {
	if (sShieldPipelineState_) {
		return;
	}
	ID3D12Device* device = DirectXCommon::GetInstance()->GetDevice();

	CD3DX12_ROOT_PARAMETER param;
	param.InitAsConstantBufferView(0); // b0: ShieldConstant

	CD3DX12_ROOT_SIGNATURE_DESC rsDesc(1, &param, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);
	ComPtr<ID3DBlob> rsBlob;
	ComPtr<ID3DBlob> errBlob;
	HRESULT hr = D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1_0, &rsBlob, &errBlob);
	assert(SUCCEEDED(hr));
	hr = device->CreateRootSignature(0, rsBlob->GetBufferPointer(), rsBlob->GetBufferSize(), IID_PPV_ARGS(&sShieldRootSignature_));
	assert(SUCCEEDED(hr));

	ComPtr<ID3DBlob> vs = CompileShieldShader(L"EnemyShield.VS.hlsl", "main", "vs_5_1");
	ComPtr<ID3DBlob> ps = CompileShieldShader(L"EnemyShield.PS.hlsl", "main", "ps_5_1");

	D3D12_INPUT_ELEMENT_DESC layout[] = {
	    {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
	    {"NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
	    {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
	};

	D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
	pso.pRootSignature = sShieldRootSignature_.Get();
	pso.VS = CD3DX12_SHADER_BYTECODE(vs.Get());
	pso.PS = CD3DX12_SHADER_BYTECODE(ps.Get());

	pso.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	D3D12_RENDER_TARGET_BLEND_DESC& rt = pso.BlendState.RenderTarget[0];
	rt.BlendEnable = TRUE;
	rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
	rt.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
	rt.BlendOp = D3D12_BLEND_OP_ADD;
	rt.SrcBlendAlpha = D3D12_BLEND_ONE;
	rt.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
	rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
	rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

	pso.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
	pso.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
	pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;

	pso.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
	pso.DepthStencilState.DepthEnable = TRUE;
	pso.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;

	pso.InputLayout = {layout, _countof(layout)};
	pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	pso.NumRenderTargets = 1;
	pso.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
	pso.DSVFormat = DXGI_FORMAT_D32_FLOAT;
	pso.SampleDesc.Count = 1;

	hr = device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(&sShieldPipelineState_));
	assert(SUCCEEDED(hr));
	(void)hr;
}

void Enemy::StaticFinalize() {
	sShieldPipelineState_.Reset();
	sShieldRootSignature_.Reset();
}

Enemy::~Enemy() {
	delete state_;
	ClearTimedCalls();
	for (EnemyBullet* bullet : bullets_) {
		delete bullet;
	}
	bullets_.clear();
}

void Enemy::Initialize(Model* model, Model* bulletModel, Player* player, const Vector3& position, EnemyType type) {
	assert(model);
	assert(bulletModel);
	assert(player);
	model_ = model;
	bulletModel_ = bulletModel;
	player_ = player;

	StaticInitialize();

	ID3D12Device* device = DirectXCommon::GetInstance()->GetDevice();
	UINT cbSize = (sizeof(ShieldConstantBuffer) + 255) & ~255u;
	CD3DX12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE_UPLOAD);
	CD3DX12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Buffer(cbSize);
	HRESULT hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&shieldConstantBuffer_));
	assert(SUCCEEDED(hr));
	(void)hr;
	shieldSeed_ = static_cast<float>(rand()) / RAND_MAX * 10.0f;

	worldTransform_.Initialize();
	worldTransform_.translation_ = position;

	objectColor_ = std::make_unique<ObjectColor>();
	objectColor_->Initialize();

	type_ = type;
	switch (type_) {
	case EnemyType::Bomber:
		baseScale_ = 0.55f;
		baseColor_ = {1.0f, 0.25f, 0.15f, 1.0f};
		rotSpeedZ_ = 0.10f;
		break;
	case EnemyType::SlowShooter:
		baseScale_ = 0.85f;
		baseColor_ = {0.35f, 0.78f, 1.0f, 1.0f};
		rotSpeedZ_ = 0.025f;
		fireInterval_ = 90;
		break;
	case EnemyType::SealShooter:
		baseScale_ = 0.95f;
		baseColor_ = {0.88f, 0.35f, 1.0f, 1.0f};
		rotSpeedZ_ = -0.035f;
		fireInterval_ = 90;
		break;
	default: // EnemyType::Normal
		baseScale_ = 0.65f;
		baseColor_ = {1.0f, 0.92f, 0.45f, 1.0f};
		rotSpeedZ_ = 0.03f;
		fireInterval_ = kFireInterval;
		break;
	}

	objectColor_->SetColor(baseColor_);
	worldTransform_.scale_ = {baseScale_, baseScale_, baseScale_};

	if (type_ == EnemyType::Bomber) {
		SetRadius(1.4f);
	} else {
		SetRadius(2.0f * baseScale_);
	}

	SetCollisionAttribute(kCollisionAttributeEnemy);
	SetCollisionMask(~kCollisionAttributeEnemy);

	InitializeApproachPhase();

	enemyAttackSeHandle_ = Audio::GetInstance()->LoadWave("Sound/EnemyAttack.mp3");
}

void Enemy::SetFuseFlash(float flashT) {
	if (!objectColor_) {
		return;
	}
	Vector4 flashColor = {baseColor_.x + (1.0f - baseColor_.x) * flashT, baseColor_.y + (1.0f - baseColor_.y) * flashT, baseColor_.z + (1.0f - baseColor_.z) * flashT, 1.0f};
	objectColor_->SetColor(flashColor);
}

Vector3 Enemy::GetWorldPosition() const {
	Vector3 worldPos;
	worldPos.x = worldTransform_.matWorld_.m[3][0];
	worldPos.y = worldTransform_.matWorld_.m[3][1];
	worldPos.z = worldTransform_.matWorld_.m[3][2];
	return worldPos;
}

void Enemy::InitializeApproachPhase() {
	ChangeState(new EnemyStateApproach(this));

	if (type_ != EnemyType::Bomber) {
		FireAndReset();
	}
}

void Enemy::FireAndReset() {
	timedCalls_.push_back(new TimedCall(
	    [this]() {
		    Fire();
		    FireAndReset();
	    },
	    fireInterval_));
}

void Enemy::Fire() {
	assert(model_);
	assert(player_);

	const float kBulletSpeed = 0.5f;

	Vector3 playerPos = player_->GetWorldPosition();
	Vector3 enemyPos = GetWorldPosition();

	Vector3 diff = {playerPos.x - enemyPos.x, playerPos.y - enemyPos.y, playerPos.z - enemyPos.z};
	Vector3 dir = Normalize(diff);

	Vector3 velocity = {dir.x * kBulletSpeed, dir.y * kBulletSpeed, dir.z * kBulletSpeed};

	EnemyBullet* newBullet = new EnemyBullet();
	newBullet->Initialize(bulletModel_, enemyPos, velocity);
	newBullet->SetPlayer(player_);
	newBullet->SetEffectParticleSystem(effectParticles_);

	if (type_ == EnemyType::SlowShooter) {
		newBullet->SetEffect(StatusEffect::Slow);
	} else if (type_ == EnemyType::SealShooter) {
		newBullet->SetEffect(StatusEffect::JumpSeal);
	}

	newBullet->SetCollisionAttribute(kCollisionAttributeEnemy);
	newBullet->SetCollisionMask(~kCollisionAttributeEnemy);

	bullets_.push_back(newBullet);

	Audio::GetInstance()->PlayWave(enemyAttackSeHandle_, false, 0.5f);
}

void Enemy::ClearTimedCalls() {
	for (TimedCall* timedCall : timedCalls_) {
		delete timedCall;
	}
	timedCalls_.clear();
}

void Enemy::ApplyShield() {
	hasShield_ = true;
	shieldCastProgress_ = 0.0f;
	shieldFlash_ = 1.0f;
}

void Enemy::BreakShield() {
	if (!hasShield_) {
		return;
	}
	hasShield_ = false;
	if (effectParticles_) {
		effectParticles_->EmitShieldBreak(GetWorldPosition());
	}
}

void Enemy::Update() {
	timedCalls_.remove_if([](TimedCall* timedCall) {
		if (timedCall->IsFinished()) {
			delete timedCall;
			return true;
		}
		return false;
	});

	for (TimedCall* timedCall : timedCalls_) {
		timedCall->Update();
	}

	bullets_.remove_if([](EnemyBullet* bullet) {
		if (bullet->IsDead()) {
			delete bullet;
			return true;
		}
		return false;
	});

	if (state_ != nullptr) {
		state_->Update();
	}

	if (hasShield_) {
		shieldTime_ += 1.0f / 60.0f;
		shieldCastProgress_ = std::min(1.0f, shieldCastProgress_ + 1.0f / 30.0f);
		shieldFlash_ = std::max(0.0f, shieldFlash_ - 0.05f);
	}

	// 自機から遠く離れたら消す（離脱した敵の掃除：撃破扱いにはしない）
	{
		const float kDespawnDistance = 50.0f;
		Vector3 pp = player_->GetWorldPosition();
		float dx = worldTransform_.translation_.x - pp.x;
		float dz = worldTransform_.translation_.z - pp.z;
		if (dx * dx + dz * dz > kDespawnDistance * kDespawnDistance) {
			isDead_ = true;
		}
	}

	worldTransform_.rotation_.y += rotSpeedZ_;
	const float c = std::cos(worldTransform_.rotation_.y);
	const float s = std::sin(worldTransform_.rotation_.y);
	const Vector3& sc = worldTransform_.scale_;

	worldTransform_.matWorld_ = {
	    sc.x * c, 0.0f, sc.x * s, 0.0f, 0.0f, sc.y, 0.0f, 0.0f, sc.z * -s, 0.0f, sc.z * c, 0.0f, worldTransform_.translation_.x, worldTransform_.translation_.y, worldTransform_.translation_.z, 1.0f};
	worldTransform_.TransferMatrix();

	if (type_ == EnemyType::Bomber) {
		SetRadius(2.0f * worldTransform_.scale_.x);
	}

	for (EnemyBullet* bullet : bullets_) {
		bullet->Update();
	}
}

void Enemy::OnCollision() {
	// CollisionManager 経由での衝突時、シールドがあれば1回だけ無効化して消滅を防ぐ
	if (hasShield_) {
		BreakShield();
		return;
	}
	isDead_ = true;
	isDefeatedByPlayer_ = true;
}

float Enemy::GetApproachSpeed() const {
	switch (type_) {
	case EnemyType::Bomber:
		return 0.4f;
	case EnemyType::SlowShooter:
	case EnemyType::SealShooter:
		return 0.12f;
	default:
		return 0.1f;
	}
}

float Enemy::GetLeaveDistance() const { return type_ == EnemyType::Bomber ? 5.0f : 5.0f; }

void Enemy::Explode() {
	if (exploded_) {
		return;
	}
	exploded_ = true;
	isDead_ = true;

	const float kBlastRadius = 9.5f;
	const float kKnockback = 12.0f;

	const Vector3 ep = worldTransform_.translation_;

	if (player_) {
		const Vector3 pp = player_->GetWorldPosition();
		Vector3 diff = {pp.x - ep.x, pp.y - ep.y, pp.z - ep.z};
		float dist = std::sqrt(diff.x * diff.x + diff.y * diff.y + diff.z * diff.z);
		if (dist <= kBlastRadius) {
			float len = std::sqrt(diff.x * diff.x + diff.z * diff.z);
			Vector3 dir = len > 0.001f ? Vector3{diff.x / len, 0.0f, diff.z / len} : Vector3{1.0f, 0.0f, 0.0f};
			player_->TakeDamage(1);
			player_->Knockback({dir.x * kKnockback, 0.0f, dir.z * kKnockback});
			player_->ApplyStatus(StatusEffect::Slow, 120);
		}
	}

	if (effectParticles_) {
		effectParticles_->EmitBulletHit(ep);
	}

	Audio::GetInstance()->PlayWave(enemyAttackSeHandle_, false, 0.5f);
}

void Enemy::DrawShield(const Camera& camera) {
	if (!hasShield_ || !sShieldPipelineState_ || !bulletModel_ || !shieldConstantBuffer_) {
		return;
	}

	Vector3 pos = GetWorldPosition();
	float shieldScale = GetRadius() * 1.45f;

	Matrix4x4 billboardWorld{};
	for (int r = 0; r < 3; ++r) {
		for (int c = 0; c < 3; ++c) {
			billboardWorld.m[r][c] = camera.matView.m[c][r] * shieldScale;
		}
	}
	billboardWorld.m[3][0] = pos.x;
	billboardWorld.m[3][1] = pos.y;
	billboardWorld.m[3][2] = pos.z;
	billboardWorld.m[3][3] = 1.0f;

	ShieldConstantBuffer cb{};
	cb.world = billboardWorld;
	cb.viewProjection = Multiply(camera.matView, camera.matProjection);
	cb.baseColor = {0.25f, 0.85f, 1.00f, 0.90f};
	cb.rimColor = {0.85f, 0.98f, 1.00f, 1.00f};
	cb.time = shieldTime_;
	cb.castProgress = shieldCastProgress_;
	cb.flashAmount = shieldFlash_;
	cb.seed = shieldSeed_;

	ShieldConstantBuffer* mapped = nullptr;
	shieldConstantBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&mapped));
	std::memcpy(mapped, &cb, sizeof(ShieldConstantBuffer));
	shieldConstantBuffer_->Unmap(0, nullptr);

	ID3D12GraphicsCommandList* cl = DirectXCommon::GetInstance()->GetCommandList();
	cl->SetGraphicsRootSignature(sShieldRootSignature_.Get());
	cl->SetPipelineState(sShieldPipelineState_.Get());
	cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	cl->SetGraphicsRootConstantBufferView(0, shieldConstantBuffer_->GetGPUVirtualAddress());

	for (const auto& mesh : bulletModel_->GetMeshes()) {
		cl->IASetVertexBuffers(0, 1, &mesh->GetVBView());
		cl->IASetIndexBuffer(&mesh->GetIBView());
		cl->DrawIndexedInstanced(static_cast<UINT>(mesh->GetIndices().size()), 1, 0, 0, 0);
	}
}

void Enemy::Draw(const Camera& camera) {
	Model::PreDraw();
	model_->Draw(worldTransform_, camera, objectColor_.get());
	Model::PostDraw();

	if (hasShield_) {
		DrawShield(camera);
	}

	for (EnemyBullet* bullet : bullets_) {
		bullet->Draw(camera);
	}
}

void Enemy::ChangeState(BaseEnemyState* newState) {
	delete state_;
	state_ = newState;
}