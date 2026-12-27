export module Object.Player;

import Scene.StageConfig;
import Component.MoveWithKey;
import Component.Animator;
import Asset.PlayerGuard;
import <string>;
import Progression.ProgressionState;
import Object.PlayerAttackConfig;

import <future>;
import <optional>;
import <utility>;

import Object.GameObject;
import Component.CombatEffect;
import Object.PlayerData;

/// <summary>
/// オブジェクト関連
/// </summary>
export namespace object
{
    /// <summary>
    /// プレイヤーの役割
    /// </summary>
    export class Player final :public GameObject
    {
    public:
        /// @brief 検証済み設定を保持し、プレイヤーの初期矩形と移動速度を設定する。
        /// @param config この試行のステージ設定。
        /// @param attack 通常攻撃の設定。
        Player(const stage::StageConfig& config, const combat::PlayerAttackConfig& attack);

        /// <summary>
        /// デストラクタ
        /// </summary>
        ~Player();

        /// <summary>
        /// 初期化処理
        /// </summary>
        void Init() override;
        /// <summary>攻撃時に現存する敵を取得する関数を保持する。</summary>
        /// <param name="referenceObj">所有するObjectManagerの取得関数。シーン内だけで使用する。</param>
        void GetReferenceObject(std::function<std::vector<std::shared_ptr<GameObject>>(uint32_t)> referenceObj) override;

        /// <summary>
        /// 更新処理
        /// </summary>
        void Update() override;

        /// <summary>
        /// 後更新処理
        /// </summary>
        void LateUpdate() override;

        /// <summary>
        /// 描画処理
        /// </summary>
        void Draw() override;

        /// <summary>LateUpdate後の中心座標を表示用に返す。移動座標は変更しない。</summary>
        /// <returns>プレイヤー矩形のワールド中心座標（u）。</returns>
        math::Vector2f Center() const { return m_pos + pData.size.Half(); }

        /// <summary>
        /// 自身のタグ
        /// </summary>
        /// <returns>プレイヤー</returns>
        ObjectTag MyObjectTag() const override
        {
            return ObjectTag::PLAYER;
        }

        /// <summary>この更新で撃破した位置を一度だけ渡す。</summary>
        /// <returns>撃破がなければ空。</returns>
        auto TakeKillPositions() { return std::exchange(m_killPositions, {}); }
        /// <summary>強化時間を更新する。倍率は加算しない。</summary>
        void BoostAttack() { m_boostSeconds = 10.0; }
        /// <summary>強化中のHUDに使用する。</summary>
        /// <returns>ゲーム時間での残り秒。</returns>
        double BoostSeconds() const { return m_boostSeconds; }

        /// <summary>試行内強化から能力を基礎値に対して再計算する。累乗適用しない。</summary>
        /// <param name="growth">Playの強化回数。Init後のみ呼ぶ。</param>
        /// <param name="routeMultiplier">検証済みの区間攻撃倍率。通常区間は1。</param>
        /// <param name="rangeMultiplier">成長適用後の区間射程倍率。</param>
        void ApplyProgression(const progression::ProgressionState& growth, float routeMultiplier = 1, float rangeMultiplier = 1);
        /// <summary>基礎値×成長×ルート×アイテムの順に反映した攻撃力。</summary>
        /// <returns>現在のダメージ。</returns>
        float AttackDamage() const;
        /// <summary>成長後の攻撃間隔。</summary>
        /// <returns>ゲーム秒。</returns>
        float AttackInterval() const { return m_attack.Interval; }
        /// <summary>強化選択の射程プレビューに使う基礎値（u）。</summary>
        float BaseRange() const { return m_baseAttack.Range; }

        /// <summary>停止中も保持する表示方向。</summary>
        /// <returns>採用原本に対応する8方向。</returns>
        playerGuard::Direction Facing() const { return m_facing; }
        /// <summary>現在のWalk表示フレーム。時計はAnimatorが所有する。</summary>
        /// <returns>0始まりの原本番号。Idle中は-1。</returns>
        int MotionFrame() const
        {
            if (m_motionKey.empty()) return -1;
            return m_animator.FrameIndex(m_motionKey);
        }

        /// <summary>探索判定用のプレイヤー寸法を取得する。</summary>
        /// <returns>幅と高さ（u）。</returns>
        math::Vector2f Size() const { return pData.size; }
        /// <summary>移動コンポーネントに設定した速度を取得する。</summary>
        /// <returns>各軸の速度（u/秒）。</returns>
        math::Vector2f MoveSpeed() const { return pData.moveSpeed; }
        col2d::ColliderID id;   // コライダーの識別子
    private:
        PlayerData pData; // 初期化後はApplyProgressionだけが移動速度を変更し、MoveWithKeyと同期する。
        /// <summary>一度の攻撃で、強化段階に応じた数の異なる敵へダメージを与える。</summary>
        void UpdateAutoAttack();
        /// <summary>実変位から表示を選び、既存Animatorを一度更新する。Alpha表示でのみ呼ぶ。</summary>
        /// <param name="delta">衝突解決後の変位(u)。</param>
        void UpdateAppearance(math::Vector2f delta);
        // 自動Component更新・描画へ登録せず、衝突後に一度だけ更新して描画を排他選択する。
        component::Animator m_animator;
        playerGuard::Direction m_facing = playerGuard::Direction::E; // 新規Playは右向きIdle。
        std::string m_motionKey; // 現在のWalk。空ならIdle。独自時計は持たない。
        combat::PlayerAttackConfig m_attack{};
        combat::PlayerAttackConfig m_baseAttack{};
        component::MoveWithKey* m_move = nullptr; // Initで生成し、ComponentManagerがPlay中保持。
        std::vector<math::Vector2f> m_killPositions;
        int m_targetCount = 1;
        double m_boostSeconds{};
        double m_attackRemaining{}; // 秒。初回と対象なしでは即時発動可能。
        std::function<std::vector<std::shared_ptr<GameObject>>(uint32_t)> m_referenceObjects;
        struct Impact
        {
            std::weak_ptr<GameObject> target; // 敵が消えても撃破位置で演出だけを続ける。
            math::Vector2f center;
            component::CombatEffect effect;
        };
        std::vector<Impact> m_impacts;
        stage::StageConfig m_stageConfig{}; // JSONから読み込んだ試作設定
        math::Vector2f m_cameraCenter{};
    };
}
