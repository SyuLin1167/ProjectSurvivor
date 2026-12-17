export module Asset.EnemyIdle;
import MyLib.Math.Vector2;
import Object.EnemyConfig;
import <array>;
import <map>;
import <vector>;
import <stdexcept>;
import <string>;
import <cmath>;
import Asset.AnimationDef;

export namespace enemyIdle
{
    /// @brief 画面座標（下が正）の時計回りの向き。
    enum class Direction { N, NE, E, SE, S, SW, W, NW };

    /// @brief 敵種ごとの素材名・方向数・反転方針。非対称素材はmirrorLeftをfalseにできる。
    struct Definition
    {
        const char* prefix; // PNGのIdleより前の名前。
        bool eightDirections; // trueは8方向、falseは4方向。
        bool mirrorLeft; // 左向きの個別PNGを使わず右向きを反転するか。
    };
    inline constexpr std::array<Definition, 4> definitions{{
        {"AshEnemyBasic", true, true}, {"EnemyRunner", true, true},
        {"EnemyHeavy", false, true}, {"EnemyCharger", false, true}
    }};
    inline constexpr std::array<const char*, 8> directionNames{"N", "NE", "E", "SE", "S", "SW", "W", "NW"};

    /// @brief 通常4種の外見から素材定義を取得する。Classic/Bossは専用描画を使う。
    /// @param look NormalからChargerまでの外見。
    /// @return アプリ全体で不変の素材定義。
    inline const Definition& GetDefinition(combat::EnemyConfig::Look look)
    {
        return definitions.at(static_cast<int>(look) - static_cast<int>(combat::EnemyConfig::Look::Normal));
    }

    /// @brief 実移動を等角度の方向へ量子化する。停止中は前回の向きを保つ。
    /// @param delta 衝突解決後の変位（u）。
    /// @param previous 前回の向き。
    /// @param eightDirections 8方向を使うか。falseは4方向。
    /// @return 表示する向き。境界は8方向では斜め、4方向では縦を優先。
    inline Direction Quantize(math::Vector2f delta, Direction previous, bool eightDirections)
    {
        const float x = std::abs(delta.x), y = std::abs(delta.y);
        // 衝突解決時の微小な位置誤差で、静止個体の向きを変えない。
        if (x <= 0.0001f && y <= 0.0001f) return previous;
        const float threshold = eightDirections ? 0.41421356237f : 1.0f; // tan(22.5度) / tan(45度)
        if (y < x * threshold)
        {
            if (delta.x > 0) return Direction::E;
            return Direction::W;
        }
        if (!eightDirections || x < y * threshold)
        {
            if (delta.y > 0) return Direction::S;
            return Direction::N;
        }
        if (delta.x > 0)
        {
            if (delta.y > 0) return Direction::SE;
            return Direction::NE;
        }
        if (delta.y > 0) return Direction::SW;
        return Direction::NW;
    }

    /// @brief 選択する原本と、描画時だけ適用する反転指定。
    struct Frame
    {
        Direction source; // 読み込むPNGの方向。
        bool reverseX; // 水平反転。縦位置は変えない。
    };
    /// @brief 左向きの表示を右向き原本へ対応付ける。
    /// @param direction 量子化済みの表示方向。
    /// @param mirrorLeft 反転利用。falseなら同方向の個別PNGを使う。
    /// @return 原本方向と水平反転指定。
    inline Frame SelectFrame(Direction direction, bool mirrorLeft)
    {
        if (mirrorLeft)
        {
            if (direction == Direction::NW) return {Direction::NE, true};
            if (direction == Direction::W) return {Direction::E, true};
            if (direction == Direction::SW) return {Direction::SE, true};
        }
        return {direction, false};
    }

    /// @brief 既存Graphの登録キーとPNG名に共通の名前を作る。
    /// @param definition 敵種の素材定義。
    /// @param direction 原本の方向。
    /// @return 拡張子を含まない素材名。
    inline std::string Name(const Definition& definition, Direction direction)
    {
        return std::string(definition.prefix) + "_Idle_" + directionNames.at(static_cast<int>(direction));
    }
    /// <summary>方向別移動モーション定義。枚数と周期は素材側で管理し、Enemyの時計へ持ち込まない。</summary>
    struct MotionClip
    {
        Direction direction; // 反転前の原本方向。
        const char* key; // 分割シートとAnimationの共通キー。
        int frameCount; // 横一列のコマ数。
        float loopSeconds; // 1周のゲーム秒。
        std::vector<int> frameTicks{}; // 任意のコマ時間比。空なら均等。時計はAnimatorが管理。
        bool charging = false; // 既存AIの加速中に選ぶ素材。通常移動はfalse。
    };
    inline const std::array<MotionClip, 5> motionClips{{
        {Direction::N, "AshEnemyBasic_Run_N", 8, 0.48f},
        {Direction::NE, "AshEnemyBasic_Run_NE", 8, 0.48f},
        {Direction::E, "AshEnemyBasic_Run_E", 8, 0.48f},
        {Direction::SE, "AshEnemyBasic_Run_SE", 8, 0.48f},
        {Direction::S, "AshEnemyBasic_Run_S", 8, 0.48f}
    }};
    inline constexpr int motionFrameSize = 48; // 原本の1コマ。32px Idleと表示領域を揃える。
    // 採用ZIPの周期を維持する。N/Sだけ0.48秒で、他の3方向は0.40秒。
    inline const std::array<MotionClip, 5> runnerMotionClips{{
        {Direction::N, "EnemyRunner_Run_N", 8, 0.48f},
        {Direction::NE, "EnemyRunner_Run_NE", 8, 0.40f},
        {Direction::E, "EnemyRunner_Run_E", 8, 0.40f},
        {Direction::SE, "EnemyRunner_Run_SE", 8, 0.40f},
        {Direction::S, "EnemyRunner_Run_S", 8, 0.48f}
    }};
    using MotionClips = std::vector<MotionClip>; // 48px・中心原点。原本方向数は素材に合わせる。
    // 対応敵種の唯一の登録表。方向定義とこの登録だけで読込・再生へ反映する。
    inline const std::map<combat::EnemyConfig::Look, MotionClips> motionDefinitions{
        {combat::EnemyConfig::Look::Normal, {motionClips.begin(), motionClips.end()}},
        {combat::EnemyConfig::Look::Runner, {runnerMotionClips.begin(), runnerMotionClips.end()}},
        {combat::EnemyConfig::Look::Heavy, {
            {Direction::N, "EnemyHeavy_Walk_N", 8, 0.8f, {6,5,4,5,6,5,4,5}},
            {Direction::E, "EnemyHeavy_Walk_E", 8, 0.8f, {6,5,4,5,6,5,4,5}},
            {Direction::S, "EnemyHeavy_Walk_S", 8, 0.8f, {6,5,4,5,6,5,4,5}}
        }},
        {combat::EnemyConfig::Look::Charger, {
            {Direction::N, "EnemyCharger_Move_N", 8, 0.96f},
            {Direction::E, "EnemyCharger_Move_E", 8, 0.96f},
            {Direction::S, "EnemyCharger_Move_S", 8, 0.96f},
            {Direction::N, "EnemyCharger_Charge_N", 8, 0.40f, {}, true},
            {Direction::E, "EnemyCharger_Charge_E", 8, 0.40f, {}, true},
            {Direction::S, "EnemyCharger_Charge_S", 8, 0.40f, {}, true}
        }}
    };
    /// <summary>移動モーションの有無を初期化時に調べる。他種の素材で代替しない。</summary>
    /// <param name="look">敵の外見。Idle専用・専用描画の外見も指定可能。</param>
    /// <returns>静的な不変定義への参照。未登録ならnullptr。</returns>
    inline const MotionClips* FindMotionClips(combat::EnemyConfig::Look look)
    {
        const auto found = motionDefinitions.find(look);
        if (found == motionDefinitions.end()) return nullptr;
        return &found->second;
    }
    /// <summary>登録済みの移動モーション定義を取得する。未登録は標準atが拒否する。</summary>
    /// <param name="look">移動モーション定義に登録済みの外見。</param>
    /// <returns>アプリ全体で共有する方向別の不変定義。</returns>
    inline const MotionClips& MotionClipsFor(combat::EnemyConfig::Look look)
    {
        return motionDefinitions.at(look);
    }
    /// <summary>原本方向から移動モーションを取得する。3原本と5原本を同じ経路で扱う。</summary>
    /// <param name="source">反転解決済みの原本方向。</param>
    /// <param name="clips">初期化時に取得した不変の方向定義。</param>
    /// <param name="charging">既存AIが示す加速状態。省略時は通常移動。</param>
    /// <returns>該当方向の定義。未定義の方向は設定誤りとして拒否する。</returns>
    inline const MotionClip& MotionFor(Direction source, const MotionClips& clips, bool charging = false)
    {
        for (const auto& clip : clips)
            if (clip.direction == source && clip.charging == charging) return clip;
        throw std::out_of_range("Motion direction is not defined");
    }
    /// <summary>反転済み方向から対応する移動素材を取得する。</summary>
    /// <param name="source">SelectFrameで解決したN/NE/E/SE/S。</param>
    /// <param name="look">移動モーション定義に登録済みの外見。省略時は従来のA1。</param>
    /// <param name="charging">既存AIの加速状態。省略時は通常移動。</param>
    /// <returns>寿命がアプリ全体に及ぶ不変定義。</returns>
    inline const MotionClip& MotionFor(Direction source, combat::EnemyConfig::Look look = combat::EnemyConfig::Look::Normal, bool charging = false)
    {
        return MotionFor(source, MotionClipsFor(look), charging);
    }
    /// <summary>方向別の枚数と周期から既存Animationの再生定義を作る。</summary>
    /// <param name="clip">原本の方向別定義。</param>
    /// <param name="frameSize">正方形の1コマの辺長（px）。</param>
    /// <returns>0始まり・終了番号排他的のループ定義。</returns>
    inline asset::AnimationDef MotionDefinition(const MotionClip& clip, int frameSize = motionFrameSize)
    {
        asset::AnimationDef definition{};
        definition.name = clip.key;
        definition.type = asset::AnimType::LOOP;
        definition.startFrame = 0;
        definition.endFrame = static_cast<float>(clip.frameCount);
        // 不均等な保持時間は等時間tickから原本番号への対応表にする。画像は複製しない。
        for (int frame = 0; frame < static_cast<int>(clip.frameTicks.size()); ++frame)
            definition.frameSequence.insert(definition.frameSequence.end(), clip.frameTicks.at(frame), frame);
        if (!definition.frameSequence.empty())
            definition.endFrame = static_cast<float>(definition.frameSequence.size());
        definition.animationSpeed = definition.endFrame / clip.loopSeconds;
        definition.size = {float(frameSize), float(frameSize)};
        return definition;
    }
    /// <summary>48px原本をIdleと同じ表示領域へ換算する。中心と足元アンカーも一致する。</summary>
    /// <param name="idleScale">32px Idleに対する設定倍率。</param>
    /// <returns>移動モーション原本へ適用する倍率。既定1.5なら1倍。</returns>
    inline float MotionScale(float idleScale) { return idleScale * 32.0f / motionFrameSize; }
    // 依頼IDから表示だけを決める。能力・接触判定は共通のBossConfigを使う。
    inline const std::map<std::string, MotionClip> bossMoves{
        {"pilgrim", {Direction::W, "PilgrimGiant_Move_W", 10, 0.50f}},
        {"cargo", {Direction::W, "FallenBeast_Move_W", 10, 0.40f}}
    };
    inline constexpr int bossSize = 96; // 原本1コマの辺長（px）。

    /// <summary>第5区間に必要な左向きシートだけを既存Animationへ登録する。</summary>
    /// <param name="clip">依頼に対応する採用済みMove。</param>
    void LoadBoss(const MotionClip& clip);

    /// <summary>縦移動に近いときは微小な横ずれによる左右の点滅を防ぐ。</summary>
    /// <param name="delta">衝突解決後の変位（u）。</param>
    /// <param name="previous">直前の左右方向。</param>
    /// <returns>原本のWまたは反転したE。</returns>
    inline Direction BossFacing(math::Vector2f delta, Direction previous)
    {
        if (std::abs(delta.x) <= std::abs(delta.y) * 0.1f + 0.0001f) return previous;
        if (delta.x > 0) return Direction::E;
        return Direction::W;
    }

    /// @brief Play生成時に必要な原本だけを非同期読込する。所有・失敗報告は既存基盤に委ねる。
    void Load();
    /// @brief 32px原本を中心基準でPoint描画する。描画モードは呼び出し前へ戻す。
    /// @param config 通常4種の外見と入力境界で検証済みの表示倍率。
    /// @param direction 量子化済みの方向。
    /// @param center 画面上のCollider中心。キャンバス中心を一致させる。
    void Draw(const combat::EnemyConfig& config, Direction direction, math::Vector2f center);
}
