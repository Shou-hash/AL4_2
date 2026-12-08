#pragma once
#include <cstdint>

struct GameResult {
	int32_t defeatedNormal = 0;      // 通常敵の撃破数
	int32_t defeatedBomber = 0;      // 自爆敵の撃破数
	int32_t defeatedSlowShooter = 0; // スロー弾敵の撃破数
	int32_t defeatedSealShooter = 0; // ジャンプ封印敵の撃破数
	int32_t defeatedMoonBoss = 0;    // ★ 追加: ボス月の撃破数
	int32_t maxCombo = 0;            // 最大コンボ数
	float survivalSeconds = 0.0f;    // 生存時間（秒）

	int32_t GetTotalDefeated() const { return defeatedNormal + defeatedBomber + defeatedSlowShooter + defeatedSealShooter + defeatedMoonBoss; }
};