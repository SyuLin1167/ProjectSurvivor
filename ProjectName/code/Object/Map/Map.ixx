export module Object.Map;

import Scene.StageConfig;
import Expedition.ExpeditionMap;
import <array>;
import <vector>;
import <string>;

import Object.GameObject;
/// <summary>
/// オブジェクト関連
/// </summary>
export namespace object
{
    /// <summary>
    /// ステージの寸法をカメラに設定し、可視範囲の地面を描く
    /// </summary>
    export class Map final :public GameObject
    {
    public:
        /// <summary>LoadingScene内で現在の地形のタイルと装飾を既存AssetManagerへ登録する。</summary>
        void LoadTiles() const;

        /// @brief 検証済みの寸法を使って見下ろしマップを構築する。
        /// @param config この試行の設定。
        /// @param terrain 現在の区間の地形。
        Map(const stage::StageConfig& config, expedition::Terrain terrain);

        /// <summary>
        /// 初期化処理
        /// </summary>
        void Init() override;

        /// <summary>
        /// 描画
        /// </summary>
        void Draw() override;

        /// <summary>
        /// 自身のタグ
        /// </summary>
        /// <returns>Map</returns>
        ObjectTag MyObjectTag() const override
        {
            return ObjectTag::MAP;
        }

    private:
        struct Decoration
        {
            int x, y, slot; // ワールド左上と装飾画像の添字。判定用Objectは生成しない。
            bool flip;
        };
        void PlaceDecorations(bool forest);
        stage::StageConfig m_stageConfig;
        std::array<std::string, 7> m_tiles;
        std::vector<std::string> m_decorKeys;
        std::vector<Decoration> m_decorations;
    };
}
