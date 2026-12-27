module;
#include <DxLib.h>

module Scene.Play;

import MyLib.KeyStatus;
import MyLib.Shape.Rect;
import Scene.Title;
import Scene.Result;
import Scene.LevelUp;
import Scene.Relay;
import Scene.LoadingScene;
import UI.PlayHud;
import Object.ObjectManager;
import Object.Player;
import Object.Enemy;
import ObjectTag;
import Object.EnemyConfig;
import Object.PlayerAttackConfig;
import Scene.StageConfig;
import MyLib.File.FileSystem;
import Object.Map;
import Object.MovingBase;
import GameSystem.Camera;
import GameSystem.FrameRate;
import Asset.AlphaSprites;
import Asset.EnemyIdle;
import Asset.PlayerGuard;
import Asset.ArcaneCaravan;
import AppContext;

using namespace gameSystem;

namespace scene
{
    namespace
    {
        /// <summary>通常中断とボス生成失敗からの復帰に同じ遷移先を使う。</summary>
        /// <returns>フレーム末尾でタイトルを生成する置換要求。</returns>
        CmdReplace ReturnToTitle()
        {
            return CmdReplace{ [] { return std::make_shared<Title>(); } };
        }

        /// <summary>新規遠征の依頼を一度読み、読込境界で受注可能かを保証する。</summary>
        /// <param name="id">依頼選択またはRetryからのID。</param>
        /// <returns>検証済みの解放済み依頼。不正時はLoadingSceneの失敗処理へ伝播する。</returns>
        quest::QuestConfig LoadDepartureQuest(const std::string& id)
        {
            auto selected = quest::FindQuest(id);
            const auto& record = AppCtx::Campaign();
            if (!record.Ready() || !quest::IsUnlocked(selected, record.Progress()))
                throw std::logic_error("Cannot depart on a locked quest");
            return selected;
        }

        /// @brief 試行開始時にJSONを読み、設定型の検証を適用する。
        /// @param name 設定ファイルの名前。
        /// @return 検証済みの設定。失敗は読み込み元へ伝播する。
        template<class Config>
        Config LoadConfig(const char* name)
        {
            auto& files = AppCtx::FileSystem();
            return Config::FromJson(files.jsonIO.Load(files.GetDataDir() / name));
        }

        /// @brief ステージで使用する敵設定から試行専用の生成器を作る。
        /// @param world マップ寸法と戦闘モードを含む設定。
        /// @param state 検証済み依頼と選択ノードを持つ遠征状態。
        /// @return 初期状態の生成器。
        object::EnemySpawner CreateSpawner(const stage::StageConfig& world, const expedition::ExpeditionState& state)
        {
            auto& files = AppCtx::FileSystem();
            const auto data = files.jsonIO.Load(files.GetDataDir() / "EnemyConfig");
            auto spawnData = files.jsonIO.Load(files.GetDataDir() / "EnemySpawnConfig");
            // classic/C1では配分を上書きしない。区間開始時だけ確定し、更新へ依頼判定を持ち込まない。
            auto spawn = state.BuildSpawnConfig(spawnData);
            spawn.relaxedOpening = world.relaxedOpening && state.Section() == 1;
            const auto& order = state.EnemyRoster(world.alphaCombat, spawn);
            return object::EnemySpawner(spawn,
                combat::EnemyConfig::FromJson(data), {world.WorldWidth, world.WorldHeight},
                world.alphaCombat ? &data.at("alphaTypes") : nullptr, order);
        }
    }

    Play::Play(std::string id) : Play(expedition::ExpeditionState(LoadDepartureQuest(id), LoadConfig<progression::Config>("ProgressionConfig"))) {}

    Play::Play(expedition::ExpeditionState state) : Play(LoadConfig<stage::StageConfig>("Phase1Config"), std::move(state)) {}

    Play::Play(const stage::StageConfig& world, expedition::ExpeditionState state)
        : m_expedition(std::move(state)), m_stage(world.BaseCenter.x, world.TrialEndX, m_expedition.IsFinalSection()), m_spawner(CreateSpawner(world, m_expedition)),
          m_showNearestEnemy(world.showNearestEnemy), m_useCaravanArt(world.alphaCombat)
    {
        if (m_expedition.IsFinalSection())
        {
            auto& files = AppCtx::FileSystem();
            // 依頼の解決は区間開始時だけ。通常敵や追跡AIは依頼IDを参照しない。
            const enemyIdle::MotionClip* move = nullptr;
            if (world.alphaCombat)
            {
                move = &enemyIdle::bossMoves.at(m_expedition.quest.id);
                enemyIdle::LoadBoss(*move);
            }
            m_boss.emplace(combat::EnemyConfig::BossFromJson(files.jsonIO.Load(files.GetDataDir() / "BossConfig")),
                math::Vector2f{world.WorldWidth, world.WorldHeight}, move);
        }
        const auto initial = LoadConfig<combat::PlayerAttackConfig>("PlayerAttackConfig");
        m_player = new object::Player(world, initial);
        m_interceptor.Configure(initial);
        m_objManager->AddObject(m_player);
        auto* map = new object::Map(world, m_expedition.CurrentNode().terrain);
        m_objManager->AddObject(map);
        m_base = new object::MovingBase(world, m_expedition.health, m_expedition.maxHealth,
            m_expedition.IsFinalSection(), m_expedition.materials, m_expedition.startingShields, m_expedition.magicLevel,
            m_expedition.DriveMultiplier(), m_expedition.Section(), m_expedition.CurrentNode().route.siteBonus);
        m_expedition.startingShields = 0;
        m_objManager->AddObject(m_base);
        if (world.alphaCombat)
        {
            m_drops.emplace(m_objManager->Colliders());
            map->LoadTiles();
            arcaneCaravan::Load();
            playerGuard::Load(); // 画像不要のclassic比較経路は維持する。
            alphaSprites::Load();
            enemyIdle::Load();
        }
    }

    void Play::Init()
    {
        m_objManager->InitBeforeUpdate();
        ApplyGrowth();
        // 全Object初期化後にカメラを合わせ、ロード時間をプレイへ持ち越さない。
        Camera::Instance().Update();
        FrameRate::ResetSimulationTime();
    }

    SceneCmd Play::Start(std::shared_ptr<SceneBase> hold, std::string id)
    {
        return CmdReplace{ [hold = std::move(hold), id]() mutable {
            return std::make_shared<LoadingScene>(LoadPolicy::PROGRESS,
                [id]() { return std::make_shared<Play>(id); }, std::move(hold));
        } };
    }

    SceneCmd Play::Continue(std::shared_ptr<SceneBase> hold, expedition::ExpeditionState state)
    {
        return CmdReplace{ [hold = std::move(hold), state = std::move(state)]() mutable {
            return std::make_shared<LoadingScene>(LoadPolicy::PROGRESS,
                [state]() { return std::make_shared<Play>(state); }, std::move(hold));
        } };
    }

    expedition::ExpeditionState Play::Snapshot() const
    {
        auto state = m_expedition;
        state.health = m_base->Health();
        state.materials = m_base->Materials();
        state.maxHealth = m_base->MaxHealth();
        return state;
    }

    void Play::ApplyGrowth()
    {
        // Playerのコンポーネント生成後に適用し、区間再開でも基礎値から一度だけ計算する。
        const auto& route = m_expedition.CurrentNode().route;
        m_player->ApplyProgression(m_expedition.growth, route.damageMultiplier, route.rangeMultiplier);
        m_experience.SetMagnetRadius(object::ExperienceDrops::MagnetRadius *
            m_expedition.growth.Multiplier(progression::Upgrade::Magnet));
        m_growthDirty = false;
    }

    void Play::Interceptor::Configure(const combat::PlayerAttackConfig& initial)
    {
        m_attack = {initial.Range * 0.6f, initial.Damage * 0.5f, initial.Interval * 1.5f};
    }

    std::optional<math::Vector2f> Play::Interceptor::Update(float dt, object::ObjectManager& objects,
        const object::MovingBase& base)
    {
        if (base.Health() <= 0) return {};
        FrameRate::Countdown(m_beamTime, dt);
        if (!FrameRate::Countdown(m_remaining, dt, true)) return {};
        const auto hits = object::AttackNearest(objects.GetObjForTag(object::ENEMY),
            base.Center(), m_attack.Range, m_attack.Damage, m_attack.Interval, m_remaining, 1);
        if (hits.empty()) return {};
        const auto& target = hits.front();
        m_beamTime = BeamDuration;
        m_impact = target->Center();
        if (target->Health() <= 0) return m_impact;
        return {};
    }

    std::optional<Play::Interceptor::Beam> Play::Interceptor::VisibleBeam() const
    {
        if (m_beamTime <= 0) return {};
        return Beam{m_impact, BeamDuration - m_beamTime};
    }

    void Play::DrawInterceptor() const
    {
        const auto beam = m_interceptor.VisibleBeam();
        if (!beam) return;
        const auto start = Camera::Instance().WorldToScreen(m_base->Center());
        const auto end = Camera::Instance().WorldToScreen(beam->impact);
        ui::DrawInterceptorBeam(start, end, beam->elapsed);
    }

    CmdPush Play::RequestLevelUp()
    {
        // 選択中は能力を再計算せず、全選択を終えてPlayに戻ったときだけ反映する。
        m_growthDirty = true;
        return CmdPush{ [this] {
            const float baseRange = m_player->BaseRange() * m_expedition.CurrentNode().route.rangeMultiplier;
            return std::make_shared<LevelUp>(m_expedition.growth, baseRange);
        } };
    }

    std::optional<CmdReplace> Play::CheckStageEnd()
    {
        // 同時成立時の優先順位（敗北、成功、中断）はStageStateだけが決める。
        const auto end = m_stage.Advance(m_base->Center().x, m_base->Health(),
            input::KeyStatus::CheckKey(keyType.R, ON_PRESS), m_boss && m_boss->Defeated());
        if (end == StageEnd::None) return std::nullopt;
        if (end == StageEnd::Aborted) return ReturnToTitle();

        if (end == StageEnd::Success)
        {
            // 中継では攻略記録に触れず、現在の区間終了値だけを引き継ぐ。
            if (!m_expedition.IsFinalSection())
                return CmdReplace{ [state = Snapshot()] { return std::make_shared<Relay>(state); } };

            // 最終成功だけ記録する。保存失敗時もResultで再保存を案内する。
            AppCtx::Campaign().RecordClear(m_expedition.quest.id);
        }

        // 最終成功と敗北は旧Playの破棄後も使える値を渡す。
        return CmdReplace{ [result = m_stage.ResultValue(), state = Snapshot()] {
            return std::make_shared<Result>(result, state);
        } };
    }

    SceneCmd Play::Update()
    {
        // 事前判定。待機は遷移なしでこのフレームを終了し、保留中の選択よりも優先する。
        if (m_stage.Finished()) return std::monostate{};
        if (m_boss && m_boss->Failed())
        {
            if (input::KeyStatus::CheckKey(keyType.R, ON_PRESS)) return ReturnToTitle();
            return std::monostate{};
        }

        // 前フレームからの保留は即時に返し、連続選択の間にゲーム時間を進めない。
        if (m_expedition.growth.Pending() > 0) return RequestLevelUp();
        if (m_growthDirty) ApplyGrowth();

        // プレイヤー更新前に迎撃。撃破位置だけを保持し、敵への参照を残さない。
        const auto intercepted = m_expedition.interceptor
            ? m_interceptor.Update(FrameRate::GetDeltaTime(), *m_objManager, *m_base) : std::nullopt;
        m_objManager->Update();

        // 接触被害とLateUpdateを反映してから判定し、終了時は回収・生成を行わない。
        if (auto transition = CheckStageEnd()) return std::move(*transition);

        UpdateRewards(intercepted);

        // 新たな選択は予約のみ。移動に使った同じdtで探索と生成まで処理してから返す。
        SceneCmd next = std::monostate{};
        if (m_expedition.growth.Pending() > 0) next = RequestLevelUp();

        // 接触通知による納品は既に終了。ここで拾った素材は次回以降の接触で納品する。
        m_base->CheckPickup(m_player->Center(), m_player->pData.size);
        if (UpdateSpawnsAndCheckFailure()) return std::monostate{};
        return next;
    }

    void Play::UpdateRewards(std::optional<math::Vector2f> intercepted)
    {
        // 継続時は既存分を先に回収し、このフレームの撃破報酬は次回から拾えるようにする。
        if (m_drops)
        {
            m_drops->Collect(FrameRate::GetDeltaTime(), *m_player, *m_base);
        }
        m_experience.Update(FrameRate::GetDeltaTime(), m_player->Center());
        // 抽選順を固定するため、迎撃を先に処理し、プレイヤーの撃破列を一度だけ消費する。
        const auto reward = [this](math::Vector2f position) {
            m_experience.Add(position);
            if (m_drops) m_drops->Roll(position);
        };
        if (intercepted) reward(*intercepted);
        for (const auto& position : m_player->TakeKillPositions()) reward(position);
        m_expedition.growth.AddExperience(m_experience.TakeExperience());
    }

    bool Play::UpdateSpawnsAndCheckFailure()
    {
        if (m_boss && m_base->Center().x >= m_base->EndX())
        {
            // 到達フレームから通常生成を止め、既存敵・アイテム・成長の更新はそのまま続ける。
            m_boss->Start(*m_objManager, *m_base, m_player->Center(), Camera::Instance().VisibleRect());
            if (m_boss->Failed())
            {
                // 生成失敗時は予約したPushを返さず、次回からRによる復帰だけを受け付ける。
                ErrorLogFmtAdd("Boss spawn failed: no safe offscreen candidate within approach time. R returns to Title.");
                return true;
            }
        }
        else
        {
            m_spawner.Update(FrameRate::GetDeltaTime(), *m_objManager, *m_base, m_player->Center());
        }
        return false;
    }

    void Play::PrepareHud()
    {
        // 初回描画も含め、そのPlayの実値を読む。共有・静的なHUD状態を残さない。
        const auto result = m_stage.ResultValue();
        auto hud = ui::MakeHudValues(m_base->Health(), result.progress,
            m_stage.Distance(), m_stage.RemainingDistance(), m_base->Center() - m_player->Center(), m_base->MaxHealth());
        // 描画時の中心座標だけを保持し、撃破・再試行をまたいで敵参照を残さない。
        hud.showNearestEnemy = m_showNearestEnemy;
        if (m_showNearestEnemy) hud.toEnemy = ui::NearestEnemyOffset(*m_objManager, m_base->Center());
        const auto topLeft = Camera::Instance().WorldToScreen(m_base->Center() - m_base->Size().Half());
        shape::Rect bounds{topLeft, m_base->Size()};
        if (m_useCaravanArt) bounds = arcaneCaravan::VisualBounds(topLeft, m_base->Size());
        m_hud.SetValues(hud, bounds);
    }

    void Play::DrawBossStatus() const
    {
        // 出現前はパネルなし。生成失敗時には敵が存在しないためHPを取得しない。
        if (m_boss && m_boss->Started())
        {
            std::optional<ui::BossHealth> health;
            if (!m_boss->Failed())
                health = ui::BossHealth{m_boss->Health(), m_boss->MaxHealth()};
            ui::DrawBossPanel(health);
        }
    }

    void Play::DrawExpeditionStatus() const
    {
        const auto& growth = m_expedition.growth;
        ui::DrawExpeditionStatus({growth.Level(), growth.TotalXp(), growth.Xp(), growth.NextRequired()},
            m_expedition.Section(), m_expedition.SectionCount(), m_expedition.CurrentNode().name.c_str());
    }

    void Play::Draw()
    {
        // ワールドと迎撃を先に描き、ドロップと画面UIをその上に重ねる。
        m_objManager->Draw();
        DrawInterceptor();
        PrepareHud();
        if (m_drops) m_drops->DrawField();
        m_experience.DrawField();

        // 探索表示は通常HUDの背景板を共有するため最後に描く。
        m_hud.Draw();
        DrawBossStatus();
        DrawExpeditionStatus();
        if (m_drops) m_drops->DrawStatus(m_player->BoostSeconds());
        m_base->DrawExploration(ui::PlayHudPanel(m_showNearestEnemy));
    }
}
