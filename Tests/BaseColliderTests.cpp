#include <json.hpp>
#include <functional>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <thread>
#include <limits>

import Collider.ColliderManager;
import Collider;
import ObjectTag;
import Object.BaseMotion;
import GameSystem.Camera;
import GameSystem.CameraGeometry;
import MyLib.Math.Vector2;
import MyLib.Shape.Rect;
import Object.Enemy;
import Asset.EnemyIdle;
import Asset.PlayerGuard;
import Asset.ArcaneCaravan;
import Asset.Animation;
import Component.Animator;
import Component;
import Component.ComponentManager;
import Object.Player;
import Scene.StageConfig;
import Expedition.ExpeditionState;
import Expedition.CaravanUpgradeConfig;
import Expedition.MagicShield;
import Expedition.ExpeditionMap;
import Scene.Relay;
import Scene.LevelUp;
import Quest.QuestCatalog;
import Object.CombatDrops;
import Object.ExperienceDrops;
import Object.PlayerAttackConfig;
import <algorithm>;
import Object.EnemyConfig;
import Object.EnemySpawner;
import Object.BossEncounter;
import Object.SpawnPosition;
import MyLib.File.FileSystem;
import MyLib.File.JsonValue;
import Object.MovingBase;
import Object.ObjectManager;
import GameSystem.FrameRate;
import AppContext;
import Scene.LoadingScene;
import Scene.SceneBase;
import Scene.SceneManager;
import Progression.ProgressionState;
import <stack>;
import Scene.Play;
import Scene.Result;
import Scene.Title;

import Scene.StageState;
import UI.PlayHud;
import UI.DisplayElements;
import UI.UIManager;
import <stdexcept>;

/// <summary>描画なしの回帰用コンテキストに、本番と同じRun再生定義を登録する。</summary>
void ActivateTestContext()
{
    gameSystem::AppCtx::Activate();
    for (const auto& clip : playerGuard::definitions)
        gameSystem::AppCtx::AssetMgr().Fetch<asset::Animation>()->CreateAnim(playerGuard::WalkDefinition(clip));
    gameSystem::AppCtx::AssetMgr().Fetch<asset::Animation>()->CreateAnim(arcaneCaravan::MoveDefinition());
    // 画像ハンドルは実画面で検証する。ここでは本番Animatorの時計・遷移を検証する。
    for (const auto& [look, clips] : enemyIdle::motionDefinitions)
    for (const auto& clip : clips)
        gameSystem::AppCtx::AssetMgr().Fetch<asset::Animation>()->CreateAnim(enemyIdle::MotionDefinition(clip));
}

/// <summary>ビルド時にテスト出力へ配置された車体設定を本番と同じ境界で読む。</summary>
/// <returns>遠征へ値で渡す検証済み設定。</returns>
expedition::CaravanUpgradeConfig ReadCaravanSettings()
{
    auto& files = gameSystem::AppCtx::FileSystem();
    return expedition::CaravanUpgradeConfig::FromJson(files.jsonIO.Load(files.GetDataDir() / "CaravanUpgradeConfig"));
}

/// @brief 各ケースが用意した現在のJSONから、本番と同じ検証済み設定を得る。
/// @return テスト中のステージ設定。
stage::StageConfig ReadStageConfig()
{
    auto& files = gameSystem::AppCtx::FileSystem();
    return stage::StageConfig::FromJson(files.jsonIO.Load(files.GetDataDir() / "Phase1Config"));
}

/// @brief テスト用の攻撃設定とステージ設定をプレイヤーに渡す。
/// @return ObjectManagerに所有権を渡す新規個体。
object::Player* CreateStagePlayer()
{
    auto& files = gameSystem::AppCtx::FileSystem();
    return new object::Player(ReadStageConfig(), combat::PlayerAttackConfig::FromJson(
        files.jsonIO.Load(files.GetDataDir() / "PlayerAttackConfig")));
}

/// <summary>回帰条件に失敗した場合は理由を表示してテストを終了する。</summary>
/// <param name="condition">成立を期待する検証条件。</param>
/// <param name="message">条件不成立時に表示する理由。</param>
void require(bool condition, const char* message)
{
    if (!condition) { std::cerr << message << '\n'; std::exit(1); }
}

/// <summary>シーン回帰では専用保存先を使い、利用者の攻略記録へ一切触れない。</summary>
void PrepareCampaignFixture()
{
    auto& record = gameSystem::AppCtx::Campaign();
    record = campaign::CampaignSession(std::filesystem::absolute(".verification/campaign-regression.json"));
    require(record.StartNew(), "Create isolated campaign fixture");
    record.RecordClear("pilgrim"); // 既存の両依頼回帰用。解放条件自体は別ケースで検証する。
}

/// <summary>拠点矩形への円の食い込みが誤差範囲内か検証する。</summary>
/// <param name="enemy">半径16uの試作敵。</param>
/// <param name="base">96×64uの試作拠点。</param>
void RequireOutsideBase(const object::Enemy& enemy, const object::MovingBase& base)
{
    const auto center = enemy.Center();
    const auto b = base.Center();
    const math::Vector2f nearest{std::clamp(center.x, b.x - 48, b.x + 48),
        std::clamp(center.y, b.y - 32, b.y + 32)};
    require((center - nearest).Length() >= 15.99f, "Enemy stays outside base rectangle");
}

/// <summary>型検索の空振りで登録を増やさず、取得した共有参照が解除後も個体を保持することを確認する。</summary>
void VerifyComponentLookup()
{
    struct Probe final : component::ComponentBase {};
    component::ComponentManager components;
    const auto& view = components;
    require(!components.GetComponent<Probe>() && !view.HasComponent<Probe>(), "Missing lookup does not insert");
    auto owner = components.AddComponent<Probe>();
    auto snapshot = components.GetComponent<Probe>();
    require(view.HasComponent<Probe>() && snapshot == owner, "Exact component type resolves to the same owner");
    components.RemoveComponent<Probe>();
    require(!view.HasComponent<Probe>() && !components.GetComponent<Probe>() && snapshot == owner,
        "Removal clears registration without invalidating acquired ownership");
}

/// <summary>同種個体の削除で他個体のカテゴリ登録を失わないことを確認する。</summary>
void VerifyCategoryLifetime()
{
    col2d::ColliderManager manager;
    col2d::ColliderDef def{};
    const auto base = manager.CreateRectCollider(&def, {96, 64}, object::BASE);
    const auto first = manager.CreateCircleCollider(&def, 16, object::ENEMY);
    const auto second = manager.CreateCircleCollider(&def, 16, object::ENEMY);
    const auto key = col2d::MakeKey(col2d::CIRCLE, object::ENEMY);
    int notifications = 0;
    manager.AddMask(base, col2d::CIRCLE, object::ENEMY);
    col2d::ContactListener listener;
    listener.event = [&]() { ++notifications; };
    manager.AddEvent(base, key, listener);
    manager.Destroy(first);
    require(manager.GetCollider(first) == nullptr && manager.GetCollider(second) != nullptr, "Individual ID destruction");
    require(manager.GetCollider(base)->GetFilter().HasMask(key), "Category mask survives sibling destruction");
    manager.GetCollider(base)->TriggerEvent(key, {});
    require(notifications == 1, "Category event survives sibling destruction");
    manager.Destroy(second);
    const auto replacement = manager.CreateCircleCollider(&def, 16, object::ENEMY);
    require(manager.GetCollider(first) == nullptr && manager.GetCollider(second) == nullptr, "Stale generation stays invalid");
    manager.GetCollider(base)->TriggerEvent(key, {});
    require(notifications == 2 && manager.GetCollider(replacement), "Category registration survives respawn");
}

/// <summary>移動後解決の生成順独立性と、片側だけのトリガーでも押し戻さない契約を検証する。</summary>
void VerifyContactResolution()
{
    for (int trigger = 0; trigger < 3; ++trigger)
        for (bool reverse : {false, true})
        {
            col2d::ColliderManager manager;
            col2d::ColliderDef b{}, e{};
            b.localPos = {720, 2016}; b.isActive = true; b.isTrigger = trigger == 1;
            e.localPos = {832, 2048}; e.isActive = true; e.isTrigger = trigger == 2;
            e.contactAfterMove = true;
            col2d::ColliderID base, enemy;
            if (reverse) enemy = manager.CreateCircleCollider(&e, 16, object::ENEMY);
            base = manager.CreateRectCollider(&b, {96, 64}, object::BASE);
            if (!reverse) enemy = manager.CreateCircleCollider(&e, 16, object::ENEMY);
            manager.AddMask(enemy, col2d::RECT, object::BASE);
            int contacts = 0;
            col2d::ContactListener event;
            event.event = [&]() { ++contacts; };
            manager.AddEvent(enemy, col2d::MakeKey(col2d::RECT, object::BASE), event);
            manager.GetCollider(base)->SetVelocity({2, 0});
            manager.GetCollider(enemy)->SetVelocity({-3, 0});
            manager.Step();
            require(contacts == 1, "Collider event is emitted once in either creation order");
            require(manager.GetCollider(base)->GetColliderDef()->localPos.x == 722, "Base is never pushed back");
            require(manager.GetCollider(enemy)->GetColliderDef()->localPos.x == (trigger ? 829 : 834),
                "Solid enemy is resolved; either trigger suppresses resolution");
        }
}

/// <summary>実Enemy/ObjectManagerで追跡、対象消失、シーン単位の破棄を検証する。</summary>
void VerifyEnemyPursuit()
{
    ActivateTestContext();
    auto& files = gameSystem::AppCtx::FileSystem();
    std::filesystem::create_directories(files.GetDataDir());
    std::filesystem::copy_file("ProjectName/resources/data/Phase1Config.json",
        files.GetDataDir() / "Phase1Config.json", std::filesystem::copy_options::overwrite_existing);
    // テスト中だけ実体は非constの時間値を固定し、本番用の時間注入APIを増やさない。
    auto& dt = const_cast<float&>(gameSystem::FrameRate::GetDeltaTime());
    const float previousDt = dt;
    const auto source = files.jsonIO.Load("ProjectName/resources/data/EnemyConfig.json");
    const auto initial = combat::EnemyConfig::FromJson(source);
    require(initial.Health == 30 && initial.Radius == 16 && initial.Speed == 120, "Committed JSON matches approved defaults");
    auto invalid = source;
    invalid["speed"] = 141;
    bool rejected = false;
    try { combat::EnemyConfig::FromJson(invalid); }
    catch (const std::exception&) { rejected = true; }
    require(rejected, "JSON rejects speed outside delegated range");
    for (int scenario = 0; scenario < 4; ++scenario)
    {
        // 最後の60fpsではメモリ上のJSONだけを変更し、速度と明示配置の反映を実Enemyで測る。
        auto data = source;
        const bool changed = scenario == 3;
        const int fps = scenario == 0 ? 30 : scenario == 2 ? 120 : 60;
        if (changed) data["speed"] = 140;
        auto config = combat::EnemyConfig::FromJson(data);
        config.look = combat::EnemyConfig::Look::Normal;
        dt = 1.0f / fps;
        object::ObjectManager objects;
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(base);
        const std::vector<math::Vector2f> positions{{changed ? 1344.0f : 1280.0f, 2048}, {1024,1728}, {1024,2368}};
        for (auto position : positions)
            objects.AddObject(new object::Enemy(position, config));
        objects.InitBeforeUpdate();
        auto enemies = objects.GetObjForTag(object::ENEMY);
        std::weak_ptr<object::GameObject> removed = enemies.front();
        const auto start = enemies.front()->AccessPos().NowPos();
        require(std::dynamic_pointer_cast<object::Enemy>(enemies.front())->Facing() == enemyIdle::Direction::E, "New enemy starts facing east");
        require(std::dynamic_pointer_cast<object::Enemy>(enemies.front())->MotionFrame() == -1, "New enemy has no old Walk state");
        require(start == positions.front(), "Explicit spawn center reaches actual Enemy");
        for (int frame = 0; frame < fps; ++frame) objects.Update();
        const auto end = enemies.front()->AccessPos().NowPos();
        require(std::dynamic_pointer_cast<object::Enemy>(enemies.front())->Facing() == enemyIdle::Direction::W, "Actual collider displacement changes facing west");
        require(std::dynamic_pointer_cast<object::Enemy>(enemies.front())->MotionFrame() >= 0, "Actual west pursuit plays Walk");
        const float displacement = (end - start).Length();
        require(std::abs(displacement - config.Speed) < 0.1f, "Enemy speed uses elapsed seconds");
        require(std::abs(base->Center().x - 848) < 0.1f, "Enemy does not obstruct caravan");
        std::cout << "Enemy " << fps << "fps configured=" << config.Speed << " first-second displacement=" << displacement << "u\n";
        for (int frame = 0; frame < fps * 9; ++frame)
        {
            objects.Update();
            for (const auto& enemy : enemies)
                RequireOutsideBase(*std::dynamic_pointer_cast<object::Enemy>(enemy), *base);
        }
        for (const auto& enemy : enemies)
            require((enemy->AccessPos().NowPos() - base->Center()).Length() < 100, "Three enemies converge on caravan exterior");
        objects.RemoveObject(enemies.front().get());
        enemies.erase(enemies.begin());
        require(removed.expired(), "Enemy removed without retained ownership");
        // 参照先だけを消して、弱参照が失効した後も残りの敵を更新できることを確認する。
        objects.RemoveObject(base);
        const auto stopped = enemies.front()->AccessPos().NowPos();
        const auto stoppedFacing = std::dynamic_pointer_cast<object::Enemy>(enemies.front())->Facing();
        for (int frame = 0; frame < fps; ++frame) objects.Update();
        require((enemies.front()->AccessPos().NowPos() - stopped).Length() == 0, "Missing target stops pursuit");
        require(std::dynamic_pointer_cast<object::Enemy>(enemies.front())->Facing() == stoppedFacing, "Stationary enemy retains facing");
        require(std::dynamic_pointer_cast<object::Enemy>(enemies.front())->MotionFrame() == -1, "Actual stopped enemy returns to Idle");
        enemies.clear(); // Managerより前にテスト側の共有参照を解放する。
    }
    // 実際のCollider変位から全8方向を選ぶ。新規個体は常に00で始まる。
    const std::array<math::Vector2f, 8> travel{{{0,-1},{1,-1},{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1}}};
    dt = 1.0f / 60;
    for (const auto look : {combat::EnemyConfig::Look::Normal, combat::EnemyConfig::Look::Runner, combat::EnemyConfig::Look::Heavy, combat::EnemyConfig::Look::Charger})
    for (int direction = 0; direction < 8; ++direction)
    {
        if (!enemyIdle::GetDefinition(look).eightDirections && direction % 2 != 0) continue;
        object::ObjectManager objects;
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(base);
        auto config = initial;
        config.look = look;
        auto* enemy = new object::Enemy(ReadStageConfig().BaseCenter - travel[direction] * 500, config);
        objects.AddObject(enemy);
        objects.InitBeforeUpdate();
        objects.Update();
        const auto facing = static_cast<enemyIdle::Direction>(direction);
        const auto source = enemyIdle::SelectFrame(facing, true).source;
        require(enemy->Facing() == facing && enemy->MotionKey() == enemyIdle::MotionFor(source, look).key,
            "Actual enemy selects directional Run");
        require(enemy->MotionFrame() == 0, "Newly moving enemy starts at zero");
        objects.RemoveObject(base);
        objects.Update();
        require(enemy->MotionFrame() == -1 && enemy->Facing() == facing, "Both types stop at Idle with retained facing");
    }
    // AIの既存時計と実Collider移動を通し、複数回のMove/Charge切替と停止を確認する。
    for (int fps : {30,60,120})
    for (int direction : {0,2,4,6})
    {
        dt = 1.0f / fps;
        object::ObjectManager objects;
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(base);
        auto config = initial;
        config.look = combat::EnemyConfig::Look::Charger;
        config.chargeMultiplier = 2;
        config.chargeWait = 3;
        config.chargeDuration = 0.6;
        auto* enemy = new object::Enemy(ReadStageConfig().BaseCenter - travel[direction] * 3000, config);
        objects.AddObject(enemy);
        objects.InitBeforeUpdate();
        require(enemy->MotionFrame() == -1, "Fresh Charger has no animation state");
        double elapsed = 0;
        bool previousCharge = false;
        int transitions = 0;
        for (int tick = 0; tick < fps * 7; ++tick)
        {
            objects.Update();
            elapsed += dt;
            const bool charging = config.IsCharging(elapsed);
            const auto source = enemyIdle::SelectFrame(enemy->Facing(), true).source;
            require(enemy->MotionKey() == enemyIdle::MotionFor(source, config.look, charging).key,
                "Actual AI selects Move or Charge for every direction");
            if (charging != previousCharge)
            {
                require(enemy->MotionFrame() == 0, "Motion change resets to frame zero");
                ++transitions;
            }
            previousCharge = charging;
        }
        require(transitions == 3 && previousCharge, "Move Charge Move Charge follows original AI cycle");
        objects.RemoveObject(base);
        objects.Update();
        require(enemy->MotionFrame() == -1 && enemy->MotionKey().empty(), "Stopped Charge returns to Idle");
    }
    // 未定義種は移動中もRunを作らず、Idle/専用描画を維持する。
    for (const auto look : {combat::EnemyConfig::Look::Classic, combat::EnemyConfig::Look::Boss})
    {
        require(enemyIdle::FindMotionClips(look) == nullptr, "Undefined Run has no A1 fallback");
        object::ObjectManager objects;
        objects.AddObject(new object::MovingBase(ReadStageConfig()));
        auto config = initial;
        config.look = look;
        auto* enemy = new object::Enemy(ReadStageConfig().BaseCenter - math::Vector2f{500,0}, config);
        objects.AddObject(enemy);
        objects.InitBeforeUpdate();
        const auto before = enemy->Center();
        objects.Update();
        require(enemy->Center().x > before.x && enemy->MotionFrame() == -1 && enemy->MotionKey().empty(),
            "Moving undefined type keeps Idle or dedicated rendering");
    }
    dt = previousDt;
    gameSystem::AppCtx::Deactivate();
    std::cout << "PASS: actual Enemy/ObjectManager pursuit and target destruction\n";
}

/// <summary>実Player/Enemyで自動攻撃の選択、間隔、撃破、再試行を検証する。</summary>
void VerifyAutoAttack()
{
    ActivateTestContext();
    auto& files = gameSystem::AppCtx::FileSystem();
    for (const auto name : {"Phase1Config.json", "PlayerAttackConfig.json"})
        std::filesystem::copy_file(std::filesystem::path("ProjectName/resources/data") / name,
            files.GetDataDir() / name, std::filesystem::copy_options::overwrite_existing);
    const auto config = combat::EnemyConfig::FromJson(files.jsonIO.Load("ProjectName/resources/data/EnemyConfig.json"));
    auto& dt = const_cast<float&>(gameSystem::FrameRate::GetDeltaTime());
    const auto previousDt = dt;
    auto attackData = files.jsonIO.Load("ProjectName/resources/data/PlayerAttackConfig.json");
    const auto attack = combat::PlayerAttackConfig::FromJson(attackData);
    require(attack.Range == 160 && attack.Damage == 10 && attack.Interval == 0.5f, "Approved attack defaults");
    attackData["damage"] = 11;
    bool rejected = false;
    try { combat::PlayerAttackConfig::FromJson(attackData); }
    catch (const std::exception&) { rejected = true; }
    require(rejected, "Fixed damage cannot be changed through JSON");
    // HP20比較は既存JSON経路で読み込み、実Playerの2発目で敵と判定が除去されることを確認する。
    auto comparisonData = files.jsonIO.Load("ProjectName/resources/data/EnemyConfig.json");
    comparisonData["health"] = 20;
    const auto comparison = combat::EnemyConfig::FromJson(comparisonData);
    {
        object::ObjectManager objects;
        objects.AddObject(CreateStagePlayer());
        auto* enemy = new object::Enemy({612, 2048}, comparison);
        objects.AddObject(enemy);
        objects.InitBeforeUpdate();
        std::weak_ptr<object::GameObject> killed = objects.GetObjForTag(object::ENEMY).front();
        dt = 0;
        objects.Update();
        require(enemy->Health() == 10, "HP20 comparison survives first attack");
        dt = 0.5f;
        objects.Update();
        require(killed.expired() && objects.GetObjForTag(object::ENEMY).empty(),
            "HP20 comparison dies on second attack and is released");
        objects.Update(); // 除去後の更新でも攻撃対象の参照を持ち越さない。
    }
    // 実Playerの撃破通知から回収までを通し、プール個体への参照を残さないことを確認。
    {
        const auto path = files.GetDataDir() / "Phase1Config.json";
        auto stage = files.jsonIO.Load(path);
        stage["alphaCombat"] = true;
        std::ofstream(path) << stage.dump();
        object::ObjectManager objects;
        auto* player = CreateStagePlayer();
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(player);
        objects.AddObject(base);
        objects.InitBeforeUpdate();
        object::CombatDrops drops(objects.Colliders());
        const auto variants = comparisonData.at("alphaTypes");
        object::EnemyCatalog catalog(comparison, &variants, {0,1,2,3});
        dt = 0.5f;
        for (int i = 0; i < 48; ++i)
        {
            // 撃破通知の検証では標的を射程内に固定する。突進の移動・時間は別の実Enemy回帰で確認する。
            auto target = catalog.Next();
            target.Speed = 0;
            auto enemy = std::make_shared<object::Enemy>(player->Center(), target);
            catalog.Registered();
            objects.AddInitializedObject(enemy);
            for (int frame = 0; frame < 6 && enemy->Health() > 0; ++frame) objects.Update();
            const auto positions = player->TakeKillPositions();
            require(positions.size() == 1 && player->TakeKillPositions().empty(), "Single kill event for every alpha type");
            drops.Roll(positions.front());
            // 満タン中に拾える強化だけ取り除き、後で修理品が残っていることを確認する。
            drops.Collect(dt, *player, *base);
        }
        objects.Update(); // 満HPで残った品の次フレームの接触通知を得る。
        require(base->TakeDamage(25), "Base can take damage before repair");
        drops.Collect(dt, *player, *base);
        require(base->Health() == 100, "Full-health repair stays available and clamps to max");
        // 遠方に残した戦利品で上限に達した条件と切り分け、足元での再取得を確認する。
        object::CombatDrops nearby(objects.Colliders());
        int refreshed = 0;
        for (int i = 0; i < 48 && refreshed < 2; ++i)
        {
            nearby.Roll(player->Center());
            objects.Update(); // 円トリガーとプレイヤー矩形を実際に接触させる。
            nearby.Collect(dt, *player, *base);
            if (player->BoostSeconds() == 10) ++refreshed;
        }
        require(refreshed == 2 && player->BoostSeconds() == 10, "Repeated pickups refresh duration");
        auto target = std::make_shared<object::Enemy>(player->Center(), config);
        objects.AddInitializedObject(target);
        objects.Update();
        require(target->Health() == 15, "Boost deals 15 damage without stacking");
        dt = 0;
        objects.Update();
        require(player->BoostSeconds() == 9.5, "Paused time preserves boost");
        dt = 0.5f;
        for (int i = 0; i < 19; ++i) objects.Update();
        require(player->BoostSeconds() == 0, "Boost expires after ten game seconds");
        std::filesystem::copy_file("ProjectName/resources/data/Phase1Config.json", path,
            std::filesystem::copy_options::overwrite_existing);
        std::cout << "PASS: alpha kill, drop, repair, boost and expiry\n";
    }
    // 個別許可を一般的なHP調整権限へ広げないため、未承認の中間値は拒否する。
    comparisonData["health"] = 25;
    bool healthRejected = false;
    try { combat::EnemyConfig::FromJson(comparisonData); }
    catch (const std::exception&) { healthRejected = true; }
    require(healthRejected, "Unapproved HP25 remains rejected");
    for (int fps : {30, 60, 120})
    {
        object::ObjectManager objects;
        auto* player = CreateStagePlayer();
        objects.AddObject(player);
        auto* first = new object::Enemy({672, 2048}, config);
        auto* second = new object::Enemy({352, 2048}, config);
        objects.AddObject(first);
        objects.AddObject(second);
        objects.InitBeforeUpdate();
        // 列挙を逆転させても、同距離は小さい安定IDを選ぶ。
        player->GetReferenceObject([&](uint32_t tag) {
            auto list = objects.GetObjForTag(tag);
            std::reverse(list.begin(), list.end());
            return list;
        });
        std::weak_ptr<object::GameObject> killed = objects.GetObjForTag(object::ENEMY).front();
        dt = 0;
        objects.Update();
        require(first->Health() == 20 && second->Health() == 30, "Inclusive range, immediate attack, stable ID tie");
        dt = 1.0f / fps;
        for (int i = 0; i < fps / 2 - 1; ++i) objects.Update();
        require(first->Health() == 20, "No early repeated damage");
        objects.Update();
        require(first->Health() == 10, "Attack interval 0.5 seconds");
        for (int i = 0; i < fps / 2; ++i) objects.Update();
        require(killed.expired() && objects.GetObjForTag(object::ENEMY).size() == 1,
            "Lethal damage releases enemy through RefreshObjects");
        require(second->Health() == 30, "One attack hits one target only");
        const auto experiencePositions = player->TakeKillPositions();
        require(experiencePositions.size() == 1 && player->TakeKillPositions().empty(), "Kill feeds experience once in classic mode");
        object::ExperienceDrops experience;
        experience.Add(experiencePositions.front());
        experience.Update(1, player->Center());
        require(experience.Total() == 1, "Actual kill to magnetic experience pickup");
        dt = 3;
        objects.Update();
        require(second->Health() == 20, "Long stall fires only once");
        dt = 0;
        objects.Update();
        require(second->Health() == 20, "No stored burst after stall");
        objects.RemoveObject(second);
        objects.Update(); // 表示用の弱参照と取得関数が消失した対象を所有しない。
        std::cout << "PASS: auto attack " << fps << "fps, tie, interval, kill and removal\n";
    }
    {
        object::ObjectManager objects;
        auto* player = CreateStagePlayer();
        objects.AddObject(player);
        auto* far = new object::Enemy({673, 2048}, config);
        auto* near = new object::Enemy({512, 2048}, config);
        auto* middle = new object::Enemy({612, 2048}, config);
        objects.AddObject(far);
        objects.AddObject(near);
        objects.AddObject(middle);
        objects.InitBeforeUpdate();
        // 最初は射程外だけを列挙。待機後に通常の一覧へ戻して初回即発動を確認する。
        player->GetReferenceObject([&](uint32_t) {
            auto list = objects.GetObjForTag(object::ENEMY);
            list.resize(1);
            return list;
        });
        dt = 3;
        objects.Update();
        require(far->Health() == 30 && near->Health() == 30, "Out of range never damages");
        player->GetReferenceObject([&](uint32_t tag) { return objects.GetObjForTag(tag); });
        dt = 0;
        objects.Update();
        require(near->Health() == 20 && middle->Health() == 30 && far->Health() == 30,
            "Ready without target, nearest target, restart resets timer");
        objects.Update();
        require(near->Health() == 20, "Overlap does not add contact damage or duplicate hits");
    }
    {
        col2d::ColliderManager colliders;
        col2d::ColliderID id;
        {
            object::Enemy enemy({512, 2048}, config);
            enemy.SetColliderManager(&colliders);
            enemy.Init();
            id.index = static_cast<uint32_t>(enemy.TargetId() >> 16);
            id.generation = static_cast<uint16_t>(enemy.TargetId());
            require(enemy.TakeDamage(30) && enemy.Health() == 0 && !enemy.CanBeAttacked(), "Dead enemy is immediately excluded");
            require(!colliders.GetCollider(id)->GetColliderDef()->isActive && !enemy.TakeDamage(10),
                "Lethal damage disables collider and rejects repeated hit");
        }
        require(colliders.GetCollider(id) == nullptr, "Enemy destructor unregisters collider");
    }
    dt = previousDt;
    gameSystem::AppCtx::Deactivate();
}

/// <summary>実Collider・敵・拠点で接触攻撃の間隔、複数敵、破棄と撃破優先を確認する。</summary>
void VerifyContactDamage()
{
    ActivateTestContext();
    auto& files = gameSystem::AppCtx::FileSystem();
    const auto config = combat::EnemyConfig::FromJson(files.jsonIO.Load("ProjectName/resources/data/EnemyConfig.json"));
    auto& dt = const_cast<float&>(gameSystem::FrameRate::GetDeltaTime());
    const auto previousDt = dt;
    // 同じ更新の敵2体と帰還。角に接する場合と微小な隙間を分け、攻撃間隔も検証する。
    std::filesystem::copy_file("ProjectName/resources/data/ProgressionConfig.json", files.GetDataDir() / "ProgressionConfig.json", std::filesystem::copy_options::overwrite_existing);
    const auto stagePath = files.GetDataDir() / "Phase1Config.json";
    const auto stage = files.jsonIO.Load(stagePath);
    struct PickupCase { bool use520; float pickupY; float gap; bool delivered; };
    // A・Bで同じ帰還経路を使い、Bでは旧地点で拾えないことも確認する。
    for (const auto trial : {PickupCase{false, 2448, 0, true}, PickupCase{false, 2448, 0.125f, false},
                             PickupCase{true, 2568, 0, true}, PickupCase{true, 2448, 0, false}})
    {
        auto selected = stage;
        selected["useExplorationDistance520"] = trial.use520;
        files.jsonIO.Write(stagePath, selected);
        col2d::ColliderManager manager;
        auto base = std::make_shared<object::MovingBase>(ReadStageConfig());
        base->SetColliderManager(&manager);
        base->Init();
        base->CheckPickup({2368, trial.pickupY}, {32, 32});
        object::Enemy front({832, 2048}, config), rear({704, 2048}, config);
        for (auto* enemy : {&front, &rear})
        {
            enemy->SetColliderManager(&manager);
            enemy->GetReferenceObject([&](uint32_t) { return std::vector<std::shared_ptr<object::GameObject>>{base}; });
            enemy->Init();
        }
        col2d::ColliderDef p{};
        p.localPos = {816 + trial.gap, 2080};
        p.isActive = true;
        p.isTrigger = false;
        p.contactAfterMove = true;
        auto player = manager.CreateRectCollider(&p, {32, 32}, object::PLAYER);
        manager.AddMask(player, col2d::RECT, object::BASE);
        dt = 0;
        for (int frame = 0; frame < 2; ++frame)
        {
            front.Update(); rear.Update();
            manager.Step();
            front.LateUpdate(); rear.LateUpdate();
            require(base->Health() == (trial.delivered ? 100 : 80), "Only selected site and actual base contact deliver");
        }
        base->TakeDamage(10);
        require(base->Health() == (trial.delivered ? 90 : 70), "Exactly two hits blocked; repeated contact cannot recharge");
    }
    files.jsonIO.Write(stagePath, stage);
    for (int fps : {30, 60, 120})
    {
        object::ObjectManager objects;
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(base);
        objects.AddObject(new object::Enemy({832, 2048}, config)); // 正面から接触。
        objects.AddObject(new object::Enemy({704, 2048}, config)); // 背後から接触。
        objects.InitBeforeUpdate();
        require(base->Health() == 100, "New trial resets base HP");
        dt = 0;
        objects.Update();
        require(base->Health() == 80, "Two independent enemies each deal initial 10 damage");
        dt = 1.0f / fps;
        for (int i = 0; i < fps - 1; ++i) objects.Update();
        require(base->Health() == 80, "Continuous contact cannot attack early");
        objects.Update();
        require(base->Health() == 60, "Both enemies repeat at one second");
        require(std::abs(base->Center().x - 848) < 0.1f, "Contact does not impede moving base");
        for (int i = 0; i < fps * 4; ++i)
        {
            objects.Update();
            for (const auto& enemy : objects.GetObjForTag(object::ENEMY))
                RequireOutsideBase(*std::dynamic_pointer_cast<object::Enemy>(enemy), *base);
        }
        require(base->Health() == 0 && std::abs(base->Center().x - 1168) < 0.1f,
            "Object-only update clamps HP; Play owns the stop decision");
        require(!base->TakeDamage(10), "Zero HP rejects additional damage");
        objects.RemoveObject(base);
        objects.Update(); // 接触中の標的破棄後にも弱参照を安全に扱う。
        std::cout << "PASS: contact " << fps << "fps, HP 100->80->60->0, movement and target removal\n";
    }
    {
        // タイマーの再接触・遅延を、実Colliderの移動で再現する。専用の本番APIは増やさない。
        col2d::ColliderManager colliders;
        auto base = std::make_shared<object::MovingBase>(ReadStageConfig());
        base->SetColliderManager(&colliders);
        base->Init();
        object::Enemy enemy({768, 2048}, config);
        enemy.SetColliderManager(&colliders);
        enemy.GetReferenceObject([&](uint32_t) { return std::vector<std::shared_ptr<object::GameObject>>{base}; });
        enemy.Init();
        col2d::ColliderID id;
        id.index = static_cast<uint32_t>(enemy.TargetId() >> 16);
        id.generation = static_cast<uint16_t>(enemy.TargetId());
        auto* circle = dynamic_cast<col2d::CircleCollider*>(colliders.GetCollider(id));
        dt = 0;
        enemy.Update(); circle->SetVelocity({}); colliders.Step(); enemy.LateUpdate();
        require(base->Health() == 90, "Initial contact is immediate");
        RequireOutsideBase(enemy, *base); // 中心重なりからも外周へ押し出す。
        for (int i = 0; i < 3; ++i)
        {
            circle->TriggerEvent(col2d::MakeKey(col2d::RECT, object::BASE), {});
            enemy.LateUpdate();
        }
        require(base->Health() == 90, "Duplicate notifications and evaluations cannot multiply damage");
        circle->AddVelocity({0, 200});
        dt = 0.25f;
        enemy.Update(); circle->SetVelocity({}); colliders.Step(); enemy.LateUpdate();
        circle->AddVelocity({0, -200});
        enemy.Update(); circle->SetVelocity({}); colliders.Step(); enemy.LateUpdate();
        require(base->Health() == 90, "Recontact before cooldown does not reset timer");
        dt = 0.5f;
        enemy.Update(); circle->SetVelocity({}); colliders.Step(); enemy.LateUpdate();
        require(base->Health() == 80, "Recontact preserves original one-second cooldown");
        dt = 3;
        enemy.Update(); circle->SetVelocity({}); colliders.Step(); enemy.LateUpdate();
        require(base->Health() == 70, "Long contact stall deals only one hit");
        dt = 0;
        enemy.Update(); circle->SetVelocity({}); colliders.Step(); enemy.LateUpdate();
        require(base->Health() == 70, "No delayed burst on following frame");
        circle->AddVelocity({0, 200});
        dt = 3;
        enemy.Update(); circle->SetVelocity({}); colliders.Step(); enemy.LateUpdate();
        require(base->Health() == 70, "No damage outside contact");
        circle->AddVelocity({0, -200});
        dt = 0;
        enemy.Update(); circle->SetVelocity({}); colliders.Step(); enemy.LateUpdate();
        require(base->Health() == 60, "Long absence stores only ready state");
        enemy.LateUpdate();
        require(base->Health() == 60, "No accumulated attacks after recontact");
        base->TakeDamage(55);
        dt = 1;
        enemy.Update(); circle->SetVelocity({}); colliders.Step(); enemy.LateUpdate();
        require(base->Health() == 0, "Damage exceeding remaining HP clamps to zero");
        base.reset();
        enemy.Update(); circle->SetVelocity({}); colliders.Step(); enemy.LateUpdate();
    }
    {
        object::ObjectManager objects;
        auto* player = CreateStagePlayer();
        auto* base = new object::MovingBase(ReadStageConfig());
        auto* enemy = new object::Enemy({720, 2048}, config);
        objects.AddObject(player); objects.AddObject(base); objects.AddObject(enemy);
        objects.InitBeforeUpdate();
        player->AccessPos().NowPos() = {704, 2032}; // 中心(720,2048)。自動攻撃の判定座標を設定。
        require(enemy->TakeDamage(20), "Prepare lethal player attack");
        dt = 0;
        objects.Update();
        require(base->Health() == 100 && objects.GetObjForTag(object::ENEMY).empty(),
            "Player kill takes priority over contact damage in same frame");
    }
    dt = previousDt;
    gameSystem::AppCtx::Deactivate();
    std::cout << "PASS: recontact, duplicate notifications, stall, lower bound and kill priority\n";
}

/// <summary>通常FPS・停止・復帰・新規開始で時間が蓄積しないことを確認する。</summary>
void VerifySimulationTime()
{
    // 同期構築失敗も例外をゲームループへ漏らさず、未初期化Playへ遷移しない。
    for (auto policy : {scene::LoadPolicy::DONE, scene::LoadPolicy::PROGRESS})
    {
        scene::LoadingScene loading(policy, []() -> std::shared_ptr<scene::SceneBase> {
            throw std::runtime_error("Expected construction failure");
        });
        require(std::holds_alternative<scene::CmdQuit>(loading.Update()),
            "Construction failure safely requests quit");
    }
    gameSystem::SimulationTime clock;
    require(clock.Advance(60, true) == 0, "First frame discards loading time");
    for (int fps : {30, 60, 120})
        require(clock.Advance(1.0f / fps, true) == 1.0f / fps, "Normal FPS unchanged");
    require(clock.Advance(60, true) == 1.0f / 30, "Long stall capped");
    require(clock.Advance(60, false) == 0 && clock.Advance(60, false) == 0,
        "Inactive time not accumulated");
    require(clock.Advance(60, true) == 0, "Resume discards inactive time");
    require(clock.Advance(1.0f / 60, true) == 1.0f / 60, "Resume returns to normal");
    clock.Reset();
    require(clock.Advance(60, true) == 0, "New play discards previous timing");
    gameSystem::FrameRate::ResetSimulationTime();
    require(gameSystem::FrameRate::GetDeltaTime() == 0, "Shared dt cleared on start");
    std::cout << "PASS: simulation time start, resume and frame cap\n";
}

/// <summary>実ObjectManagerを繰り返し生成し、敵・HP・攻撃間隔・参照・カメラの初期状態を確認する。</summary>
void VerifyFreshPlayObjects()
{
    ActivateTestContext();
    auto& files = gameSystem::AppCtx::FileSystem();
    const auto config = combat::EnemyConfig::FromJson(files.jsonIO.Load("ProjectName/resources/data/EnemyConfig.json"));
    auto& dt = const_cast<float&>(gameSystem::FrameRate::GetDeltaTime());
    const float previousDt = dt;
    for (int trial = 0; trial < 3; ++trial)
    {
        std::weak_ptr<object::GameObject> oldEnemy;
        {
            object::ObjectManager objects;
            auto* player = CreateStagePlayer();
            auto* base = new object::MovingBase(ReadStageConfig());
            auto* nearby = new object::Enemy({512, 2048}, config);
            auto* touching = new object::Enemy({768, 2048}, config);
            objects.AddObject(player); objects.AddObject(base);
            objects.AddObject(nearby); objects.AddObject(touching);
            objects.InitBeforeUpdate();
            require(player->Center().x == 512 && base->Center().x == 768 &&
                base->Health() == 100 && nearby->Health() == 30,
                "Fresh positions and HP");
            oldEnemy = objects.GetObjForTag(object::ENEMY).front();
            dt = 0;
            objects.Update();
            require(nearby->Health() == 20 && base->Health() == 90,
                "Fresh player and contact timers are immediately ready");
            const auto initialCamera = gameSystem::Camera::Instance().GetOffset();
            require(initialCamera.x == 0 && initialCamera.y == 1508,
                "Fresh camera follows initial player");
            require(nearby->TakeDamage(100), "Defeat enemy before restart");
            require(base->TakeDamage(100), "Deplete base before restart");
            player->AccessPos().NowPos() = {10000, 2032};
            objects.Update();
            require(objects.GetObjForTag(object::ENEMY).size() == 1 && base->Health() == 0,
                "Mutate previous play before destruction");
        }
        require(oldEnemy.expired(), "Old enemy ownership released");
        // 破棄済みPlayerを追従して参照しないことも実Cameraで通す。
        gameSystem::Camera::Instance().Update();
    }
    dt = previousDt;
    gameSystem::AppCtx::Deactivate();
    std::cout << "PASS: three fresh object lifetimes, HP, timers and camera\n";
}

/// <summary>勝敗・閾値・R競合・結果固定と、実Playの終了から新規開始を検証する。</summary>
void VerifyStageEnd()
{
    using scene::StageEnd;
    for (float endpoint : {5568.0f, 7968.0f})
    {
        scene::StageState stage(768, endpoint);
        require(stage.Distance() == 0 && stage.RemainingDistance() == endpoint - 768 &&
            !stage.Finished(), "Fresh stage progress and result");
        const float before = std::nextafter(endpoint, 0.0f);
        require(stage.Advance(before, 1, false) == StageEnd::None &&
            stage.ResultValue().progress < 1 && stage.RemainingDistance() > 0,
            "Immediately before endpoint is not success or 100 percent");
        require(stage.Advance(endpoint, 1, true) == StageEnd::Success,
            "Exact endpoint success takes priority over R");
        require(stage.Advance(768, 0, true) == StageEnd::None &&
            stage.ResultValue().outcome == StageEnd::Success && stage.ResultValue().health == 1 &&
            stage.ResultValue().progress == 1, "Result emitted once and never overwritten");
        scene::StageState overshoot(768, endpoint);
        require(overshoot.Advance(endpoint + 1, 100, false) == StageEnd::Success &&
            overshoot.RemainingDistance() == 0 && overshoot.Distance() == endpoint - 768,
            "Overshoot clamps progress and remaining distance");
        for (float hp : {0.0f, -1.0f})
        {
            scene::StageState simultaneous(768, endpoint);
            require(simultaneous.Advance(endpoint, hp, true) == StageEnd::Defeat &&
                simultaneous.ResultValue().health == 0, "Defeat precedes success and R");
        }
        scene::StageState defeat(768, endpoint);
        require(defeat.Advance(868, 0, true) == StageEnd::Defeat && defeat.Distance() == 100,
            "Defeat preserves partial progress");
        scene::StageState abort(768, endpoint);
        require(abort.Advance(868, 100, true) == StageEnd::Aborted,
            "R interrupts unfinished play without a win or defeat");
    }

    ActivateTestContext();
    auto& files = gameSystem::AppCtx::FileSystem();
    PrepareCampaignFixture();
    std::filesystem::copy_file("ProjectName/resources/data/EnemyConfig.json",
        files.GetDataDir() / "EnemyConfig.json", std::filesystem::copy_options::overwrite_existing);
    auto& dt = const_cast<float&>(gameSystem::FrameRate::GetDeltaTime());
    const float previousDt = dt;
    std::filesystem::copy_file("ProjectName/resources/data/EnemySpawnConfig.json",
        files.GetDataDir() / "EnemySpawnConfig.json", std::filesystem::copy_options::overwrite_existing);
    // 継続出現の実Playを無操作で敗北まで進め、Resultへ値だけが渡ることを確認する。
    // そのResultを保持してStart/Retry共通の実LoadingSceneを通し、2回目も同条件に戻す。
    std::filesystem::copy_file("ProjectName/resources/data/ProgressionConfig.json", files.GetDataDir() / "ProgressionConfig.json", std::filesystem::copy_options::overwrite_existing);
    const auto stagePath = files.GetDataDir() / "Phase1Config.json";
    // 前回の描画なし試験で書き換えた実行用コピーを配布状態に戻す。
    std::filesystem::copy_file("ProjectName/resources/data/Phase1Config.json", stagePath,
        std::filesystem::copy_options::overwrite_existing);
    auto initialStage = files.jsonIO.Load(stagePath);
    require(stage::StageConfig::FromJson(initialStage).alphaCombat, "Shipped stage enables Alpha combat");
    // この遷移テストは描画デバイスを作らないため、試験用コピーだけを画像不要の比較設定にする。
    // Alphaの敵構成・撃破・ドロップは専用の既存ケースで実オブジェクトを検証する。
    initialStage["alphaCombat"] = false;
    files.jsonIO.Write(stagePath, initialStage);
    const auto spawnSource = files.jsonIO.Load("ProjectName/resources/data/EnemySpawnConfig.json");
    // Start/Retry共通のLoadingを基準・候補双方で通し、乱数や時計も新規Playへ持ち越さない。
    std::filesystem::create_directories(files.GetDataDir() / "Quests");
    std::filesystem::copy("ProjectName/resources/data/Quests", files.GetDataDir() / "Quests",
        std::filesystem::copy_options::overwrite_existing | std::filesystem::copy_options::recursive);
    // 旧C0/C1の遷移回帰はテスト用JSONだけを従来モードへ切り替える。
    // 配布依頼の画面外モードはVerifyOffscreenSpawningで検証する。
    for (const auto& [id, entry] : quest::AvailableQuests)
    {
        const auto path = files.GetDataDir() / entry.file;
        auto data = files.jsonIO.Load(path);
        require(quest::QuestConfig::FromJson(data).BuildSpawnConfig(spawnSource).offscreen,
            "Both shipped quests select offscreen spawning");
        require(quest::QuestConfig::FromJson(data).BuildSpawnConfig(spawnSource).limit == 12,
            "Both shipped quests use twelve enemy cap");
        data["enemySpawn"] = nlohmann::json::object();
        files.jsonIO.Write(path, data);
    }
    // 依頼ごとの開始HP・修理上限・表示値を同じ設定から確認する。
    for (const auto& [id, entry] : quest::AvailableQuests)
    {
        object::ObjectManager objects;
        auto base = std::make_shared<object::MovingBase>(ReadStageConfig(),
            object::CaravanStart{{quest::FindQuest(id).initialHealth, quest::FindQuest(id).maxHealth}});
        objects.AddInitializedObject(base);
        const float expected = id == "pilgrim" ? 120.0f : 80.0f;
        require(base->Health() == expected && base->Repair() == 0, "Quest starts at its repair cap");
        require(base->TakeDamage(10) && base->Repair() == 10 && base->Health() == expected,
            "Repair returns exactly the missing quest HP");
        const auto hud = ui::MakeHudValues(base->Health(), 0, 0, 4800, {}, base->MaxHealth());
        require(hud.health == expected && hud.maxHealth == expected, "HUD uses actual quest HP");
    }
    const auto pilgrimPath = files.GetDataDir() / "Quests/Pilgrim.json";
    const auto originalQuest = files.jsonIO.Load(pilgrimPath);
    for (int invalid = 0; invalid < 8; ++invalid)
    {
        auto data = originalQuest;
        if (invalid == 0) data.erase("maxHealth");
        if (invalid == 1) data["initialHealth"] = 121;
        if (invalid == 2) data["destinationId"] = "unknown";
        if (invalid == 3) data["enemySpawn"]["interval"] = "fast";
        if (invalid == 4) data["enemySpawn"]["unexpected"] = 1;
        if (invalid == 5) data["id"] = "";
        if (invalid == 6) data["name"] = "";
        if (invalid == 7) data["description"] = "";
        bool rejected = false;
        try { quest::QuestConfig::FromJson(data); }
        catch (const std::exception&) { rejected = true; }
        require(rejected, "Quest rejects missing, invalid and unsupported settings");
    }
    auto overrideData = originalQuest;
    overrideData["enemySpawn"]["interval"] = 3.5;
    const auto overrideQuest = quest::QuestConfig::FromJson(overrideData);
    auto baseSpawn = spawnSource;
    baseSpawn["balanceSet"] = "baseline";
    const auto merged = overrideQuest.BuildSpawnConfig(baseSpawn);
    require(merged.IntervalAt(0) == 3.5 && merged.firstDelay == 3, "Only allowed interval overrides base settings");
    baseSpawn["balanceSet"] = "candidate";
    baseSpawn["candidate"]["stagedIntervals"] = false;
    baseSpawn["candidate"]["stagedCount"] = true;
    bool incompatible = false;
    try { overrideQuest.BuildSpawnConfig(baseSpawn); }
    catch (const std::exception&) { incompatible = true; }
    require(incompatible, "Incompatible C1 override rejected");
    bool invalidQuestRejected = false;
    try { quest::FindQuest("missing"); }
    catch (const std::out_of_range&) { invalidQuestRejected = true; }
    require(invalidQuestRejected, "Unknown quest rejected before departure");
    // 外部JSONの前提IDも一覧のatで拒否し、確認後は試験用コピーを元に戻す。
    auto unknownRequirement = originalQuest;
    unknownRequirement["requiredClear"] = "missing";
    files.jsonIO.Write(pilgrimPath, unknownRequirement);
    bool unknownRequirementRejected = false;
    try { quest::FindQuest("pilgrim"); }
    catch (const std::out_of_range&) { unknownRequirementRejected = true; }
    files.jsonIO.Write(pilgrimPath, originalQuest);
    require(unknownRequirementRejected, "Unknown unlock requirement uses standard lookup exception");
    for (const auto selection : {"baseline", "candidate", "countControl", "countCandidate"})
    {
        auto selected = spawnSource;
        const std::string mode = selection;
        selected["balanceSet"] = mode == "baseline" ? "baseline" : "candidate";
        if (mode == "countControl" || mode == "countCandidate")
        {
            selected["candidate"]["stagedIntervals"] = false;
            selected["candidate"]["stagedCount"] = mode == "countCandidate";
        }
        files.jsonIO.Write(files.GetDataDir() / "EnemySpawnConfig.json", selected);
        int firstFrames = 0;
        float firstProgress = 0;
        const auto id = mode == "baseline" ? std::string("pilgrim") : std::string("cargo");
        std::shared_ptr<scene::Play> play = std::make_shared<scene::Play>(id);
        for (int trial = 0; trial < 2; ++trial)
        {
            play->Init();
            dt = 1.0f / 60;
            scene::SceneCmd command;
            int frames = 0;
            while (std::holds_alternative<std::monostate>(command) && frames < 6000)
            {
                command = play->Update();
                ++frames;
            }
            auto* replace = std::get_if<scene::CmdReplace>(&command);
            require(replace != nullptr, "Actual spawning play reaches result");
            auto result = std::dynamic_pointer_cast<scene::Result>(replace->build());
            require(result && result->ResultValue().outcome == StageEnd::Defeat &&
                result->ResultValue().health == 0 && result->ResultValue().progress < 1,
                "Actual contact damage ends play as defeat");
            for (int frame = 0; frame < 60; ++frame)
                require(std::holds_alternative<std::monostate>(play->Update()),
                    "Finished Play never updates or issues another transition");
            const auto snapshot = result->ResultValue();
            if (trial == 0) { firstFrames = frames; firstProgress = snapshot.progress; }
            else if (mode == "baseline")
                require(frames < firstFrames && snapshot.progress * 1.5f < firstProgress,
                    "Retry rereads quest HP and stage distance");
            else require(frames == firstFrames && snapshot.progress == firstProgress,
                "Restart restores HP, positions, attack timers and progress to the same result");
            play.reset();
            command = std::monostate{};
            require(result->ResultValue().progress == snapshot.progress,
                "Result survives old Play destruction by value");
            std::cout << "Stage trial=" << trial << " defeat frame=" << frames
                      << " progress=" << snapshot.progress << " HP=" << snapshot.health << '\n';
            if (trial == 0)
            {
                if (mode == "baseline")
                {
                    // Retry直前に依頼HPと終端を変え、次の試行だけで再読込されることを確認する。
                    auto changedQuest = originalQuest;
                    changedQuest["initialHealth"] = 100;
                    files.jsonIO.Write(pilgrimPath, changedQuest);
                    auto longer = initialStage;
                    longer["trialEndX"] = longer.at("baseCenterX").get<float>() + 7200.0f;
                    files.jsonIO.Write(stagePath, longer);
                }
                auto retry = result->Retry();
                auto loading = std::get<scene::CmdReplace>(retry).build();
                retry = std::monostate{};
                result.reset();
                scene::SceneCmd ready;
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
                while (std::holds_alternative<std::monostate>(ready) && std::chrono::steady_clock::now() < deadline)
                {
                    dt = 1.0f / 60;
                    ready = loading->Update();
                    std::this_thread::yield();
                }
                auto* loaded = std::get_if<scene::CmdReplace>(&ready);
                require(loaded != nullptr, "Shared Start/Retry loading completes");
                play = std::dynamic_pointer_cast<scene::Play>(loaded->build());
                require(play != nullptr, "Retry builds a new Play");
            }
        }
        files.jsonIO.Write(stagePath, initialStage);
        files.jsonIO.Write(pilgrimPath, originalQuest);
    }
    files.jsonIO.Write(files.GetDataDir() / "EnemySpawnConfig.json", spawnSource);
    auto invalid = initialStage;
    invalid.erase("playerSize");
    files.jsonIO.Write(stagePath, invalid);
    {
        auto start = scene::Play::Start({}, std::string("pilgrim"));
        auto loading = std::get<scene::CmdReplace>(start).build();
        scene::SceneCmd failed;
        for (int frame = 0; frame < 8 && std::holds_alternative<std::monostate>(failed); ++frame)
            failed = loading->Update();
        require(std::holds_alternative<scene::CmdQuit>(failed), "Missing setting stops Play loading");
    }
    files.jsonIO.Write(stagePath, initialStage);
    dt = previousDt;
    gameSystem::AppCtx::Deactivate();
    std::cout << "PASS: stage threshold, defeat/R priority, result latch and actual restart\n";
}

/// <summary>初期化の途中で失敗する個体。登録済みColliderの回収を検証する。</summary>
class FailingSpawn final : public object::GameObject
{
public:
    /// <summary>検証用の破棄結果と登録IDを受け取る。</summary>
    /// <param name="destroyed">デストラクター到達の記録先。</param>
    /// <param name="manager">登録先ColliderManagerの記録先。</param>
    /// <param name="id">登録したIDの記録先。</param>
    FailingSpawn(bool& destroyed, col2d::ColliderManager*& manager, col2d::ColliderID& id)
        : m_destroyed(destroyed), m_manager(manager), m_id(id) {}
    /// <summary>例外時も自分のColliderを回収する。</summary>
    ~FailingSpawn() { if (m_manager) m_manager->Destroy(m_id); m_destroyed = true; }
    /// <summary>Colliderを登録した直後に初期化失敗を再現する。</summary>
    void Init() override
    {
        m_manager = &ColMgr();
        col2d::ColliderDef def{};
        m_id = ColMgr().CreateCircleCollider(&def, 16, object::ENEMY);
        throw std::runtime_error("Expected spawn initialization failure");
    }
    /// <summary>描画を必要としない失敗経路のため何もしない。</summary>
    void Draw() override {}
    /// <summary>既存の敵タグへ分類する。</summary>
    /// <returns>敵のタグ。</returns>
    object::ObjectTag MyObjectTag() const override { return object::ENEMY; }
private:
    bool& m_destroyed;
    col2d::ColliderManager*& m_manager;
    col2d::ColliderID& m_id;
};

/// <summary>C0/C1の数切替、異方向生成、空き枠と安全候補による部分生成を検証する。</summary>
void VerifyStagedCount()
{
    ActivateTestContext();
    auto& files = gameSystem::AppCtx::FileSystem();
    auto data = files.jsonIO.Load("ProjectName/resources/data/EnemySpawnConfig.json");
    data["balanceSet"] = "candidate";
    data["candidate"]["stagedIntervals"] = false;
    data["candidate"]["stagedCount"] = true;
    const auto config = object::EnemySpawnConfig::FromJson(data);
    const auto enemy = combat::EnemyConfig::FromJson(files.jsonIO.Load("ProjectName/resources/data/EnemyConfig.json"));
    const math::Vector2f world{16384,4096}, distant{16,16};
    require(config.CountAt(19.999) == 1 && config.CountAt(20) == 2, "Count uses scheduled boundary");
    // 同じC1時計で60秒進め、成功生成順・耐久・追跡速度と撃破後のプール再利用を確認する。
    {
        auto alpha = config;
        const auto types = files.jsonIO.Load("ProjectName/resources/data/EnemyConfig.json").at("alphaTypes");
        object::ObjectManager objects;
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(base);
        objects.InitBeforeUpdate();
        object::EnemySpawner spawner(alpha, enemy, world, &types);
        auto& dt = const_cast<float&>(gameSystem::FrameRate::GetDeltaTime());
        const auto previousDt = dt;
        dt = 1.0f / 60;
        const float hp[] = {20, 10, 20, 40};
        const float speed[] = {120, 176, 120, 94};
        int spawned = 0;
        for (int frame = 0; frame < 3600; ++frame)
        {
            if (!spawner.Update(dt, objects, *base, distant)) continue;
            const auto items = objects.GetObjForTag(object::ENEMY);
            std::vector<math::Vector2f> before;
            for (const auto& item : items) before.push_back(std::dynamic_pointer_cast<object::Enemy>(item)->Center());
            objects.Update();
            for (size_t i = 0; i < items.size(); ++i)
            {
                const auto unit = std::dynamic_pointer_cast<object::Enemy>(items[i]);
                const int slot = spawned++ % 4;
                require(unit->Health() == hp[slot] &&
                    std::abs(unit->Center().Distance(before[i]) - speed[slot] * dt) < 0.002f,
                    "Alpha mixed roster uses expected HP and pursuit speed");
                unit->TakeDamage(40);
            }
            objects.RefreshObjects();
        }
        require(spawned == 25, "Alpha roster preserves sixty-second C1 schedule");
        dt = previousDt;
    }
    auto invalid = data; invalid["candidate"]["stagedIntervals"] = true;
    bool rejected = false;
    try { object::EnemySpawnConfig::FromJson(invalid); } catch (const std::exception&) { rejected = true; }
    require(rejected, "Count comparison cannot enable staged intervals");

    // 機会ごとに除去して上限見送りを除外し、同一時刻列で数だけが変わることを測る。
    for (bool pair : {false, true})
    for (int fps : {30,60,120})
    {
        auto selected = config; selected.stagedCount = pair;
        object::ObjectManager objects;
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(base); objects.InitBeforeUpdate();
        object::EnemySpawner spawner(selected, enemy, world);
        int opportunities = 0, total = 0;
        for (int frame = 1; frame <= 60 * fps; ++frame)
        {
            if (!spawner.Update(1.0f / fps, objects, *base, distant)) continue;
            const double due = 3 + 4 * opportunities;
            require(std::abs(frame / double(fps) - due) <= 1.0 / fps, "C0/C1 fixed four-second schedule");
            const auto items = objects.GetObjForTag(object::ENEMY);
            require(items.size() == (pair && due >= 20 ? 2u : 1u), "19 seconds single, 23 seconds pair");
            if (items.size() == 2)
            {
                const auto a = std::dynamic_pointer_cast<object::Enemy>(items[0])->Center();
                const auto b = std::dynamic_pointer_cast<object::Enemy>(items[1])->Center();
                require(a.Distance(b) >= 64 && a.y != b.y, "Pair has distinct safe directions");
            }
            total += static_cast<int>(items.size());
            for (auto& item : items) std::dynamic_pointer_cast<object::Enemy>(item)->TakeDamage(20);
            objects.RefreshObjects();
            ++opportunities;
        }
        require(opportunities == 15 && total == (pair ? 25 : 15), "C0/C1 expected totals");
        std::cout << "PASS: C" << pair << " " << fps << "fps, 15 opportunities / " << total << " enemies\n";
    }

    // 6/7/8体で2/1/0を生成する。安全候補0/1個も同じ実登録経路で確認する。
    for (int scenario = 0; scenario < 5; ++scenario)
    {
        object::ObjectManager objects;
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(base); objects.InitBeforeUpdate();
        object::EnemySpawner spawner(config, enemy, world);
        for (int i = 0; i < 5; ++i)
        {
            require(spawner.Update(i == 0 ? 3.0f : 4.0f, objects, *base, distant), "Prepare through deadline19");
            for (auto& item : objects.GetObjForTag(object::ENEMY))
                std::dynamic_pointer_cast<object::Enemy>(item)->TakeDamage(20);
            objects.RefreshObjects();
        }
        const int existing = scenario < 3 ? 6 + scenario : scenario == 3 ? 2 : 3;
        const std::vector<math::Vector2f> offsets{{480,0},{339.41125f,-339.41125f},{339.41125f,339.41125f}};
        for (int i = 0; i < existing; ++i)
            objects.AddInitializedObject(std::make_unique<object::Enemy>(
                scenario < 3 ? math::Vector2f{100,100.0f + i * 64} : base->Center() + offsets[i], enemy));
        const int expected = scenario < 3 ? 8 - existing : scenario == 3 ? 1 : 0;
        require(spawner.Update(4, objects, *base, distant) == (expected > 0), "Partial success return value");
        require(objects.GetObjForTag(object::ENEMY).size() == existing + expected, "Cap/safe positions bound pair count");
        for (auto& item : objects.GetObjForTag(object::ENEMY))
            std::dynamic_pointer_cast<object::Enemy>(item)->TakeDamage(30);
        objects.RefreshObjects();
        require(!spawner.Update(0.1f, objects, *base, distant), "Partial or skipped count is not queued");
        require(spawner.Update(3.9f, objects, *base, distant) &&
            objects.GetObjForTag(object::ENEMY).size() == 2, "Next opportunity has only its own pair");
        base->TakeDamage(100);
        require(!spawner.Update(100, objects, *base, distant), "Pair mode stops after defeat");
    }
    gameSystem::AppCtx::Deactivate();
}
/// <summary>#19の候補設定、境界周期、固定シード、安全候補と見送り後の再現性を検証する。</summary>
void VerifyBalanceSet()
{
    ActivateTestContext();
    auto& files = gameSystem::AppCtx::FileSystem();
    auto source = files.jsonIO.Load("ProjectName/resources/data/EnemySpawnConfig.json");
    const auto baseline = object::EnemySpawnConfig::FromJson(source);
    require(!baseline.healthOverride && !baseline.stagedIntervals && !baseline.randomDirections,
        "Committed selection stays baseline");
    source["balanceSet"] = "candidate";
    const auto config = object::EnemySpawnConfig::FromJson(source);
    const auto enemy = combat::EnemyConfig::FromJson(files.jsonIO.Load("ProjectName/resources/data/EnemyConfig.json"));
    const math::Vector2f world{16384,4096}, distant{16,16};
    require(config.healthOverride == 20 && config.seed == 1901 && config.stagedIntervals && config.randomDirections,
        "Candidate JSON selects approved set");
    require(config.IntervalAt(19.999) == 4 && config.IntervalAt(20) == 3 &&
        config.IntervalAt(39.999) == 3 && config.IntervalAt(40) == 2.5, "Stage interval boundary");

    // 個別切替で元に戻せることを確認し、未知のモードや未承認HPは黙って受け入れない。
    auto reverted = source;
    reverted["candidate"]["health"] = 30;
    reverted["candidate"]["stagedIntervals"] = false;
    reverted["candidate"]["randomDirections"] = false;
    const auto restored = object::EnemySpawnConfig::FromJson(reverted);
    require(restored.healthOverride == 30 && !restored.randomDirections && restored.IntervalAt(50) == 4,
        "Individual comparison switches return to baseline behavior");
    for (int invalidCase = 0; invalidCase < 3; ++invalidCase)
    {
        auto invalid = source;
        if (invalidCase == 0) invalid["balanceSet"] = "typo";
        if (invalidCase == 1) invalid["candidate"]["health"] = 25;
        if (invalidCase == 2) invalid["candidate"]["seed"] = -1;
        bool rejected = false;
        try { object::EnemySpawnConfig::FromJson(invalid); } catch (const std::exception&) { rejected = true; }
        require(rejected, "Comparison rejects invalid selection, HP or seed");
    }

    // 機会ごとに撃破して位置見送りを避け、予約時刻と新規Spawnerの同一シード列を比較する。
    const std::vector<double> times{3,7,11,15,19,23,26,29,32,35,38,41,43.5,46,48.5,51,53.5,56,58.5};
    std::vector<int> reference;
    for (int fps : {30,60,120})
    {
        object::ObjectManager objects;
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(base); objects.InitBeforeUpdate();
        object::EnemySpawner spawner(config, enemy, world);
        std::vector<int> directions;
        size_t count = 0;
        for (int frame = 1; frame <= fps * 60; ++frame)
        {
            require(!spawner.Update(0, objects, *base, distant), "Pause preserves candidate schedule");
            if (!spawner.Update(1.0f / fps, objects, *base, distant)) continue;
            require(count < times.size() && std::abs(frame / double(fps) - times[count]) <= 1.0 / fps,
                "Candidate preserves scheduled deadlines across 20/40 seconds");
            auto item = std::dynamic_pointer_cast<object::Enemy>(objects.GetObjForTag(object::ENEMY).front());
            require(item->Health() == 20, "Candidate HP reaches spawned Enemy");
            const auto offset = item->Center() - base->Center();
            directions.push_back(offset.y == 0 ? 0 : offset.y < 0 ? 1 : 2);
            item->TakeDamage(20); item.reset(); objects.RefreshObjects();
            ++count;
        }
        require(count == 19, "Candidate has nineteen opportunities");
        // 算法や方向割当を不用意に変えて、同じシードの既存比較を再現不能にしない。
        require(directions == std::vector<int>({2,1,2,1,0,1,1,0,0,0,1,1,1,0,1,1,1,0,0}),
            "Seed1901 matches the recorded direction sequence");
        if (reference.empty()) reference = directions;
        else require(reference == directions, "Seed1901 restarts identically at each frame rate");
        std::cout << "PASS: candidate " << fps << "fps, 19 deadlines and seed1901\n";
    }

    // 上限・位置不成立でも1機会ぶんの乱数を進め、回復直後には埋め戻さない。
    for (bool atCap : {false, true})
    {
        object::ObjectManager objects;
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(base); objects.InitBeforeUpdate();
        object::EnemySpawner spawner(config, enemy, world);
        const std::vector<math::Vector2f> offsets{{480,0},{339.41125f,-339.41125f},{339.41125f,339.41125f}};
        for (int i = 0; i < (atCap ? 8 : 3); ++i)
            objects.AddInitializedObject(std::make_unique<object::Enemy>(
                atCap ? math::Vector2f{100,100.0f + i * 64} : base->Center() + offsets[i], enemy));
        require(!spawner.Update(3, objects, *base, distant), "Candidate skips cap or blocked positions");
        for (auto& item : objects.GetObjForTag(object::ENEMY))
            std::dynamic_pointer_cast<object::Enemy>(item)->TakeDamage(30);
        objects.RefreshObjects();
        require(!spawner.Update(0.1f, objects, *base, distant), "Skipped opportunity has no immediate refill");
        require(spawner.Update(3.9f, objects, *base, distant), "Skipped opportunity waits full interval");
        auto item = std::dynamic_pointer_cast<object::Enemy>(objects.GetObjForTag(object::ENEMY).front());
        const auto offset = item->Center() - base->Center();
        require((offset.y == 0 ? 0 : offset.y < 0 ? 1 : 2) == reference[1],
            "Skip consumes same random opportunity as successful spawn");
    }

    // 最優先の候補にプレイヤーがいる場合は別の安全候補を使う。全候補が境界外なら見送る。
    {
        object::ObjectManager objects;
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(base); objects.InitBeforeUpdate();
        const std::vector<math::Vector2f> offsets{{480,0},{339.41125f,-339.41125f},{339.41125f,339.41125f}};
        const auto player = base->Center() + offsets[reference[0]];
        object::EnemySpawner spawner(config, enemy, world);
        require(spawner.Update(3, objects, *base, player), "Random order falls back to safe candidate");
        auto item = std::dynamic_pointer_cast<object::Enemy>(objects.GetObjForTag(object::ENEMY).front());
        require(item->Center().Distance(player) >= 256, "Fallback respects player safety");
        item->TakeDamage(20); item.reset(); objects.RefreshObjects();
        object::EnemySpawner outside(config, enemy, {800,4096});
        require(!outside.Update(3, objects, *base, distant), "Random candidates respect map boundary");
        // 大きな遅延でも1体だけ生成し、現在区間の2.5秒を待ってから次の機会へ進む。
        require(spawner.Update(100, objects, *base, distant), "Stall creates only one candidate");
        require(objects.GetObjForTag(object::ENEMY).size() == 1 &&
            !spawner.Update(0.01f, objects, *base, distant), "Stall has no accumulated burst");
        base->TakeDamage(100);
        require(!spawner.Update(100, objects, *base, distant), "Candidate stops after defeat");
    }
    gameSystem::AppCtx::Deactivate();
}
/// <summary>承認された出現条件と実個体の寿命・接近・負荷を既存基盤で確認する。</summary>
void VerifyEnemySpawning()
{
    ActivateTestContext();
    auto& files = gameSystem::AppCtx::FileSystem();
    const auto enemy = combat::EnemyConfig::FromJson(files.jsonIO.Load("ProjectName/resources/data/EnemyConfig.json"));
    const auto source = files.jsonIO.Load("ProjectName/resources/data/EnemySpawnConfig.json");
    const auto config = object::EnemySpawnConfig::FromJson(source);
    require(config.interval == 4 && config.firstDelay == 3 && config.distance == 480 && config.limit == 8,
        "Committed spawn defaults match approval");
    for (const auto key : {"interval", "firstDelay", "distance", "limit"})
    {
        auto invalid = source; invalid[key] = -1;
        bool rejected = false;
        try { object::EnemySpawnConfig::FromJson(invalid); } catch (const std::exception&) { rejected = true; }
        require(rejected, "Spawn JSON rejects outside approval");
    }
    auto fractional = source; fractional["limit"] = 8.5;
    bool rejected = false;
    try { object::EnemySpawnConfig::FromJson(fractional); } catch (const std::exception&) { rejected = true; }
    require(rejected, "Spawn limit rejects fractional JSON");
    auto changed = source;
    changed["interval"] = 3; changed["firstDelay"] = 2; changed["distance"] = 640; changed["limit"] = 12;
    const auto adjusted = object::EnemySpawnConfig::FromJson(changed);
    require(adjusted.interval == 3 && adjusted.firstDelay == 2 && adjusted.distance == 640 && adjusted.limit == 12,
        "Delegated JSON changes are preserved");
    const math::Vector2f world{16384, 4096}, distantPlayer{16,16};
    // 画面外の単体も対象。撃破直後は一覧から除去される前でも次の生存敵へ切り替える。
    {
        object::ObjectManager objects;
        const math::Vector2f baseCenter{768, 2048};
        require(!ui::NearestEnemyOffset(objects, baseCenter), "Empty scene has no nearest enemy");
        auto far = std::make_shared<object::Enemy>(baseCenter + math::Vector2f{1800, -2400}, enemy);
        objects.AddInitializedObject(far);
        auto offset = ui::NearestEnemyOffset(objects, baseCenter);
        require(offset && offset->Length() == 3000 && std::string(ui::DirectionText(*offset)) == "UP-RIGHT",
            "Offscreen enemy uses base-to-center distance and direction");
        auto close = std::make_shared<object::Enemy>(baseCenter + math::Vector2f{-40, 0}, enemy);
        objects.AddInitializedObject(close);
        offset = ui::NearestEnemyOffset(objects, baseCenter);
        require(offset && offset->x == -40, "Closest living enemy wins");
        close->TakeDamage(30);
        offset = ui::NearestEnemyOffset(objects, baseCenter);
        require(offset && offset->x == 1800, "Dead enemy is immediately excluded");
        far->TakeDamage(30);
        require(!ui::NearestEnemyOffset(objects, baseCenter), "No stale target after final kill");
    }
    auto& dt = const_cast<float&>(gameSystem::FrameRate::GetDeltaTime());
    const float previousDt = dt;
    for (int fps : {30, 60, 120})
    {
        object::ObjectManager objects;
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(base); objects.InitBeforeUpdate();
        object::EnemySpawner spawner(config, enemy, world);
        int count = 0;
        for (int frame = 1; frame <= fps * 60; ++frame)
        {
            require(!spawner.Update(0, objects, *base, distantPlayer), "Paused spawn does not advance");
            if (!spawner.Update(1.0f / fps, objects, *base, distantPlayer)) continue;
            require(std::abs(frame / double(fps) - (3 + 4 * count)) <= 1.0 / fps, "Spawn schedule has no frame drift");
            auto spawned = std::dynamic_pointer_cast<object::Enemy>(objects.GetObjForTag(object::ENEMY).front());
            const auto delta = spawned->Center() - base->Center();
            require(std::abs(delta.Length() - 480) < 0.01f, "Spawn distance from current base");
            require(count % 3 == 0 ? delta.y == 0 : count % 3 == 1 ? delta.y < 0 : delta.y > 0, "Direction cycle");
            spawned->TakeDamage(30); spawned.reset(); objects.RefreshObjects();
            ++count;
        }
        require(count == 15, "Sixty seconds has fifteen opportunities");
        std::cout << "Spawn " << fps << "fps: count=" << count << " times=3..59s\n";
    }
    {
        object::ObjectManager objects;
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(base); objects.InitBeforeUpdate();
        object::EnemySpawner spawner(adjusted, enemy, world);
        require(!spawner.Update(1.9f, objects, *base, distantPlayer) && spawner.Update(0.1f, objects, *base, distantPlayer),
            "Adjusted first delay reaches real generation");
        auto first = std::dynamic_pointer_cast<object::Enemy>(objects.GetObjForTag(object::ENEMY).front());
        require(std::abs(first->Center().Distance(base->Center()) - 640) < 0.01f, "Adjusted distance reaches real enemy");
        require(!spawner.Update(2.9f, objects, *base, distantPlayer) && spawner.Update(0.1f, objects, *base, distantPlayer),
            "Adjusted interval reaches real generation");
        base->TakeDamage(100);
        require(!spawner.Update(100, objects, *base, distantPlayer), "No generation after base reaches zero HP");
    }
    // 返却前の領域を上書きせず、同じ領域の再構築で古い弱参照・HP・接触時計を継承しない。
    {
        object::ObjectManager objects;
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(base); objects.InitBeforeUpdate();
        auto spawner = std::make_unique<object::EnemySpawner>(config, enemy, world);
        require(spawner->Update(3, objects, *base, distantPlayer), "Pool first acquisition");
        const auto& view = objects;
        require(view.GetObjForTag(0xffffffffu).empty(), "Unknown tag returns an empty snapshot");
        auto snapshot = view.GetObjForTag(object::ENEMY);
        require(snapshot.size() == 1, "Const lookup returns the registered enemy");
        auto first = std::dynamic_pointer_cast<object::Enemy>(snapshot.front());
        const auto address = first.get();
        const auto oldId = first->TargetId();
        std::weak_ptr<object::Enemy> old = first;
        dt = 1.0f / 60;
        for (int i = 0; i < 300 && base->Health() == 100; ++i) objects.Update();
        require(base->Health() == 90, "Pooled enemy starts contact timer");
        first->TakeDamage(30); objects.RefreshObjects();
        require(spawner->Update(4, objects, *base, distantPlayer), "Pool uses another slot while old owner remains");
        auto second = std::dynamic_pointer_cast<object::Enemy>(objects.GetObjForTag(object::ENEMY).front());
        require(second.get() != address && !first->CanBeAttacked(), "Owned dead slot is not overwritten");
        first.reset();
        require(!old.expired() && snapshot.front().get() == address && spawner->OccupiedSlots() == 2,
            "Snapshot alone retains the removed enemy across registration");
        snapshot.clear();
        require(old.expired(), "Old weak reference expires before reuse");
        second->TakeDamage(30); second.reset(); objects.RefreshObjects();
        require(spawner->Update(4, objects, *base, distantPlayer), "Returned slot can be acquired again");
        auto reused = std::dynamic_pointer_cast<object::Enemy>(objects.GetObjForTag(object::ENEMY).front());
        require(reused.get() == address && reused->Health() == 30 && reused->CanBeAttacked() &&
            reused->TargetId() != oldId && old.expired(), "Same storage has fresh health, collider identity and weak lifetime");
        // 再構築後も既存の接触処理を通り、Colliderと対象参照が有効であることを確認。
        spawner.reset(); // Spawnerが先に破棄されても管理中の個体・領域は有効。
        dt = 1.0f / 60;
        for (int i = 0; i < 300 && base->Health() == 90; ++i) objects.Update();
        require(base->Health() == 80 && reused->CanBeAttacked(), "Pool storage survives spawner and contacts after reconstruction");
        reused.reset();
    }
    {
        object::ObjectManager objects;
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(base); objects.InitBeforeUpdate();
        object::EnemySpawner spawner(config, enemy, world);
        std::vector<std::shared_ptr<object::Enemy>> retained;
        for (int i = 0; i < 12; ++i)
        {
            require(spawner.Update(i == 0 ? 3.0f : 4.0f, objects, *base, distantPlayer), "Pool acquires each free slot");
            auto item = std::dynamic_pointer_cast<object::Enemy>(objects.GetObjForTag(object::ENEMY).front());
            item->TakeDamage(30); objects.RefreshObjects(); retained.push_back(item);
        }
        require(!spawner.Update(4, objects, *base, distantPlayer), "Exhausted pool skips without overwriting retained objects");
        retained.clear();
        require(!spawner.Update(0.1f, objects, *base, distantPlayer) &&
            spawner.Update(3.9f, objects, *base, distantPlayer), "Returned pool waits next interval without backlog");
    }
    // 上限・候補不成立で見送った分を、空きができても即補充しない。
    for (int limit : {8, 12})
    {
        object::ObjectManager objects;
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(base); objects.InitBeforeUpdate();
        auto settings = config; settings.limit = limit;
        object::EnemySpawner spawner(settings, enemy, world);
        for (int i = 0; i < limit; ++i)
            objects.AddInitializedObject(std::make_unique<object::Enemy>(math::Vector2f{100, 100.0f + i * 64}, enemy));
        require(!spawner.Update(3, objects, *base, distantPlayer), "At cap skips opportunity");
        { auto dead = std::dynamic_pointer_cast<object::Enemy>(objects.GetObjForTag(object::ENEMY).front()); dead->TakeDamage(30); }
        objects.RefreshObjects();
        require(!spawner.Update(0.1f, objects, *base, distantPlayer), "Free slot does not immediately refill");
        require(spawner.Update(3.9f, objects, *base, distantPlayer), "Next interval fills one slot");
        require(objects.GetObjForTag(object::ENEMY).size() == limit, "Live cap is exact");
    }
    {
        object::ObjectManager objects;
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(base); objects.InitBeforeUpdate();
        object::EnemySpawner blocked(config, enemy, {800,4096});
        require(!blocked.Update(3, objects, *base, distantPlayer) && objects.GetObjForTag(object::ENEMY).empty(),
            "All three candidates outside map are skipped without clamp");
        object::EnemySpawner spawner(config, enemy, world);
        const auto front = base->Center() + math::Vector2f{480,0};
        require(spawner.Update(3, objects, *base, front), "Player exclusion tries another candidate");
        const auto first = std::dynamic_pointer_cast<object::Enemy>(objects.GetObjForTag(object::ENEMY).front());
        require(first->Center().y < base->Center().y && first->Center().Distance(front) >= 256, "Fallback is upper and safe");
        for (const auto direction : {math::Vector2f{1,0}, math::Vector2f{1,1}.Norm()})
            objects.AddInitializedObject(std::make_unique<object::Enemy>(base->Center() + direction * 480, enemy));
        object::EnemySpawner occupied(config, enemy, world);
        require(!occupied.Update(3, objects, *base, distantPlayer), "All candidates within enemy clearance are skipped");
        for (const auto& item : objects.GetObjForTag(object::ENEMY)) std::dynamic_pointer_cast<object::Enemy>(item)->TakeDamage(30);
        objects.RefreshObjects();
        require(!occupied.Update(0.1f, objects, *base, distantPlayer), "Position skip waits full interval");
        require(occupied.Update(3.9f, objects, *base, distantPlayer), "Position recovery creates next interval");
        // 初期化失敗時の個体と登録を回収し、既存個体の参照は保つ。
        bool destroyed = false; col2d::ColliderManager* colliderManager = nullptr; col2d::ColliderID failedID{};
        try { objects.AddInitializedObject(std::make_unique<FailingSpawn>(destroyed, colliderManager, failedID)); }
        catch (const std::runtime_error&) {}
        require(destroyed && colliderManager && !colliderManager->GetCollider(failedID), "Failed spawn releases object and collider");
        require(base->TakeDamage(1), "Failed spawn does not remove base collider");
        require(objects.GetObjForTag(object::ENEMY).size() == 1, "Failed spawn not exposed in collection");
        // 更新中に保留された個体でも、初期化例外時に指定の解放関数が一度だけ呼ばれる。
        struct DeferredRegistration final : object::GameObject
        {
            std::function<void()> enqueue;
            void Init() override {}
            void Update() override { enqueue(); }
            void Draw() override {}
            object::ObjectTag MyObjectTag() const override { return object::ENEMY; }
        };
        {
            int releases = 0;
            object::ObjectManager deferred;
            auto source = std::make_shared<DeferredRegistration>();
            source->enqueue = [&] {
                deferred.AddObject(new FailingSpawn(destroyed, colliderManager, failedID),
                    [&](object::GameObject* obj) { ++releases; delete obj; });
            };
            deferred.AddInitializedObject(source);
            try { deferred.Update(); }
            catch (const std::runtime_error&) {}
            require(releases == 1 && !deferred.Colliders().GetCollider(failedID) &&
                deferred.GetObjForTag(object::ENEMY).size() == 1, "Deferred failure honors deleter and removes collider");
        }
        require(occupied.Update(100, objects, *base, distantPlayer), "Long stall generates at most one");
        require(objects.GetObjForTag(object::ENEMY).size() == 2 && !occupied.Update(0.01f, objects, *base, distantPlayer),
            "No backlog burst after stall");
    }
    // 形状を含む実接触までの時間。AIは画面内外を参照せず、登録直後はまだ動かない。
    for (int fps : {30,60,120}) for (int direction = 0; direction < 3; ++direction)
    {
        dt = 1.0f / fps;
        object::ObjectManager objects;
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(base); objects.InitBeforeUpdate();
        const math::Vector2f offset = direction == 0 ? math::Vector2f{480,0} : math::Vector2f{1, direction == 1 ? -1.0f : 1.0f}.Norm() * 480;
        objects.AddInitializedObject(std::make_unique<object::Enemy>(base->Center() + offset, enemy));
        int frames = 0;
        while (base->Health() == 100 && frames < fps * 10) { objects.Update(); ++frames; }
        require(base->Health() == 90, "Dynamic enemy resolves target and gives first contact damage");
        std::cout << "Approach " << fps << "fps direction=" << direction << " firstContact=" << frames / double(fps) << "s\n";
        objects.RemoveObject(base);
        objects.Update(); // weak_ptrが失効した後の更新も安全。
    }
    // 性能用の限定fixture: HP0でもManager単体を更新し、上限数を60秒相当維持する。
    // 実Playの勝敗後継続を意味しない。30フレームごとに1体を撃破して登録し直す。
    for (int count : {10,20})
    {
        dt = 1.0f / 60;
        object::ObjectManager objects;
        auto* base = new object::MovingBase(ReadStageConfig());
        objects.AddObject(base); objects.InitBeforeUpdate();
        for (int i = 0; i < count; ++i)
            objects.AddInitializedObject(std::make_unique<object::Enemy>(base->Center() + math::Vector2f{96, float(i * 4)}, enemy));
        double total = 0, maximum = 0;
        for (int frame = 0; frame < 3600; ++frame)
        {
            const auto start = std::chrono::steady_clock::now();
            objects.Update();
            if (frame % 30 == 0)
            {
                { auto dead = std::dynamic_pointer_cast<object::Enemy>(objects.GetObjForTag(object::ENEMY).front()); dead->TakeDamage(30); }
                objects.RefreshObjects();
                objects.AddInitializedObject(std::make_unique<object::Enemy>(base->Center() + math::Vector2f{96,0}, enemy));
            }
            const double ms = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now() - start).count();
            total += ms; maximum = std::max(maximum, ms);
            require(objects.GetObjForTag(object::ENEMY).size() == count, "Repeated destruction and replacement keeps exact count");
        }
        std::cout << "Load " << count << " enemies, 3600 updates/120 replacements: mean=" << total/3600 << "ms max=" << maximum << "ms (no drawing)\n";
    }
    dt = previousDt;
    gameSystem::AppCtx::Deactivate();
    std::cout << "PASS: dynamic spawn schedule, limits, safety, reference resolution and lifetime\n";
}

/// <summary>HUDの値と丸め、方向、Pと移動拠点の非貫通を既存Colliderで確認する。</summary>
void VerifyHudAndPlayerContact()
{
    const auto initial = ui::MakeHudValues(100, 0, 0, 4800, {256, 0});
    require(initial.health == 100 && initial.distance == 0 && initial.remaining == 4800 &&
        initial.baseDistance == 256 && !initial.isNear && ui::ProgressPercent(initial.progress) == 0,
        "Initial HUD uses stage values");
    const auto damaged = ui::MakeHudValues(40, 0.5f, 2400, 2400, {0, -128});
    require(damaged.health == 40 && damaged.distance == 2400 && damaged.isNear &&
        ui::ProgressPercent(damaged.progress) == 50 && std::string(ui::DirectionText(damaged.toBase)) == "UP",
        "Damage, travel and NEAR reflect actual values");
    require(!ui::MakeHudValues(0, 0, 0, 4800, {129, 0}).isNear &&
        ui::ProgressPercent(std::nextafter(1.0f, 0.0f)) == 99 && ui::ProgressPercent(1) == 100,
        "HUD boundary never reports early arrival");
    require(std::string(ui::DirectionText({1, 1})) == "DOWN-RIGHT" &&
        std::string(ui::DirectionText({-1, -1})) == "UP-LEFT" &&
        std::string(ui::DirectionText({0, 0})) == "HERE", "HUD world direction convention");

    for (int fps : {30, 60, 120})
        for (bool reverse : {false, true})
            for (int side = 0; side < 5; ++side)
            {
                col2d::ColliderManager manager;
                col2d::ColliderDef b{}, p{};
                b.localPos = {720, 2016}; b.isActive = true; b.isTrigger = false;
                // 右側で静止／左から追突／上下から侵入／同じ深さの角接触を再現する。
                const math::Vector2f starts[] = {{816,2032}, {688,2032}, {752,1984}, {752,2080}, {810,2074}};
                const math::Vector2f speeds[] = {{0,0}, {240,0}, {0,240}, {0,-240}, {0,0}};
                p.localPos = starts[side]; p.isActive = true; p.isTrigger = false; p.contactAfterMove = true;
                col2d::ColliderID base, player;
                if (reverse) player = manager.CreateRectCollider(&p, {32,32}, object::PLAYER);
                base = manager.CreateRectCollider(&b, {96,64}, object::BASE);
                if (!reverse) player = manager.CreateRectCollider(&p, {32,32}, object::PLAYER);
                manager.AddMask(player, col2d::RECT, object::BASE);
                for (int frame = 0; frame < fps; ++frame)
                {
                    manager.GetCollider(base)->SetVelocity({80.0f/fps,0});
                    manager.GetCollider(player)->SetVelocity(speeds[side] / static_cast<float>(fps));
                    manager.Step();
                    const auto bp = manager.GetCollider(base)->GetColliderDef()->localPos;
                    const auto pp = manager.GetCollider(player)->GetColliderDef()->localPos;
                    const float overlapX = (std::min)(bp.x+96, pp.x+32) - (std::max)(bp.x, pp.x);
                    const float overlapY = (std::min)(bp.y+64, pp.y+32) - (std::max)(bp.y, pp.y);
                    require(overlapX <= 0.001f || overlapY <= 0.001f, "Player does not penetrate moving base");
                    require(std::abs(bp.x - (720 + 80.0f*(frame+1)/fps)) < 0.02f && bp.y == 2016,
                        "Player contact never stops or displaces base");
                }
            }
    std::cout << "PASS: HUD values, threshold, direction; player/base contact at 30/60/120fps\n";
}

/// <summary>配布値と旧形式の予約条件を全区間で比較し、変更・異常系はテスト用コピーで確認する。</summary>
/// <param name="source">配布用の基本生成設定。</param>
void VerifySectionWaves(const json& source)
{
    auto& io = gameSystem::AppCtx::FileSystem().jsonIO;
    auto legacy = source;
    require(legacy.erase("sectionWaves") == 1, "Shipped spawn data includes the wave table");
    constexpr double scales[]{1.00, 0.96, 0.92, 0.88, 0.84};
    constexpr int middle[]{8, 9, 10, 11, 12}; // 移行前 c43eb2a の区間表
    for (const auto file : {"Pilgrim.json", "Cargo.json"})
    {
        const auto questData = io.Load(std::filesystem::path("ProjectName/resources/data/Quests") / file);
        expedition::ExpeditionState state(quest::QuestConfig::FromJson(questData), progression::Config{}, ReadCaravanSettings());
        require(state.SectionCount() == 5, "Approved five-section map");
        for (int i = 0; i < 5; ++i)
        {
            if (i) state.Advance(state.CurrentNode().next.at(1)); // 危険ルートの終盤上限は12。
            const auto config = state.BuildSpawnConfig(source, true);
            const auto old = state.BuildSpawnConfig(legacy, true);
            const double start = 45 - i;
            for (double due : {0.0, 19.999, 20.0, start - 0.001, start, 44.999, 45.0, 60.0})
            {
                double period = 1.5;
                int cap = 12;
                if (due < 20) { period = i == 0 ? 2.9 : 2.5; cap = 6 + i; }
                else if (due < 45) { period = 2; cap = middle[i]; }
                require(config.firstDelay == 3 && config.IntervalAt(due) == period * scales[i] &&
                    config.CountAt(due) == (due >= start ? 2 : 1) && config.LimitAt(due) == cap &&
                    config.PoolCapacity() == 12, "Shipped section matches pre-migration timing and limits");
                require(old.IntervalAt(due) == config.IntervalAt(due) && old.CountAt(due) == config.CountAt(due) &&
                    old.LimitAt(due) == config.LimitAt(due), "Omitted wave table preserves legacy values");
            }
        }
    }

    expedition::ExpeditionState state(quest::QuestConfig::FromJson(
        io.Load("ProjectName/resources/data/Quests/Pilgrim.json")), progression::Config{}, ReadCaravanSettings());
    // 未到達の最終行も最初の区間開始時に拒否する。
    const auto reject = [&](const json& data) {
        bool rejected = false;
        try { (void)state.BuildSpawnConfig(data, true); }
        catch (const std::exception&) { rejected = true; }
        require(rejected, "Invalid explicit spawn data must not fall back");
    };
    auto invalid = source;
    invalid["sectionWaves"] = nullptr;
    reject(invalid);
    invalid = source;
    invalid["sectionWaves"].erase(4);
    reject(invalid);
    invalid = source;
    invalid["sectionWave"] = json::array();
    reject(invalid);
    invalid = source;
    invalid["sectionWaves"][4].erase("periodScale");
    reject(invalid);
    for (const auto& patch : {json{{"periodScale", 0}}, json{{"periodScale", true}},
        json{{"periodScale", (std::numeric_limits<double>::infinity)()}}, json{{"groupStart", -1}},
        json{{"groupStart", 61}}, json{{"groupSize", 1.5}}, json{{"groupSize", 3}},
        json{{"openingLimit", 13}}, json{{"middleLimit", 21}}, json{{"middleLimit", 10.5}},
        json{{"openingLimit", 0}}, json{{"openingLimt", 1}}})
    {
        invalid = source;
        invalid["sectionWaves"][4].update(patch);
        reject(invalid);
    }
    // 同じ実行ファイルで書き出した別ファイルを読み直す。配布データを編集しない。
    auto changed = source;
    changed["sectionWaves"][1] = {{"periodScale", 0.75}, {"groupStart", 30}, {"groupSize", 2},
        {"openingLimit", 4}, {"middleLimit", 5}};
    const auto path = std::filesystem::absolute(".verification/section-waves.json");
    io.Write(path, changed);
    state.Advance("old2");
    const auto adjusted = state.BuildSpawnConfig(io.Load(path), true);
    require(adjusted.IntervalAt(0) == 2.5 * 0.75 * 0.85 && adjusted.CountAt(29.999) == 1 &&
        adjusted.CountAt(30) == 2 && adjusted.LimitAt(0) == 4 && adjusted.LimitAt(20) == 5 &&
        adjusted.LimitAt(45) == 12, "Edited wave resolves once with old road multiplier");
    state.Advance("safe3");
    state.Advance("safe4");
    state.Advance("safe5");
    const auto safe = state.BuildSpawnConfig(source, true);
    require(safe.IntervalAt(20) == 2 * 0.84 && safe.LimitAt(20) == 10 && safe.PoolCapacity() == 10,
        "Safe route clamps middle cap to pool and removes old road multiplier");
    std::cout << "PASS: section waves, both quests, legacy, invalid data and edited copy\n";
}

/// <summary>描画なしで画面外条件・上限到達・探索時の供給・占有寿命を実生成経路で検証する。</summary>
void VerifyOffscreenSpawning()
{
    ActivateTestContext();
    auto& files = gameSystem::AppCtx::FileSystem();
    const auto source = files.jsonIO.Load("ProjectName/resources/data/EnemySpawnConfig.json");
    const auto questData = files.jsonIO.Load("ProjectName/resources/data/Quests/Pilgrim.json");
    VerifySectionWaves(source);
    const auto shipped = quest::QuestConfig::FromJson(questData).BuildSpawnConfig(source);
    // 区間境界の直前・一致時で値を検証する。予約済み時刻は生成時計が保持する。
    for (double time : {0.0, 19.999, 20.0, 44.999, 45.0, 60.0})
    {
        double interval = 2.5;
        int count = 1, limit = 6;
        if (time >= 20) { interval = 2; limit = 8; }
        if (time >= 45) { interval = 1.5; count = 2; limit = 12; }
        require(shipped.IntervalAt(time) == interval && shipped.CountAt(time) == count && shipped.LimitAt(time) == limit,
            "Offscreen approved stage boundaries");
    }
    // 新しい入力境界だけを確認し、旧比較の検証は既存テストへ任せる。
    for (const auto& invalid : {json{{"mode", "offscreen"}, {"limit", 21}},
        json{{"mode", "offscreen"}, {"limit", 10.5}}, json{{"mode", "unknown"}},
        json{{"mode", "classic"}, {"limit", 20}}})
    {
        auto data = questData;
        data["enemySpawn"] = invalid;
        bool rejected = false;
        try { quest::QuestConfig::FromJson(data).BuildSpawnConfig(source); }
        catch (const std::exception&) { rejected = true; }
        require(rejected, "Invalid density override rejected at loading boundary");
    }
    const auto enemies = files.jsonIO.Load("ProjectName/resources/data/EnemyConfig.json");
    const auto enemy = combat::EnemyConfig::FromJson(enemies);
    // 候補はカメラに依存せず、拠点移動と同量だけ平行移動する。各方向の両距離帯を保持する。
    const math::Vector2f origin{768, 2048}, shift{200, -100};
    const auto ring = spawnPosition::Candidates(origin, shipped.distance);
    const auto moved = spawnPosition::Candidates(origin + shift, shipped.distance);
    for (size_t i = 0; i < ring.size(); ++i)
    {
        float expectedRadius = shipped.distance;
        if (i % 2 != 0) expectedRadius += spawnPosition::RingWidth;
        require(std::abs(ring[i].Distance(origin) - expectedRadius) < 0.001f &&
            (moved[i] - ring[i]).Distance(shift) < 0.001f,
            "Ring candidates preserve both radii and caravan translation");
    }
    // 中心だけが画面外でも、非対称な旧ラベルや余白が重なれば採用しない。
    const shape::Rect sampleView{{0,0}, {1920,1080}};
    auto smallVisual = enemy;
    smallVisual.look = combat::EnemyConfig::Look::Normal;
    require(spawnPosition::Outside({-80,540}, smallVisual, sampleView) &&
        !spawnPosition::Outside({-80,540}, enemy, sampleView) &&
        !spawnPosition::Outside({1950,540}, smallVisual, sampleView),
        "Offscreen test uses complete visual bounds and margin");
    // 速度差が小さい敵は後方から追いつけない。距離÷敵速度だけの判定へ戻さない。
    auto slow = enemy;
    slow.Speed = 94;
    const shape::Rect target{{720,2016}, {96,64}};
    require(spawnPosition::CanApproach({1408,2048}, slow, target, 80, 15000) &&
        !spawnPosition::CanApproach({128,2048}, slow, target, 80, 15000),
        "Pursuit estimate distinguishes ahead from behind a moving caravan");
    const auto world = ReadStageConfig();
    auto& dt = const_cast<float&>(gameSystem::FrameRate::GetDeltaTime());
    const float previousDt = dt;
    auto& camera = gameSystem::Camera::Instance();
    // 毎機会に敵を除去して上限見送りを避け、実生成時計の予約列を独立した期待値と照合する。
    for (const auto route : {"safe", "danger"}) for (int fps : {30,60,120})
    {
        // E5-04 第2区間の予約を百分の一秒単位で独立に計算する。
        // 境界をまたいでも予約は動かさず、次の周期は予約時刻から決める。
        int due = 300;
        dt = 1.0f / fps;
        object::ObjectManager objects;
        // 時刻検証だけは終端を延長し、終端までに接近不能な候補の正常な見送りと分離する。
        auto scheduleWorld = world;
        scheduleWorld.TrialEndX = 15000;
        auto base = std::make_shared<object::MovingBase>(scheduleWorld);
        objects.AddInitializedObject(base);
        expedition::ExpeditionState routeState(quest::QuestConfig::FromJson(questData), progression::Config{}, ReadCaravanSettings());
        routeState.Advance(route);
        object::EnemySpawner spawner(routeState.BuildSpawnConfig(source), enemy, {world.WorldWidth, world.WorldHeight});
        auto tracking = base->Center();
        camera.SetWorldSize({world.WorldWidth, world.WorldHeight});
        camera.SetTarget(&tracking, true);
        camera.Update();
        for (int frame = 1; frame <= fps * 60; ++frame)
        {
            objects.Update();
            tracking = base->Center();
            camera.Update();
            if (!spawner.Update(dt, objects, *base, tracking)) continue;
            // 端数のある期限は、期限以上になる最初のフレームに限って成立する。
            const int expectedFrame = (due * fps + 99) / 100;
            require(frame == expectedFrame,
                "Offscreen reservations persist across 20/45 second boundaries at every frame rate");
            const auto active = objects.GetObjForTag(object::ENEMY);
            const size_t expectedCount = due >= 4400 ? 2 : 1;
            require(active.size() == expectedCount, "Offscreen opportunity uses approved spawn count");
            if (due < 2000) due += 240;
            else if (due < 4500) due += 192;
            else due += 144;
            for (const auto& entry : active) std::dynamic_pointer_cast<object::Enemy>(entry)->TakeDamage(1000);
            objects.RefreshObjects();
        }
        require(due > 6000, "Offscreen schedule completes without extra boundary spawns");
        camera.ClearTarget(&tracking);
    }
    for (int limit : {10,12,20}) for (int fps : {30,60,120})
    {
        auto config = quest::QuestConfig::FromJson(questData).BuildSpawnConfig(source);
        config.limit = limit;
        config.Validate();
        dt = 1.0f / fps;
        object::ObjectManager objects;
        // 負荷fixtureは敗北を避ける。将来用20体だけ終端を延長し、接近期限と容量を分離する。
        // 現行60秒終端では円環候補の見送りで最大19体になる（Issue #82の旧/新比較）。
        auto loadWorld = world;
        if (limit == 20) loadWorld.TrialEndX = 15000;
        auto base = std::make_shared<object::MovingBase>(loadWorld, object::CaravanStart{{1000, 1000}});
        objects.AddInitializedObject(base);
        object::EnemySpawner spawner(config, enemy, {world.WorldWidth, world.WorldHeight}, &enemies.at("alphaTypes"));
        math::Vector2f tracking = base->Center();
        camera.SetWorldSize({world.WorldWidth, world.WorldHeight});
        camera.SetTarget(&tracking, true);
        camera.Update();
        std::vector<uint64_t> observed;
        size_t maximum = 0, generated = 0;
        double totalUpdate = 0, maxUpdate = 0, totalSpawn = 0;
        for (int frame = 0; frame < fps * 60; ++frame)
        {
            const auto start = std::chrono::steady_clock::now();
            objects.Update();
            base->Repair();
            tracking = base->Center();
            camera.Update();
            const auto updated = std::chrono::steady_clock::now();
            const auto view = camera.VisibleRect();
            spawner.Update(dt, objects, *base, tracking);
            const auto spawned = std::chrono::steady_clock::now();
            const double ms = std::chrono::duration<double,std::milli>(updated-start).count();
            totalUpdate += ms;
            maxUpdate = std::max(maxUpdate, ms);
            totalSpawn += std::chrono::duration<double,std::milli>(spawned-updated).count();
            const auto active = objects.GetObjForTag(object::ENEMY);
            maximum = std::max(maximum, active.size());
            require(active.size() <= size_t(config.LimitAt((frame+1.0)/fps)) && spawner.OccupiedSlots() <= size_t(limit),
                "Offscreen live and occupied counts stay within limits");
            for (const auto& object : active)
            {
                auto instance = std::dynamic_pointer_cast<object::Enemy>(object);
                if (std::find(observed.begin(), observed.end(), instance->TargetId()) != observed.end()) continue;
                observed.push_back(instance->TargetId());
                ++generated;
                auto visual = enemy;
                visual.look = combat::EnemyConfig::Look::Normal;
                require(spawnPosition::Outside(instance->Center(), visual, view), "Every generated sprite is fully offscreen");
                require(instance->Center().Distance(tracking) >= spawnPosition::PlayerClearance,
                    "Every generated enemy respects player clearance");
            }
        }
        require(maximum == size_t(limit), "Dedicated 60 second fixture reaches target live count");
        // 所有参照の残る撃破個体は生存数から消えても占有する。解放後だけ枠を返す。
        auto held = std::dynamic_pointer_cast<object::Enemy>(objects.GetObjForTag(object::ENEMY).front());
        std::weak_ptr<object::Enemy> weak = held;
        const auto occupied = spawner.OccupiedSlots();
        held->TakeDamage(1000);
        objects.RefreshObjects();
        require(spawner.OccupiedSlots() == occupied && !held->CanBeAttacked(), "Retained dead object still occupies its slot");
        held.reset();
        require(weak.expired() && spawner.OccupiedSlots() == occupied-1, "Last owner releases pool slot");
        std::cout << "Offscreen " << fps << "fps cap=" << limit << " maxLive=" << maximum << " generated=" << generated
            << " updateMean=" << totalUpdate/(fps*60) << "ms updateMax=" << maxUpdate
            << "ms spawnMean=" << totalSpawn/(fps*60) << "ms (no drawing, repaired base)\n";
        camera.ClearTarget(&tracking);
    }
    // 探索時はカメラを拠点から離す。世界四隅でも成立する候補だけを生成する。
    for (const auto target : {math::Vector2f{16,16}, {16368,16}, {16,4080}, {16368,4080}, {2368,2568}})
    {
        object::ObjectManager objects;
        auto base = std::make_shared<object::MovingBase>(world);
        objects.AddInitializedObject(base);
        auto tracking = target;
        camera.SetTarget(&tracking, true);
        camera.Update();
        const auto config = quest::QuestConfig::FromJson(questData).BuildSpawnConfig(source);
        object::EnemySpawner spawner(config, enemy, {world.WorldWidth, world.WorldHeight}, &enemies.at("alphaTypes"));
        bool generated = false;
        for (int frame = 0; frame < 360; ++frame)
            generated = spawner.Update(1.0f/60, objects, *base, tracking) || generated;
        require(generated, "Exploration and world corners retain offscreen route candidates");
        for (const auto& entry : objects.GetObjForTag(object::ENEMY))
        {
            const auto instance = std::dynamic_pointer_cast<object::Enemy>(entry);
            auto visual = enemy; visual.look = combat::EnemyConfig::Look::Normal;
            require(spawnPosition::Outside(instance->Center(), visual, camera.VisibleRect()), "Corner spawning stays outside view");
        }
        camera.ClearTarget(&tracking);
    }
    // 画面がマップ全体を覆う条件では、画面内へ救済生成しない。
    {
        object::ObjectManager objects;
        auto small = world; small.WorldWidth = 640; small.WorldHeight = 480; small.BaseCenter = {320,240};
        auto base = std::make_shared<object::MovingBase>(small);
        objects.AddInitializedObject(base);
        math::Vector2f tracking{320,240};
        camera.SetWorldSize({640,480}); camera.SetTarget(&tracking,true); camera.Update();
        auto config = quest::QuestConfig::FromJson(questData).BuildSpawnConfig(source);
        object::EnemySpawner spawner(config, enemy, {640,480}, &enemies.at("alphaTypes"));
        require(!spawner.Update(3, objects, *base, tracking) && spawner.OccupiedSlots() == 0,
            "No valid offscreen location skips the opportunity");
        camera.ClearTarget(&tracking);
    }
    dt = previousDt;
    gameSystem::AppCtx::Deactivate();
}

/// <summary>既存処理を用いて、このテストが担当する回帰条件を検証する。</summary>
/// <returns>全条件が成功すると0。不成立時はrequireから終了コード1で終了する。</returns>
/// <summary>磁石の境界・停止・行き過ぎ・合算と新規試行の初期値を確認する。</summary>
void VerifyExperienceDrops()
{
    for (int fps : {30, 60, 120})
    {
        object::ExperienceDrops drops;
        drops.Add({160, 0});
        drops.Add({161, 0});
        drops.Update(0, {});
        require(drops.Count() == 2 && drops.Total() == 0, "XP pause preserves state");
        for (int frame = 0; frame < fps; ++frame) drops.Update(1.0f / fps, {});
        require(drops.Total() == 1 && drops.Count() == 1, "XP inclusive magnet boundary and outside");
        drops.Update(1.0f / fps, {161, 0});
        require(drops.Total() == 2 && drops.Count() == 0, "XP coincident pickup without normalization");
        drops.Add({100, 0});
        drops.Update(1, {});
        drops.Update(1, {});
        require(drops.Total() == 3 && drops.Count() == 0, "XP overshoot and duplicate prevention");
    }
    object::ExperienceDrops moving;
    moving.Add({160, 0});
    moving.Update(1.0f / 60, {});
    // 吸引開始後にプレイヤーが離れても追従し、二度目の範囲進入を要求しない。
    moving.Update(2, {-500, 0});
    require(moving.Total() == 1 && moving.Count() == 0, "XP attraction persists outside magnet");
    object::ExperienceDrops full;
    for (int i = 0; i < 300; ++i) full.Add({0, 0});
    require(full.Count() == 256, "XP bounded storage");
    full.Update(1.0f / 60, {});
    require(full.Total() == 300 && full.Count() == 0, "XP cap merge preserves reward");
    object::ExperienceDrops fresh;
    require(fresh.Total() == 0 && fresh.Count() == 0, "XP fresh trial resets all state");
    std::cout << "PASS: experience magnet, pickup, pause, cap and fresh trial\n";
}

/// <summary>移行前の増分・上限を配布値と旧形式に照合し、別ファイルで設定変更を確認する。</summary>
void VerifyGrowthConfig()
{
    using namespace progression;
    auto& io = gameSystem::AppCtx::FileSystem().jsonIO;
    const auto source = io.Load("ProjectName/resources/data/ProgressionConfig.json");
    auto legacy = source;
    require(legacy.erase("upgrades") == 1 && source.at("upgrades").size() == 7, "All seven upgrade settings shipped");
    // a86b29d の Multiplier、MaxTargetRank、MaxRangeRank から独立に固定した期待値。
    constexpr float expected[]{0.20f, 0.15f, 0.10f, 0.25f, 0.0f, 0.20f};
    for (const auto& data : {source, legacy})
    {
        const auto config = Config::FromJson(data);
        ProgressionState growth(config);
        growth.AddExperience(5047);
        require(growth.Level() == 99 && growth.Pending() == 98 && growth.TargetCount() == 1 &&
            growth.RankLimit(Upgrade::Targets) == 2 && growth.RankLimit(Upgrade::Range) == 3,
            "Original level cap, base count and limits");
        for (int i = 0; i < 6; ++i)
        {
            const auto type = static_cast<Upgrade>(i);
            const auto choices = growth.Choices();
            require(config.steps[i] == expected[i] && choices.size() == 3 && choices.front() == type,
                "Original increments and candidate order");
            require(growth.Select(type) && growth.Multiplier(type) == 1 + expected[i], "Original first rank");
        }
    }

    auto edited = source;
    edited["upgrades"] = {{"rangeMaxRank", 1}, {"rangeStep", 0.125}, {"targetMaxRank", 1},
        {"magnetStep", 0.5}, {"movementStep", 0.125}, {"attackSpeedStep", 0.25}, {"damageStep", 0.5}};
    const auto path = std::filesystem::absolute(".verification/growth-test.json");
    io.Write(path, edited);
    expedition::ExpeditionState state(quest::QuestConfig::FromJson(
        io.Load("ProjectName/resources/data/Quests/Pilgrim.json")), Config::FromJson(io.Load(path)), ReadCaravanSettings());
    auto& growth = state.growth;
    growth.AddExperience(200);
    for (auto type : {Upgrade::Damage, Upgrade::AttackSpeed, Upgrade::Movement, Upgrade::Magnet,
        Upgrade::Targets, Upgrade::Range})
    {
        const int pending = growth.Pending();
        const auto preview = growth.Multiplier(type, true);
        const auto targets = growth.TargetCount(true);
        const auto range = growth.AttackRange(160, 0.8f, true);
        require(growth.Pending() == pending && growth.Rank(type) == 0 && growth.Select(type),
            "Preview never commits the edited definition");
        require(growth.Multiplier(type) == preview, "Preview matches acquired rank");
        if (type == Upgrade::Targets) require(growth.TargetCount() == targets, "Edited target preview");
        if (type == Upgrade::Range) require(growth.AttackRange(160, 0.8f) == range, "Edited range preview");
    }
    // 下げた上限が候補窓に入る位置まで進め、除外後も3候補を順番どおり補う。
    require(growth.Select(Upgrade::Damage) && growth.Select(Upgrade::AttackSpeed), "Advance candidate window");
    const auto choices = growth.Choices();
    require(choices.size() == 3 && choices[0] == Upgrade::Movement && choices[1] == Upgrade::Magnet &&
        choices[2] == Upgrade::Damage && !growth.Select(Upgrade::Targets) && !growth.Select(Upgrade::Range) &&
        growth.TargetCount(true) == 2 && growth.AttackRange(160, 1, true) == 180, "Edited caps and selection order");
    auto next = state;
    next.Advance("fog2");
    const auto& carried = next.growth;
    require(carried.Damage(10, 1.25f) == 25 && carried.AttackInterval(0.5f) == 0.5f / 1.5f &&
        carried.MoveSpeed(240) == 270 && carried.MagnetRadius(160) == 240 &&
        carried.AttackRange(160, next.CurrentNode().route.rangeMultiplier) == 144 && carried.TargetCount() == 2,
        "Edited definitions and acquired ranks survive section copy");

    for (const auto& patch : {json(nullptr), json::array(), json{{"damgeStep", 0.1}}, json{{"damageStep", true}},
        json{{"magnetStep", "0.2"}}, json{{"movementStep", 0}}, json{{"attackSpeedStep", -0.1}},
        json{{"attackSpeedStep", 0.5}}, json{{"rangeStep", 0.21}}, json{{"damageStep", 1.01}},
        json{{"damageStep", (std::numeric_limits<double>::infinity)()}},
        json{{"movementStep", (std::numeric_limits<double>::quiet_NaN)()}},
        json{{"targetMaxRank", 2.0}}, json{{"targetMaxRank", 3}}, json{{"rangeMaxRank", 4}},
        json{{"rangeMaxRank", 0}}, json{{"targetMaxRank", (std::numeric_limits<uint64_t>::max)()}}})
    {
        auto invalid = legacy;
        invalid["upgrades"] = patch;
        bool rejected = false;
        try { (void)Config::FromJson(invalid); }
        catch (const std::exception&) { rejected = true; }
        require(rejected, "Reject invalid explicit upgrade definition");
    }
    std::cout << "PASS: growth defaults, legacy, edited JSON, previews, carry and invalid inputs\n";
}

/// <summary>強化の仮表示と選択後の一致、実攻撃の境界・対象数・待ち時間を確認する。</summary>
void VerifyAbilityPreview()
{
    using progression::Upgrade;
    progression::ProgressionState growth(progression::Config{});
    growth.AddExperience(200);
    for (auto choice : {Upgrade::Movement, Upgrade::AttackSpeed, Upgrade::Targets, Upgrade::Targets,
        Upgrade::Range, Upgrade::Range, Upgrade::Movement, Upgrade::Movement, Upgrade::Range})
    {
        const auto pending = growth.Pending();
        const auto rank = growth.Rank(choice);
        const auto count = growth.TargetCount(true);
        const auto range = growth.AttackRange(160, 0.8f, true);
        const auto multiplier = growth.Multiplier(choice, true);
        require(growth.Pending() == pending && growth.Rank(choice) == rank, "Preview does not commit growth");
        require(growth.Select(choice), "Expected upgrade remains available");
        if (choice == Upgrade::Targets) require(count == growth.TargetCount(), "Preview matches target count");
        else require(multiplier == growth.Multiplier(choice), "Preview matches selected multiplier");
        if (choice == Upgrade::Range)
            require(range == growth.AttackRange(160, 0.8f) && range == 160 * (1 + 0.20f * (rank + 1)) * 0.8f,
                "Range preview uses combat multiplication order");
    }
    require(growth.TargetCount() == 3 && growth.Rank(Upgrade::Range) == 3 &&
        !growth.Select(Upgrade::Targets) && !growth.Select(Upgrade::Range), "Capped candidates stay excluded");

    auto& dt = const_cast<float&>(gameSystem::FrameRate::GetDeltaTime());
    const auto savedDt = dt;
    object::ObjectManager objects;
    auto world = ReadStageConfig();
    auto* player = new object::Player(world, combat::PlayerAttackConfig{200, 10, 0.5f});
    objects.AddObject(player);
    const auto config = combat::EnemyConfig::FromJson(
        gameSystem::AppCtx::FileSystem().jsonIO.Load("ProjectName/resources/data/EnemyConfig.json"));
    std::vector<object::Enemy*> enemies;
    for (float distance : {100.f, 220.f, 256.f, 257.f})
    {
        auto* enemy = new object::Enemy(world.PlayerCenter + math::Vector2f{distance, 0}, config);
        objects.AddObject(enemy);
        enemies.push_back(enemy);
    }
    objects.InitBeforeUpdate();
    player->GetReferenceObject([&](uint32_t tag) { return objects.GetObjForTag(tag); });
    // 敵を移動させずPlayerだけを進め、初撃直後に間隔を短縮する。
    dt = 0;
    player->Update();
    player->ApplyProgression(growth, 1, 0.8f);
    player->ApplyProgression(growth, 1, 0.8f);
    dt = 0.43f;
    player->Update();
    require(enemies[0]->Health() == 20 && enemies[1]->Health() == 30, "No early shot after interval change");
    dt = 0.005f;
    player->Update();
    require(enemies[0]->Health() == 10 && enemies[1]->Health() == 20 && enemies[2]->Health() == 20 &&
        enemies[3]->Health() == 30, "Shortened cooldown hits three distinct targets through the inclusive boundary");
    // 経路補正を外して四体すべてを射程に入れても、同じ敵を重ねて攻撃しない。
    player->ApplyProgression(growth);
    dt = player->AttackInterval();
    player->Update();
    require(enemies[1]->Health() == 10 && enemies[2]->Health() == 10 && enemies[3]->Health() == 30 &&
        player->TakeKillPositions().size() == 1, "Four in range still yield only three distinct hits");
    dt = savedDt;
}

/// <summary>成長の保留・候補・能力反映と、入れ子の描画／Pop寿命を確認する。</summary>
void VerifyProgression()
{
    using progression::Upgrade;
    progression::ProgressionState state(progression::Config{});
    state.AddExperience(2);
    require(state.Level() == 1 && state.Pending() == 0, "XP below threshold");
    state.AddExperience(18);
    require(state.Level() == 5 && state.Pending() == 4 && state.Xp() == 2, "Multiple levels retain pending choices");
    for (int i = 0; i < 4; ++i)
    {
        const auto choices = state.Choices();
        require(choices[0] != choices[1] && choices[1] != choices[2] && choices[0] != choices[2], "Unique reproducible choices");
        require(state.Select(choices[0]), "Select available upgrade");
    }
    require(!state.Select(Upgrade::Damage) && state.Pending() == 0, "No duplicate selection without pending level");
    require(state.NextRequired() == 7, "Linear curve continues beyond old level cap");
    // 既存の序盤回帰は維持し、上限・整数範囲は独立した成長状態で確認する。
    progression::ProgressionState capped(progression::Config{});
    capped.AddExperience(5046);
    require(capped.Level() == 98 && capped.Xp() == 99 && capped.NextRequired() == 100,
        "Level 99 boundary uses configured curve");
    capped.AddExperience(1);
    require(capped.Level() == 99 && capped.Pending() == 98 && capped.NextRequired() == 0 && capped.TotalXp() == 5047,
        "Level 99 has exactly 98 pending selections");
    for (int i = 0; i < 98; ++i)
    {
        const auto choices = capped.Choices();
        require(choices[0] != choices[1] && choices[1] != choices[2] && choices[0] != choices[2],
            "Every high-level selection has three distinct candidates");
        // 常に攻撃力を優先しても、除外された回では別候補を選び、候補枯渇を起こさない。
        auto selected = choices[0];
        for (auto choice : choices) if (choice == Upgrade::Damage) selected = choice;
        require(capped.Select(selected), "All 98 level selections are consumable");
    }
    require(capped.Pending() == 0 && !capped.Select(Upgrade::Damage), "All pending choices finish");
    capped.AddExperience(12);
    require(capped.Level() == 99 && capped.Pending() == 0 && capped.Xp() == 12 && capped.TotalXp() == 5059,
        "Post-cap XP stays in counters without new levels");
    const auto maximumXp = (std::numeric_limits<uint64_t>::max)();
    capped.AddExperience(maximumXp);
    capped.AddExperience(1);
    require(capped.Xp() == maximumXp && capped.TotalXp() == maximumXp && capped.Pending() == 0,
        "XP counters saturate instead of overflowing");
    progression::ProgressionState burst(progression::Config{});
    burst.AddExperience(maximumXp);
    require(burst.Level() == 99 && burst.Pending() == 98 && burst.Xp() == maximumXp - 5047,
        "Huge single pickup is bounded to 98 levels");

    auto curve = json{{"requiredXp", {3,4,5,6}}};
    require(progression::Config::FromJson(curve).xpIncreasePerLevel == 1, "Old curve JSON remains readable");
    curve["xpIncreasePerLevel"] = 2;
    progression::ProgressionState custom(progression::Config::FromJson(curve));
    custom.AddExperience(18);
    require(custom.NextRequired() == 8, "Curve increase comes from JSON");
    for (const auto& invalid : {json(-1), json(0.5), json("fast"), json(1000001)})
    {
        curve["xpIncreasePerLevel"] = invalid;
        bool rejected = false;
        try { (void)progression::Config::FromJson(curve); }
        catch (const std::exception&) { rejected = true; }
        require(rejected, "Invalid curve increment rejected without coercion");
    }
    ActivateTestContext();
    VerifyGrowthConfig();
    VerifyAbilityPreview();
    object::ObjectManager objects;
    auto world = ReadStageConfig();
    object::Player* player = new object::Player(world, combat::PlayerAttackConfig{160, 10, 0.5f});
    objects.AddObject(player);
    objects.InitBeforeUpdate();
    const float baseDamage = player->AttackDamage();
    const float baseInterval = player->AttackInterval();
    player->ApplyProgression(state);
    require(std::abs(player->AttackDamage() - baseDamage * 1.2f) < 0.001f, "Growth damage");
    require(std::abs(player->AttackInterval() - baseInterval / 1.15f) < 0.001f, "Growth attack speed");
    require(std::abs(player->MoveSpeed().x - world.PlayerSpeed * 1.1f) < 0.001f, "Existing movement speed updated");
    player->BoostAttack();
    player->ApplyProgression(state);
    require(std::abs(player->AttackDamage() - baseDamage * 1.2f * 1.5f) < 0.001f, "Growth then temporary boost without compounding");
    // 区間倍率は成長の再計算で累積せず、既存の10秒バフとは別に存続する。
    player->ApplyProgression(state, 1.25f);
    player->ApplyProgression(state, 1.25f);
    require(std::abs(player->AttackDamage() - baseDamage * 1.2f * 1.25f * 1.5f) < 0.001f,
        "Base times growth times route times item, without compounding");
    player->ApplyProgression(state, 1);
    require(std::abs(player->AttackDamage() - baseDamage * 1.2f * 1.5f) < 0.001f,
        "Leaving danger removes route multiplier without removing growth or item");
    object::ExperienceDrops drops;
    drops.SetMagnetRadius(state.MagnetRadius(object::ExperienceDrops::MagnetRadius));
    drops.Add({190, 0});
    drops.Update(1, {});
    require(drops.TakeExperience() == 1 && drops.TakeExperience() == 0 && drops.Total() == 1, "Magnet growth and one-time XP transfer");
    progression::ProgressionState fresh(progression::Config{});
    require(fresh.Level() == 1 && fresh.Xp() == 0 && fresh.Multiplier(Upgrade::Damage) == 1, "New trial resets growth");

    /// <summary>描画順だけを記録する、GPU不要の試験用シーン。</summary>
    struct Layer : scene::SceneBase
    {
        int id;
        bool overlay;
        std::vector<int>& order;
        /// <summary>描画記録先と重ね合わせポリシーを保持する。</summary>
        /// <param name="value">記録するID。</param>
        /// <param name="transparent">下位描画を必要とする場合true。</param>
        /// <param name="draws">この試験中だけ存続する記録先。</param>
        Layer(int value, bool transparent, std::vector<int>& draws) : id(value), overlay(transparent), order(draws) {}
        /// <summary>試験用の追加初期化は不要。</summary>
        void Init() override {}
        /// <summary>試験用シーンは遷移しない。</summary>
        /// <returns>継続コマンド。</returns>
        scene::SceneCmd Update() override { return {}; }
        /// <summary>構築時の描画方針を返す。</summary>
        /// <returns>背景を描く場合true。</returns>
        bool DrawsBelow() const override { return overlay; }
        /// <summary>描画順を記録する。</summary>
        void Draw() override { order.push_back(id); }
    };
    std::vector<int> order;
    std::stack<std::shared_ptr<scene::SceneBase>> stack;
    stack.push(std::make_shared<Layer>(0, false, order));
    std::weak_ptr<scene::SceneBase> background = stack.top();
    for (int repeat = 0; repeat < 3; ++repeat)
    {
        stack.push(std::make_shared<Layer>(1, true, order));
        stack.push(std::make_shared<Layer>(2, true, order));
        order.clear();
        scene::DrawSceneLayers(stack);
        require(order == std::vector<int>({0,1,2}), "Nested overlays draw back to front");
        scene::PopOverlay(stack);
        scene::PopOverlay(stack);
        scene::PopOverlay(stack);
        require(stack.size() == 1 && !background.expired(), "Pop preserves root ownership");
        require(gameSystem::FrameRate::GetDeltaTime() == 0, "Pop resets simulation time");
    }
    stack.push(std::make_shared<Layer>(3, false, order));
    order.clear();
    scene::DrawSceneLayers(stack);
    require(order == std::vector<int>({3}), "Opaque scene hides lower layers");
    std::cout << "PASS: progression, ability updates, XP transfer and overlay layers/lifetime\n";
}

/// <summary>Start/Continue/Retryの実LoadingSceneを完了まで進める。</summary>
/// <param name="command">LoadingSceneへの置換要求。</param>
/// <returns>まだInitしていない新しいPlay。</returns>
std::shared_ptr<scene::Play> LoadExpeditionPlay(scene::SceneCmd command)
{
    auto loading = std::get<scene::CmdReplace>(command).build();
    command = std::monostate{};
    scene::SceneCmd ready;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    auto& dt = const_cast<float&>(gameSystem::FrameRate::GetDeltaTime());
    while (std::holds_alternative<std::monostate>(ready) && std::chrono::steady_clock::now() < deadline)
    {
        dt = 1.0f / 60;
        ready = loading->Update();
        std::this_thread::yield();
    }
    require(std::holds_alternative<scene::CmdReplace>(ready), "Expedition loading completes");
    auto play = std::dynamic_pointer_cast<scene::Play>(std::get<scene::CmdReplace>(ready).build());
    require(play != nullptr, "Expedition loading creates Play");
    return play;
}

/// <summary>両依頼の遠征値・実シーン遷移・区間別敗北とRetryを既存の読込経路で確認する。</summary>
/// <summary>固定DAGと進入報酬の境界を確認する。経路探索や別テスト基盤は導入しない。</summary>
void VerifyExpeditionMap()
{
    ActivateTestContext();
    using namespace expedition;
    using enum NodeKind;
    const auto& map = DefaultMap();
    // E5-02の全経路を、選択肢の表示順・合流先・終端まで照合する。
    const std::array<std::vector<std::string>, 5> layers{{
        {"departure"}, {"safe", "danger", "old2", "fog2"},
        {"safe3", "danger3", "old3", "fog3"}, {"safe4", "danger4", "old4", "fog4"},
        {"safe5", "danger5", "fog5"}
    }};
    require(map.Start() == "departure" && map.SectionCount() == 5, "Fixed five-section branching map");
    for (size_t layer = 0; layer < layers.size(); ++layer)
    for (const auto& id : layers[layer])
    {
        const auto& node = map.Find(id);
        require(node.layer == static_cast<int>(layer), "Route belongs to expected section");
        if (layer + 1 == layers.size())
            require(node.next.empty(), "Final routes end the expedition");
        else
            require(node.next == layers[layer + 1], "Every route leads to the ordered next section");
    }
    // 不明IDと空マップはatの標準例外で拒否し、独自の空確認を追加しない。
    for (bool emptyMap : {false, true})
    {
        bool rejected = false;
        try
        {
            if (emptyMap) ExpeditionMap empty({}, "missing");
            else (void)map.Find("missing");
        }
        catch (const std::out_of_range&) { rejected = true; }
        require(rejected, "Map lookup uses standard bounds exception");
    }
    // ID順と配列順は独立。複数の親が同じ次ノードへ合流しても有効。
    const ExpeditionMap merge({
        {"end", Battle, 2, {}, "End", Terrain::PilgrimRoad, {}},
        {"root", Battle, 0, {"left", "right"}, "Root", Terrain::PilgrimRoad, {}},
        {"left", Battle, 1, {"end"}, "Left", Terrain::PilgrimRoad, {}},
        {"right", Battle, 1, {"end"}, "Right", Terrain::PilgrimRoad, {}}
    }, "root");
    require(merge.SectionCount() == 3 && merge.Find("left").next[0] == "end", "DAG supports merge and unordered IDs");
    for (int invalid = 0; invalid < 5; ++invalid)
    {
        std::vector<MapNode> nodes{
            {"root", Battle, 0, {"end"}, "Root", Terrain::PilgrimRoad, {}},
            {"end", Battle, 1, {}, "End", Terrain::PilgrimRoad, {}}
        };
        if (invalid == 0) nodes[0].next = {"missing"};
        if (invalid == 1) nodes[1].next = {"root"};
        if (invalid == 2) nodes[0].next.clear();
        if (invalid == 3) nodes[1].id = "root";
        if (invalid == 4) nodes[0].next = {"end", "end"};
        bool rejected = false;
        try { ExpeditionMap bad(nodes, "root"); }
        catch (const std::exception&) { rejected = true; }
        require(rejected, "Invalid graph rejected at construction");
    }
    auto& files = gameSystem::AppCtx::FileSystem();
    const auto source = files.jsonIO.Load(files.GetDataDir() / "EnemySpawnConfig");
    for (const auto route : {"safe", "danger"})
    {
        ExpeditionState state(quest::QuestConfig::FromJson(files.jsonIO.Load("ProjectName/resources/data/Quests/Pilgrim.json")), progression::Config{}, ReadCaravanSettings());
        state.health = state.maxHealth - 5;
        const float originalHp = state.health;
        bool rejected = false;
        try { state.Advance("missing"); } catch (const std::logic_error&) { rejected = true; }
        require(rejected && state.health == originalHp && state.Section() == 1, "Rejected route leaves state intact");
        state.Advance(route);
        const auto& effect = state.CurrentNode().route;
        require(state.health == (std::min)(state.maxHealth, originalHp + effect.entryHeal), "Entry heal clamps to max HP");
        const auto config = state.BuildSpawnConfig(source);
        // 第2区間の序盤・中盤はE5-04の区間表、終盤は経路固有の上限を使う。
        const int finalLimit = std::string(route) == "safe" ? 10 : 12;
        require(effect.enemyLimit == finalLimit && config.limit == finalLimit && config.offscreen &&
            config.LimitAt(0) == 7 && config.LimitAt(20) == 9 && config.LimitAt(45) == finalLimit,
            "Section two uses wave caps before the route cap");
        const float entered = state.health;
        rejected = false;
        try { state.Advance(route); } catch (const std::logic_error&) { rejected = true; }
        require(rejected && state.health == entered, "Re-entering the same node cannot grant reward twice");

        // classic比較の個体値と上限をルートで上書きしない。
        state.quest.spawnMode = "classic";
        state.quest.spawnLimit.reset();
        auto c1 = source;
        c1["mode"] = "classic"; c1["limit"] = 8; c1["balanceSet"] = "candidate";
        c1["candidate"] = {{"health",20}, {"stagedIntervals",false}, {"stagedCount",true},
            {"randomDirections",true}, {"seed",1901}};
        const auto baseline = state.BuildSpawnConfig(c1);
        require(!baseline.offscreen && baseline.limit == 8 && baseline.healthOverride == 20 &&
            baseline.stagedCount && baseline.IntervalAt(45) == 4, "C1 spawn configuration retained");
    }
    std::cout << "PASS: expedition DAG, route rewards/caps, invalid transitions and C1 compatibility\n";
}
/// <summary>移行元 ea1a438 の購入定数・魔導防御・迎撃倍率と、別ファイルの変更反映を検査する。</summary>
void VerifyCaravanSettings()
{
    using expedition::CaravanUpgradeConfig;
    using expedition::Purchase;
    auto& io = gameSystem::AppCtx::FileSystem().jsonIO;
    const auto source = io.Load("ProjectName/resources/data/CaravanUpgradeConfig.json");
    const auto config = ReadCaravanSettings();
    require(config.shieldCost == 1 && config.shieldHits == 2 && config.armorCost == 2 &&
        config.armorBonus == 20 && config.armorLimit == 2 && config.magicCost == 2 && config.magicLimit == 2 &&
        config.magic.startHits == 1 && config.magic.capacity == 1 && config.magic.seconds == 20 &&
        config.interceptorCost == 2 && config.damageScale == 0.5f && config.rangeScale == 0.6f &&
        config.intervalScale == 1.5f && config.driveCost == 2 && config.drivePercent == 15,
        "All 16 shipped caravan settings match ea1a438");
    const combat::PlayerAttackConfig initial{160, 10, 0.5f};
    const auto normal = config.Interception(initial);
    require(normal.Range == 96 && normal.Damage == 5 && normal.Interval == 0.75f, "Original interception");

    const auto reject = [](const json& data) {
        bool failed = false;
        try { (void)CaravanUpgradeConfig::FromJson(data); }
        catch (const std::exception&) { failed = true; }
        require(failed, "Invalid caravan setting rejected before departure");
    };
    auto invalid = source;
    invalid["unknown"] = true;
    reject(invalid);
    for (const auto& group : source.items())
    {
        invalid = source;
        invalid.erase(group.key());
        reject(invalid);
        for (const auto& item : group.value().items())
        {
            invalid = source;
            invalid[group.key()].erase(item.key());
            reject(invalid);
            for (const auto& bad : {json(nullptr), json(true), json("1"), json(0), json(-1),
                json((std::numeric_limits<double>::infinity)()), json((std::numeric_limits<double>::quiet_NaN)())})
            {
                invalid[group.key()][item.key()] = bad;
                reject(invalid);
            }
        }
    }
    for (const auto& patch : {json{{"magic", {{"startHits", 2}}}}, json{{"magic", {{"maxLevel", 3}}}},
        json{{"shield", {{"cost", 1.5}}}}, json{{"armor", {{"maxLevel", 3}}}},
        json{{"drive", {{"bonusPercent", 101}}}}, json{{"magic", {{"seconds", 61}}}},
        json{{"interceptor", {{"intervalScale", 0.01}}}}, json{{"interceptor", {{"maxLevel", 2}}}}})
    {
        invalid = source;
        invalid.merge_patch(patch);
        reject(invalid);
    }

    // 検証専用コピーの全項目を変更して読み直す。配布ファイルと実行用設定は上書きしない。
    auto edited = source;
    edited["shield"] = {{"cost", 2}, {"hits", 3}};
    edited["armor"] = {{"cost", 3}, {"bonusHp", 10}, {"maxLevel", 1}};
    edited["magic"] = {{"cost", 1}, {"maxLevel", 1}, {"startHits", 2}, {"capacity", 3}, {"seconds", 5}};
    edited["interceptor"] = {{"cost", 1}, {"rangeScale", 0.75}, {"damageScale", 0.8}, {"intervalScale", 2}};
    edited["drive"] = {{"cost", 1}, {"bonusPercent", 25}};
    const auto path = std::filesystem::absolute(".verification/caravan-edited.json");
    io.Write(path, edited);
    const auto changed = CaravanUpgradeConfig::FromJson(io.Load(path));
    expedition::ExpeditionState state(quest::FindQuest("cargo"), {}, changed);
    state.materials = 7;
    const auto before = state.Quote(Purchase::Armor);
    require(before.cost == 3 && before.balance == 4 && !before.unavailable && state.materials == 7,
        "Preview uses edited cost without charging");
    state.Advance("danger", Purchase::Armor);
    require(state.maxHealth == 90 && state.health == 80 && state.materials == before.balance &&
        state.Quote(Purchase::Armor).unavailable, "Edited armor cost, effect and cap");
    state.Advance("danger3", Purchase::Drive);
    state.Advance("danger4", Purchase::Magic);
    require(state.Quote(Purchase::Magic).unavailable && state.Quote(Purchase::Drive).unavailable &&
        state.Quote(Purchase::Interceptor).cost == 1, "Edited limits and costs");
    state.Advance("danger5", Purchase::Shield);
    const auto start = state.TakeCaravanStart();
    require(start.shields == 3 && start.carry.materials == 0 && start.driveMultiplier == 1.25f &&
        start.magic.seconds == 5 && start.magic.capacity == 3, "Edited departure data survives sections");
    expedition::MagicShield low(start.magicLevel, start.magic);
    require(low.Block() && low.Block() && !low.Waiting(), "Lowering cap never unlocks recharge at level one");
    low.Update(10);
    require(!low.Block(), "No early recharge unlock");
    // 最終区間で魔導2回・購入3回・探索帰還2回を使い切る。再接触で帰還報酬を重複させない。
    auto world = ReadStageConfig();
    world.PlayerCenter = world.BaseCenter;
    object::ObjectManager objects;
    auto* base = new object::MovingBase(world, start);
    objects.AddObject(new object::Player(world, initial));
    objects.AddObject(base);
    objects.InitBeforeUpdate();
    base->CheckPickup({2368, world.useExplorationDistance520 ? 2568.f : 2448.f}, {32, 32});
    auto& dt = const_cast<float&>(gameSystem::FrameRate::GetDeltaTime());
    const auto saved = dt;
    dt = 0;
    objects.Update();
    objects.Update();
    dt = saved;
    require(base->Speed() == 100, "Drive setting changes actual vehicle speed");
    for (int i = 0; i < 7; ++i)
        require(base->TakeDamage(10) && base->Health() == 80, "Purchased and return shields stay independent");
    require(base->TakeDamage(10) && base->Health() == 70, "Return reward is exactly two blocks");
    // 同じ設定の購入上限だけを戻すと、Lv.2で設定した待機時間・保持上限が有効になる。
    edited["magic"]["maxLevel"] = 2;
    const auto rechargeable = CaravanUpgradeConfig::FromJson(edited);
    expedition::MagicShield high(2, rechargeable.magic);
    require(high.Block() && high.Block() && high.Waiting(), "Recharge unlocked only after both hits");
    high.Update(4);
    require(!high.Hits() && high.Remaining() == 1, "Edited recharge waits five seconds");
    high.Update(1);
    require(high.Hits() == 3 && !high.Waiting(), "Edited capacity applied on recharge");

    expedition::ExpeditionState armed(quest::FindQuest("pilgrim"), {}, changed);
    armed.materials = 4;
    armed.Advance("danger", Purchase::Interceptor);
    require(armed.interceptor && armed.materials == 3 && armed.Quote(Purchase::Interceptor).unavailable,
        "Interceptor uses its quoted cost and stays single-level");
    armed.growth.AddExperience(200);
    for (int i = 0; i < 6; ++i)
        require(armed.growth.Select(armed.growth.Choices().front()), "Apply all player upgrades");
    object::ObjectManager fighters;
    auto* player = new object::Player(world, initial);
    fighters.AddObject(player);
    fighters.InitBeforeUpdate();
    player->ApplyProgression(armed.growth, armed.CurrentNode().route.damageMultiplier, 0.8f);
    player->BoostAttack();
    require(player->AttackDamage() == 22.5f, "Growth, danger and boost active on player");
    const auto shot = armed.Upgrades().Interception(initial);
    require(shot.Range == 120 && shot.Damage == 8 && shot.Interval == 1, "Edited interception");
    std::cout << "PASS: caravan JSON, 16 original and edited values, invalid definitions and purchase limits\n";
}

/// <summary>実車体の防御順、再付与の経過・リセットと区間ごとの初期化を検査する。</summary>
void VerifyCaravanDefense()
{
    auto& dt = const_cast<float&>(gameSystem::FrameRate::GetDeltaTime());
    const auto saved = dt;
    const auto config = ReadCaravanSettings();
    expedition::ExpeditionState state(quest::FindQuest("cargo"), {}, config);
    state.materials = 7;
    state.Advance("danger", expedition::Purchase::Magic);
    state.Advance("danger3", expedition::Purchase::Magic);
    state.Advance("danger4", expedition::Purchase::Drive);
    state.Advance("danger5", expedition::Purchase::Shield);
    object::ObjectManager objects;
    auto* base = new object::MovingBase(ReadStageConfig(), state.TakeCaravanStart());
    objects.AddObject(base);
    objects.InitBeforeUpdate();
    require(base->Speed() == 92 && base->TakeDamage(10), "Drive speed and first magic block");
    dt = 10;
    base->Update();
    require(base->TakeDamage(10), "First temporary block");
    base->Update();
    require(base->TakeDamage(10) && base->TakeDamage(10) && base->Health() == 80,
        "Temporary block preserves magic timer and magic is consumed before temporary");
    dt = 19;
    base->Update();
    require(base->TakeDamage(10) && base->Health() == 70, "Hull hit before recharge");
    dt = 1;
    base->Update();
    require(base->TakeDamage(10) && base->Health() == 60, "Hull hit resets elapsed recharge time");
    dt = 20;
    base->Update();
    require(base->TakeDamage(10) && base->Health() == 60, "Recharge exactly at 20 seconds");
    auto* fresh = new object::MovingBase(ReadStageConfig(), state.TakeCaravanStart());
    objects.AddObject(fresh);
    objects.InitBeforeUpdate();
    require(fresh->TakeDamage(10) && fresh->Health() == 80 && fresh->TakeDamage(10) && fresh->Health() == 70,
        "New section initializes magic and does not consume reservation twice");
    dt = saved;
    std::cout << "PASS: caravan magic priority, temporary defense, hull timer reset, drive and restart\n";
}

/// <summary>中継の見積もり、出発決済、区間に閉じる防御・運搬と持ち越し値を確認する。</summary>
void VerifyCaravanBoundary()
{
    using expedition::Purchase;
    expedition::ExpeditionState state(quest::FindQuest("pilgrim"), progression::Config{}, ReadCaravanSettings());
    state.materials = 5;
    const auto armor = state.Quote(Purchase::Armor);
    const auto shield = state.Quote(Purchase::Shield);
    require(armor.cost == 2 && armor.balance == 3 && !armor.unavailable &&
        shield.cost == 1 && shield.balance == 4 && !shield.unavailable &&
        state.Quote(Purchase::Save).balance == 5 && state.materials == 5, "Preview never spends materials");

    // 進入回復なしの経路で装甲だけを確認し、次の森では新しい上限で回復を止める。
    state.Advance("danger", Purchase::Armor);
    require(state.health == 120 && state.maxHealth == 140 && state.materials == armor.balance,
        "Armor raises only the cap and charges the preview price");
    state.health = 139;
    state.Advance("fog3", Purchase::Armor);
    require(state.health == 160 && state.maxHealth == 160 && state.armorLevel == 2 &&
        state.materials == 1 && state.Quote(Purchase::Armor).unavailable &&
        state.Quote(Purchase::Drive).unavailable, "Heal uses upgraded cap and unaffordable purchases are disabled");
    for (auto choice : {Purchase::Armor, Purchase::Drive})
    {
        // 上限は十分な残高でも購入できず、素材不足は上限未達でも購入できない。
        const int balance = choice == Purchase::Armor ? 2 : 1;
        state.materials = balance;
        require(state.Quote(choice).unavailable != nullptr, "Quote rejects capped or unaffordable purchase");
        bool rejected = false;
        try { state.Advance("danger4", choice); }
        catch (const std::logic_error&) { rejected = true; }
        require(rejected && state.Section() == 3 && state.materials == balance, "Rejected purchase leaves departure intact");
    }

    expedition::ExpeditionState next(quest::FindQuest("cargo"), progression::Config{}, ReadCaravanSettings());
    next.materials = 4;
    next.Advance("old2", Purchase::Shield);
    const auto start = next.TakeCaravanStart();
    require(start.shields == 2 && !next.TakeCaravanStart().shields && start.bonus.materials == 1,
        "Only the first start receives the reserved shield");
    const auto world = ReadStageConfig();
    object::ObjectManager objects;
    auto* base = new object::MovingBase(world, start);
    objects.AddObject(base);
    objects.InitBeforeUpdate();
    const auto& site = world.earlySites[0];
    base->CheckPickup({site.x, site.y}, {world.PlayerSize, world.PlayerSize});
    require(base->Cargo() == site.materials + 1 && base->TakeDamage(10) && base->Health() == 80,
        "Route bonus stays in cargo and reserved defense blocks damage");
    const auto carry = base->CarryOver();
    require(carry.health == 80 && carry.maxHealth == 80 && carry.materials == 3, "Cargo is excluded from carry");
    next.Advance("danger3");
    const auto saved = next.TakeCaravanStart();
    require(!saved.shields && !saved.bonus.materials && saved.carry.materials == 3,
        "Saving preserves materials without previous shields or route bonus");

    // 実際のPlayで防御予約を消費し、残高と遠征強化が次区間へ渡ることを確認する。
    expedition::ExpeditionState journey(quest::FindQuest("cargo"), progression::Config{}, ReadCaravanSettings());
    journey.materials = 7;
    journey.Advance("danger", Purchase::Armor);
    journey.Advance("danger3", Purchase::Drive);
    journey.Advance("danger4", Purchase::Shield);
    auto play = std::make_shared<scene::Play>(journey);
    play->Init();
    auto snapshot = play->Snapshot();
    require(snapshot.materials == 2 && snapshot.health == 80 && snapshot.maxHealth == 100 &&
        snapshot.armorLevel == 1 && snapshot.driveLevel == 1 && snapshot.startingShields == 0,
        "Play keeps paid upgrades and clears the shield reservation");
    snapshot.Advance("danger5");
    const auto last = snapshot.TakeCaravanStart();
    require(last.finalSection && last.section == 5 && last.shields == 0 && last.carry.materials == 2 &&
        last.carry.maxHealth == 100 && last.driveMultiplier == 1.15f, "Final section inherits only expedition upgrades");
}

/// <summary>5区間を通じて引き継ぎ、結果、再試行を確認する。</summary>
void VerifyExpedition()
{
    ActivateTestContext();
    PrepareCampaignFixture();
    auto& files = gameSystem::AppCtx::FileSystem();
    // C1回帰で変更した実行用コピーを配布依頼へ戻す。利用者の攻略記録は使わない。
    std::filesystem::copy("ProjectName/resources/data/Quests", files.GetDataDir() / "Quests",
        std::filesystem::copy_options::overwrite_existing | std::filesystem::copy_options::recursive);
    auto& dt = const_cast<float&>(gameSystem::FrameRate::GetDeltaTime());
    const auto stagePath = files.GetDataDir() / "Phase1Config.json";
    const auto original = files.jsonIO.Load(stagePath);
    auto headless = original;
    headless["alphaCombat"] = false; // 実画面の300秒試遊ではなく、描画なしの遷移回帰。
    files.jsonIO.Write(stagePath, headless);
    const auto bossPath = files.GetDataDir() / "BossConfig.json";
    const auto bossSource = files.jsonIO.Load("ProjectName/resources/data/BossConfig.json");
    auto quickBoss = bossSource;
    quickBoss["health"] = 10; // 通し回帰ではバランスを測らず、自動攻撃から最終結果への経路を検証。
    files.jsonIO.Write(bossPath, quickBoss);
    headless["playerCenterX"] = headless.at("trialEndX");
    headless["playerCenterY"] = headless.at("baseCenterY").get<float>() + 64;
    files.jsonIO.Write(stagePath, headless);
    VerifyCaravanSettings();
    VerifyCaravanDefense();
    VerifyCaravanBoundary();
    const std::array<int,4> routePattern{0,1,1,0}; // 両方向の切替と同じルートの連続を通す。
    for (int pattern : {0,1}) for (const auto id : {"pilgrim", "cargo"})
    {
        auto& campaign = gameSystem::AppCtx::Campaign();
        require(campaign.StartNew(), "Fresh campaign for five-section expedition");
        if (std::string(id) == "cargo") campaign.RecordClear("pilgrim");
        expedition::ExpeditionState initial(quest::FindQuest(id), progression::Config{}, ReadCaravanSettings());
        initial.health -= 30;
        initial.growth.AddExperience(28); // 旧Lv5上限を越える状態で区間継承を確認する。
        while (initial.growth.Pending() > 0)
            require(initial.growth.Select(initial.growth.Choices()[0]), "Fixture selects pending upgrades");
        require(initial.growth.Level() == 6, "Expedition carries growth beyond old cap");

        auto play = std::make_shared<scene::Play>(initial);
        play->Init();
        float expectedHp = initial.health;
        std::shared_ptr<scene::Result> result;
        for (int section = 1; section <= 5; ++section)
        {
            const auto snapshot = play->Snapshot();
            require(snapshot.Section() == section && snapshot.health == expectedHp &&
                snapshot.maxHealth == initial.maxHealth && snapshot.growth.Level() == initial.growth.Level() &&
                snapshot.growth.Xp() == initial.growth.Xp() && snapshot.growth.TotalXp() == 28 &&
                snapshot.growth.Multiplier(progression::Upgrade::Damage) == initial.growth.Multiplier(progression::Upgrade::Damage),
                "Each section preserves HP, level, XP and upgrades");
            dt = 1.0f / 60;
            require(std::holds_alternative<std::monostate>(play->Update()), "New section starts with fresh simulation");
            // 終端だけ早送りする。敵の生成・接触の実動作は下の敗北と既存Spawner回帰で確認する。
            dt = 60.1f;
            auto command = play->Update();
            if (section == 5)
            {
                require(std::holds_alternative<std::monostate>(command) && !campaign.Progress().Cleared(id),
                    "Final arrival waits for boss and does not record a clear");
                dt = 1.0f / 60;
                for (int frame = 0; frame < 1200 && std::holds_alternative<std::monostate>(command); ++frame)
                    command = play->Update();
            }
            require(std::holds_alternative<scene::CmdReplace>(command), "Section success changes scene");
            // Resultの生成前に最終成功だけが記録され、再度Updateしても遷移は一度だけ。
            require(campaign.Progress().Cleared(id) == (section == 5), "Clear recorded before result construction");
            require(std::holds_alternative<std::monostate>(play->Update()), "Successful section never transitions twice");
            auto next = std::get<scene::CmdReplace>(command).build();
            command = std::monostate{};
            std::weak_ptr<scene::Play> oldPlay = play;
            play.reset();
            require(oldPlay.expired(), "Section transition releases old objects");
            gameSystem::Camera::Instance().Update();

            if (section == 5)
            {
                result = std::dynamic_pointer_cast<scene::Result>(next);
                require(result && result->ResultValue().outcome == scene::StageEnd::Success &&
                    result->State().Section() == 5, "Only fifth success completes expedition");
                require(campaign.Progress().Cleared(id) && !campaign.Dirty(), "Fifth success records and saves clear");
                break;
            }
            auto relay = std::dynamic_pointer_cast<scene::Relay>(next);
            require(relay && relay->State().Section() == section && !campaign.Progress().Cleared(id),
                "Intermediate success goes to Relay without campaign clear");
            dt = 1.0f / 60;
            for (int frame = 0; frame < 120; ++frame)
                require(std::holds_alternative<std::monostate>(relay->Update()), "Relay waits without combat");
            require(std::holds_alternative<std::monostate>(relay->Continue()), "Relay requires selection");
            require(!relay->SelectRoute("missing") && !relay->SelectRoute("departure"), "Invalid edges rejected");
            const int option = (routePattern[section - 1] + pattern) % 2;
            const auto target = relay->State().CurrentNode().next[option];
            require(relay->SelectRoute(target) && relay->State().health == expectedHp, "Selection alone grants no reward");
            if (option == 0) expectedHp = (std::min)(initial.maxHealth, expectedHp + 20);
            play = LoadExpeditionPlay(relay->Continue());
            require(std::holds_alternative<std::monostate>(relay->Continue()), "Double departure ignored");
            next.reset();
            relay.reset();
            play->Init();
            float expectedMultiplier = 1;
            if (option == 1) expectedMultiplier = 1.25f;
            require(play->Snapshot().CurrentNode().route.damageMultiplier == expectedMultiplier,
                "Route effect replaces previous section instead of accumulating");
        }

        play = LoadExpeditionPlay(result->Retry());
        result.reset();
        play->Init();
        const auto fresh = play->Snapshot();
        require(fresh.CurrentNode().id == "departure" && fresh.CurrentNode().route.damageMultiplier == 1 &&
            fresh.Section() == 1 && fresh.growth.Level() == 1 && fresh.growth.Xp() == 0 &&
            fresh.growth.TotalXp() == 0 && fresh.growth.Pending() == 0 &&
            fresh.health == fresh.quest.initialHealth && fresh.maxHealth == fresh.quest.maxHealth &&
            campaign.Progress().Cleared(id), "Retry resets expedition but preserves saved campaign");
        play.reset();

        // 開始・中間・最終区間で、実際の生成と接触による敗北を通す。
        for (int section : {1,3,5})
        {
            require(campaign.StartNew(), "Reset campaign before defeat case");
            auto vulnerable = initial;
            while (vulnerable.Section() < section)
                vulnerable.Advance(vulnerable.CurrentNode().next[pattern]);
            vulnerable.health = 1;
            if (section == 5) files.jsonIO.Write(bossPath, bossSource); // 実HPのボスで接触敗北まで通す。
            play = std::make_shared<scene::Play>(vulnerable);
            play->Init();
            dt = 1.0f / 60;
            scene::SceneCmd ended;
            if (section == 5)
            {
                dt = 60.1f;
                ended = play->Update();
                require(std::holds_alternative<std::monostate>(ended), "Final defeat fixture enters boss battle first");
                dt = 1.0f / 60;
            }
            for (int frame = 0; frame < 3600 && std::holds_alternative<std::monostate>(ended); ++frame) ended = play->Update();
            require(std::holds_alternative<scene::CmdReplace>(ended), "Selected section reaches defeat");
            auto defeat = std::dynamic_pointer_cast<scene::Result>(std::get<scene::CmdReplace>(ended).build());
            require(defeat && defeat->ResultValue().outcome == scene::StageEnd::Defeat &&
                defeat->State().Section() == section && defeat->State().health == 0 &&
                campaign.Progress().cleared.empty(), "Failure at any section does not unlock quest");
            play.reset();
            if (section == 5) files.jsonIO.Write(bossPath, quickBoss);
        }
        auto pending = initial;
        pending.Advance(pending.CurrentNode().next[pattern]);
        pending.growth.AddExperience(pending.growth.NextRequired());
        play = std::make_shared<scene::Play>(pending);
        play->Init();
        dt = 1.0f / 60;
        auto choice = play->Update();
        require(std::holds_alternative<scene::CmdPush>(choice) && play->Snapshot().growth.Pending() == 1,
            "Pending level choice survives section change and pauses simulation");
        auto overlay = std::dynamic_pointer_cast<scene::LevelUp>(std::get<scene::CmdPush>(choice).build());
        require(overlay && overlay->DrawsBelow(), "Existing overlay retains background Play");
        overlay.reset();
        choice = std::monostate{};
        play.reset();
    }
    files.jsonIO.Write(stagePath, original);
    files.jsonIO.Write(bossPath, bossSource);
    std::cout << "PASS: five-section expedition with final boss, branch transitions, HP/growth carry, defeats and fresh retry\n";
}
/// <summary>実保存・再読込とTitleの確認経路を検証し、利用者のLocalAppDataは使わない。</summary>
void VerifyCampaign()
{
    ActivateTestContext();
    auto& record = gameSystem::AppCtx::Campaign();
    const auto path = std::filesystem::absolute(L".verification/攻略記録/campaign.json");
    std::filesystem::create_directories(path.parent_path());
    std::filesystem::remove(path); // テスト専用の単一ファイルだけ初期化する。
    record = campaign::CampaignSession(path);
    const auto ids = quest::KnownIds();
    record.Load(ids);
    require(record.Status() == campaign::SaveStatus::Missing && !record.Ready(), "Missing save disables Continue");
    {
        auto title = std::make_shared<scene::Title>();
        require(std::holds_alternative<std::monostate>(title->ContinueGame()), "Missing save cannot continue");
        auto next = title->RequestNewGame();
        require(std::holds_alternative<scene::CmdReplace>(next) && !title->Confirming(), "First new game needs no overwrite");
        require(std::dynamic_pointer_cast<scene::LoadingScene>(std::get<scene::CmdReplace>(next).build()) != nullptr,
            "New game starts camp loading (destination checked by UIInputTests)");
    }
    const auto pilgrim = quest::FindQuest("pilgrim"), cargo = quest::FindQuest("cargo");
    require(quest::IsUnlocked(pilgrim, record.Progress()) && !quest::IsUnlocked(cargo, record.Progress()),
        "Only pilgrim unlocked initially");
    bool rejected = false;
    try { auto locked = std::make_shared<scene::Play>("cargo"); } catch (const std::logic_error&) { rejected = true; }
    require(rejected, "Departure boundary rejects locked cargo");
    record.RecordClear("pilgrim");
    require(!record.Dirty() && quest::IsUnlocked(cargo, record.Progress()), "Clear saves and unlocks cargo");
    campaign::CampaignSession restarted(path);
    restarted.Load(ids);
    require(restarted.Ready() && restarted.Progress().Cleared("pilgrim"), "New session restores unlock from disk");

    // 確認を開く/取り消す経路は、ファイルの更新時刻も攻略記録も変えない。
    {
        auto title = std::make_shared<scene::Title>();
        const auto timestamp = std::filesystem::last_write_time(path);
        require(std::holds_alternative<std::monostate>(title->RequestNewGame()) && title->Confirming(), "Existing save asks confirmation");
        title->ConfirmNewGame(false);
        require(record.Progress().Cleared("pilgrim") && std::filesystem::last_write_time(path) == timestamp,
            "Cancel keeps memory and save unchanged");
        require(std::holds_alternative<scene::CmdReplace>(title->ContinueGame()), "Continue accepts valid record");
        title->RequestNewGame();
        require(std::holds_alternative<scene::CmdReplace>(title->ConfirmNewGame(true)), "Confirmed new game proceeds");
        restarted.Load(ids);
        require(record.Progress().cleared.empty() && restarted.Progress().cleared.empty(), "Confirmed reset replaces saved progress");
    }

    // ファイルは存在するが無効な場合、読込や取消で黙って修復・上書きしない。
    for (const auto contents : {"{broken", "{\"version\":99,\"clearedQuests\":[]}",
        "{\"version\":1,\"clearedQuests\":[\"unknown\"]}", "{\"version\":1,\"clearedQuests\":42}"})
    {
        { std::ofstream output(path, std::ios::binary); output << contents; }
        record.Load(ids);
        require(!record.Ready() && record.Status() != campaign::SaveStatus::Missing, "Invalid record differs from absence");
        if (std::string(contents).find("99") != std::string::npos)
            require(record.Status() == campaign::SaveStatus::Unsupported, "Unknown version is distinguished");
        auto title = std::make_shared<scene::Title>();
        const auto timestamp = std::filesystem::last_write_time(path);
        require(std::holds_alternative<std::monostate>(title->ContinueGame()), "Corrupt save cannot continue");
        title->RequestNewGame();
        require(title->Confirming(), "Invalid existing record still requires overwrite consent");
        title->ConfirmNewGame(false);
        std::ifstream input(path, std::ios::binary);
        const std::string retained((std::istreambuf_iterator<char>(input)), {});
        require(retained == contents && std::filesystem::last_write_time(path) == timestamp, "Invalid data preserved on cancel");
    }

    // 書込不能は一時パスを空ディレクトリで塞いで再現する。旧本体は読める状態を保つ。
    require(record.StartNew(), "Explicit reset can replace corrupt data");
    const auto temporary = std::filesystem::path(path.wstring() + L".tmp");
    std::filesystem::create_directory(temporary);
    record.RecordClear("pilgrim");
    require(record.Dirty() && record.Progress().Cleared("pilgrim"), "Write failure retains unsaved achievement");
    restarted.Load(ids);
    require(restarted.Ready() && restarted.Progress().cleared.empty(), "Failed save retains old complete file");
    require(!record.StartNew() && record.Progress().Cleared("pilgrim"), "Failed reset preserves live record");
    record.Load(ids);
    require(record.Progress().Cleared("pilgrim"), "Reload does not roll back unsaved achievement");
    std::filesystem::remove(temporary);
    require(record.Save() && !record.Dirty(), "Save retry commits retained achievement");
    restarted.Load(ids);
    require(restarted.Progress().Cleared("pilgrim"), "Successful retry persists achievement");
    // 中断された一時書込があっても、本体からだけ復元する。
    { std::ofstream output(temporary, std::ios::binary); output << "partial"; }
    restarted.Load(ids);
    require(restarted.Progress().Cleared("pilgrim"), "Interrupted temporary file is not loaded");
    std::filesystem::remove(temporary);
    std::filesystem::remove(path);
    gameSystem::AppCtx::Deactivate();
    std::cout << "PASS: campaign unlock, Unicode save, reload, confirmation/cancel, corruption and write failure\n";
}

/// <summary>取得ヘルパーの欠落・型不正・既定値を確認する。仕様固有の範囲は既存設定回帰で検証する。</summary>
void VerifyJsonValue()
{
    const json data{{"hp", 120}, {"speed", 80.0}, {"name", "pilgrim"}, {"enabled", true}, {"nullValue", nullptr}};
    require(file::jsonValue::Read<int>(data, "hp") == 120 &&
        file::jsonValue::Read<float>(data, "speed") == 80 &&
        file::jsonValue::Read<std::string>(data, "name") == "pilgrim" &&
        file::jsonValue::Read<bool>(data, "enabled"), "JSON helper reads multiple types");
    require(!file::jsonValue::ReadOptional<int>(data, "missing") &&
        file::jsonValue::ReadOr(data, "missing", 42) == 42 &&
        file::jsonValue::ReadOr(data, "hp", 42) == 120, "Defaults only apply to absent keys");
    for (const auto key : {"missing", "name", "nullValue"})
    {
        bool rejected = false;
        try { file::jsonValue::Read<int>(data, key); }
        catch (const std::runtime_error& error) { rejected = std::string(error.what()).find(key) != std::string::npos; }
        require(rejected, "Required missing/invalid values report the field name");
    }
    bool rejected = false;
    try { file::jsonValue::ReadOr(data, "nullValue", 42); }
    catch (const std::runtime_error&) { rejected = true; }
    require(rejected, "Present null must not silently use a default");
    rejected = false;
    try { file::jsonValue::ReadOptional<int>(json::array(), "hp"); }
    catch (const std::runtime_error&) { rejected = true; }
    require(rejected, "Optional reads reject a non-object parent");
    // 値の正常性も取得境界で拒否し、省略時だけ検証を実施しない。
    const json checked = {{"name", ""}, {"interval", 2}, {"valid", "road"}};
    require(file::jsonValue::Read<std::string>(checked, "valid", file::jsonValue::NonEmpty, "not empty") == "road",
        "Validated JSON read");
    require(!file::jsonValue::ReadOptional<std::string>(checked, "absent", file::jsonValue::NonEmpty, "not empty"),
        "Absent optional skips value validation");
    for (const auto key : {"name", "interval"})
    {
        bool rejected = false;
        try
        {
            if (std::string(key) == "name")
                (void)file::jsonValue::Read<std::string>(checked, key, file::jsonValue::NonEmpty, "not empty");
            else
                (void)file::jsonValue::ReadOptional<int>(checked, key, [](int value) { return value >= 3; }, "at least 3");
        }
        catch (const std::runtime_error& error) { rejected = std::string(error.what()).find(key) != std::string::npos; }
        require(rejected, "Value validation identifies rejected field");
    }
    std::cout << "PASS: JSON typed reads, optional/default semantics and field diagnostics\n";
}

/// <summary>配布5区間の巡回を実Spawnerへ渡し、見送り・プール再利用・突進の時間積分を検証する。</summary>
void VerifyQuestEnemyComposition()
{
    ActivateTestContext();
    auto& files = gameSystem::AppCtx::FileSystem();
    const auto data = files.jsonIO.Load("ProjectName/resources/data/EnemyConfig.json");
    const auto enemy = combat::EnemyConfig::FromJson(data);
    const auto spawnData = files.jsonIO.Load("ProjectName/resources/data/EnemySpawnConfig.json");
    auto world = stage::StageConfig::FromJson(files.jsonIO.Load("ProjectName/resources/data/Phase1Config.json"));
    world.TrialEndX = 15000; // 終端への接近時間の見送りと、配分の検証を分離する。
    auto& dt = const_cast<float&>(gameSystem::FrameRate::GetDeltaTime());
    const auto previousDt = dt;
    auto& camera = gameSystem::Camera::Instance();
    const std::vector<std::vector<size_t>> pilgrim{{0,0,0,1,2},{0,1,1,1,2},{0,1,2,2,2},{0,1,0,2},{0,1,2}};
    const std::vector<std::vector<size_t>> cargo{{0,0,0,1,2},{0,1,1,1,2},{0,1,2,2,3},{0,1,2,3},{0,1,2,3,3}};
    const std::array<float,4> health{30,10,40,50};
    for (const auto file : {"Pilgrim", "Cargo"})
    {
        auto questData = files.jsonIO.Load(std::string("ProjectName/resources/data/Quests/") + file + ".json");
        const auto quest = quest::QuestConfig::FromJson(questData);
        const auto& expected = quest.id == "pilgrim" ? pilgrim : cargo;
        require(quest.enemyRosters == expected, "Shipped five-section composition matches Phase B");
        // 項目省略は旧カタログへ戻り、空巡回・区間不足・不明種は入力境界で拒否する。
        auto old = questData;
        old.erase("enemyRosters");
        require(quest::QuestConfig::FromJson(old).enemyRosters.empty(), "Old quest JSON retains default composition");
        for (int invalid = 0; invalid < 3; ++invalid)
        {
            auto bad = questData;
            if (invalid == 0) bad["enemyRosters"][0] = json::array();
            if (invalid == 1) bad["enemyRosters"].erase(bad["enemyRosters"].begin());
            if (invalid == 2) bad["enemyRosters"][0][0] = "unknown";
            bool rejected = false;
            try { quest::QuestConfig::FromJson(bad); }
            catch (const std::exception&) { rejected = true; }
            require(rejected, "Invalid roster rejected before Play");
        }
        for (int fps : {30,60,120})
        {
            expedition::ExpeditionState state(quest, progression::Config{}, ReadCaravanSettings());
            for (int section = 0; section < 5; ++section)
            {
                if (section > 0) state.Advance(state.CurrentNode().next.at(section % 2));
                const auto config = state.BuildSpawnConfig(spawnData);
                require(state.EnemyRoster(true, config) == expected[section], "Current DAG layer selects its roster");
                auto classic = config;
                classic.offscreen = false;
                require(state.EnemyRoster(true, classic).empty() && state.EnemyRoster(false, config).empty(),
                    "C1 and non-alpha bypass new quest composition");
                object::ObjectManager objects;
                auto base = std::make_shared<object::MovingBase>(world, object::CaravanStart{{1000, 1000}});
                objects.AddInitializedObject(base);
                object::EnemySpawner spawner(config, enemy, {world.WorldWidth, world.WorldHeight},
                    &data.at("alphaTypes"), state.EnemyRoster(true, config));
                auto tracking = base->Center();
                camera.SetWorldSize({world.WorldWidth, world.WorldHeight});
                camera.SetTarget(&tracking, true);
                camera.Update();
                size_t registered = 0;
                dt = 1.0f / fps;
                for (int frame = 0; frame < fps * 35; ++frame)
                {
                    objects.Update();
                    tracking = base->Center();
                    camera.Update();
                    spawner.Update(dt, objects, *base, tracking);
                    const auto active = objects.GetObjForTag(object::ENEMY);
                    for (const auto& object : active)
                    {
                        auto instance = std::dynamic_pointer_cast<object::Enemy>(object);
                        require(instance->Health() == health.at(expected[section][registered % expected[section].size()]),
                            "Successful spawn follows quest-section cycle across pool reuse");
                        object::EnemyCatalog catalog(enemy, &data.at("alphaTypes"), {expected[section][registered % expected[section].size()]});
                        require(spawnPosition::Outside(instance->Center(), catalog.Next(), camera.VisibleRect()),
                            "All types spawn with their full drawing bounds outside camera");
                        ++registered;
                        instance->TakeDamage(1000);
                    }
                    objects.RefreshObjects();
                }
                require(registered >= expected[section].size() * 2, "Each section exercises at least two roster cycles");
                require(spawner.OccupiedSlots() == 0, "Destroyed roster enemies release all pool slots");
                camera.ClearTarget(&tracking);
            }
        }
    }

    object::EnemyCatalog catalog(enemy, &data.at("alphaTypes"), {3});
    const auto charger = catalog.Next();
    require(charger.Health == 50 && charger.Speed == 120 && charger.chargeMultiplier == 2,
        "Charger provisional parameters loaded");
    require(!charger.IsCharging(2.99) && charger.IsCharging(3.1) && !charger.IsCharging(3.7),
        "Three seconds pursuit then short acceleration then recovery");
    // 実Enemyを2回構築し、同じ追跡距離から時計初期化と速度反映を確認する。
    for (int fps : {30,60,120}) for (int retry = 0; retry < 2; ++retry)
    {
        object::ObjectManager objects;
        auto base = std::make_shared<object::MovingBase>(world);
        objects.AddInitializedObject(base);
        auto instance = std::make_shared<object::Enemy>(math::Vector2f{4000,2048}, charger);
        objects.AddInitializedObject(instance);
        dt = 1.0f / fps;
        for (int frame = 0; frame < fps * 4; ++frame) objects.Update();
        require(std::abs((4000 - instance->Center().x) - 552) < 0.3f,
            "Actual charger travels 552u in four seconds at 30/60/120fps, including recycled timer");
        objects.RemoveObject(base.get());
        base.reset(); // テスト側の所有参照も解放して、実際の対象破棄を成立させる。
        const auto stopped = instance->Center();
        objects.Update();
        require(instance->Center() == stopped, "Charger stops when caravan is destroyed");
    }
    auto invalid = data.at("alphaTypes");
    invalid["charger"]["chargeWait"] = 0;
    bool rejected = false;
    try { object::EnemyCatalog bad(enemy, &invalid, {3}); }
    catch (const std::exception&) { rejected = true; }
    require(rejected, "Invalid charge timing rejected at construction");
    // 旧3種JSONは従来巡回で読めるため、C1や既存の設定配布を壊さない。
    auto oldTypes = data.at("alphaTypes");
    oldTypes.erase("charger");
    object::EnemyCatalog oldCatalog(enemy, &oldTypes);
    for (auto expected : {30,10,30,40,30})
    {
        require(oldCatalog.Next().Health == expected, "Legacy alpha cycle unchanged");
        oldCatalog.Registered();
    }
    dt = previousDt;
    gameSystem::AppCtx::Deactivate();
    std::cout << "PASS: five-section quest rosters, four-type lifecycle, charger timing and classic compatibility\n";
}
/// <summary>停止対象へのボス出現・追跡・被弾・自動攻撃と終了条件を既存の実オブジェクトで検証する。</summary>
void VerifyFinalBoss()
{
    ActivateTestContext();
    auto& files = gameSystem::AppCtx::FileSystem();
    auto source = files.jsonIO.Load("ProjectName/resources/data/BossConfig.json");
    const auto shipped = combat::EnemyConfig::BossFromJson(source);
    using enemyIdle::Direction;
    require(enemyIdle::BossFacing({-1, 0}, Direction::E) == Direction::W &&
        enemyIdle::BossFacing({1, 0}, Direction::W) == Direction::E &&
        enemyIdle::BossFacing({-0.05f, 1}, Direction::E) == Direction::E &&
        enemyIdle::BossFacing({0, 0}, Direction::W) == Direction::W, "Boss horizontal turn and vertical dead zone");
    // 描画デバイスを使わず、出荷定義を実Animatorに渡す。
    for (const auto& [id, clip] : enemyIdle::bossMoves)
        gameSystem::AppCtx::AssetMgr().Fetch<asset::Animation>()->CreateAnim(
            enemyIdle::MotionDefinition(clip, enemyIdle::bossSize));
    require(shipped.Health == 600 && shipped.Radius == 48 && shipped.Speed == 100, "Shared boss provisional settings");
    auto world = stage::StageConfig::FromJson(files.jsonIO.Load("ProjectName/resources/data/Phase1Config.json"));
    world.alphaCombat = false; // 描画・入力デバイスなしで衝突と実攻撃を検証する。
    world.BaseCenter.x = world.TrialEndX;
    auto& dt = const_cast<float&>(gameSystem::FrameRate::GetDeltaTime());
    const auto previousDt = dt;
    auto& camera = gameSystem::Camera::Instance();
    const auto attack = combat::PlayerAttackConfig::FromJson(files.jsonIO.Load("ProjectName/resources/data/PlayerAttackConfig.json"));
    for (int fps : {30,60,120})
    {
        // 設定変更が実接触処理へ届くことも確認する。通常敵の10/1秒とは切り分ける。
        source["contactDamage"] = 7;
        source["contactInterval"] = 0.5;
        const auto config = combat::EnemyConfig::BossFromJson(source);
        object::ObjectManager objects;
        auto base = std::make_shared<object::MovingBase>(world, object::CaravanStart{{1000, 1000}});
        objects.AddInitializedObject(base);
        const auto stationaryCenter = base->Center();
        auto tracking = stationaryCenter + math::Vector2f{0,64};
        camera.SetWorldSize({world.WorldWidth,world.WorldHeight});
        camera.SetTarget(&tracking, true);
        camera.Update();
        // 通常敵を残しておき、ボス移行で削除されないことを確認する。
        auto normal = std::make_shared<object::Enemy>(stationaryCenter + math::Vector2f{3000,0},
            combat::EnemyConfig::FromJson(files.jsonIO.Load("ProjectName/resources/data/EnemyConfig.json")));
        objects.AddInitializedObject(normal);
        std::weak_ptr<object::Enemy> releasedBoss;
        {
            const bool cargo = fps == 60;
            const auto& clip = enemyIdle::bossMoves.at(cargo ? "cargo" : "pilgrim");
            object::BossEncounter encounter(config, {world.WorldWidth,world.WorldHeight}, &clip);
            require(!encounter.Started() && !encounter.Defeated(), "Unspawned boss is not a victory");
            encounter.Start(objects, *base, tracking, camera.VisibleRect());
            require(encounter.Started() && !encounter.Failed() && encounter.Health() == 600, "Safe boss spawn succeeds");
            auto boss = std::dynamic_pointer_cast<object::Enemy>(objects.GetObjForTag(object::ENEMY).back());
            releasedBoss = boss;
            require(boss->MotionKey() == (cargo ? "FallenBeast_Move_W" : "PilgrimGiant_Move_W") &&
                boss->MotionFrame() == 0, "Quest selects a fresh boss Move");
            // 統合後のボス経路も通常敵と同じ円環APIを使う。安全性は以下でボスの実寸で検証する。
            const auto ring = spawnPosition::Candidates(stationaryCenter, 480);
            require(std::any_of(ring.begin(), ring.end(), [&](const auto& point) {
                return point.Distance(boss->Center()) < 0.001f;
            }), "Boss is selected from caravan-centered ring candidates");
            const auto bounds = config.VisualBounds(boss->Center());
            require(spawnPosition::Outside(boss->Center(), config, camera.VisibleRect()) &&
                bounds.Left() >= 0 && bounds.Top() >= 0 && bounds.Right() <= world.WorldWidth && bounds.Bottom() <= world.WorldHeight,
                "Whole boss is offscreen and inside world");
            require(boss->Center().Distance(tracking) >= spawnPosition::PlayerClearance &&
                boss->Center().Distance(normal->Center()) >= config.Radius + normal->Radius(),
                "Boss does not overlap player or existing enemy");
            encounter.Start(objects, *base, tracking, camera.VisibleRect());
            require(objects.GetObjForTag(object::ENEMY).size() == 2 && normal->CanBeAttacked(),
                "Repeated boss start is single-shot and keeps existing enemies");

            // 0.2秒の実追跡で巨人4コマ、聖獣5コマ。境界の丸めを避けて少し進める。
            dt = 1.0f / fps;
            for (int step = 0; step < fps / 5 + 1; ++step) objects.Update();
            require(boss->MotionFrame() == (cargo ? 5 : 4), "Boss Move follows its own loop period");
            // 拠点の移動は止まってもCollider/HPは有効なまま。15秒以内に追跡して接触する。
            dt = 1.0f / fps;
            for (int frame = 0; frame < fps * 15 && base->Health() == 1000; ++frame) objects.Update();
            require(base->Health() == 993 && base->Center() == stationaryCenter,
                "Stopped caravan receives configured boss damage");
            for (int frame = 0; frame < fps / 2; ++frame) objects.Update();
            require(base->Health() == 986, "Boss contact uses configured half-second interval");
            dt = 0;
            for (int frame = 0; frame < 10; ++frame) objects.Update();
            require(boss->MotionFrame() == 0, "Stationary boss holds first pose");
            require(base->Health() == 986, "Paused boss battle does not accrue contact attacks");

            // 通常自動攻撃に成長・ルート・一時アイテムを重ね、ボスも同じ対象選択を使う。
            auto playerWorld = world;
            playerWorld.PlayerCenter = boss->Center();
            auto player = std::make_shared<object::Player>(playerWorld, attack);
            objects.AddInitializedObject(player);
            progression::ProgressionState growth(progression::Config{});
            growth.AddExperience(3);
            require(growth.Select(progression::Upgrade::Damage), "Select damage growth for boss test");
            player->ApplyProgression(growth, 1.25f);
            player->BoostAttack();
            const auto damage = player->AttackDamage();
            objects.Update();
            require(std::abs(encounter.Health() - (600 - damage)) < 0.01f && damage > attack.Damage,
                "Automatic boss hit includes growth, route and item multipliers");
            dt = 1.0f / fps;
            for (int frame = 0; frame < fps * 30 && !encounter.Defeated(); ++frame) objects.Update();
            require(encounter.Defeated() && !boss->CanBeAttacked() && player->TakeKillPositions().size() == 1,
                "Automatic attack kills boss, disables Collider and emits one kill event");
            require(player->TakeKillPositions().empty(), "Boss kill event is consumed once");
            require(objects.GetObjForTag(object::ENEMY).size() == 1, "Boss removed from active manager while normal enemy remains");
            boss.reset();
            require(!releasedBoss.expired(), "Encounter keeps defeated HP fact until result decision");
        }
        require(releasedBoss.expired(), "Encounter releases dead boss before ColliderManager destruction");
        camera.ClearTarget(&tracking);
    }
    // 世界端や探索中のカメラでも、安全な候補がある場合だけ生成する。
    for (const math::Vector2f player : {math::Vector2f{16,16}, {16368,4080}, {2368,2568}})
    {
        object::ObjectManager objects;
        auto base = std::make_shared<object::MovingBase>(world);
        objects.AddInitializedObject(base);
        auto tracking = player;
        camera.SetWorldSize({world.WorldWidth,world.WorldHeight});
        camera.SetTarget(&tracking, true);
        camera.Update();
        object::BossEncounter encounter(shipped, {world.WorldWidth,world.WorldHeight});
        encounter.Start(objects, *base, tracking, camera.VisibleRect());
        require(encounter.Started() && !encounter.Failed(), "Boss approaches caravan when player camera is distant or at world edge");
        camera.ClearTarget(&tracking);
    }
    {
        object::ObjectManager objects;
        auto base = std::make_shared<object::MovingBase>(world);
        objects.AddInitializedObject(base);
        object::BossEncounter blocked(shipped, {world.WorldWidth,world.WorldHeight});
        blocked.Start(objects, *base, base->Center(), {{0,0},{world.WorldWidth,world.WorldHeight}});
        require(blocked.Failed() && !blocked.Defeated() && objects.GetObjForTag(object::ENEMY).empty(),
            "No safe candidate produces explicit recoverable failure, never forced onscreen spawn or success");
    }
    scene::StageState normal(768,5568), final(768,5568,true), simultaneous(768,5568,true), defeat(768,5568,true);
    require(normal.Advance(5568,100,false) == scene::StageEnd::Success, "Sections one to four retain distance success");
    require(final.Advance(5568,100,false) == scene::StageEnd::None && final.RemainingDistance() == 0,
        "Final arrival stays active while boss lives");
    require(final.Advance(5568,90,true,true) == scene::StageEnd::Success &&
        final.Advance(5568,90,false,true) == scene::StageEnd::None, "Boss kill wins once and beats abort");
    require(simultaneous.Advance(5568,0,true,true) == scene::StageEnd::Defeat, "HP zero beats boss kill and abort");
    require(defeat.Advance(5568,0,false,false) == scene::StageEnd::Defeat, "Boss battle defeat does not require boss death");
    dt = previousDt;
    gameSystem::AppCtx::Deactivate();
    std::cout << "PASS: final boss safety, stopped-base damage, growth/item attack, lifetime and defeat priority\n";
}
/// @brief 方向量子化・原本選択を確認し、個別左向き素材への切替も保つ。
void VerifyEnemyIdle()
{
    using namespace enemyIdle;
    auto source = json::parse(std::ifstream("ProjectName/resources/data/EnemyConfig.json"));
    const math::Vector2f center{100, 100};
    for (float scale : {1.0f, 1.5f, 2.0f})
    {
        source["idleScale"] = scale;
        const auto config = combat::EnemyConfig::FromJson(source);
        object::EnemyCatalog catalog(config, &source.at("alphaTypes"), {0,1,2,3});
        for (int type = 0; type < 4; ++type)
        {
            const auto& enemy = catalog.Next();
            const auto bounds = enemy.VisualBounds(center);
            require(enemy.idleScale == scale && enemy.Radius == 16 &&
                bounds.Center() == center && bounds.size == math::Vector2f{32 * scale, 32 * scale},
                "All four types share visual scale without collider change");
            const shape::Rect view{{0,0}, {1920,1080}};
            const float edge = 48 + 16 * scale;
            require(spawnPosition::Outside({-edge-1,540}, enemy, view) &&
                !spawnPosition::Outside({-edge+1,540}, enemy, view), "Scaled sprite respects offscreen margin");
            catalog.Registered();
        }
        auto boss = config;
        boss.look = combat::EnemyConfig::Look::Boss;
        boss.Radius = 48;
        require(boss.VisualBounds(center).size == math::Vector2f{96,96}, "Boss ignores Idle scaling");
        require(config.VisualBounds(center).size == math::Vector2f{128,64}, "Classic bounds ignore Idle scaling");
    }
    source.erase("idleScale");
    require(combat::EnemyConfig::FromJson(source).idleScale == 1, "Legacy JSON retains original scale");
    source["idleScale"] = 0;
    bool rejected = false;
    try { combat::EnemyConfig::FromJson(source); }
    catch (const std::exception&) { rejected = true; }
    require(rejected, "Invalid visual scale rejected at input boundary");
    const math::Vector2f vectors[]{{0,-1},{1,-1},{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1}};
    for (int index = 0; index < 8; ++index)
    {
        const auto direction = static_cast<Direction>(index);
        require(Quantize(vectors[index], Direction::E, true) == direction, "Eight direction quantization");
        const auto separate = SelectFrame(direction, false);
        require(separate.source == direction && !separate.reverseX, "Individual left PNG remains supported");
    }
    require(SelectFrame(Direction::W, true).source == Direction::E && SelectFrame(Direction::W, true).reverseX, "W mirrors E");
    require(SelectFrame(Direction::NW, true).source == Direction::NE && SelectFrame(Direction::NW, true).reverseX, "NW mirrors NE");
    require(SelectFrame(Direction::SW, true).source == Direction::SE && SelectFrame(Direction::SW, true).reverseX, "SW mirrors SE");
    require(Quantize({1,0.4141f}, Direction::N, true) == Direction::E &&
        Quantize({1,0.4143f}, Direction::N, true) == Direction::SE, "Eight direction boundary");
    require(Quantize({1,0.99f}, Direction::N, false) == Direction::E &&
        Quantize({1,1}, Direction::N, false) == Direction::S &&
        Quantize({-1,0}, Direction::N, false) == Direction::W &&
        Quantize({0,-1}, Direction::E, false) == Direction::N, "Four direction dominant axis and tie");
    require(Quantize({}, Direction::NW, true) == Direction::NW, "Stationary facing retained");
    int loaded = 0;
    for (const auto& definition : definitions)
        for (int index = 0; index < 8; ++index)
        {
            if (!definition.eightDirections && index % 2 != 0) continue;
            const auto frame = SelectFrame(static_cast<Direction>(index), definition.mirrorLeft);
            if (frame.reverseX) continue;
            require(std::filesystem::exists("ProjectName/resources/assets/enemies/idle/" + Name(definition, frame.source) + ".png"), "Required Idle PNG exists");
            ++loaded;
        }
    require(loaded == 16, "Four types load sixteen originals");
    ActivateTestContext();
    for (const auto look : {combat::EnemyConfig::Look::Normal, combat::EnemyConfig::Look::Runner, combat::EnemyConfig::Look::Heavy, combat::EnemyConfig::Look::Charger})
    for (const auto& clip : MotionClipsFor(look))
    {
        const std::string key = clip.key;
        const auto definition = MotionDefinition(clip);
        require(std::filesystem::exists("ProjectName/resources/assets/enemies/run/" + key + ".png"), "Run sheet exists");
        for (int fps : {30, 60, 120})
        {
            component::Animator animator;
            animator.AddAnim(key);
            require(animator.FrameIndex(key) == -1, "Run initially stopped");
            animator.PlayAnim(key);
            require(animator.FrameIndex(key) == 0, "Run begins at zero");
            double elapsedFrames = 0;
            for (int tick = 0; tick < fps * 4; ++tick)
            {
                const float dt = 1.0f / fps;
                animator.Update(dt);
                elapsedFrames += definition.animationSpeed * dt;
                const int expected = definition.SourceFrame(std::fmod(elapsedFrames, definition.endFrame));
                require(animator.FrameIndex(key) == expected, "Run period at 30/60/120fps");
                animator.SetFlipX(key, true);
                animator.SetFlipX(key, true);
                animator.PlayAnim(key);
                require(animator.IsFlipped(key) && animator.FrameIndex(key) == expected, "Mirror retains phase");
            }
            animator.PauseAnim(key);
            const int paused = animator.FrameIndex(key);
            animator.Update(1);
            require(animator.FrameIndex(key) == paused, "Overlay pause retains frame");
            animator.StopAnim(key);
            require(animator.FrameIndex(key) == -1, "Stop hides Run");
            animator.PlayAnim(key);
            require(animator.FrameIndex(key) == 0, "Restart resets frame");
        }
    }
    // 方向変更を繰り返しても1原本だけが再生し、反転も原本の周期を使う。
    for (const auto look : {combat::EnemyConfig::Look::Normal, combat::EnemyConfig::Look::Runner, combat::EnemyConfig::Look::Heavy, combat::EnemyConfig::Look::Charger})
    {
        component::Animator animator;
        for (const auto& clip : MotionClipsFor(look)) animator.AddAnim(clip.key);
        std::string previous = MotionFor(Direction::E, look).key;
        animator.PlayAnim(previous);
        animator.Update(0.21f);
        const int phaseFrame = animator.FrameIndex(previous);
        for (int index = 0; index < 8; ++index)
        {
            if (!GetDefinition(look).eightDirections && index % 2 != 0) continue;
            const auto frame = SelectFrame(static_cast<Direction>(index), true);
            const std::string next = MotionFor(frame.source, look).key;
            animator.SwitchAnim(next, previous, true);
            animator.SetFlipX(next, frame.reverseX);
            require(animator.FrameIndex(next) == phaseFrame && animator.IsFlipped(next) == frame.reverseX, "Eight directions retain phase and mirror");
            for (const auto& clip : MotionClipsFor(look))
                if (next != clip.key) require(animator.FrameIndex(clip.key) == -1, "No stale Run drawn");
            previous = next;
        }
        // 将来の方向別枚数差でもフレーム番号ではなく周期比を引き継ぐ。
        auto shorter = MotionDefinition(motionClips.front());
        shorter.name = "TestSixFrames";
        shorter.endFrame = 6;
        shorter.animationSpeed = 12.5f;
        gameSystem::AppCtx::AssetMgr().Fetch<asset::Animation>()->CreateAnim(shorter);
        animator.AddAnim(shorter.name);
        animator.SwitchAnim(shorter.name, previous, true);
        require(animator.FrameIndex(shorter.name) == int(0.21f / MotionFor(Direction::E, look).loopSeconds * 6), "Eight to six frames retains normalized phase");
    }
    // Chargeでも方向変更は位相を維持し、動作変更では一つだけを先頭から表示する。
    {
        const auto& clips = MotionClipsFor(combat::EnemyConfig::Look::Charger);
        component::Animator animator;
        for (const auto& clip : clips) animator.AddAnim(clip.key);
        std::string previous = MotionFor(Direction::E, clips).key;
        animator.PlayAnim(previous);
        animator.Update(0.25f);
        for (bool charging : {true, false, true})
        {
            const std::string next = MotionFor(Direction::E, clips, charging).key;
            animator.StopAnim(next);
            animator.SwitchAnim(next, previous, false);
            require(animator.FrameIndex(next) == 0 && animator.FrameIndex(previous) == -1,
                "Move Charge switch resets and hides previous animation");
            previous = next;
            animator.Update(0.15f);
            const int phase = animator.FrameIndex(previous);
            for (const auto direction : {Direction::N, Direction::E, Direction::S, Direction::W})
            {
                const auto frame = SelectFrame(direction, true);
                const std::string key = MotionFor(frame.source, clips, charging).key;
                animator.SwitchAnim(key, previous, true);
                animator.SetFlipX(key, frame.reverseX);
                require(animator.FrameIndex(key) == phase && animator.IsFlipped(key) == frame.reverseX,
                    "D1 direction and W mirror preserve phase");
                for (const auto& clip : clips)
                    if (key != clip.key) require(animator.FrameIndex(clip.key) == -1, "Only one D1 motion is visible");
                previous = key;
            }
        }
        animator.StopAnim(previous);
        animator.PlayAnim(previous);
        require(animator.FrameIndex(previous) == 0, "D1 stop restart resets frame");
    }
    // 採用素材の不均等コマ時間を独立した累積境界で確認する。
    const auto heavy = MotionDefinition(MotionFor(Direction::E, combat::EnemyConfig::Look::Heavy));
    require(MotionClipsFor(combat::EnemyConfig::Look::Heavy).size() == 3, "Heavy has three originals");
    const std::array<double, 8> ends{0.12,0.22,0.30,0.40,0.52,0.62,0.70,0.80};
    for (int fps : {30,60,120})
    {
        component::Animator animator;
        animator.AddAnim(heavy.name);
        animator.PlayAnim(heavy.name);
        double elapsed = 0;
        for (int tick = 0; tick < fps * 4; ++tick)
        {
            const float dt = 1.0f / fps;
            elapsed += heavy.animationSpeed * dt / 50.0;
            animator.Update(dt);
            const double phase = std::fmod(elapsed, 0.8);
            int expected = 0;
            while (expected < 7 && phase >= ends[expected]) ++expected;
            // float時計の境界直上/直下は別途余裕を持ったサンプルで確認する。
            bool boundary = phase < 0.00001;
            for (double end : ends) if (std::abs(phase - end) < 0.00001) boundary = true;
            if (!boundary) require(animator.FrameIndex(heavy.name) == expected, "Heavy duration sequence at 30/60/120fps");
        }
    }
    for (int frame = 0; frame < 8; ++frame)
    {
        component::Animator animator;
        animator.AddAnim(heavy.name);
        animator.PlayAnim(heavy.name);
        animator.Update(static_cast<float>(ends[frame] - 0.001));
        require(animator.FrameIndex(heavy.name) == frame, "Heavy holds each frame until duration boundary");
        animator.Update(0.002f);
        require(animator.FrameIndex(heavy.name) == (frame + 1) % 8, "Heavy advances through loop boundary");
    }
    // B1のN(0.48秒)からE(0.40秒)へ切り替えた後は、移行先の速度で進む。
    component::Animator runner;
    const std::string north = MotionFor(Direction::N, combat::EnemyConfig::Look::Runner).key;
    const std::string east = MotionFor(Direction::E, combat::EnemyConfig::Look::Runner).key;
    runner.AddAnim(north);
    runner.AddAnim(east);
    runner.PlayAnim(north);
    runner.Update(0.15f);
    runner.SwitchAnim(east, north, true);
    require(runner.FrameIndex(east) == 2, "B1 different period preserves phase");
    runner.Update(0.05f);
    require(runner.FrameIndex(east) == 3, "B1 uses destination period after switching");
    require(MotionFor(Direction::N, combat::EnemyConfig::Look::Runner).loopSeconds == 0.48f &&
        MotionFor(Direction::S, combat::EnemyConfig::Look::Runner).loopSeconds == 0.48f &&
        MotionFor(Direction::E, combat::EnemyConfig::Look::Runner).loopSeconds == 0.40f &&
        MotionFor(Direction::NE, combat::EnemyConfig::Look::Runner).loopSeconds == 0.40f &&
        MotionFor(Direction::SE, combat::EnemyConfig::Look::Runner).loopSeconds == 0.40f, "B1 adopted ZIP periods");
    for (float scale : {1.0f, 1.5f, 2.0f})
    {
        require(std::abs(motionFrameSize * MotionScale(scale) - 32 * scale) < 0.0001f, "Run and VisualBounds share canvas");
        require(std::abs(21 * MotionScale(scale) - 14 * scale) < 0.0001f, "Run and Idle foot anchors match");
    }
    gameSystem::AppCtx::Deactivate();
    std::cout << "PASS: Run definitions, variable frames, periods, direction switch, flip and reset\n";
    std::cout << "PASS: enemy Idle directions, mirror selection, stationary facing and sixteen assets\n";
}

/// <summary>実Playerの衝突後変位から8方向選択・停止・再開を検証する。画像・入力装置は不要。</summary>
void VerifyPlayerGuardMotion()
{
    ActivateTestContext();
    using playerGuard::Direction;
    auto& dt = const_cast<float&>(gameSystem::FrameRate::GetDeltaTime());
    const float previousDt = dt;
    dt = 0.02f;
    const std::array<math::Vector2f, 8> directions{{{0,-1},{1,-1},{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1}}};
    for (int trial = 0; trial < 2; ++trial)
    {
        object::ObjectManager objects;
        auto* player = new object::Player(stage::StageConfig::FromJson(gameSystem::AppCtx::FileSystem().jsonIO.Load("ProjectName/resources/data/Phase1Config.json")), combat::PlayerAttackConfig{});
        objects.AddObject(player);
        objects.InitBeforeUpdate();
        require(player->Facing() == Direction::E && player->MotionFrame() == -1, "Fresh Player starts east Idle");
        const auto tick = [&](math::Vector2f delta)
        {
            // キー入力を合成せず、通常Updateが受け取る変位を実Colliderへ通す。
            player->AccessVel().NowPos() = delta;
            player->Update();
            objects.Colliders().Step();
            player->LateUpdate();
        };
        for (int direction = 0; direction < 8; ++direction)
        {
            const auto facing = static_cast<Direction>(direction);
            tick(directions.at(direction));
            require(player->Facing() == facing && player->MotionFrame() >= 0, "Actual Player chooses all eight Walks");
            // 同じ周期内の別方向へ切り替えても先頭へ戻らない。
            for (int step = 0; step < 8; ++step) tick(directions.at(direction));
            require(player->MotionFrame() > 0, "Walk advances through Animator");
            const int before = player->MotionFrame();
            tick(directions.at((direction + 1) % 8));
            require(player->MotionFrame() == before || player->MotionFrame() == (before + 1) % 8,
                "Direction change keeps cycle phase");
            const auto lastFacing = player->Facing();
            tick({0,0});
            require(player->MotionFrame() == -1 && player->Facing() == lastFacing, "Stop displays last Idle");
            tick(directions.at(direction));
            require(player->MotionFrame() == 0, "Restart begins at first Walk frame");
            tick({0,0});
        }
        require(player->Size().x == 32 && player->Size().y == 32, "Visual upgrade preserves Collider size");
    }
    // 描画中心+アンカー差がCollider下辺中央に一致。全方向で同じ補正を利用する。
    const auto center = playerGuard::DrawCenter({100,200}, {32,32});
    require(center.x == 116 && center.y == 211 && center.y + 21 == 232, "48px anchor matches 32px Collider foot");
    component::Animator animator;
    for (const auto& clip : playerGuard::definitions) animator.AddAnim(clip.walkKey);
    std::string previous;
    for (const auto& clip : playerGuard::definitions)
    {
        if (previous.empty()) animator.PlayAnim(clip.walkKey);
        else animator.SwitchAnim(clip.walkKey, previous, true);
        require(!animator.IsFlipped(clip.walkKey), "Player uses originals without mirroring");
        for (const auto& other : playerGuard::definitions)
            if (std::string(other.walkKey) != clip.walkKey) require(animator.FrameIndex(other.walkKey) == -1, "Only one Player Walk visible");
        animator.Update(0.02f);
        previous = clip.walkKey;
    }
    dt = previousDt;
    gameSystem::AppCtx::Deactivate();
    std::cout << "PASS: PlayerGuard eight originals, actual movement, phase, stop/restart, fresh state and anchor\n";
}
/// <summary>実MovingBaseの移動・終端停止・再開と共有Animatorの周期を、画像なしで確認する。</summary>
void VerifyCaravanMotion()
{
    ActivateTestContext();
    auto config = stage::StageConfig::FromJson(gameSystem::AppCtx::FileSystem().jsonIO.Load("ProjectName/resources/data/Phase1Config.json"));
    auto& dt = const_cast<float&>(gameSystem::FrameRate::GetDeltaTime());
    const float previousDt = dt;
    for (int fps : {30,60,120})
    for (int trial = 0; trial < 2; ++trial)
    {
        object::ObjectManager objects;
        auto* base = new object::MovingBase(config);
        objects.AddObject(base);
        objects.InitBeforeUpdate();
        require(base->MotionFrame() == -1, "Fresh caravan starts Idle");
        dt = 1.0f / fps;
        for (int frame = 0; frame < fps * 2; ++frame) objects.Update();
        require(std::abs(base->Center().x - config.BaseCenter.x - 160) < 0.1f, "Motion preserves 80u/s");
        require(base->MotionFrame() == 1, "Caravan uses 0.96s loop once per game update");
        // 時間ゼロで座標が動かない状態から再開しても、表示だけが以前の周期を持ち越さない。
        dt = 0;
        objects.Update();
        require(base->MotionFrame() == -1, "Stationary caravan displays Idle");
        dt = 1.0f / fps;
        objects.Update();
        require(base->MotionFrame() == 0, "Caravan restarts from first frame");
        // 既存移動で終端へ進める。到達後もColliderとHP処理は有効なまま残る。
        for (int frame = 0; frame < fps * 60; ++frame) objects.Update();
        require(std::abs(base->Center().x - config.TrialEndX) < 0.01f, "Caravan stops at endpoint");
        require(base->MotionFrame() == -1, "Endpoint caravan displays Idle");
    }
    dt = previousDt;
    gameSystem::AppCtx::Deactivate();
    // 画像がColliderより広いため、馬だけが画面に入るケースも描画対象にする。
    const auto visual = arcaneCaravan::VisualBounds({100, 200}, {96, 64});
    require(visual.Left() == 105 && visual.Top() == 177 && visual.Right() == 233 && visual.Bottom() == 273,
        "Caravan anchor maps to collider bottom center without changing collider");
    const shape::Rect viewport{{0, 0}, {1280, 720}};
    require(arcaneCaravan::VisualBounds({-120, 100}, {96, 64}).AABB(viewport),
        "Horse remains visible when collider is outside viewport");
    std::cout << "PASS: caravan movement animation, endpoint, restart, fresh state and visual anchor\n";
}
int main() try
{
    VerifyEnemyIdle();
    VerifyPlayerGuardMotion();
    VerifyCaravanMotion();
    VerifyJsonValue();
    VerifyComponentLookup();
    VerifyCategoryLifetime();
    VerifyContactResolution();
    VerifyEnemyPursuit();
    VerifyAutoAttack();
    VerifyContactDamage();
    VerifySimulationTime();
    VerifyFreshPlayObjects();
    VerifyStageEnd();
    VerifyExpeditionMap();
    VerifyExpedition();
    VerifyCampaign();
    VerifyStagedCount();
    VerifyBalanceSet();
    VerifyEnemySpawning();
    VerifyOffscreenSpawning();
    VerifyQuestEnemyComposition();
    VerifyFinalBoss();
    VerifyExperienceDrops();
    VerifyProgression();
    // UIManager経由の再利用要素とClear後の値リセットを検証する。描画は手動確認する。
    ui::UIManager hudManager;
    const auto labelID = hudManager.Create<ui::TextLabel>("HP 50%");
    auto* label = dynamic_cast<ui::TextLabel*>(hudManager.GetElement(labelID));
    require(label && label->Text() == "HP 50%", "UI text is preserved literally");
    label->SetText("HP 0%");
    require(label->Text() == "HP 0%", "UI text replacement");
    const auto gaugeID = hudManager.Create<ui::Gauge>();
    auto* gauge = dynamic_cast<ui::Gauge*>(hudManager.GetElement(gaugeID));
    gauge->SetValue(25, 50);
    require(gauge->Ratio() == 0.5f, "Gauge supports non-HP maximum");
    gauge->SetValue(60, 50);
    require(gauge->Ratio() == 1, "Gauge clamps overflow");
    gauge->SetValue(-10, 50);
    require(gauge->Ratio() == 0, "Gauge clamps underflow");
    gauge->SetValue(10, 0);
    require(gauge->Ratio() == 0, "Gauge invalid maximum is empty");
    hudManager.Clear();
    require(!hudManager.GetElement(labelID) && !hudManager.GetElement(gaugeID), "HUD IDs expire on clear");
    const auto freshGauge = hudManager.Create<ui::Gauge>();
    require(dynamic_cast<ui::Gauge*>(hudManager.GetElement(freshGauge))->Ratio() == 0, "Fresh gauge has no previous state");
    VerifyHudAndPlayerContact();
    // clampの回帰はテスト用の関数へ切り出さず、実Cameraに対して確認する。
    auto& boundaryCamera = gameSystem::Camera::Instance();
    math::Vector2f farCenter{16960, 4540};
    boundaryCamera.SetTarget(&farCenter, true);
    boundaryCamera.SetWorldSize({16384, 4096});
    boundaryCamera.Update();
    require(boundaryCamera.GetOffset().x == 14464 && boundaryCamera.GetOffset().y == 3016,
        "Actual camera far boundary clamp");
    boundaryCamera.SetWorldSize({640, 480});
    boundaryCamera.Update();
    require(boundaryCamera.GetOffset().x == 0 && boundaryCamera.GetOffset().y == 0,
        "Actual camera small map clamp");
    boundaryCamera.ClearTarget(&farCenter);

    // 実際のRectCollider/Stepを使い、停止・遠方・重なり・追跡で基盤の移動反映を測る。
    // TODO(#6/#7): ObjectManager経由の実操作・描画・シーン遷移を手動確認する。
    for (int fps : {30, 60, 120})
    {
        for (int scenario = 0; scenario < 3; ++scenario)
        {
            col2d::ColliderManager manager;
            col2d::ColliderDef baseDef{}, playerDef{};
            baseDef.localPos = {720, 2016}; // 中心(768,2048)、96x64
            playerDef.localPos = scenario == 0 ? math::Vector2f{496, 2032} :
                scenario == 1 ? math::Vector2f{16, 16} : math::Vector2f{752, 2032};
            const auto base = manager.CreateRectCollider(&baseDef, {96, 64}, object::BASE);
            const auto player = manager.CreateRectCollider(&playerDef, {32, 32}, object::PLAYER);
            auto& camera = gameSystem::Camera::Instance();
            math::Vector2f playerCenter{};
            camera.SetWorldSize({16384, 4096});
            camera.SetTarget(&playerCenter, true);
            int offscreenFrames = 0;
            for (int i = 0; i < fps * 60; ++i)
            {
                auto* b = manager.GetCollider(base);
                const float center = b->GetColliderDef()->localPos.x + 48;
                b->SetVelocity(movement::BaseDisplacement(center, 15000, 80, 1.0f / fps));
                // マスク未登録なので重なっても押し戻さない。Pの有無や変位でBを制御しない。
                manager.GetCollider(player)->SetVelocity({scenario == 2 ? 240.0f / fps : 0, 0});
                manager.Step();
                playerCenter = manager.GetCollider(player)->GetColliderDef()->localPos + math::Vector2f{16, 16};
                camera.Update();
                const auto baseCenter = b->GetColliderDef()->localPos + math::Vector2f{48, 32};
                if (cameraGeometry::BaseMarker({camera.WorldToScreen(baseCenter) - math::Vector2f{48, 32}, {96, 64}}, {{0, 0}, {1920, 1080}}).offscreen)
                    ++offscreenFrames;
            }
            const auto position = manager.GetCollider(base)->GetColliderDef()->localPos;
            const float error = std::abs((position.x - 720) - 4800);
            std::cout << "Collider " << fps << "fps scenario=" << scenario
                      << " distance=" << position.x - 720 << " error=" << error << "u\n";
            require(error < 2 && position.y == 2016, "Independent collider movement within 2u");
            // 実Cameraで画面外になったフレームを含めても、拠点の60秒距離は同じ。
            require(offscreenFrames > 0, "Base keeps moving outside actual camera viewport");
            camera.ClearTarget(&playerCenter);
            // 破棄後に残ったコライダーを動かせることも、このマスクなし構成で確認する。
            manager.Destroy(player);
            manager.GetCollider(base)->SetVelocity({1, 0});
            manager.Step();
            require(manager.GetCollider(base)->GetColliderDef()->localPos.x == position.x + 1,
                "Continue after player collider destruction");
        }
    }
    std::cout << "PASS: real ColliderManager::Step, stationary/distant/overlap player, destruction\n";
}

catch (const std::exception& error)
{
    std::cerr << "Unexpected test exception: " << error.what() << '\n';
    return 1;
}
