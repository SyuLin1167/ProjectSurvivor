export module Expedition.CaravanUpgradeConfig;
import MyLib.File.JsonIO;
import MyLib.File.JsonValue;
import Object.PlayerAttackConfig;
import <cmath>;
import <string>;
import <stdexcept>;

export namespace expedition
{
    /// <summary>区間開始時の魔導防御と再付与条件。購入段階の上限は含めない。</summary>
    struct MagicRules
    {
        static constexpr int RechargeLevel = 2; // 解放段階はゲーム仕様。購入上限を下げても早期解放しない。
        int startHits{}, capacity{}, seconds{};
    };

    /// <summary>出発時に検証し、遠征内で共有する購入条件と効果。残高・取得段階・タイマーを持たない。</summary>
    struct CaravanUpgradeConfig
    {
        int shieldCost, shieldHits;
        int armorCost, armorBonus, armorLimit;
        int magicCost, magicLimit;
        MagicRules magic;
        int interceptorCost;
        float damageScale, rangeScale, intervalScale;
        int driveCost, drivePercent;

        /// <summary>経路・成長・ブーストを含まないプレイヤー初期値から迎撃性能を求める。</summary>
        /// <param name="initial">初期射程（u）、威力（HP）、攻撃間隔（秒）。</param>
        /// <returns>車体の単体迎撃専用の設定。</returns>
        combat::PlayerAttackConfig Interception(const combat::PlayerAttackConfig& initial) const
        {
            return {initial.Range * rangeScale, initial.Damage * damageScale, initial.Interval * intervalScale};
        }

        /// <summary>全項目を必須とし、不明なキーや範囲外の値は出発前に拒否する。</summary>
        /// <param name="data">CaravanUpgradeConfig.json のルート要素。</param>
        /// <returns>型と項目間の整合性を確認した設定。</returns>
        static CaravanUpgradeConfig FromJson(const json& data)
        {
            // 各グループの必須キーをすべて個別に読むため、件数の検証で余分なキーも検出できる。
            if (!data.is_object() || data.size() != 5)
                throw std::runtime_error("CaravanUpgradeConfig: expected five upgrades");
            const auto& shield = Group(data, "shield", 2);
            const auto& armor = Group(data, "armor", 3);
            const auto& magic = Group(data, "magic", 5);
            const auto& interceptor = Group(data, "interceptor", 4);
            const auto& drive = Group(data, "drive", 2);
            constexpr int maxCost = 9; // 4区間分の納品と旧道報酬を含む現在の最大残高。
            CaravanUpgradeConfig config{
                Integer(shield, "cost", maxCost), Integer(shield, "hits", 9),
                Integer(armor, "cost", maxCost), Integer(armor, "bonusHp", 100), Integer(armor, "maxLevel", 2),
                Integer(magic, "cost", maxCost), Integer(magic, "maxLevel", 2),
                {Integer(magic, "startHits", 9), Integer(magic, "capacity", 9), Integer(magic, "seconds", 60)},
                Integer(interceptor, "cost", maxCost), Scale(interceptor, "damageScale", 1),
                Scale(interceptor, "rangeScale", 1), Scale(interceptor, "intervalScale", 10),
                Integer(drive, "cost", maxCost), Integer(drive, "bonusPercent", 100)
            };
            if (config.magic.startHits > config.magic.capacity)
                throw std::runtime_error("CaravanUpgradeConfig: magic.startHits exceeds capacity");
            return config;
        }

    private:
        /// <summary>強化別の必須オブジェクトを検査する。</summary>
        /// <param name="data">読み込み中の設定。</param>
        /// <param name="key">強化の識別キー。</param>
        /// <param name="count">対応する必須項目数。</param>
        /// <returns>読み込み中だけ参照する子要素。</returns>
        static const json& Group(const json& data, const std::string& key, size_t count)
        {
            const auto& group = file::jsonValue::Member(data, key);
            if (!group.is_object() || group.size() != count)
                throw std::runtime_error("CaravanUpgradeConfig: invalid group " + key);
            return group;
        }

        /// <summary>小数の切り捨てや桁あふれを避け、変換前に正整数を検査する。</summary>
        /// <param name="group">対象の強化設定。</param>
        /// <param name="key">必須キー。</param>
        /// <param name="limit">許容上限。</param>
        /// <returns>1以上、上限以下の整数。</returns>
        static int Integer(const json& group, const std::string& key, int limit)
        {
            const auto& value = file::jsonValue::Member(group, key);
            if (!value.is_number_integer() || value < 1 || value > limit)
                throw std::runtime_error("CaravanUpgradeConfig: invalid integer " + key);
            return value.get<int>();
        }

        /// <summary>迎撃倍率の数値型・有限性・範囲を確認する。</summary>
        /// <param name="group">迎撃設定。</param>
        /// <param name="key">倍率の必須キー。</param>
        /// <param name="limit">許容上限。</param>
        /// <returns>初期攻撃値に掛ける倍率。</returns>
        static float Scale(const json& group, const std::string& key, double limit)
        {
            const auto& value = file::jsonValue::Member(group, key);
            if (!value.is_number()) throw std::runtime_error("CaravanUpgradeConfig: expected number " + key);
            const double scale = value.get<double>();
            if (!std::isfinite(scale) || scale < 0.1 || scale > limit)
                throw std::runtime_error("CaravanUpgradeConfig: invalid scale " + key);
            return static_cast<float>(scale);
        }
    };
}