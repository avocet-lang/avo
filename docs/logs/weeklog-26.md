# Week 26 개발 로그

- **주차**: 26
- **기간**: 2026-12-30
- **관련 작업 계획**: [Week 26](../weekplan/weekplan-26.md)
- **검증 환경**: [Linux x86-64](../reports/environment-linux.md). Windows에서는 실행하지 못했다.

## 수행한 작업

- (W26-01) 런타임 헤더의 인자와 결과에 소유권 표시를 달고, 기호·값 표현·오류 전달·버전 규칙을 [RFC-0007](../rfcs/0007-runtime-abi.md)로 정했다. [기호 목록](../design/runtime-symbols.md)은 헤더에서 만든다.
- (W26-02) 생성된 코드와 런타임이 `AVO_ABI_VERSION`을 확인한다. `avo build`는 찾은 런타임의 버전을 먼저 읽는다. 쓰지 않는 함수 두 개를 없애고 내부 함수 두 개를 인터페이스에서 뺐다.
- (W26-03) `scripts/check-runtime-abi.mjs`가 정의, 이름, 소유권 표시, 사용 여부, 지문과 실패 경로 네 가지를 확인한다. `scripts/test-windows-target.mjs`는 런타임과 프로그램을 Windows x64용 코드로 만들어 Linux에서 실행한다.
- (W26-04) `scripts/env-info.mjs`가 도구의 버전과 입력의 해시를 기록한다.
- (W26-05) 이 로그와 추적표, 일정, README를 갱신했다.

## 검증

| 대상 | 결과 |
| --- | --- |
| `node scripts/check-runtime-abi.mjs --no-build` | 외부 함수 144개, 헤더 안 함수 119개, 번역한 프로그램 350개, 실패 경로 4가지 통과 |
| `node scripts/test-windows-target.mjs --no-build` | 프로그램 156개가 인터프리터와 같음. 런타임 시험 6벌 통과 |
| `node scripts/compare-native.mjs --no-build` | 프로그램 378개를 네 구성으로 실행해 통과 |
| 전체 검증 | 나머지 스크립트와 인라인 테스트 214개 통과 |

## 결정과 문제 해결

1. 버전은 정수 하나이고 같아야만 함께 쓴다. 올리는 것을 잊는 실수는 선언의 해시로 찾는다.
2. 인터페이스 함수마다 쓰는 프로그램이 있는지 확인했더니, 정수 폭별 연산과 변환 약 45가지를 네이티브로 실행한 적이 없었다. `tests/run/148`, `149`와 `tests/traps/`를 더했다. 결함은 나오지 않았다.
3. 메모리 부족이 `avo test`의 테스트 하나가 아니라 프로세스 전체를 끝내고 있었다. 문서에 적은 대로 테스트 하나만 실패하게 고쳤다.
4. clang의 `__builtin_setjmp`는 돌아온 뒤의 지역 변수를 보존하지 않아 Windows 대상 시험이 실패했다. 시험용 연결 코드가 Windows 규약의 보존 레지스터를 모두 저장하도록 바꾸었다. 런타임의 결함은 아니다.

## 미완 항목과 차단 요인

- Windows 호스트와 MinGW 도구가 없어 Windows에서의 링크, `avo_os_windows.c`, UCRT, 이진 입출력을 실행하지 못했다.

## 다음 작업과 일정 변경

[Week 27](../weekplan/weekplan-27.md)에서 백엔드 인터페이스를 정리하고 남은 미지원 구문을 줄인다.
