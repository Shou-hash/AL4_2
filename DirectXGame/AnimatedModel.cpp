#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif

#define CGLTF_IMPLEMENTATION
#pragma warning(push)
#pragma warning(disable : 4996)
#include "cgltf.h"
#pragma warning(pop)

#include "AnimatedModel.h"
#include <DirectXMath.h>
#include <Windows.h>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <d3dcompiler.h>
#include <filesystem>
#include <fstream>

#pragma comment(lib, "d3dcompiler.lib")

using namespace KamataEngine;
using namespace DirectX;
using Microsoft::WRL::ComPtr;

ComPtr<ID3D12RootSignature> AnimatedModel::sRootSignature_;
ComPtr<ID3D12PipelineState> AnimatedModel::sPipelineState_;

namespace {

Matrix4x4 ToKamataMatrix(const XMMATRIX& xm) {
	XMFLOAT4X4 f;
	XMStoreFloat4x4(&f, xm);
	Matrix4x4 m{};
	std::memcpy(&m, &f, sizeof(Matrix4x4));
	return m;
}

XMMATRIX ToXMMatrix(const Matrix4x4& m) {
	XMFLOAT4X4 f;
	std::memcpy(&f, &m, sizeof(XMFLOAT4X4));
	return XMLoadFloat4x4(&f);
}

Matrix4x4 MakeIdentity() { return ToKamataMatrix(XMMatrixIdentity()); }

// Z軸反転行列（glTF右手系 ⇔ DirectX左手系 の変換用）
XMMATRIX FlipZ() { return XMMatrixScaling(1.0f, 1.0f, -1.0f); }

Vector3 ConvertPosition(const float* v) { return {v[0], v[1], -v[2]}; }

Vector4 ConvertQuaternion(const float* q) { return {-q[0], -q[1], q[2], q[3]}; }

} // namespace

AnimatedModel::~AnimatedModel() {
	if (skinningConstBuff_ && skinningMap_) {
		skinningConstBuff_->Unmap(0, nullptr);
		skinningMap_ = nullptr;
	}
}

void AnimatedModel::Clear() {
	subMeshes_.clear();
	nodes_.clear();
	updateOrder_.clear();
	hasSkin_ = false;
	skinJoints_.clear();
	inverseBind_.clear();
	meshNode_ = -1;
	animations_.clear();
	currentAnimIndex_ = -1;
	currentTime_ = 0.0f;
	finished_ = false;
}

void AnimatedModel::EnsurePipeline() {
	if (sPipelineState_) {
		return;
	}
	ID3D12Device* device = DirectXCommon::GetInstance()->GetDevice();
	HRESULT hr;

	// ルートパラメータ: b0(World), b1(Camera), b2(Material), t0(Texture), b3(Light), b4(ObjectColor), b5(Skinning)
	CD3DX12_DESCRIPTOR_RANGE descRangeSRV;
	descRangeSRV.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0); // t0

	CD3DX12_ROOT_PARAMETER rootParams[7];
	rootParams[0].InitAsConstantBufferView(0);                                            // b0: WorldTransform
	rootParams[1].InitAsConstantBufferView(1);                                            // b1: ViewProjection
	rootParams[2].InitAsConstantBufferView(2);                                            // b2: Material
	rootParams[3].InitAsDescriptorTable(1, &descRangeSRV, D3D12_SHADER_VISIBILITY_PIXEL); // t0
	rootParams[4].InitAsConstantBufferView(3);                                            // b3: LightGroup
	rootParams[5].InitAsConstantBufferView(4);                                            // b4: ObjectColor
	rootParams[6].InitAsConstantBufferView(5, 0, D3D12_SHADER_VISIBILITY_VERTEX);         // b5: Skinning

	CD3DX12_STATIC_SAMPLER_DESC samplerDesc(0);
	CD3DX12_ROOT_SIGNATURE_DESC rootSigDesc(_countof(rootParams), rootParams, 1, &samplerDesc, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

	ComPtr<ID3DBlob> sigBlob, errBlob;
	hr = D3D12SerializeRootSignature(&rootSigDesc, D3D_ROOT_SIGNATURE_VERSION_1_0, &sigBlob, &errBlob);
	if (FAILED(hr) && errBlob) {
		OutputDebugStringA(static_cast<const char*>(errBlob->GetBufferPointer()));
	}
	assert(SUCCEEDED(hr));
	hr = device->CreateRootSignature(0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(), IID_PPV_ARGS(&sRootSignature_));
	assert(SUCCEEDED(hr));

	// シェーダコンパイル
	ComPtr<ID3DBlob> vsBlob, psBlob;
	UINT compileFlags = D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
	hr = D3DCompileFromFile(L"Resources/shaders/SkinningObjVS.hlsl", nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, "main", "vs_5_0", compileFlags, 0, &vsBlob, &errBlob);
	if (FAILED(hr) && errBlob) {
		OutputDebugStringA(static_cast<const char*>(errBlob->GetBufferPointer()));
	}
	assert(SUCCEEDED(hr));

	hr = D3DCompileFromFile(L"Resources/shaders/SkinningObjPS.hlsl", nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, "main", "ps_5_0", compileFlags, 0, &psBlob, &errBlob);
	if (FAILED(hr) && errBlob) {
		OutputDebugStringA(static_cast<const char*>(errBlob->GetBufferPointer()));
	}
	assert(SUCCEEDED(hr));

	D3D12_INPUT_ELEMENT_DESC inputLayout[] = {
	    {"POSITION",    0, DXGI_FORMAT_R32G32B32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
	    {"NORMAL",      0, DXGI_FORMAT_R32G32B32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
	    {"TEXCOORD",    0, DXGI_FORMAT_R32G32_FLOAT,       0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
	    {"BONEINDICES", 0, DXGI_FORMAT_R32G32B32A32_UINT,  0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
	    {"BONEWEIGHTS", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
	};

	D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
	psoDesc.pRootSignature = sRootSignature_.Get();
	psoDesc.VS = CD3DX12_SHADER_BYTECODE(vsBlob.Get());
	psoDesc.PS = CD3DX12_SHADER_BYTECODE(psBlob.Get());
	psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	D3D12_RENDER_TARGET_BLEND_DESC& rt = psoDesc.BlendState.RenderTarget[0];
	rt.BlendEnable = TRUE;
	rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
	rt.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
	rt.BlendOp = D3D12_BLEND_OP_ADD;
	rt.SrcBlendAlpha = D3D12_BLEND_ONE;
	rt.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
	rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;

	psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
	psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
	psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
	psoDesc.InputLayout = {inputLayout, _countof(inputLayout)};
	psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	psoDesc.NumRenderTargets = 1;
	psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
	psoDesc.DSVFormat = DXGI_FORMAT_D32_FLOAT;
	psoDesc.SampleDesc.Count = 1;

	hr = device->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&sPipelineState_));
	assert(SUCCEEDED(hr));
}

bool AnimatedModel::LoadFromFile(const std::string& filePath) {
	Clear();
	EnsurePipeline();

	// スキニング定数バッファ生成（初回のみ）
	if (!skinningConstBuff_) {
		ID3D12Device* device = DirectXCommon::GetInstance()->GetDevice();
		CD3DX12_HEAP_PROPERTIES heapProps(D3D12_HEAP_TYPE_UPLOAD);
		UINT cbSize = (sizeof(ConstBufferSkinning) + 0xff) & ~0xff;
		CD3DX12_RESOURCE_DESC cbDesc = CD3DX12_RESOURCE_DESC::Buffer(cbSize);
		HRESULT hr = device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &cbDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&skinningConstBuff_));
		assert(SUCCEEDED(hr));

		hr = skinningConstBuff_->Map(0, nullptr, reinterpret_cast<void**>(&skinningMap_));
		assert(SUCCEEDED(hr));
	}
	for (uint32_t i = 0; i < kMaxBones; ++i) {
		skinningMap_->boneMatrices[i] = MakeIdentity();
	}

	// デフォルトのライト・カラー・白テクスチャ
	if (!defaultLightGroup_) {
		defaultLightGroup_.reset(LightGroup::Create());
	}
	if (!defaultObjectColor_) {
		defaultObjectColor_ = std::make_unique<ObjectColor>();
		defaultObjectColor_->Initialize();
	}
	fallbackTextureHandle_ = TextureManager::Load("white1x1.png");

	// UTF-8 / Shift-JIS パス対応でファイル読み込み（Animation.cpp と同じ方式）
	int wlen = MultiByteToWideChar(CP_UTF8, 0, filePath.c_str(), -1, nullptr, 0);
	std::wstring wpath(wlen, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, filePath.c_str(), -1, &wpath[0], wlen);

	FILE* fp = nullptr;
	if (_wfopen_s(&fp, wpath.c_str(), L"rb") != 0 || !fp) {
		int acpLen = MultiByteToWideChar(CP_ACP, 0, filePath.c_str(), -1, nullptr, 0);
		std::wstring acpPath(acpLen, L'\0');
		MultiByteToWideChar(CP_ACP, 0, filePath.c_str(), -1, &acpPath[0], acpLen);
		if (_wfopen_s(&fp, acpPath.c_str(), L"rb") != 0 || !fp) {
			OutputDebugStringA(("[AnimatedModel] ファイルを開けません: " + filePath + "\n").c_str());
			return false;
		}
	}

	fseek(fp, 0, SEEK_END);
	long fileSize = ftell(fp);
	fseek(fp, 0, SEEK_SET);
	if (fileSize <= 0) {
		fclose(fp);
		return false;
	}

	std::vector<uint8_t> buffer(static_cast<size_t>(fileSize));
	if (fread(buffer.data(), 1, buffer.size(), fp) != buffer.size()) {
		fclose(fp);
		return false;
	}
	fclose(fp);

	cgltf_options options{};
	cgltf_data* data = nullptr;
	if (cgltf_parse(&options, buffer.data(), buffer.size(), &data) != cgltf_result_success) {
		OutputDebugStringA(("[AnimatedModel] cgltf_parse 失敗: " + filePath + "\n").c_str());
		return false;
	}
	if (cgltf_load_buffers(&options, data, filePath.c_str()) != cgltf_result_success) {
		cgltf_free(data);
		OutputDebugStringA(("[AnimatedModel] cgltf_load_buffers 失敗: " + filePath + "\n").c_str());
		return false;
	}

	std::filesystem::path p(filePath);
	std::string directory = p.parent_path().string();

	LoadNodes(data);
	BuildUpdateOrder();
	LoadSkinAndMeshes(data, directory);
	LoadAnimations(data);

	cgltf_free(data);

	// 初期姿勢（バインドポーズ）を計算してGPUボーン行列に反映
	EvaluatePose(nullptr, 0.0f);
	if (!animations_.empty()) {
		PlayByIndex(0, true, true);
	}
	return true;
}

void AnimatedModel::LoadNodes(const cgltf_data* data) {
	nodes_.resize(data->nodes_count);

	for (size_t i = 0; i < data->nodes_count; ++i) {
		const cgltf_node& src = data->nodes[i];
		Node& dst = nodes_[i];

		dst.name = src.name ? src.name : "";
		dst.parent = src.parent ? static_cast<int>(src.parent - data->nodes) : -1;

		if (src.has_matrix) {
			dst.hasMatrix = true;
			XMFLOAT4X4 m;
			std::memcpy(&m, src.matrix, sizeof(float) * 16);
			XMMATRIX M = FlipZ() * XMLoadFloat4x4(&m) * FlipZ();
			dst.matrix = ToKamataMatrix(M);
		} else {
			if (src.has_translation) {
				dst.bindTranslation = ConvertPosition(src.translation);
			}
			if (src.has_rotation) {
				dst.bindRotation = ConvertQuaternion(src.rotation);
			}
			if (src.has_scale) {
				dst.bindScale = {src.scale[0], src.scale[1], src.scale[2]};
			}
		}

		dst.translation = dst.bindTranslation;
		dst.rotation = dst.bindRotation;
		dst.scale = dst.bindScale;
		dst.global = MakeIdentity();
	}
}

void AnimatedModel::BuildUpdateOrder() {
	const size_t n = nodes_.size();
	std::vector<int> depth(n, 0);
	for (size_t i = 0; i < n; ++i) {
		int d = 0;
		for (int p = nodes_[i].parent; p >= 0; p = nodes_[p].parent) {
			++d;
		}
		depth[i] = d;
	}

	updateOrder_.resize(n);
	for (size_t i = 0; i < n; ++i) {
		updateOrder_[i] = static_cast<int>(i);
	}
	std::stable_sort(updateOrder_.begin(), updateOrder_.end(), [&](int a, int b) { return depth[a] < depth[b]; });
}

void AnimatedModel::LoadSkinAndMeshes(const cgltf_data* data, const std::string& directory) {
	// メッシュを持つノードを探す（スキン付きを優先）
	const cgltf_node* meshNode = nullptr;
	for (size_t i = 0; i < data->nodes_count; ++i) {
		if (data->nodes[i].mesh && data->nodes[i].skin) {
			meshNode = &data->nodes[i];
			break;
		}
	}
	if (!meshNode) {
		for (size_t i = 0; i < data->nodes_count; ++i) {
			if (data->nodes[i].mesh) {
				meshNode = &data->nodes[i];
				break;
			}
		}
	}
	if (!meshNode) {
		return;
	}
	meshNode_ = static_cast<int>(meshNode - data->nodes);

	// スキン（ボーン情報）
	if (meshNode->skin) {
		const cgltf_skin* skin = meshNode->skin;
		hasSkin_ = true;

		size_t jointCount = (std::min)(skin->joints_count, static_cast<size_t>(kMaxBones));
		skinJoints_.resize(jointCount);
		inverseBind_.resize(jointCount);

		for (size_t j = 0; j < jointCount; ++j) {
			skinJoints_[j] = static_cast<int>(skin->joints[j] - data->nodes);

			XMFLOAT4X4 ibm;
			XMStoreFloat4x4(&ibm, XMMatrixIdentity());
			if (skin->inverse_bind_matrices) {
				float m[16];
				cgltf_accessor_read_float(skin->inverse_bind_matrices, j, m, 16);
				std::memcpy(&ibm, m, sizeof(float) * 16);
			}
			inverseBind_[j] = ToKamataMatrix(FlipZ() * XMLoadFloat4x4(&ibm) * FlipZ());
		}
	}

	ID3D12Device* device = DirectXCommon::GetInstance()->GetDevice();
	CD3DX12_HEAP_PROPERTIES uploadHeap(D3D12_HEAP_TYPE_UPLOAD);

	const cgltf_mesh* mesh = meshNode->mesh;
	for (size_t p = 0; p < mesh->primitives_count; ++p) {
		const cgltf_primitive& prim = mesh->primitives[p];
		if (prim.type != cgltf_primitive_type_triangles) {
			continue;
		}

		const cgltf_accessor* posAcc = nullptr;
		const cgltf_accessor* nrmAcc = nullptr;
		const cgltf_accessor* uvAcc = nullptr;
		const cgltf_accessor* jointAcc = nullptr;
		const cgltf_accessor* weightAcc = nullptr;

		for (size_t a = 0; a < prim.attributes_count; ++a) {
			const cgltf_attribute& attr = prim.attributes[a];
			if (attr.index != 0) {
				continue;
			}
			switch (attr.type) {
			case cgltf_attribute_type_position:
				posAcc = attr.data;
				break;
			case cgltf_attribute_type_normal:
				nrmAcc = attr.data;
				break;
			case cgltf_attribute_type_texcoord:
				uvAcc = attr.data;
				break;
			case cgltf_attribute_type_joints:
				jointAcc = attr.data;
				break;
			case cgltf_attribute_type_weights:
				weightAcc = attr.data;
				break;
			default:
				break;
			}
		}
		if (!posAcc) {
			continue;
		}

		std::vector<SkinVertex> vertices(posAcc->count);
		for (size_t v = 0; v < posAcc->count; ++v) {
			float f[4] = {};
			cgltf_accessor_read_float(posAcc, v, f, 3);
			vertices[v].pos = ConvertPosition(f);

			if (nrmAcc) {
				cgltf_accessor_read_float(nrmAcc, v, f, 3);
				vertices[v].normal = ConvertPosition(f);
			} else {
				vertices[v].normal = {0.0f, 1.0f, 0.0f};
			}

			if (uvAcc) {
				cgltf_accessor_read_float(uvAcc, v, f, 2);
				vertices[v].uv = {f[0], f[1]};
			} else {
				vertices[v].uv = {0.0f, 0.0f};
			}

			if (hasSkin_ && jointAcc && weightAcc) {
				cgltf_uint j[4] = {};
				cgltf_accessor_read_uint(jointAcc, v, j, 4);
				cgltf_accessor_read_float(weightAcc, v, f, 4);

				float sum = f[0] + f[1] + f[2] + f[3];
				for (int k = 0; k < 4; ++k) {
					uint32_t idx = (j[k] < skinJoints_.size()) ? j[k] : 0;
					vertices[v].boneIndices[k] = idx;
					vertices[v].boneWeights[k] = (sum > 0.0001f) ? (f[k] / sum) : 0.0f;
				}
			} else {
				// スキンなしメッシュはボーン0番（meshNode のワールド行列を格納）にウェイト1.0で割り当て
				vertices[v].boneIndices[0] = 0;
				vertices[v].boneWeights[0] = 1.0f;
			}
		}

		// インデックス（左手系化のため巻き順を反転: a,b,c -> a,c,b）
		const size_t rawIndexCount = prim.indices ? prim.indices->count : posAcc->count;
		std::vector<uint32_t> indices;
		indices.reserve(rawIndexCount);
		for (size_t i = 0; i + 2 < rawIndexCount; i += 3) {
			uint32_t idx[3];
			for (int k = 0; k < 3; ++k) {
				idx[k] = static_cast<uint32_t>(prim.indices ? cgltf_accessor_read_index(prim.indices, i + k) : (i + k));
			}
			indices.push_back(idx[0]);
			indices.push_back(idx[2]);
			indices.push_back(idx[1]);
		}

		SubMesh sub;
		sub.indexCount = static_cast<uint32_t>(indices.size());

		UINT vbSize = static_cast<UINT>(sizeof(SkinVertex) * vertices.size());
		CD3DX12_RESOURCE_DESC vbDesc = CD3DX12_RESOURCE_DESC::Buffer(vbSize);
		device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &vbDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&sub.vertBuff));
		void* vbData = nullptr;
		sub.vertBuff->Map(0, nullptr, &vbData);
		std::memcpy(vbData, vertices.data(), vbSize);
		sub.vertBuff->Unmap(0, nullptr);
		sub.vbView.BufferLocation = sub.vertBuff->GetGPUVirtualAddress();
		sub.vbView.SizeInBytes = vbSize;
		sub.vbView.StrideInBytes = sizeof(SkinVertex);

		UINT ibSize = static_cast<UINT>(sizeof(uint32_t) * indices.size());
		CD3DX12_RESOURCE_DESC ibDesc = CD3DX12_RESOURCE_DESC::Buffer(ibSize);
		device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &ibDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&sub.indexBuff));
		void* ibData = nullptr;
		sub.indexBuff->Map(0, nullptr, &ibData);
		std::memcpy(ibData, indices.data(), ibSize);
		sub.indexBuff->Unmap(0, nullptr);
		sub.ibView.BufferLocation = sub.indexBuff->GetGPUVirtualAddress();
		sub.ibView.SizeInBytes = ibSize;
		sub.ibView.Format = DXGI_FORMAT_R32_UINT;

		sub.material = Material::Create();
		sub.textureHandle = fallbackTextureHandle_;
		if (prim.material) {
			if (prim.material->has_pbr_metallic_roughness) {
				const float* c = prim.material->pbr_metallic_roughness.base_color_factor;
				sub.material->diffuse_ = {c[0], c[1], c[2]};
				sub.material->alpha_ = c[3];
			} else if (prim.material->has_pbr_specular_glossiness) {
				const float* c = prim.material->pbr_specular_glossiness.diffuse_factor;
				sub.material->diffuse_ = {c[0], c[1], c[2]};
				sub.material->alpha_ = c[3];
			}
			sub.textureHandle = LoadPrimitiveTexture(data, prim.material, directory);
		}
		sub.material->Update();

		subMeshes_.push_back(std::move(sub));
	}

	if (hasSkin_ && skinJoints_.empty()) {
		hasSkin_ = false;
	}
}

uint32_t AnimatedModel::LoadPrimitiveTexture(const cgltf_data* data, const cgltf_material* mat, const std::string& directory) {
	const cgltf_texture* tex = nullptr;
	if (mat->has_pbr_metallic_roughness && mat->pbr_metallic_roughness.base_color_texture.texture) {
		tex = mat->pbr_metallic_roughness.base_color_texture.texture;
	} else if (mat->has_pbr_specular_glossiness && mat->pbr_specular_glossiness.diffuse_texture.texture) {
		tex = mat->pbr_specular_glossiness.diffuse_texture.texture;
	}
	if (!tex || !tex->image) {
		return fallbackTextureHandle_;
	}

	const cgltf_image* img = tex->image;

	// .glb 埋め込み画像（buffer_view にバイナリ格納）
	if (img->buffer_view) {
		const uint8_t* bytes = cgltf_buffer_view_data(img->buffer_view);
		if (bytes && img->buffer_view->size > 0) {
			std::string ext = "png";
			if (img->mime_type && std::strstr(img->mime_type, "jpeg")) {
				ext = "jpg";
			}
			size_t imgIdx = cgltf_image_index(data, img);
			return CreateTextureFromMemory(bytes, img->buffer_view->size, "glb_embed_" + std::to_string(imgIdx) + "." + ext);
		}
	}

	// 外部ファイル URI
	if (img->uri && std::strncmp(img->uri, "data:", 5) != 0) {
		std::string uriStr = img->uri;
		cgltf_decode_uri(uriStr.data());
		uriStr.resize(std::strlen(uriStr.c_str()));

		std::filesystem::path fullPath = std::filesystem::path(directory) / uriStr;
		std::string genericStr = fullPath.generic_string();
		const std::string resPrefix = "Resources/";
		if (genericStr.rfind(resPrefix, 0) == 0) {
			genericStr = genericStr.substr(resPrefix.size());
		}
		if (std::filesystem::exists("Resources/" + genericStr)) {
			return TextureManager::Load(genericStr);
		}
	}

	return fallbackTextureHandle_;
}

uint32_t AnimatedModel::CreateTextureFromMemory(const uint8_t* data, size_t size, const std::string& cacheKey) {
	std::filesystem::create_directories("Resources/_glb_cache");
	std::string relPath = "_glb_cache/" + cacheKey;
	std::string fullPath = "Resources/" + relPath;

	std::ofstream ofs(fullPath, std::ios::binary);
	if (ofs) {
		ofs.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
		ofs.close();
		return TextureManager::Load(relPath);
	}
	return fallbackTextureHandle_;
}

void AnimatedModel::LoadAnimations(const cgltf_data* data) {
	animations_.clear();
	animations_.reserve(data->animations_count);

	for (size_t a = 0; a < data->animations_count; ++a) {
		const cgltf_animation& src = data->animations[a];

		AnimationClip clip;
		clip.name = src.name ? src.name : ("clip_" + std::to_string(a));

		for (size_t c = 0; c < src.channels_count; ++c) {
			const cgltf_animation_channel& srcCh = src.channels[c];
			if (!srcCh.target_node || !srcCh.sampler) {
				continue;
			}

			Channel ch;
			ch.node = static_cast<int>(srcCh.target_node - data->nodes);

			size_t comps = 3;
			switch (srcCh.target_path) {
			case cgltf_animation_path_type_translation:
				ch.path = Path::Translation;
				comps = 3;
				break;
			case cgltf_animation_path_type_rotation:
				ch.path = Path::Rotation;
				comps = 4;
				break;
			case cgltf_animation_path_type_scale:
				ch.path = Path::Scale;
				comps = 3;
				break;
			default:
				continue;
			}

			const cgltf_animation_sampler* sampler = srcCh.sampler;
			ch.step = (sampler->interpolation == cgltf_interpolation_type_step);
			const bool cubic = (sampler->interpolation == cgltf_interpolation_type_cubic_spline);

			const size_t keyCount = sampler->input->count;
			ch.times.resize(keyCount);
			ch.values.resize(keyCount * comps);

			for (size_t k = 0; k < keyCount; ++k) {
				cgltf_accessor_read_float(sampler->input, k, &ch.times[k], 1);
				clip.duration = (std::max)(clip.duration, ch.times[k]);

				float v[4] = {};
				const size_t outIndex = cubic ? (k * 3 + 1) : k;
				cgltf_accessor_read_float(sampler->output, outIndex, v, comps);

				if (ch.path == Path::Rotation) {
					Vector4 q = ConvertQuaternion(v);
					ch.values[k * 4 + 0] = q.x;
					ch.values[k * 4 + 1] = q.y;
					ch.values[k * 4 + 2] = q.z;
					ch.values[k * 4 + 3] = q.w;
				} else if (ch.path == Path::Translation) {
					Vector3 t = ConvertPosition(v);
					ch.values[k * 3 + 0] = t.x;
					ch.values[k * 3 + 1] = t.y;
					ch.values[k * 3 + 2] = t.z;
				} else {
					ch.values[k * 3 + 0] = v[0];
					ch.values[k * 3 + 1] = v[1];
					ch.values[k * 3 + 2] = v[2];
				}
			}
			clip.channels.push_back(std::move(ch));
		}
		animations_.push_back(std::move(clip));
	}
}

bool AnimatedModel::Play(const std::string& clipName, bool loop, bool forceRestart) {
	for (size_t i = 0; i < animations_.size(); ++i) {
		if (animations_[i].name == clipName) {
			return PlayByIndex(i, loop, forceRestart);
		}
	}
	return false;
}

bool AnimatedModel::PlayByIndex(size_t index, bool loop, bool forceRestart) {
	if (index >= animations_.size()) {
		return false;
	}
	isLoop_ = loop;

	if (!forceRestart && currentAnimIndex_ == static_cast<int>(index) && !finished_) {
		return true;
	}

	currentAnimIndex_ = static_cast<int>(index);
	currentTime_ = 0.0f;
	finished_ = false;
	EvaluatePose(&animations_[index], 0.0f);
	return true;
}

float AnimatedModel::GetDuration() const {
	if (currentAnimIndex_ < 0 || currentAnimIndex_ >= static_cast<int>(animations_.size())) {
		return 0.0f;
	}
	return animations_[currentAnimIndex_].duration;
}

void AnimatedModel::Update(float deltaTime) {
	if (currentAnimIndex_ < 0 || currentAnimIndex_ >= static_cast<int>(animations_.size()) || finished_) {
		return;
	}

	const AnimationClip& clip = animations_[currentAnimIndex_];
	currentTime_ += deltaTime * playbackSpeed_;

	if (currentTime_ >= clip.duration) {
		if (isLoop_ && clip.duration > 0.0f) {
			currentTime_ = std::fmod(currentTime_, clip.duration);
			if (currentTime_ < 0.0f) {
				currentTime_ += clip.duration;
			}
		} else {
			currentTime_ = clip.duration;
			finished_ = true;
		}
	}

	EvaluatePose(&clip, currentTime_);
}

void AnimatedModel::EvaluatePose(const AnimationClip* clip, float time) {
	// 1. 全ノードを初期姿勢に戻す
	for (Node& n : nodes_) {
		n.translation = n.bindTranslation;
		n.rotation = n.bindRotation;
		n.scale = n.bindScale;
	}

	// 2. アニメーションの値で上書き
	if (clip) {
		for (const Channel& ch : clip->channels) {
			if (ch.node >= 0 && ch.node < static_cast<int>(nodes_.size()) && !ch.times.empty()) {
				SampleChannel(ch, time, nodes_[ch.node]);
			}
		}
	}

	// 3. 親から順にグローバル行列を計算し、スキニング行列を更新
	UpdateGlobalMatrices();
	UpdateJointMatrices();
}

void AnimatedModel::SampleChannel(const Channel& ch, float time, Node& node) const {
	const std::vector<float>& t = ch.times;

	size_t i0 = 0, i1 = 0;
	float alpha = 0.0f;

	if (t.size() == 1 || time <= t.front()) {
		i0 = i1 = 0;
	} else if (time >= t.back()) {
		i0 = i1 = t.size() - 1;
	} else {
		auto it = std::upper_bound(t.begin(), t.end(), time);
		i1 = static_cast<size_t>(it - t.begin());
		i0 = i1 - 1;
		float span = t[i1] - t[i0];
		alpha = (span > 0.0f) ? (time - t[i0]) / span : 0.0f;
	}
	if (ch.step) {
		alpha = 0.0f;
	}

	const float* v = ch.values.data();
	if (ch.path == Path::Rotation) {
		XMVECTOR q0 = XMVectorSet(v[i0 * 4], v[i0 * 4 + 1], v[i0 * 4 + 2], v[i0 * 4 + 3]);
		XMVECTOR q1 = XMVectorSet(v[i1 * 4], v[i1 * 4 + 1], v[i1 * 4 + 2], v[i1 * 4 + 3]);
		XMFLOAT4 outQ;
		XMStoreFloat4(&outQ, XMQuaternionNormalize(XMQuaternionSlerp(q0, q1, alpha)));
		node.rotation = {outQ.x, outQ.y, outQ.z, outQ.w};
	} else {
		XMVECTOR a = XMVectorSet(v[i0 * 3], v[i0 * 3 + 1], v[i0 * 3 + 2], 0.0f);
		XMVECTOR b = XMVectorSet(v[i1 * 3], v[i1 * 3 + 1], v[i1 * 3 + 2], 0.0f);
		XMFLOAT3 outV;
		XMStoreFloat3(&outV, XMVectorLerp(a, b, alpha));
		if (ch.path == Path::Translation) {
			node.translation = {outV.x, outV.y, outV.z};
		} else {
			node.scale = {outV.x, outV.y, outV.z};
		}
	}
}

void AnimatedModel::UpdateGlobalMatrices() {
	for (int idx : updateOrder_) {
		Node& n = nodes_[idx];

		XMMATRIX local;
		if (n.hasMatrix) {
			local = ToXMMatrix(n.matrix);
		} else {
			XMVECTOR S = XMVectorSet(n.scale.x, n.scale.y, n.scale.z, 0.0f);
			XMVECTOR R = XMQuaternionNormalize(XMVectorSet(n.rotation.x, n.rotation.y, n.rotation.z, n.rotation.w));
			XMVECTOR T = XMVectorSet(n.translation.x, n.translation.y, n.translation.z, 0.0f);
			local = XMMatrixScalingFromVector(S) * XMMatrixRotationQuaternion(R) * XMMatrixTranslationFromVector(T);
		}

		XMMATRIX world = (n.parent >= 0) ? (local * ToXMMatrix(nodes_[n.parent].global)) : local;
		n.global = ToKamataMatrix(world);
	}
}

void AnimatedModel::UpdateJointMatrices() {
	if (!skinningMap_) {
		return;
	}

	if (!hasSkin_) {
		// スキンなしメッシュはボーン0番に meshNode のグローバル行列を設定
		skinningMap_->boneMatrices[0] = (meshNode_ >= 0) ? nodes_[meshNode_].global : MakeIdentity();
		return;
	}

	for (size_t j = 0; j < skinJoints_.size(); ++j) {
		XMMATRIX m = ToXMMatrix(inverseBind_[j]) * ToXMMatrix(nodes_[skinJoints_[j]].global);
		skinningMap_->boneMatrices[j] = ToKamataMatrix(m);
	}
}

void AnimatedModel::Draw(const WorldTransform& worldTransform, const Camera& camera, uint32_t overrideTextureHandle) {
	if (subMeshes_.empty()) {
		return;
	}

	ID3D12GraphicsCommandList* cmdList = DirectXCommon::GetInstance()->GetCommandList();

	cmdList->SetPipelineState(sPipelineState_.Get());
	cmdList->SetGraphicsRootSignature(sRootSignature_.Get());
	cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	// b0: WorldTransform, b1: Camera
	cmdList->SetGraphicsRootConstantBufferView(0, worldTransform.GetConstBuffer()->GetGPUVirtualAddress());
	cmdList->SetGraphicsRootConstantBufferView(1, camera.GetConstBuffer()->GetGPUVirtualAddress());

	// b3: LightGroup, b4: ObjectColor, b5: Skinning
	LightGroup* activeLight = const_cast<LightGroup*>(lightGroup_ ? lightGroup_ : defaultLightGroup_.get());
	activeLight->Draw(cmdList, 4);
	defaultObjectColor_->SetGraphicsCommand(cmdList, 5);
	cmdList->SetGraphicsRootConstantBufferView(6, skinningConstBuff_->GetGPUVirtualAddress());

	for (const SubMesh& sub : subMeshes_) {
		uint32_t texHandle = (overrideTextureHandle != 0) ? overrideTextureHandle : sub.textureHandle;
		// b2: Material, t0: Texture
		sub.material->SetGraphicsCommand(cmdList, 2, 3, texHandle);

		cmdList->IASetVertexBuffers(0, 1, &sub.vbView);
		cmdList->IASetIndexBuffer(&sub.ibView);
		cmdList->DrawIndexedInstanced(sub.indexCount, 1, 0, 0, 0);
	}
}