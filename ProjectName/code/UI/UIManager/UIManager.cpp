module UI.UIManager;
import UI.Button;

namespace ui
{
    // 世代の最大値(uint16_t)
    constexpr uint16_t MAX_GENERATION = 0xFFFF;

    void UIManager::Destroy(const UIElementID& id)
    {
        // 無効/古いIDは安全に無視
        if (!IsValid(id))
        {
            return;
        }

        if (m_capture == id) m_capture.reset();
        std::erase(m_order, id);
        m_elements.erase(id.index);
        ReleaseSlot(id.index);
    }

    void UIManager::Clear()
    {
        // 使用中の全スロットを解放し、Clear前のIDを無効化する
        m_capture.reset();
        m_order.clear();
        m_elements.clear();
        for (uint32_t index = 0; index < m_slots.size(); ++index)
        {
            if (m_slots[index].alive)
            {
                ReleaseSlot(index);
            }
        }
    }

    void UIManager::ReleaseSlot(uint32_t index)
    {
        auto& slot = m_slots[index];
        slot.alive = false;
        if (slot.generation < MAX_GENERATION)
        {
            ++slot.generation;
            m_freeIndex.push(index);    // alive→falseの遷移時のみ登録されるため重複しない
        }
        // 世代が最大値のスロットは再利用せず退役させる(ラップアラウンドによる再有効化を防ぐ)
    }

    std::vector<UIElementID> UIManager::Ordered()
    {
        auto ids = m_order;
        std::stable_sort(ids.begin(), ids.end(), [this](auto a, auto b) {
            return GetElement(a)->Layer() < GetElement(b)->Layer();
        });
        return ids;
    }

    void UIManager::CancelPointer()
    {
        m_capture.reset();
        for (const auto id : m_order)
            if (auto* button = dynamic_cast<Button*>(GetElement(id)))
                button->SetPointerState(false, false);
    }

    void UIManager::SetModalLayer(std::optional<int> layer)
    {
        if (m_modalLayer == layer) return;
        CancelPointer();
        m_modalLayer = layer;
    }

    void UIManager::Update()
    {
        Update(input::MouseStatus::Current());
    }

    void UIManager::Update(const input::PointerFrame& frame)
    {
        if (m_epoch != frame.epoch || frame.blocked) CancelPointer();
        m_epoch = frame.epoch;

        // 要素の更新で登録が変わっても、古いIDから別の個体を取得しない。
        for (const auto id : Ordered())
            if (auto* element = GetElement(id)) element->Update();

        if (frame.blocked || m_serial == frame.serial) return;
        m_serial = frame.serial;
        std::optional<UIElementID> target;
        const auto ids = Ordered();
        for (auto it = ids.rbegin(); it != ids.rend(); ++it)
        {
            auto* button = dynamic_cast<Button*>(GetElement(*it));
            if (!button) continue;
            if (!target && (!m_modalLayer || button->Layer() >= *m_modalLayer)
                && button->HitTest(frame.position))
                target = *it; // 無効でも手前の領域を確保し、背面に通さない。
            if (target != *it) button->SetPointerState(false, false);
        }

        auto* button = target ? dynamic_cast<Button*>(GetElement(*target)) : nullptr;
        if (!button || !button->IsEnabled())
        {
            m_capture.reset();
            return;
        }

        // 非表示化や無効化がフレーム間で解除されても、取消済みの捕捉は復元しない。
        if (m_capture != target || !button->IsPressed()) m_capture.reset();
        if (frame.pressed) m_capture = target;
        const bool confirm = frame.released && m_capture == target;
        button->SetPointerState(true, m_capture == target);

        // 走査後に同期発火する。ホバー処理が自身を破棄・再生成した場合も世代を再検査する。
        if (auto hover = button->HoverAction()) hover();
        button = dynamic_cast<Button*>(GetElement(*target));
        if (!button || m_capture != target || !button->IsPressed()) return;

        if (!frame.down)
        {
            m_capture.reset();
            button->SetPointerState(true, false);
        }
        if (frame.pressed || confirm)
        {
            // 呼び出し後は要素にも管理器にも触れない。
            if (auto action = button->Action(confirm)) action();
        }
    }

    void UIManager::Draw()
    {
        for (const auto id : Ordered())
            if (auto* element = GetElement(id); element && element->IsVisible()) element->Draw();
    }

    UIElementID UIManager::CreateID()
    {
        UIElementID id{};

        if (!m_freeIndex.empty())
        {
            // 再利用: 世代はReleaseSlotで進め済みなのでここでは進めない
            id.index = m_freeIndex.front();
            m_freeIndex.pop();
        }
        else
        {
            // 新規: スロットを追加(サイズは減らないため単調増加)
            id.index = static_cast<uint32_t>(m_slots.size());
            m_slots.emplace_back();
        }

        m_slots[id.index].alive = true;
        id.generation = m_slots[id.index].generation;
        return id;
    }
}