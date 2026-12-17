module;
#include <DxLib.h>
module Asset.EnemyIdle;
import Asset.Graph;
import Asset.Animation;
import AppContext;

namespace enemyIdle
{
    void LoadBoss(const MotionClip& clip)
    {
        auto& assets = gameSystem::AppCtx::AssetMgr();
        auto* animations = assets.Fetch<asset::Animation>();
        if (animations->GetAnim(clip.key).first) return;
        assets.LoadAsync<asset::Animation>(clip.key, "enemies/boss/" + std::string(clip.key) + ".png", bossSize, bossSize);
        animations->CreateAnim(MotionDefinition(clip, bossSize));
    }

    void Load()
    {
        auto& assets = gameSystem::AppCtx::AssetMgr();
        auto* graph = assets.Fetch<asset::Graph>();
        // Animation内のDivisionGraphが48pxに分割して所有し、全個体で共有する。
        // Retryで同じハンドルを再作成せず、既存Animatorの参照先を維持する。
        auto* animations = assets.Fetch<asset::Animation>();
        for (const auto& [look, clips] : motionDefinitions)
        {
            for (const auto& clip : clips)
            {
                if (animations->GetAnim(clip.key).first) continue;
                // AssetManagerからAnimation所有のDivisionGraphへ48px分割を渡す。
                assets.LoadAsync<asset::Animation>(clip.key, "enemies/run/" + std::string(clip.key) + ".png",
                    motionFrameSize, motionFrameSize);
                animations->CreateAnim(MotionDefinition(clip));
            }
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

    void Draw(const combat::EnemyConfig& config, Direction direction, math::Vector2f center)
    {
        const auto& definition = GetDefinition(config.look);
        const auto frame = SelectFrame(direction, definition.mirrorLeft);
        const auto name = Name(definition, frame.source);
        const auto handle = gameSystem::AppCtx::AssetMgr().Fetch<asset::Graph>()->GetHandle(name);
        const int previousMode = GetDrawMode();
        SetDrawMode(DX_DRAWMODE_NEAREST);
        // キャンバス中心(16,16)を固定し、接地行29は反転後も同じ高さに保つ。
        // VisualBoundsと同じ倍率で全枠を拡大する。Colliderは拡大しない。
        DrawRotaGraph3(int(center.x), int(center.y), 16, 16, config.idleScale, config.idleScale,
            0.0, handle, TRUE, frame.reverseX, FALSE);
        SetDrawMode(previousMode);
    }
}
