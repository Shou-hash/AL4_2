#include "Enemy.h"
#include "BaseEnemyState.h"
#include "CollisionConfig.h" // ★ 衝突設定のインクルードを追加
#include "EffectParticleSystem.h"
#include "EnemyStateApproach.h"
#include "EnemyStateExplode.h" // ★ ファイル先頭の include に追加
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

// Initialize 関数の実装（star1.obj 用にスケール・色・回転速度を種類別設定）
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

	// 種類ごとの大きさ・色調（ライティング乗算）・回転速度・発射間隔
	// ※ star1.obj の半径が約 2.1 のため、見た目・判定サイズに合わせてスケールを調整
	type_ = type;
	switch (type_) {
	case EnemyType::Bomber:
		baseScale_ = 0.55f;
		baseColor_ = {1.0f, 0.25f, 0.15f, 1.0f}; // 赤橙（危険・自爆）
		rotSpeedZ_ = 0.10f;                      // 高速回転
		break;
	case EnemyType::SlowShooter:
		baseScale_ = 0.85f;
		baseColor_ = {0.35f, 0.78f, 1.0f, 1.0f}; // シアンブルー（氷・スロー）
		rotSpeedZ_ = 0.025f;
		fireInterval_ = 90;
		break;
	case EnemyType::SealShooter:
		baseScale_ = 0.95f;
		baseColor_ = {0.88f, 0.35f, 1.0f, 1.0f}; // パープル（封印）
		rotSpeedZ_ = -0.035f;                    // 逆回転
		fireInterval_ = 90;
		break;
	default: // EnemyType::Normal
		baseScale_ = 0.65f;
		baseColor_ = {1.0f, 0.92f, 0.45f, 1.0f}; // 黄金色（通常星）
		rotSpeedZ_ = 0.03f;
		fireInterval_ = kFireInterval;
		break;
	}

	objectColor_->SetColor(baseColor_);
	worldTransform_.scale_ = {baseScale_, baseScale_, baseScale_};

	// ★ 当たり判定の半径を設定（自爆型は密着するまで当たらないよう小さめにする）
	if (type_ == EnemyType::Bomber) {
		SetRadius(1.4f);
	} else {
		SetRadius(2.0f * baseScale_);
	}

	// ★ 衝突属性とマスクを設定（プレイヤー弾が当たるように他と同じマスクにする）
	SetCollisionAttribute(kCollisionAttributeEnemy);
	SetCollisionMask(~kCollisionAttributeEnemy);
	
	InitializeApproachPhase();

	enemyAttackSeHandle_ = Audio::GetInstance()->LoadWave("Sound/EnemyAttack.mp3");
}

void Enemy::SetFuseFlash(float flashT) {
	if (!objectColor_) {
		return;
	}
	// flashT (0.0〜1.0) に応じて基準の赤橙から白熱色へ補間点滅させる
	Vector4 flashColor = {baseColor_.x + (1.0f - baseColor_.x) * flashT, baseColor_.y + (1.0f - baseColor_.y) * flashT, baseColor_.z + (1.0f - baseColor_.z) * flashT, 1.0f};
	objectColor_->SetColor(flashColor);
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
	newBullet->Initialize(bulletModel_, enemyPos, velocity);

	// ★ ここで弾に Player を渡す
	newBullet->SetPlayer(player_);

	newBullet->SetEffectParticleSystem(effectParticles_);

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

	Audio::GetInstance()->PlayWave(enemyAttackSeHandle_, false, 0.5f);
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
		// 地面と平行な面(X: 左右・Z: 前後)での距離
		float dx = worldTransform_.translation_.x - pp.x;
		float dz = worldTransform_.translation_.z - pp.z;
		if (dx * dx + dz * dz > kDespawnDistance * kDespawnDistance) {
			isDead_ = true;
		}
	}

	// 回転の更新（上下(Y)軸まわりに回る。旧: Z 軸まわり = 上下の軸）
	worldTransform_.rotation_.y += rotSpeedZ_;
	const float c = std::cos(worldTransform_.rotation_.y);
	const float s = std::sin(worldTransform_.rotation_.y);
	const Vector3& sc = worldTransform_.scale_;

	// 行列更新（Scale * RotY * Trans）。旧 RotZ と同じ回り方になるよう、符号を合わせてある
	worldTransform_.matWorld_ = {
	    sc.x * c,
	    0.0f,
	    sc.x * s,
	    0.0f, //
	    0.0f,
	    sc.y,
	    0.0f,
	    0.0f, //
	    sc.z * -s,
	    0.0f,
	    sc.z * c,
	    0.0f, //
	    worldTransform_.translation_.x,
	    worldTransform_.translation_.y,
	    worldTransform_.translation_.z,
	    1.0f};
	worldTransform_.TransferMatrix();

	// 導火線中に膨らんだ分、当たり判定半径も合わせる
	if (type_ == EnemyType::Bomber) {
		SetRadius(2.0f * worldTransform_.scale_.x);
	}

	// 弾の更新
	for (EnemyBullet* bullet : bullets_) {
		bullet->Update();
	}
}

void Enemy::OnCollision() {
	isDead_ = true; 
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
	// プレイヤーと接触判定が起きる手前（距離 5.0f）で止まって導火線に入る
	return type_ == EnemyType::Bomber ? 5.0f : 5.0f;
}

void Enemy::Explode() {
	if (exploded_) {
		return;
	}
	exploded_ = true;
	isDead_ = true;

	// ★ 停止距離(5.0f)で止まって爆発しても確実にプレイヤーへ届く爆風範囲にする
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

	// ★ 半透明オーブ＋風の気流シェーダは独自PSOのため Model::PostDraw() の後に描画
	for (EnemyBullet* bullet : bullets_) {
		bullet->Draw(camera);
	}
}

void Enemy::ChangeState(BaseEnemyState* newState) {
	delete state_;
	state_ = newState;
}