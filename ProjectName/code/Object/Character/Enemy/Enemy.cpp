module;
#include<DxLib.h>

module Object.Enemy;
import MyLib.Math.Vector2;
import GameSystem.Camera;
import Asset.EnemyIdle;
import <algorithm>;
import GameSystem.FrameRate;
import <cmath>;

using namespace math;

namespace object
{
    std::vector<std::shared_ptr<Enemy>> AttackNearest(const std::vector<std::shared_ptr<GameObject>>& candidates,
        Vector2f origin, float range, float damage, float interval, double& remaining, int limit)
    {
        std::vector<std::shared_ptr<Enemy>> hits;
        // 少数の対象だけ必要なので、敵一覧を並べ替えず発射済みの相手を除いて再検索する。
        for (int shot = 0; shot < limit; ++shot)
        {
            std::shared_ptr<Enemy> target;
            float nearest = range;
            for (const auto& item : candidates)
            {
                const auto enemy = std::dynamic_pointer_cast<Enemy>(item);
                if (!enemy || !enemy->CanBeAttacked() ||
                    std::find(hits.begin(), hits.end(), enemy) != hits.end()) continue;
                const float distance = origin.Distance(enemy->Center());
                if (distance <= range && (!target || distance < nearest ||
                    (distance == nearest && enemy->TargetId() < target->TargetId())))
                {
                    target = enemy;
                    nearest = distance;
                }
            }
            // TakeDamageで直前に生存を再確認し、撃破時に即座に対象外にする。
            if (!target || !target->TakeDamage(damage)) break;
            hits.push_back(target);
        }
        if (hits.empty())
        {
            remaining = 0;
            return {};
        }
        // 端数を保持するが、遅延分をまとめて発射しない。
        remaining = interval + (remaining > -interval ? remaining : 0.0);
        return hits;
    }

    Enemy::Enemy(Vector2f center, const combat::EnemyConfig& config) : m_config(config), id{}
    {
        m_pos = center;
        m_health = config.Health;
    }

    void Enemy::GetReferenceObject(std::function<std::vector<std::shared_ptr<GameObject>>(uint32_t)> referenceObj)
    {
        const auto bases = referenceObj(ObjectTag::BASE);
        m_base = bases.empty() ? std::shared_ptr<MovingBase>{} :
            std::dynamic_pointer_cast<MovingBase>(bases.front());
    }

    Enemy::~Enemy()
    {
        if (auto* mgr = ColMgrPtr(); mgr && m_colliderCreated)
        {
            mgr->Destroy(id);
        }
    }
    
    void Enemy::Init()
    {
        // 移動モーションの有無は素材表だけが決める。未定義なら従来のIdle描画を使う。
        m_motionClips = enemyIdle::FindMotionClips(m_config.look);
        if (m_motionClips)
        {
            m_animator.emplace(this);
            for (const auto& clip : *m_motionClips) m_animator->AddAnim(clip.key);
        }
        // コライダー作成
        col2d::ColliderDef def{};
        def.type = col2d::Type::DYNAMIC;
        def.localPos = m_pos;
        def.isActive = true;
        def.isTrigger = false;
        def.contactAfterMove = true;
        id = ColMgr().CreateCircleCollider(&def, m_config.Radius, MyObjectTag());
        m_colliderCreated = true;

        // 敵から拠点への片方向マスク。P/敵同士は通過し、拠点側は押し戻さない。
        ColMgr().AddMask(id, col2d::RECT, ObjectTag::BASE);
        col2d::ContactListener contact;
        contact.event = [this]() { m_touching = true; };
        ColMgr().AddEvent(id, col2d::MakeKey(col2d::RECT, ObjectTag::BASE), contact);
    }

    bool Enemy::CanBeAttacked() const
    {
        const auto* collider = m_colliderCreated && ColMgrPtr() ? ColMgr().GetCollider(id) : nullptr;
        return !(m_state & MainState::DEAD) &&
            collider && collider->GetColliderDef()->isActive;
    }

    bool Enemy::TakeDamage(float damage)
    {
        if (!CanBeAttacked() || !std::isfinite(damage) || damage <= 0) return false;
        m_health = (std::max)(0.0f, m_health - damage);
        if (m_health == 0)
        {
            // Player更新は敵更新・Stepより先。配列を走査中に削除せず、撃破だけ即時確定する。
            m_state |= MainState::DEAD;
            auto* collider = ColMgr().GetCollider(id);
            collider->GetColliderDef()->isActive = false;
            collider->SetVelocity({});
        }
        return true;
    }

    void Enemy::Update()
    {
        m_touching = false;
        m_velocity = {};
        // DEAD対象は参照が残っていても追跡しない。対象なしでは前フレームの変位も消す。
        if (!(m_state & MainState::DEAD))
            if (const auto base = m_base.lock(); base && !(base->NowState() & MainState::DEAD))
            {
                const auto delta = base->Center() - m_pos;
                const float distance = base->Center().Distance(m_pos);
                if (distance > 0.0f)
                {
                    const auto direction = delta.Norm();
                    // Colliderへ渡す値はu/sではなく変位(u)。中心の通過による往復を防ぐ。
                    const float step = m_config.TravelDistance(m_moveTime, m_deltaTime);
                    m_velocity = direction * (std::min)(distance, step);
                    m_moveTime += m_deltaTime;
                }
            }
        // 円の座標更新は既存Stepで一度だけ行う。画面内外は参照しない。
        ColMgr().GetCollider(id)->SetVelocity(m_velocity);
    }

    void Enemy::SetBossMove(const enemyIdle::MotionClip& clip, Vector2f towardBase)
    {
        m_motionKey = clip.key;
        m_facing = enemyIdle::BossFacing(towardBase, enemyIdle::Direction::W);
        m_animator.emplace(this);
        m_animator->AddAnim(m_motionKey);
        m_animator->SetFlipX(m_motionKey, m_facing == enemyIdle::Direction::E);
        m_animator->PlayAnim(m_motionKey);
    }

    void Enemy::LateUpdate()
    {
        const auto position = ColMgr().GetCollider(id)->GetColliderDef()->localPos;
        if (m_config.look == combat::EnemyConfig::Look::Boss && m_animator)
        {
            const auto delta = position - m_pos;
            m_facing = enemyIdle::BossFacing(delta, m_facing);
            // 原本が左向きなので右だけ反転する。キーを切り替えず歩調を維持する。
            m_animator->SetFlipX(m_motionKey, m_facing == enemyIdle::Direction::E);
            if (std::abs(delta.x) > 0.0001f || std::abs(delta.y) > 0.0001f)
                m_animator->Update(m_deltaTime);
            else
            {
                // 専用Idleがないため、接触停止中も先頭コマを表示したまま時計を進めない。
                m_animator->StopAnim(m_motionKey);
                m_animator->PlayAnim(m_motionKey);
            }
        }
        else if (m_config.look != combat::EnemyConfig::Look::Classic && m_config.look != combat::EnemyConfig::Look::Boss)
        {
            // 押し戻し後の実移動に合わせる。進めない接触中は前回の向きを保持する。
            m_facing = enemyIdle::Quantize(position - m_pos, m_facing, enemyIdle::GetDefinition(m_config.look).eightDirections);
            // 指示速度ではなく実変位を使い、衝突で停止した足を動かし続けない。
            if (m_animator)
            {
                const auto delta = position - m_pos;
                const bool moved = std::abs(delta.x) > 0.0001f || std::abs(delta.y) > 0.0001f;
                if (moved)
                {
                    const auto frame = enemyIdle::SelectFrame(m_facing, true);
                    // 既存の追跡時計を使う。境界フレームは更新後の状態を表示し、移動積分は変更しない。
                    const bool charging = m_config.IsCharging(m_moveTime);
                    const std::string key = enemyIdle::MotionFor(frame.source, *m_motionClips, charging).key;
                    // 同じ動作の方向変更だけ周期を引き継ぐ。Move/Chargeの切替と再開は00。
                    if (!m_motionKey.empty())
                    {
                        m_animator->Update(m_deltaTime);
                        if (m_motionKey != key)
                        {
                            const bool preservePhase = charging == m_motionCharging;
                            if (!preservePhase) m_animator->StopAnim(key);
                            m_animator->SwitchAnim(key, m_motionKey, preservePhase);
                        }
                    }
                    m_motionKey = key;
                    m_motionCharging = charging;
                    m_animator->SetFlipX(key, frame.reverseX);
                    m_animator->PlayAnim(key);
                }
                else if (!m_motionKey.empty())
                {
                    m_animator->StopAnim(m_motionKey);
                    m_motionKey.clear();
                }
            }
        }
        m_pos = position;
        // 全Colliderの帰還通知後に各敵の有効打を一度だけ精算する。
        // 非接触中も時計を進め、期限到達と接触が揃った更新でだけ攻撃する。
        if (gameSystem::FrameRate::Countdown(m_contactRemaining, m_deltaTime, true) && m_touching) OnBaseContact();
        if (!m_touching) m_contactRemaining = (std::max)(0.0, m_contactRemaining);
        m_wasTouching = m_touching;
    }

    void Enemy::OnBaseContact()
    {
        const auto base = m_base.lock();
        // 接触の事実はColliderイベントだけから受け取る。撃破済み/対象消失時は被害を出さない。
        if (!CanBeAttacked() || !base || (base->NowState() & MainState::DEAD)) return;
        if (!base->TakeDamage(m_config.contactDamage)) return;
        // 接触通知はLateUpdateで一度だけ消費し、連続接触の通常端数だけを持ち越す。
        m_contactRemaining = m_config.contactInterval +
            (m_wasTouching && m_contactRemaining > -m_config.contactInterval ? m_contactRemaining : 0.0);
    }

    void Enemy::Draw()
    {
        auto& camera = gameSystem::Camera::Instance();
        // 移動・衝突・攻撃は画面外でも更新し、完全に見えない個体の描画呼び出しだけを省く。
        if (!m_config.VisualBounds(m_pos).AABB(camera.VisibleRect())) return;
        const auto sp = camera.WorldToScreen(m_pos);
        if (m_config.look != combat::EnemyConfig::Look::Classic)
        {
            if (m_config.look == combat::EnemyConfig::Look::Boss)
            {
                if (m_animator)
                {
                    // 原本中心(48,48)を衝突円の中心に固定。比較設定の半径にも表示だけを合わせる。
                    m_animator->DrawAt(sp, 2.0f * m_config.Radius / enemyIdle::bossSize);
                    return;
                }
                // 画像を読み込まないclassic比較では従来の円を使う。
                const int x = int(sp.x), y = int(sp.y), radius = int(m_config.Radius);
                DrawCircle(x, y, radius, GetColor(165, 35, 45), TRUE);
                DrawCircle(x, y, radius - 4, GetColor(255, 180, 55), FALSE);
                DrawString(x - 16, y - 8, "BOSS", GetColor(255, 255, 255));
            }
            else
            {
                // カリング後にどちらか一方だけ描画する。Animatorの自動描画とは併用しない。
                // 48pxの中心(24,24)と足元(24,45)を32px Idleの(16,16)/(16,30)へ合わせる。
                if (MotionFrame() >= 0) m_animator->DrawAt(sp, enemyIdle::MotionScale(m_config.idleScale));
                else enemyIdle::Draw(m_config, m_facing, sp);
                // 既存の加速通知は残すが、輪郭線にして新素材の中央を塗りつぶさない。
                if (m_config.look == combat::EnemyConfig::Look::Charger && m_config.IsCharging(m_moveTime))
                    DrawCircle(int(sp.x), int(sp.y), 5, GetColor(255, 255, 255), FALSE);
            }
            return;
        }
        DrawCircle(static_cast<int>(sp.x), static_cast<int>(sp.y), static_cast<int>(m_config.Radius), GetColor(220, 60, 100), TRUE);
        DrawString(static_cast<int>(sp.x - m_config.Radius), static_cast<int>(sp.y - m_config.Radius * 2), "ENEMY", GetColor(255, 255, 255));
    }
}
