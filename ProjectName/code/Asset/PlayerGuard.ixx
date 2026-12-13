export module Asset.PlayerGuard;
import Asset.EnemyIdle;
import Asset.AnimationDef;
import MyLib.Math.Vector2;
import <array>;
import <string>;

export namespace playerGuard
{
    // 既存の画面座標系・等角度量子化を共有し、左右反転の素材選択は使わない。
    using Direction = enemyIdle::Direction;
    /// <summary>護衛者の方向別原本と再生条件。左右非対称の8原本を保持する。</summary>
    struct Definition
    {
        const char* idleKey; // 48px静止PNGとGraphの名前。
        const char* walkKey; // 分割シートとAnimationの名前。
        int frameCount; // 原本枚数。Playerには持ち込まない。
        float loopSeconds; // 一周のゲーム秒。
    };
    inline constexpr std::array<Definition, 8> definitions{{
        {"PlayerGuard_Idle_N", "PlayerGuard_Walk_N", 8, 0.64f},
        {"PlayerGuard_Idle_NE", "PlayerGuard_Walk_NE", 8, 0.64f},
        {"PlayerGuard_Idle_E", "PlayerGuard_Walk_E", 8, 0.64f},
        {"PlayerGuard_Idle_SE", "PlayerGuard_Walk_SE", 8, 0.64f},
        {"PlayerGuard_Idle_S", "PlayerGuard_Walk_S", 8, 0.64f},
        {"PlayerGuard_Idle_SW", "PlayerGuard_Walk_SW", 8, 0.64f},
        {"PlayerGuard_Idle_W", "PlayerGuard_Walk_W", 8, 0.64f},
        {"PlayerGuard_Idle_NW", "PlayerGuard_Walk_NW", 8, 0.64f}
    }};
    inline constexpr int frameSize = 48; // 原本キャンバス辺長(px)。表示倍率は1。
    inline const math::Vector2f footAnchor{24, 45}; // 透明余白を含めた共通足元(px)。

    /// <summary>表示方向と同じ採用原本を返す。反転で代替しない。</summary>
    /// <param name="direction">量子化済みの8方向。</param>
    /// <returns>アプリ全体で不変の素材定義。</returns>
    inline const Definition& ForDirection(Direction direction) { return definitions.at(static_cast<int>(direction)); }
    /// <summary>可変枚数・周期から0始まりの既存Animation定義を作る。</summary>
    /// <param name="clip">採用原本の再生条件。</param>
    /// <returns>終了番号が排他的なループ定義。</returns>
    inline asset::AnimationDef WalkDefinition(const Definition& clip)
    {
        asset::AnimationDef definition{};
        definition.name = clip.walkKey;
        definition.type = asset::AnimType::LOOP;
        definition.startFrame = 0;
        definition.endFrame = static_cast<float>(clip.frameCount);
        definition.animationSpeed = clip.frameCount / clip.loopSeconds;
        definition.size = {frameSize, frameSize};
        return definition;
    }
    /// <summary>Collider下辺中央を足元アンカーに合わせ、キャンバス中心を求める。</summary>
    /// <param name="topLeft">Collider左上。ワールド・画面座標のいずれでも同じ補正。</param>
    /// <param name="colliderSize">既存の当たり判定寸法(u)。拡大しない。</param>
    /// <returns>IdleとWalkで共有する48px描画中心。</returns>
    inline math::Vector2f DrawCenter(math::Vector2f topLeft, math::Vector2f colliderSize)
    {
        return topLeft + math::Vector2f{colliderSize.x / 2, colliderSize.y} - footAnchor + math::Vector2f{24, 24};
    }
    /// <summary>LoadingScene内で8方向のIdleと分割Walkを既存AssetManagerへ登録する。</summary>
    void Load();
    /// <summary>停止方向の原本を1倍・Pointで描画し、描画モードを復元する。</summary>
    /// <param name="direction">最後に移動した方向。</param>
    /// <param name="center">画面上の48pxキャンバス中心。</param>
    void DrawIdle(Direction direction, math::Vector2f center);
}
