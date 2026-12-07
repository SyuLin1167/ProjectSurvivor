module;

#include <DxLib.h>

module Component.Animator;

import AppContext;
import Asset.Animation;
import GameSystem.Camera;
import <cmath>;

using namespace gameSystem;

namespace component
{
    Animator::Animator(object::GameObject* owner)
        :ComponentBase(owner)
        , m_states()
    {
        // 処理なし
    }

    Animator::~Animator()
    {
        m_states.clear();
    }

    void Animator::AddAnim(const std::string& animName)
    {
        // 管理下に置くアニメーションを新規追加
        if (m_states.find(animName) == m_states.end())
        {
            AnimPlayState state;
            const auto& anim = AppCtx::AssetMgr().Fetch<asset::Animation>()->GetAnim(animName).second;
            state.nowFrame = anim.startFrame;
            m_states.emplace(animName, state);
        }
    }

    void Animator::PlayAnim(const std::string& animName)
    {
        auto& playState = m_states.at(animName);
        playState.enable = false;
        if (playState.animState == asset::AnimState::PLAY)
        {
            return;
        }
        playState.animState = asset::AnimState::PLAY;
    }

    void Animator::TurnAnimGraph(const std::string& animName)
    {
        m_states.at(animName).turnFrag = !m_states.at(animName).turnFrag;
    }

    void Animator::PauseAnim(const std::string& animName)
    {
        auto& playState = m_states.at(animName);
        if (playState.animState == asset::AnimState::PAUSE)
        {
            return;
        }
        playState.animState = asset::AnimState::PAUSE;
    }

    void Animator::StopAnim(const std::string& animName)
    {
        auto& playState = m_states.at(animName);
        if (playState.animState == asset::AnimState::STOP)
        {
            return;
        }
        playState.animState = asset::AnimState::STOP;

        const auto& anim = AppCtx::AssetMgr().Fetch<asset::Animation>()->GetAnim(animName).second;
        playState.nowFrame = anim.startFrame;
        playState.isReverce = false;
    }

    void Animator::SwitchAnim(const std::string& issueName, const std::string& targetName, bool preservePhase)
    {
        // 同じ原本のE/W反転では時計をリセットしない。
        if (issueName == targetName) return;
        if (preservePhase)
        {
            const auto* animations = AppCtx::AssetMgr().Fetch<asset::Animation>();
            const auto from = animations->GetAnim(targetName).second;
            const auto to = animations->GetAnim(issueName).second;
            const double phase = (m_states.at(targetName).nowFrame - from.startFrame) /
                (from.endFrame - from.startFrame);
            m_states.at(issueName).nowFrame = to.startFrame + phase * (to.endFrame - to.startFrame);
        }
        StopAnim(targetName);
        EnableAnim(targetName);
        PlayAnim(issueName);
    }

    void Animator::Update(const float& deltaTime)
    {
        // 現在所持している再生情報を一斉更新
        for (auto& [animName, playState] : m_states)
        {
            // 再生中以外は未更新にする
            if (playState.animState != asset::AnimState::PLAY)
            {
                continue;
            }

            // フレーム更新
            const auto& anim = AppCtx::AssetMgr().Fetch<asset::Animation>()->GetAnim(animName).second;
            playState.nowFrame += (!playState.isReverce ? anim.animationSpeed : -anim.animationSpeed) * deltaTime;

            // 再生終了した場合
            if (playState.nowFrame >= anim.endFrame)
            {
                // ループは開始地点、ピンポンは反転用フラグを反転し終了地点へフレームを移動
                if (anim.type == asset::AnimType::LOOP)
                {
                    // 端数を捨てると30/60/120fpsで周期が変わるため、超過分を残す。
                    playState.nowFrame = anim.startFrame + std::fmod(
                        playState.nowFrame - anim.startFrame, anim.endFrame - anim.startFrame);
                }
                else if (anim.type == asset::AnimType::PINGPONG)
                {
                    playState.isReverce = !playState.isReverce;
                    playState.nowFrame = anim.endFrame;
                }
            }
            else if (playState.nowFrame <= anim.startFrame)
            {
                // ピンポンは反転用フラグを反転し開始地点へフレームを移動
                if(anim.type == asset::AnimType::PINGPONG)
                {
                    playState.isReverce = !playState.isReverce;
                    playState.nowFrame = anim.startFrame;
                }
            }
        }
    }

    void Animator::SetFlipX(const std::string& animName, bool reverseX)
    {
        m_states.at(animName).turnFrag = reverseX;
    }

    int Animator::FrameIndex(const std::string& animName) const
    {
        const auto& state = m_states.at(animName);
        if (state.enable || state.animState == AnimState::STOP) return -1;
        const auto anim = AppCtx::AssetMgr().Fetch<asset::Animation>()->GetAnim(animName);
        return anim.second.SourceFrame(state.nowFrame);
    }

    void Animator::DrawAt(math::Vector2f center, float scale)
    {
        const int previousMode = GetDrawMode();
        SetDrawMode(DX_DRAWMODE_NEAREST);
        for (const auto& [name, state] : m_states)
        {
            const int frame = FrameIndex(name);
            // Stopは再生位置を戻すだけの既存API。中心描画では停止画像を残さない。
            if (frame < 0) continue;
            const auto anim = AppCtx::AssetMgr().Fetch<asset::Animation>()->GetAnim(name);
            DrawRotaGraph3(int(center.x), int(center.y), int(anim.second.size.x / 2),
                int(anim.second.size.y / 2), scale, scale, 0, anim.first[frame], TRUE, state.turnFrag, FALSE);
        }
        SetDrawMode(previousMode);
    }

    void Animator::Draw()
    {
        // 現在所持している再生情報を一斉描画
        for (auto& [animName, playState] : m_states)
        {
            if (playState.enable)
            {
                continue;
            }
            const math::Vector2f sp = Camera::Instance().WorldToScreen(m_owner->AccessPos().NowPos());
            const auto& anim = AppCtx::AssetMgr().Fetch<asset::Animation>()->GetAnim(animName);
            auto pos = sp + anim.second.size.Half();
            DrawRotaGraphF(pos.x, pos.y, 1, 0, anim.first[anim.second.SourceFrame(playState.nowFrame)], true, playState.turnFrag);
        }
    }
}
