#pragma once
#include "KamataEngine.h"
#include <array>

class Player;

// 視点モード（キー 1/2/3 で切り替え）
enum class CameraMode {
	TopDown,     // 1: 見下ろし（現状のまま）
	ThirdPerson, // 2: 第三人称（少し見下ろし＋少し右斜め）
	RightSide,   // 3: 自キャラの右側
};

/// <summary>
/// 自キャラ追従カメラ（視点切り替え対応）
/// </summary>
class CameraController {
public:
	void Initialize();
	// 一瞬で追従位置へ合わせる
	void Reset();
	// 毎フレーム追従して行列を更新
	void Update();

	void SetTarget(Player* target) { target_ = target; }
	void SetMode(CameraMode mode);
	CameraMode GetMode() const { return mode_; }
	const KamataEngine::Camera& GetCamera() const { return camera_; }

	// ★ 追加: 現在のターゲットオフセットを取得
	const KamataEngine::Vector3& GetTargetOffset() const { return targetOffset_; }

	// ★ 追加: 設定画面用（各カメラモードの距離調整UIを描画）
	void DrawSettingsImGui();
	// ★ 追加: デバッグ用ImGui（各カメラモードの座標XYZ・回転XYZを個別に調整）
	void DrawDebugImGui();
	// ★ 追加: 全カメラモードの距離・座標・回転を初期値に戻す
	void ResetAllModeOffsets();

	// ★ 追加: 指定カメラモード（0:TopDown, 1:ThirdPerson, 2:RightSide）の距離倍率を取得・設定
	float GetModeDistanceScale(int index) const;
	void SetModeDistanceScale(int index, float scale);

	// ★ 追加: カメラ演出トリガー
	void PlayDamageShake(float intensity = 0.8f, int durationFrames = 18);
	void PlayDeathZoom(int durationFrames = 75);
	bool IsDeathSequenceFinished() const { return isDeathZoom_ && deathTimer_ >= deathDuration_; }

private:
	KamataEngine::Camera camera_;
	Player* target_ = nullptr;

	CameraMode mode_ = CameraMode::TopDown;
	// 自キャラからの相対座標と、自キャラを見据える回転角（モードごとに SetMode で決まる）
	KamataEngine::Vector3 targetOffset_{0.0f, 30.0f, 0.0f}; // 座標軸: X = 左右・Y = 上下・Z = 前後
	KamataEngine::Vector3 targetRotation_{0.0f, 0.0f, 0.0f};
	KamataEngine::Vector3 destination_{};
	static inline const float kInterpolationRate = 0.1f;

	// ★ 追加: 各カメラモードごとの基準オフセット(XYZ)・基準回転(XYZ)・距離倍率
	std::array<KamataEngine::Vector3, 3> modeOffsets_{};
	std::array<KamataEngine::Vector3, 3> modeRotations_{};
	std::array<float, 3> modeDistanceScales_{1.0f, 1.0f, 1.0f};

	// ★ 追加: 被弾シェイク用パラメータ
	int shakeTimer_ = 0;
	int shakeDuration_ = 0;
	float shakeIntensity_ = 0.0f;

	// ★ 追加: 死亡時ズーム・傾き演出用パラメータ
	bool isDeathZoom_ = false;
	int deathTimer_ = 0;
	int deathDuration_ = 75;
	KamataEngine::Vector3 deathStartPos_{};
	KamataEngine::Vector3 deathStartRot_{};

	static inline bool sHasSavedSettings_ = false;
	static inline CameraMode sSavedMode_ = CameraMode::ThirdPerson;
	static inline std::array<KamataEngine::Vector3, 3> sSavedModeOffsets_{};
	static inline std::array<KamataEngine::Vector3, 3> sSavedModeRotations_{};
	static inline std::array<float, 3> sSavedModeDistanceScales_{1.0f, 1.0f, 1.0f};
};