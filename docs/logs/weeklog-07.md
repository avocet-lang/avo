# Week 07 개발 로그

- **주차**: 07
- **기간**: 2026-12-29
- **관련 작업 계획**: [Week 07](../weekplan/weekplan-07.md)

## 수행한 작업

- (J07-01) 제네릭·트레잇·타입 추론·가변성·scope-bound 타입·속성의 계약을 [설계 문서](../design/generics-traits-mutability.md)에 정리하고 검사기와 HIR에 구현하였다. `src/check_gen.avo`, `src/check_attr.avo`, `src/check_safety.avo`를 추가하였다. (W07-01, W07-02)
- (J07-02) HIR의 사용 지점마다 확정된 타입 인자를 보존하고, 도달 가능한 단형화 인스턴스를 수집한다. 끝없는 인스턴스화는 깊이 64에서 `E4001`로 거부한다. (W07-01)
- (J07-03) AST·검사기·HIR의 타입 표현 일치와 잘못된 입력을 `src/check_test.avo`와 `tests/check/`에서 검증하였다. (W07-03)
- (J07-04) `compare-check.mjs`가 `fail_syntax` 스위트의 `avo check` 전체 출력도 비교하도록 확장하였다. (W07-03)
- (J07-05) 남은 타입 범위와 Phase 1 완료 근거를 [Phase 1 점검 보고서](../design/type-phase-report.md)에 기록하였다. (W07-04)
- (J07-06) 검토에서 찾은 결함을 수정하였다: 구문 오류 뒤의 허위 의미 진단, 제네릭 생성자 필드로의 기대 타입 전달 누락, 같은 `impl` 중복의 반복 보고.

구현은 Antigravity(Gemini 4 Neon high)가 수행하였다. 검토와 재검증, 추가 탐침 프로그램 비교는 Claude Code가 수행하였다.

## 검증

| 대상 | 방법 및 실행 환경 | 결과와 근거 |
| --- | --- | --- |
| 인라인 테스트 | 기준 커밋 `avocet test`, Linux | 52건 통과 |
| 자기 소스 검사 | `avo check src/main.avo`, Linux | 오류·경고 0건, HIR 검증기 위반 없음 |
| 어휘·구문 회귀 | `compare-lex.mjs`, `compare-parse.mjs`, Linux | 통과 |
| 타입 진단 비교 | `compare-check.mjs`, Linux | 315개 중 일치 261, 미지원(`E4017`) 46, 원인을 기록한 불일치 8, 미기록 불일치 0 |

Week 06과 같은 275개만 보면 일치는 153개에서 221개로 늘었다. 위 결과는 모두 Linux에서 얻었으며 **Windows는 실행 환경이 없어 검증하지 못했다.**

이번 주부터 Linux 호스트(Ubuntu 24.04, rustc 1.100.1)에서 작업한다. 기준 커밋 `40cfdff`를 `.avocet/week03-pinned-40cfdff`에 다시 추출해 빌드했다. 추출한 파일은 1,645개이고 커밋 트리가 `../avocet`의 같은 커밋과 일치한다. [기준선 문서](../research/baseline/pinned-40cfdff.md)의 `Cargo.lock` 해시는 CRLF 체크아웃의 값이라 LF 파일의 해시와는 다르다. 반복 검증에는 디버그 단언과 오버플로 검사를 유지하고 최적화만 켠 빌드(`target-linux-opt`)를 쓴다. 두 빌드의 테스트·진단·기준선 결과는 시간과 임시 경로를 빼면 같다.

## 미완 항목과 차단 요인

- 불일치 8건은 FFI(Phase 6) 3건, 별칭 분석(Week 13) 2건, 계약과 비동기 각 1건, 기준 구현도 실패하는 파서 전용 테스트 1건이다.
- 매개변수가 있는 트레잇 바운드(`T: Trait<U>`)와 `std.json` 유도의 중첩 한계는 완전히 검증하지 않았다.
- Windows에서 전체 스위트를 다시 실행해야 한다.

## 결정 사항과 관련 자료

명세에 근거가 있어 기준 구현과 다르게 유지하는 동작은 다음과 같다. 근거와 위치는 [설계 문서 §7](../design/generics-traits-mutability.md)과 `tests/check/expected-differences.json`에 있다.

1. 사용자 타입의 연관 함수(`Cnt.new()`)를 허용한다. 기준 구현은 `E4002`로 거부한다.
2. `impl<T: Named>`의 바운드를 본문과 사용 지점에서 검사한다.
3. 타입 인자 개수 오류를 타입 표기 위치의 `E4003`으로 보고한다.
4. 호출되지 않는 함수의 시그니처에 있는 미정의 타입도 `E4002`로 보고한다.

기준 구현은 타입이 끝없이 커지는 제네릭 재귀에서 종료하지 않고 메모리를 계속 사용한다. 이런 입력으로 비교할 때는 시간과 메모리 제한이 필요하다.

## 다음 작업과 일정 변경

Week 08의 값 생성·초기화와 HIR → MIR 최소 경로를 진행한다.
