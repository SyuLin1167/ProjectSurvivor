export module Asset.DivisionGraph;
import <unordered_map>;
import <string>;
import Asset.AssetBase;

/// <summary>
/// アセット関連
/// </summary>
export namespace asset
{
    /// <summary>
    /// 分割画像の管理を担当
    /// </summary>
    export class DivisionGraph final :public AssetBase
    {
    public:
        /// <summary>
        /// コンストラクタ
        /// </summary>
        DivisionGraph() :m_divW(32), m_divH(32) {};

        /// <summary>
        /// コンストラクタ
        /// </summary>
        /// <param name="divW">分割幅(横)</param>
        /// <param name="divH">分割幅(縦)</param>
        DivisionGraph(int divW, int divH) :m_divW(divW), m_divH(divH) {};

        /// <summary>
        /// デストラクタ
        /// </summary>
        ~DivisionGraph();

        /// <summary>
        /// 分割サイズ変更
        /// </summary>
        /// <param name="divW">分割する横幅</param>
        /// <param name="divH">分割する立幅</param>
        void ChangeDivSize(int divW, int divH)
        {
            m_divW = divW;
            m_divH = divH;
        }

        /// <summary>
        /// ハンドル生成
        /// </summary>
        /// <param name="handleName">ハンドル名</param>
        /// <param name="graphName">画像名</param>
        void CreateHandle(std::string handleName, std::string graphName) override;

        /// <summary>
        /// ハンドル生成(非同期)
        /// </summary>
        /// <param name="handleName">ハンドル名</param>
        /// <param name="graphName">画像名</param>
        void CreateHandleAsync(std::string handleName, std::string graphName) override;

        /// <summary>
        /// ハンドル削除
        /// </summary>
        /// <param name="name">削除するハンドル名</param>
        void DeleteHandle(std::string name) override;

        /// <summary>
        /// ハンドル取得
        /// </summary>
        /// <param name="name">取得するハンドル名</param>
        /// <returns>ハンドル</returns>
        int* GetHandle(std::string name) const
        {
            auto it = m_handles.find(name);
            return it == m_handles.end() ? nullptr : (int*)it->second.handle.data();
        };

        /// <summary>
        /// ハンドル取得
        /// </summary>
        /// <param name="name">取得するハンドル名</param>
        /// <param name="num">取得する添え字</param>
        /// <returns>ハンドル</returns>
        int GetHandle(std::string name, size_t index) const
        {
            auto it = m_handles.find(name);
            if (it == m_handles.end() || index >= it->second.handle.size())
            {
                return -1;
            }
            return it->second.handle[index];
        };

        /// <summary>
        /// 分割総数取得
        /// </summary>
        int GetTotalDiv(std::string name) const
        {
            return m_handles.at(name).handle.size();
        }

    private:
        /// <summary>同期・非同期で登録と失敗時の解放を共有する。</summary>
        /// <param name="name">登録名。</param>
        /// <param name="file">画像の相対パス。</param>
        /// <param name="async">読み込みシーンで登録を予約する場合は真。</param>
        void Load(const std::string& name, const std::string& file, bool async);
        /// <summary>
        /// ハンドル情報
        /// </summary>
        struct Info
        {
            std::vector<int> handle;
        };

        int m_divW;       //分割幅(横)
        int m_divH;       //分割幅(縦)
        std::unordered_map<std::string, Info> m_handles;  //ハンドル群
    };
}
