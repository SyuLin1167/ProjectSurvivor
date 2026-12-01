敵Idle採用素材 / Issue #87（2026-12-02）

原本: PhaseD2-IdleDirections-v1/Sprites の24枚。
A1 NORMAL、B1 RUNNER v2、C1 HEAVY、D1 CHARGER。
全PNGは32×32 RGBA、alpha=0/255、最下部の不透明行y=29。
E方向を含め原本は無加工。W/NW/SWは比較・非対称素材への切替用に保管する。

実行時の参照（計16枚）:
AshEnemyBasic / EnemyRunner: N, NE, E, SE, S
EnemyHeavy / EnemyCharger: N, E, S
NW←NE、W←E、SW←SEを描画時に水平反転する。
非対称な装飾を左右別に表現する場合はAsset.EnemyIdleの該当Definitionの
mirrorLeftをfalseにする。ロード側も個別の左向きPNGを要求する。

描画基準:
既存のCollider中心に32pxキャンバス中心(16,16)を合わせる。
接地行29は中心より13px下。水平反転ではyを変えない。
Collider半径は画像と独立。VisualBoundsは従来の32×32全枠を維持し、
透明部分も含む保守的な範囲で画面外生成・カリングを判定する。
DrawRotaGraph3、Nearestを使用し、呼出後は元の描画モードへ戻す。

方向:
衝突解決後の実移動を8方向（22.5度境界）または4方向（主軸）へ量子化。
8方向の境界は斜め、4方向の同値は縦を優先する。
微小変位/停止では向きを保持し、新規個体・プール再構築ではEから開始する。

左右比較:
左右別PNGと反転像は同一ではなく、毛・脚・鎧等の陰影や輪郭が異なる。
全方向の接地行は同一。今回の静止比較では反転で方向・役割が判別不能に
なる例は見られなかった。戦闘中の重なり・境界付近のちらつきは手動確認が必要。
反転を使うことで実行時原本を24→16枚に削減。保管ファイル数は24枚のまま。
Walkでも方向と反転の対応付けは流用可能だが、コマ進行・停止切替・各コマの
原点検証は別途必要。今回Walkは読み込まない。

配置:
exe横resources/assets/enemies/idleへ本フォルダのPNGを配置する。
画像は既存Graph/AssetManagerが所有し、LoadingSceneが読込失敗を報告する。
共有画像を敵や区間の破棄時に個別解放しない。
