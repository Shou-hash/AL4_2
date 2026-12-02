#include "StarGlow.h"
#include <cassert>
#include <cstring>
#include <d3dcompiler.h>

#pragma comment(lib, "d3dcompiler.lib")
//
//using namespace KamataEngine;
//using Microsoft::WRL::ComPtr;
//
//namespace {
//
//// ---- 調整用 ----
//const float kGlowColor[3] = {1.0f, 0.72f, 0.25f}; // 光の色（暖色オレンジ）
//const float kGlowIntensity = 1.8f;                // 明るさ
//
//// GPU上の光1個(32byte)。HLSLのGlowDataと一致させる
//struct GlowData {
//	float offset[3];
//	float radius;
//	float phase;
//	float pad[3];
//};
//static_assert(sizeof(GlowData) == 32);
//
//// 描画用の定数(8DWORD)
//struct GlowParams {
//	float center[3];
//	float time;
//	float color[3];
//	float intensity;
//};
//static_assert(sizeof(GlowParams) == 32);
//
//const char* kShaderSrc = R"HLSL(
//#pragma pack_matrix(row_major)
//
//cbuffer Camera : register(b0) {
//	matrix view;
//	matrix projection;
//	float3 cameraPos;
//};
//cbuffer Glow : register(b1) {
//	float3 center;
//	float time;
//	float3 color;
//	float intensity;
//};
//
//struct GlowData {
//	float3 offset;
//	float radius;
//	float phase;
//	float3 pad;
//};
//StructuredBuffer<GlowData> glows : register(t0);
//
//struct VSOut {
//	float4 svpos : SV_POSITION;
//	float2 local : TEXCOORD0;
//	float twinkle : TEXCOORD1;
//};
//
//VSOut VSMain(float3 pos : POSITION, float3 normal : NORMAL, float2 uv : TEXCOORD, uint iid : SV_InstanceID) {
//	GlowData g = glows[iid];
//
//	// 常にカメラの方を向く板ポリ（どの視点でも円く光る）
//	float3 right = float3(view[0][0], view[1][0], view[2][0]);
//	float3 up = float3(view[0][1], view[1][1], view[2][1]);
//	float twinkle = 1.0 + 0.25 * sin(time * 0.05 + g.phase);
//	float3 world = center + g.offset + (right * pos.x + up * pos.y) * g.radius * twinkle;
//
//	VSOut o;
//	o.svpos = mul(float4(world, 1.0), mul(view, projection));
//	o.local = pos.xy; // -1〜1（中心が0）
//	o.twinkle = twinkle;
//	return o;
//}
//
//float4 PSMain(VSOut i) : SV_TARGET {
//	float d = length(i.local);
//	float halo = saturate(1.0 - d);
//	halo = halo * halo;                                // 外へ向かって滑らかに消える光のにじみ
//	float core = pow(saturate(1.0 - d * 3.0), 2.0);    // 中心の強い芯
//	float a = saturate((halo * 0.8 + core) * i.twinkle);
//	return float4(color * intensity, a);               // 加算ブレンド(SrcAlpha, One)
//}
//)HLSL";
//
//ComPtr<ID3DBlob> Compile(const char* src, const char* entry, const char* target) {
//	ComPtr<ID3DBlob> blob, error;
//	HRESULT hr = D3DCompile(src, std::strlen(src), nullptr, nullptr, nullptr, entry, target, D3DCOMPILE_ENABLE_STRICTNESS, 0, &blob, &error);
//	if (FAILED(hr)) {
//		if (error) {
//			OutputDebugStringA(static_cast<const char*>(error->GetBufferPointer()));
//		}
//		assert(false && "星の発光シェーダのコンパイルに失敗");
//	}
//	return blob;
//}
//
//} // namespace
//
//void StarGlow::Initialize(Model* quadModel, const std::vector<Instance>& instances) {
//	assert(quadModel);
//	model_ = quadModel;
//	count_ = static_cast<uint32_t>(instances.size());
//	if (count_ == 0) {
//		return;
//	}
//	ID3D12Device* device = DirectXCommon::GetInstance()->GetDevice();
//	HRESULT hr;
//
//	// ---- 光のデータ（アップロードヒープ。起動時に1回書くだけ）----
//	{
//		CD3DX12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE_UPLOAD);
//		CD3DX12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Buffer(sizeof(GlowData) * count_);
//		hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&instanceBuffer_));
//		assert(SUCCEEDED(hr));
//
//		GlowData* mapped = nullptr;
//		hr = instanceBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&mapped));
//		assert(SUCCEEDED(hr));
//		for (uint32_t i = 0; i < count_; ++i) {
//			mapped[i].offset[0] = instances[i].offset.x;
//			mapped[i].offset[1] = instances[i].offset.y;
//			mapped[i].offset[2] = instances[i].offset.z;
//			mapped[i].radius = instances[i].radius;
//			mapped[i].phase = instances[i].phase;
//			mapped[i].pad[0] = mapped[i].pad[1] = mapped[i].pad[2] = 0.0f;
//		}
//		instanceBuffer_->Unmap(0, nullptr);
//	}
//
//	// ---- パイプライン ----
//	{
//		CD3DX12_ROOT_PARAMETER params[3];
//		params[0].InitAsConstantBufferView(0, 0, D3D12_SHADER_VISIBILITY_VERTEX); // b0: カメラ
//		params[1].InitAsShaderResourceView(0, 0, D3D12_SHADER_VISIBILITY_VERTEX); // t0: 光のデータ
//		params[2].InitAsConstants(sizeof(GlowParams) / 4, 1);                     // b1: 中心・時間・色
//		CD3DX12_ROOT_SIGNATURE_DESC desc(_countof(params), params, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);
//
//		ComPtr<ID3DBlob> blob, error;
//		hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1_0, &blob, &error);
//		if (FAILED(hr) && error) {
//			OutputDebugStringA(static_cast<const char*>(error->GetBufferPointer()));
//		}
//		assert(SUCCEEDED(hr));
//		hr = device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&rootSignature_));
//		assert(SUCCEEDED(hr));
//
//		ComPtr<ID3DBlob> vs = Compile(kShaderSrc, "VSMain", "vs_5_1");
//		ComPtr<ID3DBlob> ps = Compile(kShaderSrc, "PSMain", "ps_5_1");
//
//		// 頂点は Mesh::VertexPosNormalUv と同じ並び
//		D3D12_INPUT_ELEMENT_DESC layout[] = {
//		    {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
//		    {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
//		    {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
//		};
//
//		D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
//		pso.pRootSignature = rootSignature_.Get();
//		pso.VS = CD3DX12_SHADER_BYTECODE(vs.Get());
//		pso.PS = CD3DX12_SHADER_BYTECODE(ps.Get());
//		pso.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
//		D3D12_RENDER_TARGET_BLEND_DESC& rt = pso.BlendState.RenderTarget[0];
//		rt.BlendEnable = TRUE;
//		rt.SrcBlend = D3D12_BLEND_SRC_ALPHA; // 加算ブレンド：重なるほど明るくなる
//		rt.DestBlend = D3D12_BLEND_ONE;
//		rt.BlendOp = D3D12_BLEND_OP_ADD;
//		rt.SrcBlendAlpha = D3D12_BLEND_ZERO;
//		rt.DestBlendAlpha = D3D12_BLEND_ONE;
//		rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
//		rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
//		pso.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
//		pso.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
//		pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
//		pso.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
//		pso.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO; // 深度は見るだけ
//		pso.InputLayout = {layout, _countof(layout)};
//		pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
//		pso.NumRenderTargets = 1;
//		// ParticleSystem と同じフォーマット（雨が表示できているのでこの設定で動く）
//		pso.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
//		pso.DSVFormat = DXGI_FORMAT_D32_FLOAT;
//		pso.SampleDesc.Count = 1;
//		hr = device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(&pipelineState_));
//		assert(SUCCEEDED(hr));
//	}
//}
//
//void StarGlow::Draw(const Camera& camera, const Vector3& center, uint32_t frame) {
//	if (count_ == 0) {
//		return;
//	}
//	ID3D12GraphicsCommandList* cl = DirectXCommon::GetInstance()->GetCommandList();
//
//	GlowParams params{};
//	params.center[0] = center.x;
//	params.center[1] = center.y;
//	params.center[2] = center.z;
//	params.time = static_cast<float>(frame);
//	std::memcpy(params.color, kGlowColor, sizeof(kGlowColor));
//	params.intensity = kGlowIntensity;
//
//	cl->SetGraphicsRootSignature(rootSignature_.Get());
//	cl->SetPipelineState(pipelineState_.Get());
//	cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
//	cl->SetGraphicsRootConstantBufferView(0, camera.GetConstBuffer()->GetGPUVirtualAddress());
//	cl->SetGraphicsRootShaderResourceView(1, instanceBuffer_->GetGPUVirtualAddress());
//	cl->SetGraphicsRoot32BitConstants(2, sizeof(GlowParams) / 4, &params, 0);
//
//	// 全ての星の光を、1回のインスタンス描画で描く
//	for (const auto& mesh : model_->GetMeshes()) {
//		cl->IASetVertexBuffers(0, 1, &mesh->GetVBView());
//		cl->IASetIndexBuffer(&mesh->GetIBView());
//		cl->DrawIndexedInstanced(static_cast<UINT>(mesh->GetIndices().size()), count_, 0, 0, 0);
//	}
//}
