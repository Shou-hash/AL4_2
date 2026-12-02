#include "EnemyStateExplode.h"
#include "Enemy.h"
#include <cmath>

EnemyStateExplode::EnemyStateExplode(Enemy* enemy) : BaseEnemyState("State Explode", enemy) {}

void EnemyStateExplode::Update() {
	if (enemy_ == nullptr) {
		return;
	}

	++frame_;

	// 点滅するように脈打ちながら、だんだん膨らむ（爆発が近いことを知らせる）
	const float t = static_cast<float>(frame_) / static_cast<float>(kFuseFrames);
	const float pulse = 1.0f + 0.2f * std::sin(static_cast<float>(frame_) * 0.8f) + 0.5f * t;
	const float s = enemy_->GetBaseScale() * pulse;
	KamataEngine::WorldTransform& transform = enemy_->GetWorldTransform();
	transform.scale_ = {s, s, s};

	if (frame_ >= kFuseFrames) {
		enemy_->Explode(); // this は破棄されないが、以降は何もしない
	}
}
