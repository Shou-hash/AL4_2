#pragma once
#include "KamataEngine.h"
#include <d3d12.h>
#include <vector>
#include <wrl.h>

/// <summary>
/// 星の発光（疑似ポイントライト）。全ての星の位置に、加算ブレンドの柔らかい光のにじみを
/// 1回のインスタンス描画でまとめて描く。エンジンのライトは点光源が3個しか無いため、
/// 150個の星を「実ライト」で光らせることはできない。その代わりにこれで全ての星を光らせる。
/// </summary>
//class StarGlow {
//public:
//	// 光1個分（箱の中心からの相対位置）
//	struct Instance {
//		KamataEngine::Vector3 offset; // 箱の中心からの位置
//		float radius = 5.0f;          // 光の半径
//		float phase = 0.0f;           // 瞬きの位相
//	};
//
//	// quadModel: 2x2 の板ポリ（Resources/particle のモデル）。形状だけを借りる
//	void Initialize(KamataEngine::Model* quadModel, const std::vector<Instance>& instances);
//
//	// 内部で独自のパイプラインを使うので、Model::PostDraw() の後に呼ぶ
//	void Draw(const KamataEngine::Camera& camera, const KamataEngine::Vector3& center, uint32_t frame);
//
//private:
//	KamataEngine::Model* model_ = nullptr;
//	uint32_t count_ = 0;
//
//	Microsoft::WRL::ComPtr<ID3D12Resource> instanceBuffer_;
//	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
//	Microsoft::WRL::ComPtr<ID3D12PipelineState> pipelineState_;
//};
