# ArcaneCaravan 正式Idle / Move E

正本: `ArcaneCaravan_Move_E_v01.zip`。Move原本12枚をoriginalsへ保存し、Sheet.pngを実行用ArcaneCaravan_Move_E.pngへ名称変更して無加工でコピー。

- 各128×96 RGBA8、alpha0/255。シート1536×96、横一列00→11。
- 12枚×80ms、12.5fps、0.96秒。定義はAsset.ArcaneCaravan。
- Move全原本とシートのRGBA一致、コピーSHA-256一致を検証。
- IdleはZIP内Idle_Move.png左128×96。2026-12-15ユーザー承認に従い、背景RGB(66,72,82)のalphaのみ0にした。RGB・形・配置は不変。加工前の比較画像もoriginalsに保持。
- Idle/Moveの不透明画素最下端y86。接地候補(43,87)を全フレーム共通で使用。

## ゲーム内配置
既存96×64 Colliderの下辺中央へ(43,87)を合わせる。表示左上はCollider左上+(5,-23)、表示中心は+(69,25)。1倍・Pointで車体と馬を描画し、Collider・攻撃対象中心・再合流・HUDの論理座標は変更しない。視覚範囲だけ128×96全枠で画面外判定する。

実変位があり終端未到達ならMove。到達フレームと停止中はIdle。再開は先頭、新規区間/Retryは新Animator。LevelUp等でPlayが更新されない間は再生も停止する。

既定Alpha表示に使用。画像不要のclassic比較表示は従来どおり。実行時はこのフォルダーを含むresourcesをexe隣へ配置する。

制作メモの周期は素材基準。80u/sのゲーム移動との足滑り・視認性は未検証で、ユーザーによる最終確認対象。移動速度・再生周期・素材を独断調整しない。
