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
        /// <summary>成長の再適用を予約し、経路補正後の基礎射程を選択画面へ渡す。</summary>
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
        // 初期設定から区間ごとに生成。経路倍率、成長、ブーストは適用しない。
        combat::PlayerAttackConfig m_interceptor{};
        double m_interceptRemaining{};
        static constexpr float BeamDuration = 0.14f; // 迎撃の表示秒数
        float m_beamTime{};
        math::Vector2f m_impact{};
        /// <summary>迎撃と表示時間を進める。敵の更新より前に呼ぶ。</summary>
        /// <returns>迎撃で撃破した場合のみ、報酬用のワールド座標。</returns>
        std::optional<math::Vector2f> UpdateInterceptor();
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
