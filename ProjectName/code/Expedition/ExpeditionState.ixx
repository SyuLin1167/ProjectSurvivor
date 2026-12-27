export module Expedition.ExpeditionState;
import Quest.QuestCatalog;
import Expedition.MagicShield;
import Object.EnemySpawner;
import MyLib.File.JsonIO;
import Expedition.ExpeditionMap;
import Progression.ProgressionState;
import <stdexcept>;
import <algorithm>;
import <string>;

export namespace expedition
{
    // 遠征内の試作値。最終区間の帰還報酬は従来の2回を別に扱う。
    inline constexpr int shieldCost = 1;
    inline constexpr int shieldHits = 2;
    inline constexpr int armorCost = 2;
    inline constexpr int armorBonus = 20;
    inline constexpr int armorLimit = 2;
    static_assert(armorCost > 0 && armorBonus > 0 && armorLimit > 0);
    inline constexpr int interceptorCost = 2;
    inline constexpr int driveCost = 2;
    inline constexpr int driveBonusPercent = 15;
    inline constexpr int driveLimit = 1;
    static_assert(driveCost > 0 && driveBonusPercent > 0 && driveLimit > 0);
    enum class Purchase { Save, Shield, Armor, Magic, Interceptor, Drive };

    struct Offer
    {
        Purchase type;
        const char* name;
        int cost;
    };
    inline constexpr Offer offers[] = {
        { Purchase::Shield, "一時シールド", shieldCost },
        { Purchase::Armor, "装甲補強", armorCost },
        { Purchase::Magic, "魔導シールド", MagicShield::cost },
        { Purchase::Interceptor, "魔導迎撃装置", interceptorCost },
        { Purchase::Drive, "魔導駆動強化", driveCost },
        { Purchase::Save, "素材温存", 0 }
    };

    static_assert(shieldCost > 0 && shieldHits > 0);

    /// <summary>遠征中だけ存続する値。シーンやゲームオブジェクトへの参照を持たない。</summary>
    struct ExpeditionState
    {
        int armorLevel{};
        int magicLevel{};
        bool interceptor{};
        int driveLevel{};
        float DriveMultiplier() const { return 1.0f + driveLevel * driveBonusPercent / 100.0f; }
        int materials{}; // 納品済みのみ。未納品分は区間内にとどめる。
        int startingShields{}; // 出発確定で予約し、区間開始時に消費する。
        quest::QuestConfig quest; // 出発時の依頼定義。区間間でHP効果を再適用しない。
        progression::ProgressionState growth; // Lv・XP・保留・4強化の唯一の所有先。
        float health, maxHealth; // 区間境界のHP。Play中の実値はMovingBaseが管理する。

        /// <summary>検証済み依頼から新規遠征を開始し、ルートも開始地点へ戻す。</summary>
        /// <param name="selected">出発時の依頼。</param>
        /// <param name="config">遠征全体で使う必要XP。</param>
        ExpeditionState(quest::QuestConfig selected, progression::Config config)
            : quest(selected), growth(config), health(selected.initialHealth), maxHealth(selected.maxHealth),
              m_currentNode(DefaultMap().Start()) {}

        /// <summary>現在位置と区間効果の唯一の定義を返す。成長状態へ効果を混ぜない。</summary>
        /// <returns>読み取り専用マップ内の現在ノード。</returns>
        const MapNode& CurrentNode() const { return DefaultMap().Find(m_currentNode); }
        /// <summary>表示用の区間番号を現在ノードから導出する。</summary>
        /// <returns>1始まりの区間番号。</returns>
        int Section() const { return CurrentNode().layer + 1; }
        /// <summary>固定試作の全区間数をマップから導出する。</summary>
        /// <returns>最深階層までの区間数。</returns>
        static int SectionCount() { return DefaultMap().SectionCount(); }
        /// <summary>後続接続がない場合に遠征を完了する。</summary>
        /// <returns>終端ノードならtrue。</returns>
        bool IsFinalSection() const { return CurrentNode().next.empty(); }

        const Offer& Lookup(Purchase type) const
        {
            for (const auto& offer : offers)
                if (offer.type == type) return offer;
            throw std::logic_error("Unknown purchase");
        }

        const char* Unavailable(Purchase type) const
        {
            if (type == Purchase::Armor && armorLevel >= armorLimit) return "最大Lv";
            if (type == Purchase::Magic && magicLevel >= MagicShield::limit) return "最大Lv";
            if (type == Purchase::Interceptor && interceptor) return "最大Lv";
            if (type == Purchase::Drive && driveLevel >= driveLimit) return "最大Lv";
            if (materials < Lookup(type).cost) return "素材不足";
            return nullptr;
        }

        /// <summary>接続先を選択して進入報酬を一度適用する。不正な選択では状態を変更しない。</summary>
        /// <param name="target">現在ノードの接続先ID。</param>
        /// <param name="choice">出発時に確定する強化または温存。</param>
        void Advance(const std::string& target, Purchase choice = Purchase::Save)
        {
            const auto& links = CurrentNode().next;
            // 開始境界で接続と生存を保証する。終端からの再選択・二重報酬も拒否する。
            if (health <= 0 || std::find(links.begin(), links.end(), target) == links.end())
                throw std::logic_error("Expedition: selected node is not an available connection");
            const auto& next = DefaultMap().Find(target);
            if (Unavailable(choice)) throw std::logic_error("Unavailable purchase");
            m_currentNode = next.id;
            materials -= Lookup(choice).cost;
            startingShields = choice == Purchase::Shield ? shieldHits : 0;
            if (choice == Purchase::Drive) ++driveLevel;
            if (choice == Purchase::Interceptor) interceptor = true;
            if (choice == Purchase::Magic) ++magicLevel;
            if (choice == Purchase::Armor)
            {
                ++armorLevel;
                maxHealth += armorBonus;
            }
            // 装甲自体は回復しない。進入回復は新しい上限を使う。
            health = (std::min)(maxHealth, health + next.route.entryHeal);
        }

        /// <summary>依頼設定から区間の上限と出現間隔を毎回組み立てる。</summary>
        /// <param name="source">既存の基本EnemySpawnConfig JSON。</param>
        /// <returns>生成器へ渡す検証済み設定。初回待機・候補・個体性能は維持する。</returns>
        object::EnemySpawnConfig BuildSpawnConfig(const json& source) const
        {
            auto config = quest.BuildSpawnConfig(source);
            const auto& route = CurrentNode().route;
            if (config.offscreen)
            {
                // 基礎周期への倍率、複数生成開始秒、生成数、20秒未満・45秒未満の上限。
                // 最終上限は依頼・経路を優先し、旧道の周期補正は別に一度だけ掛ける。
                static constexpr object::EnemySpawnConfig::Wave waves[] = {
                    {1.00, 45, 2, 6,  8},
                    {0.96, 44, 2, 7,  9},
                    {0.92, 43, 2, 8, 10},
                    {0.88, 42, 2, 9, 11},
                    {0.84, 41, 2, 10, 12},
                };
                config.wave = waves[Section() - 1];
                if (route.enemyLimit) config.limit = *route.enemyLimit;
            }
            config.intervalMultiplier = route.intervalMultiplier;
            return config;
        }

        /// <summary>現在区間の敵巡回を選ぶ。旧比較は配布依頼の追加構成から分離する。</summary>
        /// <param name="alphaCombat">Alphaの複数敵種を使用するか。</param>
        /// <param name="spawn">ルート上限まで反映済みの生成設定。</param>
        /// <returns>遠征所有の巡回。空なら従来カタログを使用する。</returns>
        const std::vector<size_t>& EnemyRoster(bool alphaCombat, const object::EnemySpawnConfig& spawn) const
        {
            static const std::vector<size_t> legacy;
            if (!alphaCombat || !spawn.offscreen || quest.enemyRosters.empty()) return legacy;
            return quest.enemyRosters.at(Section() - 1);
        }

    private:
        std::string m_currentNode; // 選択済みルートのID。区間番号や効果を重複保存しない。
    };
}