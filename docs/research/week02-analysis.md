# Week 02 — 구현 구조, 차이와 ABI 조사

> 이 보고서는 기존 런타임·백엔드 재사용을 검토하던 당시의 조사 이력입니다. 해당 재사용 계획은 폐기되었으며 현재 방침은 [개발 계획](../development-plan.md)을 따릅니다.

조사일: 2026-12-29. 기존 Rust 저장소 HEAD `32069d733dca350972282700b5733d4dc53139ec`; 작업 트리에 `crates/avocet-codegen-mlir/src/lower.rs`, `lower/rvalues.rs`의 수정과 `lower/aggregates.rs` 미추적 파일이 있었다. 아래에서 이 세 파일은 구현 근거로 사용하지 않았다. 이 문서는 소스·기존 테스트 정적 조사이며 테스트 실행이나 결함 재현 결과가 아니다. [규칙별 대응](implementation-map.md) · [의미 규칙 정의](semantic-trace.md)

## 레이어별 위치

| 레이어 | 대표 구현 진입점과 책임 | 대표 테스트 또는 미확인 |
| --- | --- | --- |
| L1 Lexer | [lexer `lex`](../../../avocet/crates/avocet-lexer/src/lib.rs), [Token](../../../avocet/crates/avocet-lexer/src/token.rs) | lexer `lib.rs` 내부 단위 테스트 |
| L2 Parser | [parser `parse`](../../../avocet/crates/avocet-parser/src/lib.rs), [AST](../../../avocet/crates/avocet-parser/src/ast.rs) | [UI 테스트](../../../avocet/crates/avocet-parser/tests/ui_tests.rs) |
| L3–4 의미 분석·HIR | [HIR `lower_and_check`](../../../avocet/crates/avocet-hir/src/lib.rs), [타입](../../../avocet/crates/avocet-hir/src/ty.rs), [HIR](../../../avocet/crates/avocet-hir/src/hir.rs) | [HIR UI](../../../avocet/crates/avocet-hir/tests/ui_hir_tests.rs), [제네릭 추론](../../../avocet/crates/avocet-cli/tests/language_generic_inference_e2e.rs) |
| L5 MIR·CFG | [MIR `lower_and_check`](../../../avocet/crates/avocet-mir/src/lib.rs), [CFG builder](../../../avocet/crates/avocet-mir/src/cfg_builder.rs) | [lowering 퍼즈](../../../avocet/crates/avocet-mir/tests/fuzz_lowering.rs) |
| L6 Ownership | [aliasing](../../../avocet/crates/avocet-mir/src/aliasing.rs), [Perceus](../../../avocet/crates/avocet-mir/src/perceus.rs), [탈출 분석](../../../avocet/crates/avocet-mir/src/escape.rs) | [별칭 행렬](../../../avocet/crates/avocet-mir/tests/mvs_aliasing_matrix_tests.rs), [생존 분석](../../../avocet/crates/avocet-mir/tests/perceus_liveness_tests.rs) |
| L7 Optimization | [FBIP](../../../avocet/crates/avocet-mir/src/fbip.rs), [uniqueness](../../../avocet/crates/avocet-mir/src/uniqueness.rs) | [Perceus·FBIP 테스트](../../../avocet/crates/avocet-mir/tests/perceus_fbip_tests.rs); 독립 MIR verifier 전체 범위는 미확인 |
| L8 Backend | [Cranelift](../../../avocet/crates/avocet-codegen-cranelift/src/lib.rs), [MLIR](../../../avocet/crates/avocet-codegen-mlir/src/lib.rs), [WASM lowering](../../../avocet/crates/avocet-codegen-mlir/src/wasm_lower.rs) | [계약 경로별 E2E](../../../avocet/crates/avocet-cli/tests/language_contract_conditions_e2e.rs); 백엔드 전체 동등성 미검증 |
| L9 링크·실행 | [네이티브 링크](../../../avocet/crates/avocet-codegen-cranelift/src/linker.rs), [CLI](../../../avocet/crates/avocet-cli/src/main.rs) | [LLVM Release E2E](../../../avocet/crates/avocet-cli/tests/llvm_release_build_e2e.rs) |
| L10 Runtime | [런타임 모듈](../../../avocet/runtime/avocet-rt/src/lib.rs), [할당·RC](../../../avocet/runtime/avocet-rt/src/alloc.rs), [태스크](../../../avocet/runtime/avocet-rt/src/task.rs) | [할당 테스트](../../../avocet/runtime/avocet-rt/tests/rt_header_and_alloc_tests.rs), [태스크 테스트](../../../avocet/runtime/avocet-rt/tests/rt_task_scope_tests.rs) |

진단은 레이어 공통의 [avocet-diag](../../../avocet/crates/avocet-diag/src/lib.rs)와 [AI-JSON](../../../avocet/crates/avocet-diag/src/ai_json.rs)에서 다룬다. 실제 호출 경로·각 타깃의 적용 범위는 규칙별 대응표와 후속 실행 기준선에서 더 확인한다.

## 중복과 차이

| ID·분류 | 사례와 근거 | 판정 및 후속 확인 |
| --- | --- | --- |
| D-01 의도된 이중 검사 | scope-bound 저장은 [scoped_storage 검사](../../../avocet/crates/avocet-mir/src/scoped_storage.rs)와 [ReleasePlanner](../../../avocet/crates/avocet-mir/src/release_plan.rs) 모두에서 거부한다. [설계 R7](../../../avocet/docs/design/memory/release-plan.md)은 공통 분류를 이용하는 방어선으로 설명하며 [같은 타입의 거부 테스트](../../../avocet/crates/avocet-mir/tests/release_plan_tests.rs)를 둔다. | 중복 검사 자체를 결함으로 단정하지 않는다. 3주차에 경로별 진단·실행을 확인한다. |
| D-02 분산된 정의 | 기존 [기술 부채](../../../avocet/docs/roadmap/technical-debt.md)는 표준 라이브러리 시그니처·선언·심볼 인덱스·문서의 분산을 기록한다. 예로 HIR [stdlib](../../../avocet/crates/avocet-hir/src/stdlib.rs)와 [인덱스](../../../avocet/crates/avocet-hir/src/index.rs)가 별도 파일이다. | 원문에 기재된 API 누락 수치는 현재 재집계하지 않았다. 실제 불일치와 테스트 범위를 W03에서 재확인한다. |
| D-03 현행 문서 간 차이 | 기존 [README의 Release 설명](../../../avocet/README.md)은 LLVM 불가 시 경고 후 Cranelift 사용을 설명한다. [명세 §2](../spec.md#2-syntax--type-cheatsheet), [LLVM 설계](../../../avocet/docs/design/codegen/llvm.md), [CLI 인자 설명](../../../avocet/crates/avocet-cli/src/main.rs)은 호스트 Release 기본 실패와 명시적 `--allow-cranelift-fallback`을 기술한다. | 문서 설명의 불일치다. 소스 설명 외 실제 분기·도구 부재 실행은 확인하지 않았으므로 구현 결함으로 판정하지 않는다. W03에서 재현한다. |
| D-04 제안과 현행 결정 차이 | 기존 [RFC 목록](../../../avocet/docs/rfcs/README.md)은 승인 뒤 현행 설계를 별도로 가리키며, [기술 부채](../../../avocet/docs/roadmap/technical-debt.md)는 RFC-0001의 64비트 ID를 과거 제안의 예로 든다. 현행 [ADR-0004](../../../avocet/docs/adr/0004-pool-identity.md)는 128비트 ID를 결정하고 일부 후속 계약을 partial로 표시한다. | 이력과 현행 계약의 차이로 기록한다. 이 자체를 현재 구현의 불일치로 보지 않고 generation 경계를 W03에서 확인한다. |

상기 항목은 발견 사례이며 모든 의미 규칙 사이의 불일치를 전수 판정한 것은 아니다. 동작 차이를 확인하지 못한 나머지 규칙은 미검증으로 유지한다.

## 기존 백엔드·런타임 재사용을 위한 최소 ABI 조사

아래는 **초기 수직 경로의 조사 대상 계약**이다. 아직 Avo와 Rust 백엔드를 연결하는 안정적인 공개 C API나 충분한 최소 심볼 집합이 확정된 것은 아니다.

1. **컴파일러 경계:** Rust 백엔드가 받는 MIR/CFG 및 타입 정보를 조사하고, Avocet에서 전달할 C 호환 입력·출력, 오류·메모리 소유권, 버전 규약을 별도로 설계해야 한다. 현 [Cranelift 공개 Rust API](../../../avocet/crates/avocet-codegen-cranelift/src/lib.rs)와 [MLIR 공개 Rust API](../../../avocet/crates/avocet-codegen-mlir/src/lib.rs)는 그 자체로 Avocet 호출용 안정 C ABI라는 근거가 없다.
2. **생성 코드 ↔ 런타임:** [Cranelift 런타임 import](../../../avocet/crates/avocet-codegen-cranelift/src/runtime_abi.rs)와 [런타임 할당·RC C 함수](../../../avocet/runtime/avocet-rt/src/alloc.rs)의 인자·반환·포인터 소유권을 맞춘다. 예: `avocet_alloc(payload_size, payload_align)`, `avocet_dup`, `avocet_drop`. 실제 필요한 심볼은 지원할 언어 부분집합에 따라 추출하고 선언과 정의를 대조해야 한다.
3. **표현과 호출:** [ValueLayouts](../../../avocet/crates/avocet-hir/src/value_layout.rs), [ABI 분류기](../../../avocet/crates/avocet-abi/src/lib.rs), [ABI 설계](../../../avocet/docs/design/codegen/abi-lowering.md)를 기준으로 크기·정렬, 인자·반환, `mut` 위치와 소유권을 합의한다. 두 워드 값은 Windows x64에서 Cranelift와 LLVM의 전달 형식 차이를 설계가 명시하므로 혼합 링크 검증이 필요하다. Map/Pool까지 지원할 때는 [descriptor 사용](../../../avocet/runtime/avocet-rt/src/arena.rs)의 레이아웃과 콜백 수명도 필요하다.
4. **진단·종료·링크:** [런타임 트랩](../../../avocet/runtime/avocet-rt/src/aot.rs), [진단 코드](../../../avocet/crates/avocet-diag/src/code.rs), [링커](../../../avocet/crates/avocet-codegen-cranelift/src/linker.rs)의 오류 및 종료 전달을 확인한다. 런타임은 [Cargo 설정](../../../avocet/runtime/avocet-rt/Cargo.toml)상 `rlib`와 `staticlib`를 생성한다. 연결 시 컴파일러·런타임 버전 호환성도 필요하다.

플랫폼별 출발점: Windows x64는 Win64, Linux x86-64는 SysV AMD64, Linux AArch64는 AAPCS64 분류가 [avocet-abi](../../../avocet/crates/avocet-abi/src/lib.rs)에 있다. 이는 분류 코드의 대상이며 해당 플랫폼의 전체 지원이나 검증 완료를 뜻하지 않는다. [링커 구현](../../../avocet/crates/avocet-codegen-cranelift/src/linker.rs)은 Unix에서 조건부로 C 컴파일러와 staticlib 경로를 선택하며 Rust 링크 경로도 가진다. [기술 부채](../../../avocet/docs/roadmap/technical-debt.md)에 기록된 Windows 패키지의 `rustc` 버전 의존은 현재 환경에서 재현·해소 여부를 확인하지 않았다. LLVM 도구 및 시스템 링커의 실제 설치·버전과 양 OS 왕복 실행은 W03의 미검증 항목이다.

권장 검증 대상은 ABI 분류 단위 테스트, [C 구조체 왕복 E2E](../../../avocet/crates/avocet-cli/tests/ffi_lists_and_structs_e2e.rs), [릴리스 빌드 E2E](../../../avocet/crates/avocet-cli/tests/llvm_release_build_e2e.rs), 작은 입력의 빌드·호출·오류·해제 및 Windows/Linux 혼합 백엔드 실행이다. 이번 주에 이 테스트를 실행한 것은 아니다.
