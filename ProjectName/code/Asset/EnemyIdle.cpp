module;
#include <DxLib.h>
module Asset.EnemyIdle;
import Asset.Graph;
import AppContext;

namespace enemyIdle
{
    void Load()
    {
        auto& assets = gameSystem::AppCtx::AssetMgr();
        auto* graph = assets.Fetch<asset::Graph>();
        // 個別PNGの所有は既存Graphに任せ、全個体で4ハンドルを共有する。
        for (int index = 0; index < WalkPlayback::FrameCount; ++index)
        {
            const auto name = WalkName(index);
            if (graph->GetHandle(name) < 0)
                assets.LoadAsync<asset::Graph>(name, "enemies/walk/" + name + ".png");
        }
        for (const auto& definition : definitions)
        {
            for (int index = 0; index < 8; ++index)
            {
                // 反転元を重複予約しない。4方向では斜め画像も要求しない。
                if (!definition.eightDirections && index % 2 != 0) continue;
                const auto direction = static_cast<Direction>(index);
                if (SelectFrame(direction, definition.mirrorLeft).reverseX) continue;
                const auto name = Name(definition, direction);
                if (graph->GetHandle(name) < 0)
                    assets.LoadAsync<asset::Graph>(name, "enemies/idle/" + name + ".png");
            }
        }
    }

    void Draw(const combat::EnemyConfig& config, Direction direction, math::Vector2f center, int walkFrame)
    {
        const auto& definition = GetDefinition(config.look);
        const auto frame = SelectFrame(direction, definition.mirrorLeft);
        auto name = Name(definition, frame.source);
        bool reverseX = frame.reverseX;
        if (walkFrame >= 0)
        {
            name = WalkName(walkFrame);
            // WalkはEのみ。Idleの個別左画像設定とは独立してWへ水平反転する。
            reverseX = direction == Direction::W;
        }
        const auto handle = gameSystem::AppCtx::AssetMgr().Fetch<asset::Graph>()->GetHandle(name);
        const int previousMode = GetDrawMode();
        SetDrawMode(DX_DRAWMODE_NEAREST);
        // キャンバス中心(16,16)を固定し、接地行29は反転後も同じ高さに保つ。
        // VisualBoundsと同じ倍率で全枠を拡大する。Colliderは拡大しない。
        DrawRotaGraph3(int(center.x), int(center.y), 16, 16, config.idleScale, config.idleScale,
            0.0, handle, TRUE, reverseX, FALSE);
        SetDrawMode(previousMode);
    }
}
