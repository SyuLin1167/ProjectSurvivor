# A1 NORMAL / B1 RUNNER Run

ユーザー採用版：Eは追加指定画像へ差し替え（2026-12-06）、NE v01 / SE v02 / N・S v01は維持。
`originals/` は実行シートの元となる48px PNG40枚。実行用は方向ごとの48×48・8コマ横一列（384×48）。各コマ60ms、1周0.48秒。

Eの添付原画は `AshEnemyBasic_Run_E_Source.png`（1774×887、4列×2段）へ無加工で保存。
上段左→右、下段左→右を00〜07として、共通縮尺48/(1774/4)で最近傍サンプリングする。
各段の地面境界は原画y352/y792を出力y45へ合わせ、コマ別の体格補正や浮遊脚の接地補正は行わない。
半透明の縁はalpha128を境に0/255へ整理し、採用画素のRGBは再減色しない。Eの48px PNGはこの切り出し成果物であり、添付原画と同解像度ではない。
NE/SE/N/Sの32枚は提出PNGから変更なし。E旧版はGit履歴で保持する。

- 分割画像・フレーム数・周期：`Asset.EnemyIdle` の `runClips` / `MotionDefinition`。Enemyに固定枚数を置かない。
- W/NW/SWはE/NE/SEの水平反転。停止時は既存32px Idle。
- Run倍率は `idleScale × 32/48`。既定1.5のとき48px原本を1倍で描く。48pxをさらに1.5倍にはしない。
- Collider中心へキャンバス中心を合わせ、足元境界(24,45)はIdleの(16,30)と同じ位置になる。浮遊フレームの脚は下へ補正しない。
- 全キャンバスが既存VisualBounds内に収まるため、画面外生成・カリングの範囲とColliderは変更不要。
- 制作メモ内の比較表示倍率は実行用の設定として読み込まない。E/NE/SE/N/Sの原本画素はシートと一致検査済み。

旧Walk Eの制作原本とシートは保持するが、通常敵の移動表示にはRunを使う。他の敵・ボスは変更しない。

## B1 RUNNER（2026-12-06追加）

採用ZIPは `ProjectSurvivor_B1_Run_E_v01.zip` / `NE_v01.zip` / `SE_v01.zip` / `NS_v01.zip`。
各ZIPのProductionNotes.mdとAnimation.jsonを照合。全方向48×48・8枚・足元アンカー(24,45)。
E/NE/SEは各50ms・周期0.40秒、N/Sは各60ms・周期0.48秒。N/Sの周期を無断に他方向へ統一しない。
`runnerMotionClips`にこれらの値を保持し、A1と共通のMotionDefinition・Animator・倍率換算を使用する。

- `originals/EnemyRunner_Run_*.png` の40枚はZIP原本のまま保存し、SHA-256一致を確認。
- N同梱シートは個別PNGと全画素一致したため、そのまま採用。
- S同梱シートは個別PNGと2,936画素（うちalpha差2,393画素）が異なった。実行用SシートはAnimation.jsonの00〜07順に個別PNGを再結合。絵の再生成・減色・サイズ変更は行わない。
- E/NE/SEも個別PNGから横一列シートを生成。最終5シートの全画素が個別PNGと一致することを読み戻して確認。
- W/NW/SWは水平反転。B1 Idle原本は変更しない。48px原本を既定1倍で描き、32px Idle×1.5と領域・中心・足元が一致する。
- ZIPのdisplayScaleは比較資料の表示値であり、ゲームで再度1.5倍を掛けない。

B1追加による能力・AI・速度・生成条件の変更はない。N/Sへの方向変更で周期の速さは変わるが、周期内の位置は既存Animatorが引き継ぐ。足滑り・主観的な視認性はユーザー確認対象。

## 同仕様の移動モーションを追加する手順

48px・中心原点・N/NE/E/SE/S（8方向）またはN/E/S（4方向）原本＋左反転の同仕様では、原本と実行用シートを配置し、`Asset.EnemyIdle`の方向別MotionClip（枚数・周期）と`motionDefinitions`の敵種対応を追加する。読込とEnemy初期化はこの表を共用するため、Enemy・Animator・AssetManagerの変更は不要。Idle専用種は登録せず、既存Idleを維持する。

定義表は変更不可でアプリ全体の寿命を持つ。Enemyは初期化時だけRunの有無を確認し、定義を非所有参照する。フレーム更新時に敵種を検索し直さない。4/8方向の量子化は既存Idle定義を共有し、原本は方向キーで検索する。原点・画像サイズが異なる場合は別途検討する。

PR #96のAssetManager引数転送は共通APIの改善であり、B1追加の必須条件ではない。従来どおりAnimationのCreateHandleAsyncへ寸法を直接渡しても追加できる。現在のLoadAsync経路は維持し、この整理でAssetManagerへ変更は加えない。

## C1 HEAVY Walk（E v01 / N・S v02）

採用ZIPの原本24枚をoriginalsへ無加工で保持し、各方向8枚を384×48pxのシートへ結合。全画素と原本コピーのハッシュ一致を確認。N/E/Sのみ読み込み、WはEを反転する。Idle・能力・速度・Colliderは変更しない。

全方向の周期は800ms。各コマ120/100/80/100/120/100/80/100msを、20ms単位の時間比6/5/4/5/6/5/4/5として定義する。AnimationDef.frameSequenceで40個の時間tickを8枚の原本へ対応付ける。画像の重複作成・独自時計は不要で、既存Animatorが時間位相・停止/再開・方向変更を管理する。A1/B1の対応表は空で従来の均等再生を維持。

足元(24,45)、48px原本はidleScale×32/48で描画（既定1倍）。原本の最下端y=44は接地線y=45の直前のピクセルであり、中心位置をずらさない。新規素材のために実行時フォルダ名runを変更することは避け、内部の定義・API名はMotionへ整理した。

## D1 CHARGER Move / Charge v01

採用ZIP4件（Move E/NS、Charge E/NS）の原本48枚を無加工で保持。6つのAnimation.jsonと制作メモを照合し、各48×48px・二値alpha・8枚・足元(24,45)を確認。N/E/S各8枚を384×48pxシートへ結合し、原本コピーのSHA-256と全110,592画素一致を確認した。WはEの水平反転。

- Move: 各120ms、周期960ms（約8.33fps）。
- Charge: 各50ms、周期400ms（20fps）。

既存EnemyConfig::IsCharging(m_moveTime)の更新後の状態を表示に利用する。境界を跨ぐ移動量は既存TravelDistanceの積分のまま。実変位がない場合は突進時計の状態よりIdleを優先する。新AI状態・タイマーは追加しない。

方向だけの変更は位相を引き継ぐ。Move/Charge間では異なる歩容の混在を避けるため先頭00へ戻す。m_motionChargingは最後に選んだ表示の比較用で、AIを制御しない。再生成で初期化され、停止再開も先頭から始まる。

MotionClipのcharging指定で通常/突進素材を同じ登録表に置く。Enemyは敵種名による分岐を持たず、既存AIから得た状態で定義を選ぶ。Animator/Animation/AssetManagerの変更は不要。原点・倍率・能力・当たり判定・既存加速通知は維持する。
