module;
#include <Dxlib.h>
#include <filesystem>

module GameSystem.Execution;

import GameSystem.Library;
import GameSystem.Window;
import AppContext;
import MyLib.KeyStatus;
import Scene.SceneManager;

namespace fs = std::filesystem;

namespace gameSystem
{
    Execution::Execution()
    {
        AppCtx::Activate();

        // 開発ツリーのビルド出力だけを同期する。単体起動時は exe 隣の resources を使い、
        // 無関係な上位フォルダから同名の素材を取り込まない。
        const auto projectDir = AppCtx::FileSystem().GetExeDir().parent_path().parent_path();
        if (fs::is_regular_file(projectDir / "2DGameSample.sln"))
        {
            AppCtx::FileSystem().CopyDir(projectDir / "resources", AppCtx::FileSystem().GetResourcesDir());
        }

        //ゲーム実行に必要なクラスのインスタンスを生成、初期化
        Window::Init();
        m_library = std::make_unique<Library>();
        m_scene = std::make_unique<scene::SceneManager>();
    }

    Execution::~Execution()
    {
        m_scene.reset();
        AppCtx::Deactivate();
    }

    int Execution::Run()
    {
        //ライブラリ初期化
        if (!m_library->InitSuccess())
        {
            return -1;
        }

        //ゲームループ
        m_scene->GameLoop();

        // ここではシーンとDxLibが生存中。メモリー診断はmainで設定したCRT終了時検査に任せる。
        // 初期化失敗(-1)と区別し、ゲームループ終了を返す。
        return 0;
    }
}
