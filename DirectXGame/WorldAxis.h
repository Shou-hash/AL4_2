#pragma once
#include "KamataEngine.h"
#include "Matrix4x4.h"

// このゲームの世界の座標軸の決まり
//   X = 左右（+X が右）・Y = 上下（+Y が上）・Z = 前後（+Z が前 = 進行方向）
// 以前は、Z が上下（-Z が空・+Z が地面）・Y が前後（+Y が前）だった（旧座標系）
//   旧 (x, y, z) → 新 (x, -z, y)。これは、X 軸まわりに 90 度回すだけの変換なので、モデルの見た目は、変わらない
// 旧座標系で作った回転角・向きのベクトルを、そのまま使い回したいときだけ、下の関数で、新座標系へ変換する
namespace WorldAxis {

// 旧座標系の位置・向きのベクトル → 新座標系
inline KamataEngine::Vector3 FromLegacy(const KamataEngine::Vector3& v) { return {v.x, -v.z, v.y}; }

// 新座標系の位置・向きのベクトル → 旧座標系(FromLegacy の逆)
inline KamataEngine::Vector3 ToLegacy(const KamataEngine::Vector3& v) { return {v.x, v.z, -v.y}; }

// X 軸まわりに +90 度回す行列（旧 → 新の向きの変換。行ベクトル × 行列の並び）
inline KamataEngine::Matrix4x4 MakeLegacyToNewRotation() {
	KamataEngine::Matrix4x4 m{};
	m.m[0][0] = 1.0f;
	m.m[1][2] = 1.0f;  // 旧 Y(前) → 新 Z(前)
	m.m[2][1] = -1.0f; // 旧 Z(下) → 新 -Y(下)
	m.m[3][3] = 1.0f;
	return m;
}

// 旧座標系の回転角(Euler角)で作った向きを、新座標系の向きに直して、ワールド行列を作る
// scale・legacyRotation: 旧座標系で決めた、拡大率・回転角。translation: 新座標系の位置
inline KamataEngine::Matrix4x4 MakeAffineFromLegacy(const KamataEngine::Vector3& scale, const KamataEngine::Vector3& legacyRotation, const KamataEngine::Vector3& translation) {
	KamataEngine::Matrix4x4 world = Multiply(MakeAffineMatrix(scale, legacyRotation, {0.0f, 0.0f, 0.0f}), MakeLegacyToNewRotation());
	world.m[3][0] = translation.x;
	world.m[3][1] = translation.y;
	world.m[3][2] = translation.z;
	world.m[3][3] = 1.0f;
	return world;
}

} // namespace WorldAxis
