#include "EnemyStateApproach.h"
#include "Enemy.h"
#include "EnemyStateExplode.h"
#include "EnemyStateLeave.h"
#include "Player.h"
#include <cmath>

// コンストラクタ
EnemyStateApproach::EnemyStateApproach(Enemy* enemy) : BaseEnemyState("State Approach", enemy) {}

void EnemyStateApproach::Update() {
	DebugLog(); // ログ表示

	if (enemy_ == nullptr) {
		return;
	}

	KamataEngine::WorldTransform& transform = enemy_->GetWorldTransform();
	KamataEngine::Vector3 playerPos = enemy_->GetPlayer()->GetWorldPosition();

	// 自機へ向かうXY平面上の方向
	float dx = playerPos.x - transform.translation_.x;
	float dy = playerPos.y - transform.translation_.y;
	// 自爆型だけ前後(Z)も追う。他は従来どおり XY のみ
	float dz = (enemy_->GetType() == EnemyType::Bomber) ? playerPos.z - transform.translation_.z : 0.0f;
	float dist = std::sqrt(dx * dx + dy * dy + dz * dz);

	if (dist < 0.001f) {
		dist = 0.001f;
	}

	// 近づいたら：自爆型は導火線フェーズへ、それ以外はその向きのまま通り抜ける「離脱ステート」へ
	if (dist < enemy_->GetLeaveDistance()) {
		if (enemy_->GetType() == EnemyType::Bomber) {
			enemy_->ChangeState(new EnemyStateExplode(enemy_)); // this は破棄されるので以降触らない
			return;
		}
		const float kLeaveSpeed = 0.2f;
		KamataEngine::Vector3 velocity = {dx / dist * kLeaveSpeed, dy / dist * kLeaveSpeed, 0.0f};
		enemy_->ChangeState(new EnemyStateLeave(enemy_, velocity)); // this は破棄されるので以降触らない
		return;
	}

	const float kSpeed = enemy_->GetApproachSpeed(); // 敵の種類ごとの速さ
	transform.translation_.x += dx / dist * kSpeed;
	transform.translation_.y += dy / dist * kSpeed;
	transform.translation_.z += dz / dist * kSpeed;
}
