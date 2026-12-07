#pragma once
#include "KamataEngine.h"
#include <cstdint>
#include <d3d12.h>
#include <memory>
#include <string>
#include <vector>
#include <wrl.h>

struct cgltf_data;

class AnimatedModel {
public:
	static constexpr uint32_t kMaxBones = 128;

	struct SkinVertex {
		KamataEngine::Vector3 pos;
		KamataEngine::Vector3 normal;
		KamataEngine::Vector2 uv;
		uint32_t boneIndices[4] = {0, 0, 0, 0};
		float boneWeights[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	};

	~AnimatedModel();

	/// <summary>
	/// .glb / .gltf ファイルを読み込む（例: "Resources/player/player.glb"）
	/// </summary>
	bool LoadFromFile(const std::string& filePath);

	/// <summary>
	/// クリップ名で再生（見つからなければ false）
	/// </summary>
	bool Play(const std::string& clipName, bool loop = true, bool forceRestart = false);

	/// <summary>
	/// クリップ番号で再生（0始まり）
	/// </summary>
	bool PlayByIndex(size_t index, bool loop = true, bool forceRestart = false);
	void SetAnimationIndex(size_t index, bool loop = true, bool resetTime = true) { PlayByIndex(index, loop, resetTime); }

	/// <summary>
	/// アニメーション停止（現在のポーズのまま止まる）
	/// </summary>
	void Stop() { currentAnimIndex_ = -1; }

	/// <summary>
	/// アニメーション再生時間の更新（毎フレーム呼ぶ）
	/// </summary>
	void Update(float deltaTime = 1.0f / 60.0f);

	/// <summary>
	/// 描画（Model::PreDraw / PostDraw の外で単体呼び出し可能）
	/// </summary>
	void Draw(const KamataEngine::WorldTransform& worldTransform, const KamataEngine::Camera& camera, uint32_t overrideTextureHandle = 0);

	size_t GetAnimationCount() const { return animations_.size(); }
	const std::string& GetAnimationName(size_t index) const { return animations_[index].name; }
	int GetCurrentAnimationIndex() const { return currentAnimIndex_; }
	bool IsFinished() const { return finished_; }
	float GetCurrentTime() const { return currentTime_; }
	float GetDuration() const;

	void SetPlaybackSpeed(float speed) { playbackSpeed_ = speed; }
	float GetPlaybackSpeed() const { return playbackSpeed_; }
	void SetLightGroup(const KamataEngine::LightGroup* lightGroup) { lightGroup_ = lightGroup; }

private:
	struct SubMesh {
		Microsoft::WRL::ComPtr<ID3D12Resource> vertBuff;
		Microsoft::WRL::ComPtr<ID3D12Resource> indexBuff;
		D3D12_VERTEX_BUFFER_VIEW vbView{};
		D3D12_INDEX_BUFFER_VIEW ibView{};
		uint32_t indexCount = 0;
		uint32_t textureHandle = 0;
		std::unique_ptr<KamataEngine::Material> material;
	};

	struct Node {
		std::string name;
		int parent = -1;

		KamataEngine::Vector3 bindTranslation{0.0f, 0.0f, 0.0f};
		KamataEngine::Vector4 bindRotation{0.0f, 0.0f, 0.0f, 1.0f};
		KamataEngine::Vector3 bindScale{1.0f, 1.0f, 1.0f};

		KamataEngine::Vector3 translation{0.0f, 0.0f, 0.0f};
		KamataEngine::Vector4 rotation{0.0f, 0.0f, 0.0f, 1.0f};
		KamataEngine::Vector3 scale{1.0f, 1.0f, 1.0f};

		bool hasMatrix = false;
		KamataEngine::Matrix4x4 matrix{};
		KamataEngine::Matrix4x4 global{};
	};

	enum class Path { Translation, Rotation, Scale };

	struct Channel {
		int node = -1;
		Path path = Path::Translation;
		bool step = false;
		std::vector<float> times;
		std::vector<float> values;
	};

	struct AnimationClip {
		std::string name;
		float duration = 0.0f;
		std::vector<Channel> channels;
	};

	struct ConstBufferSkinning {
		KamataEngine::Matrix4x4 boneMatrices[kMaxBones];
	};

private:
	static void EnsurePipeline();
	void Clear();
	void LoadNodes(const cgltf_data* data);
	void BuildUpdateOrder();
	void LoadSkinAndMeshes(const cgltf_data* data, const std::string& directory);
	void LoadAnimations(const cgltf_data* data);

	uint32_t LoadPrimitiveTexture(const cgltf_data* data, const struct cgltf_material* mat, const std::string& directory);
	uint32_t CreateTextureFromMemory(const uint8_t* data, size_t size, const std::string& cacheKey);

	void EvaluatePose(const AnimationClip* clip, float time);
	void SampleChannel(const Channel& ch, float time, Node& node) const;
	void UpdateGlobalMatrices();
	void UpdateJointMatrices();

private:
	std::vector<SubMesh> subMeshes_;
	std::vector<Node> nodes_;
	std::vector<int> updateOrder_;

	bool hasSkin_ = false;
	std::vector<int> skinJoints_;
	std::vector<KamataEngine::Matrix4x4> inverseBind_;
	int meshNode_ = -1;

	std::vector<AnimationClip> animations_;
	int currentAnimIndex_ = -1;
	float currentTime_ = 0.0f;
	float playbackSpeed_ = 1.0f;
	bool isLoop_ = true;
	bool finished_ = false;

	// スキニング用定数バッファ（b5）
	Microsoft::WRL::ComPtr<ID3D12Resource> skinningConstBuff_;
	ConstBufferSkinning* skinningMap_ = nullptr;

	// デフォルトのライティング・オブジェクトカラー（未設定時用）
	const KamataEngine::LightGroup* lightGroup_ = nullptr;
	std::unique_ptr<KamataEngine::LightGroup> defaultLightGroup_;
	std::unique_ptr<KamataEngine::ObjectColor> defaultObjectColor_;
	uint32_t fallbackTextureHandle_ = 0;

	// 共有PSO・ルートシグネチャ
	static Microsoft::WRL::ComPtr<ID3D12RootSignature> sRootSignature_;
	static Microsoft::WRL::ComPtr<ID3D12PipelineState> sPipelineState_;
};