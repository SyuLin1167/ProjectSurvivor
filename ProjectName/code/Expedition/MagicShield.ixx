export module Expedition.MagicShield;
import Expedition.CaravanUpgradeConfig;

export namespace expedition
{
    // 区間ごとに作り直す。遠征状態にはレベルだけを保存する。
    class MagicShield
    {
    public:
        /// <summary>区間ごとに防御回数を初期化し、前区間の待機時間を持ち越さない。</summary>
        /// <param name="level">遠征中の取得段階。</param>
        /// <param name="rules">開始回数・保持上限・再付与秒数のコピー。</param>
        MagicShield(int level, MagicRules rules)
            : m_rules(rules), m_level(level), m_hits(level ? rules.startHits : 0) {}
        int Level() const { return m_level; }
        int Hits() const { return m_hits; }
        /// <summary>本体被弾でリセットされる待機の残り時間を取得する。</summary>
        /// <returns>再付与までの秒数。待機外は0。</returns>
        double Remaining() const { return Waiting() ? m_rules.seconds - m_elapsed : 0; }
        /// <summary>購入上限ではなく解放段階と残り回数で再付与を判定する。</summary>
        /// <returns>魔導防御を使い切った解放済みの状態ならtrue。</returns>
        bool Waiting() const { return m_level >= MagicRules::RechargeLevel && !m_hits; }

        bool Block()
        {
            if (!m_hits) return false;
            --m_hits;
            m_elapsed = 0;
            return true;
        }

        void OnHullDamage()
        {
            if (Waiting()) m_elapsed = 0;
        }

        /// <summary>待機中だけゲーム時間を進め、満了時に保持上限まで再付与する。</summary>
        /// <param name="dt">経過ゲーム秒。</param>
        void Update(float dt)
        {
            if (!Waiting() || dt <= 0) return;
            m_elapsed += dt;
            if (m_elapsed >= m_rules.seconds)
            {
                m_hits = m_rules.capacity;
                m_elapsed = 0;
            }
        }

    private:
        MagicRules m_rules;
        int m_level;
        int m_hits;
        double m_elapsed{};
    };
}
