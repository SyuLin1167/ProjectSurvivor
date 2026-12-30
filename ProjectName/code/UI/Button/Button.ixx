export module UI.Button;

import <memory>;
import <string>;
import <functional>;
import UI.UIBase;
import MyLib.Math.Vector2;
import MyLib.Shape.Rect;

using namespace math;

export namespace ui
{
    /// <summary>
    /// ボタン定義情報
    /// </summary>
    export struct ButtonDef
    {
        /// <summary>
        /// コンストラクタ
        /// </summary>
        /// <param name="_text">ボタンテキスト</param>
        /// <param name="_buttonRect">ボタンの形状</param>
        /// <param name="_color">ボタンの色</param>
        ButtonDef(const std::string& _text, const shape::Rect& _buttonRect,const uint32_t _color)
            :text(_text)
            , buttonRect(_buttonRect)
            , color(_color)
        {}

        std::string text;                   // ボタンテキスト
        shape::Rect buttonRect;             // ボタンの形状
        uint32_t color;                     // ボタンの色
        std::function<void()> onHover;      // ホバー時イベント
        std::function<void()> onClicked;    // クリック時イベント
        std::function<void()> onReleased;   // ボタンクリック後イベント
    };

    /// <summary>
    /// ボタンの機能を担当
    /// </summary>
    export class Button : public UIBase
    {
    public:
        /// <summary>
        /// コンストラクタ
        /// </summary>
        /// <param name="def">ボタンの定義</param>
        Button(const ButtonDef* def);

        /// <summary>
        /// デストラクタ
        /// </summary>
        ~Button();

        /// <summary>
        /// テキストの設定
        /// </summary>
        /// <param name="text">設定するテキスト</param>
        void SetText(const std::string& text)
        {
            m_def->text = text;
        }


        /// <summary>
        /// 描画処理
        /// </summary>
        void Draw() override;

        /// <summary>操作可能状態を設定する。無効化時は押下履歴を捨てる。</summary>
        /// <param name="enabled">trueなら入力可能、falseなら灰色表示で入力しない。</param>
        void SetEnabled(bool enabled)
        {
            m_enabled = enabled;
            if (!enabled) SetPointerState(false, false);
        }

        /// <summary>
        /// ホバー時イベント追加
        /// </summary>
        /// <param name="hoverEvent">追加するイベント</param>
        void SetOnMouseHover(std::function<void()> hoverEvent)
        {
            m_def->onHover = std::move(hoverEvent);
        }

        /// <summary>
        /// クリック時イベント
        /// </summary>
        /// <param name="clickEvent">追加するイベント</param>
        void SetOnClicked(std::function<void()> clickEvent)
        {
            m_def->onClicked = std::move(clickEvent);
        }

        /// <summary>
        /// クリック解放時イベント
        /// </summary>
        /// <param name="releaseEvent">追加するイベント</param>
        void SetOnReleased(std::function<void()> releaseEvent)
        {
            m_def->onReleased = std::move(releaseEvent);
        }

        /// <summary>非表示にした時点で押下を取り消す。選択は維持する。</summary>
        /// <param name="visible">表示するか。</param>
        void SetVisible(bool visible) override
        {
            UIBase::SetVisible(visible);
            if (!visible) SetPointerState(false, false);
        }

        /// <summary>装飾に使う場合は背面へ入力を通す。</summary>
        /// <param name="transparent">判定から除外するか。</param>
        void SetInputTransparent(bool transparent)
        {
            m_transparent = transparent;
            if (transparent) SetPointerState(false, false);
        }

        /// <summary>表示と共通の現在位置・寸法で判定する。無効でも背面を遮る。</summary>
        /// <param name="point">画面座標。</param>
        /// <returns>入力を遮る表示範囲なら真。</returns>
        bool HitTest(Vector2i point) const;

        /// <summary>配送された一時状態を反映する。</summary>
        /// <param name="hovered">最前面でマウスが重なっているか。</param>
        /// <param name="pressed">押下を捕捉しているか。</param>
        void SetPointerState(bool hovered, bool pressed)
        {
            m_hovered = hovered;
            m_pressed = pressed;
        }

        /// <summary>選択表示を変更する。ホバー終了後も保持する。</summary>
        /// <param name="selected">選択中か。</param>
        void SetSelected(bool selected) { m_selected = selected; }
        bool IsSelected() const { return m_selected; }
        bool IsEnabled() const { return m_enabled; }
        bool IsHovered() const { return m_hovered; }
        bool IsPressed() const { return m_pressed; }

        /// <summary>発火中に自身が削除されても呼び出しを完了できるようコピーする。</summary>
        /// <returns>現在のホバー処理。</returns>
        std::function<void()> HoverAction() const { return m_def->onHover; }
        /// <summary>押下または決定の処理をコピーする。</summary>
        /// <param name="release">決定なら真、押下なら偽。</param>
        /// <returns>登録された処理。未設定なら空。</returns>
        std::function<void()> Action(bool release) const
        {
            return release ? m_def->onReleased : m_def->onClicked;
        }

    private:
        bool m_selected = false;
        bool m_hovered = false;
        bool m_pressed = false;
        bool m_transparent = false;
        bool m_enabled = true; // ロック・確認画面中の操作を表示と一致させる。
        std::unique_ptr<ButtonDef> m_def;   // ボタン定義
    };
}
