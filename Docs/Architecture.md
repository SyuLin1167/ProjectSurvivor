# システム構造・更新順・所有権

E5 終了時点（c20a7ac）の構造に R3-02 の描画分離と R3-03 の遷移整理を反映。根拠は [R1 調査 #141](https://github.com/SyuLin1167/ProjectSurvivor/issues/141)。段階的な分離後も以下の観測可能な順序を維持する。提案中のクラスを現存するものとして扱わない。

## シーンと設定

[SceneManager](../ProjectName/code/Scene/SceneManager/SceneManager.cpp) は入力更新 → 最上位シーンの Update → レイヤー描画 → ChangeScene の順。遷移要求を返したフレームも旧シーンを描く。

```text
Title → QuestSelect → LoadingScene → Play
Play → LevelUp → Pop で同じ Play に復帰
Play → Relay → Advance → LoadingScene → 次区間の Play
Play → Result（最終成功・敗北） / Title（中断・生成失敗からの復帰）
```

[Play](../ProjectName/code/Scene/Play/Play.cpp) の Start は依頼解禁を確認し成長を新設、Continue は遠征状態を受け取る。Phase1Config は現役の世界設定。alphaCombat は敵構成・画像・戦利品にも影響する。登録後の Init はオブジェクト初期化、成長適用、カメラ更新、時間リセットの順。

[QuestConfig](../ProjectName/code/Quest/QuestConfig.ixx) が基本生成設定に依頼差分を適用し、[ExpeditionState](../ProjectName/code/Expedition/ExpeditionState.ixx) が画面外生成の区間表・経路上限と経路倍率を反映する。Play は序盤緩和を第1区間に限定する。[EnemySpawner](../ProjectName/code/Object/EnemySpawner/EnemySpawner.ixx) は予約時刻で時間帯の上限を適用する。敵種の巡回順と能力は別の入力である。

## Play の1フレーム

Play::Update が呼び出し順とコマンドを返す時点を決める。事前判定での return std::monostate{} は遷移せずに今回の更新を終える。CheckStageEnd は終了確定時に CmdReplace を返し、std::nullopt のときだけ後続の回収・生成へ進む。

1. 終了済みなら待機。ボス生成失敗中は R 復帰だけを扱う。前回からの選択保留があれば RequestLevelUp の CmdPush を即座に返す。選択間でシミュレーションを進めず、全選択後の復帰でだけ ApplyGrowth が再適用フラグを消費する。
2. 迎撃有効時は Play::Interceptor::Update を先に呼び、撃破位置を値で保持する。[ObjectManager](../ProjectName/code/Object/ObjectManager/ObjectManager.cpp) は [タグ順](../ProjectName/code/Object/GameObject/ObjectTag.ixx) に各対象のコンポーネント → 本体を更新し、全体の衝突 Step → LateUpdate → カメラ → DEAD 除去 → 保留登録・初期化へ進む。
3. [StageState](../ProjectName/code/Scene/Play/StageState.ixx) は接触被害反映後に敗北 → 成功 → 中断の優先順で判定する。CheckStageEnd は非最終成功を Relay、中断を Title、最終成功と敗北を Result に振り分ける。最終成功時だけ Result の生成前に攻略記録を更新する。
4. UpdateRewards は CombatDrops の既存品回収と ExperienceDrops の移動・回収を先に行う。新規分の即時回収を避け、抽選順を保つため、迎撃の撃破位置 → Player の TakeKillPositions（列を一度だけ消費）の順に各位置で経験値追加・戦利品抽選を行い、回収済みの経験値だけを成長へ反映する。経験値反映後の RequestLevelUp は再適用フラグを立てて CmdPush を予約する。移動と生成の時間がずれないよう、探索拾得と生成まで済ませてから返す。画面生成時にはどちらの経路でも現在の経路倍率を掛けた基礎射程を使う。
5. MovingBase は衝突 Step の接触通知で運搬分を納品し、最終区間では探索後の初回帰還だけ防御2回分を付与する。Play 後半の CheckPickup は未取得地点を処理する。この時点で拾った分は次回以降の接触まで運搬中となる。
6. UpdateSpawnsAndCheckFailure は最終区間の終点では通常生成を止めて BossEncounter.Start を呼ぶ。開始済みなら再生成しない。既存敵は残る。生成失敗時は予約した Push より失敗待機が優先。それ以外の通常進行では EnemySpawner が更新済みカメラを使う。

描画順はオブジェクト → 迎撃 → HUD値・表示矩形の計算 → 戦利品 → 経験値 → PlayHud → ボス／失敗表示 → 成長・区間 → ブースト → 探索。論理当たり判定と画像の表示範囲を区別する。

### 描画の分担（R3-02）

- Play::Draw が上記の重ね順を決める。DrawInterceptor は残秒が正の間だけ、車体中心と命中位置を画面座標へ変換する。攻撃・残秒の更新は UpdateInterceptor に残す。
- PrepareHud は MakeHudValues と車体の表示矩形を組み合わせ、PlayHud::SetValues に渡す。最寄り敵は表示時だけ差分座標を取得する。HPバーの追従・画面外への対応は既存の PlayHud::Draw が担う。
- DrawBossStatus は遭遇前のパネルを省き、生成失敗時はHPを読まず空の値を渡す。DrawExpeditionStatus は成長・区間について同フレームの表示値を渡す。名前の借用は呼び出し中に限る。
- [UI.PlayHud](../ProjectName/code/UI/PlayHud/PlayHud.ixx) の DrawInterceptorBeam、DrawBossPanel、DrawExpeditionStatus が描画する。これらは Play を参照せず、敵や遠征状態を保持しない。

## 値の変更責務と寿命

|所有者・保持者|境界と失効条件|
|---|---|
|CampaignSession|クリア済み依頼を保存する。遠征の途中状態は保存しない|
|Play 内の Interceptor|区間ごとに初期射程×0.6、威力×0.5、間隔×1.5で設定。Update が攻撃待ちと表示残りを秒単位で進める。AttackNearest の対象と命中列は呼び出し内だけ保持。撃破位置は当該フレームの値。VisibleBeam は命中位置と経過秒数を0.14秒の表示中だけ値で渡す|
|Play 内の CombatDrops・ExperienceDrops|区間内のアイテムと経験値粒を所有。CombatDrops は有効時だけ生成し、基底シーンの衝突管理器を借用。回収済み経験値は TakeExperience で一度だけ遠征の成長へ移す|
|Play 内の ExpeditionState|遠征成長を所有。LevelUp は下位 Play が残る Pop まで借用。シーン生成ラムダの this を非同期に持ち出さない|
|MovingBase|区間内の実HP・最大HP・納品素材を変更。Snapshot が境界値へコピーし、Relay が次の出発確定で購入と進入回復を反映。予約盾は区間開始時に消費|
|SceneBase → ObjectManager|unique_ptr で管理器を所有。AddObject は渡された実体を shared_ptr で保持。Play の Player と MovingBase は途中削除しない前提の借用。Player の Move は ComponentManager が保持|
|EnemySpawner と BossEncounter|通常敵の最後の共有参照が外れるとプール枠を返す。タグ検索結果のコピーも寿命を延ばす。演出には座標や弱参照を使う。ボスは撃破判定用に強参照を保持し、生成失敗時にHPを読まない|
|AssetManager|登録したアセットを所有。Graph が画像ハンドルを解放する。Play は重複解放しない。ボスの MotionClip はアプリ寿命の定義を借用する|

分離時は Play に順序と遷移判断を残す。登録、選択、回収、生成のタイミングが変わる場合は [開発運用](DevelopmentWorkflow.md) に従い影響と検証結果を記録する。
