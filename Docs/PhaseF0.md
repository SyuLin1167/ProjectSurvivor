# Phase F0-01〜03　野営地・恒久成長・共通UIの設計案

[Issue #174](https://github.com/SyuLin1167/ProjectSurvivor/issues/174) ｜ 調査基準 main `b9f7de4775754056b037bbe4e5fef251e5eeae13`（#173 統合後）

レビュー用。現行仕様は [GameDesign](GameDesign.md)、実装と寿命は [Architecture](Architecture.md) に従う。以下の「現行」はR3〜R6の記録と対象ソースを照合した結果。「決定」はF-DEC、「提案」は承認前の案。保存例も含めて製品には未適用。

## 1　F0-01 現行の再利用範囲

### UIと入力

|根拠|現行の責務・制約|再利用・改善候補|
|---|---|---|
|[SceneManager](../ProjectName/code/Scene/SceneManager/SceneManager.cpp) Update・Draw、[MouseStatus](../ProjectName/include/MyLib/MouseStatus/MouseStatus.cpp)|フレームごとにKeyStatusとマウスを更新。非アクティブ・dt≦0ではシーン更新を止める。GetMousePoint と GetMouseInput から左中右の押下端・保持・解放端・非押下を生成|毎フレーム一度の取得を維持。別のClickStatusにも同種処理があるがUI用に二重取得しない。復帰時の押下持ち越しを遮断|
|[Button](../ProjectName/code/UI/Button/Button.cpp) Update / OnClick / OnReleased、[UIBase](../ProjectName/code/UI/UIBase/UIBase.ixx)|ButtonDefをコピーして保持。表示かつ有効で矩形内なら毎フレームhover、左押下でonClicked、押下済みかつ内側解放でonReleased。無効化時に押下を解除。非表示時は更新・描画を省き、無効時は灰色|外で解放するとOnReleasedを通らず押下が残り得る。非表示時も捕捉解除を明示。Rectの位置・寸法をUpdate時しか同期しないため、初回描画や移動直後は同じレイアウト値を参照させる|
|[UIManager](../ProjectName/code/UI/UIManager/UIManager.ixx) Create / GetElement、[走査](../ProjectName/code/UI/UIManager/UIManager.cpp)|unique_ptrで所有。世代付きIDで取得。UpdateとDrawはunordered_mapを走査。表示順の契約がなく、各ボタンが同じ押下を個別に読める|登録管理を維持し、前後関係と入力配送だけを明示。GetElementの生ポインタは削除・Clear・シーン終了を越えて保持しない|
|[Rect](../ProjectName/include/MyLib/Shape/Rect.ixx)・[Circle](../ProjectName/include/MyLib/Shape/Circle.ixx) IsInside、[Window](../ProjectName/code/GameSystem/Window/Window.ixx)|両形状に点判定あり。既存ボタンは矩形。1920×1080で画面座標を直接使い、UI側の任意解像度変換はない|固定視点の野営地では戦闘CameraやColliderを使わない。将来の拡縮時は描画の余白を引き、描画倍率で一度だけ割る。余白外は無効。DxLib側で変換済みなら再変換しない|
|[MoveWithKey](../ProjectName/code/Component/Move/MoveWithKey/MoveWithKey.cpp)・Play|矢印/WASDの移動とRの中断。メニューはマウス中心。調査範囲でゲームパッドのUI操作経路は未確認|将来はフォーカス移動と決定を同じ確定処理に接続。F0では入力機器追加なし|

Title、QuestSelect、Relay、LevelUp、Resultで矩形・文字・色、ボタン生成、[this]による要求設定、有効化や連打防止が反復する。生成・見た目・入力競合だけを共通化し、解放条件・見積もり・成長選択は各機能に残す。Titleの確認UIを別管理する手法はモーダルの参考になる。

### シーン・設定・ゲームデータ

|現行の実装|再利用点と注意|
|---|---|
|[Title](../ProjectName/code/Scene/Title/Title.cpp) → [QuestSelect](../ProjectName/code/Scene/QuestSelect/QuestSelect.cpp)|新規・続行、確認、攻略記録の状態判定を維持。QuestSelectは既に独立。QuestCatalogの既知ID、前提クリア、選択、Startの検査を流用|
|[LoadingScene](../ProjectName/code/Scene/LoadingScene/LoadingScene.cpp) → [Play](../ProjectName/code/Scene/Play/Play.cpp)|Play::Startは依頼ID、Continueは遠征値を渡す。出発時に解放判定・成長・キャラバン設定を読み、区間ごとに生成条件を解決。読み込み中は旧シーンを共有保持。失敗時は保持先と構築結果によりTitleまたは終了|
|[Relay](../ProjectName/code/Scene/Relay/Relay.cpp)・[ExpeditionState](../ProjectName/code/Expedition/ExpeditionState.ixx)|SnapshotでHP・最大HP・納品分を反映。Relayで一品を仮選択、Quoteで費用・可否・残高を統一。ContinueでコピーにAdvanceを一度適用。装甲→経路回復。未納品分とシールド残数は破棄、予約は次区間開始時に一度消費|
|[StageState](../ProjectName/code/Scene/Play/StageState.ixx)・[Result](../ProjectName/code/Scene/Result/Result.cpp)|敗北→成功→中断。非最終成功はRelay、最終成功でPlayがRecordClear。Resultは終了値と遠征のコピーを表示。Retryは依頼IDから再出発し、終了時点へ復元しない|
|[ProgressionState](../ProjectName/code/Progression/ProgressionState.ixx)・[LevelUp](../ProjectName/code/Scene/LevelUp/LevelUp.cpp)|Lv上限99。XP、保留、取得段階を遠征内で保持。Choicesは選択数を起点に6種を巡回し上限済みを除き最大3件。Selectで再検査。通常の対象数は基礎1＋整数段階。射程は基礎×成長×経路、間隔は基礎÷速度倍率。表示の仮計算、残り時間短縮、一時効果の順序を維持|
|[設定ディレクトリ](../ProjectName/resources/data)・[EnemySpawner](../ProjectName/code/Object/EnemySpawner/EnemySpawner.ixx)|ProgressionConfig.json、CaravanUpgradeConfig.json、EnemyConfig.json、EnemySpawnConfig.json、Quests/*.jsonを継続。LoadConfigと型別FromJsonで検証。CSVはCsvIOとTileColliderの経路がある。現行の遠征・保存にCSVを追加する理由はない|

現行は巡礼者の護送（HP120）攻略後に魔導物資の緊急輸送（HP80、第3区間から突進型）を解放。両依頼とも画面外生成上限12。基礎limit 8 → 依頼 → 5区間の波 → 経路 → 検証。安全10、危険12、旧道は周期0.85倍。20秒未満は区間順に6/7/8/9/10、20秒以上45秒未満は8/9/10/11/12と最終上限の小さい方、以降は最終上限。画面外設定で受理する10/12/20と実際の配布値を区別する。classicは6〜12。

両依頼のdestinationIdはroad。[QuestConfig](../ProjectName/code/Quest/QuestConfig.ixx) の読込検証もroadだけを受理する。野営地での行先選択とRelayの区間経路選択は別の判断になる。新マップの追加には選択画面に加えてこの検証と経路定義の対応付けが必要。

**提案**　依頼IDとマップIDは選択時に組合せを検証する。原則は依頼定義から許可マップと難易度設定を解決し、旧定義は現行の経路構成を使う。追加の敵能力補正は区間開始時のEnemyConfigのコピーに一度だけ適用する候補。既存の敵編成・上限・プール検証を通し、Spawnerに依頼ID分岐を持たせない。補正数値は未定。

## 2　F-DEC-03・04 シーン案

決定した構成要素を下図に配置した。添付図の矢印はテキスト化で失われていたため、戻り先とRetryの線は提案。MissionSelectは当面QuestSelectを拡張した画面の役割名とする。

```mermaid
flowchart LR
  T[Title] -->|新規・続行| B[BaseCamp]
  B -->|地図机| M[MissionSelect]
  M -->|戻る| B
  B -->|魔導キャラバン| C[CaravanUpgrade]
  C -->|戻る| B
  B -->|護衛者| P[PlayerStatus]
  P -->|閉じる| B
  M -->|出発| L[LoadingScene]
  L --> G[Play]
  G -->|区間成功| R[Relay]
  R -->|次区間| L
  G -->|最終成功・敗北| E[Result]
  E -->|精算後・帰還| B
  E -->|Retry| L
  G -->|強化保留| U[LevelUp]
  U -->|選択| G
  G -->|中断・現行| T
  B -->|タイトルへ| T
```

- **決定**　BaseCampは静かな固定近景。マウスで地図机、魔導キャラバン、護衛者を選択。自由移動、戦闘、制限時間、戦闘HUDなし。**提案**　背景→対象→選択強調→説明→最上位ウィンドウの順。護衛者は表示専用モーダル、専用強化画面は独立シーン。開いている間は背面入力を止める。
- SceneManagerは最上位Update→描画→ChangeScene。CmdReplaceは次を構築してから旧トップをpopし、新トップをInitする。共有参照が残ると実際の破棄は遅れる。デストラクタで報酬を付与しない。通常の画面切替にはCmdReplace、下層を保持するLevelUpには既存CmdPush/Popを使う。
- TitleからはAppCtxのCampaignSessionを維持。選択画面はIDと読取専用の進捗を使い、出発確定時に再検証する。Loadingの構築関数はID・遠征値を値捕捉。レベル選択先の借用は下層Playの生存中だけ。失敗時は報酬を付けない。野営地への復帰経路が決まるまで現行の中断・失敗経路を維持する。

## 3　F0-02 データ寿命と成長

|寿命|所有者・変更者（提案）|入出力と破棄|
|---|---|---|
|恒久|AppCtx → [CampaignSession](../ProjectName/code/Campaign/CampaignSession.cpp) → [CampaignProgress](../ProjectName/code/Campaign/CampaignProgress.ixx)。PlayerProfileは必要なら内部の値型|成長累計、恒久強化、素材残高、攻略ID、精算識別。変更は初期化、検証済みロード、精算、購入のみ。画面はconst参照または表示用コピー。解放は前提IDから導出し二重保存しない|
|遠征|ExpeditionStateが出発時の恒久値・設定を値で固定。ProgressionStateがLv、XP、保留、取得段階、レアスキルを変更。Relayは選択のみ|HP・最大HP・納品残高・遠征強化・現在ノードを継承。区間中の実値はMovingBaseだけが変更。Snapshotで回収し、次のCaravanStartで予約を消費。Retryは新規遠征|
|区間|PlayとObjectManager、StageState、MovingBase、EnemySpawner、BossEncounter|StageStateは距離・終了判定を維持。敵や探索地点を集約し直さない。未納品分、経路効果、残シールド、再付与待ち、ブースト、攻撃残り時間、演出は区間で破棄。画面・コールバック・ハンドルを保存しない|

### F-DEC-01 プレイヤー

**決定**　依頼完了後、攻撃力・攻撃速度・射程・移動速度・吸引範囲の獲得上昇分は全量継承。Lv.1、XP初期値、攻撃弾数初期値に戻し、遠征限定レアスキルは破棄。上限・増分・出現率は未定。

**提案**　恒久値は5種の獲得済み上昇量を基礎値に対する加算率として保存する。段階だけの保存では調整後に過去の獲得分も変わる。実効値の保存では経路・ブーストが混入する。累計率の固定小数点表現と丸め単位は数値設計時に決める。現行の計算順・浮動小数点境界を維持する試験を先に用意する。

1. 新規遠征は恒久累計 P をコピーし、今回の通常取得分 D をゼロにする。通常の倍率案は 1 + P + D。恒久ゼロでは既存式に一致させる。速度強化は間隔を倍率で割り、対象数は整数で別計算。射程は成長後に経路を掛ける。レア効果の挿入位置は各効果決定後に定義する。
2. Playerの適用、LevelUpの仮計算、PlayerStatusの表示で同じ計算を使い、表示だけでは取得しない。ChoicesとSelectで同じ上限を参照。全候補除外時に保留が解消できない設計は不可。攻撃間隔下限、速度と衝突、射程境界、吸引範囲の安全域は恒久値込みで検証する。
3. 精算対象は遠征の取得履歴から算出したDの5種だけ。次回Pは今回P＋D。区間通過でPを書き換えない。上限を導入する場合は全量継承との矛盾を避けるため取得可否の時点で統括判断を反映する。レアスキルは安定IDと遠征内状態で管理し、通常成長や保存値へ混ぜない。

### F-DEC-02 キャラバン

**決定**　Relayの遠征購入を維持し、完了時の残存素材を恒久強化に利用する。専用画面で基本性能を上げる。迎撃などの有効化は遠征購入による。費用・効果・上限は未定。

**提案**　恒久残高と遠征納品分を別の値にする。完了時に未使用の納品分だけを振替。区間ごとの加算や持ち込み消費はしない。専用画面では恒久段階に対する見積もりを作り、確定時に残高・段階を再検査して同時保存する。RelayのQuoteの考え方を再利用し、別財布の決済は分ける。

出発時に基本設定と恒久段階から遠征用の性能を解決し、遠征の購入フラグで有効化する。迎撃は現行の初期攻撃性能を基準とし、プレイヤー恒久成長との連動は未決。装甲の現在HP直接回復なし、魔導→一時→HPの防御順、再付与解放と段階上限の区別、最終探索帰還報酬の独立を維持する。

### 単一セーブと精算の提案

**現行**　FOLDERID_LocalAppData 配下の `ProjectSurvivor/campaign.json`。v1はversionとclearedQuests。既知IDと重複を検証し、保存失敗時のdirty状態を再ロードで消さない。RecordClearは初回の集合追加に適するが、同一依頼の再攻略報酬を識別できない。

**提案**　同じ場所の単一JSONを拡張。次はv2候補の初期形。キーは例で、設定値・価格・レア確率は含めない。

```json
{
  "version": 2,
  "clearedQuests": [],
  "playerGains": { "damage": 0, "attackSpeed": 0, "range": 0, "movement": 0, "magnet": 0 },
  "caravanRanks": {},
  "materials": 0,
  "lastSettledRun": 0
}
```

- **読込**　初回・不存在はMissingとして続行を無効化し、新規開始時に初期値の保存成功後だけ野営地へ。既存データの初期化は確認を維持。v1は検証後に攻略IDを保持し新規項目を初期化。元ファイルを退避し、明示した移行手順でのみ書き換える。将来版はUnsupportedとして上書き禁止。変更は版ごとの変換に閉じ、旧ID廃止時は対応表を別途審査する。
- **検証と復旧**　必須キー・型・既知ID・重複・非負整数・上限・加算前の桁あふれを検査。不正JSONとI/O障害を区別する。直前の正常版だけを同じ場所の.bakへ退避する案。破損時は現物を保全し、検証済みバックアップの復元を確認する。不存在でも退避版があれば復旧を案内。未確定の.tmpを自動採用しない。新規開始後に旧プロフィールのバックアップを混用しない。
- **書込**　既存の同一ディレクトリ.tmp、全バイト確認、FlushFileBuffers、CloseHandle、MoveFileExWの置換・書き抜けを再利用。旧版退避や置換の失敗は確定失敗とする。置換確認まで既存の確定値を変更しない。新規、移行確定、依頼完了、恒久購入で保存。遠征途中の再開・毎フレーム保存は対象外とする案。
- **一度だけの精算**　単一進行・単一書込者を前提とする。ロード時は永続化した最終確定番号からセッションの発番を開始。出発ごとに単調増加するrunIdを予約し、区間継続では同じ番号を維持。現在の依頼と有効なrunIdの一致、最終成功、最終確定番号より新しいことを検査する。中断・敗北では番号を失効させる案。未完了ランの復元を行わず、プロセス再起動時には旧コマンドも復元しない。
- **確定点**　Playの最終成功分岐でSnapshotから依頼ID、runId、今回の5種増分、残高を一度だけ値化。現行RecordClear単独保存を、攻略ID・累計・素材・最終確定番号を含む一つの候補の保存へ置き換える。保存成功で確定値を公開し、Resultは受領済み結果を表示するだけ。同じ番号の再通知は再加算しない。同じ依頼の新しい攻略は別番号として識別する。
- **失敗とRetry**　失敗時は候補を保持し、Resultの保存再試行は同じ候補を再書込。再計算や追加購入・再出発を許さない案。保存前に強制終了した場合は前回確定値へ戻り当該報酬は未保存。置換後、画面遷移前の終了では確定番号も保存済み。ゲームのRetryは確定プロフィールと依頼IDから新番号・新遠征を作り、前の遠征残高や取得段階は再利用しない。成功後Retryの可否と再攻略報酬は要判断。

## 4　F0-03 共通UIの比較

|方式|利点|課題・判断|
|---|---|---|
|1　GameObject・Component|ワールド座標の対象、既存の更新と描画を利用可能|固定画面でもオブジェクト登録、カメラ、衝突とUIの優先順位を調整する必要がある。戦闘対象との連携が必要になるまで保留|
|2　独立UIクラス群|画面レイアウト・入力・フォーカスを一括設計できる|既存UIBase、UIManager、Buttonとの二重管理と移行期間が生じる。現段階では不採用|
|3　既存の軽量Button中心|既存の生成・所有・イベントを残し、入力の競合を管理器で一度解決できる|順序と捕捉の追加が必要。新画面で先行検証してから既存シーンへ段階適用する。**推奨**|

UIBase継承は表示要素としての共通契約に限定。Buttonが領域と通常・hover・押下・選択・無効の表示差を持ち、文字ボタンと野営地の絵を組み合わせる。UIManagerは順序・押下先・配送、各シーンは選択内容・購入・遷移判断を担当。選択は永続的な見た目、hoverは現在の位置として独立させる。

### 入力契約案

1. フレームの入力を一度読む。前面モーダルがあれば背面に配らない。世代付きIDの順序列を登録表に併設し、レイヤーと生成順で奥から描画、逆順にヒットテストする。ID再利用時は旧世代を除外。最前面の表示対象だけをhoverし、無効対象は背面クリックを遮る案。装飾は判定対象外。
2. 押下端で有効な対象を一つだけ捕捉。保持中は確定しない。外から押して中で離しても無効。解放端は領域外でも必ず捕捉を消し、同じID・世代・有効・表示・同じ最前面で内側解放した時だけ一度確定する。非表示、無効、破棄、モーダル変更、フォーカス喪失でも取消。
3. 遷移予約時に当該入力を消費し以降の要求を遮断。新シーン、Pop復帰、非アクティブ復帰時は一度全ボタンが離れるまで確定を抑止し、新たな押下端を待つ。旧Buttonの個別ポーリングと新配送を同じ要素に二重適用しない。
4. 走査中はIDとイベント種別のみを記録。走査後に生存と世代を再確認し、コールバックをローカルにコピーして発火。発火後は当該要素を再参照しない。Destroy・Clear・追加は配送終了まで保留し、削除予約対象の残イベントを無効化する。シーン終了時はキュー・捕捉を破棄。[this]は同一シーン所有の同期処理だけに限定し、別シーンや非同期処理へ渡さない。
5. 既存のSetOnClickedは押下、SetOnReleasedは確定として維持。例えば地図机は `button.SetOnReleased([this] { m_action = Action::MissionSelect; });` とし、シーンUpdate末尾で一つのCmdReplaceへ変換する。コールバックから直接SceneManagerを変更しない。
6. 必須は単一矩形。推奨の複数矩形は同じ対象のローカル矩形の和集合とし、重複部分でも1回だけ発火。ピクセルマスク、パッド操作、選択音・決定音は将来の拡張点。専用基底やイベントバスは追加しない。

## 5　実装候補とレビュー単位

以下は依存順の提案。各行を独立PRとし、製品変更時はx64 Debug・既存3本に加えて表の境界を検証する。パスは原則 ProjectName/code 配下。新規モジュールは project/project.vcxproj と filters への登録要否を確認する。

|順|変更候補|最小受入検証|
|---|---|---|
|F1-01 入力|UI/UIBase、Button、UIManager、Scene/SceneManager、Tests/BaseColliderTests.cpp|外解放、重なり、無効・非表示、コールバック中削除、ID再利用、押しっぱなし遷移、モーダル、既存画面の単発確定|
|F1-02 野営地|Scene/Title、BaseCamp（新規）、QuestSelect、Result、LoadingScene|新規と続行、机・護衛者・車両、戻る、戦闘停止、既存依頼の解放判定。未実装先は製品に露出させない|
|F2-01 保存|Campaign/CampaignProgress.ixx、CampaignSession.ixx/.cpp、Scene/Title、Tests/BaseColliderTests.cpp|専用保存先でv1移行・欠落・未来版・破損・退避／置換失敗・再起動。旧ファイル保全|
|F2-02 精算|CampaignSession、Expedition/ExpeditionState、Scene/Play、Result、Relay|同一結果を2回通知、保存失敗再試行、置換前後の終了、同依頼の新規攻略、敗北・中断・Retryでの重複なし|
|F3 プレイヤー|Progression/ProgressionState、Object/Character/Player、Scene/LevelUp・Play、野営地の表示|恒久ゼロで既存結果一致、5能力の全量継承、弾数・Lv・XP初期化、区間倍率非累積。レア抽選は別PR|
|F4 キャラバン|Expedition/CaravanUpgradeConfig、ExpeditionState、Scene/CaravanUpgrade（新規）、MovingBase、Playの迎撃|別財布、温存、上限・不足、購入再試行、遠征未購入時の無効、装甲→回復|
|F5 依頼・マップ|Quest/QuestCatalog・QuestConfig、ExpeditionMap、QuestSelect、EnemySpawner、resources/data/Quests|旧2依頼×5区間と経路補正の一致、無効な組合せ、上限・プール、未解放の出発拒否。数値変更は別承認|

実装決定後にのみGameDesign・Architecture・SpecificationDecisionsを更新する。実装前に設定追加の必要性を各PRで確認する。

### 統括判断が必要な点

- **F1**　元図の矢印、成功・敗北別の帰還先、成功後Retry、中断・読込失敗先、PlayerStatusのモーダル案、MissionSelectで依頼と地形を独立選択できる範囲。
- **F2**　依頼完了を最終成功に限定するか、敗北・中断・再攻略の継承と残素材、未保存時の移動制限・破棄、v1移行と退避復元の同意、遠征途中セーブの要否。
- **F3**　全量継承を表す累計率・精度、合成順、能力別安全上限と候補枯渇時の扱い、増分、レア抽選率・重複・通常候補との関係。
- **F4以降**　恒久強化対象と有効化条件、費用・効果・段階、迎撃の基準、素材上限、依頼別の敵補正と適用順。数値・新規素材・新規依頼は本資料で確定しない。
