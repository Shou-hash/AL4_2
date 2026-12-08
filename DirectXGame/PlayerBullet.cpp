#include "PlayerBullet.h"
#include "EffectParticleSystem.h"
#include <cassert>
#include <cmath>
#include <d3dcompiler.h>
#include <filesystem> // ★ 追加
#include <string>     // ★ 追加

#pragma comment(lib, "d3dcompiler.lib")

using namespace KamataEngine;
using Microsoft::WRL::ComPtr;

ComPtr<ID3D12RootSignature> PlayerBullet::sRootSignature_;
ComPtr<ID3D12PipelineState> PlayerBullet::sPipelineState_;
ComPtr<ID3D12Resource> PlayerBullet::sVertexBuffer_;
D3D12_VERTEX_BUFFER_VIEW PlayerBullet::sVbView_{};

namespace {
inline Vector3& operator+=(Vector3& lhs, const Vector3& rhs) {
	lhs.x += rhs.x;
	lhs.y += rhs.y;
	lhs.z += rhs.z;
	return lhs;
}

Matrix4x4 MultiplyMat(const Matrix4x4& a, const Matrix4x4& b) {
	Matrix4x4 r{};
	for (int i = 0; i < 4; ++i) {
		for (int j = 0; j < 4; ++j) {
			r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] + a.m[i][3] * b.m[3][j];
		}
	}
	return r;
}
} // namespace

std::wstring ResolveBulletShaderPath(const std::wstring& fileName) {
	std::wstring altName = fileName;
	const size_t lastDot = altName.find_last_of(L'.');
	for (size_t i = 0; i < lastDot; ++i) {
		if (altName[i] == L'.') {
			altName[i] = L'_';
		}
	}
	const std::wstring candidates[] = {
	    L"Resources/shaders/" + fileName, L"shaders/" + fileName, fileName, L"Resources/shaders/" + altName, L"shaders/" + altName, altName,
	};
	for (const auto& path : candidates) {
		if (std::filesystem::exists(path)) {
			return path;
		}
	}
	return candidates[0];
}

void PlayerBullet::StaticInitialize() {
	if (sPipelineState_) {
		return;
	}
	ID3D12Device* device = DirectXCommon::GetInstance()->GetDevice();

	// 1. シェーダコンパイル
	ComPtr<ID3DBlob> vsBlob, psBlob, errBlob;
	std::wstring vsPath = ResolveBulletShaderPath(L"PlayerBullet.VS.hlsl");
	std::wstring psPath = ResolveBulletShaderPath(L"PlayerBullet.PS.hlsl");

	HRESULT hr = D3DCompileFromFile(vsPath.c_str(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, "main", "vs_5_0", 0, 0, &vsBlob, &errBlob);
	if (FAILED(hr) || !vsBlob) {
		if (errBlob) {
			OutputDebugStringA(static_cast<const char*>(errBlob->GetBufferPointer()));
		}
		assert(false);
		return;
	}

	hr = D3DCompileFromFile(psPath.c_str(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, "main", "ps_5_0", 0, 0, &psBlob, &errBlob);
	if (FAILED(hr) || !psBlob) {
		if (errBlob) {
			OutputDebugStringA(static_cast<const char*>(errBlob->GetBufferPointer()));
		}
		assert(false);
		return;
	}

	// 2. ルートシグネチャ（b0: BulletCB）
	D3D12_ROOT_PARAMETER rootParam{};
	rootParam.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParam.Descriptor.ShaderRegister = 0;
	rootParam.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

	D3D12_ROOT_SIGNATURE_DESC rsDesc{};
	rsDesc.NumParameters = 1;
	rsDesc.pParameters = &rootParam;
	rsDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

	ComPtr<ID3DBlob> sigBlob;
	hr = D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &sigBlob, &errBlob);
	assert(SUCCEEDED(hr));
	hr = device->CreateRootSignature(0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(), IID_PPV_ARGS(&sRootSignature_));
	assert(SUCCEEDED(hr));

	// 3. パイプラインステート（通常アルファブレンド＋深度書込OFF）
	D3D12_INPUT_ELEMENT_DESC inputLayout[] = {
	    {"POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
	    {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
	    {"NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
	};

	D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
	psoDesc.pRootSignature = sRootSignature_.Get();
	psoDesc.VS = {vsBlob->GetBufferPointer(), vsBlob->GetBufferSize()};
	psoDesc.PS = {psBlob->GetBufferPointer(), psBlob->GetBufferSize()};
	psoDesc.InputLayout = {inputLayout, _countof(inputLayout)};
	psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
	psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;

	auto& rt = psoDesc.BlendState.RenderTarget[0];
	rt.BlendEnable = TRUE;
	rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
	rt.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
	rt.BlendOp = D3D12_BLEND_OP_ADD;
	rt.SrcBlendAlpha = D3D12_BLEND_ONE;
	rt.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
	rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
	rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

	psoDesc.DepthStencilState.DepthEnable = TRUE;
	psoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
	psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
	psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
	psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	psoDesc.NumRenderTargets = 1;
	psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
	psoDesc.SampleDesc.Count = 1;

	hr = device->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&sPipelineState_));
	assert(SUCCEEDED(hr));

	// 4. ビルボード用クワッド頂点バッファ（2三角形 = 6頂点）
	BulletVertex vertices[6] = {
	    {{-1.0f, 1.0f, 0.0f, 1.0f},  {0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}},
        {{1.0f, 1.0f, 0.0f, 1.0f},   {1.0f, 0.0f}, {0.0f, 0.0f, -1.0f}},
        {{-1.0f, -1.0f, 0.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}},
	    {{-1.0f, -1.0f, 0.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}},
        {{1.0f, 1.0f, 0.0f, 1.0f},   {1.0f, 0.0f}, {0.0f, 0.0f, -1.0f}},
        {{1.0f, -1.0f, 0.0f, 1.0f},  {1.0f, 1.0f}, {0.0f, 0.0f, -1.0f}},
	};

	D3D12_HEAP_PROPERTIES uploadHeap{D3D12_HEAP_TYPE_UPLOAD};
	D3D12_RESOURCE_DESC vbDesc{};
	vbDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	vbDesc.Width = sizeof(vertices);
	vbDesc.Height = 1;
	vbDesc.DepthOrArraySize = 1;
	vbDesc.MipLevels = 1;
	vbDesc.SampleDesc.Count = 1;
	vbDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	hr = device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &vbDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&sVertexBuffer_));
	assert(SUCCEEDED(hr));
	(void)hr; // ★ 追加（Releaseビルドの未使用警告対策）

	void* mapped = nullptr;
	sVertexBuffer_->Map(0, nullptr, &mapped);
	memcpy(mapped, vertices, sizeof(vertices));
	sVertexBuffer_->Unmap(0, nullptr);

	sVbView_.BufferLocation = sVertexBuffer_->GetGPUVirtualAddress();
	sVbView_.SizeInBytes = sizeof(vertices);
	sVbView_.StrideInBytes = sizeof(BulletVertex);
}

void PlayerBullet::StaticFinalize() {
	sVertexBuffer_.Reset();
	sPipelineState_.Reset();
	sRootSignature_.Reset();
}

void PlayerBullet::Initialize(Model* model, const Vector3& position, const Vector3& velocity) {
	assert(model);
	model_ = model;
	StaticInitialize();

	worldTransform_.Initialize();
	worldTransform_.translation_ = position;
	worldTransform_.scale_ = {0.85f, 0.85f, 0.85f};
	velocity_ = velocity;
	SetRadius(0.8f);

	// 弾ごとの定数バッファ作成
	ID3D12Device* device = DirectXCommon::GetInstance()->GetDevice();
	D3D12_HEAP_PROPERTIES uploadHeap{D3D12_HEAP_TYPE_UPLOAD};
	D3D12_RESOURCE_DESC cbDesc{};
	cbDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	cbDesc.Width = (sizeof(BulletCBData) + 255) & ~255;
	cbDesc.Height = 1;
	cbDesc.DepthOrArraySize = 1;
	cbDesc.MipLevels = 1;
	cbDesc.SampleDesc.Count = 1;
	cbDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	HRESULT hr = device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &cbDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&constBuffer_));
	assert(SUCCEEDED(hr));
	(void)hr; // ★ 追加（Releaseビルドの未使用警告対策）
	constBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&constMap_));
}

void PlayerBullet::Update() {
	if (--deathTimer_ <= 0) {
		isDead_ = true;
	}

	elapsedTime_ += 1.0f / 60.0f;
	worldTransform_.translation_ += velocity_;

	// ★ 飛行中に水滴のトレイルパーティクルを発生
	if (!isDead_ && effectParticles_) {
		if (++trailTimer_ >= 2) { // 2フレームごとに水滴を散らす
			trailTimer_ = 0;
			effectParticles_->EmitWaterDropletTrail(worldTransform_.translation_, velocity_);
		}
	}

	worldTransform_.matWorld_ = {
	    worldTransform_.scale_.x,
	    0.0f,
	    0.0f,
	    0.0f,
	    0.0f,
	    worldTransform_.scale_.y,
	    0.0f,
	    0.0f,
	    0.0f,
	    0.0f,
	    worldTransform_.scale_.z,
	    0.0f,
	    worldTransform_.translation_.x,
	    worldTransform_.translation_.y,
	    worldTransform_.translation_.z,
	    1.0f};
	worldTransform_.TransferMatrix();
}

void PlayerBullet::OnCollision() {
	if (!isDead_ && effectParticles_) {
		effectParticles_->EmitBulletHit(GetWorldPosition());
	}
	isDead_ = true;
}

Vector3 PlayerBullet::GetWorldPosition() const { return {worldTransform_.matWorld_.m[3][0], worldTransform_.matWorld_.m[3][1], worldTransform_.matWorld_.m[3][2]}; }

void PlayerBullet::Draw(const Camera& camera) {
	if (!sPipelineState_ || !constMap_) {
		return;
	}

	// カメラの右・上ベクトルからビルボード行列を作成（どの視点から見ても丸い泡になる）
	const Matrix4x4& v = camera.matView;
	const float sx = worldTransform_.scale_.x;
	const float sy = worldTransform_.scale_.y;
	Matrix4x4 billboardWorld{
	    v.m[0][0] * sx,
	    v.m[1][0] * sx,
	    v.m[2][0] * sx,
	    0.0f,
	    v.m[0][1] * sy,
	    v.m[1][1] * sy,
	    v.m[2][1] * sy,
	    0.0f,
	    v.m[0][2],
	    v.m[1][2],
	    v.m[2][2],
	    0.0f,
	    worldTransform_.translation_.x,
	    worldTransform_.translation_.y,
	    worldTransform_.translation_.z,
	    1.0f};

	Matrix4x4 vp = MultiplyMat(camera.matView, camera.matProjection);
	constMap_->wvp = MultiplyMat(billboardWorld, vp);
	constMap_->color = {0.45f, 0.88f, 1.0f, 0.92f}; // 透明な水色の泡
	constMap_->time = elapsedTime_;

	ID3D12GraphicsCommandList* cmdList = DirectXCommon::GetInstance()->GetCommandList();
	cmdList->SetPipelineState(sPipelineState_.Get());
	cmdList->SetGraphicsRootSignature(sRootSignature_.Get());
	cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	cmdList->IASetVertexBuffers(0, 1, &sVbView_);
	cmdList->SetGraphicsRootConstantBufferView(0, constBuffer_->GetGPUVirtualAddress());
	cmdList->DrawInstanced(6, 1, 0, 0);
}