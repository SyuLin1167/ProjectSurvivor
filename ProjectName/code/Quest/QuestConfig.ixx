module;
#include <json.hpp>
#include <cmath>
#include <stdexcept>
export module Quest.QuestConfig;
import MyLib.File.JsonValue;
import MyLib.File.JsonIO;
import <string>;
import <optional>;
import Object.EnemySpawner;
import Object.EnemyConfig;
import Expedition.ExpeditionMap;
import <vector>;

export namespace quest
{
    /// <summary>依頼JSONの検証済み値。目的地と依頼のIDは独立して保持する。</summary>
    struct QuestConfig
    {
        std::string id, destinationId, name, description; // 表示文字列はUTF-8。
        float initialHealth, maxHealth; // 今回の試行のHP。
        std::optional<double> spawnInterval; // 秒。省略時は基本生成設定を継承。

        std::optional<std::string> spawnMode; // classicなら基準比較、offscreenなら段階生成。
        std::optional<int> spawnLimit; // offscreenの生存上限（配布12体）。
        std::vector<std::vector<size_t>> enemyRosters; // 区間順の敵巡回。省略時は従来構成。
        std::optional<std::string> requiredClear; // 解放に必要な全区間クリアID。省略時は初期解放。

        /// <summary>許可したモード・上限・基本間隔を重ね、最終設定を検証する。</summary>
        /// <param name="base">基本のEnemySpawnConfig JSON。</param>
        /// <param name="section">マップ上の現在区間。依頼単体での確認時は先頭区間。</param>
        /// <returns>経路補正前の生成設定。</returns>
        object::EnemySpawnConfig BuildSpawnConfig(const nlohmann::json& base, int section = 1) const
        {
            // 依頼で上書きされる基本項目の誤りも、上書き前に検出する。
            auto config = object::EnemySpawnConfig::FromJson(base, section, expedition::DefaultMap().SectionCount());
            if (spawnMode)
            {
                config.offscreen = *spawnMode == "offscreen";
                if (config.offscreen)
                {
                    // 旧比較セットを解除し、従来のbaselineと同じ状態に戻す。
                    config.healthOverride.reset();
                    config.stagedIntervals = false;
                    config.randomDirections = false;
                    config.stagedCount = false;
                    config.seed = object::EnemySpawnConfig{}.seed;
                    config.limit = spawnLimit.value_or(12);
                }
            }
            if (spawnInterval) config.interval = *spawnInterval;
            config.Validate();
            return config;
        }

        /// <summary>必須型・範囲と対応目的地を検証する。</summary>
        /// <param name="data">依頼JSON。</param>
        /// <returns>適用可能な依頼値。不正設定は例外で通知する。</returns>
        static QuestConfig FromJson(const nlohmann::json& data)
        {
            namespace jv = file::jsonValue;
            // 項目単位の制約は取得時に保証し、エラーから問題のキーを特定できるようにする。
            const auto positiveHealth = [](float value) { return std::isfinite(value) && value > 0 && value <= 1000; };
            QuestConfig c{
                jv::Read<std::string>(data, "id", jv::NonEmpty, "must not be empty"),
                jv::Read<std::string>(data, "destinationId", [](const auto& value) { return value == "road"; }, "must be road"),
                jv::Read<std::string>(data, "name", jv::NonEmpty, "must not be empty"),
                jv::Read<std::string>(data, "description", jv::NonEmpty, "must not be empty"),
                jv::Read<float>(data, "initialHealth", positiveHealth, "must be finite and in (0, 1000]"),
                jv::Read<float>(data, "maxHealth", positiveHealth, "must be finite and in (0, 1000]"), {}};
            // 複数項目の関係は依頼設定の責務。共通ヘルパーへゲーム固有の意味を持ち込まない。
            if (c.initialHealth > c.maxHealth)
                throw std::runtime_error("QuestConfig: initialHealth must not exceed maxHealth");
            const auto& spawn = file::jsonValue::Member(data, "enemySpawn");
            if (!spawn.is_object()) throw std::runtime_error("QuestConfig: enemySpawn must be an object");
            // 未対応の上書きを黙って無視せず、入力境界で誤記を通知する。
            for (const auto& entry : spawn.items())
                if (entry.key() != "interval" && entry.key() != "mode" && entry.key() != "limit") throw std::runtime_error("QuestConfig: unsupported spawn override");
            c.spawnInterval = jv::ReadOptional<double>(spawn, "interval",
                [](double value) { return std::isfinite(value) && value >= 3 && value <= 6; }, "must be 3..6 seconds");
            c.spawnMode = jv::ReadOptional<std::string>(spawn, "mode",
                [](const auto& value) { return value == "classic" || value == "offscreen"; }, "must be classic or offscreen");
            if (spawn.contains("limit"))
            {
                if (c.spawnMode != "offscreen")
                    throw std::runtime_error("QuestConfig: limit requires offscreen mode");
                c.spawnLimit = object::EnemySpawnConfig::ReadCount(spawn, "limit", object::EnemySpawnConfig::MaxPoolSize);
                if (*c.spawnLimit != 10 && *c.spawnLimit != 12 && *c.spawnLimit != object::EnemySpawnConfig::MaxPoolSize)
                    throw std::runtime_error("QuestConfig: limit must be 10, 12 or 20");
            }
            c.requiredClear = jv::ReadOptional<std::string>(data, "requiredClear", jv::NonEmpty, "must not be empty");
            if (c.requiredClear && *c.requiredClear == c.id)
                throw std::runtime_error("QuestConfig: invalid unlock requirement");
            if (data.contains("enemyRosters"))
            {
                const auto& rosters = jv::Member(data, "enemyRosters");
                if (!rosters.is_array() || rosters.size() != size_t(expedition::DefaultMap().SectionCount()))
                    throw std::runtime_error("QuestConfig: enemyRosters requires one cycle per section");
                for (const auto& cycle : rosters)
                {
                    if (!cycle.is_array() || cycle.empty())
                        throw std::runtime_error("QuestConfig: enemy cycle must be a non-empty array");
                    std::vector<size_t> order;
                    for (const auto& type : cycle)
                        order.push_back(object::EnemyCatalog::TypeIndex(jv::Convert<std::string>(type, "enemyRosters")));
                    c.enemyRosters.push_back(std::move(order));
                }
            }
            return c;
        }
    };
}
