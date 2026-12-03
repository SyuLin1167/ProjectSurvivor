A1 NORMAL Walk E v03（ユーザー採用、Issue #91 / PR #92）
AshEnemyBasic_Walk_E_00～03.png：制作原本32×32 RGBA、透過0/255、接地y29。変更しない。
AshEnemyBasic_Walk_E.png：実行用128×32シート。00→01→02→03を画素変更なしで横連結。

AssetManager::LoadAsync<Animation>からAnimation内のDivisionGraph（32×32分割）へ読み込む。
Animationは共有画像と定義、Animatorは個体の再生状態を所有する。
再生速度の定義場所：Asset.EnemyIdle::WalkDefinition()。8fps、開始0、終了4（含まない）。

Normalだけ、既存8方向判定がE/Wかつ衝突解決後に実移動した場合Walk。
WはEシートを水平反転。他6方向・停止時は既存Idle、停止時の向きは保持。
新しい歩行は00、E/W切替は周期維持。停止・他方向・個体再構築で時計を初期化。
EnemyがAnimatorを直接所有しLateUpdateで更新。ComponentManagerには二重登録しない。
これによりCollider解決後の実変位を使い、描画時の画面外カリングも維持する。
LevelUp・結果後は既存の更新停止に従う。Drawでは時計を進めない。

Animator::DrawAtはキャンバス中心(16,16)、idleScale=1.5、Nearestで描画する。
W反転でも中心・接地y29は共通。停止時はDrawAt対象外、EnemyはIdleだけを描く。
VisualBoundsは同じ32px全枠。能力・Collider・生成周期は変更しない。
足滑りは実移動を目視評価し、必要なら素材変更より先に再生速度を調整する。
