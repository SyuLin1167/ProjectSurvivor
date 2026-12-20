export module Expedition.MagicShield;

export namespace expedition
{
    // 区間ごとに作り直す。遠征状態にはレベルだけを保存する。
    class MagicShield
    {
    public:
        static constexpr int cost = 2;
        static constexpr int limit = 2;
        static constexpr int startHits = 1;
        static constexpr int capacity = 1;
        static constexpr int seconds = 20;
        static_assert(cost > 0 && startHits > 0 && startHits <= capacity && seconds > 0);

        explicit MagicShield(int level) : m_level(level), m_hits(level ? startHits : 0) {}
        int Level() const { return m_level; }
        int Hits() const { return m_hits; }
        double Remaining() const { return Waiting() ? seconds - m_elapsed : 0; }
        bool Waiting() const { return m_level >= limit && !m_hits; }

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

        void Update(float dt)
        {
            if (!Waiting() || dt <= 0) return;
            m_elapsed += dt;
            if (m_elapsed >= seconds)
            {
                m_hits = capacity;
                m_elapsed = 0;
            }
        }

    private:
        int m_level;
        int m_hits;
        double m_elapsed{};
    };
}
