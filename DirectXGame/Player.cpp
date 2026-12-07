#include "Player.h"
#include "CollisionConfig.h"
#include "EffectParticleSystem.h"
#include "Enemy.h"
#include "EnemyBullet.h"
#include "Matrix4x4.h"
#include "SkillBullet.h"
#include "StageManager.h"
#include <algorithm>
#include <cassert>
#include <cfloat>
#include <cmath>

using namespace KamataEngine;

namespace {
inline float Length(const Vector3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

inline Vector3 Normalize(const Vector3& v) {
	float len = Length(v);
	if (len != 0.0f) {
		return {v.x / len, v.y / len, v.z / len};
	}
	return {0.0f, 0.0f, 0.0f};
}
} // namespace

Vector3 TransformNormal(const Vector3& v, const Matrix4x4& m) {
	Vector3 result{v.x * m.m[0][0] + v.y * m.m[1][0] + v.z * m.m[2][0], v.x * m.m[0][1] + v.y * m.m[1][1] + v.z * m.m[2][1], v.x * m.m[0][2] + v.y * m.m[1][2] + v.z * m.m[2][2]};
	return result;
}

Player::~Player() {
	for (PlayerBullet* bullet : bullets_) {
		delete bullet;
	}
	bullets_.clear();
}

void Player::Initialize(KamataEngine::Model* model, uint32_t textureHandle) {
	assert(model);
	model_ = model;
	textureHandle_ = textureHandle;

	// ★ 追加: fish.glb と fish.png の読み込み
	fishTextureHandle_ = TextureManager::Load("fish/fish.png");
	animModel_ = std::make_unique<AnimatedModel>();
	isAnimModelReady_ = animModel_->LoadFromFile("Resources/fish/fish.glb");
	if (isAnimModelReady_ && animModel_->GetAnimationCount() > 0) {
		animModel_->PlayByIndex(0, true, true);
	}

	hp_ = kMaxHp;
	invincibleTimer_ = 0;

	worldTransform_.Initialize();
	input_ = Input::GetInstance();

	// 開始位置：-Z軸側(空中)から落ちて最初の足場に着地する
	worldTransform_.translation_ = {0.0f, 0.0f, -10.0f};

	// ★ 描画方向をX軸・Z軸それぞれ90度回転（逆向きの軸があれば -1.5707963f に変更）
	worldTransform_.rotation_.x = -1.5707963f;
	worldTransform_.rotation_.z = -1.5707963f;

	SetRadius(1.5f);
	SetCollisionAttribute(kCollisionAttributePlayer);
	SetCollisionMask(~kCollisionAttributePlayer);
}

void Player::SetLightGroup(const KamataEngine::LightGroup* lightGroup) {
	if (animModel_) {
		animModel_->SetLightGroup(lightGroup);
	}
}

void Player::UpdateMatrix() {
	worldTransform_.matWorld_ = MakeAffineMatrix(worldTransform_.scale_, worldTransform_.rotation_, worldTransform_.translation_);
	worldTransform_.TransferMatrix();
}

float Player::GetScrollSpeed() const {
	constexpr float kRunSpeed = 0.25f;
	return (slowTimer_ > 0) ? kRunSpeed * 0.5f : kRunSpeed;
}

void Player::Update() {
	// デスフラグの立った弾を削除
	bullets_.remove_if([](PlayerBullet* bullet) {
		if (bullet->IsDead()) {
			delete bullet;
			return true;
		}
		return false;
	});

	// ---- 定数 ----
	constexpr float kMoveSpeedX = 0.25f;   // 左右移動速度
	constexpr float kRotSpeed = 0.02f;     // 旋回速度
	constexpr float kJumpPower = 0.45f;    // ジャンプ初速(-Z方向へ飛ぶ)
	constexpr float kGravity = 0.02f;      // 重力(+Z方向へ引っ張る)
	constexpr float kStepTolerance = 1.0f; // 登れる段差の許容値
	constexpr float kFallLimitZ = 30.0f;   // 落下復帰ライン
	constexpr float kFootHalfWidth = 1.3f; // fish.glb の横幅(約2.58)の半分

	// 状態異常タイマー更新
	if (slowTimer_ > 0) {
		--slowTimer_;
	}
	if (jumpSealTimer_ > 0) {
		--jumpSealTimer_;
	}

	// 足元(中心・左端・右端)の地面の高さを調べるラムダ関数
	auto sampleGroundZ = [&](float testX, float testY, float& outMinZ) -> bool {
		if (!stage_) {
			return false;
		}
		float zC = 0.0f, zL = 0.0f, zR = 0.0f;
		bool hitC = stage_->TryGetGroundZ(testX, testY, zC);
		bool hitL = stage_->TryGetGroundZ(testX - kFootHalfWidth, testY, zL);
		bool hitR = stage_->TryGetGroundZ(testX + kFootHalfWidth, testY, zR);
		if (!hitC && !hitL && !hitR) {
			return false;
		}
		outMinZ = FLT_MAX;
		if (hitC) {
			outMinZ = (std::min)(outMinZ, zC);
		}
		if (hitL) {
			outMinZ = (std::min)(outMinZ, zL);
		}
		if (hitR) {
			outMinZ = (std::min)(outMinZ, zR);
		}
		return true;
	};

#ifdef _DEBUG

	// ---- 左右(X軸)移動と壁(急な段差)判定 ----
	float moveX = 0.0f;
	if (input_->PushKey(DIK_A) || input_->PushKey(DIK_LEFT)) {
		moveX -= kMoveSpeedX;
		worldTransform_.rotation_.z += kRotSpeed;
	}
	if (input_->PushKey(DIK_D) || input_->PushKey(DIK_RIGHT)) {
		moveX += kMoveSpeedX;
		worldTransform_.rotation_.z -= kRotSpeed;
	}

#endif // _DEBUG

	if (moveX != 0.0f) {
		float nextX = worldTransform_.translation_.x + moveX;
		float nextGroundZ = 0.0f;
		bool nextHasGround = sampleGroundZ(nextX, worldTransform_.translation_.y, nextGroundZ);
		float nextStandZ = nextGroundZ - StageManager::kPlayerHalfHeight;

		// 移動先に地面があり、かつ現在位置より「登れないほど高い壁(-Z側)」になっている場合はX移動を止める
		if (nextHasGround && (worldTransform_.translation_.z - nextStandZ) > kStepTolerance) {
			// 壁に当たったのでX座標は更新しない
		} else {
			worldTransform_.translation_.x = nextX;
		}
	}

	// ---- 縦方向(Z軸)の接地・ジャンプ・落下処理 ----
	float groundZ = 0.0f;
	bool hasGround = sampleGroundZ(worldTransform_.translation_.x, worldTransform_.translation_.y, groundZ);
	float standZ = groundZ - StageManager::kPlayerHalfHeight;
	float prevZ = worldTransform_.translation_.z;

	if (onGround_) {
		if (hasGround && std::fabs(standZ - prevZ) <= kStepTolerance) {
			// 地形に沿って走る
			worldTransform_.translation_.z = standZ;
			velocityZ_ = 0.0f;

			// ジャンプ（↑キー or Wキーで -Z 方向へジャンプ）
			if (jumpSealTimer_ <= 0 && (input_->TriggerKey(DIK_UP) || input_->TriggerKey(DIK_W))) {
				velocityZ_ = -kJumpPower;
				onGround_ = false;
			}
		} else {
			// 足場の端（前後・左右・穴）から外れた、または段差が大きい → 落下開始
			onGround_ = false;
		}
	}

	if (invincibleTimer_ > 0) {
		--invincibleTimer_;
	}

	if (!onGround_) {
		velocityZ_ += kGravity;
		worldTransform_.translation_.z += velocityZ_;

		// 着地判定：+Z方向に落下し地面を越えたら着地
		if (hasGround && velocityZ_ >= 0.0f && prevZ <= standZ + kStepTolerance && worldTransform_.translation_.z >= standZ) {
			worldTransform_.translation_.z = standZ;
			velocityZ_ = 0.0f;
			onGround_ = true;
		}
	}

	// 落下限界を超えたらHPを1減らし、直前の足場の先頭へステージを巻き戻して復帰
	if (stage_ && worldTransform_.translation_.z > kFallLimitZ) {
		TakeDamage(1);
		worldTransform_.translation_ = stage_->RewindAndGetRespawnPosition(worldTransform_.translation_.y);
		velocityZ_ = 0.0f;
		onGround_ = false;
	}

	if (isAnimModelReady_ && animModel_) {
		animModel_->Update(1.0f / 60.0f);
	}

	Vector3 renderPos = worldTransform_.translation_;
	renderPos.z -= 1.5f; // ピボット位置のズレ補正（必要に応じて調整）

	// 行列の再計算
	worldTransform_.matWorld_ = MakeAffineMatrix(worldTransform_.scale_, worldTransform_.rotation_, worldTransform_.translation_);
	worldTransform_.TransferMatrix();

	// 攻撃処理
	Attack();

	// 弾更新
	for (PlayerBullet* bullet : bullets_) {
		bullet->Update();
	}

	// ImGui表示
	ImGui::Begin("Player");
	ImGui::SliderFloat3("Position", &worldTransform_.translation_.x, -15.0f, 15.0f);
	ImGui::Text("OnGround: %s  Slow: %d  JumpSeal: %d  SkillCD: %d", onGround_ ? "true" : "false", slowTimer_, jumpSealTimer_, skillCooldown_);
	ImGui::End();
}

void Player::Attack() {
	const bool leftDown = input_->IsPressMouse(0);
	const bool rightDown = input_->IsPressMouse(1);
	const bool leftTrigger = leftDown && !prevLeftMouse_;
	const bool rightTrigger = rightDown && !prevRightMouse_;
	prevLeftMouse_ = leftDown;
	prevRightMouse_ = rightDown;

	if (skillCooldown_ > 0) {
		--skillCooldown_;
	}

	if (leftTrigger) {
		FireNormalBullet();
	}
	if (rightTrigger && skillCooldown_ <= 0) {
		FireSkillBullet();
	}
}

void Player::FireNormalBullet() {
	constexpr float kBulletSpeed = 1.0f;
	constexpr float kSearchRadius = 50.0f;
	Vector3 playerPos = GetWorldPosition();

	Vector3 targetPos{};
	bool targetFound = false;
	float minDistance = FLT_MAX;

	if (enemies_) {
		for (const Enemy* enemy : *enemies_) {
			if (enemy->IsDead()) {
				continue;
			}

			Vector3 ePos = enemy->GetWorldPosition();
			Vector3 diff = {ePos.x - playerPos.x, ePos.y - playerPos.y, ePos.z - playerPos.z};
			float dist = Length(diff);
			if (dist < minDistance && dist <= kSearchRadius) {
				minDistance = dist;
				targetPos = ePos;
				targetFound = true;
			}

			for (const EnemyBullet* bullet : enemy->GetBullets()) {
				if (bullet->IsDead()) {
					continue;
				}
				Vector3 bPos = bullet->GetWorldPosition();
				Vector3 bDiff = {bPos.x - playerPos.x, bPos.y - playerPos.y, bPos.z - playerPos.z};
				float bDist = Length(bDiff);
				if (bDist < minDistance && bDist <= kSearchRadius) {
					minDistance = bDist;
					targetPos = bPos;
					targetFound = true;
				}
			}
		}
	}

	Vector3 velocity{};
	if (targetFound) {
		Vector3 dir = Normalize({targetPos.x - playerPos.x, targetPos.y - playerPos.y, targetPos.z - playerPos.z});
		velocity = {dir.x * kBulletSpeed, dir.y * kBulletSpeed, dir.z * kBulletSpeed};
	} else {
		Vector3 defaultDir(0.0f, kBulletSpeed, 0.0f);
		velocity = TransformNormal(defaultDir, worldTransform_.matWorld_);
	}

	PlayerBullet* newBullet = new PlayerBullet();
	newBullet->Initialize(model_, worldTransform_.translation_, velocity);
	newBullet->SetEffectParticleSystem(effectParticles_);
	newBullet->SetCollisionAttribute(kCollisionAttributePlayer);
	newBullet->SetCollisionMask(~kCollisionAttributePlayer);

	bullets_.push_back(newBullet);
}

void Player::FireSkillBullet() {
	constexpr int32_t kSkillCooldownFrames = 45;
	constexpr float kSkillSearchRadius = 60.0f;

	if (!enemies_) {
		return;
	}

	Enemy* target = SkillBullet::FindNearestEnemy(*enemies_, GetWorldPosition(), kSkillSearchRadius);
	if (!target) {
		return;
	}

	SkillBullet* bullet = new SkillBullet();
	bullet->Initialize(model_, worldTransform_.translation_, enemies_, target, skillCurveRight_);
	skillCurveRight_ = !skillCurveRight_;

	bullet->SetEffectParticleSystem(effectParticles_);
	bullet->SetCollisionAttribute(kCollisionAttributePlayer);
	bullet->SetCollisionMask(~kCollisionAttributePlayer);

	bullets_.push_back(bullet);
	skillCooldown_ = kSkillCooldownFrames;
}

void Player::ApplyStatus(StatusEffect effect, int32_t frames) {
	switch (effect) {
	case StatusEffect::Slow:
		slowTimer_ = (std::max)(slowTimer_, frames);
		break;
	case StatusEffect::JumpSeal:
		jumpSealTimer_ = (std::max)(jumpSealTimer_, frames);
		break;
	default:
		break;
	}
}

void Player::Knockback(const Vector3& impulse) { worldTransform_.translation_.x += impulse.x; }

void Player::TakeDamage(int amount) {
	if (invincibleTimer_ > 0 || hp_ <= 0) {
		return;
	}
	hp_ = (std::max)(0, hp_ - amount);
	invincibleTimer_ = 60; // 1秒間の無敵時間
}

void Player::OnCollision() {
	// 敵本体や敵弾に当たったらHPを1減らす
	TakeDamage(1);
}

void Player::Draw(KamataEngine::Camera* camera) {
	// ★ プレイヤー本体は fish.glb（overrideTextureHandle に fish.png を指定）
	if (isAnimModelReady_ && animModel_) {
		animModel_->Draw(worldTransform_, *camera, fishTextureHandle_);
	} else {
		Model::PreDraw();
		model_->Draw(worldTransform_, *camera, textureHandle_);
		Model::PostDraw();
	}

	// ★ 弾は既存の model_ で描画
	Model::PreDraw();
	for (PlayerBullet* bullet : bullets_) {
		bullet->Draw(*camera);
	}
	Model::PostDraw();
}

KamataEngine::Vector3 Player::GetWorldPosition() const {
	KamataEngine::Vector3 worldPos;
	worldPos.x = worldTransform_.matWorld_.m[3][0];
	worldPos.y = worldTransform_.matWorld_.m[3][1];
	worldPos.z = worldTransform_.matWorld_.m[3][2];
	return worldPos;
}