export module UI.UIManager;

import UI.UIBase;
import MyLib.MouseStatus;
import <unordered_map>;
import <memory>;
import <queue>;
import <vector>;
import <cstdint>;
import <algorithm>;
import <optional>;

/// <summary>
/// UI関連
/// </summary>
export namespace ui
{
    /// <summary>
    /// UI要素の識別子
    /// </summary>
    export struct UIElementID
    {
        bool operator==(const UIElementID&) const = default;
        uint32_t index;          // インデックス
        uint16_t generation;     // 生成世代
    };

    /// <summary>
    /// UI要素管理
    /// </summary>
    export class UIManager
    {
    public:
        /// <summary>
        /// コンストラクタ
        /// </summary>
        UIManager() = default;

        /// <summary>
        /// デストラクタ
        /// </summary>
        ~UIManager() = default;

        /// <summary>
        /// UI要素を生成
        /// </summary>
        /// <typeparam name="T">生成するUI要素の型</typeparam>
        /// <param name="args">コンストラクタ引数</param>
        /// <returns>生成されたUI要素の識別子</returns>
        template<typename T, typename... Args>
        UIElementID Create(Args&&... args)
        {
            auto element = std::make_unique<T>(std::forward<Args>(args)...);
            UIElementID id = CreateID();
            m_elements[id.index] = std::move(element);
            m_order.push_back(id);
            return id;
        }

        /// <summary>
        /// UI要素を取得
        /// </summary>
        /// <param name="id">検索する要素の識別子</param>
        /// <returns>破棄またはClearまでの借用。無効ならnullptr。</returns>
        UIBase* GetElement(const UIElementID& id)
        {
            if (!IsValid(id))
            {
                return nullptr;
            }

            if (auto it = m_elements.find(id.index); it != m_elements.end())
            {
                return it->second.get();
            }
            return nullptr;
        }

        /// <summary>
        /// UI要素を破棄
        /// </summary>
        /// <param name="id">UI要素の識別子</param>
        void Destroy(const UIElementID& id);

        /// <summary>
        /// UI要素をクリア(すべての既存IDが無効になる)
        /// </summary>
        void Clear();

        /// <summary>
        /// 更新処理
        /// </summary>
        void Update();
        /// <summary>画面ごとの座標変換後も入力世代と押下状態を共有して配送する。</summary>
        /// <param name="frame">同じフレームの入力値。座標のみ呼び出し側で変換可能。</param>
        void Update(const input::PointerFrame& frame);

        /// <summary>指定層より背面の入力を遮断する。切り替え時は押下を引き継がない。</summary>
        /// <param name="layer">モーダルの最下層。解除時はnullopt。</param>
        void SetModalLayer(std::optional<int> layer);

        /// <summary>
        /// 描画処理
        /// </summary>
        void Draw();

    private:
        /// <summary>
        /// UI要素の識別子を生成
        /// </summary>
        /// <returns>生成されたUI要素の識別子</returns>
        UIElementID CreateID();

        /// <summary>作成順を基準に描画層で安定ソートする。</summary>
        /// <returns>この走査だけで使うID列。</returns>
        std::vector<UIElementID> Ordered();

        /// <summary>押下とホバーを解除する。選択状態は維持する。</summary>
        void CancelPointer();

        std::vector<UIElementID> m_order;
        std::optional<UIElementID> m_capture;
        std::optional<int> m_modalLayer;
        uint64_t m_epoch = 0;
        uint64_t m_serial = 0;

        /// <summary>
        /// IDスロット(サイズは減らず、採番カウンターを兼ねる)
        /// </summary>
        struct IDSlot
        {
            uint16_t generation = 0;    // 現在の世代(Destroy時にのみ進める)
            bool alive = false;         // 使用中か
        };

        /// <summary>
        /// IDが現在有効か
        /// </summary>
        bool IsValid(const UIElementID& id) const
        {
            return id.index < m_slots.size()
                && m_slots[id.index].alive
                && m_slots[id.index].generation == id.generation;
        }

        /// <summary>
        /// スロットを解放し世代を進める
        /// </summary>
        void ReleaseSlot(uint32_t index);

        std::queue<uint32_t> m_freeIndex; // 再利用可能なindex(重複登録しない)
        std::vector<IDSlot> m_slots;      // index毎の世代と使用状態
        std::unordered_map<uint32_t, std::unique_ptr<UIBase>> m_elements; // UI要素のマップ
    };
}
