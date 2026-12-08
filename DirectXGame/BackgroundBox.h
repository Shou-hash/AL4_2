#pragma once
#include "KamataEngine.h"
#include <array>
#include <memory>
#include <string>
#include <vector>

/// <summary>
/// 背景。PictureFrame の板4枚（下・前・後ろ・左）で箱状の空間を組み、
/// 内側に星(star2)と銀河(galaxy1〜3)を各板と同じ向きに配置し、左側に月(moon)を置く。
/// 上(+Y)と右(+X)は、カメラがあるので開けてある。箱はプレイヤーに追従する。
///
/// 座標軸: X = 左右・Y = 上下・Z = 前後（WorldAxis.h）。
/// 箱の中の配置データ(板の向き・星と銀河の位置・正面方向)は、旧座標系(Z が上下)で組み立ててあり、
/// ワールドへ置く・ライトへ渡すときだけ、WorldAxis で、新座標系へ変換する(見た目は、変わらない)。
/// 板の番号: 0 = 下の板(+Y向き。旧: 奥)・1 = 前の板(-Z向き。旧: 上)・2 = 後ろの板(+Z向き。旧: 下)・3 = 左の板(+X向き)
/// </summary>
class BackgroundBox {
public:
	void Initialize(KamataEngine::Model* frameModel, KamataEngine::Model* starModel, KamataEngine::Model* moonModel, const std::array<KamataEngine::Model*, 3>& galaxyModels);
	void Update(const KamataEngine::Vector3& playerPos, KamataEngine::LightGroup* lightGroup = nullptr);
	// 内部で Model::PreDraw(kNone)/PostDraw を行う
	void Draw(const KamataEngine::Camera& camera);

	// 各壁のポイントライトパラメータをリアルタイム調整する ImGui ウィンドウを描画
	void DrawImGui();

	// 月モデルの見た目上の中心ワールド座標を取得
	KamataEngine::Vector3 GetMoonCenterWorldPosition() const;

private:
	struct Part {
		KamataEngine::WorldTransform worldTransform;
		KamataEngine::Vector3 scale{1, 1, 1};
		KamataEngine::Vector3 rotation{0, 0, 0}; // 回転角（旧座標系。描くときに、新座標系の向きへ直す）
		KamataEngine::Vector3 offset{0, 0, 0};   // 箱の中心からの位置（旧座標系）
		KamataEngine::Vector3 forward{0, 0, 1};  // モデルが向いている正面方向ベクトル（旧座標系）
		int plateIndex = 0;                      // 属している壁の番号（0:下(+Y向き), 1:前(-Z向き), 2:後ろ(+Z向き), 3:左(+X向き)）
		int modelIndex = 0;                      // 銀河モデル番号（0:galaxy1, 1:galaxy2, 2:galaxy3）
	};

	// データ駆動用の星1個分の配置定義（必ず壁の内側に収まる正規化パラメータ）
	struct StarSpawnData {
		int plateIndex = 0; // 0:下(+Y向き), 1:前(-Z向き), 2:後ろ(+Z向き), 3:左(+X向き)
		float u = 0.0f;     // 壁面内の横位置（-0.90 〜 0.90 にクランプして壁外はみ出しを防止）
		float v = 0.0f;     // 壁面内の縦位置（-0.90 〜 0.90 にクランプして壁外はみ出しを防止）
		float depth = 1.5f; // 壁の内側への浮かし距離（壁貫通を防止）
		float scale = 1.2f; // 星の大きさ倍率
	};

	// 星ポイントライト1個分のオフセット・パラメータ（各星の座標・回転・スケールから自動算出）
	struct StarLightPart {
		KamataEngine::Vector3 offset{0, 0, 0}; // 箱の中心からの位置（星の正面方向へ押し出した座標。旧座標系）
		float scale = 1.2f;                    // 星のスケールに応じた照射半径・強度の倍率
		int plateIndex = 0;                    // 属する壁の番号
	};

	// 壁ごとのポイントライト調整パラメータ（ImGui で編集可能）
	struct WallLightParams {
		float intensity = 16.0f;                           // 基準輝度
		float radius = 34.0f;                              // 基準照射半径
		float decay = 1.0f;                                // 減衰率
		float surfaceMargin = 1.5f;                        // 星の正面表面から内向き法線方向へ押し出す距離
		KamataEngine::Vector3 posOffset{0.0f, 0.0f, 0.0f}; // ポイントライト座標の追加移動オフセット(X = 左右, Y = 上下, Z = 前後。新座標系)
		int quota = 2;                                     // この壁に割り当てるライト枠数（全壁合計8枠まで優先使用）
		KamataEngine::Vector3 color{1.0f, 0.72f, 0.25f};   // ライトカラー(RGB)
	};

	// ★ 追加：銀河1〜3ごとの調整パラメータ（ImGui で編集可能）
	struct GalaxyAdjustParams {
		float scaleMul = 1.0f;  // 拡大倍率
		float uShift = 0.0f;    // 横位置シフト（unitW に対する係数）
		float vRatio = 0.0f;    // 縦位置比率（halfHeight に対する係数）
		float rotZDeg = 180.0f; // ローカルZ回転角度（度数法）
	};

	// ImGui 用の壁パラメータを初期値にリセット
	void ResetWallLightParams();

	// ★ 追加：ImGui 用の銀河パラメータを初期値にリセット
	void ResetGalaxyParams();

	// 銀河（galaxy1〜3）の配置・大きさを構築する（星の重なり回避も再計算）
	void BuildGalaxiesAndStars();

	void UpdatePart(Part& part, const KamataEngine::Vector3& base);

	// データ駆動テーブルから星の配置データを読み込む（ファイルが無い場合は最大150個分の既定データを生成・保存する）
	std::vector<StarSpawnData> LoadStarLayoutData(const std::string& filePath) const;

	// 各星（stars_）の位置・回転（向いている壁の方向）・スケールからポイントライト座標を構築する
	void BuildStarLightsFromStars();

	// 星のポイントライト: プレイヤーに近い星から優先してポイントライトを更新する
	void UpdateStarLights(const KamataEngine::Vector3& center, KamataEngine::LightGroup* lightGroup);

	KamataEngine::Model* frameModel_ = nullptr;
	KamataEngine::Model* starModel_ = nullptr;
	KamataEngine::Model* moonModel_ = nullptr;
	std::array<KamataEngine::Model*, 3> galaxyModels_{};

	std::vector<std::unique_ptr<Part>> plates_;
	std::vector<std::unique_ptr<Part>> stars_;
	std::vector<std::unique_ptr<Part>> galaxies_; // 各壁に左→右の順で配置する銀河（4面×3個=12個）
	std::vector<StarLightPart> starLights_;
	Part moon_;

	float centerZ_ = 0.0f;         // 箱の中心の前後(Z)の位置（プレイヤーに追従）
	float starModelRadius_ = 1.0f; // 星モデルのローカル半径（全方向最大）
	float starModelFrontZ_ = 1.0f; // 星モデルのローカル正面(+Z)側の厚み
	bool firstUpdate_ = true;
	uint32_t frame_ = 0; // 星の瞬き用のフレーム数

	// ---- ImGui 調整用パラメータ ----
	std::array<WallLightParams, 4> wallLightParams_{};
	std::array<GalaxyAdjustParams, 3> galaxyParams_{}; // ★ 追加：0:galaxy1, 1:galaxy2, 2:galaxy3
	float starTwinkleAmount_ = 0.25f;                  // 星のライトの瞬きの幅（0 〜 1）
	float starTwinkleSpeed_ = 0.05f;                   // 星の瞬き速度
	float galaxyScaleMultiplier_ = 1.0f;               // 銀河（galaxy1〜3）全体の大きさ倍率

	// ---- 固定定数 ----
	static constexpr float kPlateScale = 2.5f;    // 板の拡大率
	static constexpr int kMaxStars = 150;         // 星の最大生成数（150個まで）
	static constexpr int kMaxStarLights = 150;    // 星のポイントライト最大数（星1つにつき1つ）
	static constexpr float kStarMarginUV = 0.90f; // 壁の端から内側に収める最大UV率（1.0未満で壁の外に出ない）
	static constexpr float kStarDepthMin = 1.0f;  // 壁からの最小距離(内側)
	static constexpr float kStarDepthMax = 3.5f;  // 壁からの最大距離(内側)
	static constexpr float kStarScaleMin = 0.8f;  // 星の大きさ(倍率)
	static constexpr float kStarScaleMax = 2.4f;
	static constexpr float kMoonScale = 12.0f;
	static constexpr int kFirstStarLightIndex = 2; // 0=ランタン, 1=月, 2〜=星

	KamataEngine::Vector3 moonLocalCenter_{0.0f, 0.0f, 0.0f}; // 月モデルのローカルメッシュ中心
};