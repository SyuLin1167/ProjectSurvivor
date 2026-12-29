module;
#include "../PendingGraphs.h"
#include <format>
#include <filesystem>
#include <memory>
#include <utility>
#include <limits>

module Asset.DivisionGraph;

import MyLib.Loading.LoadingContext;
import AppContext;

namespace asset
{
    DivisionGraph::~DivisionGraph()
    {
        for (const auto& entry : m_handles)
            for (int handle : entry.second.handle) DeleteGraph(handle);
    }

    void DivisionGraph::CreateHandle(std::string handleName, std::string graphName)
    {
        Load(handleName, graphName, false);
    }

    void DivisionGraph::CreateHandleAsync(std::string handleName, std::string graphName)
    {
        Load(handleName, graphName, true);
    }

    void DivisionGraph::Load(const std::string& name, const std::string& file, bool async)
    {
        auto* loading = async ? task::LoadingContext::Get() : nullptr;
        const auto path = gameSystem::AppCtx::FileSystem().Resolve(std::format("assets://{}", file)).string();
        const auto fail = [&]() {
            ErrorLogFmtAdd("DivisionGraph load failed: %s", file.c_str());
            if (loading) loading->ReportFailure("DivisionGraph load failed: " + file);
        };

        int width = 0, height = 0;
        if (m_divW <= 0 || m_divH <= 0 || GetImageSize_File(path.c_str(), &width, &height) < 0)
            return fail();
        const int cols = width / m_divW;
        const int rows = height / m_divH;
        if (cols <= 0 || rows <= 0 || cols > (std::numeric_limits<int>::max)() / rows) return fail();
        const int count = cols * rows;
        auto pending = std::make_shared<asset_detail::PendingGraphs>(count);
        if (LoadDivGraph(path.c_str(), count, cols, rows, m_divW, m_divH, pending->handles.data()) < 0)
            return fail();

        // 登録枠の確保が失敗しても旧画像と一時所有を維持する。交換後は旧画像だけが回収対象。
        auto commit = [this, name, pending]() {
            auto& entry = m_handles.try_emplace(name).first->second;
            entry.handle.swap(pending->handles);
        };
        if (loading)
        {
            loading->AddGraphTask([pending]() { return pending->Ready(false); }, std::move(commit));
            return;
        }
        if (pending->Ready(true)) commit();
    }

    void DivisionGraph::DeleteHandle(std::string name)
    {
        auto it = m_handles.find(name);
        if (it == m_handles.end()) return;
        for (int handle : it->second.handle) DeleteGraph(handle);
        m_handles.erase(it);
    }
}
