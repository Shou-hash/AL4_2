#pragma once
#include "BaseEnemyState.h"
#include <cstdint>

// 自爆型の導火線フェーズ（点滅して膨らみ、一定時間後に爆発する）
class EnemyStateExplode : public BaseEnemyState {
public:
	EnemyStateExplode(Enemy* enemy);
	void Update() override;

private:
	uint32_t frame_ = 0;
	static const uint32_t kFuseFrames = 90; // 導火線の長さ[フレーム]
};
