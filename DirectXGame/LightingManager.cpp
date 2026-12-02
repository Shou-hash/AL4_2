#include "LightingManager.h"
#include <cmath>

using namespace KamataEngine;

// static メンバ変数の実体定義（月のオフセット座標）
Vector3 LightingManager::moonOffset_ = {-30.0f, 30.0f, -25.0f};

namespace {
Vector3 Normalized(const Vector3& v) {
	float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
	if (len == 0.0f)
		return {0.0f, 0.0f, 0.0f};
	return {v.x / len, v.y / len, v.z / len};
}
} // namespace

LightingManager::~LightingManager() {
	delete lightGroup_;
	delete stageLightGroup_;
}

void LightingManager::Initialize() {
	lightGroup_ = LightGroup::Create();
	stageLightGroup_ = LightGroup::Create();

	// 共通の初期ライティング設定を両方に適用
	LightGroup* groups[2] = {lightGroup_, stageLightGroup_};
	for (LightGroup* lg : groups) {
		// 環境光：夜の深みのある青
		lg->SetAmbientColor(ambientColor_);

		// 平行光源0：月明かりの方向光（青白）
		lg->SetDirLightActive(0, dirLight0Active_);
		lg->SetDirLightDir(0, Normalized(dirLight0Dir_));
		lg->SetDirLightColor(0, dirLight0Color_);

		// 平行光源1：輪郭強調（リムライト）
		lg->SetDirLightActive(1, dirLight1Active_);
		lg->SetDirLightDir(1, Normalized(dirLight1Dir_));
		lg->SetDirLightColor(1, dirLight1Color_);

		lg->SetDirLightActive(2, false);

		// 点光源0：プレイヤーのランタン（暖色）
		lg->SetPointLightActive(0, pointLight0Active_);
		lg->SetPointLightColor(0, pointLight0Color_);
		lg->SetPointLightIntensity(0, pointLight0Intensity_);
		lg->SetPointLightRadius(0, pointLight0Radius_);
		lg->SetPointLightDecay(0, pointLight0Decay_);

		// スポットライト・丸影は使わない
		for (int i = 0; i < LightGroup::kSpotLightNum; ++i) {
			lg->SetSpotLightActive(i, false);
		}
		for (int i = 0; i < LightGroup::kCircleShadowNum; ++i) {
			lg->SetCircleShadowActive(i, false);
		}
	}

	// 通常ライト側の点光源1：月のポイントライト
	lightGroup_->SetPointLightActive(1, pointLight1Active_);
	lightGroup_->SetPointLightColor(1, pointLight1Color_);
	lightGroup_->SetPointLightIntensity(1, pointLight1Intensity_);
	lightGroup_->SetPointLightRadius(1, pointLight1Radius_);
	lightGroup_->SetPointLightDecay(1, pointLight1Decay_);

	// ステージ専用ライト側の点光源1（月）および星用スロット(2〜)は無効化して今の見た目を固定
	for (int i = 1; i < LightGroup::kPointLightNum; ++i) {
		stageLightGroup_->SetPointLightActive(i, false);
	}

	lightGroup_->Update();
	stageLightGroup_->Update();
}

// 月の座標: X(左右)・Y(前進方向)は、プレイヤーに追従する。Z(落下方向)は、プレイヤーに追従せず固定にする
// (プレイヤー・カメラが落ちても、月は、一緒に落ちない。背景の箱の中心 Z = 0 と同じ基準)
Vector3 LightingManager::GetMoonPosition(const Vector3& playerPos) { return {playerPos.x + moonOffset_.x, playerPos.y + moonOffset_.y, moonOffset_.z}; }

void LightingManager::Update(const Vector3& playerPos) {
	// 環境光
	lightGroup_->SetAmbientColor(ambientColor_);

	// 平行光源0
	lightGroup_->SetDirLightActive(0, dirLight0Active_);
	lightGroup_->SetDirLightDir(0, Normalized(dirLight0Dir_));
	lightGroup_->SetDirLightColor(0, dirLight0Color_);

	// 平行光源1
	lightGroup_->SetDirLightActive(1, dirLight1Active_);
	lightGroup_->SetDirLightDir(1, Normalized(dirLight1Dir_));
	lightGroup_->SetDirLightColor(1, dirLight1Color_);

	// 点光源0（ランタン：プレイヤーの少し上・手前）
	Vector3 lanternPos = {playerPos.x + lanternOffset_.x, playerPos.y + lanternOffset_.y, playerPos.z + lanternOffset_.z};
	lightGroup_->SetPointLightActive(0, pointLight0Active_);
	lightGroup_->SetPointLightColor(0, pointLight0Color_);
	lightGroup_->SetPointLightIntensity(0, pointLight0Intensity_);
	lightGroup_->SetPointLightRadius(0, pointLight0Radius_);
	lightGroup_->SetPointLightDecay(0, pointLight0Decay_);
	lightGroup_->SetPointLightPos(0, lanternPos);

	// 点光源1（月のポイントライト：自由に調整可能）
	lightGroup_->SetPointLightActive(1, pointLight1Active_);
	lightGroup_->SetPointLightColor(1, pointLight1Color_);
	lightGroup_->SetPointLightIntensity(1, pointLight1Intensity_);
	lightGroup_->SetPointLightRadius(1, pointLight1Radius_);
	lightGroup_->SetPointLightDecay(1, pointLight1Decay_);

	lightGroup_->Update();

	// ステージ専用ライトの更新（ランタン追従のみ同期し、月や星のライトは影響させない）
	stageLightGroup_->SetPointLightPos(0, lanternPos);
	stageLightGroup_->Update();
}

void LightingManager::SetMoonLightPosition(const Vector3& moonCenterPos) {
	Vector3 lightPos = {
	    moonCenterPos.x + pointLight1Offset_.x,
	    moonCenterPos.y + pointLight1Offset_.y,
	    moonCenterPos.z + pointLight1Offset_.z,
	};
	lightGroup_->SetPointLightPos(1, lightPos);
	lightGroup_->Update();
}