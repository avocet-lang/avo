# 메모리 단계(Phase 4)의 결과와 잔여 작업

- **기준**: [RFC-0002](../rfcs/0002-value-layout.md), [RFC-0003](../rfcs/0003-runtime-memory.md), [RFC-0004](../rfcs/0004-value-descriptors.md), [RFC-0005](../rfcs/0005-resources-and-pool-id.md), [RC와 COW](rc-cow.md)
- **범위**: Week 16–20과 외부 자원의 시험(Week 23). Linux x86-64에서 확인했다. Windows에서는 실행하지 못했다.

## 계약과 구현

| 계약 | 정한 곳 | 구현 | 확인 |
| --- | --- | --- | --- |
| 값과 객체의 배치 | RFC-0002 | `src/layout.avo` | `scripts/check-layout.mjs`가 GCC와 clang의 단언으로 대조 |
| 할당, 실패, 트랩, 종료 | RFC-0003 | `runtime/avo_mem.c` | `runtime/tests/memory.c`, 할당 실패 주입 |
| 타입별 해제 | RFC-0004 | `src/release.avo`, `runtime/avo_value.c` | `runtime/tests/value.c`, `scripts/check-release.mjs` |
| 참조 계수, COW, 컬렉션, 문자열 | RC와 COW | `runtime/avo_{value,list,map,str}.c` | `runtime/tests/{collections,strings}.c` |
| `defer`, `Pool`/`Id` | RFC-0005 | `src/lower.avo`, `src/interp_val.avo`, `runtime/avo_pool.c` | `tests/run/109`–`115`, `runtime/tests/pool.c` |
| 파일과 자식 프로세스의 정리 | RFC-0005 | `runtime/avo_sys.c`, `runtime/avo_os_posix.c` | `tests/run/137`, `141`, `runtime/tests/system.c` |

생성된 프로그램은 `scripts/compare-native.mjs`가 참조 계수 검사와 ASan·UBSan으로 실행한다. 런타임 시험은 GCC `-O2`, 검사 빌드(`AVO_RT_CHECK`), ASan·UBSan·LSan, clang `-O2`에서 실행한다. 규칙별 코드와 테스트는 [추적표](traceability.md)에 있다.

## 메모리 모델의 공백

| 공백 | 영향 | 다룰 곳 |
| --- | --- | --- |
| 참조 계수가 원자적이지 않다. | 값을 스레드 사이에 넘길 수 없다. pool 식별 번호의 발급도 같다. | Phase 8 |
| 탈출 분석의 결과를 스택 할당에 쓰지 않는다. | 모든 복합값이 힙에 있다. 정확성에는 영향이 없다. | 최적화 계획 |
| RC 제거와 FBIP가 없다. | 같은 이유로 느리다. 추진 조건은 [RC와 COW](rc-cow.md)에 있다. | 최적화 계획 |
| `T?`, `Id<T>?`에 niche 표현을 쓰지 않는다. | 명세가 적은 "할당 없는 `Id<T>?`"와 다르다. 관찰되는 동작은 같다. | 최적화 계획 |
| 스택 넘침이 트랩이 아니라 운영체제의 오류로 끝난다. | 깊은 재귀의 진단이 없다. | Week 24 |
| 커널이 메모리를 초과 배정하면 메모리 부족이 할당 실패로 나타나지 않을 수 있다. | 프로세스가 강제 종료된다. | 문서화로 마친다 |
| Windows에서 실행하지 못했다. | MinGW의 동작은 문서에 근거한 가정이다. | Windows 호스트 확보 후 |

## 단계의 판정

레이아웃, 할당과 해제, 참조 계수와 COW, `Pool`/`Id`, 외부 자원의 계약과 구현은 끝났고 Linux에서 정상·실패 경로를 확인했다. FFI 핸들의 해제는 Week 28에서 다룬다.
