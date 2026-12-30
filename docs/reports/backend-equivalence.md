# 백엔드 비교: C11 백엔드와 기준 구현

- **기록일**: 2026-12-30 (Week 28)
- **기준**: avocet 0.1.7, 커밋 `40cfdff`
- **대상**: Linux x86-64 ([환경](environment-linux.md)). Windows는 [대상별 상태](#대상별-상태)에 있다.
- **관련 문서**: [백엔드 인터페이스](../design/backend-interface.md)

`avo`가 만든 실행 파일과 기준 구현이 만든 실행 파일의 진단, 표준 출력, 표준 오류, 종료 코드를 비교한 결과다. 두 구현이 모두 지원하는 프로그램에서 설명하지 못한 차이는 없다.

## 비교 결과

| 스크립트 | 비교한 것 | 결과 |
| --- | --- | --- |
| `compare-programs.mjs` | 기준 저장소에서 `tests/ui`를 뺀 시험, 예제, 벤치마크 파일 274개. C 라이브러리가 있어야 하는 8개는 `test-ffi.mjs`가 다룬다. | 시험 파일 103개와 프로그램 174개가 같다. 33개는 두 구현이 모두 거부한다. 44개는 Avo가 `E4017`로 거부한다. |
| `test-ffi.mjs` | C 라이브러리를 부르는 프로그램 17개, 진단 14개 파일, 위와 같은 C 컴파일러 설정 | [정해 둔 차이](../rfcs/0008-ffi.md#호환성과-영향-범위)를 빼고 같다. |
| `compare-native.mjs` | 이 저장소의 시험과 `tests/ui`의 프로그램 382개, C 컴파일러 설정 네 가지(GCC `-O0`·`-O2`·ASan, clang `-O2`) | 인터프리터와 1,292회, 기준 구현과 236회 비교해 모두 같다. |
| `compare-codec.mjs` | JSON·URL·MIME의 무작위 입력 25,600개 | [알려진 차이](../design/json-and-url.md#알려진-차이) 4건을 빼고 같다. |
| `compare-check.mjs` | `tests/ui`의 정적 진단 345개 파일 | 325개가 같다. 16개는 미지원 구문, 4개는 기록한 차이다. |

한 파일이 시험과 `main`을 모두 가지면 두 번 센다. `compare-programs.mjs`는 출력이 시각이나 임시 경로에 달린 부분을 비교하지 않으며, 파일마다의 결과는 `--list`로 볼 수 있다.

## 차이

두 구현이 모두 실행하지만 결과가 다른 경우다.

| 차이 | 근거 |
| --- | --- |
| `defer` 안에서 `return`한 뒤의 나머지 `defer` | 명세 §6.1. `tests/run/expected-differences.json` |
| `Duration` 계산의 넘침은 트랩한다. | [클로저와 외부 효과](../design/closures-and-effects.md#시간) |
| 맵에서 키를 지운 뒤의 순회 순서 | 명세가 정하지 않았다. |
| 고정한 리스트를 C의 `mut` 인자로 넘기면 고정된 버퍼에 쓴다. | [RFC-0008](../rfcs/0008-ffi.md#값과-메모리) |
| JSON·URL의 경계 사례 | [JSON과 URL](../design/json-and-url.md#알려진-차이) |
| 메모리 부족과 스택 넘침의 문구, 넘치는 깊이 | [오류와 정리](../design/errors-and-cleanup.md) |

진단의 차이는 `tests/check/expected-differences.json`에 항목마다 근거와 함께 있다. 타입의 일부를 정할 수 없는 변수(`let r = Ok(1)`)도 여기에 속한다. Avo는 `E4001`로 타입을 적게 하고 기준 구현은 그대로 받아들인다.

## 지원하지 않는 구문

모두 위치가 있는 `E4017`이며 실행 파일을 만들지 않는다.

| 구문 | `compare-programs`에서 거부한 수 | 다룰 곳 |
| --- | --- | --- |
| `use py` | 9 | 정하지 않음 |
| 헤더를 찾을 수 없는 `use c` | 2 | `-I`로 폴더를 준다. SQLite 예제는 그렇게 실행해 확인했다. |
| C가 보관하는 콜백 | 0 | Phase 8 |
| `std.par` | 11 | Phase 8 |
| `std.http`, `std.net`, `std.db` | 10 | Phase 8 이후 |
| `task.*`, `async` 블록 | 7 | Phase 8 |
| `std.tensor` | 5 | 정하지 않음 |
| `mut` 인자를 받는 함수를 값으로 쓰기 | 0 | 기준 구현도 거부한다. |
| `fs.read_text_async`, `write_text_async` | 0 | Phase 8 |
| 트레이트 메서드 선언의 계약 절 | 0 | Week 34 |

한 프로그램에 여러 구문이 있으면 처음 보고된 것으로 센다.

## 외부 도구 의존성

| 도구 | 쓰는 때 | 없으면 |
| --- | --- | --- |
| C11 컴파일러(GCC 또는 clang)와 그 링커 | `avo build`, `run`, `test` | C 컴파일러를 찾지 못했다는 오류로 끝난다. `--emit-c`까지는 필요 없다. |
| C 라이브러리와 `libm` | 만든 실행 파일 | 실행할 수 없다. 쓰는 함수는 [RFC-0007](../rfcs/0007-runtime-abi.md#c-라이브러리)에 있다. |
| 기준 `avocet` | 첫 `avo`의 빌드, 비교 시험 | 이미 만든 `avo`로 다음 `avo`를 만들 수 있다([자기 빌드 범위](../design/bootstrap-scope.md)). 비교 시험은 하지 못한다. |
| Node.js, clang | 시험 스크립트 | 시험만 하지 못한다. |

만든 실행 파일은 기준 구현의 런타임이나 백엔드를 링크하지 않는다. 기준 구현으로 만든 첫 `avo`는 그 런타임을 쓰고, 그 `avo`로 다시 만든 것은 쓰지 않는다.

## 대상별 상태

| 대상 | 상태 |
| --- | --- |
| Linux x86-64 | 위의 결과 전부 |
| Windows x86-64 (MinGW) | Windows용으로 만든 명령을 Linux에서 실행해 프로그램 158개가 인터프리터와, 13개가 기준 구현이나 정해 둔 결과와 같다. 그중 하나는 Avo 자신의 테스트다. 링크와 운영체제 계층은 실행하지 못했다([RFC-0007](../rfcs/0007-runtime-abi.md#검증-계획과-결과)). |
| Windows x86-64 (MSVC) | 지원하지 않는다. |

## 미결 사항

- Windows 호스트에서 같은 스크립트를 실행한다.
- `avo run`과 `avo test`는 출력을 끝난 뒤에 보이고 입력을 전달하지 않는다([링크 노트](../design/link-notes.md#avo-run과-avo-test의-한계)).
- 인터프리터는 JSON과 `process.run`을 실행하지 않는다. 이 기능은 번역한 프로그램을 기준 구현과 직접 비교해 확인한다.
