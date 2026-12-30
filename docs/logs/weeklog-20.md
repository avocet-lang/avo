# Week 20 개발 로그

- **주차**: 20
- **기간**: 2026-12-30
- **관련 작업 계획**: [Week 20](../weekplan/weekplan-20.md)
- **검증 환경**: Linux, GCC, clang 18. Windows에서는 실행하지 못했다.

## 수행한 작업

- (W20-01) 외부 자원의 수명, `defer`의 실행 규칙, `Pool`/`Id`의 식별 번호와 세대를 [RFC-0005](../rfcs/0005-resources-and-pool-id.md)로 정했다.
- (W20-02) `defer`를 검사기부터 MIR까지 구현했다. `Pool`/`Id`를 MIR, 소유권 분석, 인터프리터, C 런타임(`runtime/avo_pool.c`), 배치와 기술자에 구현했다. 유효하지 않은 `Id`는 `none` 또는 `false`가 되고, 식별 번호의 소진은 `E3026`이다.
- (W20-03) 해제 뒤 접근, 중복 해제, 오래된 `Id`, 다른 pool의 `Id`, 복제본, 세대의 끝, 번호 소진, 할당 실패를 시험했다.
- (W20-04) 추적표에 두 행을 더하고 [메모리 단계 보고서](../design/memory-phase-report.md)에 공백을 적었다.
- (W20-05) 이 로그와 일정, README를 갱신했다.

## 검증

| 대상 | 결과 |
| --- | --- |
| `node scripts/compare-run.mjs --no-build` | 실행 프로그램 115개 중 114개가 기준 컴파일러와 같음. 1개는 의도한 차이이며 Avo의 출력을 따로 고정함 |
| `node scripts/compare-check.mjs --no-build` | 진단 297/341 일치, 미지원 38, 알려진 차이 6. `defer`의 거부가 없어져 8개 늘었다. |
| `node scripts/test-runtime.mjs --no-build` | 시험 묶음 5개, 구성 4개에서 32회 모두 통과 |
| `node scripts/check-release.mjs --no-build` | 프로그램 116개, 객체 기술자 433개, 할당 실패 주입 1,206회 모두 통과 |
| `node scripts/check-own.mjs --no-build` | 실행 프로그램 115/115가 소유권·RC 변환 뒤에도 같은 결과 |
| `node scripts/check-scale.mjs --no-build` | 새 축 `many_defers`, `nested_defers`, `pool_updates`를 포함해 102축 통과 |
| 결함 검출 | pool 런타임에 넣은 결함 15개 모두 검출 |
| 인라인 테스트 | 199/199 |

## 결정과 문제 해결

1. 기준 컴파일러는 `defer` 본문 안의 `return` 뒤에 남은 바깥 본문을 건너뛰고, 본문 안에서 등록한 `defer`를 실행하지 않는다. 명세는 예외를 두지 않으므로 Avo는 모두 실행한다.
2. `defer` 본문은 정상 경로와 `return` 경로에 하나씩 만든다. 같은 부모 아래의 같은 정리 항목을 공유하므로, `return`이 든 `defer`를 겹쳐도 코드가 단계마다 두 배가 되지 않는다.
3. pool의 빈 슬롯과 사용 중인 슬롯은 `next` 필드만으로 구별한다. 사용 중인 슬롯은 자기 번호를 가리킨다.
4. `Pool.clone`, `Id.clone`, `Pool`의 `==`를 Avo가 받아들이던 것을 명세대로 거부하게 했다.
5. 의도적으로 다른 프로그램도 출력을 검사하도록 `compare-run`을 고쳤다. 전에는 다르기만 하면 통과했다.

## 미완 항목과 차단 요인

- 파일과 자식 프로세스의 런타임 함수가 아직 없어 그 자원의 정리는 Week 23에서 시험한다.
- `?`의 조기 반환은 Week 21에서 같은 정리 경로에 연결한다.
- Windows에서는 실행하지 못했다.

## 다음 작업과 일정 변경

[Week 21](../weekplan/weekplan-21.md)에서 실행 순서를 정하고 남은 제어 흐름을 구현한다.
