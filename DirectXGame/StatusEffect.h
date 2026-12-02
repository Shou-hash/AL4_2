#pragma once

// プレイヤーに掛かる状態異常（敵の効果弾・自爆の爆風で付く）
enum class StatusEffect {
	None,
	Slow,     // スロー: 自動前進の速さが半分になる
	JumpSeal, // ジャンプ封印: ジャンプできなくなる
};
