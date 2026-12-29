# 계약·구현·검증 추적표

규칙 ID는 [의미 규칙 추적표](../research/semantic-trace.md)를 따른다. 이 표는 Avo의 구현만 다루며, 비어 있는 규칙은 아직 구현하지 않은 것이다.

| 규칙 | 계약 | 구현 | 검증 |
| --- | --- | --- | --- |
| 어휘 | [RFC-0001](../rfcs/0001-compiler-architecture.md), [명세 §2](../spec.md#2-syntax--type-cheatsheet) | `src/lexer.avo`, `src/token.avo` | 인라인 테스트, `scripts/compare-lex.mjs` |
| 구문 | [RFC-0001](../rfcs/0001-compiler-architecture.md), [문법 EBNF](../../.avocet/week03-pinned-40cfdff/source/docs/spec/grammar-ebnf.md) | `src/ast.avo`, `src/ast_dump.avo`, `src/parser_core.avo`, `src/parser_expr.avo`, `src/parser.avo` | 인라인 테스트, `scripts/compare-parse.mjs` |
| T-01 | [타입 모델](type-model.md), [복합 타입과 HIR](composite-types-and-hir.md) | `src/types.avo`, `src/check_env.avo`, `src/check.avo` | 인라인 테스트 (`types`, `check`), `scripts/compare-check.mjs` |
| T-02 | [타입 호환성과 변환](type-compatibility.md), [복합 타입과 HIR](composite-types-and-hir.md) | `src/types.avo`, `src/check_env.avo`, `src/check_expr.avo`, `src/check.avo` | 인라인 테스트 (`types`, `check`), `scripts/compare-check.mjs` |
| V-01 | [복합 타입과 HIR](composite-types-and-hir.md), [명세 §2](../spec.md#2-syntax--type-cheatsheet) | `src/check_expr.avo`, `src/check.avo` (구조체·열거형 기본값 구체화, `E4008`/`E4009`, `const` 정적 평가) | 인라인 테스트 (`check`), `scripts/compare-check.mjs` |
| V-03 | [타입 모델](type-model.md), [복합 타입과 HIR](composite-types-and-hir.md) | `src/types.avo`, `src/check_env.avo`, `src/check_expr.avo` (구조적 동등성 가능성 검사, 함수 값 비교 거부) | 인라인 테스트 (`types`, `check`) |
| V-04 | [복합 타입과 HIR](composite-types-and-hir.md), [명세 §2–3](../spec.md#2-syntax--type-cheatsheet) | `src/check_std.avo`, `src/check_expr.avo` (맵 키 제약, `str`/`[T]`/`{K: V}`/수치 내장 메서드, 형식 지정자 `E4016`) | 인라인 테스트 (`check`), `scripts/compare-check.mjs` |
| X-02 | [복합 타입과 HIR](composite-types-and-hir.md), [명세 §2·§4](../spec.md#4-error-handling--null-safety) | `src/check_pat.avo`, `src/check_expr.avo` (`if`/`match` 식, 중첩 패턴 완전성 `E4012`, 도달 불가 `W4013`, `let` 분해, `for`) | 인라인 테스트 (`check`), `scripts/compare-check.mjs` |
| X-03 | [복합 타입과 HIR](composite-types-and-hir.md), [명세 §2](../spec.md#2-syntax--type-cheatsheet) | `src/check_expr.avo` (함수 값, 컬렉션 어댑터 람다 추론 및 탈출 거부 `E4015`, `mut` 매개변수·위치 검사 `E2042`) | 인라인 테스트 (`check`), `scripts/compare-check.mjs` |
| R-01 | [복합 타입과 HIR](composite-types-and-hir.md), [명세 §4](../spec.md#4-error-handling--null-safety) | `src/check_expr.avo`, `src/check_pat.avo` (`?`, `??`, `match` 완전성) | 인라인 테스트 (`check`), `scripts/compare-check.mjs` |
| S-01 | [타입 호환성과 변환](type-compatibility.md), [복합 타입과 HIR](composite-types-and-hir.md), [명세 §2·§5](../spec.md#2-syntax--type-cheatsheet) | `src/loader.avo`, `src/check*.avo` (비제네릭·비트레이트 전체, 모듈 적재 및 `pub` 검사 `E4011`/`E4028`) | 인라인 테스트 (`loader`, `check`), `avo check src/main.avo`, `scripts/compare-check.mjs` |
| K-01 | [RFC-0001](../rfcs/0001-compiler-architecture.md), [복합 타입과 HIR](composite-types-and-hir.md) | `src/ast.avo`, `src/parser*.avo`, `src/hir.avo`, `src/check*.avo` (평탄 배열 HIR, 불변식 검증기 `hir_verify`, `avo hir`) | 인라인 테스트 (`hir`, `check`), `scripts/compare-parse.mjs`, `scripts/compare-check.mjs` |
| K-03 | [RFC-0001 진단](../rfcs/0001-compiler-architecture.md#진단), [복합 타입과 HIR](composite-types-and-hir.md) | `src/check*.avo` (제네릭·트레이트·`impl`·일반 `async`·FFI 등 미지원 기능 `E4017` 거부) | 인라인 테스트 (`check`), `scripts/compare-check.mjs` |
| R-03 | [RFC-0001 진단](../rfcs/0001-compiler-architecture.md#진단) | `src/diag.avo`, `src/source.avo` | 인라인 테스트, `scripts/compare-lex.mjs`, `scripts/compare-parse.mjs`, `scripts/compare-check.mjs` |
