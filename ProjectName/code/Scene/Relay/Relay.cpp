module;
#include <DxLib.h>
module Scene.Relay;
import Scene.Play;
import Expedition.CaravanUpgradeConfig;
import Expedition.ExpeditionMap;
import Scene.Title;
import Quest.QuestText;
import UI.Button;
import UI.DisplayElements;
import MyLib.Shape.Rect;
import GameSystem.Window;
import <algorithm>;

namespace scene
{
    namespace
    {
        constexpr int offerWidth = 270;
        constexpr int offerPitch = 285;
        constexpr int offerCount = sizeof(expedition::offers) / sizeof(expedition::offers[0]);
        constexpr int offerOffset = 450 - ((offerCount - 1) * offerPitch + offerWidth) / 2;
    }

    Relay::Relay(expedition::ExpeditionState state) : m_state(std::move(state))
    {
        // 遠征値だけを所有し、旧Play・敵・Colliderを保持しない。ボタンもシーンごとの新規個体。
        const float x = gameSystem::Window::GetWindowData()->SIZE.x / 2.0f - 450;
        auto name = m_ui.Create<ui::TextLabel>(quest::DisplayText(m_state.quest.name));
        m_ui.GetElement(name)->SetPosition({x, 272});

        // 選択肢の順序と個数は接続データが決める。ボタンへsafe/dangerの分岐を埋め込まない。
        float y = 432;
        for (const auto& id : m_state.CurrentNode().next)
        {
            const auto& node = expedition::DefaultMap().Find(id);
            ui::ButtonDef route(node.name, shape::Rect{{x, y}, {220, 50}}, GetColor(150,180,220));
            route.onReleased = [this, id] { SelectRoute(id); };
            m_ui.Create<ui::Button>(&route);
            y += 56;
        }

        // ルートを選び直しても決済前の選択だけ保持する。
        float column = x + offerOffset;
        for (const auto& offer : expedition::offers)
        {
            ui::ButtonDef button(offer.name, shape::Rect{{column, 715}, {offerWidth, 48}}, GetColor(95, 196, 174));
            button.onReleased = [this, type = offer.type] { m_choice = type; };
            auto* item = static_cast<ui::Button*>(m_ui.GetElement(m_ui.Create<ui::Button>(&button)));
            item->SetEnabled(!m_state.Quote(offer.type).unavailable);
            column += offerPitch;
        }

        // 選択と出発を別の操作にし、選択クリックの解除で即時ロードしない。
        ui::ButtonDef next("選択ルートへ出発", shape::Rect{{x, 935}, {240, 50}}, GetColor(150,180,220));
        next.onReleased = [this] { m_continue = true; };
        m_depart = static_cast<ui::Button*>(m_ui.GetElement(m_ui.Create<ui::Button>(&next)));
        m_depart->SetEnabled(false);
        ui::ButtonDef title("Title", shape::Rect{{x + 270, 935}, {120, 50}}, GetColor(150,180,220));
        title.onReleased = [this] { m_title = true; };
        m_ui.Create<ui::Button>(&title);
    }

    bool Relay::SelectRoute(const std::string& id)
    {
        const auto& links = m_state.CurrentNode().next;
        // UI以外からの選択も同じ境界を通す。無効入力では既存の選択を変えない。
        if (m_leaving || std::find(links.begin(), links.end(), id) == links.end()) return false;
        m_selected = id;
        m_depart->SetEnabled(true);
        return true;
    }

    SceneCmd Relay::Continue()
    {
        // 未選択・連打ではロードしない。報酬は仮選択でなく、確定したコピーだけへ適用する。
        if (m_leaving || !m_selected) return std::monostate{};
        auto next = m_state;
        next.Advance(*m_selected, m_choice);
        m_leaving = true;

        // LoadingSceneの背景用Relayは完了区間の値を保ち、新Playへは次ノードの値を渡す。
        return Play::Continue(shared_from_this(), std::move(next));
    }

    SceneCmd Relay::Update()
    {
        // 遷移確定後は入力を止め、別コマンドでロード要求を上書きしない。
        if (m_leaving) return std::monostate{};
        m_ui.Update(); // 中継中に戦闘・敵生成・成長の時計は進めない。

        if (m_continue) return Continue();
        if (m_title)
        {
            m_leaving = true;
            return CmdReplace{ [] { return std::make_shared<Title>(); } };
        }
        return std::monostate{};
    }

    void Relay::Draw()
    {
        const int x = int(gameSystem::Window::GetWindowData()->SIZE.x / 2) - 450;
        DrawFormatString(x, 314, GetColor(230,230,230), "RELAY  Section %d / %d complete",
            m_state.Section(), m_state.SectionCount());
        DrawFormatString(x, 352, GetColor(230,230,230), "HP %.0f / %.0f    Lv.%d",
            m_state.health, m_state.maxHealth, m_state.growth.Level());

        // 選択中も残HPを書き換えず、出発確定との違いを表示する。
        // 適用する値から選択前の比較表を描き、調整後も説明と実際の効果を一致させる。
        const auto header = GetColor(175, 197, 220);
        DrawString(x, 398, "次区間の経路", header);
        DrawString(x + 244, 398, "地形", header);
        DrawString(x + 338, 398, "メリット", header);
        DrawString(x + 630, 398, "制約・注意点", header);
        const auto plus = GetColor(115, 229, 185);
        const auto minus = GetColor(255, 185, 140);
        int y = 447;
        for (const auto& id : m_state.CurrentNode().next)
        {
            const auto& node = expedition::DefaultMap().Find(id);
            const auto& route = node.route;
            if (m_selected && *m_selected == id)
                DrawBox(x - 12, y - 15, x - 6, y + 35, GetColor(255, 212, 120), TRUE);
            DrawString(x + 244, y, expedition::TerrainName(node.terrain), header);
            if (route.siteBonus.materials)
                DrawFormatString(x + 338, y, plus, "%s 素材+%d（要納品）",
                    node.layer == 1 ? (route.siteBonus.index == 0 ? "近距離地点" : "遠距離地点") : "探索地点", route.siteBonus.materials);
            else if (route.entryHeal)
                DrawFormatString(x + 338, y, plus, "進入時 キャラバンHP +%.0f", route.entryHeal);
            else
                DrawFormatString(x + 338, y, plus, "プレイヤー攻撃力 +%.0f%%", (route.damageMultiplier - 1) * 100);

            if (route.intervalMultiplier != 1)
                DrawFormatString(x + 630, y, minus, "敵出現間隔 %.0f%%短縮 / 回復なし", (1 - route.intervalMultiplier) * 100);
            else if (route.rangeMultiplier != 1)
                DrawFormatString(x + 630, y, minus, "プレイヤー射程 %.0f%%減少", (1 - route.rangeMultiplier) * 100);
            else if (route.enemyLimit)
                DrawFormatString(x + 630, y, minus, "終盤上限%d体 / %s", *route.enemyLimit,
                    route.entryHeal ? "攻撃補正なし" : "回復なし");
            y += 56;
        }

        if (m_selected)
            DrawFormatString(x, 666, GetColor(230,230,230), "選択: %s / 効果は次区間から有効",
                expedition::DefaultMap().Find(*m_selected).name.c_str());
        else
            DrawString(x, 666, "ルートを選択してください", GetColor(230,230,230));
        const auto color = GetColor(210, 230, 245);
        const auto& upgrades = m_state.Upgrades();
        int column = x + offerOffset;
        for (const auto& offer : expedition::offers)
        {
            const auto quote = m_state.Quote(offer.type);
            const auto reason = quote.unavailable;
            if (offer.type == expedition::Purchase::Shield)
                DrawFormatString(column, 775, color, "次区間のみ %d回防御", upgrades.shieldHits);
            else if (offer.type == expedition::Purchase::Armor)
                DrawFormatString(column, 775, color, "Lv.%d/%d  最大HP +%d/段階",
                    m_state.armorLevel, upgrades.armorLimit, upgrades.armorBonus);
            else if (offer.type == expedition::Purchase::Magic)
            {
                if (!m_state.magicLevel)
                    DrawFormatString(column, 775, color, "Lv.0 → 各区間開始時%d回", upgrades.magic.startHits);
                else if (m_state.magicLevel >= expedition::MagicRules::RechargeLevel)
                    DrawFormatString(column, 775, color, "Lv.%d  自動再付与あり", m_state.magicLevel);
                else if (m_state.magicLevel < upgrades.magicLimit)
                    DrawFormatString(column, 775, color, "Lv.%d → 無傷%d秒で再付与", m_state.magicLevel, upgrades.magic.seconds);
                else
                    DrawFormatString(column, 775, color, "Lv.%d  各区間開始時%d回", m_state.magicLevel, upgrades.magic.startHits);
            }
            else if (offer.type == expedition::Purchase::Interceptor)
                DrawString(column, 775, m_state.interceptor ? "Lv.1  自動迎撃中" : "Lv.0 → 最寄りの敵1体を攻撃", color);
            else if (offer.type == expedition::Purchase::Drive)
                DrawFormatString(column, 775, color, "Lv.%d  移動速度 +%d%%", m_state.driveLevel, upgrades.drivePercent);
            else
                DrawString(column, 775, "購入せず持ち越す", color);
            DrawFormatString(column, 808, reason ? GetColor(255, 160, 140) : color,
                "素材 %d個  %s", quote.cost, reason ? reason : "選択可");
            column += offerPitch;
        }
        const auto selected = m_state.Quote(m_choice);
        DrawFormatString(x, 855, GetColor(255, 212, 120), "所持素材 %d個    出発時に確定  %s    残り %d個",
            m_state.materials, selected.name, selected.balance);
        DrawString(x, 890, "装甲・魔導シールド・迎撃・駆動は次区間から遠征終了まで有効。装甲は回復なし。魔導シールドを先に消費。", color);
        m_ui.Draw();
    }
}