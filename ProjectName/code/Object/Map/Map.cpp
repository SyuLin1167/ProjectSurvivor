module;
#include <DxLib.h>
#include <algorithm>

module Object.Map;

import Scene.StageConfig;
import Expedition.ExpeditionMap;
import <random>;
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

    Map::Map(const stage::StageConfig& config, expedition::Terrain terrain)
        : m_stageConfig(config)
    {
        using expedition::Terrain;
        if (!config.alphaCombat) return;
        const bool forest = terrain == Terrain::AshMistForest;
        const bool pilgrim = terrain == Terrain::PilgrimRoad;
        const std::string folder = forest ? "AshMistForest/" : "OldRoad/";
        // 拡張子を除いた相対パスをキーにして、同名の7枠を地形間で共有しない。
        const std::string tiles = pilgrim ? "pilgrimRoad/" : folder + "Tiles/";
        for (size_t i = 0; i < tileNames.size(); ++i) m_tiles[i] = tiles + tileNames[i];
        if (pilgrim) return;
        if (forest) m_decorKeys = {"Moss", "Shrub", "DeadTree", "AshFir", "ForkedSnag"};
        else m_decorKeys = {"DryGrass", "Rubble", "BrokenWall"};
        for (auto& key : m_decorKeys) key = folder + "Decor/" + key;
        PlaceDecorations(forest);
    }

    void Map::LoadTiles() const
    {
        auto& assets = AppCtx::AssetMgr();
        auto* graphs = assets.Fetch<asset::Graph>();
        const auto load = [&](const std::string& key) {
            if (graphs->GetHandle(key) < 0) assets.LoadAsync<asset::Graph>(key, key + ".png");
        };
        for (const auto& key : m_tiles) load(key);
        for (const auto& key : m_decorKeys) load(key);
    }

    void Map::PlaceDecorations(bool forest)
    {
        // 区間生成時に一度だけ配置。背景専用の固定シードで戦闘・ドロップの抽選と分離する。
        std::mt19937 layout(forest ? 50302u : 50301u);
        const auto pick = [&](int n) { return int(layout() % n); };
        const int roadY = int(m_stageConfig.BaseCenter.y) / tileSize * tileSize;
        const int width = int(m_stageConfig.WorldWidth), height = int(m_stageConfig.WorldHeight);
        const auto place = [&](int x, int y, int slot) {
            const int w = slot < 2 ? 32 : 64;
            const int h = forest && slot >= 2 ? 96 : 32;
            // 境界タイルを含む道幅と探索地点の周囲には枝先も入れない。
            if (y < roadY + 112 && y + h > roadY - 112) return;
            const auto overlaps = [&](float cx, float cy) {
                return x < cx + 88 && x + w > cx - 88 && y < cy + 88 && y + h > cy - 88;
            };
            if (overlaps(2368.0f, m_stageConfig.useExplorationDistance520 ? 2568.0f : 2448.0f)) return;
            if (m_stageConfig.splitEarlySites)
                for (const auto& site : m_stageConfig.earlySites)
                    if (overlaps(site.x, site.y)) return;
            m_decorations.push_back({x, y, slot, pick(2) != 0});
        };

        for (int side : {-1, 1})
        for (int depth = 112; depth < height; depth += 168)
        {
            const int top = side < 0 ? roadY - depth - 168 : roadY + depth;
            if (top >= height || top + 168 <= 0) continue;
            for (int x = -pick(240); x < width; x += 224 + pick(160))
            {
                // 苔・低木または枯れ草・瓦礫を散らし、道沿いには壁の断片を多めに残す。
                const int count = 2 + pick(5);
                for (int i = 0; i < count; ++i)
                    place(x + pick(256), top + pick(136), pick(2));
                if (!forest)
                {
                    if (pick(100) < (depth == 112 ? 76 : 32))
                        place(x + pick(192), top + pick(136), 2);
                    continue;
                }
                // Trees.csvの前後2列・左右反転・異なる樹種の組み合わせを木立単位で変える。
                if (pick(100) < 21) continue;
                const int origin = x + pick(74), columns = 2 + pick(4);
                // 木立単位で奥行きをずらし、横方向に空白の帯が連ならないようにする。
                const int groveY = top + (depth == 112 ? side * pick(44) : pick(113) - 56);
                for (int i = 0; i < columns; ++i)
                {
                    const int tx = origin + i * 49 + pick(14);
                    place(tx, groveY + pick(32), 2 + pick(3));
                    if (pick(4) != 0) place(tx + 16 + pick(20), groveY + 36 + pick(37), 2 + pick(3));
                }
            }
        }
        std::stable_sort(m_decorations.begin(), m_decorations.end(),
            [](const Decoration& a, const Decoration& b) { return a.y < b.y; });
    }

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
            for (size_t i = 0; i < tileNames.size(); ++i) handles[i] = graphs->GetHandle(m_tiles[i]);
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
            // タイルと同じ整数オフセットを使う。画面外から張り出す枝と壁も含めて描く。
            if (!m_decorations.empty())
            {
                std::array<int, 5> decor{};
                for (size_t i = 0; i < m_decorKeys.size(); ++i) decor[i] = graphs->GetHandle(m_decorKeys[i]);
                auto it = std::lower_bound(m_decorations.begin(), m_decorations.end(), int(offset.y) - 96,
                    [](const Decoration& a, int y) { return a.y < y; });
                for (; it != m_decorations.end() && it->y < endY; ++it)
                {
                    if (it->x + 64 <= int(offset.x) || it->x >= endX) continue;
                    const int x = it->x - int(offset.x), y = it->y - int(offset.y);
                    if (it->flip) DrawTurnGraph(x, y, decor[it->slot], TRUE);
                    else DrawGraph(x, y, decor[it->slot], TRUE);
                }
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
