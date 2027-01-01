#include <DxLib.h>
#include <psapi.h>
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
import Scene.BaseCamp;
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

    /// <summary>野営地の実ロードを待つ。失敗時はタイトルを返す。</summary>
    std::shared_ptr<scene::SceneBase> LoadCamp(scene::SceneCmd cmd)
    {
        auto loading = std::get<scene::CmdReplace>(cmd).build();
        MouseStatus::CancelInput();
        const auto start = GetNowCount();
        for (;;)
        {
            Require(ProcessMessage() == 0 && GetNowCount() - start < 30000, "camp timeout");
            auto result = loading->Update();
            if (std::holds_alternative<std::monostate>(result)) continue;
            auto screen = std::get<scene::CmdReplace>(result).build();
            loading.reset();
            screen->Init();
            MouseStatus::ApplySample({0,0}, 0, true);
            return screen;
        }
    }

    /// <summary>実際のバックバッファを記録し、情報表示中の背面操作も検査する。</summary>
    void InspectCamp(scene::SceneBase& camp, bool probeSheets)
    {
        auto capture = [&](int x, int y, const char* file) {
            MouseStatus::ApplySample({x,y}, 0, true);
            Require(std::holds_alternative<std::monostate>(camp.Update()), "unexpected camp transition");
            ClearDrawScreen();
            camp.Draw();
            Require(SaveDrawScreenToPNG(0,0,1920,1080,file) == 0, "camp screenshot");
        };
        capture(0,0,"Camp.png");

        capture(1300,750,"Map.png");
        capture(480,300,"Caravan.png");
        Click(camp,480,300);
        capture(0,0,"CaravanInfo.png");
        if (probeSheets)
        {
            // 試験専用の最前面シートは (0,200) から80×90。パネル外の画素が更新されること。
            const auto sample = [] { return GetPixel(60,660); };
            const auto initial = sample();
            const auto start = GetNowCount();
            while (sample() == initial && GetNowCount() - start < 1500)
            {
                Require(ProcessMessage() == 0, "modal message pump");
                WaitTimer(16);
                camp.Draw();
            }
            Require(sample() != initial, "camp animation during modal");
        }
        Require(std::holds_alternative<std::monostate>(Click(camp,1300,750)), "modal map");
        Click(camp,960,660);
        capture(600,690,"Guard.png");
        Click(camp,600,690);
        capture(0,0,"GuardInfo.png");
        Require(std::holds_alternative<std::monostate>(Click(camp,70,70)), "modal title");
        Click(camp,960,660);
        Require(std::holds_alternative<std::monostate>(Click(camp,551*3,750)), "map right edge");
        Require(std::holds_alternative<std::monostate>(Click(camp,1300,276*3)), "map bottom edge");
        MouseStatus::ApplySample({1300,750}, MOUSE_INPUT_LEFT, true);
        camp.Update();
        MouseStatus::ApplySample({1300,750}, MOUSE_INPUT_LEFT, false);
        MouseStatus::ApplySample({1300,750}, 0, true);
        Require(std::holds_alternative<std::monostate>(camp.Update()), "focus return");
    }

    /// <summary>シーンごとのクリックを実際のハンドラへ送り、本番の攻略記録から分離する。</summary>
    void VerifyScenes(int expectedGraphs)
    {
        using gameSystem::AppCtx;
        AppCtx::Campaign() = campaign::CampaignSession(std::filesystem::absolute("ui-test-campaign.json"));
        Require(AppCtx::Campaign().StartNew(), "fixture save");
        auto title = std::make_shared<scene::Title>();
        Click(*title, 900, 825);
        Require(std::holds_alternative<std::monostate>(Click(*title, 900, 900)), "modal exit blocked");
        Click(*title, 1030, 590);
        AppCtx::Campaign().RecordClear("pilgrim");
        auto next = Click(*title, 900, 755);
        title.reset();
        auto camp = LoadCamp(next);
        Require(dynamic_cast<scene::BaseCamp*>(camp.get()) && AppCtx::Campaign().Progress().Cleared("pilgrim"), "continue camp");
        InspectCamp(*camp, expectedGraphs == 171);
        auto back = Click(*camp,70,70);
        camp.reset();
        title = std::dynamic_pointer_cast<scene::Title>(std::get<scene::CmdReplace>(back).build());
        Require(title != nullptr, "camp to title");
        Click(*title,900,825);
        next = Click(*title,800,590);
        title.reset();
        const int before = GetGraphNum();
        // デバイスメモリとは区別して、同じ新規開始地点でプロセスのPrivateUsageを記録する。
        const auto privateBytes = [] {
            PROCESS_MEMORY_COUNTERS_EX info{};
            Require(GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&info),
                sizeof(info)) != 0, "process memory");
            return static_cast<long long>(info.PrivateUsage);
        };
        const auto memoryBefore = privateBytes();
        camp = LoadCamp(next);
        Require(dynamic_cast<scene::BaseCamp*>(camp.get()) && AppCtx::Campaign().Progress().cleared.empty(), "new camp");
        const int baseline = GetGraphNum();
        std::cout << "Camp handles=" << baseline - before
                  << " private bytes delta=" << privateBytes() - memoryBefore << std::endl;
        Require(baseline - before == expectedGraphs, "camp loaded graph count");
        std::shared_ptr<scene::QuestSelect> quests;
        for (int i = 0; i <= 10; ++i)
        {
            Require(GetGraphNum() == baseline, "camp graph count");
            next = Click(*camp,415*3,227*3);
            quests = std::dynamic_pointer_cast<scene::QuestSelect>(std::get<scene::CmdReplace>(next).build());
            Require(quests != nullptr, "map to quest");
            camp.reset();
            Require(GetGraphNum() == before, "camp layers released");
            if (i == 10) break;
            next = Click(*quests,1040,800);
            quests.reset();
            camp = LoadCamp(next);
        }
        std::cout << "Camp graphs: " << baseline << " x 10, released " << expectedGraphs << " each\n";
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
        auto home = LoadCamp(Click(*result,1010,620));
        Require(dynamic_cast<scene::BaseCamp*>(home.get()), "result camp");
        // 1280×800では上下40pxが余白。表示先変更後、地図机の左上は(830,494)。
        const int surface = MakeScreen(1280,800,FALSE);
        Require(surface >= 0 && SetDrawScreen(surface) == 0, "camp resize");
        ClearDrawScreen();
        home->Draw();
        Require(SaveDrawScreenToPNG(0,0,1280,800,"Scaled.png") == 0, "scaled screenshot");
        Require(std::holds_alternative<std::monostate>(Click(*home,45,30)), "letterbox");
        Require(std::holds_alternative<std::monostate>(Click(*home,830,493)), "above map");
        Require(std::holds_alternative<scene::CmdReplace>(Click(*home,830,494)), "scaled map");
        Require(SetDrawScreen(DX_SCREEN_BACK) == 0 && DeleteGraph(surface) == 0, "restore screen");
        home.reset();
        result = std::make_shared<scene::Result>(scene::StageResult{}, carried);
        auto retry = Depart(Click(*result, 840, 620));
        Require(retry.materials == 0 && retry.Section() == 1, "retry");
    }
}

int main(int argc, char** argv) try
{
    // 100msの直前・境界・複数周回を整数マイクロ秒で検証する。
    for (int count : {16,32})
    {
        const scene::CampTiming timing{100,count};
        const long long cycle = 100000LL * count;
        Require(timing.Frame(0) == 0 && timing.Frame(99999) == 0 && timing.Frame(100000) == 1, "camp tick");
        Require(timing.Frame(cycle-1) == count-1 && timing.Frame(cycle) == 0, "camp loop");
        for (int fps : {30,60,120})
            for (int i = 0; i <= fps * 8; ++i)
                Require(timing.Frame(i * 1000000LL / fps) == (i * 10 / fps) % count, "camp clock");
    }
    VerifyCapture();
    VerifyPriority();
    VerifyLifetime();
    std::cout << "PASS: capture, priority, callback lifetime\n";
    const bool missing = argc == 2 && std::string(argv[1]) == "--camp-failure";
    const bool sheets = argc == 2 && std::string(argv[1]) == "--camp-sheets";
    if (missing || sheets || (argc == 2 && std::string(argv[1]) == "--scenes"))
    {
        gameSystem::Window::Init();
        SetAlwaysRunFlag(TRUE);
        SetWindowVisibleFlag(FALSE);
        Require(DxLib_Init() == 0, "DxLib init");
        SetDrawScreen(DX_SCREEN_BACK);
        gameSystem::AppCtx::Activate();
        try
        {
            if (missing)
            {
                gameSystem::AppCtx::Campaign() = campaign::CampaignSession(std::filesystem::absolute("ui-test-campaign.json"));
                auto title = LoadCamp(scene::BaseCamp::Start());
                Require(dynamic_cast<scene::Title*>(title.get()), "missing camp returns title");
                Require(std::holds_alternative<std::monostate>(title->Update()), "title remains usable");
                title->Draw();
                ScreenFlip();
            }
            else VerifyScenes(sheets ? 171 : 18);
        }
        catch (...)
        {
            gameSystem::AppCtx::Deactivate();
            DxLib_End();
            throw;
        }
        gameSystem::AppCtx::Deactivate();
        Require(GetASyncLoadNum() == 0, "pending loads");
        DxLib_End();
        std::cout << (missing ? "PASS: missing camp returns title\n" : "PASS: Title, BaseCamp, QuestSelect, Relay, Result and Retry\n");
    }
    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
