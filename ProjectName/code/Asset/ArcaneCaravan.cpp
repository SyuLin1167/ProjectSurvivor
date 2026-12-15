module;
#include <DxLib.h>
module Asset.ArcaneCaravan;
import Asset.Graph;
import Asset.Animation;
import AppContext;

namespace arcaneCaravan
{
    void Load()
    {
        auto& assets = gameSystem::AppCtx::AssetMgr();
        auto* graphs = assets.Fetch<asset::Graph>();
        auto* animations = assets.Fetch<asset::Animation>();
        // 区間移行・Retryでも共有画像を再生成しない。個体の再生状態とは寿命を分ける。
        if (graphs->GetHandle(idleKey) < 0)
            assets.LoadAsync<asset::Graph>(idleKey, "arcaneCaravan/ArcaneCaravan_Idle_E.png");
        if (animations->GetAnim(moveKey).first) return;
        // Animation所有のDivisionGraphで横一列の12枚を分割する。独自時計は設けない。
        assets.LoadAsync<asset::Animation>(moveKey, "arcaneCaravan/ArcaneCaravan_Move_E.png", width, height);
        animations->CreateAnim(MoveDefinition());
    }

    void DrawIdle(math::Vector2f center)
    {
        const auto handle = gameSystem::AppCtx::AssetMgr().Fetch<asset::Graph>()->GetHandle(idleKey);
        const int previousMode = GetDrawMode();
        SetDrawMode(DX_DRAWMODE_NEAREST);
        // 完成済みフレーム全体を描画する。馬・車輪を個別オブジェクトへ分解しない。
        DrawRotaGraph3(int(center.x), int(center.y), width / 2, height / 2, 1, 1, 0, handle, TRUE, FALSE, FALSE);
        SetDrawMode(previousMode);
    }
}
