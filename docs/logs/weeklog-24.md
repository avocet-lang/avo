# Week 24 개발 로그

- **주차**: 24
- **기간**: 2026-12-30
- **관련 작업 계획**: [Week 24](../weekplan/weekplan-24.md)
- **검증 환경**: Linux, GCC 13, clang 19. Windows에서는 실행하지 못했다.

## 수행한 작업

- (W24-01) 트랩, 오류 값의 전달, 산술 실패, 계약 절의 규칙과 경로마다의 정리를 [오류와 정리](../design/errors-and-cleanup.md)로 정했다.
- (W24-02) 계약 절과 구조체 불변식을 실행할 때 확인한다(`E3012`–`E3014`). 그전에는 `requires`·`ensures`를 거부했고 `invariant`는 진단 없이 무시했다. 스택 넘침은 출력을 비우고 위치를 알린 뒤 101로 끝난다. 시험에서는 그 시험만 실패한다.
- (W24-03) 기준 컴파일러의 `fail_runtime` 시험 7개를 `compare-run`과 `compare-native`에 넣었다. 프로그램 6개(`tests/run/142`–`147`)와 진단 시험 1개를 추가했다.
- (W24-04) `compare-native`에 `gcc -O0`를 넣어 네 구성의 결과를 비교하고, 차이와 공백을 [실행 단계 보고서](../design/execution-phase-report.md)에 적었다.
- (W24-05) 이 로그와 추적표, 일정, README, 관련 설계 문서를 갱신했다.

## 검증

| 대상 | 결과 |
| --- | --- |
| `node scripts/compare-native.mjs --no-build` | 프로그램 375개를 구성 4개에서 1,500회 실행. 1,272회는 인터프리터, 228회는 기준 컴파일러와 비교해 모두 같음 |
| `node scripts/compare-run.mjs --no-build` | 실행 프로그램 147개 중 141개가 기준 컴파일러와 같음. 1개는 네이티브로만 비교, 5개는 의도한 차이. `pass` 시험 165개와 `fail_runtime` 7개 일치 |
| `node scripts/check-own.mjs --no-build` | 실행 프로그램 147/147, `pass` 시험 201/201 |
| `node scripts/compare-check.mjs --no-build` | 진단 323/343 일치, 미지원 16, 알려진 차이 4 |
| `node scripts/test-build.mjs --no-build` | 29가지 통과. 스택 넘침 2가지 포함 |
| `node scripts/test-runtime.mjs --no-build` | 시험 묶음 7개, 구성 4개에서 40회 통과 |
| `node scripts/check-scale.mjs --no-build` | 122축 통과 |
| `compare-parse`, `compare-lex`, `check-mir`, `check-layout`, `check-release` | 통과 |
| 스택 확인의 비용 | `fib(42)`를 GCC와 clang에서 3회씩 실행. 확인이 없을 때와 1% 안에서 같음 |
| 인라인 테스트 | 214/214 |

## 결정과 문제 해결

1. 계약 절은 불린 함수가 확인한다. 함수 값과 트레이트 호출에서도 빠지지 않고 호출 자리마다 코드가 늘지 않는다.
2. `ensures`는 `defer` 다음에 확인한다. 호출한 쪽이 보는 상태를 검사하기 위해서이며 기준 컴파일러와 같다.
3. 검사하는 값을 바꾸는 절은 `E2042`로, `ensures` 밖의 `old`는 `E1027`로 거부한다. 기준 컴파일러는 받아들인 뒤 실행에서 실패하거나 틀린 값을 읽는다.
4. 불변식은 명세의 문장대로 필드에 직접 대입할 때만 확인한다. 바깥 구조체와 원소 대입은 확인하지 않는다.
5. 스택 넘침은 신호 처리기 대신 함수 입구에서 확인한다. 순환 호출에 속한 함수만 대상이라 비용이 측정되지 않는다.
6. 구성 네 개를 동시에 실행하면서 같은 임시 폴더를 쓰는 시험이 가끔 실패했다. 구성마다 임시 폴더를 나누었다.

계약은 Phase 7의 범위지만 기준 컴파일러의 실패 시험과 비교하는 데 필요해 앞당겼다.

## 미완 항목과 차단 요인

- Windows의 스택 한도와 링커 옵션은 가짜 헤더로 형 검사만 했다.
- 트레이트 메서드 선언의 계약 절은 `E4017`이다. 상속의 의미를 Week 34에서 정한다.
- 지역 변수가 256 KiB를 넘는 함수를 깊은 재귀에서 부르면 확인보다 먼저 스택이 넘칠 수 있다.

## 다음 작업과 일정 변경

[Week 25](../weekplan/weekplan-25.md)에서 대상별 호출 규약을 정한다.
