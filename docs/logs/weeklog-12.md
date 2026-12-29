# Week 12 개발 로그

- **주차**: 12
- **기간**: 2026-12-29
- **관련 작업 계획**: [Week 12](../weekplan/weekplan-12.md)

## 수행한 작업과 계획별 결과

- (W12-01, 충족) [빌림과 생명주기 문서](../design/borrow-and-lifetime.md)에 일반 인자·`mut` 인자·수신자·`match` scrutinee·반복·어휘 스코프 종료(`StorageLive`/`StorageDead`)·`E2041`/`E2042`/`E2043`/`E2044`/`E6010` 오류 조건과 후속 해제 계획(`ReleasePlan`)의 계약을 확정했다. 기준 컴파일러와 `tests/check/lifetime_*.avo`, `tests/check/borrow_aliasing_e2041.avo` 및 `tests/ui/fail_mir/`로 대조했다.
- (W12-02, 충족) `src/mir.avo`에 `StatementKind.StorageLive`와 `StatementKind.StorageDead`를 추가하고 `src/lower.avo`에서 블록·`for` 반복 바인딩·인라인 람다 매개변수·조기 `return`에 대해 선언 역순으로 스코프 마커를 방출한다. `src/verify.avo`에 M-06 저장소 범위 검증기(단일 블록, O(B+E) 지배자·후지배자·SCC 기반 비순환 단일 범위, 64비트 RPO 희소 작업 목록)를 연결했고 `src/own.avo`와 `src/interp.avo`가 `StorageLive`/`StorageDead`를 상태 초기화·동적 해제로 처리한다. `src/own_borrow.avo`는 `BorrowRegion`(호출 공유·호출 가변·`mut` 매개변수 중첩 재빌림 `ReborrowMut`·평가 공유 빌림, 어휘 깊이 `scope_depth`, Tarjan SCC 기반 `in_loop`)과 `CallBorrow`를 수집한다.
- (W12-03, 충족) `src/verify.avo` 인라인 테스트로 `StorageLive` 이전 접근, `StorageDead` 이후 접근, 분기 합류 후 범위 밖 접근, 중복 시작/종료, 반복 역간선 미종료, `Return` 시 활성 잔류, 매개변수 마커 거부를 검증했다. 중첩 빌림과 배타적 가변 접근(`E2041`)은 `src/check_safety.avo`·`src/check_expr.avo`(HIR)와 `src/own_borrow.avo`(MIR)에 구현했고 `src/check_test.avo`, `src/own_borrow.avo`, `tests/check/borrow_aliasing_e2041.avo`, `tests/ui/fail_mir/err_alias_swap.avo`, `tests/ui/fail_mir/err_complex_struct_aliasing.avo`, `tests/ui/pass/mvs_disjoint_field_and_index.avo`, `tests/run/76_*`–`82_*`, `tests/own/scopes_borrows_releases.avo`로 허용·거부 경계를 기준 컴파일러와 대조했다.
- (W12-04, 충족) `own_borrow.analyze_program`이 `BorrowAnalysis { regions, call_borrows, diagnostics, release_plan }`을 반환하도록 통합했다. MIR `E2041` 진단은 `src/main.avo`의 `avo own`과 `avo interp --own`에서 `diag.diag_render_all_files`로 출력·종료 코드 `1`로 연결된다. `ReleasePlan`은 Week 14/18 소비용 평탄 배열(`edges`, `edge_locals`, `mid_block`)로 `Return`·`ScopeExit`·`LoopBack`·`BranchExit` 간선별 해제 목록을 선언 역순으로 노출하며 이동된 지역·스칼라·빌린 매개변수·`mut` 매개변수·트랩 종결자를 제외한다. `avo own`이 이를 `call-borrow`, `release-mid`, `release-edge`로 결정적으로 덤프하고 `src/own_test.avo`, `src/own_borrow.avo`, `tests/own/*.own.mir` 4건으로 검증했다.
- (W12-05, 충족) 이 로그와 [빌림과 생명주기](../design/borrow-and-lifetime.md), [소유권 모델](../design/ownership-model.md), [추적표](../design/traceability.md), [일정](../schedule.md), `README.md`를 최종 상태로 갱신했다. 계획의 체크박스는 변경하지 않았다.

## 검증

Linux에서 `AVOCET_RT_DIR=$PWD/.avocet/week03-pinned-40cfdff/target-linux-opt/debug`, `AVOCET_BIN=$AVOCET_RT_DIR/avocet`을 사용했다. 기준 컴파일러의 직접 실행은 `ulimit -v 8000000`과 `timeout`으로 제한했다. `timeout 180 "$AVOCET_RT_DIR/avocet" build -o target-linux/debug/avo`로 최종 실행 파일을 빌드했다.

| 대상 | 명령 | 결과 |
| --- | --- | --- |
| 인라인 | `timeout 180 "$AVOCET_RT_DIR/avocet" test` | 146 통과, 실패 0 |
| 어휘 | `node scripts/compare-lex.mjs --no-build --jobs 4` | pass 222/222, 오류 32/32 일치 |
| 구문 | `node scripts/compare-parse.mjs --no-build --jobs 4` | 정상 306/306, 구문 오류 32/32 일치 |
| 타입·빌림 진단 | `node scripts/compare-check.mjs --no-build --jobs 4` | self-check 통과, 일치 281/333 (`check` 33/33, `fail_mir/err_alias_swap.avo`·`err_complex_struct_aliasing.avo`·`pass/mvs_disjoint_field_and_index.avo` 포함), 미지원 48, 기록된 불일치 4, 미기록 불일치 0, 오래된 항목 0 |
| MIR | `node scripts/check-mir.mjs --no-build --jobs 4` | golden 15, 오류 3, 변환 96, 미지원 128, 기준과 같은 거부 5, 실패 0 |
| 소유권·빌림·해제 | `node scripts/check-own.mjs --no-build --jobs 4` | golden 4/4 (`storage_live`/`storage_dead`, `call-borrow`, `release-mid`, `release-edge` 포함), 실행 전후 82/82 및 pass 실행 96/96 일치 (`move=760`, `borrow=1417`), 실패 0 |
| 실행 | `node scripts/compare-run.mjs --no-build --jobs 4` | 실행 82/82 일치, pass 인라인 76 일치·100 미지원·기록된 불일치 2, 실패 0 |
| 규모 | `node scripts/check-scale.mjs --no-build` | `disjoint_mut_borrows`, `scope_release_edges`를 포함한 69축 통과, 실패 0 (9.95s) |
| 추가 탐침 | `bash .avocet/tmp/p7/cmp.sh .avocet/tmp/s12/adv_probes/*.avo` 및 `avocet run` vs `avo interp --own` | 중첩 구조체·상수/동적 인덱스 `E2041` 3건 일치, 중첩 호출 평가 순서·반복 조기 반환 출력 일치 |

`tests/ui/pass/bank_alias.avo`는 이제 기준 컴파일러와 동일하게 `E2041@15:30`을 보고하며, 미지원 `requires`/`ensures` 계약 절의 `E4017@2:1`(Week 15 범위)만 추가로 보고하므로 `tests/check/expected-differences.json`과 `tests/run/expected-differences.json`에 기록했다.

## 결정 사항과 후속 주차 경계

1. **어휘 스코프 마커 위치:** `lower_block`은 블록 꼬리 식과 unit 결과를 `close_scope` 이전에 바깥 임시로 구체화한 뒤 선언 역순으로 `StorageDead`를 방출한다. 따라서 블록 반환 값과 반복 바인딩이 조기 해제되지 않으며 `StorageDead`가 블록 끝의 종결자 직전에 모여 종료 간선별 해제 계획으로 자연스럽게 연결된다.
2. **선형 시간 보장:** M-06 스코프 검증기는 단일 블록 빠른 경로, 비순환 단일 범위의 `O(B + E)` 지배자·후지배자 트리 + Tarjan SCC 판정, 그리고 일반 교차 블록의 64비트 RPO 희소 작업 목록을 결합한다. `ReleasePlan` 역시 역-RPO 희소 생존 분석과 RPO 희소 소유 전파로 69축 규모 검사에서 10초 내 선형 증가를 유지했다.
3. **모듈 의존성:** `src/own.avo`의 `own_borrow` 의존을 제거하고 `src/own_borrow.avo`가 `own`을 import하도록 단방향(RFC-0001) 구조를 유지했다.
4. **후속 주차 및 미검증 항목:**
   - **Week 13:** 일반 별칭 분석과 공유 값 변경 판별(유일 소유 vs 공유 가능성).
   - **Week 14:** `ReleasePlan`을 소비한 실제 `Dup`/`Drop`/`MakeUnique` 삽입 및 비대칭 분기 `Drop` 보충.
   - **Week 15+ / Phase 5–8:** 계약(`requires`/`ensures`), `match`·`?`·사용자 `impl` 메서드 lowering, FFI 뷰·태스크 스코프·일급 클로저의 런타임 수명과 `E2043` 탈출 검사, C11 백엔드 코드 생성(Week 18).
   - **Windows 환경:** Linux 호스트에서만 검증했으며 Windows 검증은 미수행이다.
