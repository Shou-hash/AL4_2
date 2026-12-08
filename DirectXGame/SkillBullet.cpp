#include "SkillBullet.h"
#include "Enemy.h"
#include <algorithm>
#include <cfloat>
#include <cmath>

using namespace KamataEngine;

namespace {
// ---- 調整用 ----
const float kSpeed = 1.1f;           // 弾速[/frame]
const float kLaunchAngle = 1.0f;     // 発射時に標的方向から横へ振る角度[rad]（大きいほど大きな弧）
const float kControlRatio = 0.6f;    // 制御点を、進行方向へ「標的までの距離×この値」だけ伸ばす（大きいほど膨らむ）
const float kRetargetRadius = 80.0f; // 標的を失ったときに再検索する範囲
const float kBulletScale = 1.5f;     // 見た目の大きさ
const float kBulletRadius = 0.9f;    // 当たり判定の半径

// 他のヘルパーと名前が衝突しないよう、接頭辞を付けている
Vector3 V3Add(const Vector3& a, const Vector3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vector3 V3Sub(const Vector3& a, const Vector3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vector3 V3Scale(const Vector3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float V3Len(const Vector3& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
Vector3 V3Norm(const Vector3& a) {
	float len = V3Len(a);
	return len > 0.0f ? Vector3{a.x / len, a.y / len, a.z / len} : Vector3{0.0f, 0.0f, 1.0f}; // 長さ 0 のときは、前(+Z)
}
Vector3 V3Cross(const Vector3& a, const Vector3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

// 2次ベジェ曲線 B(t) = (1-t)^2 P0 + 2(1-t)t P1 + t^2 P2
Vector3 Bezier2(const Vector3& p0, const Vector3& p1, const Vector3& p2, float t) {
	const float u = 1.0f - t;
	return {u * u * p0.x + 2.0f * u * t * p1.x + t * t * p2.x, u * u * p0.y + 2.0f * u * t * p1.y + t * t * p2.y, u * u * p0.z + 2.0f * u * t * p1.z + t * t * p2.z};
}
} // namespace

Enemy* SkillBullet::FindNearestEnemy(const std::list<Enemy*>& enemies, const Vector3& from, float maxDistance) {
	Enemy* nearest = nullptr;
	float minDist = FLT_MAX;
	for (Enemy* enemy : enemies) {
		if (enemy->IsDead()) {
			continue;
		}
		float dist = V3Len(V3Sub(enemy->GetWorldPosition(), from));
		if (dist < minDist && dist <= maxDistance) {
			minDist = dist;
			nearest = enemy;
		}
	}
	return nearest;
}

void SkillBullet::Initialize(Model* model, const Vector3& position, const std::list<Enemy*>* enemies, Enemy* target, bool curveRight) {
	enemies_ = enemies;
	target_ = target;

	// 標的方向から、左右どちらかへ kLaunchAngle だけ振った向きに発射する（弧の始まり）
	Vector3 toTarget = target ? V3Norm(V3Sub(target->GetWorldPosition(), position)) : Vector3{0.0f, 0.0f, 1.0f};
	// 地面と平行に膨らむように、上(+Y)との外積で、横向きを求める
	Vector3 side = V3Cross(toTarget, Vector3{0.0f, 1.0f, 0.0f});
	if (V3Len(side) < 0.001f) {
		side = V3Cross(toTarget, Vector3{1.0f, 0.0f, 0.0f}); // 標的がほぼ真上/真下のとき
	}
	side = V3Norm(side);
	if (!curveRight) {
		side = V3Scale(side, -1.0f);
	}
	Vector3 heading = V3Norm(V3Add(V3Scale(toTarget, std::cos(kLaunchAngle)), V3Scale(side, std::sin(kLaunchAngle))));

	PlayerBullet::Initialize(model, position, V3Scale(heading, kSpeed));

	// 通常弾より大きく、判定も大きくする。見た目の区別のためテクスチャも変える
	worldTransform_.scale_ = {kBulletScale, kBulletScale, kBulletScale};
	textureHandle_ = TextureManager::Load("uvChecker.png");
	SetRadius(kBulletRadius);
}

bool SkillBullet::IsTargetAlive() const {
	if (!target_ || !enemies_) {
		return false;
	}
	// 敵は死ぬと削除されるので、ポインタがリストに残っているかで生存を確認する
	if (std::find(enemies_->begin(), enemies_->end(), target_) == enemies_->end()) {
		return false;
	}
	return !target_->IsDead();
}

void SkillBullet::Update() {
	// 標的を失ったら、近くの別の敵を探す
	if (!IsTargetAlive()) {
		target_ = enemies_ ? FindNearestEnemy(*enemies_, worldTransform_.translation_, kRetargetRadius) : nullptr;
	}

	if (target_) {
		const Vector3 p0 = worldTransform_.translation_;
		const Vector3 p2 = target_->GetWorldPosition();
		const float dist = V3Len(V3Sub(p2, p0));

		// 制御点：現在の進行方向へ伸ばした点。曲線は進行方向に出てから標的へ曲がり込む
		const Vector3 heading = V3Norm(velocity_);
		const Vector3 p1 = V3Add(p0, V3Scale(heading, dist * kControlRatio));

		// 曲線の長さの近似から、1フレームで kSpeed だけ進むための t を求める
		const float curveLen = (2.0f * dist + V3Len(V3Sub(p1, p0)) + V3Len(V3Sub(p2, p1))) / 3.0f;
		const float t = curveLen > 0.0001f ? std::clamp(kSpeed / curveLen, 0.0f, 1.0f) : 1.0f;

		// 曲線上の次の位置までを、このフレームの速度にする
		velocity_ = V3Sub(Bezier2(p0, p1, p2, t), p0);
	}

	// 移動・行列更新・寿命は通常弾と共通
	PlayerBullet::Update();
}
