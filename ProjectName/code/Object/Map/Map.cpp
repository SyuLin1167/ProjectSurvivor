module;
#include <DxLib.h>
#include <algorithm>

module Object.Map;

import Scene.StageConfig;
import Asset.Graph;
import AppContext;
import <array>;
import <cstdint>;
import <string>;
import GameSystem.Camera;
import GameSystem.Window;

using namespace gameSystem;
using namespace math;

namespace object
{
    namespace
    {
        constexpr int tileSize = 32; // 採用原本の1倍表示。Colliderやワールド寸法とは独立する。
        constexpr std::array<const char*, 7> tileNames{
            "01_Waste_A", "02_Waste_B", "03_Road_A", "04_Road_B",
            "05_Edge_N", "06_Edge_S", "07_Waste_Stones"};

        /// <summary>ワールド格子から表示タイルだけを選ぶ。乱数状態を進めず、Retryでも配置を維持する。</summary>
        /// <param name="column">0以上のワールド列。</param>
        /// <param name="row">0以上のワールド行。</param>
        /// <param name="roadRow">キャラバン進行線を含む行。</param>
        /// <returns>tileNames内の描画用添字。</returns>
        int TileIndex(int column, int row, int roadRow)
        {
            // 境界は上下各1行、中央は道路4行。接続面は採用素材の向きをそのまま使用する。
            if (row == roadRow - 3) return 4;
            if (row == roadRow + 2) return 5;
            // 座標を混ぜて短い縞状反復を避ける。符号なし演算の折り返しは意図したもの。
            std::uint32_t pattern = std::uint32_t(column) * 0x9e3779b9u ^ std::uint32_t(row) * 0x85ebca6bu;
            pattern ^= pattern >> 16;
            pattern *= 0x7feb352du;
            pattern ^= pattern >> 15;
            const auto variant = pattern % 100;
            if (row >= roadRow - 2 && row <= roadRow + 1)
            {
                if (variant < 65) return 2;
                return 3;
            }
            // 制作メモの混合例を採用。石は荒野だけに約9%置き、道上の細脚と競合させない。
            if (variant < 62) return 0;
            if (variant < 91) return 1;
            return 6;
        }
    }

    void Map::LoadTiles()
    {
        auto& assets = AppCtx::AssetMgr();
        auto* graphs = assets.Fetch<asset::Graph>();
        for (const auto* name : tileNames)
        {
            // 共有画像はLoadingSceneで初回だけ取得し、区間/Retryでは再利用する。
            if (graphs->GetHandle(name) < 0)
                assets.LoadAsync<asset::Graph>(name, "pilgrimRoad/" + std::string(name) + ".png");
        }
    }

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
            // 原本7枚を加工せず、可視格子だけ1倍で描く。配置はカメラではなくワールド座標に固定する。
            const int firstColumn = (std::max)(0, int(offset.x) / tileSize);
            const int firstRow = (std::max)(0, int(offset.y) / tileSize);
            const int lastColumn = (endX + tileSize - 1) / tileSize;
            const int lastRow = (endY + tileSize - 1) / tileSize;
            const int roadRow = int(m_stageConfig.BaseCenter.y) / tileSize;
            std::array<int, 7> handles{};
            auto* graphs = AppCtx::AssetMgr().Fetch<asset::Graph>();
            for (size_t i = 0; i < tileNames.size(); ++i) handles[i] = graphs->GetHandle(tileNames[i]);
            const int previousMode = GetDrawMode();
            SetDrawMode(DX_DRAWMODE_NEAREST);
            for (int row = firstRow; row < lastRow; ++row)
            for (int column = firstColumn; column < lastColumn; ++column)
            {
                const int x = column * tileSize, y = row * tileSize;
                // カメラ端数の丸めを共通化し、隣り合う32pxタイルの隙間・重なりを防ぐ。
                const int screenX = x - int(offset.x), screenY = y - int(offset.y);
                const int width = (std::min)(tileSize, int(m_stageConfig.WorldWidth) - x);
                const int height = (std::min)(tileSize, int(m_stageConfig.WorldHeight) - y);
                DrawRectGraph(screenX, screenY, 0, 0, width, height,
                    handles[TileIndex(column, row, roadRow)], FALSE);
            }
            SetDrawMode(previousMode);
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
