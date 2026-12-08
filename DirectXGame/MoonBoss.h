#pragma once
#include "Collider.h"
#include "EnemyBullet.h"
#include "KamataEngine.h"
#include <d3d12.h>
#include <list>
#include <memory>
#include <wrl.h>

class Player;
class Enemy;
class EffectParticleSystem;

/// <summary>
/// ボス「月」クラス（背景の月とは別インスタンス・別変数として描画・戦闘する）
/// ・一定時間ごとに全敵星へ1回無効化シールドを付与（専用シェーダー波動演出付き）
/// ・一定時間ごとに月光弾を発射
/// </summary>
class MoonBoss : public Collider {
public:
	static constexpr int kMaxHp = 30;

	~MoonBoss();

	// 共有シェーダパイプラインの初期化・解放
	static void StaticInitialize();
	static void StaticFinalize();

	void Initialize(KamataEngine::Model* moonModel, KamataEngine::Model* quadModel, Player* player);
	void Update(std::list<Enemy*>& enemies);
	void Draw(const KamataEngine::Camera& camera);
	// 半透明の月光波動シェーダー＆月弾の描画（Model::PostDraw() の後に呼ぶ）
	void DrawEffects(const KamataEngine::Camera& camera);

	void SetEffectParticleSystem(EffectParticleSystem* effectParticles) { effectParticles_ = effectParticles; }

	// プレイヤー弾が当たった時の処理
	void OnHitByPlayerBullet(int damage = 1);
	void OnCollision() override;

	KamataEngine::Vector3 GetWorldPosition() const override;
	const std::list<EnemyBullet*>& GetBullets() const { return bullets_; }

	int GetHp() const { return hp_; }
	bool IsDead() const { return hp_ <= 0; }
	bool ConsumeDefeatedTrigger() {
		bool t = justDefeated_;
		justDefeated_ = false;
		return t;
	}

	// ImGui 調整用
	void DrawImGui();

private:
	void CastShieldToAllEnemies(std::list<Enemy*>& enemies);
	void FireMoonBullets();

private:
	struct MoonWaveConstantBuffer {
		KamataEngine::Matrix4x4 world;
		KamataEngine::Matrix4x4 viewProjection;
		KamataEngine::Vector4 coreColor;
		KamataEngine::Vector4 waveColor;
		float time;
		float progress;
		float intensity;
		float pad;
	};

	static Microsoft::WRL::ComPtr<ID3D12RootSignature> sWaveRootSignature_;
	static Microsoft::WRL::ComPtr<ID3D12PipelineState> sWavePipelineState_;

	KamataEngine::WorldTransform worldTransform_;
	KamataEngine::Model* moonModel_ = nullptr;
	KamataEngine::Model* quadModel_ = nullptr;
	std::unique_ptr<KamataEngine::ObjectColor> objectColor_;
	Microsoft::WRL::ComPtr<ID3D12Resource> waveConstantBuffer_;

	Player* player_ = nullptr;
	EffectParticleSystem* effectParticles_ = nullptr;

	// ボス月の位置・挙動パラメータ（背景の月とは独立）
	KamataEngine::Vector3 offsetFromPlayer_{0.0f, 11.5f, 34.0f};
	KamataEngine::Vector3 baseScale_{4.2f, 4.2f, 4.2f};
	float floatTime_ = 0.0f;
	float swayAmplitudeX_ = 11.0f;
	float swayAmplitudeY_ = 2.2f;

	// HP・被弾フラッシュ
	int hp_ = kMaxHp;
	int hitFlashTimer_ = 0;
	bool justDefeated_ = false;

	// 一定時間ごとの全敵シールド付与タイマー
	int shieldCastTimer_ = 240;    // 初回は4秒後に発動
	int shieldCastInterval_ = 600; // 以降10秒(600F)ごと
	bool isCastingWave_ = false;
	float waveProgress_ = 0.0f;
	float waveMaxScale_ = 36.0f;

	// 一定時間ごとの月弾攻撃タイマー
	int attackTimer_ = 150;
	int attackInterval_ = 210; // 3.5秒ごと
	int attackPatternIndex_ = 0;
	std::list<EnemyBullet*> bullets_;
};