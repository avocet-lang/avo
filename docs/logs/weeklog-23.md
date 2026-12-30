# Week 23 개발 로그

- **주차**: 23
- **기간**: 2026-12-30
- **관련 작업 계획**: [Week 23](../weekplan/weekplan-23.md)
- **검증 환경**: Linux, GCC 13, clang 19. Windows에서는 실행하지 못했다.

## 수행한 작업

- (W23-01) 캡처 시점, 효과의 종류와 순서, 출력 버퍼를 비우는 때를 [클로저와 외부 효과](../design/closures-and-effects.md)로 정했다.
- (W23-02) `std.fs`(비동기 함수 제외), `path`, `env`, `io`, `process`, `time`을 검사기에서 C 런타임까지 연결했다. `Duration`과 `Instant`는 `i64` 나노초로 표현한다. 인터프리터도 `process.run`을 뺀 모두를 실행한다.
- (W23-03) 효과 순서, 종료, 넘침, 파일, 자식 프로세스의 프로그램 7개(`tests/run/135`–`141`)와 런타임 시험(`runtime/tests/system.c`)을 추가했다.
- (W23-04) 최적화와 백엔드가 지켜야 할 불변식 7개를 같은 문서에 적었다.
- (W23-05) 이 로그와 추적표, 일정, README, 관련 RFC를 갱신했다. 외부 자원의 시험이 생겨 Phase 4의 남은 조건을 채웠다.

## 검증

| 대상 | 결과 |
| --- | --- |
| `node scripts/compare-native.mjs --no-build` | 프로그램 343개를 구성 3개에서 1,029회 실행. 870회는 인터프리터, 159회는 기준 컴파일러와 비교해 모두 같음. 37개는 `E4017` |
| `node scripts/compare-run.mjs --no-build` | 실행 프로그램 141개 중 137개가 기준 컴파일러와 같음. 1개는 네이티브로만 비교, 3개는 의도한 차이 |
| `node scripts/test-runtime.mjs --no-build` | 시험 묶음 7개, 구성 4개에서 40회 통과 |
| `node scripts/test-build.mjs --no-build` | 27가지 통과. 표준 출력·오류·입력이 섞이는 순서와 프로그램 인자 포함 |
| `node scripts/check-own.mjs --no-build` | 실행 프로그램 141/141, `pass` 테스트 180/180 |
| `node scripts/compare-check.mjs --no-build` | 진단 299/342 일치, 미지원 37, 알려진 차이 6 |
| `node scripts/check-scale.mjs --no-build` | 120축 통과 |
| 결함 주입 | 운영체제 계층에 결함 19개를 하나씩 넣어 15개 검출. 놓친 4개 중 2개는 시험을 보강했고, 2개는 경쟁 상태나 다른 C 라이브러리에서만 드러난다. |
| 인라인 테스트 | 213/213 |

결함 주입은 손으로 했고 저장소에 스크립트가 없다.

## 결정과 문제 해결

1. `Duration` 계산의 넘침은 트랩이다. 기준 컴파일러는 틀린 값을 만들지만 명세의 정수 규칙과 맞지 않는다.
2. 표준 출력은 버퍼에 모으고, 밖에서 순서를 볼 수 있는 연산 앞에서 비운다. `print`마다 비우는 방식은 출력이 많은 프로그램을 느리게 한다.
3. 입력을 다 읽지 않고 끝난 자식은 `Err`를 만든다. 기준 컴파일러의 프로그램은 신호로 죽는다.
4. 운영체제 코드는 `avo_os.h` 뒤에 모았다. 오류 문구와 경로 계산은 두 운영체제가 함께 쓴다.
5. `process.exit`은 `defer`를 실행하지 않고 메모리도 해제하지 않는다. 운영체제가 회수한다.

## 미완 항목과 차단 요인

- `runtime/avo_os_windows.c`는 가짜 헤더로 형 검사만 했다. Windows에서 컴파일하거나 실행하지 못했다.
- `std.url`, `std.mime`, `std.json`과 비동기 파일 함수는 `E4017`이다. `src/lexer.avo`가 `json.decode<str>`를 쓰므로 자기 컴파일 전에 해결해야 한다.
- `avo run`과 `avo test`의 출력과 입력 제한은 [링크 노트](../design/link-notes.md#avo-run과-avo-test의-한계)와 같다.

## 다음 작업과 일정 변경

[Week 24](../weekplan/weekplan-24.md)에서 오류와 정리의 경로, 계약 절, 스택 넘침을 다룬다.
