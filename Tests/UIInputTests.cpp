#include <DxLib.h>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

import UI.UIManager;
import UI.Button;
import MyLib.Shape.Rect;
import MyLib.MouseStatus;
import Scene.SceneBase;
import Scene.Title;
import Scene.Play;
import GameSystem.FrameRate;
import Scene.QuestSelect;
import Scene.Relay;
import Scene.Result;
import Scene.StageState;
import Expedition.ExpeditionState;
import Quest.QuestCatalog;
import AppContext;
import GameSystem.Window;

namespace
{
    using input::MouseStatus;
    using namespace ui;

    void Require(bool condition, const char* label)
    {
        if (!condition) throw std::runtime_error(label);
    }

    /// <summary>実際のボタン状態遷移を通し、フレームごとに一度だけ配送する。</summary>
    void Frame(UIManager& ui, bool down, int x = 15, bool active = true)
    {
        MouseStatus::ApplySample({ x, 15 }, down ? MOUSE_INPUT_LEFT : 0, active);
        ui.Update();
    }

    Button& At(UIManager& ui, UIElementID id)
    {
        return dynamic_cast<Button&>(*ui.GetElement(id));
    }

    /// <summary>外側の解放、入力境界、表示切替後に押下履歴が残らないことを検査する。</summary>
    void VerifyCapture()
    {
        UIManager ui;
        int clicks = 0, releases = 0;
        ButtonDef def("test", shape::Rect{ {10,10}, {30,30} }, 0);
        const auto id = ui.Create<Button>(&def);
        auto& b = At(ui, id);
        b.SetOnClicked([&] { ++clicks; });
        b.SetOnReleased([&] { ++releases; });
        Require(b.HitTest({15,15}), "initial bounds");
        b.SetPosition({50,10});
        b.SetSize({10,10});
        Require(!b.HitTest({15,15}) && b.HitTest({55,15}) && !b.HitTest({65,15}), "moved bounds");
        b.SetPosition({10,10});
        b.SetSelected(true);
        Frame(ui, false);
        Require(b.IsHovered(), "hover");
        Frame(ui, true);
        ui.Update();
        Frame(ui, true);
        Require(b.IsPressed() && clicks == 1 && releases == 0, "one press");
        Frame(ui, false);
        ui.Update();
        Require(!b.IsPressed() && releases == 1, "one release");
        Frame(ui, true);
        Frame(ui, false, 80);
        Require(!b.IsHovered() && !b.IsPressed() && b.IsSelected(), "selection independent");
        Frame(ui, true, 80);
        Frame(ui, false);
        Frame(ui, true);
        b.SetEnabled(false);
        b.SetEnabled(true);
        Frame(ui, false);
        Frame(ui, true);
        b.SetVisible(false);
        b.SetVisible(true);
        Frame(ui, false);
        Frame(ui, true);
        Frame(ui, true, 15, false);
        Frame(ui, true);
        Frame(ui, false);
        Require(releases == 1, "outside, disabled, hidden, focus");
        Frame(ui, true);
        MouseStatus::CancelInput();
        UIManager overlay;
        const auto top = overlay.Create<Button>(&def);
        At(overlay, top).SetOnReleased([&] { ++releases; });
        Frame(overlay, true);
        Frame(overlay, false);
        MouseStatus::CancelInput();
        Frame(ui, false);
        Require(!b.IsPressed() && releases == 1, "transition and resume");
        Frame(ui, true);
        Frame(ui, false);
        Require(releases == 2, "fresh input");
    }

    /// <summary>実描画を記録に置き換え、入力との前後関係を検査する。</summary>
    struct Probe final : Button
    {
        Probe(const ButtonDef* def, int n, std::vector<int>& log) : Button(def), number(n), order(log) {}
        void Draw() override { order.push_back(number); }
        int number;
        std::vector<int>& order;
    };

    void VerifyPriority()
    {
        std::vector<int> order;
        int a = 0, b = 0;
        UIManager ui;
        ButtonDef def("test", shape::Rect{ {0,0}, {40,40} }, 0);
        const auto back = ui.Create<Probe>(&def, 1, order);
        const auto front = ui.Create<Probe>(&def, 2, order);
        At(ui, back).SetOnReleased([&] { ++a; });
        At(ui, front).SetOnReleased([&] { ++b; });
        ui.Draw();
        Frame(ui, true);
        Frame(ui, false);
        Require(order == std::vector<int>{1,2} && !a && b == 1, "creation order");
        At(ui, front).SetEnabled(false);
        Frame(ui, true);
        Frame(ui, false);
        Require(!a, "disabled blocks back");
        At(ui, front).SetVisible(false);
        Frame(ui, true);
        Frame(ui, false);
        At(ui, front).SetVisible(true);
        At(ui, front).SetInputTransparent(true);
        Frame(ui, true);
        Frame(ui, false);
        Require(a == 2, "hidden and transparent");
        Frame(ui, true);
        ui.SetModalLayer(5);
        Frame(ui, false);
        Frame(ui, true);
        Frame(ui, false);
        At(ui, back).SetLayer(5);
        Frame(ui, true);
        Frame(ui, false);
        Require(a == 3, "modal boundary");
        At(ui, front).SetEnabled(true);
        At(ui, front).SetInputTransparent(false);
        order.clear();
        ui.Draw();
        Require(order == std::vector<int>{2,1}, "layer order");
        Frame(ui, true);
        At(ui, front).SetLayer(6);
        Frame(ui, false);
        Require(a == 3 && b == 1, "other button came forward");
    }

    /// <summary>イベント中の削除、世代交代、Clearによる未発火イベントの失効を確認する。</summary>
    void VerifyLifetime()
    {
        UIManager ui;
        ButtonDef def("test", shape::Rect{ {0,0}, {40,40} }, 0);
        auto first = ui.Create<Button>(&def);
        int count = 0;
        At(ui, first).SetOnReleased([&] { ++count; });
        Frame(ui, true);
        ui.Destroy(first);
        auto second = ui.Create<Button>(&def);
        Require(!ui.GetElement(first) && first.index == second.index && first.generation != second.generation, "reuse");
        At(ui, second).SetOnReleased([&] { ++count; });
        Frame(ui, false);
        At(ui, second).SetOnMouseHover([&] {
            ui.Clear();
            At(ui, ui.Create<Button>(&def)).SetOnClicked([&] { ++count; });
        });
        At(ui, second).SetOnClicked([&] { ++count; });
        Frame(ui, true);
        Frame(ui, false);
        Require(!count, "stale dispatch");
        ui.Clear();
        auto other = ui.Create<Button>(&def);
        auto self = ui.Create<Button>(&def);
        At(ui, self).SetOnReleased([&] {
            ui.Destroy(other);
            ui.Destroy(self);
            ++count;
        });
        Frame(ui, true);
        Frame(ui, false);
        Require(count == 1 && !ui.GetElement(self) && !ui.GetElement(other), "callback destruction");
    }

    /// <summary>押下・保持中には遷移させず、解放フレームの要求を返す。</summary>
    scene::SceneCmd Click(scene::SceneBase& screen, int x, int y)
    {
        for (int i = 0; i < 2; ++i)
        {
            MouseStatus::ApplySample({x,y}, MOUSE_INPUT_LEFT, true);
            Require(std::holds_alternative<std::monostate>(screen.Update()), "premature transition");
        }
        MouseStatus::ApplySample({x,y}, 0, true);
        return screen.Update();
    }

    /// <summary>ロード完了を待ち、実際の初期化・描画後の遠征値を返す。</summary>
    expedition::ExpeditionState Depart(scene::SceneCmd cmd)
    {
        auto loading = std::get<scene::CmdReplace>(cmd).build();
        MouseStatus::CancelInput();
        MouseStatus::ApplySample({0,0}, 0, true);
        const auto start = GetNowCount();
        for (;;)
        {
            Require(ProcessMessage() == 0 && GetNowCount() - start < 30000, "loading timeout");
            gameSystem::FrameRate::CalcFrameRate(true);
            auto result = loading->Update();
            if (std::holds_alternative<std::monostate>(result)) continue;
            auto play = std::dynamic_pointer_cast<scene::Play>(std::get<scene::CmdReplace>(result).build());
            Require(play != nullptr, "play expected");
            loading.reset();
            play->Init();
            play->Draw();
            ScreenFlip();
            return play->Snapshot();
        }
    }

    /// <summary>シーンごとのクリックを実際のハンドラへ送り、本番の攻略記録から分離する。</summary>
    void VerifyScenes()
    {
        using gameSystem::AppCtx;
        AppCtx::Campaign() = campaign::CampaignSession(std::filesystem::absolute("ui-test-campaign.json"));
        Require(AppCtx::Campaign().StartNew(), "fixture save");
        auto title = std::make_shared<scene::Title>();
        Click(*title, 900, 825);
        Require(std::holds_alternative<std::monostate>(Click(*title, 900, 900)), "modal exit blocked");
        Click(*title, 1030, 590);
        auto next = Click(*title, 900, 755);
        auto quests = std::dynamic_pointer_cast<scene::QuestSelect>(std::get<scene::CmdReplace>(next).build());
        Require(quests != nullptr, "continue");
        title.reset();
        Click(*quests, 800, 485);
        Require(std::holds_alternative<std::monostate>(Click(*quests, 810, 800)), "locked quest");
        Click(*quests, 800, 420);
        auto state = Depart(Click(*quests, 810, 800));
        Require(state.quest.id == "pilgrim", "selected quest");
        state.materials = 4;
        const int expected = state.Quote(expedition::Purchase::Shield).balance;
        auto relay = std::make_shared<scene::Relay>(state);
        Click(*relay, 550, 450);
        Click(*relay, 150, 735);
        Click(*relay, 150, 735);
        Require(relay->State().materials == 4, "no debit before departure");
        auto depart = Click(*relay, 600, 950);
        Require(std::holds_alternative<std::monostate>(relay->Update()), "single departure");
        auto carried = Depart(std::move(depart));
        Require(carried.materials == expected && carried.Section() == 2, "one purchase");
        auto result = std::make_shared<scene::Result>(scene::StageResult{}, carried);
        auto retry = Depart(Click(*result, 840, 620));
        Require(retry.materials == 0 && retry.Section() == 1, "retry");
    }
}

int main(int argc, char** argv) try
{
    VerifyCapture();
    VerifyPriority();
    VerifyLifetime();
    std::cout << "PASS: capture, priority, callback lifetime\n";
    if (argc == 2 && std::string(argv[1]) == "--scenes")
    {
        gameSystem::Window::Init();
        SetAlwaysRunFlag(TRUE);
        SetWindowVisibleFlag(FALSE);
        Require(DxLib_Init() == 0, "DxLib init");
        SetDrawScreen(DX_SCREEN_BACK);
        gameSystem::AppCtx::Activate();
        try { VerifyScenes(); }
        catch (...)
        {
            gameSystem::AppCtx::Deactivate();
            DxLib_End();
            throw;
        }
        gameSystem::AppCtx::Deactivate();
        Require(GetASyncLoadNum() == 0, "pending loads");
        DxLib_End();
        std::cout << "PASS: Title, QuestSelect, Relay, Result and Retry\n";
    }
    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
