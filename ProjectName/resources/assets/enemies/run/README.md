# A1 NORMAL / B1 RUNNER Run

ユーザー採用版：Eは追加指定画像へ差し替え（2026-12-06）、NE v01 / SE v02 / N・S v01は維持。
`originals/` は実行シートの元となる48px PNG40枚。実行用は方向ごとの48×48・8コマ横一列（384×48）。各コマ60ms、1周0.48秒。

Eの添付原画は `AshEnemyBasic_Run_E_Source.png`（1774×887、4列×2段）へ無加工で保存。
上段左→右、下段左→右を00〜07として、共通縮尺48/(1774/4)で最近傍サンプリングする。
各段の地面境界は原画y352/y792を出力y45へ合わせ、コマ別の体格補正や浮遊脚の接地補正は行わない。
半透明の縁はalpha128を境に0/255へ整理し、採用画素のRGBは再減色しない。Eの48px PNGはこの切り出し成果物であり、添付原画と同解像度ではない。
NE/SE/N/Sの32枚は提出PNGから変更なし。E旧版はGit履歴で保持する。

- 分割画像・フレーム数・周期：`Asset.EnemyIdle` の `runClips` / `RunDefinition`。Enemyに固定枚数を置かない。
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
`runnerRunClips`にこれらの値を保持し、A1と共通のRunDefinition・Animator・倍率換算を使用する。

- `originals/EnemyRunner_Run_*.png` の40枚はZIP原本のまま保存し、SHA-256一致を確認。
- N同梱シートは個別PNGと全画素一致したため、そのまま採用。
- S同梱シートは個別PNGと2,936画素（うちalpha差2,393画素）が異なった。実行用SシートはAnimation.jsonの00〜07順に個別PNGを再結合。絵の再生成・減色・サイズ変更は行わない。
- E/NE/SEも個別PNGから横一列シートを生成。最終5シートの全画素が個別PNGと一致することを読み戻して確認。
- W/NW/SWは水平反転。B1 Idle原本は変更しない。48px原本を既定1倍で描き、32px Idle×1.5と領域・中心・足元が一致する。
- ZIPのdisplayScaleは比較資料の表示値であり、ゲームで再度1.5倍を掛けない。

B1追加による能力・AI・速度・生成条件の変更はない。N/Sへの方向変更で周期の速さは変わるが、周期内の位置は既存Animatorが引き継ぐ。足滑り・主観的な視認性はユーザー確認対象。

## 同仕様のRunを追加する手順

48px・中心原点・N/NE/E/SE/S原本＋左反転の同仕様では、原本と実行用シートを配置し、`Asset.EnemyIdle`の方向別RunClip（枚数・周期）と`runDefinitions`の敵種対応を追加する。読込とEnemy初期化はこの表を共用するため、Enemy・Animator・AssetManagerの変更は不要。Idle専用種は登録せず、既存Idleを維持する。

定義表は変更不可でアプリ全体の寿命を持つ。Enemyは初期化時だけRunの有無を確認し、定義を非所有参照する。フレーム更新時に敵種を検索し直さない。今回の共通仕様と異なる方向構成・原点・画像サイズへの対応は別途検討する。

PR #96のAssetManager引数転送は共通APIの改善であり、B1追加の必須条件ではない。従来どおりAnimationのCreateHandleAsyncへ寸法を直接渡しても追加できる。現在のLoadAsync経路は維持し、この整理でAssetManagerへ変更は加えない。
