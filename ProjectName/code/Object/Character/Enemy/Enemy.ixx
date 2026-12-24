export module Object.Enemy;

import Object.GameObject;
import Object.MovingBase;
import Object.EnemyConfig;
import Asset.EnemyIdle;
import Component.Animator;
import <optional>;

/// <summary>
/// オブジェクト関連
/// </summary>
export namespace object
{

    /// <summary>
    /// 敵の役割
    /// </summary>
    export class Enemy final :public GameObject
    {
    public:
        /// <summary>試作用追跡敵を初期状態で構築する。</summary>
        /// <param name="center">円中心のワールド初期座標（u）。</param>
        /// <param name="config">EnemyConfig::FromJsonで検証した敵設定。</param>
        Enemy(math::Vector2f center, const combat::EnemyConfig& config);

        /// <summary>キャラバンへの弱参照を取得する。</summary>
        /// <param name="referenceObj">タグに一致するオブジェクト一覧の取得関数。</param>
        void GetReferenceObject(std::function<std::vector<std::shared_ptr<GameObject>>(uint32_t)> referenceObj) override;

        /// <summary>
        /// デストラクタ
        /// </summary>
        ~Enemy();

        /// <summary>出現時にボスのMoveと初期方向を設定する。以後は実変位で更新する。</summary>
        /// <param name="clip">左向きの登録済みシート。</param>
        /// <param name="towardBase">出現位置から拠点へのベクトル。</param>
        void SetBossMove(const enemyIdle::MotionClip& clip, math::Vector2f towardBase);

        /// <summary>
        /// 初期化処理
        /// </summary>
        void Init() override;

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

        /// <summary>
        /// 自身のタグ
        /// </summary>
        /// <returns>敵</returns>
        ObjectTag MyObjectTag() const override
        {
            return ObjectTag::ENEMY;
        }

        /// <summary>生存・有効Colliderを持つ試作敵か確認する。</summary>
        /// <returns>自動攻撃の対象にできる場合true。</returns>
        bool CanBeAttacked() const;
        /// <summary>即時命中によるダメージを適用し、HP0なら衝突判定を無効化する。</summary>
        /// <param name="damage">正の有限ダメージ。</param>
        /// <returns>有効な対象へダメージを適用した場合true。</returns>
        bool TakeDamage(float damage);
        /// <summary>敵円の中心座標を返す。</summary>
        /// <returns>ワールド中心(u)。</returns>
        math::Vector2f Center() const { return m_pos; }
        /// <summary>同距離時の順序に使う世代付きCollider由来の個体IDを返す。</summary>
        /// <returns>初期化後から破棄まで変わらないID。初期化前は使用しない。</returns>
        uint64_t TargetId() const { return (uint64_t(id.index) << 16) | id.generation; }
        /// <summary>検証用の残HPを返す。</summary>
        /// <returns>残HP。</returns>
        float Health() const { return m_health; }
        /// <summary>追加個体の安全な生成位置選定に使う当たり判定半径を返す。</summary>
        /// <returns>ワールド単位の円半径。</returns>
        float Radius() const { return m_config.Radius; }
        /// @brief 停止時にも保持する表示方向を取得する。
        /// @return 現在の表示方向。ボスは左右のみ。
        enemyIdle::Direction Facing() const { return m_facing; }
        /// @brief 描画するモーションのコマ番号を取得する。
        /// @return 定義内の0始まり番号。ボス停止時は0、静止画像の場合は-1。
        int MotionFrame() const
        {
            if (m_motionKey.empty()) return -1; // 初期状態・停止・移動素材のない敵種は走行しない。
            return m_animator->FrameIndex(m_motionKey);
        }
        /// @brief 現在の原本キーを返す。反転方向は同じ原本を共有する。
        /// @return 静止画像のときは空文字。ボスは停止時も同じキーを使う。
        const std::string& MotionKey() const { return m_motionKey; }
    private:
        // 衝突後更新と画面外カリングに合わせて直接所有する。ComponentManagerへ二重登録しない。
        const enemyIdle::MotionClips* m_motionClips = nullptr; // 静的な不変定義への非所有参照。未登録ならnull。
        std::optional<component::Animator> m_animator; // 移動モーション定義がある場合のみ生成。個体再構築時に初期化。
        std::string m_motionKey; // 現在再生中の原本。時計と反転はAnimatorが所有する。
        bool m_motionCharging = false; // 最後に表示した動作。AI状態ではなく位相引継ぎの比較用。
        enemyIdle::Direction m_facing = enemyIdle::Direction::E; // プール再構築時も右向きで開始。
        combat::EnemyConfig m_config; // 読込境界で検証した不変能力・外見。現在HPは別管理。
        double m_moveTime{}; // 追跡中のゲーム秒。新しいプール個体は0から開始する。
        /// <summary>拠点接触イベントから敵固有の間隔で被害を与える。1更新内の重複通知は無視する。</summary>
        void OnBaseContact();
        bool m_touching{}; // この更新で接触通知を受けたか。
        double m_contactRemaining{}; // 秒。初回は即時、離脱しても残り時間は維持。
        bool m_wasTouching{}; // 再接触時に非接触時間の端数を次の攻撃へ繰り越さない。
        std::weak_ptr<MovingBase> m_base; // 所有しない。対象破棄後は追跡を停止する。
        bool m_colliderCreated = false; // Init前や失敗時に、未取得IDで他個体を破棄しない。
        col2d::ColliderID id;   // コライダーID
        float m_health;        // 体力
    };

    // 距離、同距離ではTargetIdの順で最大limit体に命中させる。待ち時間は一斉攻撃で1回だけ更新。
    std::vector<std::shared_ptr<Enemy>> AttackNearest(const std::vector<std::shared_ptr<GameObject>>& candidates,
        math::Vector2f origin, float range, float damage, float interval, double& remaining, int limit);
}
