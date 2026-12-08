#include "EnemyBullet.h"
#include "EffectParticleSystem.h"
#include "Matrix4x4.h"
#include "Player.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <d3dcompiler.h>
#include <filesystem>
#include <string>

#pragma comment(lib, "d3dcompiler.lib")

using namespace KamataEngine;
using Microsoft::WRL::ComPtr;

ComPtr<ID3D12RootSignature> EnemyBullet::sRootSignature_;
ComPtr<ID3D12PipelineState> EnemyBullet::sPipelineState_;

namespace {
inline float Dot(const Vector3& v1, const Vector3& v2) { return v1.x * v2.x + v1.y * v2.y + v1.z * v2.z; }
inline float Length(const Vector3& v) { return std::sqrt(Dot(v, v)); }
inline Vector3 Normalize(const Vector3& v) {
	float len = Length(v);
	return (len != 0.0f) ? Vector3{v.x / len, v.y / len, v.z / len} : Vector3{0.0f, 0.0f, 0.0f};
}
inline Vector3& operator+=(Vector3& lhs, const Vector3& rhs) {
	lhs.x += rhs.x;
	lhs.y += rhs.y;
	lhs.z += rhs.z;
	return lhs;
}

Vector3 Slerp(const Vector3& v1, const Vector3& v2, float t) {
	float dot = std::clamp(Dot(v1, v2), -1.0f, 1.0f);
	if (dot > 0.9995f) {
		return Normalize({v1.x + (v2.x - v1.x) * t, v1.y + (v2.y - v1.y) * t, v1.z + (v2.z - v1.z) * t});
	}
	float theta = std::acos(dot);
	float sinTheta = std::sin(theta);
	if (std::abs(sinTheta) < 0.0001f) {
		return v1;
	}
	float scale1 = std::sin((1.0f - t) * theta) / sinTheta;
	float scale2 = std::sin(t * theta) / sinTheta;
	return {scale1 * v1.x + scale2 * v2.x, scale1 * v1.y + scale2 * v2.y, scale1 * v1.z + scale2 * v2.z};
}

std::wstring ResolveOrbShaderPath(const std::wstring& fileName) {
	const std::wstring candidates[] = {L"Resources/shaders/" + fileName, L"shaders/" + fileName, fileName};
	for (const auto& path : candidates) {
		if (std::filesystem::exists(path)) {
			return path;
		}
	}
	return candidates[0];
}

ComPtr<ID3DBlob> CompileOrbShader(const std::wstring& fileName, const char* entry, const char* target) {
	std::wstring path = ResolveOrbShaderPath(fileName);
	ComPtr<ID3DBlob> blob;
	ComPtr<ID3DBlob> err;
	HRESULT hr = D3DCompileFromFile(path.c_str(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, entry, target, D3DCOMPILE_ENABLE_STRICTNESS, 0, &blob, &err);
	if (FAILED(hr)) {
		if (err) {
			OutputDebugStringA(static_cast<const char*>(err->GetBufferPointer()));
		}
		assert(false && "EnemyBulletOrb シェーダのコンパイルに失敗しました");
	}
	return blob;
}
} // namespace

void EnemyBullet::StaticInitialize() {
	if (sPipelineState_) {
		return;
	}
	ID3D12Device* device = DirectXCommon::GetInstance()->GetDevice();

	CD3DX12_ROOT_PARAMETER param;
	param.InitAsConstantBufferView(0); // b0: OrbConstant

	CD3DX12_ROOT_SIGNATURE_DESC rsDesc(1, &param, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);
	ComPtr<ID3DBlob> rsBlob;
	ComPtr<ID3DBlob> errBlob;
	HRESULT hr = D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1_0, &rsBlob, &errBlob);
	assert(SUCCEEDED(hr));
	hr = device->CreateRootSignature(0, rsBlob->GetBufferPointer(), rsBlob->GetBufferSize(), IID_PPV_ARGS(&sRootSignature_));
	assert(SUCCEEDED(hr));

	ComPtr<ID3DBlob> vs = CompileOrbShader(L"EnemyBulletOrb.VS.hlsl", "main", "vs_5_1");
	ComPtr<ID3DBlob> ps = CompileOrbShader(L"EnemyBulletOrb.PS.hlsl", "main", "ps_5_1");

	D3D12_INPUT_ELEMENT_DESC layout[] = {
	    {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
	    {"NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
	    {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
	};

	D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
	pso.pRootSignature = sRootSignature_.Get();
	pso.VS = CD3DX12_SHADER_BYTECODE(vs.Get());
	pso.PS = CD3DX12_SHADER_BYTECODE(ps.Get());

	// 半透明アルファブレンド設定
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
	pso.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO; // 半透明のため深度書き込みOFF

	pso.InputLayout = {layout, _countof(layout)};
	pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	pso.NumRenderTargets = 1;
	pso.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
	pso.DSVFormat = DXGI_FORMAT_D32_FLOAT;
	pso.SampleDesc.Count = 1;

	hr = device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(&sPipelineState_));
	assert(SUCCEEDED(hr));
	(void)hr;
}

void EnemyBullet::StaticFinalize() {
	sPipelineState_.Reset();
	sRootSignature_.Reset();
}

void EnemyBullet::Initialize(Model* quadModel, const Vector3& position, const Vector3& velocity) {
	assert(quadModel);
	model_ = quadModel;

	if (!sPipelineState_) {
		StaticInitialize();
	}

	ID3D12Device* device = DirectXCommon::GetInstance()->GetDevice();
	UINT cbSize = (sizeof(OrbConstantBuffer) + 255) & ~255u;
	CD3DX12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE_UPLOAD);
	CD3DX12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Buffer(cbSize);
	HRESULT hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&constantBuffer_));
	assert(SUCCEEDED(hr));
	(void)hr; // ★ 追加: Releaseビルドでの未使用変数警告を防止

	worldTransform_.Initialize();
	worldTransform_.translation_ = position;
	velocity_ = velocity;
	seed_ = static_cast<float>(rand()) / RAND_MAX * 10.0f;

	// デフォルト（StatusEffect::None）: 黄色オーブ
	SetEffect(StatusEffect::None);
	SetRadius(0.95f); // ★ 0.65f → 0.95f に拡大して当たりやすくする
}

void EnemyBullet::SetEffect(StatusEffect effect) {
	effect_ = effect;
	switch (effect) {
	case StatusEffect::Slow: // うすい緑（ミントグリーン）
		orbColor_ = {0.38f, 0.96f, 0.55f};
		glowColor_ = {0.82f, 1.00f, 0.88f};
		visualScale_ = 1.9f;
		break;
	case StatusEffect::JumpSeal: // オレンジ
		orbColor_ = {1.00f, 0.45f, 0.08f};
		glowColor_ = {1.00f, 0.84f, 0.45f};
		visualScale_ = 1.9f;
		break;
	default: // 黄色（ゴールド）
		orbColor_ = {1.00f, 0.88f, 0.18f};
		glowColor_ = {1.00f, 0.98f, 0.68f};
		visualScale_ = 1.6f;
		break;
	}
	worldTransform_.scale_ = {visualScale_, visualScale_, visualScale_};
}

void EnemyBullet::Update() {
	time_ += 1.0f / 60.0f;
	++homingTimer_;

	if (--deathTimer_ <= 0) {
		isDead_ = true;
	}

	// ★ ホーミング処理：プレイヤーのそばまでしっかり追従させる
	if (player_ != nullptr) {
		Vector3 playerPos = player_->GetWorldPosition();
		Vector3 toPlayer = {playerPos.x - worldTransform_.translation_.x, playerPos.y - worldTransform_.translation_.y, playerPos.z - worldTransform_.translation_.z};
		float distToPlayer = Length(toPlayer);
		float bulletSpeed = Length(velocity_);

		if (bulletSpeed > 0.0001f && distToPlayer > 0.001f) {
			Vector3 dirToPlayer = Normalize(toPlayer);
			Vector3 currentDir = Normalize(velocity_);

			// プレイヤーに近づくほど旋回率を上げて（0.06f〜0.18f）、周回せずまっすぐ体へ吸い込まれるようにする
			float homingRate = (distToPlayer < 10.0f) ? 0.16f : 0.06f;
			Vector3 newDir = Slerp(currentDir, dirToPlayer, homingRate);
			velocity_ = {newDir.x * bulletSpeed, newDir.y * bulletSpeed, newDir.z * bulletSpeed};
		}
	}

	worldTransform_.translation_ += velocity_;
	worldTransform_.matWorld_ = MakeAffineMatrix(worldTransform_.scale_, {0.0f, 0.0f, 0.0f}, worldTransform_.translation_);
	worldTransform_.TransferMatrix();

	// ★ 星のトレイルパーティクルを弾の軌道上に発生（2フレームに1回）
	if (!isDead_ && effectParticles_ && (++trailSpawnCounter_ % 2 == 0)) {
		effectParticles_->EmitStarTrail(worldTransform_.translation_, velocity_, orbColor_);
	}
}

void EnemyBullet::OnCollision() {
	if (!isDead_) {
		Vector3 bp = GetWorldPosition();

		// プレイヤーに接触したか判定（Player半径1.5 + 弾半径0.95 = 2.45 + 余裕）
		if (player_) {
			const float kHitPlayerDistance = 2.8f;
			Vector3 pp = player_->GetWorldPosition();
			if (Length({pp.x - bp.x, pp.y - bp.y, pp.z - bp.z}) <= kHitPlayerDistance) {
				if (effect_ != StatusEffect::None) {
					const int32_t frames = (effect_ == StatusEffect::Slow) ? 180 : 120;
					player_->ApplyStatus(effect_, frames);
				}
				// ★ プレイヤー命中時：弾と同じ同系色の星パーティクルを爆発させる
				if (effectParticles_) {
					effectParticles_->EmitColoredStarBurst(bp, orbColor_, 28);
				}
			}
			// ※ プレイヤーのそばに辿り着く前にプレイヤー弾と相殺した場合は爆発エフェクトを出さずに消滅
		}
	}

	isDead_ = true;
}

Vector3 EnemyBullet::GetWorldPosition() const { return {worldTransform_.matWorld_.m[3][0], worldTransform_.matWorld_.m[3][1], worldTransform_.matWorld_.m[3][2]}; }

void EnemyBullet::Draw(const Camera& camera) {
	if (isDead_ || !sPipelineState_ || !model_) {
		return;
	}

	// カメラに常に正面を向くビルボードワールド行列を構築（どこから見ても美しい球体＋気流になる）
	Matrix4x4 billboardWorld{};
	for (int r = 0; r < 3; ++r) {
		for (int c = 0; c < 3; ++c) {
			billboardWorld.m[r][c] = camera.matView.m[c][r] * visualScale_;
		}
	}
	billboardWorld.m[3][0] = worldTransform_.translation_.x;
	billboardWorld.m[3][1] = worldTransform_.translation_.y;
	billboardWorld.m[3][2] = worldTransform_.translation_.z;
	billboardWorld.m[3][3] = 1.0f;

	OrbConstantBuffer cb{};
	cb.world = billboardWorld;
	cb.viewProjection = Multiply(camera.matView, camera.matProjection); // ★ * から Multiply に変更
	cb.baseColor = {orbColor_.x, orbColor_.y, orbColor_.z, 0.95f};
	cb.glowColor = glowColor_;
	cb.time = time_;
	cb.seed = seed_;

	OrbConstantBuffer* mapped = nullptr;
	constantBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&mapped));
	std::memcpy(mapped, &cb, sizeof(OrbConstantBuffer));
	constantBuffer_->Unmap(0, nullptr);

	ID3D12GraphicsCommandList* cl = DirectXCommon::GetInstance()->GetCommandList();
	cl->SetGraphicsRootSignature(sRootSignature_.Get());
	cl->SetPipelineState(sPipelineState_.Get());
	cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	cl->SetGraphicsRootConstantBufferView(0, constantBuffer_->GetGPUVirtualAddress());

	for (const auto& mesh : model_->GetMeshes()) {
		cl->IASetVertexBuffers(0, 1, &mesh->GetVBView());
		cl->IASetIndexBuffer(&mesh->GetIBView());
		cl->DrawIndexedInstanced(static_cast<UINT>(mesh->GetIndices().size()), 1, 0, 0, 0);
	}
}