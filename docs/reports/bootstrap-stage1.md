# 부트스트랩 1세대: 기준 컴파일러로 빌드한 Avo

- **기록일**: 2026-12-30 (Week 30)
- **기준**: [부트스트랩 환경과 재현 절차](bootstrap-environment.md), [자기 빌드 범위](../design/bootstrap-scope.md)
- **원자료**: [Linux의 결과](results/bootstrap-linux.json). `node scripts/bootstrap.mjs`가 만든다.

Rust로 작성한 기준 `avocet`으로 Avo를 빌드하고, 그 `avo`가 기준과 같게 동작하는지 확인했다. Linux에서는 설명하지 못한 차이가 없다. **Windows에서는 실행하지 못했다.**

## 실행 파일

| 항목 | Linux x86-64 | Windows x86-64 |
| --- | --- | --- |
| 빌드 | `avocet 0.1.7`, 약 6초 | 실행하지 못함 |
| 크기 | 124 MB (디버그 빌드) | - |
| 동적 라이브러리 | `libc`, `libm`, `libgcc_s` | - |
| 기준 구현의 코드 | 들어 있다. 이름에 `avocet`이 있는 기호가 13,983개다. | - |

SHA-256은 원자료에 있다. 같은 호스트와 경로에서는 다시 빌드해도 같은 파일이 나왔다. 다른 경로에서 빌드한 기준 컴파일러로 만들면 해시는 달라지지만, 그 `avo`가 만드는 C 코드는 같았다.

1세대에는 기준 구현의 런타임이 정적으로 들어간다. 부트스트랩의 출발점이므로 허용한다. 1세대가 만드는 실행 파일에는 `runtime/`의 코드와 C 라이브러리만 들어간다.

| 쓰는 때 | 필요한 것 |
| --- | --- |
| 1세대를 빌드할 때 | 기준 `avocet`과 그 런타임, 시스템 링커 |
| 1세대로 프로그램을 빌드할 때 | `runtime/`, C11 컴파일러와 링커. 기준 구현은 필요 없다. |
| 만든 프로그램을 실행할 때 | C 라이브러리와 `libm` |

## 기준선과의 비교

Week 03에 기준 컴파일러로 기록한 [기준선](../research/baseline/pinned-40cfdff.md)의 사례를 1세대로 실행해 비교했다. Linux에서 기록한 13건과 Windows에서 기록한 13건이 모두 같다.

| 사례 | 비교한 것 | 결과 |
| --- | --- | --- |
| 구문·타입·별칭·scope-bound 오류 | 종료 코드, 진단의 코드와 위치 | 같음 |
| 정상 프로그램의 `check`, `test`, `build`와 실행 | 종료 코드, 출력, 테스트의 이름과 결과 | 같음 |
| 0으로 나누기, 연산자 우선순위 | 종료 코드, 출력, 트랩 코드 | 같음 |

버전 출력과 LLVM을 쓰는 Release 빌드 2건은 Avo에 해당하는 명령이 없어 비교하지 않는다.

## 전체 시험

스크립트와 인라인 테스트 22벌이 모두 통과했다. 차이는 다음과 같이 분류한다. 목록에 없는 차이가 나오면 스크립트가 실패한다.

| 분류 | 수 | 목록 |
| --- | --- | --- |
| Avo가 지원하지 않는 구문. `E4017`로 거부한다. | `tests/ui` 16개 파일, 기준 저장소의 프로그램 44개 | [지원하지 않는 구문](backend-equivalence.md#지원하지-않는-구문) |
| 명세나 설계 문서를 따라 기준 구현과 다르게 정한 것 | 정적 진단 7개 파일(`tests/check`), 실행 예제 5개(`tests/run`) | `tests/check/expected-differences.json`, `tests/run/expected-differences.json` |
| 규칙 위반에 더해 기준 구현이 자신의 미지원 진단을 겹쳐 내는 것 | `tests/check` 1개, `tests/ui` 1개 파일 | `tests/check/expected-differences.json` |
| 미지원 구문이 섞인 진단 시험, 구문만 보는 시험 | `tests/ui` 3개 파일 | 같음 |
| 시험 방법의 차이: 컴파일 오류일 때의 요약, 인터프리터의 단계 한도 | `tests/ui` 2개 파일 | `tests/run/expected-differences.json` |
| JSON·URL의 경계 사례 | 4건 | [JSON과 URL](../design/json-and-url.md#알려진-차이) |
| 원인을 모르는 차이 | 없음 | - |

## 운영체제별 상태

| 항목 | Linux | Windows |
| --- | --- | --- |
| 1세대의 빌드와 시험 | 통과 | 실행하지 못함 |
| 기준선 사례 | Linux와 Windows의 기록 모두와 같음 | 실행하지 못함 |
| Windows용으로 만든 코드 | Linux에서 실행해 프로그램 171개와 런타임 시험 7벌 통과. Avo 자신의 테스트 228개도 Windows용 코드로 통과한다. | 실행하지 못함 |
| 운영체제 계층(`avo_os_windows.c`), 링크, 콘솔 | 확인할 수 없음 | 실행하지 못함 |

Windows용 코드의 시험은 호출 규약, `long`의 크기, 구조체의 전달처럼 컴파일러가 정하는 부분을 확인한다. 파일, 프로세스, 시간, 인자 해석은 확인하지 못한다.

## 차단 항목과 후속 작업

| 항목 | 막고 있는 것 | 다음 |
| --- | --- | --- |
| Windows의 1세대 빌드와 시험(W30-03) | Windows 호스트와 MinGW-w64 | 호스트가 생기면 `node scripts/bootstrap.mjs`를 실행한다. 결과는 `results/bootstrap-windows.json`에 남는다. |
| 2세대와 그 뒤의 비교 | Windows 호스트의 실행이 남음 | [2세대 보고서](bootstrap-stage2.md)에 Linux의 자기 빌드, 동작 비교, 링크 검사 결과가 있다. 후속 세대의 바이너리 재현성 판정은 [Week 32](../weekplan/weekplan-32.md)에서 다룬다. |
