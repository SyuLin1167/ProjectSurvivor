export module Asset.AnimationDef;

import <string>;
import <vector>;
import MyLib.Math.Vector2;

/// <summary>
/// アセット関連
/// </summary>
export namespace asset
{
    /// <summary>
    /// アニメーションの種類
    /// </summary>
    export const enum class AnimType
    {
        LOOP,       // ループ再生
        ONCE,       // 一度だけ再生
        PINGPONG    // 行きと帰りで再生
    };

    /// <summary>
    /// アニメーションの状態
    /// </summary>
    export const enum class AnimState
    {
        PLAY,       // 再生中
        STOP,       // 停止中
        PAUSE,      // 一時停止中
    };

    /// <summary>
    /// アニメーション定義
    /// </summary>
    export struct AnimationDef final
    {
        AnimationDef() = default;
        ~AnimationDef() = default;

        AnimType type = AnimType::LOOP; // アニメーションの種類
        std::string name; // アニメーション名
        float startFrame = 1; // 開始フレーム
        float endFrame; //終了フレーム
        float animationSpeed; // アニメーション速度
        math::Vector2f size; // サイズ
        std::vector<int> frameSequence; // 任意の時間tick→原本番号。空なら従来の連番。
        /// <summary>再生時計の位置を描画する原本番号へ変換する。</summary>
        /// <param name="position">既存Animatorが管理する再生位置。</param>
        /// <returns>分割画像の番号。不均等なコマ時間は定義表で解決する。</returns>
        int SourceFrame(double position) const
        {
            if (frameSequence.empty()) return static_cast<int>(position);
            return frameSequence.at(static_cast<size_t>(position - startFrame));
        }
    };
}
