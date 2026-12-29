#pragma once
#include <DxLib.h>
#include <stdexcept>
#include <vector>

namespace asset_detail
{
    /// <summary>通常画像と分割画像を登録まで一時所有する。生成・確認・破棄はメインスレッドに限定する。</summary>
    struct PendingGraphs final
    {
        /// <summary>取得後に所有者の確保が失敗しないよう、先に全枠を用意する。</summary>
        /// <param name="count">取得する画像数。</param>
        explicit PendingGraphs(int count) : handles(count, -1) {}
        PendingGraphs(const PendingGraphs&) = delete;
        PendingGraphs& operator=(const PendingGraphs&) = delete;

        /// <summary>未登録の画像だけを回収する。DxLib内部の読み込みが終わるまで削除しない。</summary>
        ~PendingGraphs()
        {
            for (int handle : handles)
            {
                if (handle < 0) continue;
                WaitHandleASyncLoad(handle);
                // 非同期失敗時に DxLib が既に無効化したハンドルは削除しない。
                if (CheckHandleASyncLoad(handle) == FALSE) DeleteGraph(handle);
            }
        }

        /// <summary>全枠の完了と成功を区別し、失敗時は登録を止める。</summary>
        /// <param name="wait">同期呼び出しでは完了まで待つ。</param>
        /// <returns>全画像が利用可能なら真。処理中なら偽。</returns>
        bool Ready(bool wait) const
        {
            for (int handle : handles)
            {
                if (handle < 0) throw std::runtime_error("Invalid graph handle");
                if (wait) WaitHandleASyncLoad(handle);
                const int state = CheckHandleASyncLoad(handle);
                if (state == TRUE) return false;
                if (state != FALSE || GetHandleASyncLoadResult(handle) < 0)
                    throw std::runtime_error("Graph loading failed");
            }
            return true;
        }

        std::vector<int> handles;
    };
}
