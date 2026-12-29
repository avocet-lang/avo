# Week 13 개발 로그

- **주차**: 13
- **기간**: 2026-12-29
- **관련 작업 계획**: [Week 13](../weekplan/weekplan-13.md)

## 수행한 작업

- (J13-01) [별칭과 공유 설계 문서](../design/aliasing-and-sharing.md)에 접근 경로 모델(`AccessPath`/`MirPlace`), `AliasRelation`(`Disjoint`/`MustAlias`/`MayAliasDynamic`), 배타적 변경(`E2041`) 규칙, 공유·유일성 격자(`ShareState: Bottom | Unique | MayShare`), 변경 지점 분류(`MutationSite`: `SkipRootCow`/`CheckCowPath`)를 정의하였다. (W13-01)
- (J13-02) HIR과 MIR 양 계층에서 `E2041` 경로 충돌 분석을 완성하고 MIR 공유·유일성 분석 경로를 구현하였다. (W13-02)
  - HIR(`src/hir.avo`, `src/check.avo`, `src/check_expr.avo`, `src/check_safety.avo`): `HirProgram.trait_method_param_muts`를 추가해 제네릭 트레이트 경계 메서드(`CallTrait`)의 `mut self`/`mut` 인자 충돌을 검사하고, 모든 모듈의 `const` 선언을 의존 모듈 우선(역순)으로 먼저 평가(`check_module_consts`)해 교차 모듈 `const` 인덱스(`lib.K0`)가 `E2041` 검사에 반영되도록 고쳤다. 불변 위치(`E2042`)이면서 겹치는 `mut` 인자도 기준 컴파일러와 동일하게 `E2041`을 함께 보고하며, 제어 문자 문자열 키(`"\n"` 등)는 `escape_key_display`로 표시 문자열만 이스케이프해 진단 헤더 줄바꿈 깨짐을 막았다.
  - MIR(`src/own_alias.avo`, `src/own_borrow.avo`, `src/own.avo`, `src/main.avo`): `own_alias.MirCfg`를 본문당 한 번 생성해 `own_borrow`와 공유하고, 프로그램당 한 번 메모화되는 다중 문장 `ConstInitializer` 평가기(`ConstBodyCache`, 순환 방어·오버플로 가드 포함)와 `Temp` 전용 단일 블록 상수 전파로 HIR/MIR 상수 인덱스 해석을 일치시켰다. 64개 지역 단위 희소 RPO 작업 목록과 교차 묶음 `Move` 간선용 희소 활성 슬롯으로 `ShareState`를 전파하고 `MutationSite`를 `avo own`의 `mutation-site` 덤프로 노출했다. 아울러 `src/own.avo`의 표시 단계 생존 분석을 희소 역-RPO 작업 목록으로 개선해 `O(B * V / 64)` 초기화를 제거했다.
- (J13-03) 중첩 접근·분기·반복·`match`·트레이트·교차 모듈·호출의 허용·거부·실행 테스트를 추가하고 기준 컴파일러 및 `avo interp --own`과 대조하였다. (W13-03)
  - `tests/check/aliasing_nested_branches_calls.avo`(35건 진단 일치), `tests/check/aliasing_contexts_and_generics.avo`(5단계 혼합 투영·4-way 충돌·이스케이프/다중 줄 키·괄호·로컬 `const`·제네릭 `impl<T>`·트레이트 `Self` 충돌·중첩 식 문맥 전수 일치), `tests/check/modules/aliasing_cross.avo`(2건 일치), `tests/check/aliasing_spec_soundness.avo`(16진수/불리언/상수 산술 건전성 차이 기록), `tests/own/aliasing_and_sharing.avo`/`.own.mir`, `tests/run/83_*`–`86_*` 4건을 추가하고 `scripts/check-own.mjs`에 `skip-root-cow`/`check-cow-path` 비-0 검증을, `scripts/check-scale.mjs`에 `many_mut_places`·`shared_mutations`·`cross_block_move_share` 3축을 추가하였다.
- (J13-04) [별칭과 공유](../design/aliasing-and-sharing.md) §4에 Week 11(`own`)·Week 12(`own_borrow`)·Week 13(`own_alias`, MIR 비변형 순수 분석)·Week 14(`Dup`/`Drop`/`MakeUnique` 삽입)·Phase 4/6 런타임(`avo_rt.c` RC/COW/FBIP) 사이의 책임 경계와 정적 보수성 불변식을 문서화하였다. (W13-04)
- (J13-05) [소유권 모델](../design/ownership-model.md), [빌림과 생명주기](../design/borrow-and-lifetime.md), [추적표](../design/traceability.md), [일정](../schedule.md), `README.md`를 현재 구현 상태로 갱신하고 이 로그를 작성하였다. `docs/weekplan/weekplan-13.md`의 체크박스는 수정하지 않았다. (W13-05)

## 검증

Linux에서 `AVOCET_RT_DIR=$PWD/.avocet/week03-pinned-40cfdff/target-linux-opt/debug`, `AVOCET_BIN=$AVOCET_RT_DIR/avocet`을 사용했고 기준 컴파일러 직접 실행은 `ulimit -v 8000000`과 `timeout`으로 제한했다. 최종 바이너리는 `timeout 180 "$AVOCET_BIN" build -o target-linux/debug/avo`로 빌드했다.

| 대상 | 방법 및 실행 환경 | 결과와 근거 |
| --- | --- | --- |
| 인라인 테스트 | `timeout 180 "$AVOCET_BIN" test`, Linux | 161 통과, 실패 0 |
| 어휘 비교 | `node scripts/compare-lex.mjs --no-build --jobs 4`, Linux | pass 222/222, fail_syntax 32/32 일치 (537 ms) |
| 구문 비교 | `node scripts/compare-parse.mjs --no-build --jobs 4`, Linux | valid 307/307, fail_syntax 32/32 일치 (979 ms) |
| 정적 진단 비교 | `node scripts/compare-check.mjs --no-build --jobs 4`, Linux | self-check 통과, match 285/337 (`check` 37/37, 범위 내 `fail_mir` 7/11 완전 일치 + 계약/동시성 2건 `known_mismatch` + 미지원 `defer`/`View` 2건 `E4017`), unsupported 48, known_mismatch 4, unlisted_mismatch 0, stale 0 (2849 ms) |
| MIR 회귀 | `node scripts/check-mir.mjs --no-build --jobs 4`, Linux | golden 15, diagnostics 3, lowered 96, unsupported 128, rejected-as-pinned 5, failed 0 (3337 ms) |
| 소유권·별칭·공유·해제 | `node scripts/check-own.mjs --no-build --jobs 4`, Linux | golden 5/5, `tests/run` 전후 86/86 및 `tests/ui/pass` 96/96 일치 (`move=849`, `borrow=1560`, `skip_cow=81`, `check_cow=99`), errors 0 (20410 ms) |
| 실행 대조 | `node scripts/compare-run.mjs --no-build --jobs 4`, Linux | `tests/run` 86/86 일치, `tests/ui/pass` 76 일치·100 미지원·2 기록된 불일치, mismatch 0 (22499 ms) |
| 독립 규모 축 | `node scripts/check-scale.mjs --no-build --jobs 1 --only loop_return_fixed_live,loop_live_fixed_returns --verbose`, Linux | 반환 수 축 `mir` 4.3배·`own` 4.4배, 활성 리스트 수 축 `mir` 3.7배·`own` 3.8배: 모두 통과(상한 7배). |
| 전체 규모 검사 | `node scripts/check-scale.mjs --no-build` 및 `--jobs 4`, Linux | 두 실행 모두 76축 통과, 실패 0 (24,784 ms / 32,381 ms). 기본 실행의 `exit_cleanup_product` 관측: `mir` 0.281→3.732초, `own` 0.674→9.818초, MIR 6,060,574→92,313,448바이트. |
| 독립 적대적 탐침 | `bash .avocet/tmp/p7/cmp.sh .avocet/tmp/s13/final_adv/adv0[1-5]_*.avo` 및 `avo interp --own` 대 `avocet run` (`adv06`–`adv08`), Linux | 리스트/맵/튜플 원소 `mut self` 체인·중첩 호출·`match` 가드/`while` 조건·`impl Rect` 5건 전부 기준 컴파일러와 `SAME`; 컨테이너 저장 공유(`Some`/`Ok`/튜플/맵/구조체/`push`), 70개 교차 묶음 `Move`, 중첩 반복 조건 공유 3건 모두 COW 분류 및 실행 출력 일치 |

Windows에서는 검증하지 못했다.

## 발견한 문제와 해결

1. **교차 모듈 `const` 평가 순서:** 모듈 0(`main`)의 본문을 모듈 1(`lib`)의 `const`보다 먼저 검사해 `xs[lib.K0]`가 동적 인덱스로 오판되던 문제를 `check_module_consts` 선행 역순 패스로 해결했다.
2. **제네릭 트레이트 경계 `mut` 메서드 누락:** `HirTraitMethod`가 비-`self` 매개변수의 `mut` 여부를 저장하지 않아 `fn run<T: Mixer>(v: mut T, n: mut i64) { v.mix(n, n) }`의 `E2041`을 놓치던 문제를 `trait_method_param_muts` 추가 및 `CallTrait` 검사 연결로 해결했다.
3. **다중 문장 `ConstInitializer` MIR 불일치:** `const D: i64 = -C`가 MIR에서 2문장으로 내려가 `avo check`는 허용하고 `avo own`은 `E2041`로 거부하던 문제를 메모화 `ConstBodyCache`로 해결했다.
4. **제어 문자 맵 키 진단 헤더 깨짐:** `sw(ms["\n"], ms["\n"])`의 진단 메시지에 실제 개행이 들어가 파싱이 깨지던 문제를 `escape_key_display`로 해결했다.
5. **교차 묶음 `Move`, 생존 분석 및 반복 내부 다수 지역(`own_live_in_loop`)의 이차 증가:**
   - `own_alias`의 교차 묶음 경로에서 `num_batches * bcount` 밀집 배열을 희소 활성 슬롯으로 교체하고, 본문에 변경 지점이 없거나 변경 도달·공유 가능성이 없는 지역을 사전에 가지치기(`body_has_mutation`, `var_relevant`, `var_can_share`)했다.
   - `single_range_valid`와 중복 경로는 현재 제거되었다. 일반 경로는 64비트 묶음, 희소 이벤트 및 RPO 작업 목록을 사용하지만 본문 전체에서 CFG가 하나만 공유되지는 않는다. 입력 크기에 대한 선형 시간은 아직 입증되지 않았다.

## 결정 사항과 근거

1. **상수 인덱스 정규화 및 기준 컴파일러와의 의도적 차이:** 정수(10/16/2/8진·밑줄·`-0`), 문자열(이스케이프 디코딩), 불리언 리터럴과 `const` 평가 값을 정규화한다. 기준 컴파일러는 16진수를 10진수로만 파싱해 `m[0x10]` 대 `m[16]` 충돌을 놓치므로 Avo가 건전하게 `E2041`을 보고하며, 명세 §2·§3에 따라 `bool` 맵 키(`m[true]` 대 `m[false]`)와 상수 산술 `const`(`const B = 1 + 0`)도 일관되게 상수로 처리한다(`tests/check/aliasing_spec_soundness.avo` 및 `tests/check/expected-differences.json` 기록).
2. **MIR `Temp` 전용 상수 전파:** 사용자 `let idx = 0` 바인딩은 HIR·기준 컴파일러와 동일하게 동적 인덱스로 유지하고 컴파일러가 리터럴/`ConstRef`를 구체화한 `LocalOrigin.Temp`만 상수 전파한다.
3. **보수적 유일성 판별과 RC/COW 경계:** 깊이 1 투영 대입과 깊이 0 가변 내장 메서드에서 루트가 정적으로 `Unique`일 때만 `SkipRootCow`를 발행하고, 깊이 2 이상 중첩 투영·`mut` 매개변수·분기/반복 공유·자기 참조 대입(`a.next = [a]`)·무동작 가능 메서드(`pop`/`remove`/`clear`)·호출 인자 복사 임시값이 살아 있는 경우는 모두 `CheckCowPath`로 분류해 Week 14 `MakeUnique` 및 런타임 COW에 안전하게 위임한다.

## 미완 항목과 차단 요인

- **규모 및 출력 크기:** 중첩 반복문에서 다수의 활성 리스트를 보유한 채 여러 조기 반환을 수행하면 반환마다 모든 활성 지역의 `StorageDead`를 출력한다. 반환과 활성 지역을 함께 500→2,000으로 늘린 기존 측정에서 `mir` 0.282→3.675초, `own` 0.670→9.797초, MIR 출력 6,060,574→92,313,448바이트(약 6→92 MB)였다. `exit_cleanup_product`는 실패 판정 없이 시간과 MIR 크기를 보고하며, Week 14에서 출구가 공유하는 정리 블록으로 `Drop` 삽입과 함께 해결한다. `list_adapters/own`의 불필요한 장거리 상태 전파는 역방향 수요로 제한한 뒤 단독 측정에서 0.176→0.998초(5.7배)로 개선되었다. 모든 분석 단계의 단일 CFG 공유 및 별도 병목 개선도 남아 있다.

- **2026-12-30 검토 수정:** `solve_ownership_states`의 일반 상태 전파에 희소 역방향 수요를 추가하고 MIR 덤프의 반복 스토리지 마커 형식을 재사용했다. 기존 덤프와 진단을 유지하며 분기·반복 수요 회귀 테스트를 추가했다. 스토리지 마커의 장소를 지역별로 공유하고 구조 검증 성공을 본문별로 재사용한다. 각 마커 문장의 ID와 발생 위치는 유지한다. 독립 규모 축은 반환 수와 활성 지역 수를 각각 검증한다.
- **프로파일:** 기존 임시 계측 빌드에서 g4000 `mir`의 `lower.lower` 약 150ms, `verify.dataflow_body`의 M-04 약 62ms와 `verify_storage_scopes` M-06 약 139ms, 덤프 약 428ms였다. `own`에서 `own.mark_body` 약 213ms, `own.check_body` 약 199ms, `own_borrow.plan_body_releases` 약 175ms, `own_alias.analyze_body_sharing` 약 170ms였다. 세부 lowering 함수별 계측은 미완료다. `perf`는 호스트의 `perf_event_paranoid=4`로 차단되었다.
- **Linux C 검증 미수행:** 아직 C 코드 생성기와 새 런타임이 없어 생성 C의 gcc 및 ASan/UBSan 검증을 실행할 대상이 없다.
- **Windows 미검증:** Linux 호스트에서만 검증했으며 Windows 네이티브 및 `--linux` WSL 경로는 미검증이다.
- **후속 주차 범위:** 실제 `Dup`/`Drop`/`MakeUnique` MIR 삽입과 비대칭 분기 `Drop` 보충은 Week 14, `requires`/`ensures` 계약 절은 Week 15, `match`/`?`/사용자 메서드 MIR lowering 및 `defer`/`View`/`MutRef`/`async` `task.scope`는 Phase 5–8 범위로 현재 `E4017`로 거부한다(HIR `avo check`는 `match` 및 사용자/트레이트 메서드의 `E2041`을 완전 검사한다).
- **모듈 크기:** `src/own.avo` 2,958줄, `src/verify.avo` 2,470줄, `src/own_alias.avo` 2,693줄, `src/own_borrow.avo` 1,516줄, `src/lower.avo` 2,467줄로 모두 하드 한도 5,000줄 미만이다.
