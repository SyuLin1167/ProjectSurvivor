# ProjectSurvivor 開発ルール

作業前に [開発運用](Docs/DevelopmentWorkflow.md)、[現行仕様](Docs/GameDesign.md)、対象Issue・関連PRを読む。[判断履歴](Docs/SpecificationDecisions.md) は過去の承認範囲や仕様の経緯を確認する必要がある場合に限り参照する。初期計画と各Phaseの試遊条件は当時の記録として扱う。

- Ready の範囲・依存・承認・完了条件を確認し、GitHub に着手を記録する。Issue単位のブランチとPRを使い、他者の変更を保護する。
- 実装前に [記述・設計規約](Docs/CodingStandards.md) と [構造・更新順・所有権](Docs/Architecture.md) を読み、既存コードを調べる。2DGameSample 基盤を優先し、責務を段階的に分離する。整理の際は既存の操作・挙動・バランスを維持する。
- 仕様が未決または実装と矛盾する場合は差異を記録し、企画担当に確認する。回答まで依存部分を Blocked とし、独立した承認済み作業を進める。
- 重要な仕様変更、大規模な設計変更・削除、大幅な範囲変更、PRマージにはユーザーの明示承認が必要。無断の main 直接更新・自動マージは禁止する。
- 検証結果と未実施理由を Issue・PR に記録し、Project と進捗を合わせる。未検証を成功扱いにしない。
