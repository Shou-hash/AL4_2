#include "EnemyStateExplode.h"
#include "Enemy.h"
#include <cmath>

EnemyStateExplode::EnemyStateExplode(Enemy* enemy) : BaseEnemyState("State Explode", enemy) {
	if (enemy_) {
		enemy_->StartFuse();
	}
}

void EnemyStateExplode::Update() {
	if (enemy_ == nullptr) {
		return;
	}

	++frame_;
	KamataEngine::WorldTransform& transform = enemy_->GetWorldTransform();

	// ★ 近づいたらその場で停止し、座標は動かさない

	// 点滅するように脈打ちながら、だんだん膨らむ（爆発が近いことを知らせる）
	const float t = static_cast<float>(frame_) / static_cast<float>(kFuseFrames);
	const float blink = 0.5f + 0.5f * std::sin(static_cast<float>(frame_) * 0.8f);
	const float pulse = 1.0f + 0.2f * std::sin(static_cast<float>(frame_) * 0.8f) + 0.5f * t;
	const float s = enemy_->GetBaseScale() * pulse;
	transform.scale_ = {s, s, s};
	enemy_->SetFuseFlash(blink * (0.4f + 0.6f * t));

	// 一定時間経過したら自爆
	if (frame_ >= kFuseFrames) {
		enemy_->Explode();
	}
}