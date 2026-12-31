# ProjectSurvivor 開発運用

企画上の基準は [GameDesign.md](GameDesign.md)。本文は管理方針であり、ゲーム仕様を上書きしない。

## 共有元

- [管理Project](https://github.com/users/SyuLin1167/projects/2)
- [Issues](https://github.com/SyuLin1167/ProjectSurvivor/issues): 目的・範囲・完了条件・依存関係・検証結果・判断記録
- PR: 差分・検証・レビュー。GitHubを進捗の共有元とし、チャットだけで完了扱いにしない。
- 必要時に参照する資料　[判断履歴](SpecificationDecisions.md) / [初期調査と計画](ProjectPlan.md)

## ステータスと着手順

| Status | 条件 |
|---|---|
| Backlog | 計画済み。依存や将来の仕様確認が未完了 |
| Ready | 依存先完了・必要な仕様承認・作業範囲・検証方法が明確。判断整理Issueは提案作成に着手可能 |
| In Progress | 担当が着手を宣言し調査/実装中。原則、開発担当1人につき1件 |
| In Review | 成果と検証結果を提出しレビュー中。実装IssueはPRをリンク |
| Blocked | 具体的な障害や判断待ちで進めない。理由・影響・解除条件・回答者/依存Issueを記録 |
| Done | 完了条件を検証済み。実装/文書変更はユーザー承認のうえPRマージ済み。判断Issueは回答記録済み |

優先度: P0=次段階の成立に不可欠・進行を止める問題、P1=現行版の品質/評価に必要、P2=承認済み範囲の後回し可能な改善。優先度は仕様の確定度を意味しない。
Ready から依存関係を満たすものを優先度順に選ぶ。管理担当は進捗と依存を管理し、開発担当が実装する。

## 開発担当の標準手順

1. [常時ルール](../AGENTS.md) とそこで作業内容に応じて指定された必読文書、対象Issue、関連PR、Projectを読む。ブランチ/未コミット差分を確認し、他人の変更を上書きしない。
2. Issueに着手宣言（担当Work/ブランチ、範囲、再利用候補、検証予定）を残しIn Progressへ。人間のGitHubアカウントを勝手に担当者にしない。
3. 最新mainからIssue単位のブランチ（例: issue/r2-00-docs）を作る。関連コードを調べ、既存基盤の再利用を優先。新しいクラスや抽象化は必要性と調査結果に基づいて選ぶ。
4. 未確定事項が実装に影響するなら、選択肢・推奨・影響をIssueに記録し企画担当に確認する。回答までは依存部分をBlockedとし、独立した承認済み作業だけ継続する。
5. 範囲内で最小変更。無関係な整形/リネーム/基盤置換を混ぜない。追加問題は別Issueへ。
6. 動作に影響する変更は対象構成でビルドし、Issueの完了条件に沿って動作を検証。環境・コミット・構成・手順・期待/実際・ログ/画像・未実施理由を報告する。静的確認だけで実行確認済みと書かない。
7. PRに対象Issueを Closes #番号 で関連付け、問題/変更後の挙動/再利用点/検証/残課題を記す。未完成はDraft。レビュー可能ならIn Review。
8. 指摘を修正して必要範囲を再検証。PRマージはユーザーの明示承認が必要。承認なしの自動マージ設定や直接main更新は行わない。
9. マージと完了条件を確認してDone、IssueをClose。マージなしでPRがCloseされた場合はDoneにしない。調査/判断のみのIssueは成果や回答が受理されてからClose。

## 自律管理と承認境界

管理担当は既存Issue/PRを確認して重複を避け、日常の分割・優先度・状態・依存リンク・ブロッカーを更新できる。定期監視の自動実行はこの文書だけでは開始されない。
ユーザー承認が必要: 重要な仕様変更、大規模設計変更、既存コードの大規模削除、PRマージ、大幅な開発スコープ変更。
仕様承認は回答リンク・承認者・日付・対象Phase/Issue・試作限定か正式かを残す。正式仕様の変更はGameDesignへの変更PRを提案する。

## 依存・ブロッカー・進捗更新

- Issue本文の依存番号を正本とする。追加の依存は双方にリンクし循環がないか確認する。PRは対象Issueにリンクする。
- Blockedには「原因 / 必要な回答・作業 / 解除条件 / 担当窓口 / 次回確認の契機」を記載する。解除後、残依存と承認を再確認してReadyに戻す。
- 着手、障害発生、PR作成、検証結果変更、承認回答、マージ、Phase完了を更新契機とする。PR作成だけでDoneにしない。
- 自動ワークフローは補助。Issue close/PR merge後も完了条件を照合し、重複・中止は成果として数えない。
- Phase完了報告には達成条件、対象Issue/PR、検証結果、未確定事項、残不具合、次にReadyとなるタスクを含める。

## Project運用

- Status: Backlog / Ready / In Progress / In Review / Blocked / Done。
- Issueに現行のPhaseと優先度を記す。Projectの選択肢・自動化は現物を確認する。以下は2026-10-15時点の設定記録。
- タスク一覧とステータス別ボードを使用する。
- 対象リポジトリのopenなIssues/PRを自動追加し、追加時はBacklog。
- PRがIssueにリンクされた場合のIn Progressと、PRマージ後のDoneは補助的な自動更新。In Reviewへの移動とIssueの完了条件確認は管理担当が行う。
- Auto-close issue、Item closed→Doneは無効。中止・重複・未マージCloseを開発完了と誤認しない。

## 検証・保守

文書のみの変更は、参照先、文書間の整合、根拠となる実装・承認、規約と履歴の保持、対象外差分の有無を確認する。実行に影響せず Issue が要求しない場合、ビルド・比較試遊は原則不要。PR に省略理由を残す。

- 対象範囲に必要な品質と開発速度を両立し、テスト追加は問題の重大度・再発可能性・保守コストで判断する。全境界条件の網羅を目的にしない。
- 既存のテスト基盤を再利用する。類似の専用プロジェクトや汎用フレームワークを、個別調査のために新設しない。自動化の費用が高い低頻度の確認は、短い手動回帰手順も選択肢とする。
- 一時調査コード・詳細ログは原則恒久成果物に含めない。結果は対象SHA・環境・再現条件・期待/実際・未検証を短く要約し、必要な詳細証拠はIssue/PRまたは固定コミットへリンクする。削除前に証拠の所在を確保する。
- 既存の実装・テストも担当変更時に必要性を評価し、重複や一時成果物を整理する。有用な回帰テストや過去の判断根拠は、数を減らす目的だけでは削除しない。
- 軽微な懸念は理由・影響・残手順をIssueで管理し、無関係な後続作業を不必要に止めない。依存・仕様承認・ユーザー判断は維持し、未検証を成功扱いにしない。
- クラッシュ、データ破損、重大な不具合は再現と必要な回帰検証を優先する。重大リスクを残して速度だけを優先しない。

### 既存回帰テストの実行（Windows x64 Debug）

Visual Studio の C++ デスクトップ開発環境（MSVC v143、Windows SDK、MSBuild）で **x64 Native Tools Command Prompt** を開く。リポジトリのルートで、ProjectName/include に既存の DxLib と nlohmann/json.hpp があり、配布データと画像が ProjectName/resources に揃っていることを確認する。導入済みの依存を再取得する必要はない。

次の順で実行し、各コマンド直後に `echo %ERRORLEVEL%` が 0 であることを確認する。ビルドに失敗した場合は古い exe を実行しない。

```bat
msbuild ProjectName\2DGameSample.sln /m /p:Configuration=Debug /p:Platform=x64
call Tests\RunMovementTests.cmd
msbuild ProjectName\project\BaseColliderTests.vcxproj /p:Configuration=Debug /p:Platform=x64
.verification\BaseColliderTests.exe
```

- [移動テスト](../Tests/RunMovementTests.cmd) は MovementTests と BaseMotionTests を順番にビルド・実行し、失敗した時点で停止する。両方の PASS を確認する。
- [テスト用プロジェクト](../ProjectName/project/BaseColliderTests.vcxproj) は本体の設定を取り込み、main.cpp をテストに差し替える。StageConfig → JsonValue → JsonIO のモジュールとヘッダーユニットは MSBuild が解決する。TestSuite を省略すると [BaseColliderTests](../Tests/BaseColliderTests.cpp) 全体が対象。最後の `PASS: real ColliderManager::Step` と終了コードを確認する。
- 各 exe は .verification 直下、中間ファイルは .verification/collider-obj に置く。中間ファイルと実行用データを共有するため、テストのビルド・実行は直列で行う。製品の出力先にテスト exe を移さない。
- BaseColliderTests は配布データを読み、試験用コピーを .verification/resources/data に作る。攻略記録は .verification/campaign-regression.json と .verification/攻略記録/campaign.json（保存失敗試験用の .tmp を含む）を使用する。本番の攻略記録は使わない。試験データ・ビルド成果物・Log.txt はコミット対象外。
- 描画デバイスを初期化しないため、保存確認で Title を構築すると Log.txt に Title.png の読込失敗が残ることがある。異常系の試験では意図的な構築失敗・設定不足も記録される。終了コードと各検査の出力を確認し、画像表示の成否は実ゲームで別途検証する。

## レビュー対応

- レビューへ無条件に同意せず、性能・可読性・保守性・拡張性・安全性を技術的に比較する。現在の規模で不要な抽象化は増やさない。
- 各レビュー回答は「判断（採用／一部採用／代替案／見送り）・理由・対応内容・影響と検証」を基本とする。既存実装を推奨する場合も、代替案との利点・欠点と根拠を明示する。
- 複雑な処理には必要な理由をコメントし、関数の責務を明確にする。整理では既存動作を維持し、仕様変更が必要なら事前に提案する。意見が異なる場合は判断材料を提示し、最終的な仕様・設計判断はプロジェクトオーナーへ委ねる。
- 実装上の判断は [記述・設計規約](CodingStandards.md) に照らし、未計測の改善を断定しない。

## 関連PR統合時の確認（動作に影響する変更、#84）

- 共有APIを変更するPRは、未マージの利用側PRも確認し、必要な追従変更と統合順を双方へ記録する。個別ブランチの成功を統合済みの証拠にはしない。
- 関連PRのマージ前に最新mainを取り込み、共有APIの全呼び出しと競合解消結果を確認して、x64 Debug本体ビルド・既存回帰を実行する。承認後にmainが進んだ場合は影響範囲を再確認する。
- マージ後はorigin/mainを取得し、実際のマージSHAを対象に同じ本体ビルド・回帰を再実行する。SHA・構成・結果・未検証項目を関連Issue/PRへ記録してから統合確認済みとする。
- 失敗時は後続の配布判断を止め、最小修正を別Issue/PRで提出する。修正PRの成功だけでmainの成功とせず、修正マージ後にも確認する。既存BaseColliderTestsを使用し、専用テスト基盤は増やさない。

## UI入力回帰（F1-01）

本体の x64 Debug 構築後、リポジトリ直下の Developer PowerShell で実行する。既存テストプロジェクトを使うため他の TestSuite とは順にビルドする。引数なしは入力サンプルによる判定テスト。--scenes はさらに DxLib の非表示ウィンドウでシーンを検査する。ログと ui-test-campaign.json を隔離するためコピー先で実行する。

```powershell
msbuild ProjectName/project/BaseColliderTests.vcxproj /p:Configuration=Debug /p:Platform=x64 /p:TestSuite=UIInputTests
if ($LASTEXITCODE) { throw 'Build failed' }
.\.verification\UIInputTests.exe
if ($LASTEXITCODE) { throw 'UI test failed' }
$run = New-Item -ItemType Directory -Path ".verification/ui-$([guid]::NewGuid())"
Copy-Item .verification/UIInputTests.exe $run.FullName
Copy-Item ProjectName/resources $run.FullName -Recurse
Push-Location $run.FullName
try {
    .\UIInputTests.exe --scenes
    if ($LASTEXITCODE) { throw 'Scene test failed' }
} finally { Pop-Location }
```

PASS と終了コード 0 を確認し、シーン試験ではコピー先 Log.txt 末尾の残存量も確認する。実マウス操作や OS のフォーカス切替は対象外。

### 野営地（F1-02）

上記の --scenes は新規・続行、地図机と情報表示、依頼一覧との10往復、Result 帰還、1280×800の上下余白と境界も確認する。検証用コピーに通常・ホバー・情報表示・縮小時の PNG が出力される。野営地画像が欠落した場合の復帰は、別の検証用ディレクトリに UIInputTests.exe と resources をコピーし、そのコピーから assets/BaseCamp/Layers/BaseCamp_Guard.png だけを外して UIInputTests.exe --camp-failure を実行する。タイトルへ復帰し、更新・描画後に終了コード0となること。元の素材と本番の攻略記録は使わない。
