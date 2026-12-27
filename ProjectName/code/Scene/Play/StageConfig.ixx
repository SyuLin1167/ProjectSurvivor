module;
#include <json.hpp>
#include <cmath>
#include <stdexcept>

export module Scene.StageConfig;
import MyLib.File.JsonValue;
import MyLib.Math.Vector2;

export namespace stage
{
    // 遠征の上下端（u）。街道中心2048から外側生成円1120と描画余白96を確保する。
    inline constexpr float MinY = 832;
    inline constexpr float MaxY = 3264;

    /// <summary>DEC-01の試作値。JSONを正本とし、未読込の値をゲームへ流さない。</summary>
    struct StageConfig
    {
        float WorldWidth{};    // マップ横幅(u)
        bool showNearestEnemy{};
        bool useExplorationDistance520{};
        bool alphaCombat{};    // Playable Alphaの敵構成・表示を一括選択する。
        float WorldHeight{};   // マップ縦幅(u)
        float PlayerSize{};    // 正方形プレイヤーの一辺(u)
        float PlayerSpeed{};   // 移動速度(u/s)
        math::Vector2f PlayerCenter{}; // 初期中心(u)。コライダーは左上座標へ変換する
        int GridSize{};        // 表示グリッドの間隔(u)
        math::Vector2f BaseSize{}; // 仮拠点の幅・高さ(u)
        float BaseSpeed{};     // Pとは独立した前進速度(u/s)
        math::Vector2f BaseCenter{}; // 拠点の初期中心(u)
        float TrialEndX{};     // DEC-03試作の成功終端X(u)。既存JSONキーを維持

        // E4-01の比較条件。片方だけ従来値に戻せる。
        bool extraEarlyMaterials = true;
        bool relaxedOpening = true;
        // E4-02。第1・2区間共通、近距離→遠距離の順。旧設定は従来の1地点。
        struct Site { float x, y; int materials; };
        bool splitEarlySites{};
        Site earlySites[2]{};

        /// <summary>JSONを読み込み、寸法・初期位置・承認された速度範囲を検証する。不正時は例外を送出する。</summary>
        /// <param name="data">Phase1Config.jsonの設定オブジェクト。</param>
        /// <returns>承認範囲と寸法・位置を検証済みの試作設定。</returns>
        static StageConfig FromJson(const nlohmann::json& data)
        {
            StageConfig c;
            c.showNearestEnemy = file::jsonValue::ReadOr(data, "showNearestEnemy", false);
            c.useExplorationDistance520 = file::jsonValue::ReadOr(data, "useExplorationDistance520", false);
            c.alphaCombat = file::jsonValue::ReadOr(data, "alphaCombat", false);
            c.extraEarlyMaterials = file::jsonValue::ReadOr(data, "extraEarlyMaterials", c.extraEarlyMaterials);
            c.relaxedOpening = file::jsonValue::ReadOr(data, "relaxedOpening", c.relaxedOpening);
            c.WorldWidth = file::jsonValue::Read<float>(data, "worldWidth");
            c.WorldHeight = file::jsonValue::Read<float>(data, "worldHeight");
            c.PlayerSize = file::jsonValue::Read<float>(data, "playerSize");
            c.PlayerSpeed = file::jsonValue::Read<float>(data, "playerSpeed");
            c.PlayerCenter.x = file::jsonValue::Read<float>(data, "playerCenterX");
            c.PlayerCenter.y = file::jsonValue::Read<float>(data, "playerCenterY");
            if (!file::jsonValue::Member(data, "gridSize").is_number_integer())
                throw std::runtime_error("Phase1Config: gridSize must be an integer");
            c.GridSize = file::jsonValue::Read<int>(data, "gridSize");
            c.BaseSize.x = file::jsonValue::Read<float>(data, "baseWidth");
            c.BaseSize.y = file::jsonValue::Read<float>(data, "baseHeight");
            c.BaseSpeed = file::jsonValue::Read<float>(data, "baseSpeed");
            c.BaseCenter.x = file::jsonValue::Read<float>(data, "baseCenterX");
            c.BaseCenter.y = file::jsonValue::Read<float>(data, "baseCenterY");
            c.TrialEndX = file::jsonValue::Read<float>(data, "trialEndX");

            // 欠損・型不正は共通取得ヘルパーで検出。非有限値、ゼロ間隔、境界外の初期配置も拒否する。
            for (float value : { c.WorldWidth, c.WorldHeight, c.PlayerSize,
                                c.PlayerSpeed, c.PlayerCenter.x, c.PlayerCenter.y,
                                c.BaseSize.x, c.BaseSize.y, c.BaseSpeed, c.BaseCenter.x,
                                c.BaseCenter.y, c.TrialEndX })
                if (!std::isfinite(value))
                    throw std::runtime_error("Phase1Config: non-finite value");
            const float half = c.PlayerSize / 2;
            if (c.WorldWidth <= 0 || c.WorldHeight < MaxY || c.PlayerSize <= 0 ||
                c.PlayerSpeed <= 0 || c.GridSize <= 0 ||
                c.PlayerCenter.x < half || c.PlayerCenter.x > c.WorldWidth - half ||
                c.PlayerCenter.y < MinY + half || c.PlayerCenter.y > MaxY - half)
                throw std::runtime_error("Phase1Config: invalid dimensions, speed or initial position");
            // DEC-03: Phase 1の調整範囲を継承せず、P/拠点速度は固定する。
            if (c.PlayerSpeed != 240 || c.BaseSpeed != 80)
                throw std::runtime_error("Phase1Config: speeds must match DEC-03 fixed values");
            if (c.BaseSize.x <= 0 || c.BaseSize.y <= 0 ||
                c.BaseCenter.x < c.BaseSize.x / 2 ||
                c.BaseCenter.x > c.WorldWidth - c.BaseSize.x / 2 ||
                c.BaseCenter.y < MinY + c.BaseSize.y / 2 ||
                c.BaseCenter.y > MaxY - c.BaseSize.y / 2 ||
                c.TrialEndX <= c.BaseCenter.x || c.TrialEndX > c.WorldWidth - c.BaseSize.x / 2)
                throw std::runtime_error("Phase1Config: invalid base rectangle or trial end");
            // DEC-03の委任範囲。設定名は維持し、未承認の短縮・延長を拒否する。
            const float distance = c.TrialEndX - c.BaseCenter.x;
            if (distance < 4800 || distance > 7200)
                throw std::runtime_error("Phase1Config: distance outside DEC-03 range");
            c.splitEarlySites = file::jsonValue::ReadOr(data, "splitEarlySites", false);
            if (c.splitEarlySites && c.extraEarlyMaterials)
            {
                const auto& sites = data.at("earlySites");
                if (!sites.is_array() || sites.size() != 2)
                    throw std::runtime_error("Phase1Config: expected near and far sites");
                int total = 0;
                for (int i = 0; i < 2; ++i)
                {
                    const auto& item = sites.at(i);
                    auto& site = c.earlySites[i];
                    site.x = file::jsonValue::Read<float>(item, "x");
                    site.y = file::jsonValue::Read<float>(item, "y");
                    const auto& count = item.at("materials");
                    if (!count.is_number_integer() || count < 1 || count > 2 ||
                        !(site.x >= 16 && site.x <= c.WorldWidth - 16 &&
                          site.y >= MinY + 16 && site.y <= MaxY - 16))
                        throw std::runtime_error("Phase1Config: invalid exploration site");
                    site.materials = count.get<int>();
                    total += site.materials;
                }
                if (total != 2)
                    throw std::runtime_error("Phase1Config: early section requires two materials");
            }
            return c;
        }
    };
}
