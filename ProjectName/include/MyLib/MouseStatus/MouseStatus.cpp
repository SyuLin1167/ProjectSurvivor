module;
#include <DxLib.h>

module MyLib.MouseStatus;

namespace input
{
    MouseStatus::MouseStatus()
    {
        // 使用するクリックボタンの初期化
        const int buttons[] =
        {
            MOUSE_INPUT_LEFT,
            MOUSE_INPUT_RIGHT,
            MOUSE_INPUT_MIDDLE
        };

        for (int button : buttons)
        {
            clickData.emplace(button, CLICK_ON_RELEASE);
        }
    }

    void MouseStatus::UpdateMouseState(bool active)
    {
        Vector2i position{};
        GetMousePoint(&position.x, &position.y);
        ApplySample(position, GetMouseInput(), active);
    }

    void MouseStatus::CancelInput()
    {
        auto& frame = Instance().m_frame;
        ++frame.epoch;
        frame.blocked = true;
        frame.pressed = frame.released = frame.down = false;
    }

    void MouseStatus::ApplySample(Vector2i position, int buttons, bool active)
    {
        auto& mouse = Instance();
        auto& frame = mouse.m_frame;
        mouse.mousePos = frame.position = position;
        ++frame.serial;
        mouse.UpdateClickStateImpl(buttons);
        if (!active) CancelInput();
        if (frame.blocked)
        {
            // 復帰後の解放フレームでは決定を発生させない。
            if (active && buttons == 0) frame.blocked = false;
            return;
        }
        frame.down = (buttons & MOUSE_INPUT_LEFT) != 0;
        frame.pressed = CheckClick(MOUSE_INPUT_LEFT, CLICK_ON_PRESS);
        frame.released = CheckClick(MOUSE_INPUT_LEFT, CLICK_ON_RELEASE);
    }

    void MouseStatus::UpdateClickStateImpl(int mouseState)
    {

        //キーのステータスを一通り切り替える
        for (auto& click : clickData)
        {
            // 押下中かどうかで場合分け
            if (mouseState & click.first)
            {
                // 押下中の場合
                if (click.second & (CLICK_ON_RELEASE | CLICK_RELEASING))
                {
                    click.second = CLICK_ON_PRESS;
                    continue;
                }
                click.second = CLICK_PRESSING;
            }
            else
            {
                // 押下されていない場合
                if (click.second & (CLICK_ON_PRESS | CLICK_PRESSING))
                {
                    click.second = CLICK_ON_RELEASE;
                    continue;
                }
                click.second = CLICK_RELEASING;
            }
        }
    }
}
