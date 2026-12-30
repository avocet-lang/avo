# Week 27 개발 로그

- **주차**: 27
- **기간**: 2026-12-30
- **관련 작업 계획**: [Week 27](../weekplan/weekplan-27.md)
- **검증 환경**: [Linux x86-64](../reports/environment-linux.md). Windows에서는 실행하지 못했다.

## 수행한 작업

- (W27-01) 백엔드가 받는 MIR의 조건, 출력, 실패를 알리는 방법을 [백엔드 인터페이스](../design/backend-interface.md)로 정했다.
- (W27-02) MIR에서 실행 파일까지의 경로는 Week 22부터 있었다. 이번 주에는 그 경로에서 빠져 있던 `std.json`, `std.url`, `std.mime`을 런타임과 백엔드에 더했다([JSON과 URL](../design/json-and-url.md)). 타입의 일부가 정해지지 않은 식(`Ok(1) == Ok(1)`)이 내부 오류로 끝나던 것을 고쳤다.
- (W27-03) `scripts/compare-programs.mjs`가 기준 저장소의 시험과 예제를 모두 두 구현으로 빌드해 비교하고, `scripts/compare-codec.mjs`가 무작위 입력으로 JSON·URL·MIME을 비교한다.
- (W27-04) 차이, 지원하지 않는 구문, 외부 도구와 미결 사항을 [백엔드 비교](../reports/backend-equivalence.md)에 적었다.
- (W27-05) 이 로그와 추적표, 일정, README, RFC-0004·0007을 갱신했다.

## 검증

| 대상 | 결과 |
| --- | --- |
| `node scripts/compare-programs.mjs --no-build` | 파일 282개. 시험 파일 102개와 프로그램 173개가 기준 구현과 같음 |
| `node scripts/compare-codec.mjs --no-build` | 입력 25,600개 통과. `--rounds`로 늘린 192만 개 입력도 씨앗 여러 개로 실행해, 찾은 차이를 고치거나 문서에 적음 |
| `node scripts/compare-native.mjs --no-build` | 프로그램 382개를 네 구성으로 실행해 통과 |
| 전체 검증 | 나머지 스크립트와 인라인 테스트 214개 통과 |

## 결정과 문제 해결

1. JSON은 타입마다 코드를 만들지 않고 런타임이 값 기술자를 읽어 처리한다. 구조체의 필드 이름과 불변식을 기술자에 더했으므로 런타임 ABI의 버전이 2가 되었다.
2. 값이 만들어지지 않는 미지의 타입은 명세대로 `()`로 둔다. 변수의 타입이 정해지지 않으면 `E4001`로 타입을 적게 한다. 기준 구현은 이런 변수를 받아들인다.
3. 지원하지 않는 구문 뒤에 따라 나오던 `E4001`을 없앴다. 사용자가 고칠 수 없는 오류이기 때문이다.
4. 도달하지 않는 코드에서는 `mut` 인자를 받는 함수의 값을 미지원으로 보고하지 않았다. 도달하는 코드와 같게 맞추었다.
5. `src/` 안에 `target` 폴더가 생기는 원인은 `avocet build src/main.avo`처럼 파일을 지정한 빌드였다. 저장소 루트에서 파일 없이 빌드하도록 README에 적었다.

## 미완 항목과 차단 요인

- Windows 호스트가 없어 링크와 운영체제 계층을 실행하지 못했다.
- FFI, 태스크, `std.par`·`tensor`·`net`·`http`·`db`는 `E4017`이다.

## 다음 작업과 일정 변경

[Week 28](../weekplan/weekplan-28.md)에서 C 라이브러리와의 연결을 구현한다.

## 추가 작업: `src/`의 폴더 구성

`src/` 바로 아래에 모여 있던 모듈 51개를 층별 폴더 7개(`base`, `syntax`, `sema`, `ir`, `interpreter`, `ownership`, `codegen`)로 옮겼다. 한 폴더에 둔 것은 언어의 제약이 아니었다. 구성과 규칙은 [RFC-0001](../rfcs/0001-compiler-architecture.md#파이프라인과-모듈)에 있고 `scripts/check-modules.mjs`가 검사한다. 소스는 `use` 줄만 바뀌었다. 옮기기 전후의 Avo로 각각 Avo를 C로 옮겨 비교하니 파일 경로와 타입의 표시 이름만 달랐고, 전체 검증을 통과했다. 이 로그보다 앞선 로그의 `src/…` 경로는 옮기기 전의 것이다.
