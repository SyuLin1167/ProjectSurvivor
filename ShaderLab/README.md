# ShaderLab | ピクセルシェーダーの練習

## 最初の起動

1. 本体と同じ ProjectName/include/DxLib に 3.24f のヘッダーとライブラリを置く。Visual Studio の C++ デスクトップ開発、MSVC v143 と Windows SDK 10 が必要。
2. ShaderLab.vcxproj を単独で開き、Debug / x64 を選んで Ctrl+F5 で開始する。ビルド済みなら Compiled/ShaderLab.exe を直接起動できる。exe はこのフォルダー構成のまま使う。
3. ソリューションエクスプローラーから **[PracticePS.hlsl](Shaders/PracticePS.hlsl)** を開く。これだけが本人の編集対象。初期状態では左右が同じになる。保存後、検証画面に戻って F5 を押す。右だけ更新され、成功すると revision が増える。Visual Studio 側の F5 とは区別する。

|キー|操作|
|---|---|
|F5|保存済み PracticePS とその include を再コンパイル|
|F6|右側の適用と通常描画を切り替え|
|F7|背景4色を巡回|
|F8|1・2・3倍の整数拡大。初期3倍|
|左右|正方形、円、ドーナツ、十字、護衛者、キャラバン|
|Esc|終了|

赤い表示が出たらファイル名の後の括弧内が行・列。最初のエラーから直し、保存して F5 で再試行する。長い診断や警告の全文は別のコンソールに出る。ACTIVE が実際に描画中のファイル。初回失敗時は DefaultPS、再読込失敗時は直前の正常版を使う。共通定義を壊すと起動時の DefaultPS も失敗するため Common.hlsli は編集しない。

## C++から画面まで

本体 Library.cpp と同じ Direct3D 11。独立した Debug 専用プロジェクトで、製品ソリューションや配布先に追加しない。Windows SDK の fxc.exe も利用できるが、ここでは [D3DCompileFromFile](https://learn.microsoft.com/en-us/windows/win32/api/d3dcompiler/nf-d3dcompiler-d3dcompilefromfile)（d3dcompiler_47.dll）で main を ps_4_0 としてメモリにコンパイルする。VS のビルド時に練習ファイルの構文エラーで起動が止まらないよう HLSL は None 項目。Compiled は生成物用で Git 対象外。

- Lab::Init が PNG を LoadGraph で取得。実素材は playerGuard/originals/E/PlayerGuard_Walk_E_00 と arcaneCaravan/originals/ArcaneCaravan_Move_E_00 に各辺16pxの透明余白を設けたもの。
- Lab::Reload は LoadPixelShaderFromMem の成功後に旧ハンドルを削除。終了時は Lab のデストラクタがシェーダー、定数バッファ、画像を DxLib_End 前に解放する。
- Lab::Draw で左は DrawExtendGraph。右は Lab::Apply で定数を書き込み、UpdateShaderConstantBuffer → SetShaderConstantBuffer → SetUseTextureToShader → SetUsePixelShader → DrawPolygonIndexed2DToShader の順で四角形を描く。適用後は PS・テクスチャ・バッファを -1 で解除し、ブレンドを通常に戻して情報を描画。Nearest と Clamp はラボ全体で固定。
- [DxLib の2D描画仕様](https://dxlib.xsrv.jp/function/dxfunc_3d_shader.html)に合わせ、入力は位置、色2組、UV2組の順。独自の頂点シェーダーは不要。将来頂点処理も学ぶ際は3D用描画経路で頂点入力と出力を別途設計する。

## Common.hlsli の読み方

Source は t0 の Texture2D、PointSampler は s0。input.UV は左上 (0,0) から右下 (1,1) の位置。下表は b8 の Constants（16バイト境界、合計48バイト）。拡大しても元のピクセル数は変わらない。

|バイト位置|HLSL|C++ 側の内容|
|---|---|---|
|0|float2 TextureSize|余白込み幅・高さ px|
|8|float2 TexelSize|幅と高さそれぞれの逆数|
|16|float Time|起動後の経過秒|
|20|float EffectStrength|1.0|
|24|float2 Padding|次の行までの空き|
|32|float4 EffectColor|RGBA (1, 0.7, 0.2, 1)|

## 動作確認

Developer PowerShell でこのディレクトリから次を実行できる。

```powershell
msbuild ShaderLab.vcxproj /p:Configuration=Debug /p:Platform=x64
.\Compiled\ShaderLab.exe --check
```

非表示試験では Compiled/Probe.hlsl を上書きして意図的な構文エラーを1回発生させる。定数の反映、失敗時の表示維持、復旧、適用解除、DefaultPS の30回再読込を検査。PASS と終了コード0、Log.txt 末尾を確認する。PracticePS は読み取りのみで本人の作品の正しさは判定しない。試験画像は Compiled に保存する。
