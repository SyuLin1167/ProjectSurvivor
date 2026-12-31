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
                for (const auto& file : camp->m_layers)
                    AppCtx::AssetMgr().LoadAsync<asset::Graph>(file, file);
                return camp;
            });
        } };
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
            auto& path = m_layers.at(layer.at("DrawOrder").get<size_t>());
            const auto file = layer.at("File").get<std::string>();
            if (!path.empty() || file.find("..") != std::string::npos || !file.starts_with("Layers/"))
                throw std::runtime_error("BaseCamp: invalid layer");
            path = "BaseCamp/" + file;
        }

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
        for (const auto& file : m_layers) AppCtx::AssetMgr().DeleteHandle<asset::Graph>(file);
    }

    void BaseCamp::Init()
    {
        for (const auto& file : m_layers)
        {
            int w = 0, h = 0;
            const int handle = AppCtx::AssetMgr().Fetch<asset::Graph>()->GetHandle(file);
            if (handle < 0 || GetGraphSize(handle, &w, &h) < 0 || w != 640 || h != 360)
            {
                ErrorLogFmtAdd("BaseCamp: invalid layer %s", file.c_str());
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
        for (const auto& file : m_layers)
            DrawExtendGraph(view.left, view.top, view.left + view.width, view.top + view.height,
                AppCtx::AssetMgr().Fetch<asset::Graph>()->GetHandle(file), TRUE);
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
