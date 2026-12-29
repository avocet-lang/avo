# Avo 개발 계획

상태: 초안. 이 문서는 개발 목표이며 현재 구현 상태를 뜻하지 않습니다. 일정은 [개발 일정](schedule.md), 문서 관리 원칙은 [문서 안내](README.md)를 참고합니다.

## 목표와 원칙

Avo는 Avocet으로 작성하는 Avocet 컴파일러입니다. 기존 Rust 구현 `avocet`으로 Avo를 빌드하고, Avo로 자신을 빌드하는 셀프 호스팅을 목표로 합니다. 우선 Windows와 Linux를 지원하고, 다른 환경은 기능의 안정성과 효율성을 확보한 후 확장합니다. 안정성과 정확성을 우선하며 성능 최적화는 이후에 고려합니다. 필수적인 정확성 검사와 검증은 최적화 시기와 관계없이 수행합니다.

기존 Rust `avocet`의 구현 모듈은 재사용하지 않습니다. 특히 기존 런타임·백엔드와 그 관련 라이브러리를 Avo의 구현 의존성으로 사용하지 않고, Avo의 런타임과 MIR 이후 코드 생성·대상 코드 출력·링크 경로는 이 프로젝트에서 새로 구현합니다. 기존 언어 명세와 테스트는 재사용하고, 초기 빌드 및 비교 기준으로 기존 `avocet` 도구를 사용합니다. 기존 코드와 설계 조사는 이해와 이력 확인을 위한 것이며 구현 모듈을 가져오는 계획이 아닙니다. 테스트를 새 컴파일러에 맞게 실행할 때 필요한 어댑터와 환경 의존성을 기록합니다.

기존 Avocet의 기준은 커밋 `40cfdffa1e694b59bf4f99f11788d460498d6a71` (`v0.1.7`)이며, 이 저장소의 [언어 명세](spec.md)는 해당 커밋의 `0.4.21`이다. 기존 저장소의 현재 작업 트리 및 이후 버전 자료는 기준과 구분합니다. 명세 간 또는 명세와 구현 간 불일치는 차이를 기록하고 해결 전까지 판단을 유보합니다.

기존 `avocet`으로 빌드한 첫 Avo 실행 파일 자체는 부트스트랩 도구가 사용한 런타임에 의존할 수 있습니다. 하지만 그 Avo가 생성하는 다음 세대와 프로그램은 기존 `avocet`의 런타임·백엔드 모듈을 필요로 하지 않아야 합니다. 단계별 의존성을 빌드 산출물과 링크 내역으로 검증합니다. 외부 코드 생성 도구, 시스템 라이브러리와 링커의 사용 여부·범위는 미결정이며 선택한 의존성을 기록하고 검증합니다.

현재 패키지는 시작 프로그램과 인라인 테스트만 포함합니다. Phase 0에서는 기존 Rust 구현과 문서의 현황을 조사하되 원칙적으로 기존 동작을 바꾸지 않고 새 언어 기능의 추가를 제한합니다. 기존 동작이 명세와 다르면 차이를 기록하고 해결 방침을 정합니다.

## 레이어

| 레이어 | 주요 역할 | 입력 → 출력 |
| --- | --- | --- |
| L1 Lexer | 어휘 분석 | Source → Token |
| L2 Parser | 문법 분석 | Token → AST |
| L3 Semantic Analysis | 이름 해석, 타입 검사, 진단 | AST → 의미 분석 정보 |
| L4 HIR | 고수준 의미 표현 | 분석된 AST → HIR |
| L5 MIR Lowering | 제어 흐름 및 연산 변환 | HIR → MIR |
| L6 Ownership Analysis | 소유권, 복사, 이동, 해제 분석 | MIR → 소유권 정보가 반영된 MIR |
| L7 Optimization | RC 제거, FBIP, MIR 검증 | MIR → 최적화된 MIR |
| L8 Backend | 대상 플랫폼 코드 생성 | MIR → 대상 코드 |
| L9 Execution / Linking | 실행 및 링크 | 대상 코드 → 실행 가능한 프로그램 |
| L10 Runtime | 실행 중 필요한 공통 기능 | 런타임 API 및 ABI |

MIR 검증은 최적화 결과뿐 아니라 변환 경계에서도 수행합니다. 런타임은 단순한 선형 파이프라인의 마지막 변환이 아니라 생성된 프로그램과 ABI를 통해 협력합니다.

## 레이어를 관통하는 공통 설계

아래 순서는 의미 체계를 검토하는 우선순위이며, 특정 레이어에만 소속된다는 뜻이 아닙니다. 기존 구현의 이름은 조사할 참조점이지 Avo의 구현 완료를 뜻하지 않습니다.

| 우선순위 | 의미 체계 | 관련 구현 및 설계 |
| --- | --- | --- |
| 1 | Type System | 타입 표현 및 분류 |
| 2 | Value Semantics | 값의 복사, 이동, 변경 |
| 3 | Ownership Semantics | 소유권 분석 |
| 4 | Lifetime Semantics | 생명주기 분석 |
| 5 | Release Semantics | ReleasePlan |
| 6 | Value Storage Semantics | ValueDescriptorV1 |
| 7 | Value Layout | DESIGN-MEM-006 |
| 8 | Reference Counting | Dup, Drop, deferred drop |
| 9 | Copy-on-Write Semantics | MakeUnique, FBIP |
| 10 | ABI Semantics | 런타임 및 백엔드 ABI |
| 11 | IR Invariants | MIR Verifier |
| 12 | Backend Equivalence | LLVM, Cranelift, WASM 간 동등성 |

백엔드 목록은 검토 대상이며 각 백엔드나 플랫폼의 지원을 약속하지 않습니다. 저장·해제 계약은 언어 명세를 기준으로 새로 설계합니다.

## Semantic Core

Semantic Core는 특정 레이어가 아닌 모든 레이어가 공유하는 의미적 기반입니다. 각 모델의 규칙, 표현, 책임 경계와 검증을 명시하고 중복되거나 모순된 구현을 식별합니다.

| ID | 모델 | 다루는 내용 |
| --- | --- | --- |
| SC-01 | Type | identity, classification, compatibility, conversion, inference, generics, traits, composite types, mutability, scope-bound types |
| SC-02 | Value | construction, initialization, copy, move, mutation, equality, identity, numeric·collection semantics, default value |
| SC-03 | Ownership | transfer, borrowing, lifetime, aliasing, shared ownership, reference counting, copy-on-write, escape analysis contract, cross-thread ownership |
| SC-04 | Memory | allocation·deallocation, layout, alignment, storage, value descriptor, release plan, deferred drop, resource management, pool/ID identity와 generation |
| SC-05 | Execution | evaluation order, control flow, function invocation, parameter passing, return, closure capture, pattern matching, scope entry·exit, initialization order, termination |
| SC-06 | Effect | side effects, state mutation, purity, memory read/write, I/O 및 외부 효과, operation ordering, observable behavior |
| SC-07 | Error | compile-time·runtime errors, propagation, Optional/Result, trap, arithmetic failure, failure cleanup, diagnostic contract |
| SC-08 | Contract | preconditions, postconditions, invariants, inheritance, evaluation order, violation, runtime checking, static verification |
| SC-09 | Concurrency | asynchronous·parallel execution, task lifecycle, structured concurrency, cancellation, synchronization, memory visibility, atomics, thread safety, task capture·promotion |
| SC-10 | Interoperability | FFI, calling convention, ABI, runtime ABI, foreign value representation·resource ownership, platform representation, external error handling |
| SC-11 | Safety | type, memory, bounds, lifetime, resource, concurrency, initialization 안전성 및 use-after-free, double-free, invalid identity 방지 |
| SC-12 | Compilation | AST·HIR·MIR 불변식, lowering·optimization·ownership transformation 정확성, backend equivalence, determinism, diagnostic consistency |

우선 구현·안정화 순서와 목적은 다음과 같습니다.

| 순서 | 모델 | 목적 |
| --- | --- | --- |
| 1 | Type, Value | 언어의 기초 의미 확립 |
| 2 | Ownership, Memory | 메모리 관리 결함 감소 |
| 3 | Execution, Effect, Error | 실행 의미의 일관성 확보 |
| 4 | Safety, Compilation | 레이어별 검증 체계 확립 |
| 5 | Interoperability | 새 백엔드·런타임과 외부 시스템의 경계 확립 |
| 6 | Contract, Concurrency | 고급 언어 기능의 안정화 |

Safety와 Compilation은 별도 후반 작업에만 미루지 않고 모든 단계에 적용합니다. 새 런타임·백엔드와 플랫폼에 필요한 최소 ABI도 Phase 0부터 정의하고 검증합니다.

## 단계별 계획

각 단계는 아래 순서로 진행하되 발견된 의존성에 따라 필요한 작업을 앞당길 수 있습니다. 단계 완료에는 해당 규칙의 문서, 구현 위치와 검증 근거가 필요합니다.

### Phase 0 — 현황 분석 및 기준선

기존 명세, RFC, ADR과 설계 문서를 조사하고 의미 규칙별 정의·구현·테스트 위치를 연결합니다. 레이어 간 중복, 의미 규칙 간 불일치와 명세·구현 간 차이를 기록하고 컴파일·실행 결과의 기준선을 확보합니다. 최소 ABI와 검증 방법도 식별합니다. 완료 조건은 주요 의미 규칙의 정의 위치, 구현 위치, 검증 방법을 추적할 수 있는 것입니다. 아직 없는 구현이나 테스트는 공백으로 기록합니다.

### Phase 1 — Type Model (SC-01)

Type Representation → Identity → Classification → Compatibility → Conversion → Composite Types → Generic Types → Trait Semantics → Mutability → Scope-bound Types 순서로 정립합니다. Type Inference도 모델과 레이어 간 계약에 포함합니다. 목표는 모든 레이어가 동일한 타입을 일관되게 분류하고 해석하는 것입니다.

### Phase 2 — Value Model (SC-02)

Construction → Initialization → Copy → Move → Mutation → Identity → Equality → Numeric Semantics → Collection Semantics를 정립하고 기본값의 의미도 규정합니다. 논리적 값의 의미를 물리적 저장 표현과 분리합니다. 예를 들어 Optional의 의미는 태그와 포인터 또는 별도 박스 같은 표현 선택에 의존하지 않아야 합니다.

### Phase 3 — Ownership Model (SC-03)

Ownership Classification → Transfer → Borrowing → Lifetime → Aliasing → Shared Ownership → Reference Counting Contract → Copy-on-Write Contract → Escape Analysis Contract → Cross-thread Ownership 순서로 다룹니다. 프런트엔드, MIR, 최적화기와 백엔드가 소유권과 생명주기를 일관되게 판단하도록 합니다.

### Phase 4 — Memory Model (SC-04)

Value Layout → Size / Alignment → Allocation / Deallocation → Value Storage → ReleasePlan → ValueDescriptor → Reference Counting Implementation → Deferred Drop → Resource Management → Pool / ID Storage and Identity를 다룹니다. 타입, 소유권, 저장과 해제가 일관된 계약을 따르도록 새 런타임을 구현합니다. 표현과 자료구조는 언어 계약과 테스트를 바탕으로 결정합니다.

### Phase 5 — Execution / Effect / Error (SC-05, SC-06, SC-07)

Evaluation Order → Control Flow → Function Invocation → Pattern Matching → Closure Capture → Side Effects → Operation Ordering → Observable Behavior → Runtime Error → Error Propagation → Runtime Trap → Failure Cleanup 순서로 다룹니다. 최적화 수준과 지원 백엔드가 달라도 관찰 가능한 실행 의미가 유지되어야 합니다.

### Phase 6 — Interoperability (SC-10)

Target Data Layout → Calling Convention → Runtime ABI → Backend Interface → FFI → Foreign Value Representation → Foreign Resource Ownership → External Error Handling을 정립합니다. 새 백엔드와 새 런타임, 외부 시스템 사이의 계약을 명확히 하고 Phase 0부터 필요한 최소 ABI를 별도로 검증합니다.

### 독립 백엔드·런타임 구현 경로

각 단계와 병행해 다음 수직 경로를 점진적으로 확보합니다. 구체적 대상 형식과 외부 도구는 결정 전에 각 운영체제의 지원 및 부트스트랩 가능성을 검증합니다.

1. **기초 계약:** 초기 언어 부분집합, MIR 불변식, 대상 데이터 레이아웃·호출 규약, 진단과 런타임 ABI를 정의합니다.
2. **기초 런타임:** 생성 코드가 사용하는 할당·해제, RC/COW, 문자열·컬렉션, 트랩·오류 및 자원 정리를 새로 구현하고 정상·실패 경로를 검증합니다. 초기 부분집합에 필요한 기능부터 확장합니다.
3. **코드 생성·링크:** 제어 흐름, 연산과 함수 호출을 MIR에서 선정한 대상 코드로 낮추고 Windows와 Linux에서 실행 파일을 만들도록 출력·링크 경로를 구현합니다. 선택한 시스템 도구·라이브러리 의존성을 명시합니다.
4. **호환성과 독립성:** 기존 테스트와 명세를 적용해 진단·동작을 비교합니다. 후속 컴파일러와 생성 프로그램은 기존 Rust 런타임·백엔드의 라이브러리와 모듈에 링크하거나 이를 실행 시 호출하지 않아야 합니다. 빌드 설정·링크 내역과 산출물을 확인하고, 기존 구현을 제거한 별도 환경에서 링크·실행해 정적 포함과 실행 시 의존성을 함께 조사합니다. 외부 시스템 도구와 라이브러리는 목록을 따로 유지합니다.

### Phase 7 — Contract (SC-08)

Preconditions → Postconditions → Invariants → Contract Inheritance → Contract Evaluation Order → Contract Violation → Runtime Contract Checking → Static Contract Verification을 다룹니다. 정적 계약 검증은 셀프 호스팅에 필수가 아니므로 후속 개발로 분리할 수 있습니다.

### Phase 8 — Concurrency (SC-09)

Concurrency Memory Model → Thread Safety → Atomic Operations → Synchronization → Task Lifecycle → Task Capture and Promotion → Asynchronous Execution → Cancellation → Structured Concurrency 순서로 정립합니다. 병렬 실행의 의미와 안전성도 다룹니다. 소유권, 메모리, 실행과 오류 모델에 대한 의존성을 먼저 확인합니다.

## 구현과 검증 전략

- Phase 0 기준선과 추적표를 바탕으로 렉서부터 의미 분석, IR, 소유권, 백엔드와 링크까지 필요한 수직 경로를 점진적으로 구현합니다. 의미 모델 단계가 선행된 후에야 해당 레이어 작업을 시작해야 한다는 뜻은 아닙니다.
- 각 경계에서 IR 불변식과 변환의 의미 보존을 검증하고, 진단·실행 결과를 기존 `avocet`과 명세에 대조합니다. 명세와 기존 구현의 차이는 별도로 분류합니다.
- Windows와 Linux에서 지원 범위별 테스트를 실행하고, 실패·트랩과 자원 해제 경로도 검증합니다. 성능 개선은 정확성을 유지하는 테스트를 확보한 뒤 측정해 진행합니다.
- Rust `avocet`으로 Avo를 빌드하고, 그 Avo로 다시 Avo를 빌드하는 부트스트랩을 추진합니다. 첫 실행 파일의 부트스트랩 의존성과 이후 산출물의 독립성을 구분해 확인합니다. 이어서 후속 세대의 기능과 바이너리를 비교하며 도구·환경을 포함한 재현성 범위와 통과 기준은 별도로 정합니다.

참고: [언어 명세](spec.md), [초기 셀프 호스팅 RFC-0006](../../avocet/docs/rfcs/0006-self-hosting-compiler.md). 초기 RFC는 이전 계획의 이력이며 기존 런타임·백엔드 재사용을 포함한 구현 방안과 일정은 이 프로젝트의 현재 방침이 아닙니다.
