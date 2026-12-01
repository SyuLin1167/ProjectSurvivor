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

    void Draw(combat::EnemyConfig::Look look, Direction direction, math::Vector2f center)
    {
        const auto& definition = GetDefinition(look);
        const auto frame = SelectFrame(direction, definition.mirrorLeft);
        const auto handle = gameSystem::AppCtx::AssetMgr().Fetch<asset::Graph>()->GetHandle(Name(definition, frame.source));
        const int previousMode = GetDrawMode();
        SetDrawMode(DX_DRAWMODE_NEAREST);
        // キャンバス中心(16,16)を固定し、接地行29は反転後も同じ高さに保つ。
        // 全32px枠を既存VisualBoundsに収めるため、Colliderや画面外生成条件を変えない。
        DrawRotaGraph3(int(center.x), int(center.y), 16, 16, 1.0, 1.0, 0.0, handle, TRUE, frame.reverseX, FALSE);
        SetDrawMode(previousMode);
    }
}
