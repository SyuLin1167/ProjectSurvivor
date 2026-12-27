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
4. UpdateRewards は CombatDrops の既存品回収と ExperienceDrops の移動・回収を先に行う。新規分の即時回収を避け、抽選順を保つため、迎撃の撃破位置 → Player の TakeKillPositions（列を一度だけ消費）の順に各位置で経験値追加・戦利品抽選を行い、回収済みの経験値だけを成長へ反映する。経験値反映後の RequestLevelUp は再適用フラグを立てて CmdPush を予約する。移動と生成の時間がずれないよう、探索拾得と生成まで済ませてから返す。どちらの経路でも画面生成時に未補正の基礎射程と現在の経路倍率を別々に渡す。
5. MovingBase は衝突 Step の接触通知で運搬分を納品し、最終区間では探索後の初回帰還だけ防御2回分を付与する。Play 後半の CheckPickup は未取得地点を処理する。この時点で拾った分は次回以降の接触まで運搬中となる。
6. UpdateSpawnsAndCheckFailure は最終区間の終点では通常生成を止めて BossEncounter.Start を呼ぶ。開始済みなら再生成しない。既存敵は残る。生成失敗時は予約した Push より失敗待機が優先。それ以外の通常進行では EnemySpawner が更新済みカメラを使う。

描画順はオブジェクト → 迎撃 → HUD値・表示矩形の計算 → 戦利品 → 経験値 → PlayHud → ボス／失敗表示 → 成長・区間 → ブースト → 探索。論理当たり判定と画像の表示範囲を区別する。

### 描画の分担（R3-02）

- Play::Draw が上記の重ね順を決める。DrawInterceptor は残秒が正の間だけ、車体中心と命中位置を画面座標へ変換する。攻撃・残秒の更新は UpdateInterceptor に残す。
- PrepareHud は MakeHudValues と車体の表示矩形を組み合わせ、PlayHud::SetValues に渡す。最寄り敵は表示時だけ差分座標を取得する。HPバーの追従・画面外への対応は既存の PlayHud::Draw が担う。
- DrawBossStatus は遭遇前のパネルを省き、生成失敗時はHPを読まず空の値を渡す。DrawExpeditionStatus は成長・区間について同フレームの表示値を渡す。名前の借用は呼び出し中に限る。
- [UI.PlayHud](../ProjectName/code/UI/PlayHud/PlayHud.ixx) の DrawInterceptorBeam、DrawBossPanel、DrawExpeditionStatus が描画する。これらは Play を参照せず、敵や遠征状態を保持しない。

## プレイヤー能力の計算と参照

[ProgressionState](../ProjectName/code/Progression/ProgressionState.ixx) が遠征内の取得段階を保持する。Multiplier は段階ごとの増分表から倍率を求める。以下の計算は基礎値を入力とし、前回の実効値を入力に戻さない。経路倍率は現在の MapNode から渡し、成長に保存しない。

|能力・単位|基礎値の定義|計算と利用先|
|---|---|---|
|攻撃力（HP/体）|PlayerAttackConfig.Damage|Damage で基礎×成長×区間。Player::AttackDamage が攻撃アイテム有効時だけ最後に1.5倍。BoostAttack で10秒に設定し、UpdateAutoAttack が攻撃判定前に残り秒数を減らす|
|攻撃間隔（秒）|PlayerAttackConfig.Interval|AttackInterval で基礎÷攻撃速度倍率。Player は現在の残り時間と新間隔の小さい方を採用し、即時の追加攻撃を防ぐ|
|射程（u）|PlayerAttackConfig.Range|AttackRange で基礎×成長×区間の順に計算。AttackNearest は境界を含める。表示でも乗算順を変えない|
|同時対象（体）|基礎1体|TargetCount は1＋取得段階、最大3体。AttackNearest が同一攻撃内の重複を除外する|
|移動速度（u/秒）|StageConfig.PlayerSpeed|MoveSpeed で基礎×成長。Player::ApplyProgression が両軸の値と MoveWithKey::SetSpeed を同期する|
|経験値吸引半径（u）|ExperienceDrops::MagnetRadius|MagnetRadius で基礎×成長。Play::ApplyGrowth が区間内の ExperienceDrops に設定。取得判定半径は変更しない|

[LevelUp](../ProjectName/code/Scene/LevelUp/LevelUp.cpp) は提示された候補だけを一段上げて仮計算する。射程と対象数には戦闘と同じ関数を使い、残り4種は成長倍率を基礎値比で表示する。攻撃速度の表示は間隔の除数であり、区間効果・一時ブーストを含めない。選択確定時の Select だけが段階と保留数を更新し、全選択後に Play が適用する。候補順と上限除外は Choices に残す。段階表と上限定数を共有し、除算や体数を一律の倍率に変換するテンプレートは使わない。

[Player](../ProjectName/code/Object/Character/Player/Player.ixx) の Size と MoveSpeed は読み取り用に値を返す。PlayerData は Player が所有し、外部から変更しない。迎撃は引き続き初期攻撃設定から独立に計算する。

## 区間境界と中継購入

1. 新規出発・Retry では ExpeditionState が選択依頼の初期HPと最大HPから始まる。継続時は前区間の Snapshot に出発決済と進入回復を適用した値を使う。
2. Play の生成時に ExpeditionState::TakeCaravanStart が CaravanStart を組み立て、予約防御回数を一度だけ取り出して予約をゼロにする。区間番号・終端判定・地点補正は現ノードから、駆動倍率・魔導段階は遠征強化から導く。MovingBase は構築時だけ入力を借り、区間中に遠征値を参照しない。
3. 区間中は MovingBase の値が正本。Play::Snapshot は遠征値をコピーし、MovingBase::CarryOver の CaravanCarry（現在HP、最大HP、納品済み素材）で境界値を更新する。未納品の運搬分、地点フラグ、一時防御の残り、魔導防御の再付与タイマーは次区間に渡さない。経路倍率も成長値に書き込まない。
4. Relay は経路と購入候補を一つずつ仮選択する。ExpeditionState::Quote は固定費用表から PurchaseQuote（名称、費用、決済後残高、不可理由）を返す。上限を素材不足より優先し、不可時は残高を決済に使わない。ボタン、費用、選択後残高の表示はこの見積もりを参照する。将来段階別費用にする場合も価格の算出箇所は Quote に限定する。
5. Relay::Continue は選択済みで出発前の場合だけ遠征値をコピーする。Advance が接続・生存を検査し、見積もりを再取得して購入可能ならその残高を採用する。温存は費用ゼロ。装甲購入は最大HPだけを増やし、その後で進入回復を新上限まで適用する。読み込み背景の Relay が保持する値は変えない。

## 値の変更責務と寿命

|所有者・保持者|境界と失効条件|
|---|---|
|CampaignSession|クリア済み依頼を保存する。遠征の途中状態は保存しない|
|Play 内の Interceptor|区間ごとに初期射程×0.6、威力×0.5、間隔×1.5で設定。Update が攻撃待ちと表示残りを秒単位で進める。AttackNearest の対象と命中列は呼び出し内だけ保持。撃破位置は当該フレームの値。VisibleBeam は命中位置と経過秒数を0.14秒の表示中だけ値で渡す|
|Play 内の CombatDrops・ExperienceDrops|区間内のアイテムと経験値粒を所有。CombatDrops は有効時だけ生成し、基底シーンの衝突管理器を借用。回収済み経験値は TakeExperience で一度だけ遠征の成長へ移す|
|Play 内の ExpeditionState|遠征成長を所有。LevelUp は下位 Play が残る Pop まで借用。シーン生成ラムダの this を非同期に持ち出さない|
|MovingBase|区間中の実HP・納品素材・運搬・防御残数を更新。最大HPは区間内で固定|
|ExpeditionState|区間境界のHPと素材、装甲・魔導・迎撃・駆動の遠征強化を保持。Advance で決済。内包する ProgressionState がプレイヤー成長を管理|
|Relay|経路と購入候補の仮選択を所有。見積もりは値で取得し、名称と不可理由は静的文字列を借用|
|SceneBase → ObjectManager|unique_ptr で管理器を所有。AddObject は渡された実体を shared_ptr で保持。Play の Player と MovingBase は途中削除しない前提の借用。Player の Move は ComponentManager が保持|
|EnemySpawner と BossEncounter|通常敵の最後の共有参照が外れるとプール枠を返す。タグ検索結果のコピーも寿命を延ばす。演出には座標や弱参照を使う。ボスは撃破判定用に強参照を保持し、生成失敗時にHPを読まない|
|AssetManager|登録したアセットを所有。Graph が画像ハンドルを解放する。Play は重複解放しない。ボスの MotionClip はアプリ寿命の定義を借用する|

分離時は Play に順序と遷移判断を残す。登録、選択、回収、生成のタイミングが変わる場合は [開発運用](DevelopmentWorkflow.md) に従い影響と検証結果を記録する。
