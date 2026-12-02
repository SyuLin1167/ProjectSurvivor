module;
#include <DxLib.h>
#include <algorithm>

module Object.Map;

import Scene.StageConfig;
import GameSystem.Camera;
import GameSystem.Window;

using namespace gameSystem;
using namespace math;

namespace object
{
    Map::Map(const stage::StageConfig& config)
        : m_stageConfig(config) {}
    void Map::Init()
    {
        // 試作ではJSONのワールド寸法をそのまま使用し、グリッド数への丸めを避ける。
        Camera::Instance().SetWorldSize({m_stageConfig.WorldWidth, m_stageConfig.WorldHeight});
    }

    void Map::Draw()
    {
        // 画面内のグリッドだけ描画し、大きなワールドでも描画本数を抑える。
        auto& camera = Camera::Instance();
        const auto offset = camera.GetOffset();
        const auto screen = Window::GetWindowData()->SIZE;
        const int spacing = m_stageConfig.GridSize;
        const int startX = (std::max)(0, static_cast<int>(offset.x) / spacing * spacing);
        const int startY = (std::max)(0, static_cast<int>(offset.y) / spacing * spacing);
        const int endX = static_cast<int>((std::min)(m_stageConfig.WorldWidth, offset.x + screen.x));
        const int endY = static_cast<int>((std::min)(m_stageConfig.WorldHeight, offset.y + screen.y));
        if (m_stageConfig.alphaCombat)
        {
            // 敵の細い脚と競合しないよう、地面は青灰の大きな色面を基準にする。
            // 本タイル制作前の表示基準。画面サイズで伸縮せず、32uのワールド格子に固定する。
            constexpr int tile = 32;
            const auto origin = camera.WorldToScreen(0, 0);
            const auto edge = camera.WorldToScreen(m_stageConfig.WorldWidth, m_stageConfig.WorldHeight);
            DrawBox(int(origin.x), int(origin.y), int(edge.x), int(edge.y), GetColor(29, 31, 35), TRUE);
            const int firstColumn = (std::max)(0, int(offset.x) / tile);
            const int lastColumn = (endX + tile - 1) / tile;
            const int roadY = int(m_stageConfig.BaseCenter.y);
            // 緩い路肩の幅変化を固定パターンで作る。細かいノイズと一直線の縁取りは避ける。
            constexpr int shoulders[]{0, 0, 8, 8, 16, 8, 8, 0, -8, -8, 0, 8, 0, 0, -8, 0};
            for (int column = firstColumn; column < lastColumn; ++column)
            {
                const int x = column * tile;
                const int top = roadY - 96 - shoulders[column % 16];
                const int bottom = roadY + 96 + shoulders[(column + 7) % 16];
                const auto p = camera.WorldToScreen(float(x), float(top));
                const int right = int(camera.WorldToScreen(float((std::min)(x + tile, int(m_stageConfig.WorldWidth))), 0).x);
                const int lower = int(camera.WorldToScreen(0, float(bottom)).y);
                // 土が荒野へ薄く混ざる3段階の低コントラストな路肩。中央は静かな踏み固めた土。
                DrawBox(int(p.x), int(p.y)-24, right, lower+24, GetColor(32, 33, 36), TRUE);
                DrawBox(int(p.x), int(p.y)-8, right, lower+8, GetColor(37, 36, 37), TRUE);
                DrawBox(int(p.x), int(p.y)+8, right, lower-8, GetColor(43, 40, 39), TRUE);
                // 轍を線で連続させず、所々に幅のある擦れ跡を残す。
                if (column % 7 < 3)
                {
                    const auto wear = camera.WorldToScreen(float(x), float(roadY - 32 + (column % 3) * 16));
                    DrawBox(int(wear.x), int(wear.y), right, int(wear.y)+8, GetColor(45, 42, 40), TRUE);
                }
                // 道の外だけに疎らな風化石を置く。毎タイルの草や装飾は描かない。
                if (column % 13 == 4)
                {
                    const auto stone = camera.WorldToScreen(float(x), float(roadY - 192 - (column % 3) * tile));
                    DrawBox(int(stone.x), int(stone.y), int(stone.x)+16, int(stone.y)+5, GetColor(40, 41, 43), TRUE);
                    DrawBox(int(stone.x)+4, int(stone.y)-3, int(stone.x)+12, int(stone.y), GetColor(43, 43, 44), TRUE);
                }
            }
            return;
        }
        for (int x = startX; x <= endX; x += spacing)
        {
            const auto p = camera.WorldToScreen(static_cast<float>(x), 0);
            DrawLine(static_cast<int>(p.x), 0, static_cast<int>(p.x),
                static_cast<int>(screen.y), GetColor(45, 55, 65));
        }
        for (int y = startY; y <= endY; y += spacing)
        {
            const auto p = camera.WorldToScreen(0, static_cast<float>(y));
            DrawLine(0, static_cast<int>(p.y), static_cast<int>(screen.x),
                static_cast<int>(p.y), GetColor(45, 55, 65));
        }
        const auto origin = camera.WorldToScreen(0, 0);
        const auto end = camera.WorldToScreen(m_stageConfig.WorldWidth - 1, m_stageConfig.WorldHeight - 1);
        DrawBox(static_cast<int>(origin.x), static_cast<int>(origin.y),
            static_cast<int>(end.x), static_cast<int>(end.y), GetColor(220, 220, 220), false);
    }
}
