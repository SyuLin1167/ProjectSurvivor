export module Scene.Play;
import Scene.SceneBase;
import UI.PlayHud;
import Scene.StageConfig;
import Quest.QuestCatalog;
import MyLib.Math.Vector2;
import Asset.Graph;
import Scene.StageState;
import Object.MovingBase;
import Object.Player;
import Object.ObjectManager;
import Object.PlayerAttackConfig;
import Object.CombatDrops;
import Object.ExperienceDrops;
import Progression.ProgressionState;
import Expedition.ExpeditionState;
import Object.EnemySpawner;
import Object.BossEncounter;
import <optional>;

/// <summary>
/// シーン関連
/// </summary>
export namespace scene
{
    /// <summary>
    /// プレイシーンを担当
    /// </summary>
    export class Play final :public SceneBase
    {
    public:
        /// <summary>
        /// コンストラクタ
        /// </summary>
        /// @param id 出発前に選んだ依頼。
        explicit Play(std::string id);
        /// <summary>中継から渡された遠征値で、新しい区間オブジェクトを構築する。</summary>
        /// <param name="state">区間番号が更新済みの成長・HP。</param>
        explicit Play(expedition::ExpeditionState state);

        /// <summary>
        /// 初期化処理
        /// </summary>
        void Init() override;

        /// <summary>
        /// 事前判定、ゲーム更新、終了判定、継続時の回収・生成の順に処理する。
        /// </summary>
        /// <returns>フレーム末尾の遷移要求。待機を含む遷移なしの場合はmonostate。</returns>
        SceneCmd Update() override;

        /// <summary>
        /// ワールド、迎撃、ドロップ、HUD、探索表示の描画順を制御する。
        /// </summary>
        void Draw() override;

        /// <summary>StartとRetry共通の読み込み経路で、新しいPlayへの遷移を要求する。</summary>
        /// <param name="hold">読み込み中の表示を保持する元シーン。</param>
        /// <returns>LoadingSceneへ置き換えるコマンド。</returns>
        /// @param id 新規試行に引き継ぐ依頼。
        static SceneCmd Start(std::shared_ptr<SceneBase> hold, std::string id);
        /// <summary>成長やHPを再初期化せず、次区間を共通LoadingScene経由で生成する。</summary>
        /// <param name="hold">読込中に表示する中継地点。</param>
        /// <param name="state">開始する区間の遠征値。</param>
        /// <returns>LoadingSceneへの置換。</returns>
        static SceneCmd Continue(std::shared_ptr<SceneBase> hold, expedition::ExpeditionState state);
        /// <summary>現在HPを反映した遠征スナップショットを作る。オブジェクト参照を渡さない。</summary>
        /// <returns>区間遷移先が所有できる値。</returns>
        expedition::ExpeditionState Snapshot() const;

    private:
        /// @brief 同じ試行の設定で必須オブジェクトを登録する。
        /// @param world 検証済みのステージ設定。
        /// @param state 今回の遠征値。
        Play(const stage::StageConfig& world, expedition::ExpeditionState state);
        /// <summary>成長の再適用を予約し、基礎射程と経路倍率を別々に選択画面へ渡す。</summary>
        /// <returns>呼び出し側が即時に返すか、生成後まで保留する選択画面の追加要求。</returns>
        CmdPush RequestLevelUp();
        /// <summary>オブジェクト更新後に終了を確定し、最終成功時のみ攻略記録を更新する。</summary>
        /// <returns>終了時はシーン置換要求。後続の回収・生成へ進む場合だけnullopt。</returns>
        std::optional<CmdReplace> CheckStageEnd();
        /// <summary>選択済みの成長倍率をPlayerと磁石へ反映する。初期化後と選択後に呼ぶ。</summary>
        void ApplyGrowth();
        expedition::ExpeditionState m_expedition;
        bool m_growthDirty = false; // 選択後の再開でだけ既存能力を更新する。
        ui::PlayHud m_hud;
        StageState m_stage;
        object::EnemySpawner m_spawner;
        std::optional<object::BossEncounter> m_boss; // 最終区間だけ存在。遠征値や保存へ持ち越さない。
        /// <summary>区間内の車体迎撃を管理する。敵参照は攻撃中だけ借用する。</summary>
        class Interceptor
        {
        public:
            /// <summary>経路・成長・ブースト適用前の基礎値から迎撃性能を決める。</summary>
            /// <param name="initial">プレイヤーの初期攻撃設定。</param>
            void Configure(const combat::PlayerAttackConfig& initial);
            /// <summary>敵の更新前に表示と攻撃の残り時間を進め、最寄りの一体を攻撃する。</summary>
            /// <param name="dt">このフレームの経過秒数。</param>
            /// <param name="objects">対象の検索に使う区間の管理器。</param>
            /// <param name="base">発射元の車体。</param>
            /// <returns>撃破時だけ報酬生成用のワールド座標。</returns>
            std::optional<math::Vector2f> Update(float dt, object::ObjectManager& objects, const object::MovingBase& base);
            /// <summary>描画に必要な命中位置と発射からの経過秒数。</summary>
            struct Beam { math::Vector2f impact; float elapsed; };
            /// <summary>描画用に表示中の迎撃情報をコピーする。</summary>
            /// <returns>表示終了後と初回命中前はnullopt。</returns>
            std::optional<Beam> VisibleBeam() const;
        private:
            combat::PlayerAttackConfig m_attack{};
            double m_remaining{}; // 次の攻撃までの秒数。Updateで減算しAttackNearestが再設定する。
            static constexpr float BeamDuration = 0.14f;
            float m_beamTime{}; // 表示残り秒数。Updateが減算し命中時に再設定する。
            math::Vector2f m_impact{};
        };
        Interceptor m_interceptor;
        /// <summary>既存分を回収し、今回の撃破報酬を生成してから回収済み経験値を反映する。</summary>
        /// <param name="intercepted">迎撃で撃破した敵の位置。撃破なしならnullopt。</param>
        void UpdateRewards(std::optional<math::Vector2f> intercepted);
        /// <summary>通常生成と最終終点でのボス遭遇を切り替える。</summary>
        /// <returns>ボス生成失敗で予約遷移を破棄して待機する場合だけtrue。</returns>
        bool UpdateSpawnsAndCheckFailure();
        /// <summary>迎撃の表示期間中だけ両端を画面座標に変換する。</summary>
        void DrawInterceptor() const;
        /// <summary>当該フレームの車体表示矩形とHUD値を描画用に設定する。</summary>
        void PrepareHud();
        /// <summary>遭遇状態に応じてボスHPまたは復帰案内を表示する。</summary>
        void DrawBossStatus() const;
        /// <summary>成長と現在区間の表示値を画面下部の描画に渡す。</summary>
        void DrawExpeditionStatus() const;
        // Playerと拠点はPlayの終了までObjectManagerに登録され、途中除去されない。
        object::Player* m_player;
        object::MovingBase* m_base;
        std::optional<object::CombatDrops> m_drops;
        object::ExperienceDrops m_experience; // 試行専用。敵やColliderの寿命から独立。
        bool m_showNearestEnemy;
        bool m_useCaravanArt; // HUDも車体と同じ描画範囲を使う。
    };
}
