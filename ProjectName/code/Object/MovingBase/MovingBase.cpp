module;
#include <DxLib.h>

module Object.MovingBase;
import Object.BaseMotion;
import MyLib.File.FileSystem;
import GameSystem.Camera;
import Asset.ArcaneCaravan;
import GameSystem.CameraGeometry;
import GameSystem.Window;
import MyLib.Shape.Rect;
import Collider;
import <algorithm>;
import <cmath>;

namespace object
{
    MovingBase::MovingBase(const stage::StageConfig& config, const CaravanStart& start)
        : m_finalSection(start.finalSection),
          m_materials(start.carry.materials), m_shields(start.shields), m_magic(start.magicLevel, start.magic),
          m_driveMultiplier(start.driveMultiplier), m_maxHealth(start.carry.maxHealth),
          m_health(start.carry.health), m_config(config)
    {
        const auto& bonus = start.bonus;
        const bool boosted = !m_finalSection && config.extraEarlyMaterials && (start.section == 1 || start.section == 2);
        if (boosted && config.splitEarlySites)
        {
            m_siteCount = 2;
            for (int i = 0; i < m_siteCount; ++i)
            {
                const auto& site = config.earlySites[i];
                m_sites[i].area = shape::Rect{{site.x - 16, site.y - 16}, {32, 32}};
                m_sites[i].materials = site.materials;
            }
        }
        else
        {
            const float y = config.useExplorationDistance520 ? 2568.0f : 2448.0f;
            m_sites[0].area = shape::Rect{{2368 - 16, y - 16}, {32, 32}};
            m_sites[0].materials = m_finalSection ? 0 : (boosted ? 2 : 1);
        }
        // 地点の報酬だけを増やす。未回収・未納品分を残高に含めない。
        if (!m_finalSection && bonus.index >= 0 && bonus.index < m_siteCount)
            m_sites[bonus.index].materials += bonus.materials;
    }

    MovingBase::~MovingBase()
    {
        if (auto* manager = ColMgrPtr()) manager->Destroy(m_id);
    }

    void MovingBase::Init()
    {
        if (m_config.alphaCombat) m_animator.AddAnim(arcaneCaravan::moveKey);
        // 承認値は中心、RectColliderは左上。Pと同じ座標契約を使用する。
        const auto size = m_config.BaseSize;
        m_pos = m_config.BaseCenter - size.Half();
        col2d::ColliderDef def{};
        def.localPos = m_pos;
        def.isActive = true;
        def.isTrigger = false;
        m_id = ColMgr().CreateRectCollider(&def, size, MyObjectTag());
        // 押し戻し前の矩形接触に由来する通知だけで帰還を成立させる。
        col2d::ContactListener arrival;
        arrival.event = [this]() {
            if (m_finalSection && m_sites[0].collected && !m_defenseGranted)
            {
                m_shields += 2; // 最終区間の探索帰還報酬。購入時の防御回数とは独立。
                m_defenseGranted = true;
            }
            // 帰還ごとに未納品分だけ移す。地点の回収フラグは区間終了まで保持する。
            if (m_cargo > 0)
            {
                m_materials += m_cargo;
                m_deposited += m_cargo;
                m_cargo = 0;
            }
        };
        ColMgr().AddEvent(m_id, col2d::MakeKey(col2d::RECT, ObjectTag::PLAYER), arrival);
        // P・敵側だけに拠点マスクを登録し、拠点の前進を衝突で止めない。
    }

    void MovingBase::Update()
    {
        m_magic.Update(m_deltaTime);
        m_hurtEffect.Update(m_deltaTime);
        m_velocity = movement::BaseDisplacement(Center().x,
            m_config.TrialEndX, Speed(), m_deltaTime);
        ColMgr().GetCollider(m_id)->SetVelocity(m_velocity);
        // 座標はここでは足さず、既存ColliderManager::Stepに一度だけ反映させる。
    }

    bool MovingBase::TakeDamage(float damage)
    {
        const auto* collider = ColMgrPtr() ? ColMgr().GetCollider(m_id) : nullptr;
        if ((m_state & MainState::DEAD) || !collider || !collider->GetColliderDef()->isActive ||
            m_health <= 0 || !std::isfinite(damage) || damage <= 0) return false;
        if (m_magic.Block()) return true;
        if (m_shields > 0)
        {
            --m_shields;
            return true;
        }
        m_magic.OnHullDamage();
        m_health = (std::max)(0.0f, m_health - damage);
        if (m_config.alphaCombat) m_hurtEffect.Hurt();
        return true;
    }

    float MovingBase::Repair()
    {
        if (m_health <= 0) return 0;
        const float recovered = (std::min)(40.0f, m_maxHealth - m_health);
        m_health += recovered;
        return recovered;
    }

    void MovingBase::LateUpdate()
    {
        const float previousX = m_pos.x;
        m_pos = ColMgr().GetCollider(m_id)->GetColliderDef()->localPos;
        if (m_config.alphaCombat)
        {
            // 実変位で再生する。ただし終端へ届いたフレームは既存の停止位置を優先してIdleにする。
            // 敵の攻撃対象・進行距離・移動速度はこの表示判定から変更しない。
            if (m_pos.x > previousX && Center().x < m_config.TrialEndX)
            {
                m_animator.PlayAnim(arcaneCaravan::moveKey);
                m_animator.Update(m_deltaTime * m_driveMultiplier);
            }
            else
            {
                // Stopが先頭へ戻すため、再開時にも前回のコマを持ち越さない。
                m_animator.StopAnim(arcaneCaravan::moveKey);
            }
        }
    }

    void MovingBase::CheckPickup(math::Vector2f center, math::Vector2f size)
    {
        const shape::Rect player{center - size.Half(), size};
        for (int i = 0; i < m_siteCount; ++i)
        {
            auto& site = m_sites[i];
            if (site.collected || !site.area.AABB(player)) continue;
            site.collected = true;
            m_cargo += site.materials;
        }
    }

    void MovingBase::DrawExploration(const shape::Rect& hudPanel) const
    {
        const auto color = GetColor(80, 245, 210);
        if (m_finalSection)
        {
            const char* status = "最終 Xから帰還で一時+2回";
            if (m_sites[0].collected) status = "帰還で一時+2回";
            if (m_defenseGranted) status = "一時シールドを追加";
            DrawFormatString(24, 170, color, "素材 %d  |  %s", m_materials, status);
        }
        else if (m_siteCount == 2)
        {
            DrawFormatString(24, 170, color, "素材%d  近%s%d 遠%s%d  納品%d  運搬%d%s",
                m_materials, m_sites[0].collected ? "済" : "X", m_sites[0].materials,
                m_sites[1].collected ? "済" : "X", m_sites[1].materials,
                m_deposited, m_cargo, m_cargo ? "→帰還" : "");
        }
        else if (m_deposited)
            DrawFormatString(24, 170, color, "素材 %d  |  %d個を納品済み", m_materials, m_deposited);
        else if (m_cargo)
            DrawFormatString(24, 170, color, "素材 %d  |  %d個を運搬中・キャラバンへ戻る", m_materials, Cargo());
        else
            DrawFormatString(24, 170, color, "素材 %d  |  Xで回収・帰還で素材+%d", m_materials, m_sites[0].materials);
        DrawFormatString(24, 198, color, "一時 %d回", m_shields);
        if (m_magic.Waiting())
            DrawFormatString(150, 198, GetColor(255, 210, 110), "魔導 Lv.%d  再付与まで %d秒",
                m_magic.Level(), static_cast<int>(std::ceil(m_magic.Remaining())));
        else if (m_magic.Hits())
            DrawFormatString(150, 198, color, "魔導 Lv.%d  展開中 %d回", m_magic.Level(), m_magic.Hits());
        else
            DrawString(150, 198, m_magic.Level() ? "魔導  消費済み" : "魔導  未取得", color);

        const auto screen = gameSystem::Window::GetWindowData()->SIZE;
        int lastX = -100, lastY = -100;
        for (int i = 0; i < m_siteCount; ++i)
        {
            const auto& site = m_sites[i];
            if (site.collected) continue; // 回収済みはHUDに残し、案内は未回収だけ。
            const auto point = gameSystem::Camera::Instance().WorldToScreen(site.area.Center());
            const int x = std::clamp(static_cast<int>(point.x), 20, static_cast<int>(screen.x) - 20);
            const int top = x - 16 <= hudPanel.Right() ? static_cast<int>(hudPanel.Bottom()) + 20 : 20;
            int y = std::clamp(static_cast<int>(point.y), top, static_cast<int>(screen.y) - 20);
            // 画面端に重なった案内だけをずらし、回収判定の座標は維持する。
            if (std::abs(x - lastX) < 36 && std::abs(y - lastY) < 36)
                y = lastY + 38 <= screen.y - 20 ? lastY + 38 : lastY - 38;
            DrawBox(x - 16, y - 16, x + 16, y + 16, color, false);
            if (m_siteCount == 1) DrawString(x - 5, y - 8, "X", color);
            else DrawString(x - 12, y - 8, i == 0 ? "近X" : "遠X", color);
            lastX = x;
            lastY = y;
        }
    }

    void MovingBase::Draw()
    {
        const auto size = m_config.BaseSize;
        const auto screen = gameSystem::Window::GetWindowData()->SIZE;
        const shape::Rect viewport{{0, 0}, {static_cast<float>(screen.x), static_cast<float>(screen.y)}};
        const shape::Rect baseRect{gameSystem::Camera::Instance().WorldToScreen(m_pos), size};
        if (m_config.alphaCombat)
        {
            const auto visual = arcaneCaravan::VisualBounds(math::Vector2f{baseRect.Left(), baseRect.Top()}, size);
            // Colliderが画面外でも馬が見える場合があるため、全キャンバスで除外する。
            if (visual.AABB(viewport))
            {
                if (MotionFrame() < 0) arcaneCaravan::DrawIdle(visual.Center());
                else m_animator.DrawAt(visual.Center(), 1.0f);
            }
            // 被害枠は従来のCollider基準を維持し、シールドで防いだ攻撃には表示しない。
            m_hurtEffect.Draw(int(baseRect.Left()), int(baseRect.Top()), int(baseRect.Right()), int(baseRect.Bottom()));
            return;
        }
        const auto marker = cameraGeometry::BaseMarker(baseRect, viewport);
        // 画像を使わない比較経路は既存の矩形表示・画面外判定を維持する。
        if (!marker.offscreen)
        {
            DrawBox(static_cast<int>(baseRect.Left()), static_cast<int>(baseRect.Top()),
                static_cast<int>(baseRect.Right()), static_cast<int>(baseRect.Bottom()),
                GetColor(255, 155, 40), true);
            DrawString(static_cast<int>(baseRect.Left() + 8), static_cast<int>(baseRect.Top() + 24),
                "BASE ->", GetColor(0, 0, 0));
        }
    }
}
