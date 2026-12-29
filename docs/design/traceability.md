# 계약·구현·검증 추적표

규칙 ID는 [의미 규칙 추적표](../research/semantic-trace.md)를 따른다. 이 표는 Avo의 구현만 다루며, 비어 있는 규칙은 아직 구현하지 않은 것이다.

| 규칙 | 계약 | 구현 | 검증 |
| --- | --- | --- | --- |
| 어휘 | [RFC-0001](../rfcs/0001-compiler-architecture.md), [명세 §2](../spec.md#2-syntax--type-cheatsheet) | `src/lexer.avo`, `src/token.avo` | 인라인 테스트, `scripts/compare-lex.mjs` |
| 구문 | [RFC-0001](../rfcs/0001-compiler-architecture.md), [문법 EBNF](../../.avocet/week03-pinned-40cfdff/source/docs/spec/grammar-ebnf.md) | `src/ast.avo`, `src/ast_dump.avo`, `src/parser_core.avo`, `src/parser_expr.avo`, `src/parser.avo` | 인라인 테스트, `scripts/compare-parse.mjs` |
| T-01 | [타입 모델](type-model.md) | `src/types.avo` | 인라인 테스트 |
| T-02 | [타입 호환성과 변환](type-compatibility.md) | `src/types.avo`, `src/check_env.avo`, `src/check.avo` | 인라인 테스트 (`types`, `check`) |
| S-01 | [타입 호환성과 변환](type-compatibility.md), [명세 §2·§5](../spec.md#2-syntax--type-cheatsheet) | `src/check_env.avo`, `src/check.avo` (스칼라·`str`·`T?` 부분집합) | 인라인 테스트 (`check`), `avo check` |
| K-01 | [RFC-0001](../rfcs/0001-compiler-architecture.md) | `src/ast.avo`, `src/parser*.avo`, `src/check*.avo` | 인라인 테스트, `scripts/compare-parse.mjs` |
| K-03 | [RFC-0001 진단](../rfcs/0001-compiler-architecture.md#진단), [타입 호환성과 변환](type-compatibility.md) | `src/check_env.avo`, `src/check.avo` (미지원 구문 `E4017` 거부) | 인라인 테스트 (`check`) |
| R-03 | [RFC-0001 진단](../rfcs/0001-compiler-architecture.md#진단) | `src/diag.avo`, `src/source.avo` | 인라인 테스트, `scripts/compare-lex.mjs`, `scripts/compare-parse.mjs` |
