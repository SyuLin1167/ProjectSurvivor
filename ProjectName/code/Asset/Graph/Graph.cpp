module;
#include "../PendingGraphs.h"
#include <format>
#include <filesystem>
#include <memory>
#include <utility>

module Asset.Graph;

import MyLib.Loading.LoadingContext;
import AppContext;

namespace asset
{
    Graph::Graph() = default;

    Graph::~Graph()
    {
        for (const auto& entry : handles) DeleteGraph(entry.second);
    }

    void Graph::CreateHandle(std::string handleName, std::string graphName)
    {
        Load(handleName, graphName, false);
    }

    void Graph::CreateHandleAsync(std::string handleName, std::string graphName)
    {
        Load(handleName, graphName, true);
    }

    void Graph::Load(const std::string& name, const std::string& file, bool async)
    {
        auto* loading = async ? task::LoadingContext::Get() : nullptr;
        const auto path = gameSystem::AppCtx::FileSystem().Resolve(std::format("assets://{}", file)).string();
        const auto fail = [&]() {
            ErrorLogFmtAdd("Graph load failed: %s", file.c_str());
            if (loading) loading->ReportFailure("Graph load failed: " + file);
        };

        auto pending = std::make_shared<asset_detail::PendingGraphs>(1);
        pending->handles.front() = LoadGraph(path.c_str());
        if (pending->handles.front() < 0) return fail();

        // 登録枠の確保が失敗しても旧画像と一時所有を維持する。交換後は旧画像だけが回収対象。
        auto commit = [this, name, pending]() {
            auto& entry = handles.try_emplace(name, -1).first->second;
            std::swap(entry, pending->handles.front());
        };
        if (loading)
        {
            loading->AddGraphTask([pending]() { return pending->Ready(false); }, std::move(commit));
            return;
        }
        if (pending->Ready(true)) commit();
    }

    void Graph::DeleteHandle(std::string name)
    {
        auto it = handles.find(name);
        if (it == handles.end()) return;
        DeleteGraph(it->second);
        handles.erase(it);
    }
}
