# Phase 1 완료 점검 보고서: SC-01 타입 모델과 L1–L4 프런트엔드

- **작성일**: 2026-12-29
- **대상 단계**: Phase 1 (Week 04–07) · 어휘(L1), 구문(L2), 타입 모델(SC-01), 의미 분석(L3), HIR(L4)
- **관련 문서**: [RFC-0001](../rfcs/0001-compiler-architecture.md), [타입 모델](type-model.md), [타입 호환성과 변환](type-compatibility.md), [복합 타입과 HIR](composite-types-and-hir.md), [제네릭·트레이트·가변성](generics-traits-mutability.md), [추적표](traceability.md)

## 1. Phase 1 구현 완료 범위

Week 04–07에 걸쳐 평탄한 배열 기반의 L1–L4 프런트엔드와 SC-01 타입 시스템의 핵심 계약을 자기 빌드 부분집합으로 구현하고 검증하였다.

| 영역 | 구현 모듈 | 완료된 범위 |
| --- | --- | --- |
| **L1 어휘** | `src/base/source.avo`, `src/base/diag.avo`, `src/syntax/token.avo`, `src/syntax/lexer.avo` | 전체 토큰, UTF-8/CRLF 위치 계산, 중첩 블록 주석, 문서 주석, 1행 셰뱅, 삼중 따옴표 문자열·중첩 보간·이스케이프(`E1001`–`E1005`) |
| **L2 구문** | `src/syntax/ast.avo`, `src/syntax/ast_dump.avo`, `src/syntax/parser_core.avo`, `src/syntax/parser_expr.avo`, `src/syntax/parser.avo` | 전체 Avocet 문법, RFC-0001 연산자 우선순위, 중첩 제네릭 `>>` 분할, 개행 민감성, 구문 진단 `E1010`–`E1030` 및 오류 복구 |
| **SC-01 타입 표** | `src/sema/types.avo` | 평탄 배열 구조적 인터닝(`TypeTable`), `TypeId` 동일성, 8종 정수 범위(`i64` 최솟값·`u64` 최댓값 포함), 호환성·`T -> T?` 주입·수치 변환 생성자, `TypeParam` 치환·패턴 매칭·구조적 통일, 스코프 제한 분류 |
| **L3 의미 분석** | `src/syntax/loader.avo`, `src/sema/check_env.avo`, `src/sema/check_attr.avo`, `src/sema/check_std.avo`, `src/sema/check_gen.avo`, `src/sema/check_safety.avo`, `src/sema/check_pat.avo`, `src/sema/check_expr.avo`, `src/sema/check.avo` | 다중 모듈 적재·`pub` 가시성(`E4011`/`E4028`), 제네릭 함수·구조체·열거형·`impl`·메서드 자체 타입 매개변수, 인자→기대 타입 추론(`E4001`), 트레이트·바운드(`E4014`)·누락(`E4010`)·`Display`, 제네릭 동등성 의무 검증, `mut`/`mut self` 가변성(`E2042`), 스코프 제한 저장 금지(`E2044`/`E6010`), 선언 속성(`E4020`–`E4024`, `W4025`–`W4026`), 중첩 패턴 완전성(`E4012`/`W4013`), `const` 정적 평가(`E4007`/`E3020`/`E3021`/`E3024`) |
| **L4 HIR** | `src/sema/hir.avo` | 평탄 배열 `HirProgram`, `CoerceSome`/`Cast`/호출 대상·필드/기본값 구체화, 사용 지점 구체 타입 인자(`targs_start`/`targs_len`), `HirTrait`/`HirImpl`, 단형화 인스턴스 테이블(`HirMonoInstance`)과 재귀 깊이 제한(`MAX_MONO_DEPTH = 64`), 불변식 검증기(`hir_verify` H-01–H-11), 결정적 텍스트 덤프(`avo hir`) |

모든 모듈은 RFC-0001의 5,000줄 제한을 준수한다(현재 최대 모듈 `src/sema/check_expr.avo` 3,799줄; 전체 37개 모듈).

---

## 2. 정량 검증 근거 (Linux 네이티브)

| 검증 대상 | 명령 | 결과 |
| --- | --- | --- |
| 부트스트랩 빌드 | `avocet build -o target-linux/debug/avo` | 성공 (0 errors, 0 warnings) |
| 인라인 단위·일관성 테스트 | `avocet test` | **52/52 통과** (`check_test.avo`의 AST↔검사기↔HIR 타입 표현 일치, 단형화·무한 재귀 깊이 제한 및 축약 표시, 구문 오류 시 연쇄 진단 억제, 제네릭 동등성, 스코프 제한, 잘못된 입력 복구 포함) |
| 자기 소스 검사 | `./target-linux/debug/avo check src/main.avo` | **0 errors, 0 warnings**, `hir_verify` 위반 0건 |
| 어휘 비교 회귀 | `node scripts/compare-lex.mjs` | **PASS** (`pass` 222/222, `fail_syntax` 32/32) |
| 구문 비교 회귀 | `node scripts/compare-parse.mjs` | **PASS** (`valid` 292/292, `fail_syntax` 32/32) |
| 의미·타입 진단 비교 | `node scripts/compare-check.mjs` | **PASS** (총 **261/315 일치**, 미지원 46, 기록된 불일치 8, 미기록 불일치 0, stale 0, HIR 검증 실패 0) |

### Week 06 대비 `compare-check.mjs` 변화

| 스위트 | Week 06 (이전) | Week 07 (이후) | 변화 |
| --- | --- | --- | --- |
| `tests/check` | 7/7 (의도 차이 3파일) | **15/15** (Week 07 신규 8파일 전수 통과; 의도 차이 4파일에 명세 근거 기록) | +8 |
| `tests/ui/pass` | 123/222 (unsupported 94, mismatch 5) | **175/222** (unsupported 43, mismatch 4) | **+52** |
| `tests/ui/fail_hir` | 19/23 (unsupported 4, mismatch 0) | **22/23** (unsupported 1, mismatch 0) | **+3** |
| `tests/ui/fail_mir` | 4/11 (unsupported 5, mismatch 2) | **5/11** (unsupported 2, mismatch 4) | **+1** |
| `tests/ui/fail_syntax` | 미포함 | **32/32** (unsupported 0, mismatch 0; 구문 오류 후 연쇄 의미 진단 0건) | **+32** |
| `tests/ui/modules` | 0/12 (unsupported 9, mismatch 3) | **12/12** (unsupported 0, mismatch 0) | **+12** |
| **합계 (기존 275파일 기준)** | **153/275** (unsupported 112, mismatch 10) | **221/275** (unsupported 46, mismatch 8) | **+68** |
| **전체 (신규 + `fail_syntax` 포함 315파일)** | — | **261/315** (unsupported 46, mismatch 8) | — |

### 남은 `tests/ui` 불일치 8건 원인 분류

모든 8건은 `tests/check/expected-differences.json`에 사유와 함께 고정되어 있으며, Phase 1 타입 검사 결함이 아니라 후속 단계 미구현 또는 기준 테스트 특성 때문이다.

| 원인 분류 | 건수 | 해당 파일 | 예정 단계 |
| --- | --- | --- | --- |
| **Phase 6 FFI (`use c`/`use py`/`ffi {}`)** | 3 | `pass/ffi_sqlite_pinning.avo`, `pass/jit_ffi_libc.avo`, `pass/jit_ffi_python.avo` | Phase 6 |
| **Phase 3 별칭 분석 (`E2041`)** | 2 | `fail_mir/err_alias_swap.avo`, `fail_mir/err_complex_struct_aliasing.avo` | Phase 3 (Week 13) |
| **Phase 7 계약 절 (`requires`/`ensures`)** | 1 | `fail_mir/err_immut_mut_arg.avo` (`E2042`는 일치, `requires`에 `E4017`) | Phase 7 |
| **Phase 8 동시성 (`async fn`/`task.scope`)** | 1 | `fail_mir/err_orphan_task_escape.avo` (`E2044` 3건 일치, `async`/`task.scope`에 `E4017`) | Phase 8 |
| **기준 구현도 실패하는 파서 전용 테스트** | 1 | `pass/calls_fields_indices.avo` (미정의 타입 `AppConfig`에 `E4002` 추가 보고) | 해당 없음 |

### 남은 `unsupported (E4017)` 46건 원인 분류

- 계약 절 (`requires`/`ensures`/`old`): 15건 (Phase 7)
- `defer` 문: 9건 (Phase 2–3)
- `async fn` / `await` / `task.scope`: 9건 (Phase 8)
- `std.par` / GPU 커널: 5건 (Phase 8 / 범위 외)
- `View<T>` / `MutRef<T>` 2급 참조 (`E2043`): 1건 (`fail_mir/err_second_class_ref_escape.avo`, Phase 3)
- 복합 기능(`ebnf_full_coverage.avo` 등 FFI+async+defer+contract 혼합): 7건

---

## 3. 남은 타입 모델 범위, 공백 및 후속 단계 인수 항목

Phase 1을 닫고 Phase 2(MIR lowering 및 검증)로 넘어가면서 다음 항목을 명시적 공백으로 기록한다.

1. **실행·레이아웃 미검증:** HIR은 `hir_verify`(H-01–H-11)와 결정적 덤프로만 검증했다. 단형화된 제네릭 함수·구조체·열거형과 `Display`/트레이트 디스패치의 실제 실행 결과는 Phase 2–4(MIR lowering, Perceus, 레이아웃, C11 백엔드)에서 검증한다.
2. **후속 단계 전용 타입·효과 기능 (`E4017` 유지):**
   - `async fn`, `async {}`, 일반 `await` (`E4018`/`E4029`), `task.scope` 탈출 분석(Phase 8).
   - `defer` 문 및 `defer` 내 불변 `self` 변경 검사(Phase 2–3).
   - `requires`/`ensures`/`old(...)` 계약 절 및 계약식 호출 가능성 규칙(Phase 7).
   - `use c` / `use py` / `ffi {}` 및 `E6022`/`W6030`(Phase 6).
   - 2급 참조 `View<T>`/`MutRef<T>` (`E2043`) 및 `mut` 인자 중첩 별칭 분석(`E2041`)(Phase 3).
   - `extern fn` 본문 없는 선언 메타데이터(현재 속성만 검증 후 `E4017`).
   - `std.net`, `std.http`, `std.db`, `std.par`, `std.tensor`, `std.math` 모듈 시그니처.
3. **고급 제네릭 경계:**
   - 제네릭 트레이트(`trait Foo<T>`)의 타입 인자 바운드 매칭과 연관 타입(명세에 연관 타입 없음)은 현재 단순 경로 바운드(`T: Trait`) 위주로 검증한다.
   - `Pool<T>` / `Id<T>`는 L3/L4 타입 검사·메서드·읽기 전용 필드까지 완료했으며, 런타임 세대/정체성 소진(`E3026`)과 128비트 니치 레이아웃은 Phase 4에서 구현한다.
   - `std.json.Serialize` / `Deserialize` 구조적 유도는 중첩 8단계·비순환·지원 타입 집합의 정밀 제한 중 일부를 Phase 4–5 런타임 코덱과 맞춰 정교화한다.
4. **Windows 검증 미실행:** 이번 작업은 Linux 호스트에서 실행하여 Linux 빌드·인라인 테스트·비교 스크립트를 모두 확인했다. Windows 네이티브 및 `--linux` WSL 경로는 이 환경에서 실행할 수 없으므로 미검증 상태로 남긴다.

---

## 4. Phase 1 완료 판정 근거

- SC-01 단일 타입 표(`TypeTable`)와 평탄 배열 AST/HIR이 전 레이어에 걸쳐 일관되게 동작하며, `check_test.avo`의 AST↔검사기↔HIR 일치 테스트와 `hir_verify`(H-01–H-11)가 위반 0건으로 통과한다.
- Avo 자기 자신의 전체 소스(`src/main.avo` 이하 22개 모듈, 23,000+ 줄)를 자기 자신이 진단 0건·HIR 검증 오류 0건으로 검사한다.
- 기존 `tests/ui`에서 Phase 1 범위의 모든 테스트(`pass` 제네릭·트레이트·`impl`·`Pool`·`Display`, `fail_hir` 속성·트레이트 바운드·`impl` 오류, `fail_mir` 불변 `self`, `modules` 12/12 전체)가 기준 커밋 `40cfdff`와 100% 일치한다.
- 미지원 기능은 조용히 통과시키지 않고 `E4017`로 명시 거부하며, 모든 알려진 차이는 `tests/check/expected-differences.json`에 근거와 함께 추적된다.
