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
    MovingBase::MovingBase(const stage::StageConfig& config, float initialHealth, float maxHealth,
        bool finalSection, int materials, int shields, int magicLevel, float driveMultiplier, int section)
        : m_finalSection(finalSection),
          m_siteMaterials(finalSection ? 0 : 1 + int(config.extraEarlyMaterials && (section == 1 || section == 2))),
          m_materials(materials), m_shields(shields), m_magic(magicLevel), m_driveMultiplier(driveMultiplier),
          m_maxHealth(maxHealth), m_health(initialHealth), m_config(config)
    {
        // 旧設定も基準Aで開始する。表示と回収判定がずれないよう同じ矩形を使う。
        const float centerY = config.useExplorationDistance520 ? 2568.0f : 2448.0f;
        m_explorationSite = shape::Rect{{2368 - 16, centerY - 16}, {32, 32}};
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
            if (m_collected && !m_delivered)
            {
                // 最終区間では購入分を消さず、従来の帰還報酬を一度だけ加算する。
                if (m_finalSection) m_shields += 2;
                else m_materials += Cargo();
                m_delivered = true; // 加算後に運搬を終了。再接触では付与しない。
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
        if (!m_collected && m_explorationSite.AABB(shape::Rect{center - size.Half(), size}))
            m_collected = true;
    }

    void MovingBase::DrawExploration(const shape::Rect& hudPanel) const
    {
        const auto color = GetColor(80, 245, 210);
        if (m_finalSection)
        {
            const char* status = "最終 Xから帰還で一時+2回";
            if (m_collected) status = "帰還で一時+2回";
            if (m_delivered) status = "一時シールドを追加";
            DrawFormatString(24, 170, color, "素材 %d  |  %s", m_materials, status);
        }
        else if (m_delivered)
            DrawFormatString(24, 170, color, "素材 %d  |  %d個を納品済み", m_materials, m_siteMaterials);
        else if (m_collected)
            DrawFormatString(24, 170, color, "素材 %d  |  %d個を運搬中・キャラバンへ戻る", m_materials, Cargo());
        else
            DrawFormatString(24, 170, color, "素材 %d  |  Xで回収・帰還で素材+%d", m_materials, m_siteMaterials);
        DrawFormatString(24, 198, color, "一時 %d回", m_shields);
        if (m_magic.Waiting())
            DrawFormatString(150, 198, GetColor(255, 210, 110), "魔導 Lv.%d  再付与まで %d秒",
                m_magic.Level(), static_cast<int>(std::ceil(m_magic.Remaining())));
        else if (m_magic.Hits())
            DrawFormatString(150, 198, color, "魔導 Lv.%d  展開中 %d回", m_magic.Level(), m_magic.Hits());
        else
            DrawString(150, 198, m_magic.Level() ? "魔導  消費済み" : "魔導  未取得", color);
        if (m_collected) return;

        const auto screen = gameSystem::Window::GetWindowData()->SIZE;
        const auto point = gameSystem::Camera::Instance().WorldToScreen(m_explorationSite.Center());
        const int x = std::clamp(static_cast<int>(point.x), 20, static_cast<int>(screen.x) - 20);
        // 地点の表示だけを背景板の下に避ける。ワールド上の回収判定は移動しない。
        const int top = x - 16 <= hudPanel.Right() ? static_cast<int>(hudPanel.Bottom()) + 20 : 20;
        const int y = std::clamp(static_cast<int>(point.y), top, static_cast<int>(screen.y) - 20);
        DrawBox(x - 16, y - 16, x + 16, y + 16, color, false);
        DrawString(x - 5, y - 8, "X", color);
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
