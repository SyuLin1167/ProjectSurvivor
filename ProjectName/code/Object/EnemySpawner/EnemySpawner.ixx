export module Object.EnemySpawner;
import MyLib.File.JsonValue;
import MyLib.File.JsonIO;
import MyLib.Math.Vector2;
import Object.EnemyConfig;
import Object.Enemy;
import <array>;
import <vector>;
import <algorithm>;
import <optional>;
import <memory>;
import Object.ObjectManager;
import Object.MovingBase;
import <cmath>;
import <stdexcept>;
import <random>;
import <cstdint>;
import <string>;

export namespace object
{
    /// <summary>旧比較と画面外生成の出現値。開始時にモードごとの範囲を検証する。</summary>
    struct EnemySpawnConfig
    {
        // ゲーム時間の秒数。初回待機と通常の出現周期を区別する。
        double interval = 4, firstDelay = 3;
        float distance = 480; // classicは固定距離、offscreenは円環内半径（u）。
        int limit = 8;
        // 比較セット選択時だけ有効。未選択時は従来のEnemyConfigと固定周期・巡回を使う。
        std::optional<float> healthOverride;
        bool stagedIntervals = false, randomDirections = false;
        uint32_t seed = 1901;
        bool stagedCount = false; // #19 v2のみ、期限20秒以降を最大2体にする。
        bool offscreen = false; // 画面外の段階生成。旧比較はfalse。
        double intervalMultiplier = 1; // 現在の経路だけの周期補正。
        bool relaxedOpening = false; // 第1区間の画面外生成だけで有効。
        /// <summary>区間別の周期倍率、複数生成開始秒、生成数、前半・中盤の生存上限。</summary>
        struct Wave
        {
            double periodScale, groupStart;
            int groupSize, openingLimit, middleLimit;
        };
        static constexpr double MinimumInterval = 1.0 / 120; // 秒。120fpsでの1フレーム。
        static constexpr double SectionSeconds = 60; // 通常区間の基準秒数。
        static constexpr int MaxPoolSize = 20; // 既存の画面外モードで許可済みの最大枠数。
        // 項目を持たない旧JSON専用。明示された配列の欠落・誤記をこの値で補わない。
        static constexpr std::array<Wave, 5> legacyWaves{{
            {1.00, 45, 2, 6,  8},
            {0.96, 44, 2, 7,  9},
            {0.92, 43, 2, 8, 10},
            {0.88, 42, 2, 9, 10},
            {0.84, 41, 2, 10, 11}
        }};
        Wave wave = legacyWaves.front();

        /// <summary>数値型を変換前に確認し、真偽値や整数の桁あふれを拒否する。</summary>
        /// <param name="data">生成設定または区間行。</param>
        /// <param name="key">個数を表す必須キー。</param>
        /// <param name="maximum">既存の個数上限。</param>
        /// <returns>1以上かつ上限以内の整数。</returns>
        static int ReadCount(const json& data, const std::string& key, int maximum)
        {
            const auto& value = file::jsonValue::Member(data, key);
            if (!value.is_number_integer() || value < 1 || value > maximum)
                throw std::runtime_error("EnemySpawnConfig: invalid integer " + key);
            return value.get<int>();
        }

        /// <summary>全区間を読み込み時に検査し、今回使う行だけを値で保持する。</summary>
        /// <param name="data">基本生成設定。</param>
        /// <param name="section">1始まりの現在区間。</param>
        /// <param name="count">マップの総区間数。</param>
        /// <returns>検証済みの当該区間設定。</returns>
        static Wave ReadWave(const json& data, int section, int count)
        {
            if (section < 1 || section > count)
                throw std::runtime_error("EnemySpawnConfig: invalid section");
            if (!data.contains("sectionWaves"))
            {
                if (size_t(count) != legacyWaves.size())
                    throw std::runtime_error("EnemySpawnConfig: sectionWaves required for this map");
                return legacyWaves[section - 1];
            }
            const auto& rows = data.at("sectionWaves");
            if (!rows.is_array() || rows.size() != size_t(count))
                throw std::runtime_error("EnemySpawnConfig: sectionWaves must match map section count");
            Wave selected{};
            for (int i = 0; i < count; ++i)
            {
                const auto& row = rows.at(i);
                // 必須5項目をすべて読むため、余分なキーと綴り違いの両方を検出できる。
                if (!row.is_object() || row.size() != 5 || !file::jsonValue::Member(row, "periodScale").is_number() ||
                    !file::jsonValue::Member(row, "groupStart").is_number())
                    throw std::runtime_error("EnemySpawnConfig: invalid sectionWaves row " + std::to_string(i + 1));
                const Wave current{file::jsonValue::Read<double>(row, "periodScale"),
                    file::jsonValue::Read<double>(row, "groupStart"), ReadCount(row, "groupSize", 2),
                    ReadCount(row, "openingLimit", MaxPoolSize), ReadCount(row, "middleLimit", MaxPoolSize)};
                // 既存の最短・最長基礎周期で、120fpsの1フレーム未満や通常区間を超す周期を拒否する。
                if (!std::isfinite(current.periodScale) || current.periodScale * 1.5 < MinimumInterval ||
                    current.periodScale * 2.9 > SectionSeconds || !std::isfinite(current.groupStart) ||
                    current.groupStart < 0 || current.groupStart > SectionSeconds || current.openingLimit > current.middleLimit)
                    throw std::runtime_error("EnemySpawnConfig: invalid sectionWaves values at " + std::to_string(i + 1));
                if (i + 1 == section) selected = current;
            }
            return selected;
        }
        /// <summary>段階ごとの生存上限を返す。</summary>
        /// <param name="time">予約期限のゲーム秒。</param>
        /// <returns>画面外モードは区間別前半→中盤→経路上限、旧比較は固定上限。</returns>
        int LimitAt(double time) const
        {
            if (!offscreen) return limit;
            if (time < 20) return (std::min)(limit, wave.openingLimit);
            if (time < 45) return (std::min)(limit, wave.middleLimit);
            return limit;
        }
        /// <summary>寿命のある個体の保持枠数を返す。</summary>
        /// <returns>旧比較は12、画面外モードは設定上限（配布12、将来用20にも対応）。</returns>
        size_t PoolCapacity() const
        {
            if (offscreen) return size_t(limit);
            return 12;
        }
        /// <summary>有限値・整数上限と承認範囲を確認する。</summary>
        void Validate() const
        {
            // 経路の倍率を含む最終周期も、予約を作る前に確認する。
            for (double time : {0.0, 20.0, 40.0, 45.0})
            {
                const double seconds = IntervalAt(time);
                if (!std::isfinite(seconds) || seconds < MinimumInterval || seconds > SectionSeconds)
                    throw std::runtime_error("EnemySpawnConfig: invalid resolved interval");
            }
            // 読込時だけ検証する。補正して比較条件を変えず、原因の項目を通知する。
            if (!std::isfinite(interval) || interval < 3 || interval > 6)
                throw std::runtime_error("EnemySpawnConfig: interval must be 3..6 seconds");
            if (!std::isfinite(firstDelay) || firstDelay < 2 || firstDelay > 5)
                throw std::runtime_error("EnemySpawnConfig: firstDelay must be 2..5 seconds");
            if (!std::isfinite(distance) || distance < 384 || distance > 640)
                throw std::runtime_error("EnemySpawnConfig: distance must be 384..640 units");
            if (offscreen)
            {
                if (limit != 10 && limit != 12 && limit != MaxPoolSize) throw std::runtime_error("Offscreen mode requires limit 10, 12 or 20");
                if (stagedIntervals || stagedCount || healthOverride)
                    throw std::runtime_error("Offscreen mode cannot mix comparison presets");
                return;
            }
            if (limit < 6 || limit > 12)
                throw std::runtime_error("EnemySpawnConfig: classic limit must be 6..12");
            // #19の個別復帰はHP30/20のみ。候補の共通値を他の調整と混在させない。
            if (healthOverride && ((*healthOverride != 20 && *healthOverride != 30) ||
                interval != 4 || firstDelay != 3 || distance != 480 || limit != 8))
                throw std::runtime_error("EnemySpawnConfig: outside issue 19 comparison");
            // 生成数だけを比較するv2は、段階周期やHP・方向条件の変更と混在させない。
            if (stagedCount && (stagedIntervals || healthOverride != 20 || !randomDirections ||
                seed != 1901 || interval != 4 || firstDelay != 3 || distance != 480 || limit != 8))
                throw std::runtime_error("EnemySpawnConfig: staged count requires approved C1 conditions");
        }
        /// <summary>処理フレームではなく予約期限から、この機会の生成数上限を決める。</summary>
        /// <param name="due">新規Play開始からの予約期限（ゲーム秒）。</param>
        /// <returns>基準・C0は1、C1の20秒以降は2。画面外は区間ごとの指定秒から複数生成。</returns>
        int CountAt(double due) const
        {
            if (offscreen)
            {
                if (due >= wave.groupStart) return wave.groupSize;
                return 1;
            }
            if (stagedCount && due >= 20) return 2;
            return 1;
        }
        /// <summary>予約期限が属する区間の間隔を返す。境界通過だけでは予約を変更しない。</summary>
        /// <param name="time">新規Play開始からのゲーム秒数。</param>
        /// <returns>次回予約の秒数。画面外は20/45秒で2.5（緩和時2.9）→2→1.5秒。旧候補は20/40秒で3/2.5秒。</returns>
        double IntervalAt(double time) const
        {
            // classic比較には区間倍率を適用しない。経路倍率の適用位置は両モードで共通。
            const double scale = offscreen ? wave.periodScale : 1.0;
            return BaseIntervalAt(time) * scale * intervalMultiplier;
        }
        double BaseIntervalAt(double time) const
        {
            if (offscreen)
            {
                // 初回3秒は維持。20秒以降の予約には全区間共通の間隔を使う。
                if (time < 20) return relaxedOpening ? 2.9 : 2.5;
                if (time < 45) return 2.0;
                return 1.5;
            }
            if (!stagedIntervals) return interval;
            if (time >= 40) return 2.5;
            if (time >= 20) return 3.0;
            return 4.0;
        }
        /// <summary>新規Play開始時にJSONを検証して読み込む。</summary>
        /// <param name="data">出現設定オブジェクト。</param>
        /// <param name="section">今回の区間番号。単体読込では先頭を使用する。</param>
        /// <param name="sectionCount">遠征マップの区間数。単体読込では従来の5区間。</param>
        /// <returns>承認範囲内の出現設定。</returns>
        static EnemySpawnConfig FromJson(const json& data, int section = 1, int sectionCount = int(legacyWaves.size()))
        {
            for (const auto& entry : data.items())
            {
                const auto& key = entry.key();
                if (key != "interval" && key != "firstDelay" && key != "distance" && key != "limit" &&
                    key != "mode" && key != "balanceSet" && key != "candidate" && key != "sectionWaves")
                    throw std::runtime_error("EnemySpawnConfig: unknown key " + key);
            }
            for (const auto key : {"interval", "firstDelay", "distance"})
                if (!file::jsonValue::Member(data, key).is_number())
                    throw std::runtime_error(std::string("EnemySpawnConfig: expected number ") + key);
            EnemySpawnConfig c{file::jsonValue::Read<double>(data, "interval"), file::jsonValue::Read<double>(data, "firstDelay"),
                file::jsonValue::Read<float>(data, "distance"), ReadCount(data, "limit", MaxPoolSize)};
            c.wave = ReadWave(data, section, sectionCount);
            const auto mode = file::jsonValue::ReadOr(data, "mode", std::string("classic"));
            if (mode != "classic" && mode != "offscreen") throw std::runtime_error("EnemySpawnConfig: unknown mode");
            c.offscreen = mode == "offscreen";
            // 旧JSONは基準として読める。候補の選択は起動前の明示指定に限定する。
            const auto selected = file::jsonValue::ReadOr(data, "balanceSet", std::string("baseline"));
            if (selected != "baseline" && selected != "candidate")
                throw std::runtime_error("EnemySpawnConfig: unknown balanceSet");
            if (selected == "candidate" || data.contains("candidate"))
            {
                const auto& candidate = file::jsonValue::Member(data, "candidate");
                if (!candidate.is_object()) throw std::runtime_error("EnemySpawnConfig: invalid candidate");
                for (const auto& entry : candidate.items())
                {
                    const auto& key = entry.key();
                    if (key != "health" && key != "seed" && key != "randomDirections" &&
                        key != "stagedIntervals" && key != "stagedCount")
                        throw std::runtime_error("EnemySpawnConfig: unknown candidate key " + key);
                }
                // 未選択でも明示された比較設定を検査し、通常モードには混ぜない。
                EnemySpawnConfig unused;
                auto& comparison = selected == "candidate" ? c : unused;
                comparison.healthOverride = file::jsonValue::Read<float>(candidate, "health");
                comparison.stagedIntervals = file::jsonValue::Read<bool>(candidate, "stagedIntervals");
                comparison.randomDirections = file::jsonValue::Read<bool>(candidate, "randomDirections");
                comparison.stagedCount = file::jsonValue::ReadOr(candidate, "stagedCount", false);
                // 負数・小数・32bitを超える種は、切り捨てず開始前に拒否する。
                const auto& seedValue = file::jsonValue::Member(candidate, "seed");
                const auto seedNumber = file::jsonValue::Convert<double>(seedValue, "candidate.seed");
                if (!seedValue.is_number_integer() || seedNumber < 0 || seedNumber > 4294967295.0)
                    throw std::runtime_error("EnemySpawnConfig: seed must be uint32");
                comparison.seed = file::jsonValue::Convert<uint32_t>(seedValue, "candidate.seed");
                if (selected != "candidate") unused.Validate();
            }
            // 全項目が承認範囲内であることを確認してから、利用側へ返す。
            c.Validate();
            return c;
        }
    };

    /// <summary>新規Playごとの出現時計と方向。更新・終了判定の後にのみ呼び出す。</summary>
    class EnemySpawner final
    {
    public:
        /// <summary>設定を保持し、初回待機時間・巡回方向・専用乱数を初期化する。</summary>
        /// <param name="config">承認範囲の出現設定。</param>
        /// <param name="enemy">既存の敵能力設定。</param>
        /// <param name="worldSize">マップの幅・高さ（u）。</param>
        /// <param name="variants">Alphaの敵種定義。構築中だけ使用する。</param>
        /// <param name="order">区間の検証済み敵巡回。空なら従来構成。</param>
        EnemySpawner(EnemySpawnConfig config, combat::EnemyConfig enemy, math::Vector2f worldSize, const json* variants = nullptr, const std::vector<size_t>& order = {});
        /// <summary>継続中のフレーム末尾で1機会を処理し、設定に応じ最大2体を生成する。見送り分は蓄積しない。</summary>
        /// <param name="dt">共通ゲーム経過秒数。停止中は0。</param>
        /// <param name="manager">更新・Stepが完了したシーンの管理。</param>
        /// <param name="base">存続中の拠点。終了判定は呼び出し側で先に行う。</param>
        /// <param name="playerCenter">P中心のワールド座標（u）。</param>
        /// <returns>新しい敵を1体以上登録した場合true。部分生成も成功として扱う。</returns>
        bool Update(float dt, ObjectManager& manager, const MovingBase& base, math::Vector2f playerCenter);
        /// <summary>撃破済みでも所有参照が残る枠を含め、占有中の数を返す。</summary>
        /// <returns>生存数とは独立したプールの占有数。</returns>
        size_t OccupiedSlots() const
        {
            return std::count_if(m_pool->slots.begin(), m_pool->slots.end(), [](const auto& slot) { return slot.has_value(); });
        }
    private:
        /// <summary>開始時に確保する格納領域。使用中スロットは最後の所有参照が解放されるまで再利用しない。</summary>
        struct Pool
        {
            // 空のoptionalを未使用領域として扱い、resetで個体を破棄して返却する。
            /// <summary>開始時に全枠を確保し、個体が生存する間は再配置しない。</summary>
            /// <param name="capacity">検証済みの最大占有枠数。</param>
            explicit Pool(size_t capacity) : slots(capacity) {}
            std::vector<std::optional<Enemy>> slots;
        };
        /// <summary>空き領域に新個体を構築し、最後の所有参照の解放時に破棄して領域を返す。</summary>
        /// <param name="center">生成中心のワールド座標（u）。</param>
        /// <returns>新個体の所有参照。空きがなければ空。</returns>
        std::shared_ptr<Enemy> Acquire(math::Vector2f center);
        /// <summary>生成機会ごとの候補順を進める。見送りや安全判定に乱数消費を依存させない。</summary>
        /// <returns>正面0・右上1・右下2を重複なく並べた候補順。</returns>
        std::array<int, 3> NextDirections();
        std::shared_ptr<Pool> m_pool;
        EnemySpawnConfig m_config;
        EnemyCatalog m_catalog;
        math::Vector2f m_worldSize;
        double m_remaining;
        double m_elapsed = 0;
        std::mt19937 m_random;
        int m_direction = 0;
    };
}
