export module Object.MovingBase;
import Object.GameObject;
import Expedition.MagicShield;
import Expedition.CaravanUpgradeConfig;
import Component.CombatEffect;
import Component.Animator;
import Asset.ArcaneCaravan;
import Scene.StageConfig;
import Expedition.ExpeditionMap;
import MyLib.Shape.Rect;

export namespace object
{
    /// <summary>区間をまたげる車体の実績値。運搬中の素材と残り防御回数は含めない。</summary>
    struct CaravanCarry
    {
        float health = 100;
        float maxHealth = 100;
        int materials{}; // 納品済みの残高のみ。
    };

    /// <summary>車体生成時の入力。既定は単区間試験用で、遠征では現在ノードから毎回作る。</summary>
    struct CaravanStart
    {
        CaravanCarry carry{};
        int shields{}; // 今回だけの予約防御回数。
        int magicLevel{};
        expedition::MagicRules magic{}; // 未取得の単区間試験では防御を使わない。
        float driveMultiplier = 1.0f;
        int section{}; // 遠征は1始まり。単区間試験のみ0。
        bool finalSection = true;
        expedition::SiteBonus bonus{};
    };

    /// <summary>プレイヤーを待たずに直進する試作拠点。勝敗判定はPlayが担当する。</summary>
    class MovingBase final : public GameObject
    {
    public:
        /// <summary>試行の初期HPで拠点と探索地点を生成する。</summary>
        /// <param name="config">検証済みのステージ設定。</param>
        /// <param name="start">区間境界の値と今回の地点・強化条件。生成後は参照を保持しない。</param>
        explicit MovingBase(const stage::StageConfig& config, const CaravanStart& start = {});
        /// <summary>遠征へ戻す車体の実績値だけを取り出す。</summary>
        /// <returns>取得後に車体と独立して保持できる値。</returns>
        CaravanCarry CarryOver() const { return {m_health, m_maxHealth, m_materials}; }
        /// <summary>所有するコライダーを解放する。</summary>
        ~MovingBase();
        /// <summary>承認された中心座標から拠点矩形とコライダーを初期化する。</summary>
        void Init() override;
        /// <summary>時間に応じた前進量をコライダーへ渡す。</summary>
        void Update() override;
        /// <summary>衝突処理後の座標を読み戻す。</summary>
        void LateUpdate() override;
        /// <summary>可視の馬車全体を描画する。ColliderとHUDの基準座標は変更しない。</summary>
        void Draw() override;
        /// <summary>拠点の更新・参照に使用するタグを返す。</summary>
        /// <returns>拠点を識別するObjectTag::BASE。</returns>
        ObjectTag MyObjectTag() const override { return ObjectTag::BASE; }

        /// <summary>追跡対象として現在の中心位置を返す。</summary>
        /// <returns>キャラバン中心のワールド座標（u）。</returns>
        math::Vector2f Center() const { return m_pos + m_config.BaseSize.Half(); }
        /// <summary>試作の被害を下限0で適用する。ゲーム更新の停止はPlayが担当する。</summary>
        /// <param name="damage">正の有限ダメージ。</param>
        /// <returns>有効な拠点の攻撃が成立した場合（無効化を含む）true。</returns>
        bool TakeDamage(float damage);
        /// <summary>試作アイテムで生存中の拠点を最大HPまで修理する。</summary>
        /// <returns>実際の回復量。満タン・破壊済みなら0。</returns>
        float Repair();
        /// <summary>地点とプレイヤー矩形の初回接触で回収する。</summary>
        /// <param name="center">プレイヤー中心座標。</param>
        /// <param name="size">プレイヤー矩形寸法。</param>
        void CheckPickup(math::Vector2f center, math::Vector2f size);
        /// <summary>地点、帰還案内、残り防御回数を描く。</summary>
        /// <param name="hudPanel">地点マーカーが文字を覆わないようにする画面領域。</param>
        void DrawExploration(const shape::Rect& hudPanel) const;
        /// <summary>防衛の効果を検証するため残HPを返す。</summary>
        /// <returns>現在のHP。</returns>
        float Health() const { return m_health; }
        /// <summary>区間終了時に納品済みの残高だけを遠征へ戻す。</summary>
        /// <returns>使用可能な素材数。</returns>
        int Materials() const { return m_materials; }
        /// <summary>複数地点から回収した未納品の合計。残高とは分離する。</summary>
        /// <returns>未納品素材の個数。</returns>
        int Cargo() const { return m_cargo; }
        /// @brief 修理と表示が共有する上限を返す。
        /// @return 依頼補正込みの最大HP。
        float MaxHealth() const { return m_maxHealth; }
        /// <summary>開始時に読み込んだ拠点中心Xを返す。</summary>
        /// <returns>開始X（u）。</returns>
        float StartX() const { return m_config.BaseCenter.x; }
        /// <summary>候補の接近時間を見積もるために前進速度を返す。</summary>
        /// <returns>基準設定の速度（u/s）。</returns>
        float Speed() const { return m_config.BaseSpeed * m_driveMultiplier; }
        /// <summary>開始時に読み込んだ終端Xを返す。</summary>
        /// <returns>終端X（u）。</returns>
        float EndX() const { return m_config.TrialEndX; }
        /// <summary>表示領域と画面外マーカーの計算に使う寸法を返す。</summary>
        /// <returns>拠点の幅・高さ（u）。</returns>
        math::Vector2f Size() const { return m_config.BaseSize; }
        /// <summary>現在のMove表示フレームを返す。時計は既存Animatorが管理する。</summary>
        /// <returns>0始まりのフレーム番号。Idleまたは画像不要モードでは-1。</returns>
        int MotionFrame() const
        {
            if (!m_config.alphaCombat) return -1;
            return m_animator.FrameIndex(arcaneCaravan::moveKey);
        }
    private:
        // 自動Component更新/描画には登録せず、衝突後に一度だけ更新する。
        component::Animator m_animator;
        struct Site
        {
            shape::Rect area{{0, 0}, {32, 32}};
            int materials{};
            bool collected{};
        };
        // 区間ごとに作り直す。遠征へ引き渡すのは納品済みの残高だけ。
        Site m_sites[2]{};
        int m_siteCount{1};
        int m_cargo{};
        int m_deposited{};
        bool m_defenseGranted{};
        bool m_finalSection;
        int m_materials;
        int m_shields;
        expedition::MagicShield m_magic;
        const float m_driveMultiplier;
        component::CombatEffect m_hurtEffect;
        const float m_maxHealth; // この試行の修理上限。
        float m_health;
        stage::StageConfig m_config{}; // Phase 1試作設定（u / u/s）
        col2d::ColliderID m_id{};
    };
}
