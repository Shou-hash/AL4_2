#include "Enemy.h"
#include "BaseEnemyState.h"
#include "CollisionConfig.h" // ★ 衝突設定のインクルードを追加
#include "EffectParticleSystem.h"
#include "EnemyStateApproach.h"
#include "Player.h"
#include <cassert>
#include <cmath>

using namespace KamataEngine;

// デストラクタの実装
Enemy::~Enemy() {
	delete state_;
	ClearTimedCalls();
	for (EnemyBullet* bullet : bullets_) {
		delete bullet;
	}
	bullets_.clear();
}

// Initialize 関数の実装（Playerを受け取るように変更）
void Enemy::Initialize(Model* model, uint32_t textureHandle, Player* player, const Vector3& position, EnemyType type) {
	assert(model);
	assert(player);
	model_ = model;
	textureHandle_ = textureHandle;
	player_ = player;

	worldTransform_.Initialize();
	worldTransform_.translation_ = position;

	// 種類ごとの大きさ・発射間隔
	type_ = type;
	switch (type_) {
	case EnemyType::Bomber:
		baseScale_ = 0.9f;
		break;
	case EnemyType::SlowShooter:
		baseScale_ = 1.4f;
		fireInterval_ = 90;
		break;
	case EnemyType::SealShooter:
		baseScale_ = 1.6f;
		fireInterval_ = 90;
		break;
	default:
		baseScale_ = 1.0f;
		fireInterval_ = kFireInterval;
		break;
	}
	worldTransform_.scale_ = {baseScale_, baseScale_, baseScale_};

	// ★ 当たり判定の半径を設定
	SetRadius(1.0f * baseScale_);

	// ★ 衝突属性とマスクを設定（自分は敵、相手は自分以外）
	SetCollisionAttribute(kCollisionAttributeEnemy);
	SetCollisionMask(~kCollisionAttributeEnemy);

	InitializeApproachPhase();
}

// GetWorldPosition を const 指定に合わせて修正
Vector3 Enemy::GetWorldPosition() const {
	Vector3 worldPos;
	worldPos.x = worldTransform_.matWorld_.m[3][0];
	worldPos.y = worldTransform_.matWorld_.m[3][1];
	worldPos.z = worldTransform_.matWorld_.m[3][2];
	return worldPos;
}

// 接近フェーズの初期化処理
void Enemy::InitializeApproachPhase() {
	// 最初のステート（接近ステート）を設定
	ChangeState(new EnemyStateApproach(this));

	// 発射タイマーのセットアップ（自爆型は弾を撃たない）
	if (type_ != EnemyType::Bomber) {
		FireAndReset();
	}
}

// 弾を発射してタイマーを再セットする処理
void Enemy::FireAndReset() {
	// 定期的に弾を発射するイベントをタイマー登録
	timedCalls_.push_back(new TimedCall(
	    [this]() {
		    Fire();
		    FireAndReset(); // 次の発射タイマーを再帰登録
	    },
	    fireInterval_));
}

// Vector3の演算用ヘルパー関数
inline Vector3 Normalize(const Vector3& v) {
	float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
	if (len != 0.0f) {
		return {v.x / len, v.y / len, v.z / len};
	}
	return {0.0f, 0.0f, 0.0f};
}

// 自機狙い弾の発射処理
void Enemy::Fire() {
	assert(model_);
	assert(player_);

	const float kBulletSpeed = 0.5f;

	Vector3 playerPos = player_->GetWorldPosition();
	Vector3 enemyPos = GetWorldPosition();

	Vector3 diff = {playerPos.x - enemyPos.x, playerPos.y - enemyPos.y, playerPos.z - enemyPos.z};
	Vector3 dir = Normalize(diff);

	Vector3 velocity = {dir.x * kBulletSpeed, dir.y * kBulletSpeed, dir.z * kBulletSpeed};

	EnemyBullet* newBullet = new EnemyBullet();
	newBullet->Initialize(model_, enemyPos, velocity);

	// ★ ここで弾に Player を渡す
	newBullet->SetPlayer(player_);

	// ★ 敵の種類に応じた効果を弾に持たせる
	if (type_ == EnemyType::SlowShooter) {
		newBullet->SetEffect(StatusEffect::Slow);
	} else if (type_ == EnemyType::SealShooter) {
		newBullet->SetEffect(StatusEffect::JumpSeal);
	}

	// ★ 敵の弾にも衝突属性とマスクを設定（敵陣営として扱う）
	newBullet->SetCollisionAttribute(kCollisionAttributeEnemy);
	newBullet->SetCollisionMask(~kCollisionAttributeEnemy);

	bullets_.push_back(newBullet);
}

// 時限発動イベントのクリア
void Enemy::ClearTimedCalls() {
	for (TimedCall* timedCall : timedCalls_) {
		delete timedCall;
	}
	timedCalls_.clear();
}

void Enemy::Update() {
	// 完了した TimedCall を削除
	timedCalls_.remove_if([](TimedCall* timedCall) {
		if (timedCall->IsFinished()) {
			delete timedCall;
			return true;
		}
		return false;
	});

	// 時限発動イベントの更新
	for (TimedCall* timedCall : timedCalls_) {
		timedCall->Update();
	}

	// デスフラグの立った弾を削除
	bullets_.remove_if([](EnemyBullet* bullet) {
		if (bullet->IsDead()) {
			delete bullet;
			return true;
		}
		return false;
	});

	// ステートの更新
	if (state_ != nullptr) {
		state_->Update();
	}

	// 自機から遠く離れたら消す（離脱した敵の掃除）
	{
		const float kDespawnDistance = 50.0f;
		Vector3 pp = player_->GetWorldPosition();
		float dx = worldTransform_.translation_.x - pp.x;
		float dy = worldTransform_.translation_.y - pp.y;
		if (dx * dx + dy * dy > kDespawnDistance * kDespawnDistance) {
			isDead_ = true;
		}
	}

	// 行列更新
	worldTransform_.matWorld_ = {
	    worldTransform_.scale_.x,
	    0.0f,
	    0.0f,
	    0.0f,
	    0.0f,
	    worldTransform_.scale_.y,
	    0.0f,
	    0.0f,
	    0.0f,
	    0.0f,
	    worldTransform_.scale_.z,
	    0.0f,
	    worldTransform_.translation_.x,
	    worldTransform_.translation_.y,
	    worldTransform_.translation_.z,
	    1.0f};
	worldTransform_.TransferMatrix();

	// 弾の更新
	for (EnemyBullet* bullet : bullets_) {
		bullet->Update();
	}
}

void Enemy::OnCollision() {
	// 自爆型は、撃たれても自機に触れても爆発する。それ以外は撃破
	if (type_ == EnemyType::Bomber) {
		Explode();
	} else {
		isDead_ = true;
	}
}

float Enemy::GetApproachSpeed() const {
	switch (type_) {
	case EnemyType::Bomber:
		return 0.4f; // 自機の自動前進(0.25)より速く、後ろからも追いつく
	case EnemyType::SlowShooter:
	case EnemyType::SealShooter:
		return 0.12f;
	default:
		return 0.1f;
	}
}

float Enemy::GetLeaveDistance() const {
	// 自爆型は、この距離まで近づいたら導火線に火が付く
	return type_ == EnemyType::Bomber ? 6.0f : 10.0f;
}

void Enemy::Explode() {
	if (exploded_) {
		return; // 同じフレームに何度も衝突しても、1回だけ爆発する
	}
	exploded_ = true;
	isDead_ = true;

	const float kBlastRadius = 9.0f; // 爆風の届く距離
	const float kKnockback = 6.0f;   // 吹き飛ばす距離

	const Vector3 ep = worldTransform_.translation_;

	// 爆風：範囲内の自機を、爆心の反対側へ吹き飛ばして、スローにする
	if (player_) {
		const Vector3 pp = player_->GetWorldPosition();
		Vector3 diff = {pp.x - ep.x, pp.y - ep.y, pp.z - ep.z};
		float dist = std::sqrt(diff.x * diff.x + diff.y * diff.y + diff.z * diff.z);
		if (dist <= kBlastRadius) {
			// 吹き飛ばす向きはXY平面（足場の上で動く平面）。真上にいる場合は後ろへ
			float len = std::sqrt(diff.x * diff.x + diff.y * diff.y);
			Vector3 dir = len > 0.001f ? Vector3{diff.x / len, diff.y / len, 0.0f} : Vector3{0.0f, -1.0f, 0.0f};
			player_->Knockback({dir.x * kKnockback, dir.y * kKnockback, 0.0f});
			player_->ApplyStatus(StatusEffect::Slow, 120);
		}
	}

	// 爆発パーティクル（命中エフェクトを少しずらして重ね、大きな爆発に見せる）
	if (effectParticles_) {
		effectParticles_->EmitBulletHit(ep);
		effectParticles_->EmitBulletHit({ep.x + 1.5f, ep.y, ep.z});
		effectParticles_->EmitBulletHit({ep.x - 1.5f, ep.y, ep.z});
		effectParticles_->EmitBulletHit({ep.x, ep.y + 1.5f, ep.z});
		effectParticles_->EmitBulletHit({ep.x, ep.y - 1.5f, ep.z});
	}
}

void Enemy::Draw(const Camera& camera) {
	Model::PreDraw();
	model_->Draw(worldTransform_, camera, textureHandle_);

	for (EnemyBullet* bullet : bullets_) {
		bullet->Draw(camera);
	}
	Model::PostDraw();
}

void Enemy::ChangeState(BaseEnemyState* newState) {
	delete state_;
	state_ = newState;
}