module;
#include <DxLib.h>
#include <cstdio>
#include <cmath>
module Scene.LevelUp;
import UI.Button;
import GameSystem.Window;
import MyLib.Shape.Rect;
import <array>;
namespace scene
{
    LevelUp::LevelUp(progression::ProgressionState& growth, float baseRange, float routeRange) : m_growth(growth)
    {
        using progression::Upgrade;
        const std::array<const char*, static_cast<size_t>(Upgrade::Count)> labels{
            "攻撃力", "攻撃速度", "移動速度", "吸引範囲", "攻撃弾数", "攻撃範囲" };
        const auto size = gameSystem::Window::GetWindowData()->SIZE;
        float y = float(size.y) / 2 - 50;
        for (const auto choice : growth.Choices())
        {
            const int rank = growth.Rank(choice);
            const auto name = labels[static_cast<size_t>(choice)];
            char text[192];
            if (choice == Upgrade::Targets)
                sprintf_s(text, "%s  Lv.%d/%d    %d体 → %d体    近い敵を同時攻撃",
                    name, rank, growth.RankLimit(choice), growth.TargetCount(), growth.TargetCount(true));
            else if (choice == Upgrade::Range)
            {
                const float before = growth.AttackRange(baseRange, routeRange);
                const float after = growth.AttackRange(baseRange, routeRange, true);
                sprintf_s(text, "%s  Lv.%d/%d    %.1fu → %.1fu    射程 +%.1fu",
                    name, rank, growth.RankLimit(choice), before, after, after - before);
            }
            else
            {
                const float before = growth.Multiplier(choice);
                const float after = growth.Multiplier(choice, true);
                // 配布値の整数表示を維持し、小数の増分を設定した場合は小数部も表示する。
                const float delta = 100 * (after - before);
                const int digits = std::abs(delta - std::round(delta)) < 0.001f ? 0 : 2;
                sprintf_s(text, "%s  Lv.%d    基礎値比 %.*f%% → %.*f%%    +%.*f%%",
                    name, rank, digits, 100 * before, digits, 100 * after, digits, delta);
            }
            ui::ButtonDef button(text,
                shape::Rect{{float(size.x)/2 - 280, y}, {560, 60}}, GetColor(170,200,220));
            button.onReleased = [this, choice] { m_choice = choice; };
            m_ui.Create<ui::Button>(&button);
            y += 80;
        }
    }
    SceneCmd LevelUp::Update()
    {
        m_ui.Update();
        if (m_choice && m_growth.Select(*m_choice)) return CmdPop{};
        return std::monostate{};
    }
    void LevelUp::Draw()
    {
        const auto size = gameSystem::Window::GetWindowData()->SIZE;
        SetDrawBlendMode(DX_BLENDMODE_ALPHA, 180);
        DrawBox(0,0,size.x,size.y,GetColor(0,0,0),TRUE);
        SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
        DrawString(size.x/2-280,size.y/2-110,"LEVEL UP / 強化を1つ選択",GetColor(255,255,255));
        // 大量取得時も残り選択数を示し、同じ画面の繰り返しを停止と誤認させない。
        DrawFormatString(size.x/2-280, size.y/2-85, GetColor(255,255,255),
            "Lv.%d / %d   残り選択: %d", m_growth.Level(), progression::MaxLevel, m_growth.Pending());
        m_ui.Draw();
    }
}
