export module Component.Animator;

import <string>;
import <memory>;
import <unordered_map>;

import Component;
import Asset.AnimationDef;
import Object.GameObject;

using namespace asset;

/// <summary>
/// コンポーネント関連
/// </summary>
export namespace component
{
    /// <summary>
    /// アニメーションを操作するクラス
    /// </summary>
    export class Animator final : public ComponentBase
    {
    public:
        /// <summary>
        /// コンストラクタ
        /// </summary>
        Animator() = default;

        /// <summary>
        /// コンストラクタ
        /// </summary>
        /// <param name="owner">所有者</param>
        Animator(object::GameObject* owner);

        /// <summary>
        /// デストラクタ
        /// </summary>
        ~Animator();

        /// <summary>
        /// アニメーション追加
        /// </summary>
        /// <param name="animName"></param>
        void AddAnim(const std::string& animName);

        /// <summary>
        /// 再生
        /// </summary>
        /// <param name="animName">再生するアニメーション</param>
        void PlayAnim(const std::string& animName);

        /// <summary>
        /// アニメーション画像を反転
        /// </summary>
        /// <param name="animName">対象のアニメーション</param>
        void TurnAnimGraph(const std::string& animName);

        /// <summary>
        /// 一時停止
        /// </summary>
        /// <param name="animName">一時停止するアニメーション</param>
        void PauseAnim(const std::string& animName);

        /// <summary>
        /// 停止
        /// </summary>
        /// <param name="animName">停止するアニメーション</param>
        void StopAnim(const std::string& animName);

        /// <summary>
        /// 不可視化
        /// </summary>
        /// <param name="animName">不可視化するアニメーション</param>
        void EnableAnim(const std::string& animName)
        {
            auto& playState = m_states.at(animName);
            playState.enable = true;
        }

        /// <summary>
        /// アニメーション切り替え
        /// </summary>
        /// <param name="issueName">再生対象のアニメーション</param>
        /// <param name="targetName">停止して非表示にするアニメーション。</param>
        /// <param name="preservePhase">ループ同士で周期内の比率を引き継ぐ。枚数が異なってもよい。</param>
        void SwitchAnim(const std::string& issueName, const std::string& targetName, bool preservePhase = false);

        /// <summary>
        /// 更新処理
        /// </summary>
        /// <param name="deltaTime">デルタタイム</param>
        void Update(const float& deltaTime) override;

        /// <summary>
        /// 描画処理
        /// </summary>
        void Draw() override;

        /// <summary>反転状態を直接指定する。再生位置は変えない。</summary>
        /// <param name="animName">登録済みのアニメーション名。</param>
        /// <param name="reverseX">水平反転する場合true。</param>
        void SetFlipX(const std::string& animName, bool reverseX);
        /// <summary>現在の水平反転状態を返す。</summary>
        /// <param name="animName">登録済みのアニメーション名。</param>
        /// <returns>水平反転中ならtrue。</returns>
        bool IsFlipped(const std::string& animName) const { return m_states.at(animName).turnFrag; }
        /// <summary>描画対象のフレーム番号を返す。</summary>
        /// <param name="animName">登録済みのアニメーション名。</param>
        /// <returns>再生・一時停止中の0始まり番号。停止・非表示なら-1。</returns>
        int FrameIndex(const std::string& animName) const;
        /// <summary>再生中の画像を中心基準・Pointで描画する。時計は進めない。</summary>
        /// <param name="center">画面上のキャンバス中心。</param>
        /// <param name="scale">入力境界で検証済みの正の表示倍率。</param>
        void DrawAt(math::Vector2f center, float scale);


    private:
        /// <summary>
        /// アニメーションの再生情報
        /// </summary>
        struct AnimPlayState
        {
            double nowFrame = 0; // フレーム単位の端数。ループでも持ち越す。
            AnimState animState = AnimState::STOP;
            bool isReverce = false;
            bool turnFrag = false;
            bool enable = false;
        };

        std::unordered_map<std::string, AnimPlayState> m_states; // 再生情報郡
    };
}
