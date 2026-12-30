module;
#include <DxLib.h>

module UI.Button;

import MyLib.Math.Vector2;
import <string>;

using namespace math;

namespace ui
{
    Button::Button(const ButtonDef* def)
        : m_def(std::make_unique<ButtonDef>(*def))
    {
        m_pos = m_def->buttonRect.pos;
        m_size = m_def->buttonRect.size;
    }

    Button::~Button() = default;

    bool Button::HitTest(Vector2i point) const
    {
        return IsVisible() && !m_transparent &&
            shape::Rect{ m_pos, m_size }.IsInside({ float(point.x), float(point.y) });
    }

    void Button::Draw()
    {
        if (!IsVisible()) return;
        const auto end = m_pos + m_size;
        const auto color = m_enabled ? m_def->color : GetColor(85, 85, 85);
        DrawBoxAA(m_pos.x, m_pos.y, end.x, end.y, color, true);
        // 選択と一時状態を別々の枠で表す。無効色は常に優先する。
        if (m_enabled && m_selected)
            DrawBoxAA(m_pos.x, m_pos.y, end.x, end.y, GetColor(255, 210, 90), false, 2.0f);
        if (m_enabled && (m_hovered || m_pressed))
            DrawBoxAA(m_pos.x + 2, m_pos.y + 2, end.x - 2, end.y - 2,
                m_pressed ? GetColor(50, 65, 85) : GetColor(245, 245, 245), false);
        DrawString(int(m_pos.x + 8), int(m_pos.y + 8), m_def->text.c_str(), GetColor(0, 0, 0));
    }
}
