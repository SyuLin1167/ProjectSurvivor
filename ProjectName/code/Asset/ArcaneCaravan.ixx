export module Asset.ArcaneCaravan;
import Asset.AnimationDef;
import MyLib.Math.Vector2;
import MyLib.Shape.Rect;

export namespace arcaneCaravan
{
    inline constexpr const char* idleKey = "ArcaneCaravan_Idle_E";
    inline constexpr const char* moveKey = "ArcaneCaravan_Move_E";
    inline constexpr int width = 128, height = 96; // 採用原本のキャンバス(px)。倍率は1。
    inline constexpr int frameCount = 12; // 枚数・周期は素材定義だけが管理する。
    inline constexpr float loopSeconds = 0.96f;
    inline const math::Vector2f anchor{43, 87}; // 車体下の接地点。Collider下辺中央へ合わせる。

    /// <summary>採用Moveを0始まり・終了番号排他的の既存ループ定義へ変換する。</summary>
    /// <returns>12枚を各80msで再生するAnimation定義。</returns>
    inline asset::AnimationDef MoveDefinition()
    {
        asset::AnimationDef definition{};
        definition.name = moveKey;
        definition.type = asset::AnimType::LOOP;
        definition.startFrame = 0;
        definition.endFrame = frameCount;
        definition.animationSpeed = frameCount / loopSeconds;
        definition.size = {width, height};
        return definition;
    }
    /// <summary>既存Colliderと独立した描画領域を求める。馬を含む全枠を画面外判定にも使用する。</summary>
    /// <param name="topLeft">Collider左上のワールドまたは画面座標。</param>
    /// <param name="colliderSize">既存Colliderの寸法(u)。変更しない。</param>
    /// <returns>128×96px・1倍のキャンバス矩形。</returns>
    inline shape::Rect VisualBounds(math::Vector2f topLeft, math::Vector2f colliderSize)
    {
        return {topLeft + math::Vector2f{colliderSize.x / 2, colliderSize.y} - anchor, {width, height}};
    }
    /// <summary>LoadingSceneの既存読込経路でIdleと分割Moveを登録する。</summary>
    void Load();
    /// <summary>停止時の採用Idleを1倍・Pointで描画し、描画モードを復元する。</summary>
    /// <param name="center">VisualBoundsから得た画面上のキャンバス中心。</param>
    void DrawIdle(math::Vector2f center);
}
