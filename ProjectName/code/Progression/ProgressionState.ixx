export module Progression.ProgressionState;
import MyLib.File.JsonValue;
import MyLib.File.JsonIO;
import <array>;
import <vector>;
import <cstdint>;
import <stdexcept>;
import <limits>;
import <algorithm>;
import <cmath>;
import <string>;

export namespace progression
{
    inline constexpr int MaxLevel = 99; // 遠征内の上限。HUDと選択回数もこの値を参照する。
    /// <summary>遠征内だけ有効な強化。Countは種類数。</summary>
    enum class Upgrade { Damage, AttackSpeed, Movement, Magnet, Targets, Range, Count };
    inline constexpr int ChoiceCount = 3;
    /// <summary>遠征開始時に検証する必要XPと強化定義。取得段階・経路・一時効果を含めない。</summary>
    struct Config
    {
        // 旧JSONと単体試験の既定値。弾数は倍率を使わず、1段階につき一体を加える。
        static constexpr int SupportedTargetRank = 2;
        static constexpr int SupportedRangeRank = 3;
        static constexpr double SupportedRangeStep = 0.20;
        std::array<float, static_cast<size_t>(Upgrade::Count)> steps{
            0.20f, 0.15f, 0.10f, 0.25f, 0.0f, static_cast<float>(SupportedRangeStep) };
        int targetMaxRank = SupportedTargetRank;
        int rangeMaxRank = SupportedRangeRank;
        std::array<uint64_t, 4> required{3,4,5,6};
        uint64_t xpIncreasePerLevel = 1; // Lv5以降の次レベル必要XPに毎段階加える量。0なら固定。
    private:
        /// <summary>既知のキーだけを許可し、変換前に増分と上限を検証する。</summary>
        /// <param name="data">upgrades の設定オブジェクト。</param>
        void ReadUpgrades(const json& data)
        {
            if (!data.is_object()) throw std::runtime_error("Progression: upgrades must be an object");
            for (const auto& item : data.items())
            {
                const auto& key = item.key();
                const auto& value = item.value();
                if (key == "targetMaxRank" || key == "rangeMaxRank")
                {
                    const bool targets = key == "targetMaxRank";
                    const int limit = targets ? SupportedTargetRank : SupportedRangeRank;
                    if (!value.is_number_integer() || value < 1 || value > limit)
                        throw std::runtime_error("Progression: invalid rank limit " + key);
                    if (targets) targetMaxRank = value.get<int>();
                    else rangeMaxRank = value.get<int>();
                    continue;
                }

                Upgrade upgrade;
                if (key == "damageStep") upgrade = Upgrade::Damage;
                else if (key == "attackSpeedStep") upgrade = Upgrade::AttackSpeed;
                else if (key == "movementStep") upgrade = Upgrade::Movement;
                else if (key == "magnetStep") upgrade = Upgrade::Magnet;
                else if (key == "rangeStep") upgrade = Upgrade::Range;
                else throw std::runtime_error("Progression: unknown upgrade " + key);

                if (!value.is_number()) throw std::runtime_error("Progression: expected numeric " + key);
                const auto step = file::jsonValue::Convert<double>(value, key);
                // 1%未満の表示丸めを避け、最大98回でも倍率は99以下。射程は既存の最大1.6倍を守る。
                if (!std::isfinite(step) || step < 0.01 || step > 1 ||
                    (upgrade == Upgrade::Range && step > SupportedRangeStep))
                    throw std::runtime_error("Progression: invalid increment " + key);
                // 最短基礎間隔0.4秒を全選択で短縮しても120fpsの1フレームを下回らない。
                if (upgrade == Upgrade::AttackSpeed && 0.4 / (1 + step * (MaxLevel - 1)) < 1.0 / 120)
                    throw std::runtime_error("Progression: attackSpeedStep makes interval too short");
                steps.at(static_cast<size_t>(upgrade)) = static_cast<float>(step);
            }
        }

    public:
        /// <summary>必要XPと強化定義を読む。旧形式で省略された項目だけに従来値を使う。</summary>
        /// <param name="data">ProgressionConfigのJSON。</param>
        /// <returns>検証済みの遠征用設定。</returns>
        static Config FromJson(const json& data)
        {
            for (const auto& item : data.items())
                if (item.key() != "requiredXp" && item.key() != "xpIncreasePerLevel" && item.key() != "upgrades")
                    throw std::runtime_error("Progression: unknown setting " + item.key());
            const auto& values = file::jsonValue::Member(data, "requiredXp");
            if (!values.is_array() || values.size() != 4) throw std::runtime_error("Progression requires four XP thresholds");
            Config config;
            for (size_t i = 0; i < 4; ++i)
            {
                const auto amount = file::jsonValue::Convert<double>(values[i], "requiredXp[]");
                if (!values[i].is_number_integer() || amount <= 0 || amount > 1000000)
                    throw std::runtime_error("Progression XP must be positive integers <= 1000000");
                config.required[i] = file::jsonValue::Convert<uint64_t>(values[i], "requiredXp[]");
            }
            const auto increase = file::jsonValue::ReadOr<json>(data, "xpIncreasePerLevel", json(1));
            const auto amount = file::jsonValue::Convert<double>(increase, "xpIncreasePerLevel");
            if (!increase.is_number_integer() || amount < 0 || amount > 1000000)
                throw std::runtime_error("Progression xpIncreasePerLevel must be an integer in 0..1000000");
            config.xpIncreasePerLevel = file::jsonValue::Convert<uint64_t>(increase, "xpIncreasePerLevel");
            if (data.contains("upgrades")) config.ReadUpgrades(data.at("upgrades"));
            return config;
        }
    };
    /// <summary>経験値残高・累計・レベル・未選択回数・強化回数を遠征の寿命で所有する。</summary>
    class ProgressionState
    {
        Config m_config;
        uint64_t m_xp = 0; // 次のレベルへ消費する残高。Lv99では余剰XP。
        uint64_t m_totalXp = 0; // 区間を跨ぐ取得累計。レベルアップで消費しない。
        int m_level = 1, m_pending = 0, m_selected = 0;
        std::array<int, static_cast<size_t>(Upgrade::Count)> m_ranks{};
    public:
        /// <summary>検証済み設定で新規試行を開始する。</summary>
        /// <param name="config">遠征中に保持する必要XPと強化定義。</param>
        explicit ProgressionState(Config config) : m_config(config) {}
        /// <summary>今回取得分を蓄積し、複数レベルの選択を保留する。</summary>
        /// <param name="amount">未加算の取得XP。</param>
        void AddExperience(uint64_t amount)
        {
            // 加算前に残り容量を使い、極端な取得量でも桁あふれで巻き戻らない。
            // Lv99以降も累計・余剰XPは記録するが、新しい選択は発生させない。
            const auto maximum = (std::numeric_limits<uint64_t>::max)();
            m_xp += (std::min)(amount, maximum - m_xp);
            m_totalXp += (std::min)(amount, maximum - m_totalXp);
            while (m_level < MaxLevel && m_xp >= NextRequired())
            {
                m_xp -= NextRequired();
                ++m_level;
                ++m_pending;
            }
        }
        /// <summary>設定上限、またはレベル数から決まる最大取得回数を返す。</summary>
        /// <param name="upgrade">強化種別。</param>
        /// <returns>取得可能な最大段階。</returns>
        int RankLimit(Upgrade upgrade) const
        {
            if (upgrade == Upgrade::Targets) return m_config.targetMaxRank;
            if (upgrade == Upgrade::Range) return m_config.rangeMaxRank;
            return MaxLevel - 1;
        }

        /// <summary>取得済み段階または上限を超えない一段先を読み取る。保留数は変えない。</summary>
        /// <param name="upgrade">強化種別。</param>
        /// <param name="preview">取得後の仮表示ならtrue。</param>
        /// <returns>実際の段階または表示用の仮段階。</returns>
        int Rank(Upgrade upgrade, bool preview = false) const
        {
            const int rank = m_ranks.at(static_cast<size_t>(upgrade));
            return rank + (preview && rank < RankLimit(upgrade) ? 1 : 0);
        }
        /// <summary>攻撃弾数は倍率を使わず、基礎の一体に取得段階を加える。</summary>
        /// <param name="preview">提示候補の取得後を表示する場合だけtrue。</param>
        /// <returns>一度に攻撃できる異なる敵の数（体）。</returns>
        int TargetCount(bool preview = false) const
        {
            return 1 + Rank(Upgrade::Targets, preview);
        }

        /// <summary>経路補正までの威力を求める。一時ブーストは攻撃時にPlayerが適用する。</summary>
        /// <param name="base">基礎威力。</param>
        /// <param name="route">現在の区間の攻撃倍率。</param>
        /// <returns>一体あたりのダメージ（HP）。</returns>
        float Damage(float base, float route) const { return base * Multiplier(Upgrade::Damage) * route; }

        /// <summary>攻撃速度倍率で基礎間隔を割る。攻撃待ちの更新はPlayerが行う。</summary>
        /// <param name="base">基礎間隔（秒）。</param>
        /// <returns>強化後の攻撃間隔（秒）。</returns>
        float AttackInterval(float base) const { return base / Multiplier(Upgrade::AttackSpeed); }

        /// <summary>射程境界を維持するため、表示も戦闘も成長を掛けてから経路倍率を掛ける。</summary>
        /// <param name="base">補正前の射程（u）。</param>
        /// <param name="route">現在の区間の射程倍率。</param>
        /// <param name="preview">提示候補の取得後を表示する場合だけtrue。</param>
        /// <returns>プレイヤー中心からの射程（u）。</returns>
        float AttackRange(float base, float route, bool preview = false) const
        {
            return base * Multiplier(Upgrade::Range, preview) * route;
        }

        /// <summary>区間の基礎移動速度に遠征成長を反映する。</summary>
        /// <param name="base">基礎速度（u/秒）。</param>
        /// <returns>移動コンポーネントに渡す速度（u/秒）。</returns>
        float MoveSpeed(float base) const { return base * Multiplier(Upgrade::Movement); }

        /// <summary>経験値の吸引半径に遠征成長を反映する。</summary>
        /// <param name="base">基礎吸引半径（u）。</param>
        /// <returns>経験値の移動開始半径（u）。</returns>
        float MagnetRadius(float base) const { return base * Multiplier(Upgrade::Magnet); }

        // 全種類を高々一巡する。上限到達分を飛ばし、残りが少なければその件数だけ返す。
        std::vector<Upgrade> Choices() const
        {
            std::vector<Upgrade> result;
            result.reserve(ChoiceCount);
            const int count = static_cast<int>(Upgrade::Count);
            for (int i = 0; i < count && result.size() < ChoiceCount; ++i)
            {
                const auto candidate = static_cast<Upgrade>((m_selected + i) % count);
                if (Rank(candidate) >= RankLimit(candidate)) continue;
                result.push_back(candidate);
            }
            return result;
        }
        /// <summary>提示候補から選び、一つの保留を消費する。古い入力の再適用を拒否する。</summary>
        /// <param name="choice">選択された強化。</param>
        /// <returns>適用された場合true。</returns>
        bool Select(Upgrade choice)
        {
            if (m_pending == 0) return false;
            bool available = false;
            for (auto candidate : Choices()) if (candidate == choice) available = true;
            if (!available) return false;
            ++m_ranks[static_cast<size_t>(choice)];
            --m_pending;
            ++m_selected;
            return true;
        }
        /// <summary>現在レベルを返す。</summary>
        /// <returns>1〜99。</returns>
        int Level() const { return m_level; }
        /// <summary>未選択の回数を返す。</summary>
        /// <returns>0〜98。</returns>
        int Pending() const { return m_pending; }
        /// <summary>次レベル用の残高を返す。</summary>
        /// <returns>消費後XP。</returns>
        uint64_t Xp() const { return m_xp; }
        /// <summary>遠征全体での取得累計を返す。</summary>
        /// <returns>消費前の累計XP。</returns>
        uint64_t TotalXp() const { return m_totalXp; }
        /// <summary>次の必要XPを返す。</summary>
        /// <returns>Lv99では0。それ以外は現在レベルから次への必要XP。</returns>
        uint64_t NextRequired() const
        {
            if (m_level == MaxLevel) return 0;
            const auto index = static_cast<size_t>(m_level - 1);
            if (index < m_config.required.size()) return m_config.required[index];
            // 既存4値の最後を起点とする。仮値ではLv5→6が7、Lv98→99が100。
            return m_config.required.back() +
                uint64_t(index - m_config.required.size() + 1) * m_config.xpIncreasePerLevel;
        }
        /// <summary>各強化の加算倍率を返す。</summary>
        /// <param name="upgrade">能力の種類。</param>
        /// <param name="preview">選択後の仮計算ならtrue。</param>
        /// <returns>基礎値に掛ける倍率。攻撃速度のみ間隔の除数。</returns>
        float Multiplier(Upgrade upgrade, bool preview = false) const
        {
            return 1 + m_config.steps.at(static_cast<size_t>(upgrade)) * Rank(upgrade, preview);
        }
    };
}
