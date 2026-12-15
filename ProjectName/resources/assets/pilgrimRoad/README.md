# 巡礼路タイル v01 の接続

2026-12-16ユーザー採用のProjectSurvivor_PilgrimRoad_v01.zip内Tiles/7枚を無加工でコピー。各32×32、RGBA、全7,168画素alpha255。制作メモは納品時の内容を保持する。

## 配置

既存Map::DrawのAlpha背景に使用。原寸1倍・Nearest、可視範囲だけを描画し、ワールド端の端数は原画像の部分描画とする。画像の色補正・反転・拡大は行わない。

- キャラバン初期Yを含む格子行をrとする（現行2048u→r64）。
- r-3: Edge_N、r-2〜r+1: Road_A/Bの4行、r+2: Edge_S。
- それ以外: Waste_A/B/Stones。
- 制作メモの混合例を使用。道路A/Bは約65/35%、荒野A/B/Stonesは約62/29/9%。有限領域の実配置比率が厳密に一致する保証ではない。
- ワールド列・行の固定ハッシュで選択。ゲーム乱数へ影響せず、カメラ移動・Retry・区間切替で同一座標のタイルは同じ。
- タイルは装飾表示のみでCollider・敵生成・進行座標へ登録しない。classicの既存グリッド表示は維持。

Map::LoadTilesをPlayの既存LoadingScene読込内で呼び出し、7枚を既存AssetManagerへ登録。区間ごとのMapから共有画像を再利用する。新たなタイル管理クラスは設けない。

## 確認結果と手動確認

7PNGのSHA-256がZIP原本と一致。32×32と全画素不透明を確認。x64 Debug本体／BaseColliderTestsビルド成功、既存回帰36 PASS。背景は描画のみの変更のため専用テスト基盤は追加していない。

実画面の確認はユーザー担当（2026-12-16回答）。A1/B1/C1/D1・護衛者・馬車、XP/ドロップ/攻撃エフェクト、道路境界の反復、Retry/区間切替後の表示を確認する。実画面・Release・長時間試遊は未確認。制作メモにある細脚と荒野の色差や石との競合は実機で未確定であり、今回独断で色・素材・頻度を再調整しない。

## ローカル起動配置

既存Executionは起動時にexe位置から../../resourcesをexe隣resourcesへコピーする。ProjectName/x64/Debug/project.exeならProjectName/resourcesが参照元となる。vcxproj単体ビルドのProjectName/project/x64/Debug出力からそのまま起動すると参照元が異なり、コピー元不存在で起動に失敗するため、今回の確認用exeはProjectName/x64/Debugへ配置した。起動経路自体は今回変更していない。