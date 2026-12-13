module;
#include <DxLib.h>
module Asset.PlayerGuard;
import Asset.Graph;
import Asset.Animation;
import AppContext;

namespace playerGuard
{
    void Load()
    {
        auto& assets = gameSystem::AppCtx::AssetMgr();
        auto* graphs = assets.Fetch<asset::Graph>();
        auto* animations = assets.Fetch<asset::Animation>();
        // 同じ定義表から読込と再生条件を登録する。Retryでも共有画像を再生成しない。
        for (const auto& definition : definitions)
        {
            if (graphs->GetHandle(definition.idleKey) < 0)
                assets.LoadAsync<asset::Graph>(definition.idleKey, "playerGuard/idle/" + std::string(definition.idleKey) + ".png");
            if (animations->GetAnim(definition.walkKey).first) continue;
            // Animationが所有するDivisionGraphへ48px分割を渡し、時計はAnimatorに任せる。
            assets.LoadAsync<asset::Animation>(definition.walkKey, "playerGuard/walk/" + std::string(definition.walkKey) + ".png", frameSize, frameSize);
            animations->CreateAnim(WalkDefinition(definition));
        }
    }

    void DrawIdle(Direction direction, math::Vector2f center)
    {
        const auto handle = gameSystem::AppCtx::AssetMgr().Fetch<asset::Graph>()->GetHandle(ForDirection(direction).idleKey);
        const int previousMode = GetDrawMode();
        SetDrawMode(DX_DRAWMODE_NEAREST);
        // 左右の装備を保つため反転しない。Walkと同じキャンバス中心を使用する。
        DrawRotaGraph3(int(center.x), int(center.y), frameSize / 2, frameSize / 2, 1, 1, 0, handle, TRUE, FALSE, FALSE);
        SetDrawMode(previousMode);
    }
}
