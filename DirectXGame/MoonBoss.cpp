#define NOMINMAX
#include "MoonBoss.h"
#include "CollisionConfig.h"
#include "EffectParticleSystem.h"
#include "Enemy.h"
#include "Matrix4x4.h"
#include "Player.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <d3dcompiler.h>
#include <filesystem>
#ifdef _DEBUG
#include <imgui.h>
#endif

#pragma comment(lib, "d3dcompiler.lib")

using namespace KamataEngine;
using Microsoft::WRL::ComPtr;

ComPtr<ID3D12RootSignature> MoonBoss::sWaveRootSignature_;
ComPtr<ID3D12PipelineState> MoonBoss::sWavePipelineState_;

namespace {
constexpr float kPi = 3.14159265f;

Vector3 NormalizeVec(const Vector3& v) {
	float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
	if (len > 0.0001f) {
		return {v.x / len, v.y / len, v.z / len};
	}
	return {0.0f, 0.0f, -1.0f};
}

std::wstring ResolveMoonShaderPath(const std::wstring& fileName) {
	const std::wstring candidates[] = {L"Resources/shaders/" + fileName, L"shaders/" + fileName, fileName};
	for (const auto& path : candidates) {
		if (std::filesystem::exists(path)) {
			return path;
		}
	}
	return candidates[0];
}

ComPtr<ID3DBlob> CompileMoonWaveShader(const std::wstring& fileName, const char* entry, const char* target) {
	std::wstring path = ResolveMoonShaderPath(fileName);
	ComPtr<ID3DBlob> blob;
	ComPtr<ID3DBlob> err;
	HRESULT hr = D3DCompileFromFile(path.c_str(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, entry, target, D3DCOMPILE_ENABLE_STRICTNESS, 0, &blob, &err);
	if (FAILED(hr)) {
		if (err) {
			OutputDebugStringA(static_cast<const char*>(err->GetBufferPointer()));
		}
		assert(false && "MoonBossWave シェーダのコンパイルに失敗しました");
	}
	return blob;
}
} // namespace

MoonBoss::~MoonBoss() {
	for (EnemyBullet* bullet : bullets_) {
		delete bullet;
	}
	bullets_.clear();
}

void MoonBoss::StaticInitialize() {
	if (sWavePipelineState_) {
		return;
	}
	ID3D12Device* device = DirectXCommon::GetInstance()->GetDevice();

	CD3DX12_ROOT_PARAMETER param;
	param.InitAsConstantBufferView(0); // b0: MoonWaveConstant

	CD3DX12_ROOT_SIGNATURE_DESC rsDesc(1, &param, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);
	ComPtr<ID3DBlob> rsBlob;
	ComPtr<ID3DBlob> errBlob;
	HRESULT hr = D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1_0, &rsBlob, &errBlob);
	assert(SUCCEEDED(hr));
	hr = device->CreateRootSignature(0, rsBlob->GetBufferPointer(), rsBlob->GetBufferSize(), IID_PPV_ARGS(&sWaveRootSignature_));
	assert(SUCCEEDED(hr));

	ComPtr<ID3DBlob> vs = CompileMoonWaveShader(L"MoonBossWave.VS.hlsl", "main", "vs_5_1");
	ComPtr<ID3DBlob> ps = CompileMoonWaveShader(L"MoonBossWave.PS.hlsl", "main", "ps_5_1");

	D3D12_INPUT_ELEMENT_DESC layout[] = {
	    {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
	    {"NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
	    {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
	};

	D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
	pso.pRootSignature = sWaveRootSignature_.Get();
	pso.VS = CD3DX12_SHADER_BYTECODE(vs.Get());
	pso.PS = CD3DX12_SHADER_BYTECODE(ps.Get());

	// 加算気味の半透明ブレンドで月光魔法陣を美しく発光させる
	pso.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	D3D12_RENDER_TARGET_BLEND_DESC& rt = pso.BlendState.RenderTarget[0];
	rt.BlendEnable = TRUE;
	rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
	rt.DestBlend = D3D12_BLEND_ONE;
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

	hr = device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(&sWavePipelineState_));
	assert(SUCCEEDED(hr));
	(void)hr;
}

void MoonBoss::StaticFinalize() {
	sWavePipelineState_.Reset();
	sWaveRootSignature_.Reset();
}

void MoonBoss::Initialize(Model* moonModel, Model* quadModel, Player* player) {
	assert(moonModel);
	assert(quadModel);
	assert(player);
	moonModel_ = moonModel;
	quadModel_ = quadModel;
	player_ = player;

	StaticInitialize();

	ID3D12Device* device = DirectXCommon::GetInstance()->GetDevice();
	UINT cbSize = (sizeof(MoonWaveConstantBuffer) + 255) & ~255u;
	CD3DX12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE_UPLOAD);
	CD3DX12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Buffer(cbSize);
	HRESULT hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&waveConstantBuffer_));
	assert(SUCCEEDED(hr));
	(void)hr;

	worldTransform_.Initialize();
	worldTransform_.scale_ = baseScale_;
	worldTransform_.rotation_ = {kPi * 0.5f, kPi, 0.0f};

	objectColor_ = std::make_unique<ObjectColor>();
	objectColor_->Initialize();
	objectColor_->SetColor({1.0f, 0.96f, 0.78f, 1.0f});

	hp_ = kMaxHp;
	hitFlashTimer_ = 0;
	justDefeated_ = false;
	shieldCastTimer_ = 240;
	attackTimer_ = 150;

	SetRadius(4.2f);
	SetCollisionAttribute(kCollisionAttributeEnemy);
	SetCollisionMask(~kCollisionAttributeEnemy);
}

void MoonBoss::CastShieldToAllEnemies(std::list<Enemy*>& enemies) {
	isCastingWave_ = true;
	waveProgress_ = 0.0f;

	Vector3 moonPos = GetWorldPosition();
	for (Enemy* enemy : enemies) {
		if (!enemy || enemy->IsDead()) {
			continue;
		}
		enemy->ApplyShield();
		if (effectParticles_) {
			effectParticles_->EmitShieldCast(moonPos, enemy->GetWorldPosition());
		}
	}
}

void MoonBoss::FireMoonBullets() {
	if (!player_ || !quadModel_) {
		return;
	}

	Vector3 moonPos = GetWorldPosition();
	Vector3 playerPos = player_->GetWorldPosition();
	Vector3 toPlayer = NormalizeVec({playerPos.x - moonPos.x, playerPos.y - moonPos.y, playerPos.z - moonPos.z});

	const float kMoonBulletSpeed = 0.55f;
	// 交互に「扇状3WAY弾」と「状態異常付き月光弾」を撃ち分ける
	if (attackPatternIndex_ % 2 == 0) {
		const float angles[3] = {-0.26f, 0.0f, 0.26f};
		for (float yaw : angles) {
			float c = std::cos(yaw);
			float s = std::sin(yaw);
			Vector3 dir = NormalizeVec({toPlayer.x * c - toPlayer.z * s, toPlayer.y, toPlayer.x * s + toPlayer.z * c});
			Vector3 vel = {dir.x * kMoonBulletSpeed, dir.y * kMoonBulletSpeed, dir.z * kMoonBulletSpeed};

			EnemyBullet* bullet = new EnemyBullet();
			bullet->Initialize(quadModel_, moonPos, vel);
			bullet->SetPlayer(player_);
			bullet->SetEffectParticleSystem(effectParticles_);
			bullet->SetEffect(StatusEffect::None); // 黄金の月光オーブ
			bullet->SetCollisionAttribute(kCollisionAttributeEnemy);
			bullet->SetCollisionMask(~kCollisionAttributeEnemy);
			bullets_.push_back(bullet);
		}
	} else {
		Vector3 vel = {toPlayer.x * (kMoonBulletSpeed * 1.15f), toPlayer.y * (kMoonBulletSpeed * 1.15f), toPlayer.z * (kMoonBulletSpeed * 1.15f)};
		EnemyBullet* bullet = new EnemyBullet();
		bullet->Initialize(quadModel_, moonPos, vel);
		bullet->SetPlayer(player_);
		bullet->SetEffectParticleSystem(effectParticles_);
		bullet->SetEffect(StatusEffect::Slow); // 青緑の重力月光弾
		bullet->SetCollisionAttribute(kCollisionAttributeEnemy);
		bullet->SetCollisionMask(~kCollisionAttributeEnemy);
		bullets_.push_back(bullet);
	}
	++attackPatternIndex_;
}

void MoonBoss::Update(std::list<Enemy*>& enemies) {
	// 寿命切れ・命中済みの月弾を削除
	bullets_.remove_if([](EnemyBullet* b) {
		if (b->IsDead()) {
			delete b;
			return true;
		}
		return false;
	});

	for (EnemyBullet* b : bullets_) {
		b->Update();
	}

	if (IsDead()) {
		return;
	}

	floatTime_ += 1.0f / 60.0f;

	// プレイヤーの前方上空をゆっくり左右・上下に浮遊しながら追従
	Vector3 p = player_->GetWorldPosition();
	float swayX = std::sin(floatTime_ * 0.85f) * swayAmplitudeX_;
	float swayY = std::cos(floatTime_ * 1.35f) * swayAmplitudeY_;

	worldTransform_.translation_ = {
	    p.x + offsetFromPlayer_.x + swayX,
	    offsetFromPlayer_.y + swayY,
	    p.z + offsetFromPlayer_.z,
	};
	worldTransform_.rotation_.y += 0.008f;

	// 被弾時・波動発動時のスケール＆カラー演出
	float pulse = 1.0f;
	if (isCastingWave_) {
		pulse += std::sin(waveProgress_ * kPi) * 0.22f;
	}
	worldTransform_.scale_ = {baseScale_.x * pulse, baseScale_.y * pulse, baseScale_.z * pulse};
	worldTransform_.matWorld_ = MakeAffineMatrix(worldTransform_.scale_, worldTransform_.rotation_, worldTransform_.translation_);
	worldTransform_.TransferMatrix();

	if (hitFlashTimer_ > 0) {
		--hitFlashTimer_;
		objectColor_->SetColor({1.0f, 0.35f, 0.35f, 1.0f});
	} else if (isCastingWave_) {
		objectColor_->SetColor({0.55f, 0.95f, 1.0f, 1.0f});
	} else {
		objectColor_->SetColor({1.0f, 0.96f, 0.78f, 1.0f});
	}

	// 1. 一定時間ごとに全敵星へシールドを掛ける
	if (--shieldCastTimer_ <= 0) {
		shieldCastTimer_ = shieldCastInterval_;
		CastShieldToAllEnemies(enemies);
	}

	// 2. 一定時間ごとに月弾を発射する
	if (--attackTimer_ <= 0) {
		attackTimer_ = attackInterval_;
		FireMoonBullets();
	}

	// 3. シールド付与時の月光波動シェーダー進行
	if (isCastingWave_) {
		waveProgress_ += 1.0f / 48.0f;
		if (waveProgress_ >= 1.0f) {
			waveProgress_ = 1.0f;
			isCastingWave_ = false;
		}
	}
}

void MoonBoss::OnHitByPlayerBullet(int damage) {
	if (IsDead()) {
		return;
	}
	hp_ = std::max(0, hp_ - damage);
	hitFlashTimer_ = 8;

	if (effectParticles_) {
		effectParticles_->EmitColoredStarBurst(GetWorldPosition(), {1.0f, 0.92f, 0.45f}, 18);
	}

	if (hp_ <= 0) {
		justDefeated_ = true;
		if (effectParticles_) {
			effectParticles_->EmitColoredStarBurst(GetWorldPosition(), {0.55f, 0.95f, 1.0f}, 64);
		}
	}
}

void MoonBoss::OnCollision() {
	// CollisionManager 経由での接触
	OnHitByPlayerBullet(1);
}

Vector3 MoonBoss::GetWorldPosition() const { return {worldTransform_.matWorld_.m[3][0], worldTransform_.matWorld_.m[3][1], worldTransform_.matWorld_.m[3][2]}; }

void MoonBoss::Draw(const Camera& camera) {
	if (IsDead() || !moonModel_) {
		return;
	}
	Model::PreDraw();
	moonModel_->Draw(worldTransform_, camera, objectColor_.get());
	Model::PostDraw();
}

void MoonBoss::DrawEffects(const Camera& camera) {
	// 1. 月の弾の描画
	for (EnemyBullet* b : bullets_) {
		b->Draw(camera);
	}

	// 2. シールド付与時の月光波動シェーダー描画
	if (IsDead() || !isCastingWave_ || !sWavePipelineState_ || !quadModel_ || !waveConstantBuffer_) {
		return;
	}

	Vector3 pos = GetWorldPosition();
	float scale = waveMaxScale_ * (0.25f + 0.75f * waveProgress_);

	Matrix4x4 billboardWorld{};
	for (int r = 0; r < 3; ++r) {
		for (int c = 0; c < 3; ++c) {
			billboardWorld.m[r][c] = camera.matView.m[c][r] * scale;
		}
	}
	billboardWorld.m[3][0] = pos.x;
	billboardWorld.m[3][1] = pos.y;
	billboardWorld.m[3][2] = pos.z;
	billboardWorld.m[3][3] = 1.0f;

	MoonWaveConstantBuffer cb{};
	cb.world = billboardWorld;
	cb.viewProjection = Multiply(camera.matView, camera.matProjection);
	cb.coreColor = {0.95f, 0.98f, 1.00f, 1.0f};
	cb.waveColor = {0.35f, 0.88f, 1.00f, 0.92f};
	cb.time = floatTime_;
	cb.progress = waveProgress_;
	cb.intensity = 1.4f;

	MoonWaveConstantBuffer* mapped = nullptr;
	waveConstantBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&mapped));
	std::memcpy(mapped, &cb, sizeof(MoonWaveConstantBuffer));
	waveConstantBuffer_->Unmap(0, nullptr);

	ID3D12GraphicsCommandList* cl = DirectXCommon::GetInstance()->GetCommandList();
	cl->SetGraphicsRootSignature(sWaveRootSignature_.Get());
	cl->SetPipelineState(sWavePipelineState_.Get());
	cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	cl->SetGraphicsRootConstantBufferView(0, waveConstantBuffer_->GetGPUVirtualAddress());

	for (const auto& mesh : quadModel_->GetMeshes()) {
		cl->IASetVertexBuffers(0, 1, &mesh->GetVBView());
		cl->IASetIndexBuffer(&mesh->GetIBView());
		cl->DrawIndexedInstanced(static_cast<UINT>(mesh->GetIndices().size()), 1, 0, 0, 0);
	}
}

void MoonBoss::DrawImGui() {
#ifdef _DEBUG
	if (ImGui::Begin("Moon Boss")) {
		ImGui::Text("HP: %d / %d", hp_, kMaxHp);
		ImGui::Text("Next Shield Cast: %d frames", shieldCastTimer_);
		ImGui::Text("Next Moon Attack: %d frames", attackTimer_);
		ImGui::DragFloat3("Offset From Player", &offsetFromPlayer_.x, 0.5f, -50.0f, 80.0f);
		ImGui::SliderFloat3("Scale", &baseScale_.x, 1.0f, 12.0f);
		ImGui::SliderInt("Shield Interval (F)", &shieldCastInterval_, 120, 1200);
		ImGui::SliderInt("Attack Interval (F)", &attackInterval_, 60, 600);
		if (ImGui::Button("Force Cast Shield Now")) {
			shieldCastTimer_ = 1;
		}
		if (ImGui::Button("Force Fire Moon Bullets")) {
			FireMoonBullets();
		}
	}
	ImGui::End();
#endif
}