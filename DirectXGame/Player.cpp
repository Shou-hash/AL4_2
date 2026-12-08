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
	animModel_.reset(); // ★ 追加: モデル・テクスチャより先にスキンメッシュを解放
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
	hitBoxTransform_.Initialize(); // ★ この1行を追加
	input_ = Input::GetInstance();

	// 開始位置：上空(+Y)から落ちて最初の足場に着地する
	worldTransform_.translation_ = {0.0f, 10.0f, 0.0f};

	// 見た目の向き: 新しい座標軸(Y が上・Z が前)では、fish.glb は、回転なしで立つはず。向きが違うときは、ImGui の Model Rotation で調整する
	worldTransform_.rotation_ = modelRotation_;

	SetRadius(1.5f);
	SetCollisionAttribute(kCollisionAttributePlayer);
	SetCollisionMask(~kCollisionAttributePlayer);

	attackSeHandle_ = Audio::GetInstance()->LoadWave("Sound/PlayerAttack.mp3");
}

void Player::SetLightGroup(const KamataEngine::LightGroup* lightGroup) {
	if (animModel_) {
		animModel_->SetLightGroup(lightGroup);
	}
}

void Player::UpdateMatrix() {
	// 見た目の向き + 左右に動いたときの傾き(前後(Z)軸まわり)
	worldTransform_.rotation_ = {modelRotation_.x, modelRotation_.y, modelRotation_.z + lean_};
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
	constexpr float kLeanMax = 0.45f;      // 左右に動いたときの、最大の傾き[rad]
	constexpr float kLeanFollow = 0.12f;   // 傾きが、目標に追いつく速さ
	constexpr float kJumpPower = 0.45f;    // ジャンプ初速(+Y方向 = 上へ)
	constexpr float kGravity = 0.02f;      // 重力(-Y方向 = 下へ)
	constexpr float kStepTolerance = 1.0f; // 登れる段差の許容値
	constexpr float kFallLimitY = -30.0f;  // 落下復帰ライン（これより下へ落ちたら復帰）
	//constexpr float kFootHalfDepth = 1.1f; // 前後の足元判定幅

	// 状態異常タイマー更新
	if (slowTimer_ > 0) {
		--slowTimer_;
	}
	if (jumpSealTimer_ > 0) {
		--jumpSealTimer_;
	}

	// 足元(中心・左右・前後)の地面の高さ(Y)を調べるラムダ関数。いちばん高い所を返す
	auto sampleGroundY = [&](float testX, float testZ, float& outMaxY) -> bool {
		if (!stage_) {
			return false;
		}
		float yC = 0.0f, yL = 0.0f, yR = 0.0f, yF = 0.0f, yB = 0.0f;
		bool hitC = stage_->TryGetGroundY(testX, testZ, yC);
		bool hitL = stage_->TryGetGroundY(testX - footHalfWidth_, testZ, yL);
		bool hitR = stage_->TryGetGroundY(testX + footHalfWidth_, testZ, yR);
		bool hitF = stage_->TryGetGroundY(testX, testZ + footHalfDepth_, yF);
		bool hitB = stage_->TryGetGroundY(testX, testZ - footHalfDepth_, yB);
		if (!hitC && !hitL && !hitR && !hitF && !hitB) {
			return false;
		}
		outMaxY = -FLT_MAX;
		if (hitC) {
			outMaxY = (std::max)(outMaxY, yC);
		}
		if (hitL) {
			outMaxY = (std::max)(outMaxY, yL);
		}
		if (hitR) {
			outMaxY = (std::max)(outMaxY, yR);
		}
		if (hitF) {
			outMaxY = (std::max)(outMaxY, yF);
		}
		if (hitB) {
			outMaxY = (std::max)(outMaxY, yB);
		}
		return true;
	};

	// ---- 左右(X軸)移動と壁(急な段差)判定。入力は、デバッグでも、リリースでも、有効 ----
	float moveX = 0.0f;
	if (input_->PushKey(DIK_A) || input_->PushKey(DIK_LEFT)) {
		moveX -= kMoveSpeedX;
	}
	if (input_->PushKey(DIK_D) || input_->PushKey(DIK_RIGHT)) {
		moveX += kMoveSpeedX;
	}

	// 動いた向きへ傾く（入力と飛び出しの両方を反映）
	const float totalMoveX = moveX + knockbackVelX_;
	const float targetLean = -std::clamp(totalMoveX / kMoveSpeedX, -1.8f, 1.8f) * kLeanMax;
	lean_ += (targetLean - lean_) * kLeanFollow;

	if (totalMoveX != 0.0f) {
		float nextX = worldTransform_.translation_.x + totalMoveX;
		float nextGroundY = 0.0f;
		bool nextHasGround = sampleGroundY(nextX, worldTransform_.translation_.z, nextGroundY);
		float nextStandY = nextGroundY + playerHalfHeight_;

		// 移動先に地面があり、かつ現在位置より「登れないほど高い壁」になっている場合はX移動を止める
		if (nextHasGround && (nextStandY - worldTransform_.translation_.y) > kStepTolerance) {
			knockbackVelX_ = 0.0f; // 壁に当たったら吹き飛び停止
		} else {
			worldTransform_.translation_.x = nextX;
		}
	}

	// 飛び出し速度を徐々に減衰させる
	knockbackVelX_ *= 0.88f;
	if (std::fabs(knockbackVelX_) < 0.005f) {
		knockbackVelX_ = 0.0f;
	}

	// ---- 上下方向(Y軸)の接地・ジャンプ・落下処理 ----
	float groundY = 0.0f;
	bool hasGround = sampleGroundY(worldTransform_.translation_.x, worldTransform_.translation_.z, groundY);
	float standY = groundY + playerHalfHeight_;
	float prevY = worldTransform_.translation_.y;

	if (onGround_) {
		if (hasGround && std::fabs(standY - prevY) <= kStepTolerance) {
			// 地形に沿って走る
			worldTransform_.translation_.y = standY;
			velocityY_ = 0.0f;

			// ジャンプ（↑キー or Wキーで、上(+Y)方向へジャンプ）
			if (jumpSealTimer_ <= 0 && (input_->TriggerKey(DIK_UP) || input_->TriggerKey(DIK_W))) {
				velocityY_ = kJumpPower;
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
		velocityY_ -= kGravity;
		worldTransform_.translation_.y += velocityY_;

		// 着地判定：下(-Y)方向に落下し、地面の高さまで来たら着地
		if (hasGround && velocityY_ <= 0.0f && prevY >= standY - kStepTolerance && worldTransform_.translation_.y <= standY) {
			worldTransform_.translation_.y = standY;
			velocityY_ = 0.0f;
			onGround_ = true;
		}
	}

	// 落下限界を超えたらHPを1減らし、直前の足場の先頭へステージを巻き戻して復帰
	if (stage_ && worldTransform_.translation_.y < kFallLimitY) {
		TakeDamage(1);
		worldTransform_.translation_ = stage_->RewindAndGetRespawnPosition(worldTransform_.translation_.z);
		velocityY_ = 0.0f;
		knockbackVelX_ = 0.0f; // ★ 追加
		onGround_ = false;
	}

	if (isAnimModelReady_ && animModel_) {
		animModel_->Update(1.0f / 60.0f);
	}

	// 行列の再計算（見た目の向き + 傾き）
	UpdateMatrix();

	// 攻撃処理
	Attack();

	// 弾更新
	for (PlayerBullet* bullet : bullets_) {
		bullet->Update();
	}

	// ImGui表示
#ifdef _DEBUG
	ImGui::Begin("Player");
	ImGui::SliderFloat3("Position", &worldTransform_.translation_.x, -15.0f, 15.0f);
	ImGui::SliderFloat3("Model Rotation", &modelRotation_.x, -3.1416f, 3.1416f);
	// ★ ここを追加（実行中にスライダーで直接調整できる）
	ImGui::SliderFloat("Hit Width (X)", &footHalfWidth_, 0.1f, 5.0f);
	ImGui::SliderFloat("Hit Depth (Z)", &footHalfDepth_, 0.1f, 5.0f);
	ImGui::SliderFloat("Hit Height (Y)", &playerHalfHeight_, 0.1f, 5.0f);
	ImGui::Text("OnGround: %s", onGround_ ? "true" : "false");
	ImGui::End();
#endif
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
		// ターゲットがいないときは、まっすぐ前(+Z)へ
		velocity = {0.0f, 0.0f, kBulletSpeed};
	}

	PlayerBullet* newBullet = new PlayerBullet();
	newBullet->Initialize(model_, worldTransform_.translation_, velocity);
	newBullet->SetEffectParticleSystem(effectParticles_);
	newBullet->SetCollisionAttribute(kCollisionAttributePlayer);
	newBullet->SetCollisionMask(~kCollisionAttributePlayer);

	bullets_.push_back(newBullet);

	Audio::GetInstance()->PlayWave(attackSeHandle_, false, 0.6f);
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

	Audio::GetInstance()->PlayWave(attackSeHandle_, false, 0.6f);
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

// 吹き飛ばしは、左右(X)だけ（前後は、ステージが流れて進むので、動かさない）
void Player::Knockback(const Vector3& impulse) {
	float dirX = impulse.x;
	// X成分が小さすぎる（真後ろ・真正面からの爆発）場合でも左右どちらかに飛び出させる
	if (std::fabs(dirX) < 3.0f) {
		dirX = (dirX >= 0.0f) ? 8.0f : -8.0f;
	}
	knockbackVelX_ = dirX * 0.16f; // 初速（大きいほど勢いよく飛び出す）
	velocityY_ = 0.35f;            // 少し上へ浮き上がって飛び出す
	onGround_ = false;
}

void Player::TakeDamage(int amount) {
	if (invincibleTimer_ > 0 || hp_ <= 0) {
		return;
	}
	hp_ = (std::max)(0, hp_ - amount);
	invincibleTimer_ = 60; // 1秒間の無敵時間
	justDamaged_ = true;   // ★ 追加: 被弾・落下トリガーを立てる
}

void Player::OnCollision() {
	// 敵本体や敵弾に当たったらHPを1減らす
	TakeDamage(1);
}

void Player::Draw(KamataEngine::Camera* camera) {
	// プレイヤー本体
	if (isAnimModelReady_ && animModel_) {
		animModel_->Draw(worldTransform_, *camera, fishTextureHandle_);
	}

	// ★ 透明な泡シェーダは独自PSOのため Model::PreDraw() の外で描画する
	for (PlayerBullet* bullet : bullets_) {
		bullet->Draw(*camera);
	}

#ifdef _DEBUG
	Model::PreDraw();
	hitBoxTransform_.scale_ = {footHalfWidth_, playerHalfHeight_, footHalfDepth_};
	hitBoxTransform_.translation_ = worldTransform_.translation_;
	hitBoxTransform_.matWorld_ = MakeAffineMatrix(hitBoxTransform_.scale_, {0.0f, 0.0f, 0.0f}, hitBoxTransform_.translation_);
	hitBoxTransform_.TransferMatrix();
	model_->Draw(hitBoxTransform_, *camera, textureHandle_);
	Model::PostDraw();
#endif
}

KamataEngine::Vector3 Player::GetWorldPosition() const {
	KamataEngine::Vector3 worldPos;
	worldPos.x = worldTransform_.matWorld_.m[3][0];
	worldPos.y = worldTransform_.matWorld_.m[3][1];
	worldPos.z = worldTransform_.matWorld_.m[3][2];
	return worldPos;
}