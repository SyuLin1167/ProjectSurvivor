A1 NORMAL Walk E v03（ユーザー採用、Issue #91）
AshEnemyBasic_Walk_E_00～03.png：32×32 RGBA、透過0/255、接地y29。
原本はPhaseD2-NormalWalkE-v3/Sprites。画像を加工せずコピー。

Normalだけ、既存8方向判定がE/Wかつ衝突解決後に実移動した場合Walk。
WはE原本を水平反転。他6方向・停止時は既存Idle、停止時の向きは保持。
8fps（Asset.EnemyIdle WalkPlayback::FramesPerSecond）・4枚・ゲーム時間。
新しい歩行は00、E/Wの切替は周期を保持。停止/他方向/個体再構築で時計を初期化。
LevelUp・結果後は既存の更新停止に従う。Drawは時計を進めない。

既存Graphで4枚を全個体共有。Animation/DivisionGraphは分割シート向けのため、
今回の個別PNG4枚には既存IdleのGraphとDrawRotaGraph3をそのまま利用する。
キャンバス中心(16,16)、idleScale=1.5、Nearest、W反転でも縦位置は同じ。
32px全枠のVisualBoundsはIdleと共通。能力・Collider・生成周期は変更しない。
実移動速度に対する足滑りは目視評価。必要なら素材変更より先に上記fpsを調整する。
