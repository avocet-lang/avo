# Avo 개발 일정

상태: 재산정 필요. 기존 40주 추정은 기존 런타임·백엔드 재사용을 전제로 했으므로 철회합니다. 새 구현의 규모, 사용할 외부 도구, 담당 인원과 가용 시간이 정해지기 전까지 완료 시점이나 소요 기간을 제시하지 않습니다. 주차별 파일명과 `Wxx` 식별번호는 기존 작업 순서를 추적하기 위해 보존하며, 실제 경과 주나 기한을 뜻하지 않습니다. 완료된 1–2주차 기록은 조사 이력으로 보존합니다.

| 완료 | 단계 | 주요 산출물과 다음 단계로 넘어갈 기준 | Week |
| :---: | --- | --- | --- |
| [ ] | Phase 0: 현황과 기준선 | 규칙·테스트 추적, 불일치와 실행 기준선, 독립 구현 범위 및 최소 ABI 조사 | [01](weekplan/weekplan-01.md) · [02](weekplan/weekplan-02.md) · [03](weekplan/weekplan-03.md) |
| [x] | Phase 1: Type | 타입 표현과 분류·호환성 계약, 레이어 간 타입 일관성 테스트 | [04](weekplan/weekplan-04.md) · [05](weekplan/weekplan-05.md) · [06](weekplan/weekplan-06.md) · [07](weekplan/weekplan-07.md) |
| [x] | Phase 2: Value | 값의 생성·복사·이동·변경과 수치·컬렉션 의미, 표현 독립성 테스트 | [08](weekplan/weekplan-08.md) · [09](weekplan/weekplan-09.md) · [10](weekplan/weekplan-10.md) |
| [x] | Phase 3: Ownership | 이전·빌림·생명주기·공유와 RC/COW 계약, 소유권 경계 테스트 | [11](weekplan/weekplan-11.md) · [12](weekplan/weekplan-12.md) · [13](weekplan/weekplan-13.md) · [14](weekplan/weekplan-14.md) · [15](weekplan/weekplan-15.md) |
| [x] | Phase 4: Memory | 새 런타임의 할당·해제·RC/COW, 레이아웃과 자원·실패 경로 검증 | [16](weekplan/weekplan-16.md) · [17](weekplan/weekplan-17.md) · [18](weekplan/weekplan-18.md) · [19](weekplan/weekplan-19.md) · [20](weekplan/weekplan-20.md) |
| [x] | Phase 5: Execution / Effect / Error | 평가 순서, 효과, 오류 전파 및 정리 계약과 관찰 가능한 동작 테스트 | [21](weekplan/weekplan-21.md) · [22](weekplan/weekplan-22.md) · [23](weekplan/weekplan-23.md) · [24](weekplan/weekplan-24.md) |
| [ ] | Phase 6: Interoperability | 새 백엔드·런타임의 ABI, 호출 규약, 코드 생성·링크 및 FFI 검증 | [25](weekplan/weekplan-25.md) · [26](weekplan/weekplan-26.md) · [27](weekplan/weekplan-27.md) · [28](weekplan/weekplan-28.md) |
| [ ] | 부트스트랩 통합 | 새 백엔드·런타임을 이용한 수직 경로, 자기 빌드와 독립성 검증 | [29](weekplan/weekplan-29.md) · [30](weekplan/weekplan-30.md) · [31](weekplan/weekplan-31.md) · [32](weekplan/weekplan-32.md) |
| [ ] | Phase 7: Contract | 실행 시 계약 검사와 위반 동작 검증. 정적 검증은 필요에 따라 후속으로 분리 | [33](weekplan/weekplan-33.md) · [34](weekplan/weekplan-34.md) · [35](weekplan/weekplan-35.md) |
| [ ] | Phase 8: Concurrency | 메모리 가시성, 동기화, 병렬 실행, 태스크와 취소 등 지원 범위별 검증 | [36](weekplan/weekplan-36.md) · [37](weekplan/weekplan-37.md) · [38](weekplan/weekplan-38.md) · [39](weekplan/weekplan-39.md) · [40](weekplan/weekplan-40.md) |

해당 주차 계획의 모든 항목이 끝난 단계를 완료로 표시합니다. Week 07 이후의 검증은 Linux에서만 했습니다. Phase 6은 Windows 호스트에서 확인해야 하는 W26-03과 W28-03이 남아 있어 완료로 표시하지 않습니다.

[주차별 작업 계획 목록](README.md#주차별-작업-계획)에서 각 주의 체크리스트를 확인할 수 있습니다.

렉서·파서·진단·IR·새 백엔드·새 런타임·링크의 최소 수직 경로는 각 단계에 걸쳐 점진적으로 구현합니다. Safety와 Compilation의 불변식 및 테스트는 전 단계에서 수행하며, 새 구현의 최소 ABI는 Phase 0부터 확인합니다. 기존 주차별 계획은 범위 및 의존성에 따라 다시 쪼개고 소요 기간을 산정합니다. 최적화는 정확성 기준을 확보한 뒤 별도로 측정·계획합니다.

## 진행 현황

Week 04–32의 작업을 Linux에서 마쳤습니다. Windows 호스트에서 확인해야 하는 W26-03, W28-03, W29-04, W30-03, W31-06, W32-04는 열려 있습니다. 주차마다의 검증 결과와 미완 사항은 [개발 로그](logs/)에 있습니다.

| 주차 | 결과 | 문서 |
| --- | --- | --- |
| 04–07 | 렉서, 파서, 타입 검사, HIR (Phase 1) | [Phase 1 점검 보고서](design/type-phase-report.md) |
| 08–10 | MIR, 값 의미론, 수치와 컬렉션, 참조 인터프리터 (Phase 2) | [Phase 2 점검 보고서](design/value-phase-report.md) |
| 11–15 | 이동, 빌림, 별칭, RC·COW 변환, 탈출과 클로저 | [소유권 단계 보고서](design/ownership-phase-report.md) |
| 16–20 | 배치, C11 런타임, 값 기술자, 컬렉션, `defer`와 `Pool`/`Id` | [메모리 단계 보고서](design/memory-phase-report.md) |
| 21 | 평가 순서, `match`, `?`, 메서드와 트레이트 호출 | [실행 순서](design/execution-order.md) |
| 22 | C11 백엔드, `avo build`·`run`·`test`, `async fn`의 직접 호출 | [호출과 패턴](design/calls-and-patterns.md), [링크 노트](design/link-notes.md) |
| 23 | 클로저 캡처와 효과의 순서, 표준 라이브러리의 파일·경로·환경·입출력·프로세스·시간 | [클로저와 외부 효과](design/closures-and-effects.md) |
| 24 | 오류 전파와 정리, 계약 절과 불변식의 실행 시 검사, 스택 넘침, 최적화 수준별 비교 | [오류와 정리](design/errors-and-cleanup.md), [실행 단계 보고서](design/execution-phase-report.md) |
| 25 | 두 대상의 배치와 호출 규약, 따로 컴파일한 C 코드와의 호출 시험 | [RFC-0006](rfcs/0006-target-abi.md) |
| 26 | 런타임 인터페이스의 소유권 표시와 버전, Windows용 코드의 실행, 검증 환경 기록 | [RFC-0007](rfcs/0007-runtime-abi.md), [기호 목록](design/runtime-symbols.md) |
| 27 | 백엔드의 입력·출력·실패 규칙, `std.json`·`url`·`mime`, 기준 저장소의 프로그램 전체 비교 | [백엔드 인터페이스](design/backend-interface.md), [백엔드 비교](reports/backend-equivalence.md) |
| 28 | C 헤더 읽기, C 함수·구조체·콜백·고정, 라이브러리 옵션 | [RFC-0008](rfcs/0008-ffi.md), [상호운용 단계 보고서](design/interop-phase-report.md) |
| 29 | 자기 빌드에 필요한 기능 목록과 남은 격차, 폴더의 테스트 실행, 부트스트랩 환경과 재현 절차 | [자기 빌드 범위](design/bootstrap-scope.md), [부트스트랩 환경](reports/bootstrap-environment.md) |
| 30 | 기준 컴파일러로 빌드한 Avo의 기록, 기준선 비교, 전체 시험을 묶은 `bootstrap.mjs` | [1세대 보고서](reports/bootstrap-stage1.md) |
| 31 | 같은 소스로 2세대 빌드, 진단·실행·시험 결과 비교, Linux의 링크 독립성 검증 | [2세대 보고서](reports/bootstrap-stage2.md) |
| 32 | Linux에서 3세대 빌드, 2·3세대 생성 C와 실행 파일의 바이트 일치, Windows 확인 순서 기록 | [재현성 보고서](reports/bootstrap-reproducibility.md) |

Phase 3은 Week 15로, Phase 4는 Week 23의 파일과 프로세스 정리 시험으로, Phase 5는 Week 24로 끝났습니다. Phase 6은 Week 28까지 Linux의 작업을 마쳤고 Windows 호스트에서의 확인이 남아 있습니다. Phase 7의 실행 시 계약 검사는 Week 24에서 앞당겨 구현했습니다. 계약의 상속과 정적 검증은 Week 33–35에 남아 있습니다. Week 07부터는 Linux에서 작업해 Windows 결과를 검증하지 못했습니다. Windows에서 다시 실행해야 합니다. 이후 기간은 재산정 상태로 둡니다.

## 부트스트랩 마일스톤

1. **기준선:** 기존 Rust `avocet`의 버전·도구 환경과 테스트 결과를 기록하고 Windows 및 Linux에서 비교할 기준을 확보합니다.
2. **초기 빌드:** Rust `avocet`으로 새 백엔드와 런타임을 포함한 Avo를 빌드하고, 합의된 최소 기능 집합을 테스트합니다. 이 첫 Avo 실행 파일의 부트스트랩 도구 의존성을 기록합니다.
3. **자기 빌드:** 위에서 빌드한 Avo로 같은 소스의 다음 세대 Avo를 빌드하고, 진단 및 실행 결과와 테스트를 비교합니다. 다음 세대와 생성 프로그램은 기존 `avocet`의 런타임·백엔드 모듈 없이 링크·실행됨을 검증합니다.
4. **재현성 검증:** 고정한 입력과 도구 체인으로 2세대가 3세대를 빌드합니다. 생성 C와 실행 파일을 각각 바이트 단위로 비교하고, 기능 및 링크 독립성을 검증합니다. Linux는 통과했습니다. [대상별 판정](reports/bootstrap-reproducibility.md#운영체제별-판정)

각 마일스톤은 두 운영체제의 결과와 실패 내역을 기록하고, 미해결 차이의 영향과 후속 조치를 명시한 뒤 완료로 표시합니다. 기능 범위와 부트스트랩 성공 기준은 Phase 0 이후 구체화합니다.

Windows 호스트와 MinGW-w64가 확보되면 기준 환경을 기록하고 1·2세대의 빌드와 링크를 확인한 뒤 2·3세대 재현성 검사를 실행합니다. Windows 결과를 반영해 부트스트랩 통합 완료 여부를 판정합니다. [실행 순서](reports/bootstrap-reproducibility.md#재현-절차)

## 일정 관리

개발은 AI 에이전트가 수행합니다. 에이전트의 실측 처리량과 병렬화 한도가 아직 없어 고정된 주당 인력 시간을 가정하지 않습니다. [3주차 범위·작업 분해](research/week03-scope.md)의 초기 작업에서 설계·구현·검증 및 재시도 시간을 측정한 뒤 소요 기간과 주차를 재산정합니다. 코드 생성 방식, 외부 도구, 테스트 적용 비용과 Windows/Linux의 빌드 환경을 함께 고려합니다. 단계가 끝날 때마다 문서·구현·테스트의 추적 관계, 실제 소요와 차단 요인을 기록합니다. 상세 목표는 [개발 계획](development-plan.md)을 참고합니다.
