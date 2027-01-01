module;
#define NOMINMAX
#include <DxLib.h>
#include <json.hpp>
#include <algorithm>
#include <format>
#include <stdexcept>

module Scene.BaseCamp;
import Scene.LoadingScene;
import Scene.Title;
import Scene.QuestSelect;
import Asset.Graph;
import Asset.Animation;
import MyLib.File.FileSystem;
import MyLib.MouseStatus;
import MyLib.Shape.Rect;
import UI.Button;
import Quest.QuestCatalog;
import Quest.QuestText;
import Object.PlayerAttackConfig;

namespace scene
{
    using gameSystem::AppCtx;

    namespace
    {
        // DxLibのマウス位置はウィンドウ倍率反映済みの描画座標。16:9の外側は入力対象外。
        struct View
        {
            int left, top, width, height;

            /// <summary>描画先に内接する16:9の表示領域を求める。</summary>
            /// <returns>余白を除いた左上と表示寸法（px）。</returns>
            static View Current()
            {
                int w = 0, h = 0;
                // 3.24f の GetDrawScreenSize は MakeScreen 使用時にも本体解像度を返す。
                const int screen = GetDrawScreen();
                if (screen >= 0) GetGraphSize(screen, &w, &h);
                else GetDrawScreenSize(&w, &h);
                const int unit = std::min(w / 16, h / 9);
                return {(w - unit * 16) / 2, (h - unit * 9) / 2, unit * 16, unit * 9};
            }

            /// <summary>元の入力を変更せず、内部画素へ切り捨て変換する。</summary>
            /// <returns>表示領域外の位置は両軸とも -1。</returns>
            input::PointerFrame Pointer() const
            {
                auto frame = input::MouseStatus::Current();
                const int x = frame.position.x - left, y = frame.position.y - top;
                if (x < 0 || y < 0 || x >= width || y >= height) frame.position = {-1,-1};
                else frame.position = {x * 640 / width, y * 360 / height};
                return frame;
            }

            void Box(int x, int y, int w, int h, unsigned color) const
            {
                DrawBox(left + x * width / 640, top + y * height / 360,
                    left + (x+w) * width / 640, top + (y+h) * height / 360, color, TRUE);
            }

            // ラベルは表示先で描き、背景画像の拡大による文字の劣化を避ける。
            void Label(int x, int y, const std::string& text, unsigned color = 0xffedc7) const
            {
                const double scale = 9.0 * height / (360 * GetFontSize());
                const int half = int(GetDrawStringWidth(text.c_str(), int(text.size())) * scale / 2);
                DrawExtendString(left + x * width / 640 - half, top + y * height / 360,
                    scale, scale, text.c_str(), color);
            }
        };
    }

    CmdReplace BaseCamp::Start()
    {
        return CmdReplace{ [] {
            return std::make_shared<LoadingScene>(LoadPolicy::DONE | LoadPolicy::RETURN_TITLE, [] {
                auto camp = std::make_shared<BaseCamp>();
                auto& assets = AppCtx::AssetMgr();
                for (const auto& layer : camp->m_layers)
                {
                    if (layer.Animated())
                    {
                        // 分割数は非同期登録後の実画像から取得し、定義との不一致を検出する。
                        asset::AnimationDef def{};
                        def.name = layer.key;
                        def.startFrame = 0;
                        def.endFrame = 0;
                        def.animationSpeed = 1000.f / layer.timing.frameMs;
                        assets.Fetch<asset::Animation>()->CreateAnim(def);
                        assets.LoadAsync<asset::Animation>(layer.key, layer.file, layer.width, layer.height);
                    }
                    else assets.LoadAsync<asset::Graph>(layer.key, layer.file);
                }
                return camp;
            });
        } };
    }

    void BaseCamp::ConfigureLayers()
    {
        auto& files = AppCtx::FileSystem();
        const auto animation = files.jsonIO.Load(files.GetDataDir() / "BaseCamp_Animation");
        const auto& tracks = animation.at("tracks");
        const auto number = [](const nlohmann::json& value, int low, int high) {
            if (!value.is_number_integer() || value < low || value > high)
                throw std::runtime_error("BaseCamp: invalid animation integer");
            return value.get<int>();
        };
        const int frameMs = number(animation.at("frameMs"), 1, 60000);
        if (!tracks.is_object() || tracks.size() != 7)
            throw std::runtime_error("BaseCamp: expected seven environment tracks");
        for (const auto id : {"Flame","Sparks","Firelight","Core","CaravanLight","TentLight","MapLight"})
            if (!tracks.contains(id)) throw std::runtime_error("BaseCamp: missing environment track");

        int found = 0;
        for (auto& entry : m_layers)
        {
            const auto& id = entry.id;
            if (!tracks.contains(id)) continue;

            ++found;
            const auto& track = tracks.at(id);
            const int frames = number(track.at("frames"), 2, 256);
            // sheet 未指定は v0.2 静止層。指定後の欠落や不正は静止画で隠さない。
            if (!track.contains("sheet"))
            {
                if (track.size() != 1) throw std::runtime_error("BaseCamp: incomplete sheet");
                continue;
            }
            const auto& sheet = track.at("sheet");
            const auto name = sheet.at("file").get<std::string>();
            if (name.find_first_of("/\\:") != std::string::npos || !name.ends_with(".png"))
                throw std::runtime_error("BaseCamp: invalid sheet name");
            entry.file = "BaseCamp/Sheets/" + name;
            entry.x = number(sheet.at("x"), 0, 639);
            entry.y = number(sheet.at("y"), 0, 359);
            entry.width = number(sheet.at("width"), 1, 640 - entry.x);
            entry.height = number(sheet.at("height"), 1, 360 - entry.y);
            entry.timing = {frameMs, frames};

            // DivisionGraph は端数を切り捨てるので、分割前に余りと総数を検査する。
            int w = 0, h = 0;
            const auto path = files.Resolve("assets://" + entry.file).string();
            if (GetImageSize_File(path.c_str(), &w, &h) < 0 || w <= 0 || h <= 0 ||
                w % entry.width || h % entry.height || 1LL * (w / entry.width) * (h / entry.height) != frames)
                throw std::runtime_error("BaseCamp: sheet grid mismatch " + name);
        }
        if (found != 7) throw std::runtime_error("BaseCamp: layout missing environment layer");
        const auto& flame = tracks.at("Flame");
        const auto& light = tracks.at("Firelight");
        if (flame.at("frames") != light.at("frames") || flame.contains("sheet") != light.contains("sheet"))
            throw std::runtime_error("BaseCamp: Flame and Firelight must share a cycle");
    }

    BaseCamp::BaseCamp()
    {
        auto& files = AppCtx::FileSystem();
        const auto layout = files.jsonIO.Load(files.GetDataDir() / "BaseCamp_Layout");
        if (layout.at("Canvas") != nlohmann::json::array({640,360}) || layout.at("Layers").size() != 18)
            throw std::runtime_error("BaseCamp: unexpected canvas or layers");
        m_layers.resize(18);
        for (const auto& layer : layout.at("Layers"))
        {
            auto& entry = m_layers.at(layer.at("DrawOrder").get<size_t>());
            const auto id = layer.at("ID").get<std::string>();
            const auto file = layer.at("File").get<std::string>();
            if (!entry.id.empty() || file.find("..") != std::string::npos || !file.starts_with("Layers/"))
                throw std::runtime_error("BaseCamp: invalid layer");
            if (id.empty() || std::any_of(m_layers.begin(), m_layers.end(),
                [&](const auto& other) { return other.id == id; }))
                throw std::runtime_error("BaseCamp: duplicate or empty layer ID");
            entry.id = id;
            entry.key = "BaseCamp/" + id;
            entry.file = "BaseCamp/" + file;
        }
        ConfigureLayers();
        const auto attack = combat::PlayerAttackConfig::FromJson(files.jsonIO.Load(files.GetDataDir() / "PlayerAttackConfig"));
        m_attack = std::format("攻撃力 {:g}    射程 {:g} u    攻撃間隔 {:g} 秒", attack.Damage, attack.Range, attack.Interval);
        // 出発前には遠征中の実HPは存在しないため、依頼ごとの開始値を表示する。
        m_health.resize(quest::AvailableQuests.size());
        for (const auto& [id, entry] : quest::AvailableQuests)
        {
            const auto config = quest::FindQuest(id);
            m_health.at(entry.displayOrder) = std::format("{}    HP {:g} / {:g}",
                quest::DisplayText(config.name), config.initialHealth, config.maxHealth);
        }

        const auto add = [this](int x, int y, int w, int h, Action action) {
            // Rectの両端包含を、整数画素の右下排他に合わせる。
            ui::ButtonDef def("", shape::Rect{{float(x),float(y)}, {float(w-1),float(h-1)}}, 0);
            def.onReleased = [this, action] { m_request = action; };
            return m_ui.Create<ui::Button>(&def);
        };
        for (const auto& target : layout.at("Targets"))
        {
            const auto id = target.at("ID").get<std::string>();
            Action action;
            std::string label;
            if (id == "Caravan") { action = Action::Caravan; label = "キャラバン"; }
            else if (id == "Guard") { action = Action::Guard; label = "護衛者情報"; }
            else if (id == "MapTable") { action = Action::Map; label = "依頼一覧"; }
            else throw std::runtime_error("BaseCamp: unknown target");
            const auto& hit = target.at("HitRect");
            const auto& tip = target.at("TooltipPosition");
            auto key = add(hit.at("X"), hit.at("Y"), hit.at("Width"), hit.at("Height"), action);
            m_targets.push_back({key, label, tip.at("X"), tip.at("Y")});
        }
        add(12, 12, 80, 20, Action::Back);
        m_close = add(280, 212, 80, 20, Action::Close);
        auto* close = m_ui.GetElement(m_close);
        close->SetLayer(1);
        close->SetVisible(false);
    }

    BaseCamp::~BaseCamp()
    {
        for (const auto& layer : m_layers)
        {
            if (layer.Animated()) AppCtx::AssetMgr().Fetch<asset::Animation>()->DeleteAnim(layer.key);
            else AppCtx::AssetMgr().DeleteHandle<asset::Graph>(layer.key);
        }
    }

    void BaseCamp::Init()
    {
        m_startedUs = GetNowHiPerformanceCount();
        for (const auto& layer : m_layers)
        {
            if (layer.Animated())
            {
                auto [frames, def] = AppCtx::AssetMgr().Fetch<asset::Animation>()->GetAnim(layer.key);
                if (frames && def.endFrame == layer.timing.frames) continue;
                ErrorLogFmtAdd("BaseCamp: invalid animation %s", layer.file.c_str());
                m_invalid = true;
                return;
            }
            int w = 0, h = 0;
            const int handle = AppCtx::AssetMgr().Fetch<asset::Graph>()->GetHandle(layer.key);
            if (handle < 0 || GetGraphSize(handle, &w, &h) < 0 || w != 640 || h != 360)
            {
                ErrorLogFmtAdd("BaseCamp: invalid layer %s", layer.file.c_str());
                m_invalid = true;
                return;
            }
        }
    }

    SceneCmd BaseCamp::Update()
    {
        if (!m_invalid) m_ui.Update(View::Current().Pointer());
        if (m_invalid || m_request == Action::Back) return CmdReplace{ [] { return std::make_shared<Title>(); } };
        if (m_request == Action::Map) return CmdReplace{ [] { return std::make_shared<QuestSelect>(); } };
        if (m_request != Action::None)
        {
            const bool open = m_request != Action::Close;
            m_panel = open ? m_request : Action::None;
            m_ui.GetElement(m_close)->SetVisible(open);
            if (open) m_ui.SetModalLayer(1);
            else m_ui.SetModalLayer(std::nullopt);
            m_request = Action::None;
        }
        return std::monostate{};
    }

    void BaseCamp::Draw()
    {
        if (m_invalid) return;
        const auto view = View::Current();
        const int previous = GetDrawMode();
        SetDrawMode(DX_DRAWMODE_NEAREST);
        // 一度だけ採時して全層を同期。情報表示中も描画時刻から同じ周期で再生する。
        const auto elapsed = GetNowHiPerformanceCount() - m_startedUs;
        for (const auto& layer : m_layers)
        {
            int handle = -1;
            if (layer.Animated())
            {
                // 配列は描画時だけ借用し、シーンやフレームを越えて保持しない。
                const auto [frames, def] = AppCtx::AssetMgr().Fetch<asset::Animation>()->GetAnim(layer.key);
                if (!frames || def.endFrame != layer.timing.frames) continue;
                handle = frames[layer.timing.Frame(elapsed)];
            }
            else handle = AppCtx::AssetMgr().Fetch<asset::Graph>()->GetHandle(layer.key);
            DrawExtendGraph(view.left + layer.x * view.width / 640, view.top + layer.y * view.height / 360,
                view.left + (layer.x + layer.width) * view.width / 640,
                view.top + (layer.y + layer.height) * view.height / 360, handle, TRUE);
        }
        SetDrawMode(previous);
        view.Box(12,12,80,20,0x222034);
        view.Label(52,17,"タイトルへ");
        if (m_panel == Action::None)
        {
            // F1-S04でもこの判定結果を使う。通常のButtonの矩形は描かない。
            for (const auto& target : m_targets)
            {
                const auto* button = static_cast<ui::Button*>(m_ui.GetElement(target.id));
                if (!button->IsHovered()) continue;
                view.Box(target.x-43,target.y-20,86,20,0x222034);
                view.Label(target.x,target.y-15,target.label,0xffcc77);
                view.Label(target.x,target.y,"▼",0xffcc77);
            }
            return;
        }

        view.Box(168,110,304,134,0xbc9058);
        view.Box(169,111,302,132,0x201e2c);
        if (m_panel == Action::Guard)
        {
            view.Label(320,132,"護衛者情報　／　基礎能力",0xffcc77);
            view.Label(320,170,m_attack);
        }
        else
        {
            view.Label(320,132,"キャラバン　／　依頼開始時",0xffcc77);
            int y = 158;
            for (const auto& line : m_health) { view.Label(320,y,line); y += 18; }
        }
        view.Box(280,212,80,20,0x524053);
        view.Label(320,217,"閉じる");
    }
}
