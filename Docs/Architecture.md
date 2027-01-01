# システム構造・更新順・所有権

E5 終了時点（c20a7ac）の構造に R3-02 の描画分離と R3-03 の遷移整理を反映。根拠は [R1 調査 #141](https://github.com/SyuLin1167/ProjectSurvivor/issues/141)。段階的な分離後も以下の観測可能な順序を維持する。提案中のクラスを現存するものとして扱わない。

## シーンと設定

[SceneManager](../ProjectName/code/Scene/SceneManager/SceneManager.cpp) は入力更新 → 最上位シーンの Update → レイヤー描画 → ChangeScene の順。遷移要求を返したフレームも旧シーンを描く。

```text
Title → LoadingScene → BaseCamp ⇄ QuestSelect → LoadingScene → Play
BaseCamp → Title / QuestSelect の Back → LoadingScene → BaseCamp
Result → LoadingScene → BaseCamp（Camp）または同じ依頼の Play（Retry）
Play → LevelUp → Pop で同じ Play に復帰
Play → Relay → Advance → LoadingScene → 次区間の Play
Play → Result（最終成功・敗北） / Title（中断・生成失敗からの復帰）
```

### 野営地（F1-02）

[BaseCamp](../ProjectName/code/Scene/BaseCamp/BaseCamp.cpp) は出発前の固定画面。戦闘や遠征を生成せず、依頼別の開始HP・最大HPと護衛者の基礎攻撃設定を入場時に読む。依頼受注は QuestSelect、記録は CampaignSession のまま。

- Start は LoadingScene の DONE と RETURN_TITLE を指定。Graph の登録前は PendingGraphs、登録後は AssetManager 配下の Graph が所有し、退場時に画面専用の18キーを解除する。失敗時は失敗した読み込みキューを閉じてから Title を構築し、野営地の再読み込みを行わない。
- [配置](../ProjectName/resources/data/BaseCamp_Layout.json) の Layers を DrawOrder 順に、640×360 の同一原点から Nearest で描画する。DxLib の描画先に内接する16:9の左上を引き、内部解像度へ切り捨て変換。領域外を無効とし、HitRect の右下は含めない。UIManager には変換済みの入力コピーを渡す。
- 通常の矩形描画は使わず、Button のホバー結果と TooltipPosition から案内を表示。モーダル中はレイヤー1の閉じる操作のみ。F1-S04 の描画追加時も判定と配送を再利用できる。

[Play](../ProjectName/code/Scene/Play/Play.cpp) の Start は依頼解禁を確認し成長を新設、Continue は遠征状態を受け取る。Phase1Config は現役の世界設定。alphaCombat は敵構成・画像・戦利品にも影響する。登録後の Init はオブジェクト初期化、成長適用、カメラ更新、時間リセットの順。

## 敵生成設定の解決

Play の CreateSpawner が区間開始時に [EnemySpawnConfig.json](../ProjectName/resources/data/EnemySpawnConfig.json) と [EnemyConfig.json](../ProjectName/resources/data/EnemyConfig.json) を既存の JsonIO で読む。生成器は解決済みの値だけを保持し、更新中にファイルを参照しない。

1. [EnemySpawnConfig](../ProjectName/code/Object/EnemySpawner/EnemySpawner.ixx) が基本値と全区間の行を検査し、現在区間の行を取り出す。依頼で隠れる入力も先に検査する。
2. [QuestConfig](../ProjectName/code/Quest/QuestConfig.ixx) が出発時の [Pilgrim](../ProjectName/resources/data/Quests/Pilgrim.json) または [Cargo](../ProjectName/resources/data/Quests/Cargo.json) の enemySpawn を反映する。mode、interval は省略時に継承。offscreen 指定時は旧比較設定を解除し、limit は指定値または12。両依頼とも offscreen・12体。敵種順は enemyRosters、個体性能と外見は EnemyConfig と alphaTypes が担当する。
3. offscreen のときだけ sectionWaves の行を周期・生成数・段階上限に使う。[ExpeditionState](../ProjectName/code/Expedition/ExpeditionState.ixx) は [Phase1Config](../ProjectName/resources/data/Phase1Config.json) の relaxedOpening（省略時 true）を第1区間に限定する。序盤緩和と段階時刻は全依頼で共通のため、別の区間設定を増やさない。
4. [現在ノード](../ProjectName/code/Expedition/ExpeditionMap.ixx) が画面外生成の最終上限を指定した場合は置換する（安全10、危険12）。次回周期は基礎秒数 × 区間倍率 × 経路倍率（旧道0.85、通常1）。経路倍率は classic にも一度だけ掛ける。初回待機には掛けない。
5. 補正後の周期・上限を再検査し、EnemySpawner が offscreen では最終上限と同じ枠数、classic では12枠を確保する。生成時は予約期限で時間帯を選ぶ。境界通過で予約は取り直さず、上限・安全候補・空き枠で生成できない分は蓄積しない。

### 基本ファイルの項目

|項目|単位・許容値|配布値と省略時の扱い|
|---|---|---|
|interval|3～6秒。classic 固定周期|必須、4。offscreen では段階周期を使用|
|firstDelay / distance|初回2～5秒 / 固定距離または円環内半径384～640u|必須、3 / 480|
|limit|整数。classic 6～12、offscreen 10・12・20|必須、基本8。20は既存の対応範囲|
|mode / balanceSet|classic または offscreen / baseline または candidate|省略時 classic / baseline|
|candidate|旧比較用。health は20または30HP、stagedIntervals・randomDirections は真偽、seed は符号なし32ビット整数、stagedCount は真偽で省略時 false|選択時必須。配布は20・true・true・1901・false。stagedCount 有効時は従来のC1条件に限定|
|sectionWaves|マップ順の配列。全行必須。未対応キー、欠落、null、型違いは拒否|配列自体がない旧形式のみ下記5行を使用|

### 区間別の設定例と旧形式の既定値

|区間|periodScale（倍率）|groupStart（秒）|groupSize（体）|openingLimit（体）|middleLimit（体）|
|---|---:|---:|---:|---:|---:|
|1|1.00|45|2|6|8|
|2|0.96|44|2|7|9|
|3|0.92|43|2|8|10|
|4|0.88|42|2|9|11|
|5|0.84|41|2|10|12|

第2区間の1行は次の形式。変更は同区間を使う全依頼の次回読込から有効になる。

~~~json
{ "periodScale": 0.96, "groupStart": 44, "groupSize": 2, "openingLimit": 7, "middleLimit": 9 }
~~~

- 20秒未満は2.5秒（緩和中2.9秒）、20秒以上45秒未満は2秒、以降1.5秒。周期倍率は有限で、基礎周期1.5～2.9秒に掛けた値と経路補正後の周期が1/120秒～60秒に収まること。これは120fpsの1フレームと通常区間長を基準にした入力検査で、値の丸めは行わない。
- groupStart は有限な0～60秒。期限が到達する前は1体、以後は groupSize（整数1～2体）まで。段階上限の切替とは独立する。
- 序盤・中盤上限は整数で 1 ≤ openingLimit ≤ middleLimit ≤ 20。実際は最終上限との小さい方を使う。第5区間の安全ルートなら中盤12体の指定でも10体まで。45秒以降は最終上限のみ。
- 今後依頼別に変える場合は QuestConfig で対象行の選択・差分検査を行い、同じ経路解決へ渡す。敵能力補正も別途、個体設定の解決時に検討する。現時点で依頼別の区間表や能力補正キーは追加していない。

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

## プレイヤー成長設定

新規遠征（Retry を含む）の Play が [ProgressionConfig.json](../ProjectName/resources/data/ProgressionConfig.json) を読み、progression::Config::FromJson で検証する。ExpeditionState 内の ProgressionState が設定と実際の取得段階を別々に所有する。Snapshot → Relay → 次区間では両方を値で引き継ぎ、再読込しない。設定の変更は次の新規遠征から反映する。

requiredXp は従来どおり4個の整数（各1～1000000）。xpIncreasePerLevel は0～1000000の整数で省略時1。upgrades は以下のキーを持つオブジェクト。オブジェクト全体または個別キーがなければ移行前 a86b29d の値を使う。明示した null、型違い、非有限値、未知のキーはエラーとする。配列順や日本語表示名には依存しない。

|upgrades 内のキー|配布値・既定値|許容範囲と用途|
|---|---:|---|
|damageStep|0.20|0.01～1。威力倍率の1段階分|
|attackSpeedStep|0.15|0.01～47/98。攻撃間隔の除数に加算|
|movementStep|0.10|0.01～1。移動速度倍率の1段階分|
|magnetStep|0.25|0.01～1。経験値吸引半径倍率の1段階分|
|targetMaxRank|2|整数1～2。基礎1体に加算、最大3体|
|rangeStep|0.20|0.01～0.20。射程倍率の1段階分|
|rangeMaxRank|3|整数1～3。経路適用前に最大1.6倍|

増分は比率で、0.20 は1段階につき基礎の20%分。1%を最小とし、1段階の増加を基礎1個分までに抑える。レベル99までの98回をすべて同一強化に使っても倍率は99以下。攻撃速度は基礎間隔の最小0.4秒を使い、0.4 ÷ (1 + 98 × 増分) ≥ 1/120 秒を満たす範囲に限定する。弾数と射程は既存の上限を超えない。これらは入力制約であり、範囲外の設定を丸めて採用しない。

## プレイヤー能力の計算と参照

[ProgressionState](../ProjectName/code/Progression/ProgressionState.ixx) が遠征内の取得段階を保持する。Multiplier は設定した増分と取得段階から 1＋増分×段階 を求める。以下の計算は基礎値を入力とし、前回の実効値を入力に戻さない。経路倍率は現在の MapNode から渡し、成長に保存しない。

|能力・単位|基礎値の定義|計算と利用先|
|---|---|---|
|攻撃力（HP/体）|PlayerAttackConfig.Damage|Damage で基礎×成長×区間。Player::AttackDamage が攻撃アイテム有効時だけ最後に1.5倍。BoostAttack で10秒に設定し、UpdateAutoAttack が攻撃判定前に残り秒数を減らす|
|攻撃間隔（秒）|PlayerAttackConfig.Interval|AttackInterval で基礎÷攻撃速度倍率。Player は現在の残り時間と新間隔の小さい方を採用し、即時の追加攻撃を防ぐ|
|射程（u）|PlayerAttackConfig.Range|AttackRange で基礎×成長×区間の順に計算。AttackNearest は境界を含める。表示でも乗算順を変えない|
|同時対象（体）|基礎1体|TargetCount は1＋取得段階、最大3体。AttackNearest が同一攻撃内の重複を除外する|
|移動速度（u/秒）|StageConfig.PlayerSpeed|MoveSpeed で基礎×成長。Player::ApplyProgression が両軸の値と MoveWithKey::SetSpeed を同期する|
|経験値吸引半径（u）|ExperienceDrops::MagnetRadius|MagnetRadius で基礎×成長。Play::ApplyGrowth が区間内の ExperienceDrops に設定。取得判定半径は変更しない|

[LevelUp](../ProjectName/code/Scene/LevelUp/LevelUp.cpp) は提示された候補だけを一段上げて仮計算する。射程と対象数には戦闘と同じ関数を使い、残り4種は成長倍率を基礎値比で表示する。攻撃速度の表示は間隔の除数であり、区間効果・一時ブーストを含めない。選択確定時の Select だけが段階と保留数を更新し、全選択後に Play が適用する。候補順と上限除外は Choices に残す。RankLimit は候補除外、仮段階、最大段階表示で同じ設定を参照する。除算や体数を一律の倍率に変換するテンプレートは使わない。

[Player](../ProjectName/code/Object/Character/Player/Player.ixx) の Size と MoveSpeed は読み取り用に値を返す。PlayerData は Player が所有し、外部から変更しない。迎撃は引き続き初期攻撃設定から独立に計算する。

## キャラバン強化の設定

新規出発・Retry で [Play](../ProjectName/code/Scene/Play/Play.cpp) が [CaravanUpgradeConfig.json](../ProjectName/resources/data/CaravanUpgradeConfig.json) を既存の LoadConfig で読み、[CaravanUpgradeConfig::FromJson](../ProjectName/code/Expedition/CaravanUpgradeConfig.ixx) が全項目を検証する。ルートと各グループは表のキーだけを持つオブジェクト。省略、未知キー、null、真偽値、文字列、非有限値、範囲外は拒否する。ファイル欠落時も既存の読み込み失敗経路へ伝え、既定値に差し替えない。

### 移行前後の照合

移行前は main ea1a438 の ExpeditionState.ixx、MagicShield.ixx、Play.cpp を参照。費用は納品済み素材の個数。迎撃の3倍率以外は整数を必須とする。

|JSONのキー|移行前|配布値|許容範囲|
|---|---:|---:|---|
|shield.cost|1|1|1～9個|
|shield.hits|2|2|1～9回|
|armor.cost|2|2|1～9個|
|armor.bonusHp|20|20|1～100 HP/段階|
|armor.maxLevel|2|2|1～2段階|
|magic.cost|2|2|1～9個|
|magic.maxLevel|2|2|1～2段階|
|magic.startHits|1|1|1～capacity 回|
|magic.capacity|1|1|1～9回|
|magic.seconds|20|20|1～60秒|
|interceptor.cost|2|2|1～9個|
|interceptor.damageScale|0.5|0.5|0.1～1倍|
|interceptor.rangeScale|0.6|0.6|0.1～1倍|
|interceptor.intervalScale|1.5|1.5|0.1～10倍|
|drive.cost|2|2|1～9個|
|drive.bonusPercent|15|15|1～100%|

### 入力範囲の根拠

- 最後の中継までに温存できる最大素材は、現在の探索地点と旧道補正で2＋3＋2＋2＝9個。装甲・魔導は現行の2段階まで、迎撃・駆動は1段階固定。装甲は段階あたり100 HPまでとし、依頼HP上限1000に加えても最大1200に収める。
- 防御は車体表示で扱う個々の回数を一桁に限定し、開始回数が保持上限を超える設定を拒否する。待機は秒単位の表示に合わせて1秒以上、通常区間の基準時間60秒以下。短い区間や終盤の被弾では満了しない場合がある。
- 迎撃は初期性能の10%以上、威力と射程はプレイヤー初期値以内に限定する。間隔は初期0.4～0.8秒に対し0.04～8秒。30fpsでも最短間隔が1フレームを上回る。駆動は基礎80u/秒の2倍までとし、プレイヤー基礎速度240u/秒より低く保つ。これらは設定の受付範囲であり、調整後の難易度を保証するものではない。

### 寿命と適用先

- ExpeditionState が検証済み設定を値で保持する。Snapshot・Relay・次区間はこの値を引き継ぐ。Upgrades の参照は所有する遠征値が有効な間だけ借りる。更新・描画中の再読込はない。
- Relay は費用・購入可否・決済後残高を Quote から、説明の効果量を同じ遠征設定から得る。Advance が決済し、装甲は最大HPだけを増やした後に経路回復を行う。
- CaravanStart には一時防御の予約、魔導段階と MagicRules、駆動倍率をコピーする。MovingBase は魔導 → 一時 → 本体の順に被弾を処理する。魔導再付与は Lv.2 固定で、購入上限を1に下げても Lv.1 では解放しない。魔導を使い切った後、待機中の本体被弾で時計をリセットし、一時防御で防いだ場合は経過を維持する。満了時は保持上限まで補充し、次区間では開始回数に戻す。最終探索帰還は購入設定と独立して一度だけ2回分。
- Interception は初期攻撃値だけを入力とし、Play の迎撃が計算結果を保持する。成長・経路・一時ブーストは参照しない。
- project.vcxproj の CopyCaravanUpgradeConfig が出力先の resources/data に配置する。配布時は既存の resources 一式に含める。起動時の Execution による再コピーもあるため、開発時の調整は配布元JSONで行い、試験用変更は .verification 内に分離する。

## 区間境界と中継購入

1. 新規出発・Retry では ExpeditionState が選択依頼の初期HPと最大HPから始まる。継続時は前区間の Snapshot に出発決済と進入回復を適用した値を使う。
2. Play の生成時に ExpeditionState::TakeCaravanStart が CaravanStart を組み立て、予約防御回数を一度だけ取り出して予約をゼロにする。区間番号・終端判定・地点補正は現ノードから、駆動倍率・魔導段階は遠征強化から導く。MovingBase は構築時だけ入力を借り、区間中に遠征値を参照しない。
3. 区間中は MovingBase の値が正本。Play::Snapshot は遠征値をコピーし、MovingBase::CarryOver の CaravanCarry（現在HP、最大HP、納品済み素材）で境界値を更新する。未納品の運搬分、地点フラグ、一時防御の残り、魔導防御の再付与タイマーは次区間に渡さない。経路倍率も成長値に書き込まない。
4. Relay は経路と購入候補を一つずつ仮選択する。ExpeditionState::Quote は遠征設定の固定費用から PurchaseQuote（名称、費用、決済後残高、不可理由）を返す。上限を素材不足より優先し、不可時は残高を決済に使わない。ボタン、費用、選択後残高の表示はこの見積もりを参照する。将来段階別費用にする場合も価格の算出箇所は Quote が呼ぶ Cost に限定する。
5. Relay::Continue は選択済みで出発前の場合だけ遠征値をコピーする。Advance が接続・生存を検査し、見積もりを再取得して購入可能ならその残高を採用する。温存は費用ゼロ。装甲購入は最大HPだけを増やし、その後で進入回復を新上限まで適用する。読み込み背景の Relay が保持する値は変えない。

## 値の変更責務と寿命

|所有者・保持者|境界と失効条件|
|---|---|
|CampaignSession|クリア済み依頼を保存する。遠征の途中状態は保存しない|
|Play 内の Interceptor|区間ごとに初期射程・威力・間隔に遠征設定の倍率を適用。Update が攻撃待ちと表示残りを秒単位で進める。AttackNearest の対象と命中列は呼び出し内だけ保持。撃破位置は当該フレームの値。VisibleBeam は命中位置と経過秒数を0.14秒の表示中だけ値で渡す|
|Play 内の CombatDrops・ExperienceDrops|区間内のアイテムと経験値粒を所有。CombatDrops は有効時だけ生成し、基底シーンの衝突管理器を借用。回収済み経験値は TakeExperience で一度だけ遠征の成長へ移す|
|Play 内の ExpeditionState|遠征成長を所有。LevelUp は下位 Play が残る Pop まで借用。シーン生成ラムダの this を非同期に持ち出さない|
|MovingBase|区間中の実HP・納品素材・運搬・防御残数を更新。最大HPは区間内で固定|
|ExpeditionState|区間境界のHPと素材、装甲・魔導・迎撃・駆動の遠征強化を保持。Advance で決済。内包する ProgressionState がプレイヤー成長を管理|
|Relay|経路と購入候補の仮選択を所有。見積もりは値で取得し、名称と不可理由は静的文字列を借用|
|SceneBase → ObjectManager|unique_ptr で管理器を所有。AddObject は渡された実体を shared_ptr で保持。Play の Player と MovingBase は途中削除しない前提の借用。Player の Move は ComponentManager が保持|
|EnemySpawner と BossEncounter|通常敵の最後の共有参照が外れるとプール枠を返す。タグ検索結果のコピーも寿命を延ばす。演出には座標や弱参照を使う。ボスは撃破判定用に強参照を保持し、生成失敗時にHPを読まない|
|タグ・型検索|GetObjForTag は共有ポインタ列を値で返し、GetComponent は該当型の共有ポインタを返す。未登録なら空で、検索は登録を増やさない。管理器の const は登録表の読み取りを表し、個体の不変性は保証しない|
|借用の期限|GameObject の衝突管理器と Player の検索コールバックは ObjectManager を借用する。登録解除後も個体を保持できるが、シーン破棄前に外部の強参照を手放す。Player が Move を借用中は同型の差し替え・削除をしない|
|AssetManager|登録したアセットを所有。Graph が画像ハンドルを解放する。Play は重複解放しない。ボスの MotionClip はアプリ寿命の定義を借用する|

分離時は Play に順序と遷移判断を残す。登録、選択、回収、生成のタイミングが変わる場合は [開発運用](DevelopmentWorkflow.md) に従い影響と検証結果を記録する。

## 画像の登録と中断

Graph と DivisionGraph は通常画像1枚または分割全枠を [PendingGraphs](../ProjectName/code/Asset/PendingGraphs.h) に確保してから読み込みを開始する。同期呼び出しと LoadingContext のない呼び出しはその場で完了を確認する。非同期時の所有と実行順は次の通り。

1. LoadingScene がメインスレッドでシーンを構築し、Run 前に Loading::AddGraphTask へ完了確認と登録処理を渡す。両者は同じ一時所有を共有する。登録先は AppCtx の AssetManager が所有し、Loading より長く生存する。
2. GRAPH 段階の待機タスクはフラグだけを扱う。DxLib の画像操作は初期化したメインスレッドに限定する。LoadingScene は IsLoading 中も PumpMain を呼び続ける。完了待ちだけのループに置き換えない。
3. PumpMain は要求順に全枠の処理終了と結果を確認し、成功分をメインキューへ移す。後続の PumpMain で登録枠を確保して交換する。例外は読み込み失敗として通知し、遷移直前にも失敗を確認する。交換前は旧画像が有効で、交換後は一時所有側が旧画像を回収する。
4. Animation は画像キーと定義を保持する。GetAnim の配列は登録後から次の同名交換・削除までの借用。未登録時は null。フレーム数の自動決定は登録後に行う。
5. 中断時は Loading のキャンセル通知とワーカー終了待ちの後、未実行の確認・登録を実行せずに破棄する。一時所有の破棄時に WaitHandleASyncLoad で DxLib 内部の処理終了を待ち、有効な未登録分だけ DeleteGraph する。終了時は Execution がシーン、AppCtx の登録済みアセット、最後に Library の順で破棄する。DxLib_End 後まで画像を保持しない。

この経路は画像専用。音声やマップの登録処理には画像の所有規則を適用しない。

## 音声の寿命と非同期API

現行のゲームシーンには音声の登録・再生箇所はない。素材の配置だけでは登録されない。以下は [Sound](../ProjectName/code/Asset/Sound/Sound.cpp) を利用する際の契約。

- AssetManager::LoadAsync は対象の CreateHandleAsync を呼ぶ。DxLib の処理が非同期になるかは SetUseASyncLoadFlag と対象APIが決める。LoadingContext は呼び出しスレッドの登録先で、非同期フラグを切り替えない。
- LoadingScene はメインスレッドでフラグを有効にし、Context を作ってから次シーンを構築する。Run 前に画像と音声を予約し、GRAPH → SOUND の順に PumpMain で確認する。各段階のワーカーは同期だけを担当する。LoadingScene 破棄時はフラグを戻し Context を解放する。Context 外の CreateHandleAsync と同期の CreateHandle はその場で完了を待つ。フラグだけが有効でも呼び出し側には即時復帰しない。
- SE の LoadSoundMem と BGM の LoadBGM はともにサウンドハンドルを返す。PendingSound は新しい定義と番号を持ち、CheckHandleASyncLoad の完了と GetHandleASyncLoadResult の成功を確認する。同名予約は要求順に登録する。登録枠確保後に定義と番号を反映し、旧番号を回収する。失敗時は旧登録を保持する。
- メインスレッドの確認・登録処理だけが一時所有を共有する。中断時はワーカー終了後、未実行の予約を破棄し、WaitHandleASyncLoad 後も有効な番号だけ DeleteSoundMem する。DxLib が無効化した失敗分は再削除しない。
- AddSound のファイル省略は定義だけの更新。DeleteHandle は番号を -1 に戻して定義を残し、DeleteSound は項目も消す。GetSound の番号は交換・削除までの借用で、AudioSource は操作ごとに取得する。単発SEの複製は再生終了時にDxLibが削除し、再生または自動削除設定に失敗した場合は呼び出し側が回収する。
- 登録先の Sound は予約より長く生存させる。Execution 終了時はシーンと Loading を破棄してから AppCtx の AssetManager が登録済み音声を解放し、最後に Library が DxLib_End を呼ぶ。

## 共通UIと入力の寿命（F1-01）

SceneManager が MouseStatus に毎フレームの取得を依頼する。非アクティブ時と Replace・Push・Pop 時は入力世代を進め、復帰後に全ボタンが離れるまで配送を止める。休止中の UIManager も次の更新で世代差から捕捉を破棄する。

- シーンは操作中の UIManager だけを更新する。Title の確認画面のように管理器が別の場合も背面に入力を渡さない。単一管理器では SetModalLayer で操作可能な最下層を指定し、解除は std::nullopt を渡す。
- UIManager はレイヤー昇順、同層は生成順に描画する。逆順で最初に当たった Button だけが入力を受ける。無効は背面を遮り、非表示・透過は通す。Button は描画と判定で現在の位置・サイズを共有し、選択はホバーと独立して保持する。
- 押下で SetOnClicked、同じ世代の対象を捕捉したまま解放したときだけ SetOnReleased を呼ぶ。領域離脱、前面対象の交代、非表示、無効化、削除、モーダル変更で取消。走査後にコールバックをコピーして同期実行し、ホバー通知後も ID を再検査する。シーンを越えるイベントキューは持たず、購入や遷移はシーンが判断する。

## 野営地の環境層（F1-03 準備）

[BaseCamp_Animation.json](../ProjectName/resources/data/BaseCamp_Animation.json) は時間と差し替え元だけを定義する。DrawOrder・入力・ツールチップは v0.2 の配置を参照する。正式シート到着までは全層を静止画で表示する。

- frameMs は全層共通の正整数ミリ秒（1〜60000）。初期値100。各 frames は分割数（2〜256）。Flame・Firelight・CaravanLight・MapLight は16枚で1.6秒、Sparks・Core・TentLight は32枚で3.2秒。Flame と Firelight は同時に切り替え、同一枚数とする。明滅の位相差は原画のコマ順をそのまま使う。
- tracks の各IDに sheet がなければ Graph を使う。指定時は同名静止層を読み込まず、Animation 経由で DivisionGraph に登録する。例として sheet に {"file":"Flame.png","x":293,"y":194,"width":50,"height":61} を指定できる。数値は原画の不透明領域から求めた参考値で、正式版では素材担当の余白込みの値を使う。
- file は assets/BaseCamp/Sheets 直下の PNG 名。x,y は640×360内の左上、width,height は1コマの整数px。左上から横優先の等寸グリッドで端数・空きセルなし。シートの幅・高さと分割数をロード前に確認する。不一致・欠落は読み込み失敗として Title へ戻す。別形式の納品時は事前に照合する。
- Init 時点を起点に Draw ごとに一度だけ経過μsを求め、各層は整数除算と剰余でコマを選ぶ。フレーム落ち時は途中を飛ばし、モーダル中も時計は進む。非アクティブからの復帰時も経過時間を含む。非同期登録後の配列は描画中のみ借用し、退場時に DeleteAnim で定義と分割画像を解除する。オブジェクトの更新や個別の Animator は追加しない。
- UIInputTests.exe を構築してからリポジトリ直下で PowerShell 7 から [Tests/RunCampAnimationTests.ps1](../Tests/RunCampAnimationTests.ps1) を実行。静止・試験用格子・シート欠落を別コピーで実行する。背景画像を分割するため見た目は評価対象外。試験の MapLight は最前面の (0,200) に置いてパネル外の画素変化を確認する。正式素材の位置・外観・メモリ・動画は到着後に再検証する。
