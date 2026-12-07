#include "CameraController.h"
#include "Matrix4x4.h"
#include "Player.h"
#include <cassert>
#include <cmath>
#include <imgui.h>

using namespace KamataEngine;

namespace {
const float kPi = 3.14159265f;

// 各視点のデフォルト Offset 定数（XYZの基準方向・距離）
constexpr Vector3 kDefaultOffsets[3] = {
    {0.0f,    0.0f,     -30.0f  }, // TopDown    : 手前から正面
    {8.108f,  -16.216f, -17.000f}, // ThirdPerson: スクショ1の値
    {19.190f, -40.541f, 0.001f  }, // RightSide  : スクショ2の値
};

// 各視点のデフォルト Rotation 定数
constexpr Vector3 kDefaultRotations[3] = {
    {0.0f,    0.0f,    0.0f}, // TopDown    : 手前から正面
    {-0.849f, -0.310f, 0.0f}, // ThirdPerson: スクショ1の値
    {-1.528f, -0.552f, 0.0f}, // RightSide  : スクショ2の値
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
	// Initialize() で上書きされるので、その後に設定する
	camera_.farZ = 2000.0f;
	ResetAllModeOffsets();
	SetMode(CameraMode::TopDown);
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
}

void CameraController::SetMode(CameraMode mode) {
	mode_ = mode;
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
	Vector3 p = target_->GetWorldPosition();
	destination_ = {p.x + targetOffset_.x, p.y + targetOffset_.y, p.z + targetOffset_.z};
	camera_.translation_ = destination_;
	camera_.rotation_ = targetRotation_;

	// 自前でビュー行列を計算して転送
	camera_.matView = MakeCameraViewMatrix(camera_.rotation_, camera_.translation_);
	camera_.TransferMatrix();
}

void CameraController::Update() {
	assert(target_);

	// 視点切り替え（1 / 2 / 3 キー）
	Input* input = Input::GetInstance();
	if (input->TriggerKey(DIK_1)) {
		SetMode(CameraMode::TopDown);
	} else if (input->TriggerKey(DIK_2)) {
		SetMode(CameraMode::ThirdPerson);
	} else if (input->TriggerKey(DIK_3)) {
		SetMode(CameraMode::RightSide);
	}

	// 現在モードの基準オフセット(XYZ)・回転(XYZ)・距離倍率を反映
	int index = static_cast<int>(mode_);
	targetOffset_ = {
	    modeOffsets_[index].x * modeDistanceScales_[index],
	    modeOffsets_[index].y * modeDistanceScales_[index],
	    modeOffsets_[index].z * modeDistanceScales_[index],
	};
	targetRotation_ = modeRotations_[index];

	Vector3 p = target_->GetWorldPosition();
	destination_ = {p.x + targetOffset_.x, p.y + targetOffset_.y, p.z + targetOffset_.z};

	// 目標へLerpで少しずつ近づける（座標・回転とも）
	camera_.translation_.x += (destination_.x - camera_.translation_.x) * kInterpolationRate;
	camera_.translation_.y += (destination_.y - camera_.translation_.y) * kInterpolationRate;
	camera_.translation_.z += (destination_.z - camera_.translation_.z) * kInterpolationRate;
	camera_.rotation_.x += (targetRotation_.x - camera_.rotation_.x) * kInterpolationRate;
	camera_.rotation_.y += (targetRotation_.y - camera_.rotation_.y) * kInterpolationRate;
	camera_.rotation_.z += (targetRotation_.z - camera_.rotation_.z) * kInterpolationRate;

	// ★ 正しい回転順序でビュー行列を作成して転送
	camera_.matView = MakeCameraViewMatrix(camera_.rotation_, camera_.translation_);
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

	// 設定変更をカメラへ即座に反映
	if (target_) {
		Vector3 p = target_->GetWorldPosition();
		destination_ = {p.x + targetOffset_.x, p.y + targetOffset_.y, p.z + targetOffset_.z};
		camera_.translation_ = destination_;
		camera_.rotation_ = targetRotation_;
		camera_.matView = MakeCameraViewMatrix(camera_.rotation_, camera_.translation_);
		camera_.TransferMatrix();
	}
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