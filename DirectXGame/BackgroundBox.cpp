#include "BackgroundBox.h"
#include "LightingManager.h"
#include "Matrix4x4.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>
#include <vector>

#ifdef USE_IMGUI
#include <imgui.h>
#endif

using namespace KamataEngine;

namespace {
const float kPi = 3.14159265f;

// 偏りなく0〜1の値を返す低食い違い列（ハルツォン数列）
float Halton(int index, int base) {
	float f = 1.0f;
	float r = 0.0f;
	int i = index;
	while (i > 0) {
		f /= static_cast<float>(base);
		r += f * static_cast<float>(i % base);
		i /= base;
	}
	return r;
}

struct Bounds {
	float minX = 0, maxX = 0, minY = 0, maxY = 0, minZ = 0, maxZ = 0;
};

Bounds CalcBounds(Model* model) {
	Bounds b;
	bool first = true;
	for (const auto& mesh : model->GetMeshes()) {
		for (const Mesh::VertexPosNormalUv& v : mesh->GetVertices()) {
			if (first) {
				b.minX = b.maxX = v.pos.x;
				b.minY = b.maxY = v.pos.y;
				b.minZ = b.maxZ = v.pos.z;
				first = false;
			} else {
				b.minX = (std::min)(b.minX, v.pos.x);
				b.maxX = (std::max)(b.maxX, v.pos.x);
				b.minY = (std::min)(b.minY, v.pos.y);
				b.maxY = (std::max)(b.maxY, v.pos.y);
				b.minZ = (std::min)(b.minZ, v.pos.z);
				b.maxZ = (std::max)(b.maxZ, v.pos.z);
			}
		}
	}
	assert(!first);
	return b;
}

// 回転角(Euler角)から、モデルのローカル正面(+Z)がワールドで向いている単位ベクトルを計算する
Vector3 CalcForwardFromRotation(const Vector3& rotation) {
	const Matrix4x4 rotMat = MakeAffineMatrix({1.0f, 1.0f, 1.0f}, rotation, {0.0f, 0.0f, 0.0f});
	// ローカル +Z (0, 0, 1) に回転行列を適用（行ベクトル基準: 3行目 m[2][0..2]）
	Vector3 fwd = {rotMat.m[2][0], rotMat.m[2][1], rotMat.m[2][2]};
	const float len = std::sqrt(fwd.x * fwd.x + fwd.y * fwd.y + fwd.z * fwd.z);
	if (len > 0.0001f) {
		fwd.x /= len;
		fwd.y /= len;
		fwd.z /= len;
	}
	return fwd;
}
} // namespace

void BackgroundBox::ResetWallLightParams() {
	const Vector3 defaultColor = {1.0f, 0.72f, 0.25f};
	const Vector3 defaultPosOffset = {0.0f, 0.0f, 0.0f};
	// 0: 奥の壁 (-Z向き)
	wallLightParams_[0] = {20.0f, 55.0f, 1.0f, 1.5f, defaultPosOffset, 3, defaultColor};
	// 1: 上の壁 (-Y向き)
	wallLightParams_[1] = {45.0f, 70.0f, 1.0f, 0.6f, defaultPosOffset, 2, defaultColor};
	// 2: 下の壁 (+Y向き)
	wallLightParams_[2] = {45.0f, 70.0f, 1.0f, 0.6f, defaultPosOffset, 2, defaultColor};
	// 3: 左の壁 (+X向き)
	wallLightParams_[3] = {20.0f, 55.0f, 1.0f, 1.5f, defaultPosOffset, 1, defaultColor};

	starTwinkleAmount_ = 0.25f;
	starTwinkleSpeed_ = 0.05f;
}

std::vector<BackgroundBox::StarSpawnData> BackgroundBox::LoadStarLayoutData(const std::string& filePath) const {
	// 50個分の既定配置テーブル（4枚の壁にバランス良く散らしたベースデータ）
	// {plateIndex, u(-0.9〜0.9), v(-0.9〜0.9), depth(1.0〜3.5), scale}
	static const StarSpawnData kBaseTable[50] = {
	    // 0: 奥の板（18個）
	    {0, -0.84f, 0.74f,  1.4f, 1.8f},
	    {0, -0.78f, -0.68f, 2.1f, 1.3f},
	    {0, -0.65f, 0.15f,  1.7f, 1.5f},
	    {0, -0.52f, -0.40f, 2.2f, 1.2f},
	    {0, -0.44f, 0.62f,  2.6f, 1.9f},
	    {0, -0.35f, 0.25f,  1.8f, 2.1f},
	    {0, -0.24f, -0.76f, 1.5f, 1.4f},
	    {0, -0.10f, 0.72f,  2.8f, 1.1f},
	    {0, -0.04f, -0.18f, 2.0f, 1.7f},
	    {0, 0.05f,  -0.60f, 1.5f, 1.6f},
	    {0, 0.16f,  0.48f,  2.4f, 1.2f},
	    {0, 0.28f,  0.12f,  2.5f, 2.2f},
	    {0, 0.38f,  -0.44f, 1.9f, 1.5f},
	    {0, 0.48f,  0.58f,  1.3f, 1.3f},
	    {0, 0.58f,  0.05f,  2.7f, 1.8f},
	    {0, 0.66f,  -0.22f, 2.0f, 1.9f},
	    {0, 0.75f,  0.70f,  1.6f, 1.1f},
	    {0, 0.82f,  -0.75f, 1.7f, 1.0f},
	    // 1: 上の板（12個）
	    {1, -0.82f, 0.42f,  1.5f, 1.4f},
	    {1, -0.72f, -0.45f, 1.6f, 1.5f},
	    {1, -0.56f, 0.10f,  2.2f, 1.8f},
	    {1, -0.40f, 0.35f,  2.4f, 2.0f},
	    {1, -0.22f, -0.66f, 1.8f, 1.3f},
	    {1, -0.08f, -0.20f, 1.3f, 1.2f},
	    {1, 0.08f,  0.68f,  2.5f, 1.6f},
	    {1, 0.22f,  0.55f,  2.7f, 1.7f},
	    {1, 0.39f,  -0.12f, 1.4f, 1.9f},
	    {1, 0.55f,  -0.62f, 1.9f, 1.4f},
	    {1, 0.68f,  0.44f,  2.3f, 1.3f},
	    {1, 0.76f,  0.18f,  2.1f, 1.1f},
	    // 2: 下の板（10個）
	    {2, -0.80f, -0.38f, 1.6f, 1.5f},
	    {2, -0.68f, 0.42f,  1.8f, 1.3f},
	    {2, -0.48f, -0.12f, 2.1f, 1.7f},
	    {2, -0.25f, -0.50f, 2.3f, 1.9f},
	    {2, -0.05f, 0.64f,  1.5f, 1.2f},
	    {2, 0.12f,  0.28f,  1.4f, 1.5f},
	    {2, 0.30f,  -0.68f, 2.4f, 1.8f},
	    {2, 0.46f,  -0.15f, 2.6f, 1.2f},
	    {2, 0.62f,  0.22f,  1.9f, 1.4f},
	    {2, 0.74f,  0.60f,  1.7f, 2.0f},
	    // 3: 左の板（10個）
	    {3, -0.78f, -0.42f, 1.7f, 1.4f},
	    {3, -0.62f, 0.52f,  1.5f, 1.7f},
	    {3, -0.45f, 0.08f,  2.0f, 1.3f},
	    {3, -0.28f, -0.35f, 2.2f, 1.2f},
	    {3, -0.10f, 0.66f,  1.6f, 1.8f},
	    {3, 0.08f,  0.15f,  1.9f, 2.1f},
	    {3, 0.25f,  -0.22f, 2.4f, 1.5f},
	    {3, 0.42f,  -0.58f, 2.5f, 1.4f},
	    {3, 0.58f,  0.10f,  1.8f, 1.9f},
	    {3, 0.70f,  0.40f,  1.3f, 1.6f},
	};

	std::vector<StarSpawnData> result;
	result.reserve(kMaxStars);

	std::ifstream ifs(filePath);
	if (ifs.is_open()) {
		std::string line;
		while (std::getline(ifs, line) && static_cast<int>(result.size()) < kMaxStars) {
			if (line.empty() || line[0] == '#') {
				continue;
			}
			std::stringstream ss(line);
			std::string token;
			StarSpawnData data{};
			if (std::getline(ss, token, ',')) {
				data.plateIndex = std::stoi(token);
			}
			if (std::getline(ss, token, ',')) {
				data.u = std::stof(token);
			}
			if (std::getline(ss, token, ',')) {
				data.v = std::stof(token);
			}
			if (std::getline(ss, token, ',')) {
				data.depth = std::stof(token);
			}
			if (std::getline(ss, token, ',')) {
				data.scale = std::stof(token);
			}
			result.push_back(data);
		}
	}

	// ファイルが無い、または行数が150個に満たない場合は既定データで補完し、CSVを自動生成する
	if (static_cast<int>(result.size()) < kMaxStars) {
		static const int kPlatePattern[5] = {0, 0, 1, 2, 3};
		for (int i = static_cast<int>(result.size()); i < kMaxStars; ++i) {
			if (i < 50) {
				result.push_back(kBaseTable[i]);
			} else {
				const int seq = i - 49; // 1 〜 100
				StarSpawnData d{};
				d.plateIndex = kPlatePattern[i % 5];
				d.u = (Halton(seq, 2) * 2.0f - 1.0f) * kStarMarginUV;
				d.v = (Halton(seq, 3) * 2.0f - 1.0f) * kStarMarginUV;
				d.depth = kStarDepthMin + (kStarDepthMax - kStarDepthMin) * Halton(seq, 5);
				d.scale = kStarScaleMin + (kStarScaleMax - kStarScaleMin) * Halton(seq, 7);
				result.push_back(d);
			}
		}
		std::filesystem::path p(filePath);
		if (p.has_parent_path()) {
			std::filesystem::create_directories(p.parent_path());
		}
		std::ofstream ofs(filePath);
		if (ofs.is_open()) {
			ofs << "# plateIndex(0-3), u(-0.90..0.90), v(-0.90..0.90), depth(1.0..3.5), scale (max 150 rows)\n";
			for (const auto& d : result) {
				ofs << d.plateIndex << ", " << d.u << ", " << d.v << ", " << d.depth << ", " << d.scale << "\n";
			}
		}
	}

	return result;
}

void BackgroundBox::BuildStarLightsFromStars() {
	starLights_.clear();
	starLights_.reserve(stars_.size());

	for (const auto& star : stars_) {
		// 星の実際の回転角（rotation）から正面ベクトル（壁の内側を向く方向）を算出
		// 0:奥壁 -> (0, 0, -1) Z軸手前方向へ
		// 1:上壁 -> (0, -1, 0) Y軸下方向へ
		// 2:下壁 -> (0, +1, 0) Y軸上方向へ
		// 3:左壁 -> (+1, 0, 0) X軸右方向へ
		const Vector3 forwardDir = CalcForwardFromRotation(star->rotation);

		// 星のスケール（各軸の最大倍率）を取得
		const float starScale = (std::max)({star->scale.x, star->scale.y, star->scale.z});

		const int pIdx = std::clamp(star->plateIndex, 0, 3);
		const WallLightParams& wallParam = wallLightParams_[static_cast<size_t>(pIdx)];
		const bool isYWall = (pIdx == 1 || pIdx == 2);

		// 壁ごとの surfaceMargin と追加座標オフセット(posOffset)を使ってライト座標を算出
		const float baseThickness = isYWall ? (starModelFrontZ_ * starScale * 0.6f) : (starModelFrontZ_ * starScale);
		const float pushDistance = baseThickness + wallParam.surfaceMargin;

		StarLightPart lp{};
		lp.offset = {
		    star->offset.x + forwardDir.x * pushDistance + wallParam.posOffset.x, star->offset.y + forwardDir.y * pushDistance + wallParam.posOffset.y,
		    star->offset.z + forwardDir.z * pushDistance + wallParam.posOffset.z};
		lp.scale = starScale;
		lp.plateIndex = pIdx;

		starLights_.push_back(lp);
	}
}

void BackgroundBox::Initialize(Model* frameModel, Model* starModel, Model* moonModel) {
	frameModel_ = frameModel;
	starModel_ = starModel;
	moonModel_ = moonModel;

	// 壁ごとのポイントライトパラメータを初期化
	ResetWallLightParams();

	// 星モデルのローカルサイズを計算（ポイントライトが星モデルのメッシュ内部に埋もれないよう正面側へ押し出す基準）
	const Bounds sb = CalcBounds(starModel);
	const float starHalfX = (std::max)(std::abs(sb.minX), std::abs(sb.maxX));
	const float starHalfY = (std::max)(std::abs(sb.minY), std::abs(sb.maxY));
	const float starHalfZ = (std::max)(std::abs(sb.minZ), std::abs(sb.maxZ));
	starModelRadius_ = (std::max)({starHalfX, starHalfY, starHalfZ});
	// 星モデルの正面(+Z)側の厚み（最低でも starModelRadius_ の半分は確保）
	starModelFrontZ_ = (std::max)(std::abs(sb.maxZ), starModelRadius_ * 0.5f);

	// 板のサイズ(モデルの頂点から計算)。A=長辺(X)、B=短辺(Y)。板の正面はローカル+Z
	const Bounds fb = CalcBounds(frameModel);
	const float s = kPlateScale;
	const float A = (fb.maxX - fb.minX) * s;
	const float B = (fb.maxY - fb.minY) * s;
	const float frontZ = fb.maxZ * s; // 正面までの距離(スケール後)

	// 箱の半径。X方向=A、Y方向=B、Z方向=B（上下の板の短辺がZ方向を作る）
	const float hx = A * 0.5f;
	const float hy = B * 0.5f;
	const float hz = B * 0.5f;

	// 板：{内向き法線, 回転, スケール, 箱の中心から板の面までのオフセット}
	struct PlateDef {
		Vector3 normal;
		Vector3 rotation;
		Vector3 scale;
		Vector3 face; // 箱の中心から、板の面(内側)への位置
	};
	const PlateDef defs[4] = {
	    {{0, 0, -1}, {0, kPi, 0},         {s, s, s},         {0, 0, hz} }, // 0: 奥の壁（正面は -Z）
	    {{0, -1, 0}, {kPi * 0.5f, 0, 0},  {s, s, s},         {0, hy, 0} }, // 1: 上の壁（正面は -Y）
	    {{0, 1, 0},  {-kPi * 0.5f, 0, 0}, {s, s, s},         {0, -hy, 0}}, // 2: 下の壁（正面は +Y）
	    {{1, 0, 0},  {0, kPi * 0.5f, 0},  {s * B / A, s, s}, {-hx, 0, 0}}, // 3: 左の壁（正面は +X）
	};

	for (int idx = 0; idx < 4; ++idx) {
		const PlateDef& d = defs[idx];
		auto plate = std::make_unique<Part>();
		plate->worldTransform.Initialize();
		plate->scale = d.scale;
		plate->rotation = d.rotation;
		plate->forward = d.normal; // 内向き法線方向をモデルの正面方向とする
		plate->plateIndex = idx;
		const float back = frontZ * d.scale.z / s;
		plate->offset = {d.face.x - d.normal.x * back, d.face.y - d.normal.y * back, d.face.z - d.normal.z * back};
		plates_.push_back(std::move(plate));
	}

	// 1. データ駆動テーブル（stars.csv）から最大150個分の星配置を読み込み、必ず壁の内側に収まるようクランプして生成する
	const std::vector<StarSpawnData> starDataList = LoadStarLayoutData("Resources/data/stars.csv");
	const int starCount = (std::min)(static_cast<int>(starDataList.size()), kMaxStars);
	for (int i = 0; i < starCount; ++i) {
		const StarSpawnData& sd = starDataList[static_cast<size_t>(i)];

		const int plateIdx = std::clamp(sd.plateIndex, 0, 3);
		const PlateDef& d = defs[plateIdx];
		const float u = std::clamp(sd.u, -kStarMarginUV, kStarMarginUV);
		const float v = std::clamp(sd.v, -kStarMarginUV, kStarMarginUV);
		const float maxSafeDepth = (std::min)(kStarDepthMax, (std::min)(hx, (std::min)(hy, hz)) * 0.5f);
		const float depth = std::clamp(sd.depth, kStarDepthMin, maxSafeDepth);
		const float k = std::clamp(sd.scale, kStarScaleMin, kStarScaleMax);

		auto star = std::make_unique<Part>();
		star->worldTransform.Initialize();
		star->scale = {k, k, k};
		star->rotation = d.rotation;
		star->forward = CalcForwardFromRotation(star->rotation); // 回転から正面方向を算出
		star->plateIndex = plateIdx;

		Vector3 p = d.face;
		if (d.normal.z != 0.0f) { // 奥の板：XY平面
			p.x = u * hx;
			p.y = v * hy;
		} else if (d.normal.y != 0.0f) { // 上下の板：XZ平面
			p.x = u * hx;
			p.z = v * hz;
		} else { // 左の板：YZ平面
			p.y = v * hy;
			p.z = u * hz;
		}
		star->offset = {p.x + d.normal.x * depth, p.y + d.normal.y * depth, p.z + d.normal.z * depth};
		stars_.push_back(std::move(star));
	}

	// 2. 生成された各星の座標・回転（壁が向いている方向）・スケールからポイントライト座標を構築する
	BuildStarLightsFromStars();

	// 月：X軸に 90度 (kPi * 0.5f) 回転を加えて縦に立たせる
	moon_.worldTransform.Initialize();
	moon_.scale = {kMoonScale, kMoonScale, kMoonScale};
	moon_.rotation = {kPi * 0.5f, kPi, 0.0f};
	moon_.forward = {0.0f, 0.0f, -1.0f};

	const Bounds mb = CalcBounds(moonModel);
	moonLocalCenter_ = {
	    (mb.minX + mb.maxX) * 0.5f,
	    (mb.minY + mb.maxY) * 0.5f,
	    (mb.minZ + mb.maxZ) * 0.5f,
	};
}

// クラスのメンバ関数として追加
Vector3 BackgroundBox::GetMoonCenterWorldPosition() const {
	const Matrix4x4& m = moon_.worldTransform.matWorld_;
	return {
	    moonLocalCenter_.x * m.m[0][0] + moonLocalCenter_.y * m.m[1][0] + moonLocalCenter_.z * m.m[2][0] + m.m[3][0],
	    moonLocalCenter_.x * m.m[0][1] + moonLocalCenter_.y * m.m[1][1] + moonLocalCenter_.z * m.m[2][1] + m.m[3][1],
	    moonLocalCenter_.x * m.m[0][2] + moonLocalCenter_.y * m.m[1][2] + moonLocalCenter_.z * m.m[2][2] + m.m[3][2],
	};
}

void BackgroundBox::UpdatePart(Part& part, const Vector3& base) {
	WorldTransform& wt = part.worldTransform;
	wt.scale_ = part.scale;
	wt.rotation_ = part.rotation;
	wt.translation_ = {base.x + part.offset.x, base.y + part.offset.y, base.z + part.offset.z};
	wt.matWorld_ = MakeAffineMatrix(wt.scale_, wt.rotation_, wt.translation_);
	wt.TransferMatrix();
}

void BackgroundBox::Update(const Vector3& playerPos, LightGroup* lightGroup) {
	// 箱の中心：X・Yともにプレイヤーの移動に遅れなく追従させる
	firstUpdate_ = false;
	centerY_ = playerPos.y;
	const Vector3 center = {playerPos.x, centerY_, 0.0f};

	for (auto& plate : plates_) {
		UpdatePart(*plate, center);
	}
	for (auto& star : stars_) {
		UpdatePart(*star, center);
	}

	// 月：ライトの位置と同じ場所（左・上・空）
	moon_.offset = {0, 0, 0};
	UpdatePart(moon_, LightingManager::GetMoonPosition(playerPos));

	++frame_;
	if (lightGroup) {
		UpdateStarLights(center, lightGroup);
		lightGroup->Update();
	}
}

void BackgroundBox::UpdateStarLights(const Vector3& center, LightGroup* lightGroup) {
	// LightGroup のポイントライト総数（10個）から、ランタン(0)と月(1)を引いた残り（8個）を使う
	const int availableLights = static_cast<int>(LightGroup::kPointLightNum) - kFirstStarLightIndex;
	if (availableLights <= 0 || starLights_.empty()) {
		return;
	}

	// 壁ごと（0:奥, 1:上, 2:下, 3:左）に、カメラ・画面中央から見やすい順でソートする
	struct LightCandidate {
		size_t index;
		float score;
		Vector3 worldPos;
	};
	std::vector<LightCandidate> perPlate[4];
	for (size_t i = 0; i < starLights_.size(); ++i) {
		const StarLightPart& lp = starLights_[i];
		const int pIdx = std::clamp(lp.plateIndex, 0, 3);
		const Vector3 worldPos = {center.x + lp.offset.x, center.y + lp.offset.y, center.z + lp.offset.z};

		// X中央に近い星を優先し、Y軸向きの壁(1, 2)は奥側(Z > 0)に映りやすい星を優先する
		float score = lp.offset.x * lp.offset.x;
		if (pIdx == 1 || pIdx == 2) {
			score += (lp.offset.z < 0.0f) ? (lp.offset.z * lp.offset.z * 2.0f) : 0.0f;
		} else {
			score += lp.offset.y * lp.offset.y;
		}

		perPlate[pIdx].push_back({i, score, worldPos});
	}

	for (int p = 0; p < 4; ++p) {
		std::sort(perPlate[p].begin(), perPlate[p].end(), [](const LightCandidate& a, const LightCandidate& b) { return a.score < b.score; });
	}

	// 4枚の壁からそれぞれの quota 設定に応じて最大8個を選ぶ
	std::vector<LightCandidate> selected;
	selected.reserve(availableLights);

	for (int p = 0; p < 4; ++p) {
		const int quota = (std::max)(0, wallLightParams_[static_cast<size_t>(p)].quota);
		const int count = (std::min)(quota, static_cast<int>(perPlate[p].size()));
		for (int k = 0; k < count && static_cast<int>(selected.size()) < availableLights; ++k) {
			selected.push_back(perPlate[p][static_cast<size_t>(k)]);
		}
	}

	// 枠が余っていれば残りの星から補充する
	for (int p = 0; p < 4 && static_cast<int>(selected.size()) < availableLights; ++p) {
		const int quota = (std::max)(0, wallLightParams_[static_cast<size_t>(p)].quota);
		for (size_t k = static_cast<size_t>(quota); k < perPlate[p].size() && static_cast<int>(selected.size()) < availableLights; ++k) {
			selected.push_back(perPlate[p][k]);
		}
	}

	// 選ばれた星に各壁ごとのポイントライト設定を適用する（0=ランタン, 1=月 は触らない）
	const int activeCount = static_cast<int>(selected.size());
	for (int i = 0; i < activeCount; ++i) {
		const int lightIndex = kFirstStarLightIndex + i;
		if (lightIndex < kFirstStarLightIndex || lightIndex >= static_cast<int>(LightGroup::kPointLightNum)) {
			continue;
		}
		const LightCandidate& cand = selected[static_cast<size_t>(i)];
		const StarLightPart& lp = starLights_[cand.index];
		const int pIdx = std::clamp(lp.plateIndex, 0, 3);
		const WallLightParams& wallParam = wallLightParams_[static_cast<size_t>(pIdx)];

		const float twinkle = 1.0f + std::sin(static_cast<float>(frame_) * starTwinkleSpeed_ + static_cast<float>(cand.index) * 1.7f) * starTwinkleAmount_;

		lightGroup->SetPointLightActive(lightIndex, true);
		lightGroup->SetPointLightColor(lightIndex, wallParam.color);
		lightGroup->SetPointLightIntensity(lightIndex, wallParam.intensity * twinkle);
		lightGroup->SetPointLightRadius(lightIndex, (std::max)(wallParam.radius, wallParam.radius * lp.scale));
		lightGroup->SetPointLightDecay(lightIndex, wallParam.decay);
		lightGroup->SetPointLightPos(lightIndex, cand.worldPos);
	}

	// 余ったポイントライトスロットがある場合は無効化する
	for (int i = activeCount; i < availableLights; ++i) {
		lightGroup->SetPointLightActive(kFirstStarLightIndex + i, false);
	}
}

void BackgroundBox::DrawImGui() {
#ifdef USE_IMGUI
	if (ImGui::Begin("Star Point Lights (Per Wall)")) {
		const int availableLights = (std::max)(0, static_cast<int>(LightGroup::kPointLightNum) - kFirstStarLightIndex);
		int totalQuota = 0;
		for (const auto& wp : wallLightParams_) {
			totalQuota += wp.quota;
		}
		ImGui::Text("Total Star Light Slots: %d (Quota Sum: %d)", availableLights, totalQuota);

		ImGui::SliderFloat("Twinkle Amount", &starTwinkleAmount_, 0.0f, 1.0f);
		ImGui::SliderFloat("Twinkle Speed", &starTwinkleSpeed_, 0.0f, 0.3f);

		if (ImGui::Button("Reset All Walls")) {
			ResetWallLightParams();
			BuildStarLightsFromStars();
		}

		ImGui::Separator();

		static const char* kWallLabels[4] = {"0: Back Wall (-Z)", "1: Top Wall (-Y)", "2: Bottom Wall (+Y)", "3: Left Wall (+X)"};

		bool needRebuildOffsets = false;
		for (int p = 0; p < 4; ++p) {
			ImGui::PushID(p);
			if (ImGui::CollapsingHeader(kWallLabels[p], ImGuiTreeNodeFlags_DefaultOpen)) {
				WallLightParams& wp = wallLightParams_[static_cast<size_t>(p)];
				ImGui::SliderInt("Light Quota", &wp.quota, 0, availableLights);
				ImGui::SliderFloat("Intensity", &wp.intensity, 0.0f, 150.0f);
				ImGui::SliderFloat("Radius", &wp.radius, 1.0f, 150.0f);
				ImGui::SliderFloat("Decay", &wp.decay, 0.1f, 5.0f);
				if (ImGui::SliderFloat("Surface Margin (Offset)", &wp.surfaceMargin, -5.0f, 20.0f)) {
					needRebuildOffsets = true;
				}
				if (ImGui::SliderFloat3("Position Offset (X, Y, Z)", &wp.posOffset.x, -50.0f, 50.0f)) {
					needRebuildOffsets = true;
				}
				ImGui::ColorEdit3("Color", &wp.color.x);
			}
			ImGui::PopID();
		}

		if (needRebuildOffsets) {
			BuildStarLightsFromStars();
		}
	}
	ImGui::End();
#endif
}

void BackgroundBox::Draw(const Camera& camera) {
	// 薄い板・星・月なので両面描画（向きに依存しない）
	Model::PreDraw(Model::CullingMode::kNone);
	for (auto& plate : plates_) {
		frameModel_->Draw(plate->worldTransform, camera);
	}
	for (auto& star : stars_) {
		starModel_->Draw(star->worldTransform, camera);
	}
	moonModel_->Draw(moon_.worldTransform, camera);
	Model::PostDraw();
}