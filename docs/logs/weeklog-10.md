# Week 10 개발 로그

- **주차**: 10
- **기간**: 2026-12-29
- **관련 작업 계획**: [Week 10](../weekplan/weekplan-10.md)

## 수행한 작업

- (J10-01) 정수 전 폭(`i8..i64`, `u8..u64`), 검사된 산술·시프트(`E3024`)·변환(`E3021`), IEEE 754 `f32`/`f64`(비교, NaN, `abs`/`min`/`max`/`clamp` `E3025`, `sqrt`, `float -> int` 변환, Dragon4 최단·고정·과학 형식화), 리스트·맵·튜플·문자열·`Option`/`Result` 메서드, 구조적 동등성, 정적 오류 대 런타임 트랩 경계를 [수치와 컬렉션 설계](../design/numeric-and-collections.md)에 정리하였다. (W10-01, W10-02)
- (J10-02) RFC-0001 자기 빌드 부분집합을 준수하는 순수 정수(`u64`/`i64`) 소프트웨어 IEEE 754 엔진(`src/ieee754.avo`, 1,464줄)을 구현하고, 상수 평가(`src/check_const.avo`), 형식 지정자 검증(`src/check_std.avo`, `src/verify.avo`), `std.math.sqrt` 및 정적 `E3023` 리스트 경계·알려진 0 범위 보폭 `E4001` 검사(`src/check_expr.avo`, `src/check_env.avo`, `src/check.avo`), 인터프리터 연산자·형식화(`src/interp_val.avo`, `src/interp_ops.avo`)를 완성하였다. 인터프리터 호출 깊이 한도를 `1,024`에서 `100,000`(힙 프레임 스택)으로 상향하였다. (W10-01)
- (J10-03) `str`/`[T]`/`{K: V}`/수치/`bool`/`Option`/`Result`/`clone`/`std.math.sqrt`/`range.enumerate`의 전체 내장 메서드, `??`/`unwrap_or`(`Coalesce` 지연 평가), 인라인 람다/`FnRef` 기반 컬렉션 어댑터(`map`/`filter`/`any`/`all`/`count`/`find`/`fold` 및 안정 병합 정렬 `sort_by`)를 HIR → MIR(`src/mir.avo`, `src/lower.avo`)과 독립 인터프리터(`src/interp_builtins.avo`, `src/interp.avo`)에 구현하였다. 직접 지역 `mut` 수신자 메서드 호출은 무복사 이동으로 처리해 루프 내 `push` 등의 COW 복사를 0회로 유지하고, `[`·`<<`/`>>`·제수(`Div`/`Mod`) 원본 위치를 MIR에 보존하였다. `avo mir src/main.avo`의 `E4017`은 Week 09의 3,699건(5개 구문)에서 1,946건(3개 구문: `destructuring pattern`, `match expression`, `standard library call`; 메서드 호출·`??` 0건)으로 줄었다. (W10-02)
- (J10-04) `tests/check/numeric_and_bounds.avo`와 `tests/run/36_*.avo`..`67_*.avo`(신규 32건, 총 67건)을 추가하고 `scripts/compare-run.mjs`가 `list.insert` `E3023` 및 기준 열 번호까지 대조하도록 확장하였다. 추가 적대적 탐침을 기준 컴파일러와 비교해 발견한 4건(불변 지역 최상위 치환 규칙, 알려진 0 범위 보폭의 정적 `E4001`, `Div`/`Mod` 런타임 트랩 제수 열, `const` 문자열 순서 비교 `E4007`)을 수정하였다. (W10-03)
- (J10-05) `scripts/check-scale.mjs`에 신규 5개 축(`builtin_methods`, `coalesce_chain`, `float_ops`, `list_adapters`, `static_bounds`; 총 52축)을 추가해 선형 시간을 검증하였다. [Phase 2 완료 점검 보고서](../design/value-phase-report.md), [추적표](../design/traceability.md), [개발 일정](../schedule.md), [README](../../README.md)를 실제 상태로 갱신하였다. (W10-04, W10-05)

## 검증

모든 명령은 Linux x86-64 환경에서 고정 부트스트랩 컴파일러(`.avocet/week03-pinned-40cfdff/target-linux-opt/debug/avocet`, `ulimit -v 8000000`, `timeout 60`)와 `target-linux/debug/avo`로 실행하였다.

| 대상 | 방법 및 실행 환경 | 결과와 근거 |
| --- | --- | --- |
| 부트스트랩 빌드 | `avocet build -o target-linux/debug/avo`, Linux | 성공 (0 errors, 0 warnings, 2.69초) |
| 인라인 테스트 | `avocet test`, Linux | **108 passed, 0 failed** (`ieee754` 3, `interp_val` 2, `interp_ops` 3, `interp` 8, `lower` 14, `verify` 19 포함) |
| 자기 소스 검사 | `./target-linux/debug/avo check src/main.avo`, Linux | PASS (exit=0, 0 errors, 0 warnings) |
| 어휘·구문 회귀 | `node scripts/compare-lex.mjs --no-build`, `node scripts/compare-parse.mjs --no-build`, Linux | PASS (`lex` 222+32, `parse` 303+32) |
| 타입·상수·정적 경계 비교 | `node scripts/compare-check.mjs --no-build`, Linux | PASS (`self=ok, match=272/326, unsupported=49, known_mismatch=5, unlisted_mismatch=0, stale=0`, `tests/check` 26/26, 1.58초) |
| MIR 변환·검증 회귀 | `node scripts/check-mir.mjs --no-build`, Linux | PASS (`golden=15, diagnostics=3, lowered=96` [W09 73 → +23], `unsupported=129, rejected-as-pinned=4, failed=0`, 1.84초) |
| 실행·트랩 의미 대조 | `node scripts/compare-run.mjs --no-build`, Linux | PASS (`tests/run` **67/67**, `tests/ui/pass` 인라인 테스트 **76/178** [W09 45 → +31], `unsupported=101, known_mismatch=1, mismatch=0`, 20.0초) |
| 선형 시간 회귀 | `node scripts/check-scale.mjs --no-build`, Linux | PASS (**52/52 축**, 실패 0) |
| 적대적 탐침 | `.avocet/tmp/w10/run_probes.sh` (12건) 및 `run_adv*.sh` (29건), Linux | 핵심 탐침 12/12 일치; 추가 탐침에서 발견한 `const` 문자열 순서 `E4007` 등 4건 수정 후 재확인 완료 |

Windows 네이티브 실행 및 `--linux` WSL 경로는 Linux 호스트 환경 제약으로 검증하지 못했다.

## 미완 항목과 차단 요인

- **후속 단계 범위 (`E4017` 유지):** `match`·중첩 패턴 분해, `?` 조기 전파, `for` 맵/문자열, `defer`, 사용자 `impl` 메서드·트레이트 디스패치, 일급 클로저 변수(인라인 람다와 직접 `FnRef` 외), `Pool<T>`/`Id<T>` 런타임(`E3026`, Phase 4), 정적 배타적 가변 별칭 분석(`E2041`, Phase 3), `std.math.sqrt` 외 표준 라이브러리 I/O·JSON(Phase 5+), 계약 절(`requires`/`ensures`/`invariant`, Phase 7). 상세 내역은 [Phase 2 점검 보고서](../design/value-phase-report.md#3-값-모델의-남은-항목과-phase-2-공백)에 기록하였다.
- **단계 제한 기록 항목:** 기준 `tests/ui/pass/remediation_r2_memory.avo`는 100만 회 반복(~5,500만 MIR 문장)으로 인터프리터 기본 단계 한도(5,000만)를 초과하므로 `tests/run/expected-differences.json`에 `known_mismatch=1`로 유지한다.
- **관찰된 기준 구현 제약:** 고정 기준 컴파일러(`40cfdff`)의 네이티브 코드 생성은 `u64.to_str()`, `[bool].sorted()`, `[f32].sorted()`, 일부 `u64` `const` 참조를 `E4017`로 거부하나 Avo는 모두 지원한다. 또한 소프트웨어 IEEE 754 엔진은 정준 양의 quiet NaN(`0x7FF8_0000_0000_0000`, `total_cmp`에서 `+inf` 뒤)을 생성해 x86-64 하드웨어 `0.0 / 0.0`의 음의 quiet NaN(`0xFFF8_0000_0000_0000`, `-inf` 앞)과 NaN 부호 비트에서만 다르다.
- **Windows 미검증:** `avocet.exe` 빌드, 네이티브 Windows 스위트 및 `--linux` WSL 경로는 Windows 환경에서 재검증이 필요하다.

## 결정 사항과 관련 자료

1. **순수 정수 소프트웨어 IEEE 754 (`src/ieee754.avo`):** RFC-0001 자기 빌드 부분집합의 부동소수 산술 금지 제약을 지키면서도 `f32`/`f64` 사칙·`sqrt`·변환·파싱·Dragon4 최단/고정/과학 형식화를 정확히 구현하기 위해 `Float`을 원시 `u64` 비트로 표현하고 `U128`/`BigUInt` 기반 소프트웨어 엔진을 작성했다.
2. **기준 구현과 일치하는 정적 vs 런타임 경계 (`src/check_const.avo`, `src/check_expr.avo`, `src/lower.avo`):** `const` 내부에서만 산술/변환/시프트/`clamp` 위반을 컴파일 오류로 보고하고 일반 식은 런타임 트랩(종료 코드 `101`)으로 유지했다. 정적 `E3023`은 불변 리스트와 최상위 불변 지역 인덱스에만 적용하고 도달 불가 `if` 분기를 제외했으며, 알려진 0 범위 보폭은 정적 `E4001`, 가변 0 보폭은 런타임 `E3099`로 맞췄다.
3. **모듈 구조 (`src/check_expr.avo` 3,776줄):** 전체 33개 모듈(33,640줄) 모두 5,000줄 상한 이내이며 신규 기능은 `src/ieee754.avo`(1,464줄)와 `src/interp_builtins.avo`(555줄)로 분리했다. `src/check_expr.avo`는 기존 3,633줄에서 143줄 증가했으나 단일 식 검사 규칙을 여러 파일로 쪼개지 않고 유지했다.

## 다음 작업과 일정 변경

Phase 2(Value)를 완료하고 [개발 일정](../schedule.md)의 Phase 2 상태를 갱신하였다. 다음 주차에서는 Phase 3(Ownership: `own*` 소유권·생명주기·`E2041` 배타적 가변 별칭 분석 및 RC/COW 변환)으로 진행한다. Windows 호스트에서 Week 07–10 전체 검증을 수행해야 한다.
