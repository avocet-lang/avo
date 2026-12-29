# Phase 2 완료 점검 보고서: SC-02 값 모델, MIR과 독립 인터프리터

- **작성일**: 2026-12-29
- **대상 단계**: Phase 2 (Week 08–10) · SC-02 값 의미론, L5 MIR·검증기, 수치·컬렉션, 독립 MIR 인터프리터
- **관련 문서**: [RFC-0001](../rfcs/0001-compiler-architecture.md), [MIR 설계](mir.md), [값 의미론 설계](value-semantics.md), [수치와 컬렉션 설계](numeric-and-collections.md), [추적표](traceability.md), [Week 10 계획](../weekplan/weekplan-10.md)

---

## 1. Phase 2 구현 완료 범위와 모듈 위치

Week 08–10에 걸쳐 평탄 배열 기반 L5 MIR, 불변식 검증기(M-01–M-05), 값 의미론(SC-02)과 수치·컬렉션 전체의 실행 기준 의미를 C 백엔드와 독립된 MIR 인터프리터로 구현하고 기준 컴파일러(`40cfdff`)와 대조 검증하였다.

| 영역 | 구현 모듈 | 완료된 범위 |
| --- | --- | --- |
| **소프트웨어 IEEE 754** | `src/ieee754.avo` (1,464줄) | RFC-0001 자기 빌드 부분집합을 준수하는 순수 정수(`u64`/`i64`) 기반 IEEE 754 binary32(`f32`)·binary64(`f64`) 연산(`+`/`-`/`*`/`/`/`sqrt`, round-to-nearest-even, subnormal, `±0.0`/`±inf`/`NaN`), 비교·`total_cmp`·`min`/`max`/`abs`, `int`/`u64`↔`f32`/`f64` 변환, 정확한 십진/과학 표기 파싱, Dragon4 최단 십진 형식화, `to_fixed`, 과학 표기(`{x:e}`) |
| **상수 평가·정적 검사** | `src/check_const.avo` (668줄), `src/check_std.avo` (635줄), `src/check_env.avo` (1,346줄), `src/check_expr.avo` (3,776줄), `src/check.avo` (1,775줄) | 전체 스칼라 `const` 평가(`i8..i64`, `u8..u64`, `f32`/`f64`, `bool`, `str`, 비트·시프트 `E3024` 연산자 위치, 변환 `E3021`, 0 나눗셈 `E3020`, `clamp` `E3025`, `std.math.sqrt` 및 float `abs`/`min`/`max`/`sqrt`, 문자열 순서 비교 `< <= > >=` `E4007` 거부), 불변 리스트/인덱스 정적 범위 검사(`E3023` 대괄호 `[` 위치, 최상위 불변 지역만 대입, 도달 불가 `if` 분기 제외), 알려진 0 범위 스텝 정적 거부(`E4001`), 리스트 `i64` 인덱스 검사(`Never` 허용), 형식 지정자(`width <= 4096`, `precision <= 64`, 정수 `.precision` 거부 `E4016`) |
| **L5 MIR·검증** | `src/mir.avo` (610줄), `src/lower.avo` (2,372줄), `src/verify.avo` (1,352줄) | 값 생성·분해·단형화·대입·복합 대입(명세 §5 순서)·직접/`mut` 호출·제어 흐름(`if`/`while`/`for` 범위·리스트/`and`/`or`/`assert`/`return`)·`??`/`unwrap_or`(`Coalesce`)·내장 메서드(`str`, `[T]`, `{K: V}`, 수치, `bool`, `clone`, `std.math.sqrt`, `range.enumerate`)·인라인 람다/`FnRef` 어댑터(`Option.map`, `Result.map`, `Result.map_err`, 리스트 `map`/`filter`/`any`/`all`/`count`/`find`/`fold`/`sort_by` 안정 병합 정렬), `[`·`<<`/`>>`·제수(`Div`/`Mod`) 원본 위치 보존, 희소 역방향 도달성 기반 선형 시간 M-01–M-05 검증 |
| **독립 MIR 인터프리터** | `src/interp_val.avo` (814줄), `src/interp_ops.avo` (563줄), `src/interp_builtins.avo` (555줄), `src/interp.avo` (1,583줄), `src/main.avo` (361줄) | 평탄 COW 값 아레나(단일 블록 비스칼라 임시값 해제 + 직접 지역 `mut` 내장 메서드 무복사 이동으로 루프 갱신/`push` COW 복사 0회), 모든 정수 폭·`u64`·`f32`/`f64` 연산·변환·형식화, 구조적 동등성(NaN 비반사성·`+0.0 == -0.0`·맵 순서 무관·부재 키 vs 저장된 `none`), 전체 내장 메서드, 트랩 코드·위치(`E3020`/`E3021`/`E3023`/`E3024`/`E3025`/`E3099`, 종료 코드 `101`), 힙 프레임 호출 깊이 한도 `100,000` |

전체 33개 모듈(33,640줄) 모두 RFC-0001의 5,000줄 상한을 준수하며, 신규 모듈은 역할별로 분리해 1,600줄 이내로 유지하였다(`src/check_expr.avo`만 기존 3,633줄에서 3,776줄로 증가했으나 단일 식 검사 규칙을 쪼개지 않고 유지).

---

## 2. 정량 검증 근거 (Linux 네이티브)

모든 명령은 고정 부트스트랩 컴파일러(`.avocet/week03-pinned-40cfdff/target-linux-opt/debug/avocet`)와 `target-linux/debug/avo`로 Linux x86-64 환경에서 실행하였다.

| 검증 대상 | 명령 | 결과 |
| --- | --- | --- |
| 부트스트랩 빌드 | `avocet build -o target-linux/debug/avo` | 성공 (0 errors, 0 warnings, 2.6초) |
| 인라인 단위 테스트 | `avocet test` | **108/108 통과** (`ieee754` 3, `interp_val` 2, `interp_ops` 3, `interp` 8, `lower` 14, `verify` 19 포함) |
| 자기 소스 검사 | `./target-linux/debug/avo check src/main.avo` | **0 errors, 0 warnings**, HIR 검증 오류 0건 |
| 어휘 비교 회귀 | `node scripts/compare-lex.mjs --no-build` | **PASS** (`pass` 222/222, `fail_syntax` 32/32, 0.38초) |
| 구문 비교 회귀 | `node scripts/compare-parse.mjs --no-build` | **PASS** (`valid` 303/303, `fail_syntax` 32/32, 0.50초) |
| 타입·상수·정적 경계 비교 | `node scripts/compare-check.mjs --no-build` | **PASS** (총 **272/326 일치**, `tests/check` 26/26 [`numeric_and_bounds.avo` 완전 일치], 미지원 49, 기록된 불일치 5, 미기록 불일치 0, stale 0, 1.58초) |
| MIR 변환·검증 회귀 | `node scripts/check-mir.mjs --no-build` | **PASS** (golden 15/15, expected-errors 3/3, 변환 성공 **96** [Week 09 73 → +23], 미지원 129, 기준과 같은 거부 4, 실패 0, 1.84초) |
| 실행·트랩 의미 대조 | `node scripts/compare-run.mjs --no-build` | **PASS** (`tests/run` **67/67 일치** [신규 32건 전수 일치, `E3020`/`E3021`/`E3023`/`E3024`/`E3025`/`E3099` 줄·열 포함], `tests/ui/pass` 인라인 테스트 **76/178 일치** [Week 09 45 → +31; `numeric_w5.avo`, `std_core_collections.avo`, `remediation_r2_collections/widths/tuples/methods` 포함], 미지원 101, 기록된 불일치 1, 미기록 불일치 0, 20.0초) |
| 선형 시간 회귀 | `node scripts/check-scale.mjs --no-build` | **PASS** (**52/52 축** 전체 통과, 신규 5축 `builtin_methods`/`coalesce_chain`/`float_ops`/`list_adapters`/`static_bounds` 포함) |
| 적대적 탐침 | `.avocet/tmp/w10/run_probes.sh` (12건) + `run_adv*.sh` (29건) | 상수 체인·문자열 순서 `E4007`·중첩 정적 OOB·ties-to-even/`f32`/`f64` 비정규화 수·`9.999:.2e` 올림 및 `-0.0`/`NaN`/`inf` 형식·`clamp`/`insert`/범위 평가 순서·COW 별칭·`u64` 정렬/합/형식·UTF-8 슬라이스/패딩/파싱·어댑터 단락 평가/35원소 `sort_by` 안정성·`u64`/좁은 정수 시프트/오버플로 트랩·`bool`/`i64::MIN` 맵 키와 저장된 `none` 대조 확인 |

### 자기 소스(`src/main.avo`) MIR lowering 진척

| 시점 | `avo mir src/main.avo` `E4017` 건수 | 남은 미지원 구문 |
| --- | ---: | --- |
| Week 08 | 16,710건 | 15개 구문 |
| Week 09 | 3,699건 | 5개 구문 |
| **Week 10** | **1,946건** | **3개 구문** (`destructuring pattern` 1,579건, `match expression` 323건, `standard library call` 44건; 메서드 호출·`??` `E4017` **0건**) |

---

## 3. 값 모델의 남은 항목과 Phase 2 공백

Phase 2(SC-02 값 모델)를 닫으면서 다음 항목을 명시적 공백과 후속 단계 인수 항목으로 기록한다.

1. **제어 흐름·패턴·오류 전파 (`match`, `?`, `for` 맵/문자열, `defer`) — Phase 2/5 후속:**
   - `match` 식과 중첩 패턴(리터럴·열거형·Optional·Result·가드), `?` 조기 전파, `for (k, v) in map`, `for ch in str`, `defer`는 아직 `lower.avo`에서 `E4017`로 거부한다. (예: `tests/mir/unsupported_match.avo`, `unsupported_for_map.avo` 및 `avo mir src/main.avo`의 남은 1,943건 대부분.)
2. **사용자 정의 `impl` 메서드·트레이트 디스패치·일급 클로저·간접 호출 — 후속 단계:**
   - `HirExprKind.CallMethod` 중 사용자 `impl` 메서드(`extra_id >= 0`), `CallTrait`(`Display.show` 포함), 일급 함수값·클로저 변수(`FnRef` 값, `Lambda` 캡처 객체, `CallIndirect`)는 아직 `E4017`이다. 현재 `Option.map`/`Result.map`/`Result.map_err`와 리스트 어댑터는 인라인 람다(`|...| ...`)와 직접 함수 이름(`FnRef`)만 지원하며, 변수에 담은 클로저 전달(`result_and_optional_map.avo`의 `let inc = |p| p + 1; checked(1).map(inc)`)은 `E4017`로 명시 거부한다.
3. **`Pool<T>` / `Id<T>` 런타임 및 `E3026` — Phase 4:**
   - L3/L4 타입 검사·메서드·읽기 전용 필드는 완료했으나, MIR lowering과 128비트 핸들·세대 소진 트랩(`E3026`)·COW 풀 정체성 공유 실행은 Phase 4 레이아웃·런타임 단계 범위다.
4. **정적 배타적 가변 별칭 분석 (`E2041`) 및 소유권 변환(`own*`) — Phase 3:**
   - `swap(xs[i], xs[j])`, `f(p, p.x)` 같은 겹치는 가변 경로의 컴파일 타임 금지(`E2041`)와 `Dup`/`Drop`/`MakeUnique`·`Move` 전환은 Phase 3(`own*`) 범위다.
5. **표준 라이브러리 I/O·시스템·JSON 및 계약 절 (`requires`/`ensures`/`invariant`) — Phase 5–7:**
   - `std.math.sqrt` 외 `std.fs`/`std.path`/`std.time`/`std.env`/`std.io`/`std.process`/`std.url`/`std.mime`/`std.json`의 MIR 실행과 `Duration`/`Instant` 메서드는 Phase 5+ 범위다.
   - `requires`/`ensures`/`invariant` 계약 절(`E3012`–`E3014`)은 Phase 7 범위다(`float_f32_arithmetic.avo`, `float_f64_arithmetic.avo`, `explicit_numeric_casts.avo`, `mixed_const_float_interp.avo`가 계약 절로 인해 현재 `E4017`).
6. **관찰된 기준 컴파일러(`40cfdff`) 제약 및 차이:**
   - 기준 컴파일러의 네이티브 코드 생성은 `u64.to_str()`, `[bool].sorted()`, `[f32].sorted()`를 `E4017`로 거부한다(`"{u64_val}"`은 정상 동작). Avo는 세 기능 모두를 지원한다.
   - `tests/ui/pass/remediation_r2_memory.avo`는 100만 회 반복(~5,500만 MIR 문장)으로 인터프리터 기본 단계 한도(5,000만)를 초과해 `tests/run/expected-differences.json`에 기록되어 있다.
7. **Windows 및 `--linux` WSL 경로 미검증:**
   - 본 검증은 Linux x86-64 호스트에서 네이티브로 수행하였으며, Windows `avocet.exe` 빌드·실행 및 `--linux` WSL 배치 경로는 환경 제약으로 검증하지 못했다.

---

## 4. Phase 2 완료 판정 근거

- 모든 8종 정수 폭(`i8..i64`, `u8..u64`, `u64` 전 범위 포함)과 IEEE 754 `f32`/`f64`의 산술·비트·시프트·변환·특수값·메서드·최단/고정/과학 형식화가 `const` 평가와 MIR 인터프리터 양쪽에서 RFC-0001 자기 빌드 부분집합을 어기지 않고 동작한다.
- 리스트·맵·튜플·문자열·Optional/Result의 생성, 접근, COW 변경, 구조적 동등성(NaN 비반사성·맵 순서 무관·저장된 `none` 구별)과 내장 메서드가 기준 컴파일러와 `tests/run` 67/67, `tests/ui/pass` 76개 인라인 스위트, 적대적 탐침에서 100% 일치한다.
- 정적 컴파일 오류(`E3020`/`E3021`/`E3023`/`E3024`/`E3025`/`E4016`)와 런타임 트랩(종료 코드 `101`, 진단 코드 및 `[` 대괄호 등 원본 위치)이 기준 구현과 일치한다.
- 52개 규모 축 전체가 선형 시간 회귀를 통과하며 미지원 기능은 예외 없이 `E4017`로 거부한다.
