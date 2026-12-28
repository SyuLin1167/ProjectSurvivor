export module Expedition.ExpeditionState;
import Quest.QuestCatalog;
import Expedition.CaravanUpgradeConfig;
import Object.EnemySpawner;
import Object.MovingBase;
import MyLib.File.JsonIO;
import Expedition.ExpeditionMap;
import Progression.ProgressionState;
import <stdexcept>;
import <algorithm>;
import <string>;

export namespace expedition
{
    enum class Purchase { Save, Shield, Armor, Magic, Interceptor, Drive };

    struct Offer
    {
        Purchase type;
        const char* name;
    };
    inline constexpr Offer offers[] = {
        { Purchase::Shield, "一時シールド" },
        { Purchase::Armor, "装甲補強" },
        { Purchase::Magic, "魔導シールド" },
        { Purchase::Interceptor, "魔導迎撃装置" },
        { Purchase::Drive, "魔導駆動強化" },
        { Purchase::Save, "素材温存" }
    };

    /// <summary>選択時点の見積もり。名前と理由は静的文字列を借用し、残高は購入可能時のみ使用する。</summary>
    struct PurchaseQuote
    {
        const char* name;
        int cost;
        int balance;
        const char* unavailable; // 選択可能ならnullptr。
    };

    /// <summary>遠征中だけ存続する値。シーンやゲームオブジェクトへの参照を持たない。</summary>
    struct ExpeditionState
    {
        int armorLevel{};
        int magicLevel{};
        bool interceptor{};
        int driveLevel{};
        /// <summary>遠征に保存した購入条件と効果を読み取る。</summary>
        /// <returns>この遠征値の寿命に限り有効な参照。</returns>
        const CaravanUpgradeConfig& Upgrades() const { return m_upgrades; }
        /// <summary>基礎速度に掛ける遠征中の駆動倍率を求める。</summary>
        /// <returns>未購入時は1、購入時は増加率を加えた倍率。</returns>
        float DriveMultiplier() const { return 1.0f + driveLevel * m_upgrades.drivePercent / 100.0f; }
        int materials{}; // 納品済みのみ。未納品分は区間内にとどめる。
        int startingShields{}; // 出発確定で予約し、区間開始時に消費する。
        quest::QuestConfig quest; // 出発時の依頼定義。区間間でHP効果を再適用しない。
        progression::ProgressionState growth; // Lv・XP・保留・能力強化の唯一の所有先。
        float health, maxHealth; // 区間境界のHP。Play中の実値はMovingBaseが管理する。

        /// <summary>検証済み依頼から新規遠征を開始し、ルートも開始地点へ戻す。</summary>
        /// <param name="selected">出発時の依頼。</param>
        /// <param name="config">遠征全体で使う必要XP。</param>
        /// <param name="upgrades">新規遠征で検証済みの車体強化設定。</param>
        ExpeditionState(quest::QuestConfig selected, progression::Config config, CaravanUpgradeConfig upgrades)
            : quest(selected), growth(config), health(selected.initialHealth), maxHealth(selected.maxHealth),
              m_upgrades(upgrades), m_currentNode(DefaultMap().Start()) {}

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

        /// <summary>区間開始条件を組み立て、予約済みの一時防御だけを消費する。</summary>
        /// <returns>現在の経路に限って適用する車体生成値。</returns>
        object::CaravanStart TakeCaravanStart()
        {
            const auto& node = CurrentNode();
            object::CaravanStart start{
                .carry = {health, maxHealth, materials},
                .shields = startingShields,
                .magicLevel = magicLevel,
                .magic = m_upgrades.magic,
                .driveMultiplier = DriveMultiplier(),
                .section = Section(),
                .finalSection = IsFinalSection(),
                .bonus = node.route.siteBonus
            };
            startingShields = 0;
            return start;
        }

        /// <summary>中継表示と出発確定で同じ価格・購入制限・決済後残高を求める。素材は変更しない。</summary>
        /// <param name="type">温存を含む一つの候補。</param>
        /// <returns>上限到達を素材不足より優先した見積もり。</returns>
        PurchaseQuote Quote(Purchase type) const
        {
            for (const auto& offer : offers)
            {
                if (offer.type != type) continue;
                const int cost = Cost(type);
                const bool capped = (type == Purchase::Armor && armorLevel >= m_upgrades.armorLimit)
                    || (type == Purchase::Magic && magicLevel >= m_upgrades.magicLimit)
                    || (type == Purchase::Interceptor && interceptor)
                    || (type == Purchase::Drive && driveLevel >= 1);
                const char* reason = nullptr;
                if (capped) reason = "最大Lv";
                else if (materials < cost) reason = "素材不足";
                return {offer.name, cost, materials - cost, reason};
            }
            throw std::logic_error("Unknown purchase");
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
            const auto quote = Quote(choice);
            if (quote.unavailable) throw std::logic_error("Unavailable purchase");
            m_currentNode = next.id;
            materials = quote.balance;
            startingShields = choice == Purchase::Shield ? m_upgrades.shieldHits : 0;
            if (choice == Purchase::Drive) ++driveLevel;
            if (choice == Purchase::Interceptor) interceptor = true;
            if (choice == Purchase::Magic) ++magicLevel;
            if (choice == Purchase::Armor)
            {
                ++armorLevel;
                maxHealth += m_upgrades.armorBonus;
            }
            // 装甲自体は回復しない。進入回復は新しい上限を使う。
            health = (std::min)(maxHealth, health + next.route.entryHeal);
        }

        /// <summary>依頼設定から区間の上限と出現間隔を毎回組み立てる。</summary>
        /// <param name="source">既存の基本EnemySpawnConfig JSON。</param>
        /// <param name="relaxedOpening">ステージの序盤緩和指定。最初の区間でだけ有効。</param>
        /// <returns>依頼・区間・経路を反映し、生成器に渡せる設定。</returns>
        object::EnemySpawnConfig BuildSpawnConfig(const json& source, bool relaxedOpening = false) const
        {
            const int section = Section();
            auto config = quest.BuildSpawnConfig(source, section);
            const auto& route = CurrentNode().route;
            config.relaxedOpening = relaxedOpening && section == 1;
            // 段階上限はLimitAtで最終枠数と比較する。経路倍率は予約周期に一度だけ使う。
            if (config.offscreen && route.enemyLimit) config.limit = *route.enemyLimit;
            config.intervalMultiplier = route.intervalMultiplier;
            config.Validate();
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
        /// <summary>見積もりの費用を確定する。段階別費用を導入する場合もこの境界で扱う。</summary>
        /// <param name="type">温存または購入対象。</param>
        /// <returns>出発時に差し引く素材数。</returns>
        int Cost(Purchase type) const
        {
            switch (type)
            {
            case Purchase::Save: return 0;
            case Purchase::Shield: return m_upgrades.shieldCost;
            case Purchase::Armor: return m_upgrades.armorCost;
            case Purchase::Magic: return m_upgrades.magicCost;
            case Purchase::Interceptor: return m_upgrades.interceptorCost;
            case Purchase::Drive: return m_upgrades.driveCost;
            }
            throw std::logic_error("Unknown purchase");
        }

        CaravanUpgradeConfig m_upgrades;
        std::string m_currentNode; // 選択済みルートのID。区間番号や効果を重複保存しない。
    };
}