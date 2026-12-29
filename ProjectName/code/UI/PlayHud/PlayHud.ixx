module;
#include <algorithm>
#include <cmath>

export module UI.PlayHud;
import UI.UIBase;
import MyLib.Math.Vector2;
import MyLib.Shape.Rect;
import Object.ObjectManager;
import <optional>;

export namespace ui
{
    /// <summary>地点マーカーと共有するHUD背景板の画面矩形を返す。</summary>
    /// <param name="showEnemy">最寄り敵の行を表示する場合true。</param>
    /// <returns>文字を保護する背景板の範囲（px）。</returns>
    inline shape::Rect PlayHudPanel(bool showEnemy)
    {
        return {{12, 12}, {578, showEnemy ? 268.0f : 240.0f}};
    }
    /// <summary>そのフレームの実状態から作るHUD値。ゲームオブジェクトを所有しない。</summary>
    struct HudValues
    {
        float health;
        float maxHealth;
        float progress;
        float distance;
        float remaining;
        math::Vector2f toBase;
        float baseDistance;
        bool isNear;
        bool showNearestEnemy{};
        std::optional<math::Vector2f> toEnemy{};
    };

    /// <summary>拠点から最寄りの有効敵への差分を求める。同距離は安定ID順。</summary>
    /// <param name="objects">現在のPlayに登録されたオブジェクト。</param>
    /// <param name="baseCenter">拠点中心のワールド座標（u）。</param>
    /// <returns>拠点から敵中心への差分。敵がいなければ空。</returns>
    std::optional<math::Vector2f> NearestEnemyOffset(const object::ObjectManager& objects, math::Vector2f baseCenter);

    /// <summary>状態値を表示範囲へ制限し、既存の中心間距離・NEAR基準を求める。</summary>
    /// <param name="health">拠点の現在HP。</param>
    /// <param name="progress">StageStateの進行率（0〜1）。</param>
    /// <param name="distance">StageStateの進行距離（u）。</param>
    /// <param name="remaining">StageStateの残距離（u）。</param>
    /// <param name="toBase">プレイヤー中心から拠点中心への差分（u）。</param>
    /// <returns>描画用の値。NEARは勝敗や接触判定には使わない。</returns>
    /// @param maxHealth この試行の修理上限。
    inline HudValues MakeHudValues(float health, float progress, float distance, float remaining,
        math::Vector2f toBase, float maxHealth = 100)
    {
        const float baseDistance = toBase.Length();
        return {std::clamp(health, 0.0f, maxHealth), maxHealth, std::clamp(progress, 0.0f, 1.0f),
            (std::max)(0.0f, distance), (std::max)(0.0f, remaining), toBase, baseDistance, baseDistance <= 128};
    }

    /// <summary>到達前に100%へ丸め上げない共通表示値を返す。</summary>
    /// <param name="progress">内部進行率（0〜1）。</param>
    /// <returns>0〜100の整数パーセント。</returns>
    inline int ProgressPercent(float progress)
    {
        return static_cast<int>(std::floor(std::clamp(progress, 0.0f, 1.0f) * 100));
    }

    /// <summary>色や矢印だけに依存しない8方向の短い文字表示を返す。</summary>
    /// <param name="delta">Pから拠点へのワールド差分。Y正方向は下。</param>
    /// <returns>方向文字列。同一点はHERE。</returns>
    inline const char* DirectionText(math::Vector2f delta)
    {
        if (delta.x == 0 && delta.y == 0) return "HERE";
        if (std::abs(delta.y) <= std::abs(delta.x) * 0.414214f) return delta.x > 0 ? "RIGHT" : "LEFT";
        if (std::abs(delta.x) <= std::abs(delta.y) * 0.414214f) return delta.y > 0 ? "DOWN" : "UP";
        if (delta.y > 0) return delta.x > 0 ? "DOWN-RIGHT" : "DOWN-LEFT";
        return delta.x > 0 ? "UP-RIGHT" : "UP-LEFT";
    }

    /// <summary>HP数値・バーと進行率をPlayとResultで同じ形式で描く。</summary>
    /// <param name="health">拠点の現在HP。</param>
    /// <param name="progress">進行率（0〜1）。</param>
    /// <param name="x">画面上の左端（px）。</param>
    /// <param name="y">画面上の上端（px）。</param>
    /// @param maxHealth この試行の最大HP。
    void DrawStageStatus(float health, float maxHealth, float progress, int x, int y);

    /// <summary>迎撃の光線と着弾点を画面座標で描く。</summary>
    /// <param name="start">車体中心（px）。</param>
    /// <param name="end">命中位置（px）。</param>
    /// <param name="elapsed">命中からの経過秒。表示期間中だけ呼ぶ。</param>
    void DrawInterceptorBeam(math::Vector2f start, math::Vector2f end, float elapsed);

    /// <summary>生成済みボスのゲージに使う現在HPと正の最大HP。</summary>
    struct BossHealth
    {
        float current, maximum;
    };

    /// <summary>遭遇開始後のボス情報または生成失敗時の復帰案内を描く。</summary>
    /// <param name="health">戦闘中のHP。生成失敗時のみ空。</param>
    void DrawBossPanel(std::optional<BossHealth> health);

    /// <summary>描画フレームの成長値。上限では次の必要経験値が0になる。</summary>
    struct GrowthValues
    {
        int level;
        unsigned long long totalXp, xp, nextRequired;
    };

    /// <summary>遠征中の経験値、区間名、レベルを画面下部に描く。</summary>
    /// <param name="growth">現在の成長表示値。</param>
    /// <param name="section">現在の区間番号（1始まり）。</param>
    /// <param name="sectionCount">遠征全体の区間数。</param>
    /// <param name="name">呼び出し中だけ参照する現在地の名前。</param>
    void DrawExpeditionStatus(const GrowthValues& growth, int section, int sectionCount, const char* name);

    /// <summary>Playが所有するプレイHUD。ゲーム参照を持たず、そのフレームの値だけを保持する。</summary>
    class PlayHud final : public UIBase
    {
    public:
        /// <summary>描画直前に表示値を更新する。</summary>
        /// <param name="values">現在の実状態。</param>
        /// <param name="baseScreenRect">Cameraで変換済みの拠点矩形。</param>
        void SetValues(const HudValues& values, const shape::Rect& baseScreenRect)
        { m_values = values; m_baseScreenRect = baseScreenRect; }
        /// <summary>背景、数値、方向、操作案内を順に描く。</summary>
        void Draw() override;
    private:
        int m_damageAt = 0;
        float m_previousHealth = -1;
        HudValues m_values{};
        shape::Rect m_baseScreenRect{};
    };

    /// <summary>確定したHPと進行率を表示するUI要素。</summary>
    class StageStatus final : public UIBase
    {
    public:
        /// <summary>確定値をコピーして保持する。</summary>
        /// <param name="health">終了時HP。</param>
        /// <param name="progress">終了時進行率（0〜1）。</param>
        /// @param maxHealth 終了した試行の最大HP。
        StageStatus(float health, float progress, float maxHealth) : m_health(health), m_progress(progress), m_maxHealth(maxHealth) {}
        /// <summary>プレイ中と共通の形式で確定値を描く。</summary>
        void Draw() override;
    private:
        float m_health, m_progress, m_maxHealth;
    };
}
