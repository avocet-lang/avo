# Week 09 개발 로그

- **주차**: 09
- **기간**: 2026-12-29
- **관련 작업 계획**: [Week 09](../weekplan/weekplan-09.md)

## 수행한 작업

- (J09-01) 복사·이동·변경, 대입·복합 대입(명세 §5)·`mut` 호출 인자(명세 §3 규칙 2)의 평가 및 검사 순서, 식별성과 구조적 동등성, 관찰 불가능한 사실과 Optional 표현 독립성 계약을 [값 의미론 설계](../design/value-semantics.md)에 정리하였다. (W09-01)
- (J09-02) 변수·중첩 place 대입, 복합 대입(타깃 1회 위치 확정 → 기존값 읽기 및 1차 검사 → 우변 평가 → 검사된 연산 → 동일 place 재검사 및 저장), 일반/`mut` 인자 직접 호출, 반환(문장·발산 식), 리스트·맵 인덱스 읽기/쓰기, `.len`, `if`/`else`/`else if`, `and`/`or` 단락 연산, `while`, 오버플로 없는 범위 `for`, 스냅샷 리스트 `for`, `assert`의 HIR → MIR 변환(`src/lower.avo`, `src/mir.avo`)과 MIR 검증기 확장(`src/verify.avo`)을 구현하였다. `src/check_expr.avo`에서 `mut` 인자의 암묵적 `CoerceSome` 임시값도 `E2042`로 거부하도록 수정하였다. `avo mir src/main.avo`의 `E4017`은 기준선 16,710건(15개 구문)에서 3,699건(5개 구문; `interp*.avo` 추가 포함, -77.9%)으로 감소했고, `check-mir.mjs`의 변환 성공 파일은 11건에서 73건으로 늘었다. (W09-02)
- (J09-03) C 백엔드와 독립된 MIR 실행 참조 의미(`src/interp_val.avo`, `src/interp_ops.avo`, `src/interp.avo`, `avo interp [--test]`)를 구현하였다. 평탄 COW 값 아레나, 단일 블록 비스칼라 임시값 마지막 사용 해제, 폭별 검사 정수 연산(`i8..i64`, `u8..u64`, `E3020`/`E3021`/`E3024`), 경계·키·단언 트랩(`E3023`/`E3099`, 종료 코드 `101`), 활성 enum/Option/Result variant 검사, 단계·호출 깊이 제한, `print`/`println` 표준 출력 캡처를 지원한다. `tests/check/mutability_e2042.avo`와 `tests/run/*.avo`(35건), `scripts/compare-run.mjs`를 추가해 복사·이동·변경·평가 순서·트랩·`E2042`를 기준 구현과 비교 검증하였다. (W09-03)
- (J09-04) `tests/run/16_optional_nested_t_opt_opt.avo`(`Option<i64?>`), `17_optional_none_in_maps.avo`({K: V?}/{K: Option<V?>} 안의 `none`), `18_optional_some_of_heap.avo`(`Some` 안의 리스트·맵·구조체 독립성) 및 `src/interp_val.avo` 인라인 테스트로 Optional의 논리적 의미가 저장 표현 선택과 무관함을 검증하였다. (W09-04)
- (J09-05) `src/verify.avo`의 초기화 데이터 흐름 분석을 `O(blocks * locals)` 밀집 배열에서 변수별 희소 역방향 도달성 검사로 개선하고, `scripts/check-scale.mjs`에 새 구문 축 7개(`compound_assign`, `mut_calls`, `index_access`, `for_range`, `for_list`, `short_circuit`, `asserts`)를 추가해 47개 전체 축의 선형 시간을 확인하였다. [MIR 설계](../design/mir.md), [추적표](../design/traceability.md), [개발 일정](../schedule.md), [README](../../README.md)를 실제 상태로 갱신하였다. (W09-05)

## 검증

| 대상 | 방법 및 실행 환경 | 결과와 근거 |
| --- | --- | --- |
| 인라인 테스트 | 기준 커밋 `avocet test`, Linux (`target-linux-opt/debug`) | 104건 통과, 0건 실패 (`interp_val` 2, `interp_ops` 3, `interp` 7, `lower` 14, `verify` 19 포함) |
| 실행 의미 비교 | `node scripts/compare-run.mjs --no-build`, Linux | `tests/run` 35/35 일치, 기준 `tests/ui/pass` 인라인 테스트 178개 중 일치 45 / 미지원(`E4017`) 132 / 기록된 불일치 1(`remediation_r2_memory.avo`) / 미기록 불일치 0 (19.2초) |
| MIR 변환·검증 | `node scripts/check-mir.mjs --no-build`, Linux | 기대 덤프 15건과 `E4017` 위치 3건 일치. 229개 중 변환 73, 미지원 152, 기준 구현과 같은 거부 4, 실패 0 (1.6초) |
| 타입·가변성 진단 비교 | `node scripts/compare-check.mjs --no-build`, Linux | 325개 중 일치 271(`tests/check` 25/25 포함, `mutability_e2042.avo` 완전 일치), 미지원 49, 기록된 불일치 5, 미기록 불일치 0, 실패 0 |
| 선형 시간 회귀 | `node scripts/check-scale.mjs --no-build`, Linux | 47개 축 전체 통과 (4.5초; 신규 7개 축 비율 4.1–4.7, `branches` 4.8, `loops` 4.9, `assignments` 5.1) |
| 인터프리터 성능 | `./target-linux/debug/avo interp`, Linux | 100만 회 `while` 3.49초, 100만 회 범위 `for` 3.85초, 10만 회 리스트 원소 갱신 0.69초, `list_push` 1만 회 및 루프 내 평면·중첩 리스트 갱신 시 COW 복사 0회 확인 |
| 어휘·구문 회귀, 자기 소스 검사 | `compare-lex.mjs`, `compare-parse.mjs`, `avo check src/main.avo`, Linux | 모두 통과 (`lex` 222+32, `parse` 301+32, 자기 소스 오류·경고 0건) |
| 추가 적대적 탐침 | 임시 프로그램 15건(`avo interp` vs 기준 `avocet run`), Linux | 맵 복합 대입 누락 키·형제 키 보존·리스트 축소/맵 초기화 후 5단계 재검사 트랩, 음수/UTF-8 형식 지정자, `i64::MIN % -1`, 구조체 기본값 평가 순서, 중첩 루프 조기 `return` 시 `mut` 반영, 다중 모듈 제네릭 `mut` 호출 등 15건 모두 일치 |

Windows 및 `--linux` WSL 경로는 Linux 호스트 환경 제약으로 검증하지 못했다.

## 미완 항목과 차단 요인

- **배타적 가변 별칭 검사(`E2041`):** `swap(xs[i], xs[j])` 같은 정적 별칭 금지 규칙은 [값 의미론 설계](../design/value-semantics.md)에 계약으로 기록했으나, 정적 CFG 분석 구현은 Phase 3(`own*`) 범위다.
- **인터프리터의 부동소수 연산·변환:** Avo 소스의 자기 빌드 부분집합(RFC-0001)은 부동소수 연산을 금지하므로, 인터프리터는 부동소수 리터럴 저장·부호 반전·`==`/`!=`·출력만 지원하고 이항 산술·순서 비교·부동소수 변환은 실행 전 `interp.check_supported`에서 `E4017`로 거부한다(기준 `pass` 9개 파일 해당).
- **미지원 구문(`E4017`):** `match`, `??`, `?`, 맵/문자열 `for`, 메서드·트레이트·표준 라이브러리·간접 호출, 람다, 순환 상수 초기화는 아직 `E4017`이다(`avo mir src/main.avo` 기준 3,699건).
- **단계 제한 기록 항목:** 기준 `tests/ui/pass/remediation_r2_memory.avo`는 테스트 안에서 32원소 리스트와 문자열 보간을 100만 회 반복(~5,500만 MIR 문장)해 인터프리터의 기본 단계 제한(5,000만)을 초과하므로 `tests/run/expected-differences.json`에 사유를 기록했다.
- **기준 구현과의 세부 차이 관찰:** 기준 AOT `avocet run`은 동적 `E3023` 외 트랩(`E3020`/`E3021`/`E3024`/`E3099`)에서 줄·열을 출력하지 않으며, 실패하는 `assert false, f()`의 동적 메시지 함수를 호출하지 않는다. 또한 `xs[return 1]`은 기준 구현이 허용하나 `src/check_expr.avo`의 `check_index_expr`는 `!` 인덱스를 `E4001`로 거부한다(후속 정리 대상).
- **Windows 미검증:** `avocet.exe` 빌드, 네이티브 Windows 테스트 및 `--linux` WSL 배치 실행은 Windows 환경에서 별도 확인이 필요하다.

## 결정 사항과 관련 자료

1. **희소 역방향 도달성 기반 M-04 검증 (`src/verify.avo`):** 분기·반복이 MIR로 내려오면서 `branches` 축(24,000블록 × 48,000지역)에서 밀집 `blocks * locals` 배열이 이차 시간·메모리로 폭증하였다. 지역 전체 초기화 상태는 변수마다 독립적이므로, 도달 가능 블록을 스탬프 기반으로 1회 스캔하고 교차 블록 읽기만 지배 빠른 경로(`Param`/진입 블록 정의)와 `Gen`에서 멈추는 역방향 도달성으로 검사해 정확도를 유지하면서 선형 시간을 달성했다.
2. **오버플로 없는 정수 범위 `for` 변환 (`src/lower.avo`):** 기준 구현 탐침 결과 `i8(120)..i8(127) by i8(10)` 등은 마지막 반복 뒤 증가에서 `E3021`로 트랩하지 않는다. 부호·무부호 모든 폭에서 루프 진입 전 `limit = MAX_T - step`(양수 보폭) 또는 `MIN_T - step`(음수 보폭)을 계산하고 `cur <= limit` / `cur >= limit`일 때만 검사된 덧셈을 수행하도록 낮췄다.
3. **3모듈 인터프리터와 단일 블록 임시값 즉시 해제 (`src/interp_val.avo`, `src/interp_ops.avo`, `src/interp.avo`):** 값 아레나·연산자·실행기를 역할별로 분리해 각 모듈을 1,500줄 이내로 유지했다. `xs.len`이나 `xs[i]` 읽기가 만든 비스칼라 임시값이 프레임에 남아 `list_rc == 2`가 되는 문제를 단일 블록 마지막 사용 해제 표(`build_temp_kills`)와 중첩 COW 임시 이동(`cow_write_step`)으로 해결해 루프 내 리스트 갱신이 매번 전체 복사하지 않도록 했다.
4. **부트스트랩 컴파일러 제약 우회:** 기준 컴파일러 JIT가 `u64.to_str()`을 지원하지 않아 `interp_val.avo`의 `uint_to_radix(..., 10, false)`로 대체했다.

## 다음 작업과 일정 변경

Week 10(Phase 2 · 수치·문자열·컬렉션·패턴 매칭)에서 `match`, `??`, `?`, 메서드 호출(`push`/`get`/`contains` 등)과 추가 컬렉션·문자열 연산을 MIR과 인터프리터에 확장한다. Windows 호스트에서 Week 07–09 전체 스크립트(`--linux` 포함)를 재검증해야 한다.
