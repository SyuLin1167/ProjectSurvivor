export module Asset.Graph;
import <unordered_map>;
import <string>;
import Asset.AssetBase;

/// <summary>
/// アセット関連
/// </summary>
export namespace asset
{
    /// <summary>
    /// 画像の管理を担当
    /// </summary>
    export class Graph final :public AssetBase
    {
    public:
        /// <summary>
        /// コンストラクタ
        /// </summary>
        Graph();

        /// <summary>
        /// デストラクタ
        /// </summary>
        ~Graph();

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
        int GetHandle(const std::string& name) const
        {
            if (auto it = handles.find(name); it != handles.end())
            {
                return it->second;
            }
            return -1;
        }
    private:
        /// <summary>同期・非同期で登録と失敗時の解放を共有する。</summary>
        /// <param name="name">登録名。</param>
        /// <param name="file">画像の相対パス。</param>
        /// <param name="async">読み込みシーンで登録を予約する場合は真。</param>
        void Load(const std::string& name, const std::string& file, bool async);
        std::unordered_map<std::string, int> handles;   //ハンドル群
    };
}

