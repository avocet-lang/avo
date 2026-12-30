# Week 16 개발 로그

- **주차**: 16
- **기간**: 2026-12-30
- **관련 작업 계획**: [Week 16](../weekplan/weekplan-16.md)
- **검증 환경**: Linux, 고정 기준 커밋 `40cfdff`의 `target-linux-opt/debug/avocet`, GCC, clang 18. Windows 호스트에서는 실행하지 못했다.

## 수행한 작업

- (W16-01) [RFC-0002](../rfcs/0002-value-layout.md)에 `x86_64-linux`와 `x86_64-windows`의 스칼라·포인터·객체 헤더·`str`·리스트·맵·레코드·튜플·enum·Optional·Result·클로저·`Pool`·`Id` 배치를 정했다. 원시 포인터, `never`, 표준 라이브러리 레코드와 거부할 내장 타입도 명시했다.
- (W16-02) `src/layout.avo`가 슬롯·객체·필드·태그·stride·맵 엔트리·클로저 캡처를 계산하고, `avo layout <file> --target <t> [--type <id>]`가 출력한다. 오버플로와 미지원 타입은 오류로 보고한다.
- (W16-03) `scripts/check-layout.mjs`가 두 대상의 덤프를 C 구조체와 `_Static_assert`로 바꿔 C 컴파일러의 배치와 대조한다. Windows 대상은 clang의 `x86_64-pc-windows-msvc` 자료 배치로 확인한다.
- (W16-04) [값 레이아웃 설계](../design/value-layout.md)에 저장 표현의 사실마다 논리적 의미와 구현의 의무를 정리하고, `tests/run/108_layout_boundary_values.avo`로 관찰 결과를 기준 컴파일러와 비교했다.
- (W16-05) 이 로그와 [추적표](../design/traceability.md), [일정](../schedule.md), README를 갱신했다.

앞의 두 단계는 Codex가 구현했고, 재점검·구조 정리·검사 확장과 문서는 Claude가 마무리했다.

## 검증

저장소 루트에서 `AVOCET_RT_DIR`과 `AVOCET_BIN`을 고정 컴파일러로 지정하고 `ulimit -v 8000000`을 적용해 실행했다. 스크립트는 `--no-build --jobs 6`으로 실행했다.

| 대상 | 결과 |
| --- | --- |
| 인라인 테스트·빌드 | `avocet test` 195/195, `avocet build` 성공, `avo check src/main.avo` 오류 0 |
| 배치 | `check-layout`: 생성한 C 11개가 GCC와 clang(두 대상)에서 통과, 바꾼 배치 5종 모두 거부. `--sanitize` 실행도 통과 |
| 자체 소스 | `avo layout src/main.avo`: 약 9,000줄, 1.3초 |
| 어휘·구문 | `compare-lex` 222/222와 오류 32/32, `compare-parse` 311/311과 오류 32/32 |
| 정적 진단 | `compare-check`: 일치 289/341, 미지원 46, 기록된 차이 6, 미기록 차이 0 |
| MIR·소유권 | `check-mir` 실패 0, `check-own` 실행 동등성 108/108 |
| 실행 | `compare-run`: 108/108, UI 일치 76, UI 미지원 100, 기록된 차이 2, 불일치 0 |
| 증가율 | `check-scale`: 97축 통과(배치 6축 포함) |
| 구조 정리 | `layout.avo`를 나누기 전후의 덤프 236개 중 배치 수치가 바뀐 것은 없고, 미지원 오류 문구만 달라졌다. |

## 결정과 문제 해결

1. **자체 소스가 거부되던 문제:** 모든 내장 레코드를 미지원으로 처리해 `JsonError`를 쓰는 Avo 자신의 배치를 계산하지 못했다. 필드가 선언된 라이브러리 레코드는 일반 레코드로 배치하고, 표현이 정해지지 않은 타입만 거부한다. 자체 소스를 검사 입력에 추가했다.
2. **배치 계산의 구조:** 약 300줄이던 함수 하나를 필요한 타입 수집, 캡처, 종류별 객체로 나누었다. enum·Optional·Result는 같은 태그 배치 함수를 쓴다.
3. **검사의 신뢰성:** 검사가 실제로 실패할 수 있는지 보이기 위해 오프셋·크기·stride를 바꾼 입력을 함께 확인한다.
4. **오류 문구:** 미지원 배치 오류에 필드와 타입 이름을 넣었다.
5. **`check_expr.avo`(4,108줄) 검토:** 나누지 않는다. 람다·호출 검사와 식 검사가 서로 재귀 호출해 순환 `use`가 생긴다. 기준 컴파일러에서 순환 `use`가 거부되는 것을 확인했다. 근거는 [타입과 HIR 설계](../design/composite-types-and-hir.md)에 있다.

## 미완 항목과 차단 요인

- 실제 Windows 호스트에서의 빌드와 실행은 검증하지 못했다. clang 검사는 자료 배치 규칙만 확인하며 호출 규약과 실행은 다루지 않는다.
- 이 배치를 쓰는 할당기·런타임·C 백엔드는 없다. 현재 실행 결과는 인터프리터의 표현에서 나온다.
- `Id<T>`와 맵 순회의 관찰 결과는 MIR에서 지원하지 않아 실행으로 확인하지 못했다.
- 미지원 배치 오류는 타입 이름을 알려 주지만 위치는 파일의 처음을 가리킨다.
- `Duration`, `Instant`, 태스크와 `ffi.View`·`ffi.PinGuard`의 표현은 정하지 않았다.

## 다음 작업과 일정 변경

[Week 17](../weekplan/weekplan-17.md)의 할당과 저장은 `layout.compute`의 결과를 사용한다.
