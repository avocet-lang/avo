# 문서 안내와 관리 계획

이 디렉터리는 Avo의 언어 기준, 설계와 개발 진행을 기록합니다. 현재 계획은 제안이며 완료된 구현을 뜻하지 않습니다.

| 문서 | 역할 |
| --- | --- |
| [언어 명세](spec.md) | 구현과 검증의 언어 규칙 기준 |
| [개발 계획](development-plan.md) | 지원 범위, 레이어, 공통 의미 모델과 단계별 목표 |
| [개발 일정](schedule.md) | 단계 간 의존성, 예상 기간과 완료 기준 |
| [기준 커밋 문서 목록](research/source-inventory-40cfdff.md) · [의미 규칙 추적표](research/semantic-trace.md) · [기준 커밋 경로 확인](research/commit-40cfdff-map.md) | Phase 0 조사 기준, 규칙별 근거와 미확인 사항. 기존 조사 자료는 이력으로 보존 |
| [3주차 고정 커밋 기준선](research/baseline/pinned-40cfdff.md) · [독립 구현 범위](research/week03-scope.md) | 양 운영체제 실행 결과, 재현 절차와 초기 구현·ABI 제안 |
| [`workspace/`](workspace/README.md) | Week 07–30의 구현 위임 지시서 초안 |
| [명령행 인터페이스](design/cli.md) | `avocet`과 맞출 명령, 옵션, 출력, 종료 코드와 백엔드 선택의 명세 |
| [C 백엔드의 개선 계획](design/c-backend-performance.md) | 컴파일과 실행 속도의 측정값, 단계별 계획과 완료 기준 |
| `design/`, `reports/` | 설계 문서, 검증 환경과 결과의 기록 |
| `logs/` | 주차별 개발 로그 · [템플릿](logs/template.md) |
| `rfcs/` | 주요 변경 제안과 결정 이력 · [템플릿](rfcs/template.md) |
| `hotfix/` | 긴급 수정 내역 · [템플릿](hotfix/template.md) |

## 주차별 작업 계획

각 문서의 체크리스트로 작업 완료 여부를 관리합니다. 기존 런타임·백엔드 재사용 계획을 폐기함에 따라 기존 주차와 기간은 재산정 대상입니다. 파일명과 식별번호는 추적을 위해 보존하며, 완료 근거와 미완 항목을 함께 기록합니다. 현재 일정 상태는 [개발 일정](schedule.md)을 따릅니다.

| 단계 | 주차 |
| --- | --- |
| Phase 0 | [01주](weekplan/weekplan-01.md) · [02주](weekplan/weekplan-02.md) · [03주](weekplan/weekplan-03.md) |
| Phase 1 | [04주](weekplan/weekplan-04.md) · [05주](weekplan/weekplan-05.md) · [06주](weekplan/weekplan-06.md) · [07주](weekplan/weekplan-07.md) |
| Phase 2 | [08주](weekplan/weekplan-08.md) · [09주](weekplan/weekplan-09.md) · [10주](weekplan/weekplan-10.md) |
| Phase 3 | [11주](weekplan/weekplan-11.md) · [12주](weekplan/weekplan-12.md) · [13주](weekplan/weekplan-13.md) · [14주](weekplan/weekplan-14.md) · [15주](weekplan/weekplan-15.md) |
| Phase 4 | [16주](weekplan/weekplan-16.md) · [17주](weekplan/weekplan-17.md) · [18주](weekplan/weekplan-18.md) · [19주](weekplan/weekplan-19.md) · [20주](weekplan/weekplan-20.md) |
| Phase 5 | [21주](weekplan/weekplan-21.md) · [22주](weekplan/weekplan-22.md) · [23주](weekplan/weekplan-23.md) · [24주](weekplan/weekplan-24.md) |
| Phase 6 | [25주](weekplan/weekplan-25.md) · [26주](weekplan/weekplan-26.md) · [27주](weekplan/weekplan-27.md) · [28주](weekplan/weekplan-28.md) |
| 부트스트랩 | [29주](weekplan/weekplan-29.md) · [30주](weekplan/weekplan-30.md) · [31주](weekplan/weekplan-31.md) · [32주](weekplan/weekplan-32.md) |
| Phase 7 | [33주](weekplan/weekplan-33.md) · [34주](weekplan/weekplan-34.md) · [35주](weekplan/weekplan-35.md) |
| Phase 8 | [36주](weekplan/weekplan-36.md) · [37주](weekplan/weekplan-37.md) · [38주](weekplan/weekplan-38.md) · [39주](weekplan/weekplan-39.md) · [40주](weekplan/weekplan-40.md) |

## 주차별 개발 로그

개발 로그는 `docs/logs/`에 주차별 문서로 관리합니다. 파일 이름은 `weeklog-01.md`, `weeklog-02.md`처럼 작업 계획과 같은 두 자리 주차를 사용합니다. 해당 주차에 실제 수행한 작업, 검증 방법과 결과, 미완 항목 및 차단 요인, 관련 문서나 코드의 위치를 기록합니다. 검증하지 못한 항목은 그 이유와 함께 구분해 적습니다.

로그는 실제 진행 내역을 기록하고, 완료 여부는 해당 주차 작업 계획의 체크리스트에서 관리합니다. 작업을 완료로 표시할 때는 관련 로그에 검증 근거를 남기고, 일정 변경이 필요하면 개발 일정에도 반영합니다.

## RFC 관리

언어 의미, 컴파일러 구조, 런타임 ABI 등 여러 구성 요소에 영향을 미치거나 대안과 결정 근거를 남겨야 하는 변경은 `docs/rfcs/`에 RFC로 제안합니다. 파일 이름은 `0001-short-title.md`처럼 이 프로젝트에서 고유한 네 자리 번호와 제목을 사용합니다. 기존 Rust 구현의 RFC 번호와는 별도로 관리하고, 관련 문서가 있으면 링크합니다.

각 RFC에는 제목, 상태, 작성일, 문제와 목표, 제안 내용, 고려한 대안과 트레이드오프, 호환성 및 영향 범위, 구현·검증 계획, 관련 문서와 미결 사항을 기록합니다. 논의와 결정의 근거도 문서에 남깁니다.

상태는 **초안**, **검토 중**, **채택**, **기각**, **대체됨**으로 구분합니다. 채택된 제안의 구현 여부와 검증 결과는 상태와 별도로 기록합니다. 제안이 바뀌거나 철회되면 이유를 남기고, 다른 RFC로 대체되면 양쪽을 연결합니다. 결정 기록이 별도로 필요하면 `adr/`에 작성하고 RFC와 연결합니다.

채택 후에는 영향을 받는 명세, 설계, 개발 계획과 일정에 결정을 반영하고 관련 구현·테스트와 추적표를 갱신합니다. 구현이 완료되면 검증 결과와 개발 로그를 연결합니다. 초안이나 채택만으로 구현이 완료된 것으로 표시하지 않습니다.

## 핫픽스 관리

긴급 수정은 `docs/hotfix/`에 건별로 기록합니다. [템플릿](hotfix/template.md)을 복사해 `YYYY-MM-DD-short-title.md` 형식으로 저장하고, 문제와 영향, 재현 방법, 원인, 수정과 검증 결과 및 후속 조치를 남깁니다. 같은 날짜의 여러 건은 서로 다른 제목을 사용합니다.

검증하지 못한 항목과 이유를 명시하고, 배포가 필요한 경우 배포 상태와 복구 방법을 기록합니다. 관련 주차의 개발 로그와 작업 계획, 필요하면 일정이나 RFC를 연결해 수정과 검증 근거를 추적합니다.

## 관리 원칙

- 언어 규칙은 명세를 기준으로 하고, 구현의 구조와 결정은 개발 계획 및 추후 작성할 설계 문서에 기록합니다. 명세와 기존 구현이 다르면 차이를 기록하고 해결하기 전까지 어느 쪽도 임의로 정답으로 간주하지 않습니다.
- 기능이나 의미 규칙을 변경할 때 관련 명세, 설계, 테스트와 일정의 영향을 함께 확인합니다. 정의 위치, 구현 위치, 검증 방법을 연결하는 추적표를 Phase 0에서 작성하고 이후 변경과 함께 유지합니다.
- 새 설계 문서는 필요할 때 `design/`에, 결정의 배경과 대안은 `adr/`에, 검증 결과는 `reports/`에 작성합니다. 문서마다 상태, 범위, 관련 문서와 검증 근거를 명시하고 상충하는 중복 설명은 기준 문서로 연결합니다.
- 계획과 일정은 실제 진행 및 검증 결과에 맞춰 갱신합니다. 미구현 항목, 가정, 미결정 사항과 완료 항목을 구분하고, 완료 주장에는 테스트나 보고서 근거를 연결합니다.
- 기존 Rust 구현의 문서는 참조 자료입니다. 이 저장소의 문서에서 외부 저장소 경로를 사용할 때는 `../avocet`이 이 저장소와 같은 부모 디렉터리에 있어야 합니다. 외부 문서 변경 시 참조의 유효성을 확인합니다.
- `spec.md`를 갱신할 때는 출처와 버전, 변경 범위 및 Avo 구현에 미치는 영향을 기록합니다. 링크와 문서 간 용어·상태의 일관성도 함께 확인합니다.
