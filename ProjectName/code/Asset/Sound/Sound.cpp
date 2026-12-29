module;
#include <DxLib.h>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <utility>

module Asset.Sound;
import MyLib.Loading.LoadingContext;
import AppContext;

namespace
{
    /// <summary>登録前の音声、交換後は旧音声を所有する。メインスレッドだけで扱う。</summary>
    struct PendingSound final
    {
        PendingSound() = default;
        PendingSound(const PendingSound&) = delete;
        PendingSound& operator=(const PendingSound&) = delete;

        ~PendingSound()
        {
            if (handle < 0) return;
            WaitHandleASyncLoad(handle);
            // 非同期失敗でDxLib自身が無効化した番号は再削除しない。
            if (CheckHandleASyncLoad(handle) == FALSE) DeleteSoundMem(handle);
        }

        /// <summary>完了と成功を別々に判定し、失敗時は登録処理へ進ませない。</summary>
        /// <returns>処理中なら偽、成功なら真。</returns>
        bool Ready() const
        {
            const int state = CheckHandleASyncLoad(handle);
            if (state == TRUE) return false;
            if (state != FALSE || GetHandleASyncLoadResult(handle) < 0)
                throw std::runtime_error("Sound load failed: " + definition.name);
            return true;
        }

        int handle = -1;
        asset::SoundDef definition{};
    };
}

namespace asset
{
    Sound::~Sound()
    {
        for (const auto& entry : m_sounds)
            if (entry.second.handle >= 0) DeleteSoundMem(entry.second.handle);
    }

    void Sound::CreateHandle(std::string soundName, std::string fileName)
    {
        Load(soundName, fileName, false);
    }

    void Sound::CreateHandleAsync(std::string soundName, std::string fileName)
    {
        Load(soundName, fileName, true);
    }

    void Sound::Load(const std::string& name, const std::string& file, bool async, const SoundDef* definition)
    {
        auto* loading = async ? task::LoadingContext::Get() : nullptr;
        auto pending = std::make_shared<PendingSound>();
        pending->definition = definition ? *definition : GetSound(name).soundDef;
        pending->definition.name = name;

        // 従来どおりSEを優先し、同期呼び出しはSEの開始失敗時にもBGMを試す。
        const auto se = gameSystem::AppCtx::FileSystem().Resolve("assets://Sounds/SE/" + file);
        const bool hasSe = std::filesystem::exists(se);
        if (hasSe) pending->handle = LoadSoundMem(se.string().c_str());
        if (!hasSe || (!async && pending->handle < 0))
        {
            const auto bgm = gameSystem::AppCtx::FileSystem().Resolve("assets://Sounds/BGM/" + file);
            pending->handle = LoadBGM(bgm.string().c_str());
        }
        if (pending->handle < 0)
        {
            ErrorLogFmtAdd("Sound load start failed: %s", file.c_str());
            if (loading) loading->ReportFailure("Sound load start failed: " + file);
            return;
        }

        // 枠の確保に成功した後は例外のない操作だけで定義と所有権を交換する。
        auto commit = [this, pending]() {
            auto& def = pending->definition;
            auto& entry = m_sounds.try_emplace(def.name).first->second;
            entry.soundDef.name.swap(def.name);
            entry.soundDef.soundType = def.soundType;
            entry.soundDef.playType = def.playType;
            entry.soundDef.volume = def.volume;
            std::swap(entry.handle, pending->handle);
        };
        if (loading)
        {
            loading->AddSoundTask([pending]() { return pending->Ready(); }, std::move(commit));
            return;
        }
        WaitHandleASyncLoad(pending->handle);
        if (pending->Ready()) commit();
    }

    void Sound::AddSound(const SoundDef& soundDef, std::string fileName)
    {
        if (fileName.empty())
        {
            m_sounds[soundDef.name].soundDef = soundDef;
            return;
        }
        Load(soundDef.name, fileName, true, &soundDef);
    }

    void Sound::DeleteHandle(std::string soundName)
    {
        const auto it = m_sounds.find(soundName);
        if (it == m_sounds.end() || it->second.handle < 0) return;
        // 定義だけを残す場合も、解放済みの番号を再生側に渡さない。
        DeleteSoundMem(std::exchange(it->second.handle, -1));
    }

    void Sound::DeleteSound(const std::string& soundName)
    {
        DeleteHandle(soundName);
        m_sounds.erase(soundName);
    }
}
