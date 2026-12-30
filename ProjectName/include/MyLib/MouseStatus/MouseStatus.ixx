export module MyLib.MouseStatus;

import <unordered_map>;
import <cstdint>;
import MyLib.Math.Vector2;

export constexpr int8_t CLICK_ON_RELEASE = 0x0001;   // 未入力時
export constexpr int8_t CLICK_RELEASING  = 0x0002;   // 未入力中
export constexpr int8_t CLICK_ON_PRESS   = 0x0004;   // 入力時
export constexpr int8_t CLICK_PRESSING   = 0x0008;   // 入力中

using namespace math;

/// <summary>
/// 入力関連（マウス）
/// </summary>
export namespace input
{
    /// <summary>画面座標と左ボタンの状態。境界番号は休止したシーンの古い捕捉も無効にする。</summary>
    struct PointerFrame
    {
        Vector2i position{};
        uint64_t serial = 0;
        uint64_t epoch = 0;
        bool down = false;
        bool pressed = false;
        bool released = false;
        bool blocked = false;
    };

    /// <summary>
    /// マウスクリック情報の管理
    /// </summary>
    export class MouseStatus final
    {
    public:
        /// <summary>
        /// インスタンスを返す
        /// </summary>
        /// <returns>自身のインスタンス</returns>
        static MouseStatus& Instance()
        {
            static MouseStatus instance;
            return instance;
        }

        /// <summary>
        /// クリック情報更新
        /// </summary>
        /// <param name="active">ウィンドウが入力を受け付ける状態か。</param>
        static void UpdateMouseState(bool active = true);

        /// <summary>取得済みの座標とボタンを同じフレームとして反映する。</summary>
        /// <param name="position">画面上の座標。</param>
        /// <param name="buttons">DxLibのボタンビット列。</param>
        /// <param name="active">非アクティブ中は解放も決定に使わない。</param>
        static void ApplySample(Vector2i position, int buttons, bool active);

        /// <summary>遷移前の押下を破棄し、全ボタンの解放を待つ。</summary>
        static void CancelInput();

        /// <summary>入力を再取得せず現在の状態を返す。</summary>
        /// <returns>今回の配送に使う値のコピー。</returns>
        static PointerFrame Current() { return Instance().m_frame; }

        /// <summary>
        /// クリック情報判定
        /// </summary>
        /// <param name="button">DxLibの対象ボタン定数</param>
        /// <param name="state">対象ステータス</param>
        /// <returns>一致:true | 不一致:false</returns>
        static bool CheckClick(const int button, const int state)
        {
            return Instance().CheckClickImpl(button, state);
        }

        /// <summary>
        /// マウス座標取得
        /// </summary>
        /// <returns>マウス座標</returns>
        static const Vector2i& GetMousePos()
        {
            return Instance().mousePos;
        }

        /// <summary>
        /// デストラクタ
        /// </summary>
        ~MouseStatus() = default;

    private:
        /// <summary>
        /// コンストラクタ
        /// </summary>
        MouseStatus();

        // 実装用メソッド
        void UpdateClickStateImpl(int mouseState);
        PointerFrame m_frame;
        bool CheckClickImpl(const int button, const int state)
        {
            //押下中判定結果を返す
            return (clickData[button] & state);
        }

        Vector2i mousePos;                          // マウス座標
        std::unordered_map<int, int> clickData;     // クリック情報
    };
}
