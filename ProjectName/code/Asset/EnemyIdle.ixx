export module Asset.EnemyIdle;
import MyLib.Math.Vector2;
import Object.EnemyConfig;
import <array>;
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
    inline const std::string WalkKey = "AshEnemyBasic_Walk_E";
    /// <summary>採用済みv03シートの再生定義。終了番号4は含まない。</summary>
    /// <returns>32pxの4フレームを0から8fpsでループする定義。</returns>
    inline asset::AnimationDef WalkDefinition()
    {
        asset::AnimationDef definition{};
        definition.name = WalkKey;
        definition.type = asset::AnimType::LOOP;
        definition.startFrame = 0;
        definition.endFrame = 4;
        definition.animationSpeed = 8;
        definition.size = {32, 32};
        return definition;
    }
    /// @brief Play生成時に必要な原本だけを非同期読込する。所有・失敗報告は既存基盤に委ねる。
    void Load();
    /// @brief 32px原本を中心基準でPoint描画する。描画モードは呼び出し前へ戻す。
    /// @param config 通常4種の外見と入力境界で検証済みの表示倍率。
    /// @param direction 量子化済みの方向。
    /// @param center 画面上のCollider中心。キャンバス中心を一致させる。
    void Draw(const combat::EnemyConfig& config, Direction direction, math::Vector2f center);
}
