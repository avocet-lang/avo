# 의미 규칙 추적표 — Phase 0 문서 조사

> 기존 구현 위치는 조사 이력과 테스트 대응을 위한 참조입니다. 기존 구현 모듈의 재사용은 폐기했으며 현재 방침은 [개발 계획](../development-plan.md)을 따릅니다.

조사일: 2026-12-29. 이 표는 [문서 목록과 버전](source-inventory.md)의 스냅샷을 기준으로 주요 규칙의 정의와 다음 조사 범위를 연결합니다. 언어 계약은 이 저장소의 [압축 명세](../spec.md)를 기준으로 하고, 기존 Rust 문서의 설계·제안은 관련 근거로 구분합니다. 각 행은 규칙 전체의 완전한 명세가 아니라 조사 단위입니다.

현재 기준은 `40cfdffa1e694b59bf4f99f11788d460498d6a71`이며 로컬 압축 명세는 이 커밋의 `0.4.21`이다. 위 1주차 문서 목록과 2주차 대응표는 이후 커밋을 대상으로 한 **과거 조사 이력**이다. 기존 대응표의 경로를 기준 커밋에 대조한 결과와 부재 항목은 [기준 커밋 경로 확인](commit-40cfdff-map.md)에 기록했다. 해당 파일이 존재한다는 사실은 규칙 구현과 테스트의 의미가 같다는 검증이 아니다. 후속 조사는 `git show 40cfdff:<경로>`의 내용을 기준으로 한다.

**상태:** 정의 문서와 대표적인 Rust 구현·테스트 위치를 조사했습니다. 각 행의 ID는 과거 [구현·테스트 대응표](implementation-map.md)에 연결되며, 레이어별 구조와 발견 사례·ABI는 [2주차 조사 보고서](week02-analysis.md)에 기록했습니다. **공통 미확인:** 모든 분기와 구현·테스트를 전수 확인한 것은 아니며, 아래 기준선은 일부 사례만 실행했습니다. Avo 구현은 시작 코드 단계이므로 아래 규칙의 구현 완료를 의미하지 않습니다. 행별 담당 범위의 `W02`, `W03`, `P1` 등은 조사 주차와 후속 구현 단계이며 특정 인물에 대한 배정이 아닙니다. W02 표기는 해당 주 조사 출발점이지 전수 확인의 의미가 아닙니다.

3주차에는 [기준 커밋의 Windows·Linux 표본 실행 기준선](baseline/pinned-40cfdff.md)을 수집하고 38개 ID의 이전 조사 경로를 기준 커밋에 대조했습니다. 실행한 규칙과 남은 공백은 기준선 문서에 명시하며, 나머지 규칙이 검증되었다는 뜻은 아닙니다. 압축 명세와 문법의 시프트 우선순위 불일치 P40-01은 해결 전까지 미결로 둡니다.

## SC-01 Type, SC-02 Value

| 조사 단위와 확인한 규칙 | 정의 위치 | 미확인 및 담당 범위 |
| --- | --- | --- |
| T-01 기본·복합 타입, 변경 가능성: 기본 불변, 매개변수는 타입 명시 | [명세 §1–2](../spec.md#2-syntax--type-cheatsheet), Data Definitions | 타입 identity와 레이어별 표현의 일치: W02, P1 |
| T-02 타입 호환·변환: 암묵적 수치 변환 없음, 범위 검사 | [명세 §1·§2·§5](../spec.md#5-contracts--inline-tests) | 모든 변환과 진단 범위: W02–03, P1 |
| T-03 제네릭·트레잇·추론: 경계 타입과 내부 추론, 제네릭 선언 | 명세 §1–2 Data Definitions; [제네릭 설계](../../../avocet/docs/design/frontend/generics-and-type-inference.md) | specialization·트레잇 전 범위와 실제 구현: W02, P1 |
| T-04 scope-bound 타입은 컨테이너 등 저장 불가 | [명세 §3 규칙 8](../spec.md#3-memory-model--aliasing-rules-mvs--perceus) | 모든 중첩 및 제네릭 검사: W02–03, P1 |
| V-01 생성·초기화·기본값: 구조체 필드 기본값 및 상수 타입 | 명세 §2 Data Definitions 및 Cheatsheet | 초기화 순서·미초기화·기본값 전체 계약: W02, P2 |
| V-02 복사·변경: 값은 공유할 수 있으나 지정된 바인딩만 변경; 공유 경로는 COW | 명세 §3 규칙 4 | 복사·이동의 모든 경계와 표현 독립성: W02–03, P2–4 |
| V-03 동등성: 구조적 비교는 활성 값만 보며 NaN 규칙을 따른다 | 명세 §5 구조적 비교; [ValueEqPlan](../../../avocet/docs/design/mir/value-equality-plan.md) | 모든 타입의 비교 가능성 및 실행 경로: W02–03, P2 |
| V-04 수치·컬렉션: 정수 범위 검사, 리스트 범위 오류와 Map의 키·순회 규칙 | 명세 §3 Map, §5 수치 및 리스트 | 수치 경계·Map identity·기본값 전수: W02–03, P2 |

## SC-03 Ownership, SC-04 Memory

| 조사 단위와 확인한 규칙 | 정의 위치 | 미확인 및 담당 범위 |
| --- | --- | --- |
| O-01 기본 인자는 읽기 전용 빌림, `mut`는 호출자 위치를 변경 | 명세 §3 규칙 1–2 | 이전·빌림의 모든 호출·반환 경계: W02–03, P3 |
| O-02 중첩되는 `mut` 접근은 `E2041`, 일반 인자는 평가 시점의 값을 유지 | 명세 §3 규칙 3 | 별칭 판단의 모든 CFG 경로: W02–03, P3 |
| O-03 공유·RC·COW와 캡처: 공유된 수정 경로 복사, 클로저는 불변 값 스냅샷 | 명세 §3 규칙 4–6; [Perceus](../../../avocet/docs/design/memory/perceus.md), [COW](../../../avocet/docs/design/memory/copy-on-write.md) | 소유권 변환 및 캡처 해제의 구현: W02–03, P3–4 |
| O-04 수명·탈출·스레드: scope-bound 저장 제한, spawn 경계의 RC 승격 | 명세 §3 규칙 8 및 §6.1; [스택 승격](../../../avocet/docs/design/memory/stack-promotion.md) | 탈출 분석 계약·스레드 이전의 전수 조사: W02–03, P3·P8 |
| M-01 layout·alignment·storage: 공통 저장 및 대상별 배치 | [Value Layout](../../../avocet/docs/design/memory/value-layout.md), [값 표현](../../../avocet/docs/design/codegen/value-representation.md) | 대상별 ABI·레이아웃 실제 값: W02–03, P4·P6 |
| M-02 해제·RC·지연 해제: ReleasePlan 및 descriptor 계약 | [ReleasePlan](../../../avocet/docs/design/memory/release-plan.md), [지연 해제](../../../avocet/docs/design/memory/deferred-drop.md), [RFC-0025](../../../avocet/docs/rfcs/0025-unified-value-storage-and-release.md) | 구현 재사용·실패 시 해제 경로: W02–03, P4 |
| M-03 Pool/Id: 순환 그래프는 풀과 값 핸들로 모델링 | 명세 §3 규칙 5; [Pool 설계](../../../avocet/docs/design/memory/pool-and-handle.md) | identity·generation 소진 및 유효성 경계: W02–03, P4 |
| M-04 할당·자원·외부 경계: 외부 자원은 명시적 정리 및 pin 계약 적용 | 명세 §3 규칙 7, §6.1, §7.1; [FFI 설계](../../../avocet/docs/design/runtime/ffi.md) | 할당 실패·resource cleanup 전 범위: W02–03, P4·P6 |

## SC-05 Execution, SC-06 Effect, SC-07 Error

| 조사 단위와 확인한 규칙 | 정의 위치 | 미확인 및 담당 범위 |
| --- | --- | --- |
| X-01 피연산자는 왼쪽부터 한 번 평가; 단락 연산은 필요한 경우만 오른쪽 평가 | 명세 §5 평가 순서; [MIR 파이프라인](../../../avocet/docs/design/mir/optimization-pipeline.md) | 모든 lowering 경계의 순서 보존: W02–03, P5 |
| X-02 제어 흐름·패턴: `if`·`match`는 식이며 match 완전성 요구 | 명세 §2 Data Definitions, §4 | 분기·루프·종료·스코프 및 초기화 순서 전체: W02–03, P5 |
| X-03 함수 인자·반환·클로저 캡처 | 명세 §2 Function value, §3 규칙 2·6 | 호출·반환·캡처와 소유권 정합성: W02–03, P5 |
| E-01 순수성과 효과: 인라인 `std.par` 클로저에는 순수성 요구 | 명세 §3 규칙 6, §6.2 | 일반 함수의 효과 분류와 계약식 호출 제한은 0.4.21에서 별도 확인: W03, P5 |
| E-02 연산 순서와 관찰 결과는 평가 순서 및 트랩을 보존 | 명세 §5 평가 순서·산술 검사; [MIR 파이프라인](../../../avocet/docs/design/mir/optimization-pipeline.md) | 효과가 있는 최적화·백엔드별 관찰 결과: W02–03, P5 |
| R-01 `?`는 오류 또는 none을 즉시 반환; `match`는 완전해야 함 | 명세 §4 | 모든 오류 전파·중첩 패턴 진단: W02–03, P5 |
| R-02 정수 범위 초과 `E3021`, 0 나눗셈 `E3020`, 범위 오류 `E3023` | 명세 §5 수치·리스트 규칙 | 상수 평가·백엔드·실패 정리의 차이: W02–03, P5 |
| R-03 진단 형식은 AI-JSON 스키마로 정의 | [AI-JSON 스키마](../../../avocet/docs/spec/ai-json-v1.0.schema.json), [진단 참조](../../../avocet/docs/reference/diagnostics.md) | 컴파일·런타임 진단과 실패 정리 전체의 대응: W02–03, P5 |

## SC-08 Contract, SC-09 Concurrency, SC-10 Interoperability

| 조사 단위와 확인한 규칙 | 정의 위치 | 미확인 및 담당 범위 |
| --- | --- | --- |
| C-01 `requires`·`ensures` 및 struct invariant의 평가·위반 | 명세 §5; [계약 lowering](../../../avocet/docs/design/mir/contract-clauses.md) | 상속·정적 검증의 계약과 지원 상태: W02–03, P7 |
| C-02 계약식 호출의 허용 범위 | 명세 §5; 이전 조사에서 확인한 후속 RFC-0030은 기준 커밋과 별도 확인 필요 | 0.4.21에 후속 버전의 contract-callable 규칙은 기재되어 있지 않다. 기준 커밋의 실제 제한·테스트 확인: W03, P7 |
| N-01 태스크는 scope에서 생성; 취소는 협력적이며 종료 시 자식 정리 | 명세 §6.1 | 수명·취소·동기화 전 범위: W02–03, P8 |
| N-02 spawn 경계에서 RC 승격; 병렬 커널은 순수성 요구 | 명세 §3 규칙 6, §6.1–6.2 | 메모리 가시성·원자 연산·병렬 백엔드 지원 범위: W02–03, P8 |
| I-01 C FFI의 pin·view·콜백 및 외부 자원 정리 | 명세 §7.1; [FFI 설계](../../../avocet/docs/design/runtime/ffi.md) | ABI·호출 규약·플랫폼별 자원 이전: W02–03, P6 |
| I-02 Python 객체 및 참조 해제 | 명세 §3 규칙 7, §7.2 | Python 오류·자원·스레드 경계의 실제 구현: W02–03, P6 |
| I-03 내부·모듈 간·C 호출의 ABI 경계 | [ABI lowering](../../../avocet/docs/design/codegen/abi-lowering.md) | Windows/Linux 최소 ABI·기존 백엔드 재사용: W02–03, P6 |

## SC-11 Safety, SC-12 Compilation

| 조사 단위와 확인한 규칙 | 정의 위치 | 미확인 및 담당 범위 |
| --- | --- | --- |
| S-01 타입·초기화·범위 안전: 타입 오류 및 인덱스 검사 | 명세 §2, §5 리스트 규칙 | 초기화 안전의 전체 정의와 오류 경계: W02–03, P1·P2 |
| S-02 수명·메모리·자원 안전: 저장 제한, 별칭·pin·정리 | 명세 §3, §6.1, §7.1 | use-after-free·double-free 방지의 구현과 테스트: W02–03, P3–4·P6 |
| S-03 동시성 및 잘못된 identity 방지 | 명세 §6.1; [Pool 설계](../../../avocet/docs/design/memory/pool-and-handle.md) | 스레드 안전·ID generation 경계: W02–03, P4·P8 |
| K-01 AST·HIR·MIR과 단계 경계 | [컴파일러 구조](../../../avocet/docs/architecture/compiler.md), [MIR 파이프라인](../../../avocet/docs/design/mir/optimization-pipeline.md) | AST/HIR/MIR 불변식의 정식 목록과 검증기 존재 여부: W02, 전 단계 |
| K-02 lowering·소유권 변환·최적화의 의미 보존 | 명세 §5 평가·산술 규칙; MIR 파이프라인 | 변환별 불변식과 검증 범위: W02–03, 전 단계 |
| K-03 백엔드 동등성과 미지원 경로: 지원되지 않는 기능은 `E4017` | 명세 §6 Current backend limitations, §5 수치 규칙 | 기준 구현과의 알려진 차이는 [백엔드 비교](../reports/backend-equivalence.md)에 기록했다. Linux에서 1·2세대의 결과가 같았으며 Windows 호스트 검증이 남아 있다. [2세대 보고서](../reports/bootstrap-stage2.md) |
| K-04 부트스트랩 독립성, 빌드 결정성과 재현성 | [셀프 호스팅 RFC-0006](../../../avocet/docs/rfcs/0006-self-hosting-compiler.md), [개발 일정](../schedule.md#부트스트랩-마일스톤) | W31에서 Linux의 링크 독립성을 확인했다. W32에서 고정된 입력과 도구 체인으로 빌드한 2·3세대의 생성 C와 실행 파일이 일치했다. Windows의 독립성과 재현성 검증이 남아 있다. [재현성 보고서](../reports/bootstrap-reproducibility.md) |

## 조사 원칙과 후속 작업

- Phase 0에서는 원칙적으로 기존 동작을 바꾸지 않으며 새 언어 기능 추가를 제한합니다. 명세·설계·구현이 다르면 차이와 근거를 기록하고 독단적으로 해결하지 않습니다.
- W02의 대표 구현과 테스트는 [대응표](implementation-map.md)에 기록했습니다. 추가 조사에서 정의·구현·테스트를 찾지 못한 경우 미확인으로 남기고 임의의 경로를 채우지 않습니다.
- W03에서 도구 버전·명령·입력·출력·진단을 보존하고 Windows와 Linux에서 가능한 범위의 기준선을 확보합니다. 환경을 사용할 수 없으면 미검증 이유를 남깁니다. Phase 0 완료 판단은 1주차 완료와 별개입니다.
