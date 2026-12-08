#include "StageManager.h"
#include "EffectParticleSystem.h"
#include "Matrix4x4.h"
#include <algorithm>
#include <cassert>
#include <cfloat>
#include <cmath>
#include <cstdlib>
#include <limits>

using namespace KamataEngine;

void StageManager::Initialize(const std::vector<Model*>& models) {
	assert(!models.empty());

	for (Model* model : models) {
		ModelInfo info;
		info.model = model;
		bool first = true;
		for (const auto& mesh : model->GetMeshes()) {
			for (const Mesh::VertexPosNormalUv& v : mesh->GetVertices()) {
				if (first) {
					info.minX = info.maxX = v.pos.x;
					info.minY = info.maxY = v.pos.y;
					info.minZ = info.maxZ = v.pos.z;
					first = false;
				} else {
					info.minX = (std::min)(info.minX, v.pos.x);
					info.maxX = (std::max)(info.maxX, v.pos.x);
					info.minY = (std::min)(info.minY, v.pos.y);
					info.maxY = (std::max)(info.maxY, v.pos.y);
					info.minZ = (std::min)(info.minZ, v.pos.z);
					info.maxZ = (std::max)(info.maxZ, v.pos.z);
				}
			}
		}
		assert(!first && "ステージモデルに頂点がありません");
		BuildProfile(info);
		infos_.push_back(std::move(info));
	}

	cursor_ = -10.0f;
	counter_ = 0;
}

void StageManager::BuildProfile(ModelInfo& info) {
	info.numX = static_cast<int>((info.maxX - info.minX) / kProfileStep) + 2;
	info.numY = static_cast<int>((info.maxY - info.minY) / kProfileStep) + 2;
	info.topGrid.assign(info.numX * info.numY, -FLT_MAX);

	for (const auto& mesh : info.model->GetMeshes()) {
		const auto& vtx = mesh->GetVertices();
		const auto& idx = mesh->GetIndices();
		for (size_t t = 0; t + 2 < idx.size(); t += 3) {
			const Vector3 p0 = vtx[idx[t]].pos;
			const Vector3 p1 = vtx[idx[t + 1]].pos;
			const Vector3 p2 = vtx[idx[t + 2]].pos;

			float xmin = (std::min)({p0.x, p1.x, p2.x});
			float xmax = (std::max)({p0.x, p1.x, p2.x});
			float ymin = (std::min)({p0.y, p1.y, p2.y});
			float ymax = (std::max)({p0.y, p1.y, p2.y});

			int ix0 = (std::max)(0, static_cast<int>(std::floor((xmin - info.minX) / kProfileStep)));
			int ix1 = (std::min)(info.numX - 1, static_cast<int>(std::ceil((xmax - info.minX) / kProfileStep)));
			int iy0 = (std::max)(0, static_cast<int>(std::floor((ymin - info.minY) / kProfileStep)));
			int iy1 = (std::min)(info.numY - 1, static_cast<int>(std::ceil((ymax - info.minY) / kProfileStep)));

			float denom = (p1.y - p2.y) * (p0.x - p2.x) + (p2.x - p1.x) * (p0.y - p2.y);
			if (std::fabs(denom) < 1e-6f) {
				continue;
			}

			for (int ix = ix0; ix <= ix1; ++ix) {
				float x = info.minX + ix * kProfileStep;
				for (int iy = iy0; iy <= iy1; ++iy) {
					float y = info.minY + iy * kProfileStep;

					float w0 = ((p1.y - p2.y) * (x - p2.x) + (p2.x - p1.x) * (y - p2.y)) / denom;
					float w1 = ((p2.y - p0.y) * (x - p2.x) + (p0.x - p2.x) * (y - p2.y)) / denom;
					float w2 = 1.0f - w0 - w1;

					if (w0 >= -1e-3f && w1 >= -1e-3f && w2 >= -1e-3f) {
						float z = w0 * p0.z + w1 * p1.z + w2 * p2.z;
						float& cell = info.topGrid[ix * info.numY + iy];
						cell = (std::max)(cell, z);
					}
				}
			}
		}
	}

	for (float& h : info.topGrid) {
		if (h == -FLT_MAX) {
			h = std::numeric_limits<float>::quiet_NaN();
		}
	}

	int frontIx = (std::max)(0, info.numX - 2);
	int centerIy = (std::min)((std::max)(static_cast<int>((0.0f - info.minY) / kProfileStep), 0), info.numY - 1);
	float sampleFront = info.topGrid[frontIx * info.numY + centerIy];
	info.frontTop = std::isnan(sampleFront) ? info.maxZ : sampleFront;
}

void StageManager::TriggerLandingShake(float playerZ) {
	constexpr float kLandingShakeAmp = 0.75f;

	for (const auto& stage : stages_) {
		if (playerZ < stage->minY || playerZ > stage->maxY) {
			continue;
		}
		stage->shakeAmp = kLandingShakeAmp;
		stage->shakeTime = 0.0f;

		if (!stage->arrived) {
			stage->arrived = true;
			stage->backEffectTime = kBackEffectDuration;
			stage->backEffectTimer = 0.0f;
			EmitBackEffect(*stage, playerZ, kBackEffectArrivalBursts, kBackEffectParticles);
		}
		break;
	}
}

void StageManager::EmitBackEffect(const Stage& stage, float centerZ, int burstCount, int particlesPerBurst) {
	if (!effectParticles_) {
		return;
	}
	const ModelInfo& m = infos_[stage.modelIndex];

	// 新座標系: Yが上下（裏側は -Y 側）、Zが前後
	const float backY = stage.baseZ + m.minZ * kStageScale - 0.4f;
	const float halfWidth = (m.maxY - m.minY) * 0.5f * kStageScale * 0.9f;

	for (int i = 0; i < burstCount; ++i) {
		const float rx = static_cast<float>(rand()) / RAND_MAX * 2.0f - 1.0f;
		const float rz = static_cast<float>(rand()) / RAND_MAX;
		const float x = rx * halfWidth;
		float z = centerZ - kBackEffectRangeBehind + rz * (kBackEffectRangeBehind + kBackEffectRangeAhead);
		z = (std::min)((std::max)(z, stage.minY), stage.maxY);
		effectParticles_->EmitStageBack({x, backY, z}, particlesPerBurst, kBackEffectDirectionZ);
	}
}

void StageManager::Update(float playerZ, float playerY, float scrollSpeed) {
	(void)playerY;

	// 新座標系: Zが前後方向（ステージが手前 -Z へ流れる）
	if (scrollSpeed != 0.0f) {
		cursor_ -= scrollSpeed;
		for (const auto& stage : stages_) {
			if (!stage) {
				continue;
			}
			stage->minY -= scrollSpeed;
			stage->maxY -= scrollSpeed;
			stage->worldTransform.translation_.z -= scrollSpeed;
		}
	}

	while (cursor_ < playerZ + kSpawnAhead) {
		if (stages_.size() > 1 && stages_.front()->maxY < playerZ - kRemoveBehind) {
			stages_.splice(stages_.end(), stages_, stages_.begin());
			Place(*stages_.back());
		} else {
			stages_.push_back(std::make_unique<Stage>());
			stages_.back()->worldTransform.Initialize();
			Place(*stages_.back());
		}
	}

	constexpr float kEffectDt = 1.0f / 60.0f;
	for (const auto& stage : stages_) {
		if (stage->backEffectTime <= 0.0f) {
			continue;
		}
		stage->backEffectTime -= kEffectDt;
		stage->backEffectTimer -= kEffectDt;
		if (stage->backEffectTimer <= 0.0f) {
			stage->backEffectTimer = kBackEffectInterval;
			EmitBackEffect(*stage, playerZ, kBackEffectBursts, kBackEffectParticles);
		}
	}

	constexpr float kShakeFrequency = 34.0f;
	const float dt = 1.0f / 60.0f;

	for (const auto& stage : stages_) {
		if (!stage) {
			continue;
		}

		float offsetY = 0.0f;
		if (stage->shakeAmp > 0.001f) {
			stage->shakeTime += dt;
			stage->shakeAmp *= std::pow(0.06f, dt);
			offsetY = -std::sin(stage->shakeTime * kShakeFrequency) * stage->shakeAmp;
		} else if (stage->shakeAmp > 0.0f) {
			stage->shakeAmp = 0.0f;
		}

		// 新座標系: baseZ に基準の高さ(Y)を保持し、Y軸に揺れを反映
		WorldTransform& wt = stage->worldTransform;
		wt.translation_.y = stage->baseZ + offsetY;
		Matrix4x4 affineMatrix = MakeAffineMatrix(wt.scale_, wt.rotation_, wt.translation_);
		wt.matWorld_ = affineMatrix;
		wt.TransferMatrix();
	}
}

void StageManager::Place(Stage& stage) {
	stage.modelIndex = counter_++ % infos_.size();
	const ModelInfo& m = infos_[stage.modelIndex];
	const float s = kStageScale;

	// minY / maxY はワールドZ軸（前後）の範囲
	stage.minY = cursor_;
	stage.maxY = cursor_ + (m.maxX - m.minX) * s;

	WorldTransform& wt = stage.worldTransform;
	wt.scale_ = {s, s, s};
	// ローカル +X → +Z(前)、ローカル +Y → -X(左)、ローカル +Z → +Y(上)
	wt.rotation_ = {-1.5707963f, -1.5707963f, 0.0f};

	// ★ 修正: ワールドZ = translation_.z + localX * s なので、
	// localX = m.minX のときに worldZ = stage.minY になるよう配置する
	wt.translation_ = {(m.minY + m.maxY) * 0.5f * s, -kGroundZ - m.frontTop * s, stage.minY - m.minX * s};

	stage.baseZ = wt.translation_.y;
	stage.shakeAmp = 0.0f;
	stage.shakeTime = 0.0f;
	stage.arrived = false;
	stage.backEffectTime = 0.0f;
	stage.backEffectTimer = 0.0f;

	wt.matWorld_ = MakeAffineMatrix(wt.scale_, wt.rotation_, wt.translation_);
	wt.TransferMatrix();

	float gap = kGapMin + (kGapMax - kGapMin) * (static_cast<float>(rand()) / RAND_MAX);
	cursor_ = stage.maxY + gap;
}

void StageManager::Draw(const Camera& camera) {
	Model::PreDraw(Model::CullingMode::kNone);
	for (const auto& stage : stages_) {
		infos_[stage->modelIndex].model->Draw(stage->worldTransform, camera);
	}
	Model::PostDraw();
}

bool StageManager::TryGetGroundY(float x, float z, float& outY) const {
	for (const auto& stage : stages_) {
		if (z < stage->minY || z > stage->maxY) {
			continue;
		}
		const ModelInfo& m = infos_[stage->modelIndex];

		// ★ 修正: ワールドZからローカルXへの変換を順方向に統一
		float localX = (z - stage->worldTransform.translation_.z) / kStageScale;
		float localY = (stage->worldTransform.translation_.x - x) / kStageScale;

		if (localX < m.minX || localX > m.maxX || localY < m.minY || localY > m.maxY) {
			return false;
		}

		float fx = (localX - m.minX) / kProfileStep;
		float fy = (localY - m.minY) / kProfileStep;
		int ix = (std::min)((std::max)(static_cast<int>(fx), 0), m.numX - 2);
		int iy = (std::min)((std::max)(static_cast<int>(fy), 0), m.numY - 2);
		float tx = (std::min)((std::max)(fx - ix, 0.0f), 1.0f);
		float ty = (std::min)((std::max)(fy - iy, 0.0f), 1.0f);

		float z00 = m.topGrid[ix * m.numY + iy];
		float z10 = m.topGrid[(ix + 1) * m.numY + iy];
		float z01 = m.topGrid[ix * m.numY + (iy + 1)];
		float z11 = m.topGrid[(ix + 1) * m.numY + (iy + 1)];

		if (std::isnan(z00) || std::isnan(z10) || std::isnan(z01) || std::isnan(z11)) {
			return false;
		}

		float z0 = z00 + (z10 - z00) * tx;
		float z1 = z01 + (z11 - z01) * tx;
		float localZ = z0 + (z1 - z0) * ty;

		outY = stage->worldTransform.translation_.y + localZ * kStageScale;
		return true;
	}
	return false;
}

bool StageManager::TryGetGroundZ(float x, float y, float& outZ) const {
	float groundY = 0.0f;
	if (!TryGetGroundY(x, y, groundY)) {
		return false;
	}
	outZ = -groundY;
	return true;
}

Vector3 StageManager::GetRespawnPosition(float z) const {
	assert(!stages_.empty());
	const Stage* target = stages_.front().get();
	for (const auto& stage : stages_) {
		if (stage->minY <= z) {
			target = stage.get();
		}
	}
	float rz = target->minY + 3.0f;
	float ground = -kGroundZ;
	TryGetGroundY(0.0f, rz, ground);
	return {0.0f, ground + kPlayerHalfHeight, rz};
}

Vector3 StageManager::RewindAndGetRespawnPosition(float z) {
	assert(!stages_.empty());
	const Stage* target = stages_.front().get();
	for (const auto& stage : stages_) {
		if (stage->minY <= z) {
			target = stage.get();
		}
	}
	const float shiftZ = z - (target->minY + 3.0f);
	cursor_ += shiftZ;
	for (const auto& stage : stages_) {
		if (!stage) {
			continue;
		}
		stage->minY += shiftZ;
		stage->maxY += shiftZ;
		stage->worldTransform.translation_.z += shiftZ;
		stage->worldTransform.matWorld_ = MakeAffineMatrix(stage->worldTransform.scale_, stage->worldTransform.rotation_, stage->worldTransform.translation_);
		stage->worldTransform.TransferMatrix();
	}
	float ground = -kGroundZ;
	TryGetGroundY(0.0f, z, ground);
	return {0.0f, ground + kPlayerHalfHeight, z};
}