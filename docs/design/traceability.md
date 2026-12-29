# 계약·구현·검증 추적표

규칙 ID는 [의미 규칙 추적표](../research/semantic-trace.md)를 따른다. 이 표는 Avo의 구현만 다루며, 비어 있는 규칙은 아직 구현하지 않은 것이다.

| 규칙 | 계약 | 구현 | 검증 |
| --- | --- | --- | --- |
| 어휘 | [RFC-0001](../rfcs/0001-compiler-architecture.md), [명세 §2](../spec.md#2-syntax--type-cheatsheet) | `src/lexer.avo`, `src/token.avo` | 인라인 테스트, `scripts/compare-lex.mjs` |
| T-01 | [타입 모델](type-model.md) | `src/types.avo` | 인라인 테스트 |
| R-03 | [RFC-0001 진단](../rfcs/0001-compiler-architecture.md#진단) | `src/diag.avo`, `src/source.avo` | 인라인 테스트, `scripts/compare-lex.mjs` |
