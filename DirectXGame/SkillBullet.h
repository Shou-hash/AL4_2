#pragma once
#include "PlayerBullet.h"
#include <KamataEngine.h>
#include <list>

class Enemy;

/// <summary>
/// スキル弾。ベジェ曲線で円弧を描いて敵を追尾する（右クリック）。
/// 毎フレーム「現在位置 → 進行方向へ伸ばした制御点 → 敵の位置」の2次ベジェ曲線を作り、
/// 1フレーム分だけ曲線上を進む。最初は横へ振って発射するので、弧を描いて曲がり込む。
/// </summary>
class SkillBullet : public PlayerBullet {
public:
	// from から maxDistance 以内で最も近い生きている敵（いなければ nullptr）
	static Enemy* FindNearestEnemy(const std::list<Enemy*>& enemies, const KamataEngine::Vector3& from, float maxDistance);

	// enemies: 敵リスト(標的が消えたら再検索する) / target: 最初の標的 / curveRight: 右へ膨らむか左へ膨らむか
	void Initialize(KamataEngine::Model* model, const KamataEngine::Vector3& position, const std::list<Enemy*>* enemies, Enemy* target, bool curveRight);

	void Update() override;

private:
	bool IsTargetAlive() const;

	const std::list<Enemy*>* enemies_ = nullptr;
	Enemy* target_ = nullptr;

	//uint32_t textureHandle_ = 0;
};
