module;
#include <DxLib.h>

module Object.Player;

import Scene.StageConfig;
import Object.Enemy;
import <algorithm>;
import GameSystem.FrameRate;
import Component.MovementMath;

import MyLib.KeyStatus;
import MyLib.Math.Vector2;
import GameSystem.Camera;
import Component.MoveWithKey;
import Asset.PlayerGuard;
import Asset.EnemyIdle;
import <cmath>;
import Collider;

using namespace gameSystem;
using namespace math;
using namespace col2d;

namespace object
{
    Player::Player(const stage::StageConfig& config, const combat::PlayerAttackConfig& attack)
        : id(), m_attack(attack), m_baseAttack(attack), m_stageConfig(config)
    {
        // 承認値は中心座標。既存RectColliderに合わせて左上へ変換する。
        pData.size = { m_stageConfig.PlayerSize, m_stageConfig.PlayerSize };
        pData.pos = m_stageConfig.PlayerCenter - m_stageConfig.PlayerSize / 2;
        pData.moveSpeed = { m_stageConfig.PlayerSpeed, m_stageConfig.PlayerSpeed };
    }

    Player::~Player()
    {
        // カメラ追従を解除(自分が登録した場合のみ)
        gameSystem::Camera::Instance().ClearTarget(&m_cameraCenter);

        // コライダーを破棄(イベントも同時に削除される)
        if (auto* mgr = ColMgrPtr())
        {
            mgr->Destroy(id);
        }
    }

    void Player::Init()
    {
        // Playの読込境界で登録済みの定義を使う。新しいPlayerは全Walk停止状態で開始する。
        if (m_stageConfig.alphaCombat)
            for (const auto& definition : playerGuard::definitions) m_animator.AddAnim(definition.walkKey);
        // 初期位置設定
        m_pos = pData.pos;

        // 移動機能追加
        auto move = m_compMgr->AddComponent<component::MoveWithKey>(this);
        m_move = move.get();
        move->SetHorizontal(keyType.LEFT, keyType.RIGHT, pData.moveSpeed.x);

        move->SetVertical(keyType.UP, keyType.DOWN, pData.moveSpeed.y);
        move->SetAlternativeKeys(keyType.A, keyType.D, keyType.W, keyType.S);
        move->SetNormalizeDiagonal(true);
        m_cameraCenter = m_pos + pData.size.Half();
        Camera::Instance().SetTarget(&m_cameraCenter, true);
        Camera::Instance().Update();
        ColliderDef def{};
        def.localPos = m_pos;
        def.isActive = true;
        def.isTrigger = false;
        def.contactAfterMove = true;
        id = ColMgr().CreateRectCollider(&def, pData.size, MyObjectTag());
        // 拠点側は解決しない。移動後にPだけを押し戻し、拠点の自動前進を維持する。
        ColMgr().AddMask(id, col2d::RECT, ObjectTag::BASE);
    }

    void Player::ApplyProgression(const progression::ProgressionState& growth, float routeMultiplier)
    {
        using progression::Upgrade;
        // 成長の再選択時にも基礎値から計算する。ルート倍率を成長状態に保存・累乗しない。
        // ドロップ強化の1.5倍はAttackDamageで最後に適用し、時間切れでも区間倍率は残す。
        m_attack.Damage = m_baseAttack.Damage * growth.Multiplier(Upgrade::Damage) * routeMultiplier;
        m_attack.Interval = m_baseAttack.Interval / growth.Multiplier(Upgrade::AttackSpeed);
        // 短縮後の間隔より長い待ち時間を残さず、即時追加攻撃も発生させない。
        m_attackRemaining = (std::min)(m_attackRemaining, double(m_attack.Interval));
        const float speed = m_stageConfig.PlayerSpeed * growth.Multiplier(Upgrade::Movement);
        pData.moveSpeed = {speed, speed};
        m_move->SetSpeed(pData.moveSpeed);
    }

    float Player::AttackDamage() const
    {
        if (m_boostSeconds > 0.000001) return m_attack.Damage * 1.5f;
        return m_attack.Damage;
    }

    void Player::GetReferenceObject(std::function<std::vector<std::shared_ptr<GameObject>>(uint32_t)> referenceObj)
    {
        m_referenceObjects = std::move(referenceObj);
    }

    void Player::UpdateAutoAttack()
    {
        // 同一更新の撃破だけを渡し、非アクティブ時は強化時間を消費しない。
        m_killPosition.reset();
        FrameRate::Countdown(m_boostSeconds, m_deltaTime);
        m_hitEffect.Update(m_deltaTime);
        if (!FrameRate::Countdown(m_attackRemaining, m_deltaTime, true) || !m_referenceObjects) return;
        std::shared_ptr<Enemy> target;
        float nearest = m_attack.Range;
        // 1回の取得結果だけを使用する。永続的なshared_ptrで敵の破棄を妨げない。
        for (const auto& object : m_referenceObjects(ObjectTag::ENEMY))
        {
            const auto enemy = std::dynamic_pointer_cast<Enemy>(object);
            if (!enemy || !enemy->CanBeAttacked()) continue;
            const float distance = Center().Distance(enemy->Center());
            if (distance <= m_attack.Range && (!target || distance < nearest ||
                (distance == nearest && enemy->TargetId() < target->TargetId())))
            {
                target = enemy;
                nearest = distance;
            }
        }
        // 命中直前にも有効性と射程を確認。対象なしで攻撃時間を借金として蓄積しない。
        if (!target || !target->CanBeAttacked() || Center().Distance(target->Center()) > m_attack.Range ||
            !target->TakeDamage(AttackDamage()))
        {
            m_attackRemaining = 0;
            return;
        }
        // 経験値は戦闘モード共通。特殊ドロップの有無はPlay側で決める。
        if (target->Health() <= 0)
            m_killPosition = target->Center();
        m_lastHit = target;
        m_lastHitCenter = target->Center();
        m_hitEffect.Hit(m_stageConfig.alphaCombat, target->Health() <= 0);
        // 通常の端数は保持し、大きな遅延の攻撃回数は捨てる。連射ループは設けない。
        m_attackRemaining = m_attack.Interval +
            (m_attackRemaining > -m_attack.Interval ? m_attackRemaining : 0.0);
    }

    void Player::Update()
    {
        UpdateAutoAttack();
        // 移動予定量だけを制限し、座標更新はColliderManager::Stepに一度だけ任せる。
        m_velocity.x = movement::BoundedDisplacement(m_pos.x, m_velocity.x,
            pData.size.x, m_stageConfig.WorldWidth);
        m_velocity.y = movement::BoundedDisplacement(m_pos.y, m_velocity.y,
            pData.size.y, m_stageConfig.WorldHeight);
        ColMgr().GetCollider(id)->SetVelocity(m_velocity);
    }

    void Player::LateUpdate()
    {
        const auto previousPosition = m_pos;
        // 座標更新
        m_pos = ColMgr().GetCollider(id)->GetColliderDef()->localPos;

        if (m_stageConfig.alphaCombat) UpdateAppearance(m_pos - previousPosition);

        // 速度更新
        m_velocity = ColMgr().GetCollider(id)->GetVelocity();
        // 衝突更新後の実座標から追従中心を更新し、描画とカメラのずれを防ぐ。
        m_cameraCenter = m_pos + pData.size.Half();
    }

    void Player::UpdateAppearance(math::Vector2f delta)
    {
        // 入力ではなく衝突解決後の変位から選ぶ。壁に押し付けた状態で足踏みさせない。
        m_facing = enemyIdle::Quantize(delta, m_facing, true);
        const bool moving = std::abs(delta.x) > 0.0001f || std::abs(delta.y) > 0.0001f;
        if (moving)
        {
            const auto* nextKey = playerGuard::ForDirection(m_facing).walkKey;
            if (m_motionKey.empty())
                m_animator.PlayAnim(nextKey);
            else
                m_animator.SwitchAnim(nextKey, m_motionKey, true);
            m_motionKey = nextKey;
            m_animator.Update(m_deltaTime);
        }
        else if (!m_motionKey.empty())
        {
            // 停止で先頭へ戻す。IdleとWalkはDrawで排他的に描画する。
            m_animator.StopAnim(m_motionKey);
            m_motionKey.clear();
        }

    }

    void Player::Draw()
    {
        if (m_hitEffect.Active())
        {
            const auto target = std::dynamic_pointer_cast<Enemy>(m_lastHit.lock());
            const auto hit = Camera::Instance().WorldToScreen(target ? target->Center() : m_lastHitCenter);
            m_hitEffect.Draw(int(hit.x), int(hit.y));
        }
        // 画像を使わないclassic/C1比較表示は既存の青矩形を維持する。
        if (!m_stageConfig.alphaCombat)
        {
            const auto p = Camera::Instance().WorldToScreen(m_pos);
            DrawBox(int(p.x), int(p.y), int(p.x + pData.size.x), int(p.y + pData.size.y), GetColor(40, 140, 255), true);
            DrawString(int(p.x + 10), int(p.y + 6), "P", GetColor(255, 255, 255));
            return;
        }
        // Collider下辺中央へ(24,45)を合わせる。32pxの当たり判定は変更しない。
        const auto center = Camera::Instance().WorldToScreen(playerGuard::DrawCenter(m_pos, pData.size));
        if (m_motionKey.empty())
            playerGuard::DrawIdle(m_facing, center);
        else
            m_animator.DrawAt(center, 1.0f);
    }
}
