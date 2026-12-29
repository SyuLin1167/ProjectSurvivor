module;
#include <DxLib.h>
#include <cmath>
#include <algorithm>
#include <format>

module UI.PlayHud;
import GameSystem.CameraGeometry;
import GameSystem.Window;
import UI.DisplayElements;
import Object.Enemy;

namespace ui
{
    std::optional<math::Vector2f> NearestEnemyOffset(const object::ObjectManager& objects, math::Vector2f baseCenter)
    {
        std::optional<math::Vector2f> nearest;
        float bestSquared{};
        uint64_t bestId{};
        // 表示範囲やプレイヤーの射程に依存せず、撃破済み・無効な個体を除く。
        for (const auto& item : objects.GetObjForTag(object::ENEMY))
        {
            const auto enemy = std::dynamic_pointer_cast<object::Enemy>(item);
            if (!enemy || !enemy->CanBeAttacked()) continue;
            const auto delta = enemy->Center() - baseCenter;
            const float squared = delta.x * delta.x + delta.y * delta.y;
            if (!nearest || squared < bestSquared || (squared == bestSquared && enemy->TargetId() < bestId))
            {
                nearest = delta;
                bestSquared = squared;
                bestId = enemy->TargetId();
            }
        }
        return nearest;
    }

    /// <summary>位置とワールド差分から同じ形の方向矢印を描く。</summary>
    /// <param name="position">矢印中心の画面座標（px）。</param>
    /// <param name="delta">Pから拠点への差分（u）。</param>
    void DrawBaseArrow(math::Vector2f position, math::Vector2f delta)
    {
        if (delta.x == 0 && delta.y == 0) return;
        const auto direction = delta.Norm();
        const math::Vector2f side{-direction.y, direction.x};
        const auto tip = position + direction * 14.0f;
        const auto left = position - direction * 10.0f + side * 8.0f;
        const auto right = position - direction * 10.0f - side * 8.0f;
        DrawTriangle(static_cast<int>(tip.x), static_cast<int>(tip.y),
            static_cast<int>(left.x), static_cast<int>(left.y),
            static_cast<int>(right.x), static_cast<int>(right.y), GetColor(255, 190, 80), true);
    }

    /// <summary>文字要素を共通描画へ渡す。内容の整形はゲーム側に閉じ込める。</summary>
    /// <param name="text">整形済み文字列。</param>
    /// <param name="x">左端（px）。</param>
    /// <param name="y">上端（px）。</param>
    /// <param name="color">描画色。</param>
    void DrawLabel(const std::string& text, float x, float y, unsigned int color = 0xffffff)
    {
        TextLabel label(text, color);
        label.SetPosition({x, y});
        label.Draw();
    }

    void DrawStageStatus(float health, float maxHealth, float progress, int x, int y)
    {
        DrawLabel(std::format("CARAVAN HP: {:.0f} / {:.0f}", health, maxHealth), static_cast<float>(x), static_cast<float>(y));
        Gauge gauge;
        gauge.SetPosition({static_cast<float>(x), static_cast<float>(y + 24)});
        gauge.SetSize({240, 12});
        gauge.SetValue(health, maxHealth);
        gauge.Draw();
        DrawLabel(std::format("PROGRESS: {}%", ProgressPercent(progress)), static_cast<float>(x), static_cast<float>(y + 48));
    }

    void StageStatus::Draw()
    {
        if (IsVisible()) DrawStageStatus(m_health, m_maxHealth, m_progress, static_cast<int>(m_pos.x), static_cast<int>(m_pos.y));
    }

    void DrawInterceptorBeam(math::Vector2f start, math::Vector2f end, float elapsed)
    {
        // 命中からの経過に合わせて、着弾点の輪だけを広げる。
        const int x = int(end.x), y = int(end.y);
        const int radius = 5 + int(elapsed * 90);
        const auto cyan = GetColor(48, 234, 255);
        DrawLine(int(start.x), int(start.y), x, y, GetColor(10, 65, 110), 5);
        DrawLine(int(start.x), int(start.y), x, y, cyan, 2);
        DrawCircle(x, y, radius, cyan, FALSE, 2);
        DrawLine(x - 5, y, x + 5, y, 0xffffff, 2);
        DrawLine(x, y - 5, x, y + 5, 0xffffff, 2);
    }

    void DrawBossPanel(std::optional<BossHealth> health)
    {
        // 通常HUDの右側に専用表示。失敗時も同じ位置で復帰操作を知らせる。
        const int x = int(gameSystem::Window::GetWindowData()->SIZE.x) - 600;
        DrawBox(x - 12, 12, x + 580, 116, GetColor(30, 20, 25), TRUE);
        if (!health)
        {
            DrawString(x, 24, "BOSS SPAWN FAILED", GetColor(255, 160, 100));
            DrawString(x, 58, "No safe position. Press R to return to Title.", GetColor(255, 255, 255));
        }
        else
        {
            DrawString(x, 24, "BOSS BATTLE - DEFEND THE CARAVAN", GetColor(255, 180, 55));
            DrawFormatString(x, 52, GetColor(255, 255, 255), "BOSS HP %.0f / %.0f", health->current, health->maximum);
            DrawBox(x, 82, x + 560, 104, GetColor(70, 40, 45), TRUE);
            const int fill = int((health->current / health->maximum) * 560);
            DrawBox(x, 82, x + fill, 104, GetColor(220, 55, 70), TRUE);
        }
    }

    void DrawExpeditionStatus(const GrowthValues& growth, int section, int sectionCount, const char* name)
    {
        // 画面下端の同じ行に累計・区間・レベルを従来の順で重ねる。
        const int growthY = int(gameSystem::Window::GetWindowData()->SIZE.y) - 58;
        DrawFormatString(18, growthY, GetColor(90,220,255), "TOTAL XP: %llu",
            growth.totalXp);
        DrawFormatString(480, growthY, GetColor(230,230,230), "SECTION %d / %d   %s",
            section, sectionCount, name);
        // NextRequired が 0 になる上限では次の必要量を表示しない。
        if (growth.nextRequired == 0)
            DrawFormatString(180, growthY, GetColor(90,220,255), "Lv.%d MAX", growth.level);
        else
            DrawFormatString(180, growthY, GetColor(90,220,255), "Lv.%d  NEXT %llu / %llu",
                growth.level, growth.xp,
                growth.nextRequired);
    }

    void PlayHud::Draw()
    {
        if (!IsVisible()) return;
        const auto& values = m_values;
        const auto& baseScreenRect = m_baseScreenRect;
        const auto screen = gameSystem::Window::GetWindowData()->SIZE;
        const shape::Rect viewport{{0, 0}, {static_cast<float>(screen.x), static_cast<float>(screen.y)}};
        const auto marker = cameraGeometry::BaseMarker(baseScreenRect, viewport);
        // Object描画後に背景板ごと重ね、カメラや敵の描画順で文字が隠れないようにする。
        // 探索案内はy=170。操作案内と最寄り敵を独立した行に配置する。
        const auto panel = PlayHudPanel(values.showNearestEnemy);
        const int panelBottom = static_cast<int>(panel.Bottom());
        DrawBox(static_cast<int>(panel.Left()), static_cast<int>(panel.Top()),
            static_cast<int>(panel.Right()), panelBottom, GetColor(15, 20, 25), true);
        // HP減少時だけ短く枠を強調。回復・初回描画では開始しない。
        const int now = GetNowCount();
        if (values.health < m_previousHealth) m_damageAt = now;
        m_previousHealth = values.health;
        const bool hurt = m_damageAt > 0 && now >= m_damageAt && now - m_damageAt < 240;

        // 端でバーを切らず、車体上に空きがない場合は方向案内と同じパネルに戻す。
        int x = std::clamp(int(baseScreenRect.Center().x) - 36, 4, int(screen.x) - 76);
        int y = int(baseScreenRect.Top()) - 10;
        int width = 72;
        if (marker.offscreen || y < 4 || (x <= panel.Right() && y <= panelBottom)
            || (x + width >= int(screen.x) - 612 && y <= 116) || y >= int(screen.y) - 70)
        {
            DrawLabel(std::format("CARAVAN HP: {:.0f} / {:.0f}", values.health, values.maxHealth), 24, 24);
            x = 24;
            y = 49;
            width = 240;
        }
        const float ratio = values.health / values.maxHealth;
        auto color = GetColor(94, 215, 151);
        if (ratio <= 0.25f) color = GetColor(246, 85, 78);
        else if (ratio <= 0.5f) color = GetColor(255, 189, 72);
        DrawBox(x - 2, y - 2, x + width + 2, y + 7, hurt ? 0xfff3d1 : 0x10141c, TRUE);
        DrawBox(x, y, x + width, y + 5, 0x493943, TRUE);
        if (ratio > 0) DrawBox(x, y, x + int(std::ceil(width * ratio)), y + 5, color, TRUE);
        DrawLabel(std::format("PROGRESS: {}%", ProgressPercent(values.progress)), 24, 72);
        // 距離の表示丸めでも到達を早めない。残距離は到達まで最低1uと表示する。
        DrawLabel(std::format("TRAVEL: {}u / {}u | REMAIN: {}u",
            static_cast<int>(std::floor(values.distance)), static_cast<int>(std::round(values.distance + values.remaining)),
            static_cast<int>(std::ceil(values.remaining))), 24, 100);
        DrawBaseArrow({38, 140}, values.toBase);
        DrawLabel(std::format("BASE: {} | {:.1f}u | {} | {}",
            DirectionText(values.toBase), values.baseDistance, values.isNear ? "NEAR" : "FAR",
            marker.offscreen ? "OFFSCREEN" : "ONSCREEN"), 64, 132, GetColor(255, 190, 80));
        DrawLabel("WASD / arrows: move | Auto attack | R: Title", 24, 226);
        if (values.showNearestEnemy)
        {
            const auto& delta = values.toEnemy;
            DrawLabel(delta ? std::format("最寄り敵：{} | {:.1f}u（拠点基準）", DirectionText(*delta), delta->Length())
                            : "最寄り敵：なし", 24, 254);
        }
        if (marker.offscreen)
        {
            // 画面外判定は画面全体。配置だけHUDより下の領域へ収め、上端で重ならないようにする。
            const float markerTop = static_cast<float>(panelBottom + 10);
            const shape::Rect markerArea{{0, markerTop}, {static_cast<float>(screen.x), screen.y - markerTop}};
            const auto position = cameraGeometry::BaseMarker(baseScreenRect, markerArea).position;
            DrawBaseArrow(position, values.toBase);
            DrawLabel("BASE", position.x - 20, position.y + 18, GetColor(255, 190, 80));
        }
    }
}
