# PlayerGuard 採用Idle / Walk

正本: ProjectSurvivor_PlayerGuard_Accepted_8Directions_20261212.zip（2026-12-12納品）。IdleはPlayerGuardIdle8_v01、WalkはSWのみv02、他方向v01。画像は無加工。

- Idle: `idle/PlayerGuard_Idle_D.png`（8枚）。
- Walk制作原本: `originals/D/PlayerGuard_Walk_D_FF.png`（64枚）。
- 実行用シート: `walk/PlayerGuard_Walk_D.png`（8枚、384×48、00→07の横一列）。
- DはN/NE/E/SE/S/SW/W/NW。全方向個別原本を使用し、水平反転しない。
- 全フレーム48×48、RGBA8、alpha0/255。可視下端y43、アンカー(24,45)。余白をトリミングしない。
- Walkは各80ms、8枚、0.64秒、12.5fps。定義場所はAsset.PlayerGuard。
- 原本72枚のサイズ・透過、8シートの全セルと原本のRGBA一致を導入時に確認。

`metadata/Walk_D.json`と`AcceptedVersions.csv`は納品時の仕様記録。そこに記載されたWalk/Sheets/Idleパスは納品ZIP内のパスであり、実行時には上記配置とC++定義を使用する。JSONを毎フレーム読む仕組みは追加していない。

表示は1倍・Point。既存32×32 Colliderの下辺中央をアンカーに合わせるため、画像左上はCollider左上から(-8,-13)。キャンバス中心はCollider左上+(16,11)。Idle/Walk全方向に同じ補正を使い、Collider・速度は変更しない。

実画面の足滑り・視認性はユーザー確認対象。exeを実行する場合は`resources/assets/playerGuard`を含む最新resourcesをexe隣へ配置する。

既定のAlpha表示へ適用する。alphaCombat=falseの画像不要比較モードは従来の矩形表示・画像非読込を維持する。Playerには元から画面外の早期描画除外がなく、今回も32px基準の除外判定を追加しない。画像全体はDxLibのクリッピングへ渡す。
