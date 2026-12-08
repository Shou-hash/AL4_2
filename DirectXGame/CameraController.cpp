#include "CameraController.h"
#include "Matrix4x4.h"
#include "Player.h"
#include <cassert>
#include <cmath>
#ifdef _DEBUG
#include <imgui.h>
#endif

using namespace KamataEngine;

namespace {
const float kPi = 3.14159265f;

// 座標軸: X = 左右・Y = 上下・Z = 前後（WorldAxis.h）。以前の値（Z が上下・Y が前後）は、
//   位置 (x, y, z) → (x, -z, y)、回転は X 軸まわりに +90 度（1.5707963）足して、新しい軸に直した

// 各視点のデフォルト Offset 定数（プレイヤーからの相対位置。X = 左右・Y = 上下・Z = 前後）
constexpr Vector3 kDefaultOffsets[3] = {
    {0.0f,    30.0f,   0.0f    }, // TopDown    : 真上から見下ろす（+Z が画面の上）
    {8.108f,  17.000f, -16.216f}, // ThirdPerson: 少し右の後ろの上から
    {19.190f, -0.001f, -40.541f}, // RightSide  : 右の後ろから
};

// 各視点のデフォルト Rotation 定数（Euler角[rad]。X = 見下ろす角度・Y = 左右の向き）
constexpr Vector3 kDefaultRotations[3] = {
    {1.5707963f, 0.0f,    0.0f}, // TopDown    : 真下を見る
    {0.7218f,    -0.310f, 0.0f}, // ThirdPerson: 前を向いて、斜め下を見る
    {0.0428f,    -0.552f, 0.0f}, // RightSide  : ほぼ水平に、少し左を向く
};

// カメラ専用ビュー行列の計算（回転順序: Y(Yaw) -> X(Pitch) -> Z(Roll)）
Matrix4x4 MakeCameraViewMatrix(const Vector3& rot, const Vector3& translate) {
	float cx = std::cos(rot.x), sx = std::sin(rot.x);
	float cy = std::cos(rot.y), sy = std::sin(rot.y);
	float cz = std::cos(rot.z), sz = std::sin(rot.z);

	Matrix4x4 matRotX{}, matRotY{}, matRotZ{};
	matRotX.m[0][0] = 1.0f;
	matRotX.m[3][3] = 1.0f;
	matRotX.m[1][1] = cx;
	matRotX.m[1][2] = sx;
	matRotX.m[2][1] = -sx;
	matRotX.m[2][2] = cx;

	matRotY.m[1][1] = 1.0f;
	matRotY.m[3][3] = 1.0f;
	matRotY.m[0][0] = cy;
	matRotY.m[0][2] = -sy;
	matRotY.m[2][0] = sy;
	matRotY.m[2][2] = cy;

	matRotZ.m[2][2] = 1.0f;
	matRotZ.m[3][3] = 1.0f;
	matRotZ.m[0][0] = cz;
	matRotZ.m[0][1] = sz;
	matRotZ.m[1][0] = -sz;
	matRotZ.m[1][1] = cz;

	// ★ カメラ視点用に Yaw(Y) -> Pitch(X) -> Roll(Z) の順で合成してジンバルロックを防止
	Matrix4x4 matRot = Multiply(matRotY, Multiply(matRotX, matRotZ));

	Matrix4x4 world{};
	world.m[0][0] = matRot.m[0][0];
	world.m[0][1] = matRot.m[0][1];
	world.m[0][2] = matRot.m[0][2];
	world.m[0][3] = 0.0f;
	world.m[1][0] = matRot.m[1][0];
	world.m[1][1] = matRot.m[1][1];
	world.m[1][2] = matRot.m[1][2];
	world.m[1][3] = 0.0f;
	world.m[2][0] = matRot.m[2][0];
	world.m[2][1] = matRot.m[2][1];
	world.m[2][2] = matRot.m[2][2];
	world.m[2][3] = 0.0f;
	world.m[3][0] = translate.x;
	world.m[3][1] = translate.y;
	world.m[3][2] = translate.z;
	world.m[3][3] = 1.0f;

	// カメラのワールド行列の逆行列（ビュー行列）を作成
	Matrix4x4 view{};
	view.m[0][0] = world.m[0][0];
	view.m[0][1] = world.m[1][0];
	view.m[0][2] = world.m[2][0];
	view.m[0][3] = 0.0f;
	view.m[1][0] = world.m[0][1];
	view.m[1][1] = world.m[1][1];
	view.m[1][2] = world.m[2][1];
	view.m[1][3] = 0.0f;
	view.m[2][0] = world.m[0][2];
	view.m[2][1] = world.m[1][2];
	view.m[2][2] = world.m[2][2];
	view.m[2][3] = 0.0f;
	view.m[3][0] = -(world.m[3][0] * view.m[0][0] + world.m[3][1] * view.m[1][0] + world.m[3][2] * view.m[2][0]);
	view.m[3][1] = -(world.m[3][0] * view.m[0][1] + world.m[3][1] * view.m[1][1] + world.m[3][2] * view.m[2][1]);
	view.m[3][2] = -(world.m[3][0] * view.m[0][2] + world.m[3][1] * view.m[1][2] + world.m[3][2] * view.m[2][2]);
	view.m[3][3] = 1.0f;
	return view;
}
} // namespace

void CameraController::Initialize() {
	camera_.Initialize();
	camera_.farZ = 2000.0f;

	if (!sHasSavedSettings_) {
		ResetAllModeOffsets();
		sSavedMode_ = CameraMode::ThirdPerson;
		sHasSavedSettings_ = true;
	} else {
		modeOffsets_ = sSavedModeOffsets_;
		modeRotations_ = sSavedModeRotations_;
		modeDistanceScales_ = sSavedModeDistanceScales_;
	}

	SetMode(sSavedMode_);
	camera_.rotation_ = targetRotation_;
}

void CameraController::ResetAllModeOffsets() {
	for (int i = 0; i < 3; ++i) {
		modeOffsets_[i] = kDefaultOffsets[i];
		modeRotations_[i] = kDefaultRotations[i];
		modeDistanceScales_[i] = 1.0f;
	}
	int index = static_cast<int>(mode_);
	targetOffset_ = {
	    modeOffsets_[index].x * modeDistanceScales_[index],
	    modeOffsets_[index].y * modeDistanceScales_[index],
	    modeOffsets_[index].z * modeDistanceScales_[index],
	};
	targetRotation_ = modeRotations_[index];

	sSavedModeOffsets_ = modeOffsets_;
	sSavedModeRotations_ = modeRotations_;
	sSavedModeDistanceScales_ = modeDistanceScales_;
}

void CameraController::SetMode(CameraMode mode) {
	mode_ = mode;
	sSavedMode_ = mode;

	int index = static_cast<int>(mode);
	targetOffset_ = {
	    modeOffsets_[index].x * modeDistanceScales_[index],
	    modeOffsets_[index].y * modeDistanceScales_[index],
	    modeOffsets_[index].z * modeDistanceScales_[index],
	};
	targetRotation_ = modeRotations_[index];
}

void CameraController::Reset() {
	assert(target_);
	shakeTimer_ = 0;
	isDeathZoom_ = false;
	deathTimer_ = 0;

	Vector3 p = target_->GetWorldPosition();
	destination_ = {p.x + targetOffset_.x, p.y + targetOffset_.y, p.z + targetOffset_.z};
	camera_.translation_ = destination_;
	camera_.rotation_ = targetRotation_;

	camera_.matView = MakeCameraViewMatrix(camera_.rotation_, camera_.translation_);
	camera_.TransferMatrix();
}

void CameraController::PlayDamageShake(float intensity, int durationFrames) {
	shakeIntensity_ = intensity;
	shakeDuration_ = durationFrames;
	shakeTimer_ = durationFrames;
}

void CameraController::PlayDeathZoom(int durationFrames) {
	if (isDeathZoom_) {
		return;
	}
	isDeathZoom_ = true;
	deathTimer_ = 0;
	deathDuration_ = (durationFrames > 0) ? durationFrames : 1;
	deathStartPos_ = camera_.translation_;
	deathStartRot_ = camera_.rotation_;
	// 死亡直後は強めのシェイクも同時にかける
	PlayDamageShake(1.2f, 24);
}

void CameraController::Update() {
	assert(target_);
	Vector3 p = target_->GetWorldPosition();

	// ★ 死亡演出中：プレイヤーの斜め前上方へ近づきつつカメラを傾ける
	if (isDeathZoom_) {
		if (deathTimer_ < deathDuration_) {
			++deathTimer_;
		}
		float t = static_cast<float>(deathTimer_) / static_cast<float>(deathDuration_);
		// EaseOutCubic で滑らかに減速ズーム
		float inv = 1.0f - t;
		float eased = 1.0f - inv * inv * inv;

		// ズーム先の目標位置（プレイヤーの少し右・上・手前）と回転（見下ろし＋傾き）
		Vector3 goalPos = {p.x + 3.5f, p.y + 4.5f, p.z - 6.5f};
		Vector3 goalRot = {0.45f, -0.45f, 0.22f * eased};

		camera_.translation_.x = deathStartPos_.x + (goalPos.x - deathStartPos_.x) * eased;
		camera_.translation_.y = deathStartPos_.y + (goalPos.y - deathStartPos_.y) * eased;
		camera_.translation_.z = deathStartPos_.z + (goalPos.z - deathStartPos_.z) * eased;

		camera_.rotation_.x = deathStartRot_.x + (goalRot.x - deathStartRot_.x) * eased;
		camera_.rotation_.y = deathStartRot_.y + (goalRot.y - deathStartRot_.y) * eased;
		camera_.rotation_.z = deathStartRot_.z + (goalRot.z - deathStartRot_.z) * eased;
	} else {
		// 通常追従処理（1/2/3キー切り替え〜Lerp）
		Input* input = Input::GetInstance();
		if (input->TriggerKey(DIK_1)) {
			SetMode(CameraMode::TopDown);
		} else if (input->TriggerKey(DIK_2)) {
			SetMode(CameraMode::ThirdPerson);
		} else if (input->TriggerKey(DIK_3)) {
			SetMode(CameraMode::RightSide);
		}

		int index = static_cast<int>(mode_);
		targetOffset_ = {
		    modeOffsets_[index].x * modeDistanceScales_[index],
		    modeOffsets_[index].y * modeDistanceScales_[index],
		    modeOffsets_[index].z * modeDistanceScales_[index],
		};
		targetRotation_ = modeRotations_[index];

		destination_ = {p.x + targetOffset_.x, p.y + targetOffset_.y, p.z + targetOffset_.z};

		camera_.translation_.x += (destination_.x - camera_.translation_.x) * kInterpolationRate;
		camera_.translation_.y += (destination_.y - camera_.translation_.y) * kInterpolationRate;
		camera_.translation_.z += (destination_.z - camera_.translation_.z) * kInterpolationRate;
		camera_.rotation_.x += (targetRotation_.x - camera_.rotation_.x) * kInterpolationRate;
		camera_.rotation_.y += (targetRotation_.y - camera_.rotation_.y) * kInterpolationRate;
		camera_.rotation_.z += (targetRotation_.z - camera_.rotation_.z) * kInterpolationRate;
	}

	// ★ シェイク加算（カメラ座標自体は書き換えず、ビュー行列用の描画位置にだけ加算）
	Vector3 viewPos = camera_.translation_;
	if (shakeTimer_ > 0) {
		float ratio = static_cast<float>(shakeTimer_) / static_cast<float>(shakeDuration_);
		float amp = shakeIntensity_ * ratio;
		float randX = (static_cast<float>(rand()) / RAND_MAX * 2.0f - 1.0f) * amp;
		float randY = (static_cast<float>(rand()) / RAND_MAX * 2.0f - 1.0f) * amp;
		viewPos.x += randX;
		viewPos.y += randY;
		--shakeTimer_;
	}

	camera_.matView = MakeCameraViewMatrix(camera_.rotation_, viewPos);
	camera_.TransferMatrix();
}

float CameraController::GetModeDistanceScale(int index) const {
	if (index < 0 || index >= 3) {
		return 1.0f;
	}
	return modeDistanceScales_[index];
}

void CameraController::SetModeDistanceScale(int index, float scale) {
	if (index < 0 || index >= 3) {
		return;
	}
	if (scale < 0.25f) {
		scale = 0.25f;
	} else if (scale > 3.0f) {
		scale = 3.0f;
	}
	modeDistanceScales_[index] = scale;
	sSavedModeDistanceScales_[index] = scale; 

	// 現在選択中のカメラモードであればカメラ位置も即時更新
	int current = static_cast<int>(mode_);
	targetOffset_ = {
	    modeOffsets_[current].x * modeDistanceScales_[current],
	    modeOffsets_[current].y * modeDistanceScales_[current],
	    modeOffsets_[current].z * modeDistanceScales_[current],
	};
	targetRotation_ = modeRotations_[current];
	if (target_) {
		Vector3 p = target_->GetWorldPosition();
		destination_ = {p.x + targetOffset_.x, p.y + targetOffset_.y, p.z + targetOffset_.z};
		camera_.translation_ = destination_;
		camera_.rotation_ = targetRotation_;
		camera_.matView = MakeCameraViewMatrix(camera_.rotation_, camera_.translation_);
		camera_.TransferMatrix();
	}
}

void CameraController::DrawSettingsImGui() {
#ifdef _DEBUG
	ImGui::Text("Camera Mode");
	int currentMode = static_cast<int>(mode_);
	if (ImGui::RadioButton("1: TopDown", currentMode == 0)) {
		SetMode(CameraMode::TopDown);
	}
	ImGui::SameLine();
	if (ImGui::RadioButton("2: ThirdPerson", currentMode == 1)) {
		SetMode(CameraMode::ThirdPerson);
	}
	ImGui::SameLine();
	if (ImGui::RadioButton("3: RightSide", currentMode == 2)) {
		SetMode(CameraMode::RightSide);
	}

	ImGui::Separator();
	ImGui::Text("Camera Distance (Left: Near / Right: Far)");

	static const char* kModeLabels[3] = {
	    "1: TopDown",
	    "2: ThirdPerson",
	    "3: RightSide",
	};

	for (int i = 0; i < 3; ++i) {
		ImGui::PushID(i);
		// XYZを1つの距離スライダーに統合（左へずらすと近く、右へずらすと遠くなる）
		ImGui::SliderFloat(kModeLabels[i], &modeDistanceScales_[i], 0.25f, 3.0f, "%.2f");
		ImGui::SameLine();
		if (ImGui::Button("Reset")) {
			modeDistanceScales_[i] = 1.0f;
		}
		ImGui::PopID();
	}

	// 現在のXYZオフセット確認表示
	int index = static_cast<int>(mode_);
	targetOffset_ = {
	    modeOffsets_[index].x * modeDistanceScales_[index],
	    modeOffsets_[index].y * modeDistanceScales_[index],
	    modeOffsets_[index].z * modeDistanceScales_[index],
	};
	targetRotation_ = modeRotations_[index];
	ImGui::Text("Offset XYZ: (%.2f, %.2f, %.2f)", targetOffset_.x, targetOffset_.y, targetOffset_.z);

	ImGui::Separator();
	if (ImGui::Button("Reset All Cameras")) {
		ResetAllModeOffsets();
	}

	// ★ 追加：ImGuiスライダーやResetボタンでの変更を保存
	sSavedModeDistanceScales_ = modeDistanceScales_;

	// 設定変更をカメラへ即座に反映
	if (target_) {
		Vector3 p = target_->GetWorldPosition();
		destination_ = {p.x + targetOffset_.x, p.y + targetOffset_.y, p.z + targetOffset_.z};
		camera_.translation_ = destination_;
		camera_.rotation_ = targetRotation_;
		camera_.matView = MakeCameraViewMatrix(camera_.rotation_, camera_.translation_);
		camera_.TransferMatrix();
		sSavedModeOffsets_ = modeOffsets_;
		sSavedModeRotations_ = modeRotations_;
		sSavedModeDistanceScales_ = modeDistanceScales_;
	}
	ImGui::End();
#endif
}

void CameraController::DrawDebugImGui() {
#ifdef _DEBUG
	if (ImGui::Begin("Camera Debug (Offset & Rotation)")) {
		int currentMode = static_cast<int>(mode_);
		if (ImGui::RadioButton("1: TopDown", currentMode == 0)) {
			SetMode(CameraMode::TopDown);
		}
		ImGui::SameLine();
		if (ImGui::RadioButton("2: ThirdPerson", currentMode == 1)) {
			SetMode(CameraMode::ThirdPerson);
		}
		ImGui::SameLine();
		if (ImGui::RadioButton("3: RightSide", currentMode == 2)) {
			SetMode(CameraMode::RightSide);
		}

		if (ImGui::Button("Reset All Modes")) {
			ResetAllModeOffsets();
		}

		ImGui::Separator();

		static const char* kModeNames[3] = {
		    "Mode 1: TopDown",
		    "Mode 2: ThirdPerson",
		    "Mode 3: RightSide",
		};

		for (int i = 0; i < 3; ++i) {
			ImGui::PushID(i);
			ImGuiTreeNodeFlags flags = (i == static_cast<int>(mode_)) ? ImGuiTreeNodeFlags_DefaultOpen : 0;
			if (ImGui::CollapsingHeader(kModeNames[i], flags)) {
				ImGui::Text("Offset (Position)");
				ImGui::DragFloat("Offset X", &modeOffsets_[i].x, 0.1f, -200.0f, 200.0f, "%.3f");
				ImGui::DragFloat("Offset Y", &modeOffsets_[i].y, 0.1f, -200.0f, 200.0f, "%.3f");
				ImGui::DragFloat("Offset Z", &modeOffsets_[i].z, 0.1f, -200.0f, 200.0f, "%.3f");

				ImGui::Spacing();
				ImGui::Text("Rotation (Euler Rad)");
				ImGui::DragFloat("Rotation X", &modeRotations_[i].x, 0.005f, -kPi * 2.0f, kPi * 2.0f, "%.3f");
				ImGui::DragFloat("Rotation Y", &modeRotations_[i].y, 0.005f, -kPi * 2.0f, kPi * 2.0f, "%.3f");
				ImGui::DragFloat("Rotation Z", &modeRotations_[i].z, 0.005f, -kPi * 2.0f, kPi * 2.0f, "%.3f");

				ImGui::Spacing();
				ImGui::SliderFloat("Distance Scale", &modeDistanceScales_[i], 0.25f, 3.0f, "%.2f");

				if (ImGui::Button("Reset This Mode")) {
					modeOffsets_[i] = kDefaultOffsets[i];
					modeRotations_[i] = kDefaultRotations[i];
					modeDistanceScales_[i] = 1.0f;
				}
			}
			ImGui::PopID();
		}
	}
	ImGui::End();
#endif
}