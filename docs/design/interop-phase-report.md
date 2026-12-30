# 상호운용 단계(Phase 6)의 결과와 잔여 작업

- **기준**: [RFC-0006](../rfcs/0006-target-abi.md), [RFC-0007](../rfcs/0007-runtime-abi.md), [RFC-0008](../rfcs/0008-ffi.md), [백엔드 인터페이스](backend-interface.md)
- **범위**: Week 25–28. Linux x86-64에서 확인했다. Windows용으로 만든 명령은 Linux에서 실행했고, Windows 자체에서는 실행하지 못했다.

## 계약과 구현

| 계약 | 정한 곳 | 구현 | 검증 |
| --- | --- | --- | --- |
| 대상별 배치와 호출 규약 | RFC-0006 | `src/codegen/layout.avo`, C 컴파일러 | `test-abi.mjs`, `check-layout.mjs` |
| 런타임의 함수, 소유권, 버전 | RFC-0007 | `runtime/avo_rt.h`, `src/build.avo` | `check-runtime-abi.mjs`, `test-runtime.mjs` |
| 백엔드가 받는 MIR과 실패 | 백엔드 인터페이스 | `src/codegen/emit_c*.avo` | `compare-native.mjs`, `compare-programs.mjs` |
| C 라이브러리의 값, 자원, 오류, 콜백 | RFC-0008 | `src/syntax/c_*.avo`, `src/sema/check_ffi.avo`, `src/codegen/emit_c_ffi.avo`, `runtime/avo_ffi.c` | `test-ffi.mjs` |

## 외부 경계의 확인 결과

| 사례 | Linux | Windows용 코드 |
| --- | --- | --- |
| 모든 폭의 정수와 실수, 레지스터와 스택의 인자 | 통과 | 통과 |
| 문자열, 리스트, `mut` 버퍼, 고정, 변수의 주소 | 통과 | 통과. 고정은 런타임 시험과 함께 확인 |
| 구조체를 값으로 넘기고 받기 | 통과 | 통과 |
| `NULL`, 상태 코드, 일찍 나갈 때의 해제 | 통과 | 통과 |
| 콜백, 중첩된 콜백, 콜백 안의 트랩 | 통과 | 통과 |
| 라이브러리 찾기와 링크 | 통과 | **실행하지 못함** |

누수와 잘못된 접근은 검사 빌드와 ASan·UBSan으로 찾는다. 시험용 라이브러리는 열려 있는 핸들의 수를 세므로 C 쪽의 누수도 결과에 드러난다.

## 차단 항목

| 항목 | 현재 동작 | 막고 있는 것 | 다룰 곳 |
| --- | --- | --- | --- |
| Windows 호스트의 링크와 실행 | 미검증 | Windows 호스트와 MinGW 도구 | 호스트 확보 후 |
| C가 보관하는 콜백 | `E4017` | 스레드와 대기열 | Phase 8 |
| Python FFI(`use py`) | `E4017` | CPython을 실행할 때 불러오는 런타임, GIL, `memoryview` | 정하지 않음 |
| 매니페스트의 `[native]` | 읽지 않는다. `-I`·`-L`·`-l`로 대신한다. | Avo가 매니페스트를 읽지 않는다. | 매니페스트를 다루는 작업 |
| MSVC | 지원하지 않는다. | 런타임이 GCC와 clang의 확장을 쓴다. | 정하지 않음 |

## 알려진 한계

- 전처리기는 GCC가 스스로 정의하는 매크로를 일부만 안다. 그런 매크로로 갈라지는 선언은 C 컴파일러와 다르게 읽을 수 있다. 원형이 어긋나면 래퍼를 컴파일할 때 오류가 난다.
- `W6030`은 함수의 이름으로 자원을 짐작한다. 이름이 다른 라이브러리는 경고하지 않는다.
- C 함수가 받은 크기를 넘어 쓰는 것은 막을 수 없다.

## 단계의 판정

배치, 호출 규약, 런타임 인터페이스, 백엔드와 C FFI의 계약을 정했고 구현이 Linux에서 정상·실패 경로를 통과했다. Windows는 이식 가능한 부분까지만 확인했으므로 두 운영체제의 검증이 끝난 것은 아니다. 남은 항목은 위 표의 차단 요인이 풀리면 이어서 한다.
