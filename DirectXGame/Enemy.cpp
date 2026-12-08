#include "Enemy.h"
#include "BaseEnemyState.h"
#include "CollisionConfig.h"
#include "EffectParticleSystem.h"
#include "EnemyStateApproach.h"
#include "EnemyStateExplode.h"
#include "Player.h"
#include <cassert>
#include <cmath>

using namespace KamataEngine;

Enemy::~Enemy() {
	delete state_;
	ClearTimedCalls();
	for (EnemyBullet* bullet : bullets_) {
		delete bullet;
	}
	bullets_.clear();
}

void Enemy::Initialize(Model* model, Model* bulletModel, Player* player, const Vector3& position, EnemyType type) {
	assert(model);
	assert(bulletModel);
	assert(player);
	model_ = model;
	bulletModel_ = bulletModel;
	player_ = player;

	worldTransform_.Initialize();
	worldTransform_.translation_ = position;

	objectColor_ = std::make_unique<ObjectColor>();
	objectColor_->Initialize();

	type_ = type;
	switch (type_) {
	case EnemyType::Bomber:
		baseScale_ = 0.55f;
		baseColor_ = {1.0f, 0.25f, 0.15f, 1.0f};
		rotSpeedZ_ = 0.10f;
		break;
	case EnemyType::SlowShooter:
		baseScale_ = 0.85f;
		baseColor_ = {0.35f, 0.78f, 1.0f, 1.0f};
		rotSpeedZ_ = 0.025f;
		fireInterval_ = 90;
		break;
	case EnemyType::SealShooter:
		baseScale_ = 0.95f;
		baseColor_ = {0.88f, 0.35f, 1.0f, 1.0f};
		rotSpeedZ_ = -0.035f;
		fireInterval_ = 90;
		break;
	default: // EnemyType::Normal
		baseScale_ = 0.65f;
		baseColor_ = {1.0f, 0.92f, 0.45f, 1.0f};
		rotSpeedZ_ = 0.03f;
		fireInterval_ = kFireInterval;
		break;
	}

	objectColor_->SetColor(baseColor_);
	worldTransform_.scale_ = {baseScale_, baseScale_, baseScale_};

	if (type_ == EnemyType::Bomber) {
		SetRadius(1.4f);
	} else {
		SetRadius(2.0f * baseScale_);
	}

	SetCollisionAttribute(kCollisionAttributeEnemy);
	SetCollisionMask(~kCollisionAttributeEnemy);

	InitializeApproachPhase();

	enemyAttackSeHandle_ = Audio::GetInstance()->LoadWave("Sound/EnemyAttack.mp3");
}

void Enemy::SetFuseFlash(float flashT) {
	if (!objectColor_) {
		return;
	}
	Vector4 flashColor = {baseColor_.x + (1.0f - baseColor_.x) * flashT, baseColor_.y + (1.0f - baseColor_.y) * flashT, baseColor_.z + (1.0f - baseColor_.z) * flashT, 1.0f};
	objectColor_->SetColor(flashColor);
}

Vector3 Enemy::GetWorldPosition() const {
	Vector3 worldPos;
	worldPos.x = worldTransform_.matWorld_.m[3][0];
	worldPos.y = worldTransform_.matWorld_.m[3][1];
	worldPos.z = worldTransform_.matWorld_.m[3][2];
	return worldPos;
}

void Enemy::InitializeApproachPhase() {
	ChangeState(new EnemyStateApproach(this));

	if (type_ != EnemyType::Bomber) {
		FireAndReset();
	}
}

void Enemy::FireAndReset() {
	timedCalls_.push_back(new TimedCall(
	    [this]() {
		    Fire();
		    FireAndReset();
	    },
	    fireInterval_));
}

inline Vector3 Normalize(const Vector3& v) {
	float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
	if (len != 0.0f) {
		return {v.x / len, v.y / len, v.z / len};
	}
	return {0.0f, 0.0f, 0.0f};
}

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
	newBullet->Initialize(bulletModel_, enemyPos, velocity);
	newBullet->SetPlayer(player_);
	newBullet->SetEffectParticleSystem(effectParticles_);

	if (type_ == EnemyType::SlowShooter) {
		newBullet->SetEffect(StatusEffect::Slow);
	} else if (type_ == EnemyType::SealShooter) {
		newBullet->SetEffect(StatusEffect::JumpSeal);
	}

	newBullet->SetCollisionAttribute(kCollisionAttributeEnemy);
	newBullet->SetCollisionMask(~kCollisionAttributeEnemy);

	bullets_.push_back(newBullet);

	Audio::GetInstance()->PlayWave(enemyAttackSeHandle_, false, 0.5f);
}

void Enemy::ClearTimedCalls() {
	for (TimedCall* timedCall : timedCalls_) {
		delete timedCall;
	}
	timedCalls_.clear();
}

void Enemy::Update() {
	timedCalls_.remove_if([](TimedCall* timedCall) {
		if (timedCall->IsFinished()) {
			delete timedCall;
			return true;
		}
		return false;
	});

	for (TimedCall* timedCall : timedCalls_) {
		timedCall->Update();
	}

	bullets_.remove_if([](EnemyBullet* bullet) {
		if (bullet->IsDead()) {
			delete bullet;
			return true;
		}
		return false;
	});

	if (state_ != nullptr) {
		state_->Update();
	}

	// 自機から遠く離れたら消す（離脱した敵の掃除：撃破扱いにはしない）
	{
		const float kDespawnDistance = 50.0f;
		Vector3 pp = player_->GetWorldPosition();
		float dx = worldTransform_.translation_.x - pp.x;
		float dz = worldTransform_.translation_.z - pp.z;
		if (dx * dx + dz * dz > kDespawnDistance * kDespawnDistance) {
			isDead_ = true;
		}
	}

	worldTransform_.rotation_.y += rotSpeedZ_;
	const float c = std::cos(worldTransform_.rotation_.y);
	const float s = std::sin(worldTransform_.rotation_.y);
	const Vector3& sc = worldTransform_.scale_;

	worldTransform_.matWorld_ = {
	    sc.x * c, 0.0f, sc.x * s, 0.0f, 0.0f, sc.y, 0.0f, 0.0f, sc.z * -s, 0.0f, sc.z * c, 0.0f, worldTransform_.translation_.x, worldTransform_.translation_.y, worldTransform_.translation_.z, 1.0f};
	worldTransform_.TransferMatrix();

	if (type_ == EnemyType::Bomber) {
		SetRadius(2.0f * worldTransform_.scale_.x);
	}

	for (EnemyBullet* bullet : bullets_) {
		bullet->Update();
	}
}

void Enemy::OnCollision() {
	// CollisionManager 経由での衝突（自機本体 or 自機弾との接触）
	isDead_ = true;
	isDefeatedByPlayer_ = true;
}

float Enemy::GetApproachSpeed() const {
	switch (type_) {
	case EnemyType::Bomber:
		return 0.4f;
	case EnemyType::SlowShooter:
	case EnemyType::SealShooter:
		return 0.12f;
	default:
		return 0.1f;
	}
}

float Enemy::GetLeaveDistance() const { return type_ == EnemyType::Bomber ? 5.0f : 5.0f; }

void Enemy::Explode() {
	if (exploded_) {
		return;
	}
	exploded_ = true;
	isDead_ = true;
	// 自爆による消滅はプレイヤー撃破数にカウントしない

	const float kBlastRadius = 9.5f;
	const float kKnockback = 12.0f;

	const Vector3 ep = worldTransform_.translation_;

	if (player_) {
		const Vector3 pp = player_->GetWorldPosition();
		Vector3 diff = {pp.x - ep.x, pp.y - ep.y, pp.z - ep.z};
		float dist = std::sqrt(diff.x * diff.x + diff.y * diff.y + diff.z * diff.z);
		if (dist <= kBlastRadius) {
			float len = std::sqrt(diff.x * diff.x + diff.z * diff.z);
			Vector3 dir = len > 0.001f ? Vector3{diff.x / len, 0.0f, diff.z / len} : Vector3{1.0f, 0.0f, 0.0f};
			player_->TakeDamage(1);
			player_->Knockback({dir.x * kKnockback, 0.0f, dir.z * kKnockback});
			player_->ApplyStatus(StatusEffect::Slow, 120);
		}
	}

	if (effectParticles_) {
		effectParticles_->EmitBulletHit(ep);
	}

	Audio::GetInstance()->PlayWave(enemyAttackSeHandle_, false, 0.5f);
}

void Enemy::Draw(const Camera& camera) {
	Model::PreDraw();
	model_->Draw(worldTransform_, camera, objectColor_.get());
	Model::PostDraw();

	for (EnemyBullet* bullet : bullets_) {
		bullet->Draw(camera);
	}
}

void Enemy::ChangeState(BaseEnemyState* newState) {
	delete state_;
	state_ = newState;
}