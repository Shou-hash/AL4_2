#pragma once
#include "KamataEngine.h"
#include <list>
#include <memory>
#include <vector>

class EffectParticleSystem;

class StageManager {
public:
	static constexpr float kPlayerHalfHeight = 1.5f;

	void Initialize(const std::vector<KamataEngine::Model*>& models);
	void SetEffectParticleSystem(EffectParticleSystem* effectParticles) { effectParticles_ = effectParticles; }
	void Update(float playerY, float playerZ = -kPlayerHalfHeight, float scrollSpeed = 0.0f);
	void TriggerLandingShake(float playerY);
	void Draw(const KamataEngine::Camera& camera);

	// X座標・Y座標の両方を使ってステージの横幅・穴・起伏を判定する
	bool TryGetGroundZ(float x, float y, float& outZ) const;

	bool TryGetGroundY(float x, float z, float& outY) const;

	KamataEngine::Vector3 GetRespawnPosition(float y) const;
	KamataEngine::Vector3 RewindAndGetRespawnPosition(float y);

private:
	struct ModelInfo {
		KamataEngine::Model* model = nullptr;
		float minX = 0, maxX = 0, minY = 0, maxY = 0, minZ = 0, maxZ = 0;
		int numX = 0;
		int numY = 0;
		std::vector<float> topGrid;
		float frontTop = 0;
	};
	struct Stage {
		size_t modelIndex = 0;
		KamataEngine::WorldTransform worldTransform;
		float minY = 0, maxY = 0;
		float baseZ = 0.0f;
		float shakeAmp = 0.0f;
		float shakeTime = 0.0f;
		bool arrived = false;
		float backEffectTime = 0.0f;
		float backEffectTimer = 0.0f;
	};

	void BuildProfile(ModelInfo& info);
	void Place(Stage& stage);
	void EmitBackEffect(const Stage& stage, float centerY, int burstCount, int particlesPerBurst);

	static constexpr float kGroundZ = 0.0f;
	static constexpr float kStageScale = 1.0f;
	static constexpr float kProfileStep = 0.25f;
	static constexpr float kGapMin = 4.0f;
	static constexpr float kGapMax = 7.0f;
	static constexpr float kSpawnAhead = 150.0f;
	static constexpr float kRemoveBehind = 100.0f;

	static constexpr float kBackEffectDuration = 1.2f;
	static constexpr float kBackEffectInterval = 0.08f;
	static constexpr int kBackEffectArrivalBursts = 4;
	static constexpr int kBackEffectBursts = 2;
	static constexpr int kBackEffectParticles = 48;
	static constexpr float kBackEffectRangeBehind = 4.0f;
	static constexpr float kBackEffectRangeAhead = 12.0f;
	static constexpr float kBackEffectDirectionZ = -1.0f;

	std::vector<ModelInfo> infos_;
	std::list<std::unique_ptr<Stage>> stages_;
	float cursor_ = -10.0f;
	size_t counter_ = 0;
	EffectParticleSystem* effectParticles_ = nullptr;
};