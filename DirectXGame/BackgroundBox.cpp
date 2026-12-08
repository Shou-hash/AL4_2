#include "BackgroundBox.h"
#include "LightingManager.h"
#include "Matrix4x4.h"
#include "WorldAxis.h"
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

// 回転角(Euler角)に対して、モデルのローカルZ軸(正面軸)周りに180度回転を加えたEuler角を返す
Vector3 AddLocalZRotationPi(const Vector3& baseRot) {
	// ローカル空間でのZ軸180度回転は X と Y を反転させるため、
	// M_localZ(pi) * M_base(rx, ry, rz) の回転成分を計算してEuler角(YXZ順)に分解する
	const Matrix4x4 mBase = MakeAffineMatrix({1.0f, 1.0f, 1.0f}, baseRot, {0.0f, 0.0f, 0.0f});
	// ローカルZ軸180度回転 = 行0(ローカルX)と行1(ローカルY)の符号を反転
	const float r00 = -mBase.m[0][0], r01 = -mBase.m[0][1], r02 = -mBase.m[0][2];
	const float r11 = -mBase.m[1][1];
	const float r20 = mBase.m[2][0], r21 = mBase.m[2][1], r22 = mBase.m[2][2];

	Vector3 out{};
	// KamataEngine の MakeAffineMatrix は R = Rz * Rx * Ry（行ベクトル基準: v * Rz * Rx * Ry）
	const float sinX = std::clamp(-r21, -1.0f, 1.0f);
	out.x = std::asin(sinX);
	const float cosX = std::cos(out.x);
	if (std::abs(cosX) > 0.0001f) {
		out.y = std::atan2(r20, r22);
		out.z = std::atan2(r01, r11);
	} else {
		out.y = std::atan2(-r02, r00);
		out.z = 0.0f;
	}
	return out;
}

// 回転角(Euler角)に対して、モデルのローカルZ軸(正面軸)周りに指定角度(ラジアン)回転を加えたEuler角を返す
Vector3 AddLocalZRotation(const Vector3& baseRot, float addAngle) {
	const Matrix4x4 mBase = MakeAffineMatrix({1.0f, 1.0f, 1.0f}, baseRot, {0.0f, 0.0f, 0.0f});
	const float c = std::cos(addAngle);
	const float s = std::sin(addAngle);

	// 行ベクトル基準(v * M_localZ * M_base)でローカルZ軸回転を合成
	const float r00 = c * mBase.m[0][0] + s * mBase.m[1][0];
	const float r01 = c * mBase.m[0][1] + s * mBase.m[1][1];
	const float r02 = c * mBase.m[0][2] + s * mBase.m[1][2];
	const float r11 = -s * mBase.m[0][1] + c * mBase.m[1][1];
	const float r20 = mBase.m[2][0];
	const float r21 = mBase.m[2][1];
	const float r22 = mBase.m[2][2];

	Vector3 out{};
	const float sinX = std::clamp(-r21, -1.0f, 1.0f);
	out.x = std::asin(sinX);
	const float cosX = std::cos(out.x);
	if (std::abs(cosX) > 0.0001f) {
		out.y = std::atan2(r20, r22);
		out.z = std::atan2(r01, r11);
	} else {
		out.y = std::atan2(-r02, r00);
		out.z = 0.0f;
	}
	return out;
}

void BackgroundBox::ResetWallLightParams() {
	const Vector3 defaultColor = {1.0f, 0.72f, 0.25f};
	const Vector3 defaultPosOffset = {0.0f, 0.0f, 0.0f};
	// 0: 下の壁 (+Y向き。旧: 奥)
	wallLightParams_[0] = {20.0f, 55.0f, 1.0f, 1.5f, defaultPosOffset, 3, defaultColor};
	// 1: 前の壁 (-Z向き。旧: 上)
	wallLightParams_[1] = {45.0f, 70.0f, 1.0f, 0.6f, defaultPosOffset, 2, defaultColor};
	// 2: 後ろの壁 (+Z向き。旧: 下)
	wallLightParams_[2] = {45.0f, 70.0f, 1.0f, 0.6f, defaultPosOffset, 2, defaultColor};
	// 3: 左の壁 (+X向き)
	wallLightParams_[3] = {20.0f, 55.0f, 1.0f, 1.5f, defaultPosOffset, 1, defaultColor};

	starTwinkleAmount_ = 0.25f;
	starTwinkleSpeed_ = 0.05f;
	galaxyScaleMultiplier_ = 0.65f; // ← ここで初期サイズ倍率を指定（1.0f で壁幅いっぱい、0.5f で半分）
}

std::vector<BackgroundBox::StarSpawnData> BackgroundBox::LoadStarLayoutData(const std::string& filePath) const {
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

	if (static_cast<int>(result.size()) < kMaxStars) {
		static const int kPlatePattern[5] = {0, 0, 1, 2, 3};
		for (int i = static_cast<int>(result.size()); i < kMaxStars; ++i) {
			if (i < 50) {
				result.push_back(kBaseTable[i]);
			} else {
				const int seq = i - 49;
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
		const Vector3 forwardDir = CalcForwardFromRotation(star->rotation);
		const float starScale = (std::max)({star->scale.x, star->scale.y, star->scale.z});

		const int pIdx = std::clamp(star->plateIndex, 0, 3);
		const WallLightParams& wallParam = wallLightParams_[static_cast<size_t>(pIdx)];
		const bool isYWall = (pIdx == 1 || pIdx == 2);

		const float baseThickness = isYWall ? (starModelFrontZ_ * starScale * 0.6f) : (starModelFrontZ_ * starScale);
		const float pushDistance = baseThickness + wallParam.surfaceMargin;

		// posOffset は新座標系で調整する値なので、旧座標系に直してから足す
		const Vector3 posOffsetLegacy = WorldAxis::ToLegacy(wallParam.posOffset);

		StarLightPart lp{};
		lp.offset = {
		    star->offset.x + forwardDir.x * pushDistance + posOffsetLegacy.x, star->offset.y + forwardDir.y * pushDistance + posOffsetLegacy.y,
		    star->offset.z + forwardDir.z * pushDistance + posOffsetLegacy.z};
		lp.scale = starScale;
		lp.plateIndex = pIdx;

		starLights_.push_back(lp);
	}
}

void BackgroundBox::Initialize(Model* frameModel, Model* starModel, Model* moonModel, const std::array<Model*, 3>& galaxyModels) {
	frameModel_ = frameModel;
	starModel_ = starModel;
	moonModel_ = moonModel;
	galaxyModels_ = galaxyModels;

	ResetWallLightParams();
	ResetGalaxyParams();

	// 星モデルのローカルサイズを計算
	const Bounds sb = CalcBounds(starModel);
	const float starHalfX = (std::max)(std::abs(sb.minX), std::abs(sb.maxX));
	const float starHalfY = (std::max)(std::abs(sb.minY), std::abs(sb.maxY));
	const float starHalfZ = (std::max)(std::abs(sb.minZ), std::abs(sb.maxZ));
	starModelRadius_ = (std::max)({starHalfX, starHalfY, starHalfZ});
	starModelFrontZ_ = (std::max)(std::abs(sb.maxZ), starModelRadius_ * 0.5f);

	// 銀河と星を構築（星のライトも内部で構築）
	BuildGalaxiesAndStars();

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

void BackgroundBox::BuildGalaxiesAndStars() {
	plates_.clear();
	galaxies_.clear();
	stars_.clear();

	// 板のサイズ(モデルの頂点から計算)。A=長辺(X)、B=短辺(Y)。板の正面はローカル+Z
	const Bounds fb = CalcBounds(frameModel_);
	const float s = kPlateScale;
	const float A = (fb.maxX - fb.minX) * s;
	const float B = (fb.maxY - fb.minY) * s;
	const float frontZ = fb.maxZ * s;

	const float hx = A * 0.5f;
	const float hy = B * 0.5f;
	const float hz = B * 0.5f;

	struct PlateDef {
		Vector3 normal;
		Vector3 rightDir;
		Vector3 upDir;
		Vector3 rotation;
		Vector3 scale;
		Vector3 face;
		float halfWidth;
		float halfHeight;
	};
	const PlateDef defs[4] = {
	    {{0, 0, -1}, {1, 0, 0}, {0, 1, 0}, {0, kPi, 0},         {s, s, s},         {0, 0, hz},  hx, hy},
	    {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}, {kPi * 0.5f, 0, 0},  {s, s, s},         {0, hy, 0},  hx, hz},
	    {{0, 1, 0},  {1, 0, 0}, {0, 0, 1}, {-kPi * 0.5f, 0, 0}, {s, s, s},         {0, -hy, 0}, hx, hz},
	    {{1, 0, 0},  {0, 0, 1}, {0, 1, 0}, {0, kPi * 0.5f, 0},  {s * B / A, s, s}, {-hx, 0, 0}, hz, hy},
	};

	for (int idx = 0; idx < 4; ++idx) {
		const PlateDef& d = defs[idx];
		auto plate = std::make_unique<Part>();
		plate->worldTransform.Initialize();
		plate->scale = d.scale;
		plate->rotation = d.rotation;
		plate->forward = d.normal;
		plate->plateIndex = idx;
		const float back = frontZ * d.scale.z / s;
		plate->offset = {d.face.x - d.normal.x * back, d.face.y - d.normal.y * back, d.face.z - d.normal.z * back};
		plates_.push_back(std::move(plate));
	}

	// =========================================================================
	// 1. 4つの壁面すべてに galaxy1 -> galaxy2 -> galaxy3 を配置
	// =========================================================================
	struct GalaxyBoundsInfo {
		Bounds b;
		float width = 1.0f;
		float height = 1.0f;
		float centerX = 0.0f;
		float centerY = 0.0f;
		float backZ = 0.5f;
	};
	std::array<GalaxyBoundsInfo, 3> gInfos{};
	float totalRawWidth = 0.0f;
	float maxRawHeight = 0.0f;
	for (int g = 0; g < 3; ++g) {
		assert(galaxyModels_[g] != nullptr);
		const Bounds gb = CalcBounds(galaxyModels_[g]);
		gInfos[g].b = gb;
		gInfos[g].width = gb.maxX - gb.minX;
		gInfos[g].height = gb.maxY - gb.minY;
		gInfos[g].centerX = (gb.minX + gb.maxX) * 0.5f;
		gInfos[g].centerY = (gb.minY + gb.maxY) * 0.5f;
		gInfos[g].backZ = (std::max)(std::abs(gb.minZ), std::abs(gb.maxZ));
		totalRawWidth += gInfos[g].width;
		maxRawHeight = (std::max)(maxRawHeight, gInfos[g].height);
	}

	struct GalaxyCollider2D {
		int plateIndex = 0;
		float uPos = 0.0f;
		float vPos = 0.0f;
		float radiusU = 1.0f;
		float radiusV = 1.0f;
	};
	std::vector<GalaxyCollider2D> galaxyColliders;
	galaxyColliders.reserve(12);
	galaxies_.reserve(12);

	const float degToRad = kPi / 180.0f;

	for (int plateIdx = 0; plateIdx < 4; ++plateIdx) {
		const PlateDef& d = defs[plateIdx];

		const float gScale = (std::min)((d.halfWidth * 1.72f) / (totalRawWidth * 1.06f), (d.halfHeight * 1.44f) / maxRawHeight) * 1.25f * galaxyScaleMultiplier_;
		const float unitW = (totalRawWidth / 3.0f) * gScale;
		const float baseGap = unitW * 0.03f;
		const float gap12 = -baseGap * 14.5f;

		const float startU = -(totalRawWidth * gScale + gap12 + baseGap) * 0.5f;
		const float w0 = gInfos[0].width * gScale;
		const float w1 = gInfos[1].width * gScale;
		const float w2 = gInfos[2].width * gScale;
		const float centerUs[3] = {
		    startU + w0 * 0.5f + unitW * galaxyParams_[0].uShift,
		    startU + w0 + gap12 + w1 * 0.5f + unitW * galaxyParams_[1].uShift,
		    startU + w0 + gap12 + w1 + baseGap + w2 * 0.5f + unitW * galaxyParams_[2].uShift,
		};

		const float baseV = (plateIdx == 3) ? (-d.halfHeight * 0.12f) : 0.0f;

		for (int g = 0; g < 3; ++g) {
			const GalaxyAdjustParams& gp = galaxyParams_[static_cast<size_t>(g)];
			const GalaxyBoundsInfo& gi = gInfos[g];
			const float itemScale = gScale * gp.scaleMul;
			const float centerU = centerUs[g];
			const float targetV = baseV + d.halfHeight * gp.vRatio;

			auto galaxy = std::make_unique<Part>();
			galaxy->worldTransform.Initialize();
			galaxy->scale = {itemScale, itemScale, itemScale};
			galaxy->rotation = AddLocalZRotation(d.rotation, gp.rotZDeg * degToRad);
			galaxy->forward = d.normal;
			galaxy->plateIndex = plateIdx;
			galaxy->modelIndex = g;

			const float signCorr = (g == 2) ? -1.0f : 1.0f;
			const float corrU = centerU - gi.centerX * itemScale * signCorr;
			const float corrV = targetV + gi.centerY * itemScale * signCorr;
			const float depth = gi.backZ * itemScale + 1.2f;

			galaxy->offset = {
			    d.face.x + d.rightDir.x * corrU + d.upDir.x * corrV + d.normal.x * depth,
			    d.face.y + d.rightDir.y * corrU + d.upDir.y * corrV + d.normal.y * depth,
			    d.face.z + d.rightDir.z * corrU + d.upDir.z * corrV + d.normal.z * depth,
			};
			galaxies_.push_back(std::move(galaxy));

			galaxyColliders.push_back({plateIdx, centerU, targetV, gi.width * itemScale * 0.55f + 1.5f, gi.height * itemScale * 0.55f + 1.5f});
		}
	}

	// =========================================================================
	// 2. データ駆動テーブル（stars.csv）から星を生成
	// =========================================================================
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

		float posU = u * d.halfWidth;
		float posV = v * d.halfHeight;
		const float starRadius = starModelRadius_ * k + 0.8f;

		for (int iter = 0; iter < 4; ++iter) {
			bool moved = false;
			for (const auto& gc : galaxyColliders) {
				if (gc.plateIndex != plateIdx) {
					continue;
				}
				const float dx = posU - gc.uPos;
				const float dy = posV - gc.vPos;
				const float limitU = gc.radiusU + starRadius;
				const float limitV = gc.radiusV + starRadius;
				if (std::abs(dx) < limitU && std::abs(dy) < limitV) {
					const float signV = (dy >= 0.0f) ? 1.0f : -1.0f;
					posV = gc.vPos + signV * limitV;
					const float maxV = d.halfHeight * kStarMarginUV;
					if (std::abs(posV) > maxV) {
						posV = gc.vPos - signV * limitV;
						posV = std::clamp(posV, -maxV, maxV);
					}
					moved = true;
				}
			}
			if (!moved) {
				break;
			}
		}

		auto star = std::make_unique<Part>();
		star->worldTransform.Initialize();
		star->scale = {k, k, k};
		star->rotation = d.rotation;
		star->forward = CalcForwardFromRotation(star->rotation);
		star->plateIndex = plateIdx;

		star->offset = {
		    d.face.x + d.rightDir.x * posU + d.upDir.x * posV + d.normal.x * depth, d.face.y + d.rightDir.y * posU + d.upDir.y * posV + d.normal.y * depth,
		    d.face.z + d.rightDir.z * posU + d.upDir.z * posV + d.normal.z * depth};
		stars_.push_back(std::move(star));
	}

	// 3. 星のポイントライト再構築
	BuildStarLightsFromStars();
}

void BackgroundBox::ResetGalaxyParams() {
	galaxyParams_[0] = {1.902f, 0.625f, -0.450f, 195.0f}; // galaxy1
	galaxyParams_[1] = {1.834f, 0.902f, -0.030f, 180.0f}; // galaxy2
	galaxyParams_[2] = {1.682f, -0.450f, 0.450f, 165.0f}; // galaxy3
	galaxyScaleMultiplier_ = 1.0f;
}

Vector3 BackgroundBox::GetMoonCenterWorldPosition() const {
	const Matrix4x4& m = moon_.worldTransform.matWorld_;
	return {
	    moonLocalCenter_.x * m.m[0][0] + moonLocalCenter_.y * m.m[1][0] + moonLocalCenter_.z * m.m[2][0] + m.m[3][0],
	    moonLocalCenter_.x * m.m[0][1] + moonLocalCenter_.y * m.m[1][1] + moonLocalCenter_.z * m.m[2][1] + m.m[3][1],
	    moonLocalCenter_.x * m.m[0][2] + moonLocalCenter_.y * m.m[1][2] + moonLocalCenter_.z * m.m[2][2] + m.m[3][2],
	};
}

void BackgroundBox::UpdatePart(Part& part, const Vector3& base) {
	// base は新座標系の位置。offset・rotation は旧座標系なので、新座標系へ変換して、ワールド行列を作る
	const Vector3 offset = WorldAxis::FromLegacy(part.offset);
	WorldTransform& wt = part.worldTransform;
	wt.scale_ = part.scale;
	wt.rotation_ = part.rotation;
	wt.translation_ = {base.x + offset.x, base.y + offset.y, base.z + offset.z};
	wt.matWorld_ = WorldAxis::MakeAffineFromLegacy(wt.scale_, wt.rotation_, wt.translation_);
	wt.TransferMatrix();
}

void BackgroundBox::Update(const Vector3& playerPos, LightGroup* lightGroup) {
	// 箱の中心：左右(X)・前後(Z)は、プレイヤーの移動に遅れなく追従させる。上下(Y)は、固定（プレイヤーが落ちても、箱は落ちない）
	firstUpdate_ = false;
	centerZ_ = playerPos.z;
	const Vector3 center = {playerPos.x, 0.0f, centerZ_};

	for (auto& plate : plates_) {
		UpdatePart(*plate, center);
	}
	for (auto& galaxy : galaxies_) {
		UpdatePart(*galaxy, center);
	}
	for (auto& star : stars_) {
		UpdatePart(*star, center);
	}

	// ★ 修正：Y座標を固定してプレイヤーが落ちても月が落ちないようにし、Z軸を奥へずらす
	Vector3 moonBasePos = LightingManager::GetMoonPosition({playerPos.x, 0.0f, playerPos.z});
	moonBasePos.y = 35.0f;  // ← 月の高さ（固定したいY座標に合わせて調整）
	moonBasePos.z += 50.0f; // ← Z軸の奥への移動量（プラスで奥、カメラ向きによってはマイナスに調整）

	moon_.offset = {0, 0, 0};
	UpdatePart(moon_, moonBasePos);

	++frame_;
	if (lightGroup) {
		UpdateStarLights(center, lightGroup);
		lightGroup->Update();
	}
}

void BackgroundBox::UpdateStarLights(const Vector3& center, LightGroup* lightGroup) {
	const int availableLights = static_cast<int>(LightGroup::kPointLightNum) - kFirstStarLightIndex;
	if (availableLights <= 0 || starLights_.empty()) {
		return;
	}

	struct LightCandidate {
		size_t index;
		float score;
		Vector3 worldPos;
	};
	std::vector<LightCandidate> perPlate[4];
	for (size_t i = 0; i < starLights_.size(); ++i) {
		const StarLightPart& lp = starLights_[i];
		const int pIdx = std::clamp(lp.plateIndex, 0, 3);
		// lp.offset は旧座標系なので、新座標系へ変換して、箱の中心に足す
		const Vector3 offsetNew = WorldAxis::FromLegacy(lp.offset);
		const Vector3 worldPos = {center.x + offsetNew.x, center.y + offsetNew.y, center.z + offsetNew.z};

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

	std::vector<LightCandidate> selected;
	selected.reserve(availableLights);

	for (int p = 0; p < 4; ++p) {
		const int quota = (std::max)(0, wallLightParams_[static_cast<size_t>(p)].quota);
		const int count = (std::min)(quota, static_cast<int>(perPlate[p].size()));
		for (int k = 0; k < count && static_cast<int>(selected.size()) < availableLights; ++k) {
			selected.push_back(perPlate[p][static_cast<size_t>(k)]);
		}
	}

	for (int p = 0; p < 4 && static_cast<int>(selected.size()) < availableLights; ++p) {
		const int quota = (std::max)(0, wallLightParams_[static_cast<size_t>(p)].quota);
		for (size_t k = static_cast<size_t>(quota); k < perPlate[p].size() && static_cast<int>(selected.size()) < availableLights; ++k) {
			selected.push_back(perPlate[p][k]);
		}
	}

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

		ImGui::Separator();

		// ★ 銀河1〜3の調整UI
		if (ImGui::CollapsingHeader("Galaxies (1 - 3)", ImGuiTreeNodeFlags_DefaultOpen)) {
			bool rebuildGalaxies = false;
			if (ImGui::SliderFloat("All Galaxy Scale", &galaxyScaleMultiplier_, 0.1f, 2.5f)) {
				rebuildGalaxies = true;
			}
			if (ImGui::Button("Reset Galaxies")) {
				ResetGalaxyParams();
				rebuildGalaxies = true;
			}

			static const char* kGalaxyLabels[3] = {"Galaxy 1 (Left)", "Galaxy 2 (Center)", "Galaxy 3 (Right)"};
			for (int g = 0; g < 3; ++g) {
				ImGui::PushID(100 + g);
				if (ImGui::TreeNodeEx(kGalaxyLabels[g], ImGuiTreeNodeFlags_DefaultOpen)) {
					GalaxyAdjustParams& gp = galaxyParams_[static_cast<size_t>(g)];
					rebuildGalaxies |= ImGui::SliderFloat("Scale Mul", &gp.scaleMul, 0.1f, 3.5f);
					rebuildGalaxies |= ImGui::SliderFloat("Pos X (U Shift)", &gp.uShift, -2.5f, 2.5f);
					rebuildGalaxies |= ImGui::SliderFloat("Pos Y (V Ratio)", &gp.vRatio, -1.0f, 1.0f);
					rebuildGalaxies |= ImGui::SliderFloat("Rot Z (Deg)", &gp.rotZDeg, 0.0f, 360.0f);
					ImGui::TreePop();
				}
				ImGui::PopID();
			}

			if (rebuildGalaxies) {
				BuildGalaxiesAndStars();
			}
		}

		ImGui::Separator();

		static const char* kWallLabels[4] = {"0: Floor Wall (+Y)", "1: Front Wall (-Z)", "2: Rear Wall (+Z)", "3: Left Wall (+X)"};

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
				if (ImGui::SliderFloat3("Position Offset (X: left-right, Y: up-down, Z: front-back)", &wp.posOffset.x, -50.0f, 50.0f)) {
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
	Model::PreDraw(Model::CullingMode::kNone);
	for (auto& plate : plates_) {
		frameModel_->Draw(plate->worldTransform, camera);
	}
	for (auto& galaxy : galaxies_) {
		galaxyModels_[galaxy->modelIndex]->Draw(galaxy->worldTransform, camera);
	}
	for (auto& star : stars_) {
		starModel_->Draw(star->worldTransform, camera);
	}
	moonModel_->Draw(moon_.worldTransform, camera);
	Model::PostDraw();
}