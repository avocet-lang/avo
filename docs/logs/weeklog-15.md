# Week 15 개발 로그

- **주차**: 15
- **기간**: 2026-12-30
- **관련 작업 계획**: [Week 15](../weekplan/weekplan-15.md)
- **검증 환경**: Linux, 고정 기준 커밋 `40cfdff`의 `target-linux-opt/debug/avocet`. Windows는 실행하지 못했다.

## 수행한 작업

- (W15-01) [탈출과 스레드 경계](../design/escape-and-threads.md)에 함수·클로저 경계의 소유권 이전과 보수적 탈출 계약을 기록하고, `src/own_escape.avo`가 계산한 지역별 등급을 MIR에 보관하였다. `avo escape`와 `own_escape` 인라인 테스트로 지역값·인자·캡처·반환/저장 및 재귀 호출 전파를 확인하였다.
- (W15-02) 불변 스냅샷과 COW, `mut` 및 스코프 제한 캡처 거부, 스레드 전달 시 필요한 원자적 RC·취소·조인 계약과 미지원 범위를 기록하였다. 태스크 실행은 `E4017`이고 실제 스레드 전달은 구현하지 않았다.
- (W15-03) 일급 클로저의 HIR 캡처, 소유 캡처 MIR, 간접 호출과 컬렉션·Optional/Result 어댑터를 RC 검사 인터프리터까지 검증하였다. [캡처 거부](../../tests/check/closure_capture_boundaries.avo), [중첩 캡처 진단](../../tests/check/nested_mut_capture.avo), [동일 행의 스코프 저장](../../tests/check/nested_scope_same_line.avo), [함수 타입 경계](../../tests/check/scope_bound_function_types.avo), `tests/run/104_*`–`107_*`과 인라인 테스트를 추가하였다.
- (W15-04) [소유권 단계 보고서](../design/ownership-phase-report.md)에 검사기·HIR·MIR·RC·스레드 경계의 차이와 잔여 작업을 기록하였다.
- (W15-05) 아래 검증 근거와 한계를 기록하고 [추적표](../design/traceability.md), [일정](../schedule.md), README의 현재 상태·명령을 갱신하였다. 주간 계획의 체크박스는 변경하지 않았다.

## 검증

모든 명령은 저장소 루트에서 실행하였다. 고정 컴파일러 호출에는 `ulimit -v 8000000`과 `timeout`을 적용했다.

```sh
export AVOCET_RT_DIR="$PWD/.avocet/week03-pinned-40cfdff/target-linux-opt/debug"
export AVOCET_BIN="$AVOCET_RT_DIR/avocet"
ulimit -v 8000000
timeout 180 "$AVOCET_BIN" test
timeout 180 "$AVOCET_BIN" build -o target-linux/debug/avo
# 다음 일곱 스크립트를 각각 --no-build --jobs 8로 실행
timeout 300 node scripts/compare-lex.mjs --no-build --jobs 8
timeout 300 node scripts/compare-parse.mjs --no-build --jobs 8
timeout 300 node scripts/compare-check.mjs --no-build --jobs 8
timeout 300 node scripts/check-mir.mjs --no-build --jobs 8
timeout 300 node scripts/check-own.mjs --no-build --jobs 8
timeout 300 node scripts/compare-run.mjs --no-build --jobs 8
timeout 300 node scripts/check-scale.mjs --no-build --jobs 8
```

| 대상 | 결과 |
| --- | --- |
| 인라인 테스트·빌드 | 187/187 통과, Avo 실행 파일 빌드 성공 |
| 어휘·구문 | `compare-lex`: 유효 222/222, 오류 32/32. `compare-parse`: 유효 310/310, 오류 32/32 |
| 정적 진단 | `compare-check`: 일치 289/341, 명시적 미지원 46, 기록된 차이 6, 미기록 차이 0 |
| MIR | `check-mir`: 골든 15, 진단 3, 변환 96, 미지원 128, 기준과 같은 거부 5, 실패 0 |
| 소유권 | `check-own`: 골든 5, 실행 동등성 107/107, UI 변환·동등성 96/96, 오류 0 |
| 실행 | `compare-run`: 실행 107/107, UI 일치 76, UI 미지원 100, 기록된 차이 2, 미기록 불일치·오류 0 |
| 증가율 | `check-scale`: 91축 통과. 새 축은 일급 클로저, 탈출 흐름, 태스크 콜백·진단, 함수 시그니처와 중첩 캡처 저장을 포함한다. 깊이 축은 파서 중첩 제한 안에서 측정한다. |
| 독립 사례 | 고정 컴파일러 `check`/`run`과 Avo `check`/`interp --rc`를 대조하였다. 중첩 가변 캡처의 저장·반환 경계 5개 진단과 같은 행의 중첩 스코프 저장 진단 2개가 코드·위치에서 일치했다. 맵에 저장한 클로저와 `fold` 실행도 일치했다. 3,000단계 재귀는 양쪽에서 통과했다. |

## 결정과 문제 해결

1. 불변 캡처는 클로저가 소유하는 스냅샷이며, 간접 호출은 클로저와 인자를 빌리고 결과를 소유한다. 인라인 어댑터 람다는 감싸는 지역에 직접 접근하며 바깥 제어 흐름 탈출은 `E4015`다.
2. 탈출 분류는 역방향 값 흐름과 고정 높이 격자의 작업 목록으로 계산한다. 현재 결과를 스택 할당이나 RC 생략에 사용하지 않는다.
3. 중첩 가변 캡처의 각 저장·반환 경계는 독립적으로 `E2043`을 보고한다. 식별자별 공유 캡처 요약과 이진 결합 노드로 빈 하위 트리의 반복 순회를 없애고 실제 진단 수에 비례해 보고한다.
4. 같은 행의 독립적인 스코프 저장은 바이트 위치로 구분한다. 중첩 구성의 보고 위치는 식 ID·구체 타입별로 메모화하여 상위 구성마다 다시 걷지 않는다.
5. 기준 컴파일러가 리스트 어댑터에 저장된 클로저를 거부하는 것과 달리 Avo는 주어진 요구의 일관된 함수 값 계약을 따른다. 기준 컴파일러가 일부 스코프 제한 함수 매개변수 시그니처를 네이티브 ABI로 거부하지만 Avo의 정적 검사기는 허용한다.

## 미완 항목과 차단 요인

- Windows 및 Windows의 `--linux` 실행 경로는 검증하지 못했다. C11 코드 생성기·새 C 런타임이 없어 생성 코드의 GCC ASan/UBSan 검사를 실행할 대상이 없다.
- 비동기·태스크 실행, 원자적 RC 승격과 스레드 간 실제 전달·취소·조인은 Phase 8 범위이며 `E4017`로 거부한다. `match`·`?`·사용자 메서드 등의 MIR lowering, C 백엔드·런타임과 셀프 호스팅도 후속 작업이다.
- 위 테스트와 규모 축은 전체 프로그램의 건전성이나 선형 복잡도를 증명하지 않는다. 탈출 분류를 최적화에 사용하기 전에 내장 연산·투영·간접 호출·재귀·가변 인자의 조합을 추가 검증해야 한다.
- 기록된 기준 차이는 정적 진단 6건, 실행 2건이다. 비교 결과의 미지원 항목을 성공적인 실행으로 취급하지 않는다.
