export module Asset.Sound;

import <memory>;
import <unordered_map>;
import <string>;

import Asset.AssetBase;
export import Asset.SoundDef;

/// <summary>
/// アセット関連
/// </summary>
export namespace asset
{
    /// <summary>
    /// サウンドを担当するクラス
    /// </summary>
    export class Sound final :public AssetBase
    {
        // 前方宣言
        struct SoundInfo;

    public:
        /// <summary>
        /// コンストラクタ
        /// </summary>
        Sound() = default;
        Sound(const Sound&) = delete;
        Sound& operator=(const Sound&) = delete;

        /// <summary>
        /// デストラクタ
        /// </summary>
        ~Sound();

        /// <summary>
        /// ハンドル生成
        /// </summary>
        /// <param name="soundName">サウンド名</param>
        /// <param name="fileName">ファイル名</param>
        void CreateHandle(std::string soundName, std::string fileName) override;

        /// <summary>
        /// ハンドル生成(非同期)
        /// </summary>
        /// <param name="soundName">サウンド名</param>
        /// <param name="fileName">ファイル名</param>
        void CreateHandleAsync(std::string soundName, std::string fileName) override;

        /// <summary>
        /// サウンド追加
        /// </summary>
        /// <param name="soundDef">サウンド定義</param>
        /// <param name="fileName">ファイル名</param>
        void AddSound(const SoundDef& soundDef, std::string fileName = "");

        /// <summary>
        /// ハンドル削除
        /// </summary>
        /// <param name="soundName">削除するサウンド名</param>
        void DeleteHandle(std::string soundName) override;

        /// <summary>
        /// サウンド削除
        /// </summary>
        /// <param name="soundName">削除するサウンド名</param>
        void DeleteSound(const std::string& soundName);

        /// <summary>
        /// サウンド取得
        /// </summary>
        /// <param name="soundName">取得するサウンド名</param>
        /// <returns>定義のコピーと次の交換・削除まで借用する番号。未取得なら -1。</returns>
        const SoundInfo GetSound(const std::string& soundName) const
        {
            const auto it = m_sounds.find(soundName);
            if (it == m_sounds.end()) return {};
            return it->second;
        }

    private:
        /// <summary>
        /// サウンド情報
        /// </summary>
        struct SoundInfo
        {
            int handle = -1;    // ハンドル
            SoundDef soundDef;  // サウンド定義
        };
        /// <summary>読み込み成功時だけ音声と定義を公開する。</summary>
        /// <param name="name">登録キー。</param>
        /// <param name="file">SEまたはBGMのファイル名。</param>
        /// <param name="async">LoadingContextがあるとき登録を予約するか。</param>
        /// <param name="definition">呼び出し中にコピーする定義。省略時は登録済み定義を引き継ぐ。</param>
        void Load(const std::string& name, const std::string& file, bool async, const SoundDef* definition = nullptr);

        std::unordered_map<std::string, SoundInfo> m_sounds;  // サウンド群
    };
}