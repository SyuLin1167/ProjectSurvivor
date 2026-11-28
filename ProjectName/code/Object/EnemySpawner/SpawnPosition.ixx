export module Object.SpawnPosition;
import MyLib.Math.Vector2;
import MyLib.Shape.Rect;
import Object.EnemyConfig;
import <array>;
import <algorithm>;
import <cmath>;

export namespace spawnPosition
{
    inline constexpr float EdgeMargin = 48; // 描画範囲と画面端の最小余白（u）。
    inline constexpr float PlayerClearance = 256, EnemyClearance = 64, BaseClearance = 64;
    inline constexpr float ApproachSeconds = 15; // 接近を許容するゲーム秒。
    inline constexpr size_t DirectionCount = 16;
    inline constexpr size_t CandidateCount = DirectionCount * 2;
    inline constexpr float RingWidth = 640; // 内半径に加える円環の幅（u）。

    /// <summary>キャラバン中心の円環から16方向の候補を作る。採否判定は呼び出し側が行う。</summary>
    /// <param name="baseCenter">護送対象の中心（u）。カメラ位置には依存しない。</param>
    /// <param name="innerRadius">設定検証済みの円環内半径（u）。外半径はこの値＋RingWidth。</param>
    /// <returns>内周・外周を使う、画面外・境界・安全距離の検証前の候補。</returns>
    inline std::array<math::Vector2f, CandidateCount> Candidates(
        math::Vector2f baseCenter, float innerRadius)
    {
        // 方向は一度だけ計算する。円環の構築自体には交差判定用のCircleは不要。
        static const auto directions = []
        {
            std::array<math::Vector2f, DirectionCount> values{};
            constexpr float fullTurn = 6.283185307179586f;
            for (size_t i = 0; i < DirectionCount; ++i)
            {
                const float angle = fullTurn * static_cast<float>(i) / DirectionCount;
                values[i] = {std::cos(angle), std::sin(angle)};
            }
            return values;
        }();
        std::array<math::Vector2f, CandidateCount> points{};
        // 同じ方向の内周・外周を確認し、距離帯との組合せによる見落としを避ける。
        for (size_t i = 0; i < DirectionCount; ++i)
        {
            points[i * 2] = baseCenter + directions[i] * innerRadius;
            points[i * 2 + 1] = baseCenter + directions[i] * (innerRadius + RingWidth);
        }
        return points;
    }

    /// <summary>敵の全描画領域が余白付き可視矩形と重ならないか調べる。</summary>
    /// <param name="position">候補中心（u）。</param>
    /// <param name="enemy">描画形状。</param>
    /// <param name="view">現在の可視範囲。</param>
    /// <returns>完全に画面外ならtrue。</returns>
    inline bool Outside(math::Vector2f position, const combat::EnemyConfig& enemy, const shape::Rect& view)
    {
        const math::Vector2f margin{EdgeMargin - 0.01f, EdgeMargin - 0.01f};
        return !enemy.VisualBounds(position).AABB({view.pos - margin, view.size + margin * 2});
    }

    /// <summary>既存の直線追跡を粗い時間刻みで見積もり、遠すぎる候補を除外する。</summary>
    /// <param name="position">候補中心。</param>
    /// <param name="enemy">移動速度と円半径。</param>
    /// <param name="base">拠点の矩形。</param>
    /// <param name="baseSpeed">拠点の+X方向速度（u/s）。</param>
    /// <param name="endX">試行終了の拠点中心X。</param>
    /// <returns>15秒以内かつ終端前に接近する見込みがある場合true。停止対象には終端時間の制限を付けない。</returns>
    inline bool CanApproach(math::Vector2f position, const combat::EnemyConfig& enemy,
        shape::Rect base, float baseSpeed, float endX)
    {
        constexpr float step = 0.25f; // 候補選定時だけの見積もり。ゲームのdtは変更しない。
        float duration = ApproachSeconds;
        // 最終地点で停止した拠点にも同じ追跡見積もりを使い、ゼロ除算と残時間0での拒否を避ける。
        if (baseSpeed > 0)
            duration = (std::min)(ApproachSeconds, (endX - base.Center().x) / baseSpeed);
        for (float time = 0; time <= duration; time += step)
        {
            const math::Vector2f nearest{std::clamp(position.x, base.Left(), base.Right()),
                std::clamp(position.y, base.Top(), base.Bottom())};
            if (position.Distance(nearest) <= enemy.Radius) return true;
            const auto delta = base.Center() - position;
            position += delta.Norm() * (std::min)(delta.Length(), enemy.Speed * step);
            base.pos.x += baseSpeed * step;
        }
        return false;
    }
}
