# SC-01 타입 모델 설계: 표현, 동일성, 분류와 레이어별 책임

- **상태**: 채택 (Week 04 기준 구현 계약; 추론·제네릭·트레이트·호환성 확장은 후속 주차에서 보강)
- **작성일**: 2026-12-29
- **관련 문서**: [RFC-0001](../rfcs/0001-compiler-architecture.md), [개발 계획](../development-plan.md), [언어 명세](../spec.md), [Week 04 계획](../weekplan/weekplan-04.md)
- **구현 모듈**: `src/sema/types.avo`

## 1. 목적과 범위

이 문서는 Semantic Core **SC-01(Type)** 의 기초 계약을 정의한다. 목표는 컴파일러의 모든 레이어(L2 파서부터 L8 C11 코드 생성까지)가 **단일 타입 표(`TypeTable`)** 와 **단일 분류·범위·표시 규칙**을 공유해, 레이어마다 타입 해석이나 스칼라/힙 판정이 달라지는 결함을 차단하는 것이다.

이번 계약은 다음 네 가지를 고정한다.

1. **표현(Representation):** 평탄한 배열 기반 구조적 인터닝 테이블과 `i64` 타입 식별자(`TypeId`).
2. **동일성(Identity):** `TypeId` 비교를 곧 타입 동일성으로 보장하는 정규화 규칙.
3. **분류와 범위(Classification & Ranges):** 수치·정수·부호·부동소수·비트 폭·저장 분류(스칼라 대 힙)·비교/정렬/맵 키 가능성·정수 값 범위(`u64` 포함)·표준 표시 이름.
4. **레이어별 책임(Layer Responsibilities):** 각 컴파일러 단계가 타입 표에 대해 허용되는 쓰기·조회 연산과 금지되는 중복 판정.

타입 호환성(암묵적 Optional 승격 포함), 타입 추론, 제네릭 인스턴스화, 트레이트 제약, `mut` 및 스코프 제한 타입(`E2044`/`E6010`)의 세부 규칙은 이 표현과 식별자 위에 Phase 1 후속 주차(Week 06–07)에서 확장한다.

---

## 2. 타입 표현 (Type Representation)

### 2.1 평탄한 배열과 `i64` 식별자

[RFC-0001](../rfcs/0001-compiler-architecture.md)에 따라 타입은 재귀 객체가 아니라 `TypeTable` 내부의 평탄한 배열로 저장하며, 외부에서는 불투명 정수 인덱스 `i64`(`TypeId`)로만 참조한다.

```text
TypeTable
├── entries: [TypeEntry]     // 인덱스 == TypeId (0부터 단조 증가)
├── type_args: [i64]         // Tuple 원소, Fn 매개변수, 명목 타입 인자용 평탄 풀
└── intern: {str: i64}       // 정규 구조 키 -> TypeId (O(1) 중복 제거)
```

`TypeEntry`는 태그(`TypeTag`), 고정 슬롯(`arg0: i64`, `arg1: i64`), 가변 길이 구간(`args_start: i64`, `args_len: i64`), 그리고 명목 타입·타입 매개변수의 이름(`name: str`)을 담는다. 재귀 `enum`을 쓰지 않으므로 깊은 중첩 해제나 자기 빌드 부분집합 제약을 위반하지 않는다.

### 2.2 사전 인터닝된 고정 식별자

기본 타입과 특수 센티널 타입은 `TypeTable` 생성 시 고정 인덱스로 항상 먼저 등록한다.

| 상수 | `TypeId` | 표시 이름 | 의미 |
| --- | --- | --- | --- |
| `TY_ERROR` | `0` | `<error>` | 오류 복구용 센티널 타입 |
| `TY_UNIT` | `1` | `()` | 단위(Unit) 타입. 빈 튜플 `()`의 유일한 표현 |
| `TY_NEVER` | `2` | `!` | 발산(Never) 바닥 타입 (`return`, `exit` 등) |
| `TY_BOOL` | `3` | `bool` | 불리언 |
| `TY_I8` | `4` | `i8` | 8비트 부호 있는 정수 |
| `TY_I16` | `5` | `i16` | 16비트 부호 있는 정수 |
| `TY_I32` | `6` | `i32` | 32비트 부호 있는 정수 |
| `TY_I64` | `7` | `i64` | 64비트 부호 있는 정수 |
| `TY_U8` | `8` | `u8` | 8비트 부호 없는 정수 |
| `TY_U16` | `9` | `u16` | 16비트 부호 없는 정수 |
| `TY_U32` | `10` | `u32` | 32비트 부호 없는 정수 |
| `TY_U64` | `11` | `u64` | 64비트 부호 없는 정수 |
| `TY_F32` | `12` | `f32` | 32비트 IEEE-754 부동소수 |
| `TY_F64` | `13` | `f64` | 64비트 IEEE-754 부동소수 |
| `TY_STR` | `14` | `str` | UTF-8 불변 문자열 |

### 2.3 복합·명목·매개변수 타입

| 종류 | 구조 | 정규화 및 저장 규칙 |
| --- | --- | --- |
| `List` | `[T]` | `arg0 = elem_id` |
| `Map` | `{K: V}` | `arg0 = key_id`, `arg1 = val_id` |
| `Tuple` | `(T0, T1, ...)` | 원소 0개(`[]`)는 **`TY_UNIT`으로 정규화**한다. 원소 1개 이상은 `type_args` 구간에 저장한다. |
| `Option` | `T?` | `arg0 = inner_id` |
| `Result` | `Result<T, E>` | `arg0 = ok_id`, `arg1 = err_id` |
| `Fn` | `fn(P0, ...) -> R` | 매개변수는 `type_args` 구간, 반환 타입은 `arg0 = ret_id` |
| `Struct` | `Name<A0, ...>` | 명목 구조체. `name`은 모듈 정규화 이름(또는 로컬 이름), 타입 인자는 `type_args` 구간 |
| `Enum` | `Name<A0, ...>` | 명목 열거형. `Struct`와 서로 다른 태그를 사용해 구분한다. |
| `TypeParam` | `T` | 제네릭 타입 매개변수. `arg0 = param_index`, `name = 이름` |

---

## 3. 타입 동일성 (Type Identity)

### 3.1 식별자 동등성 불변식

같은 `TypeTable` 안에서 두 타입 `a`, `b`가 동일한 타입임은 **`a == b` (`i64` 동등성)** 와 필요충분조건이다.

- **구조적 타입** (`List`, `Map`, `Tuple`, `Option`, `Result`, `Fn`): 생성자 태그와 구성 요소 `TypeId` 시퀀스가 모두 같으면 반드시 같은 `TypeId`를 반환한다.
- **명목 타입** (`Struct`, `Enum`): 종류(`Struct` 대 `Enum`), 정규화 이름, 타입 인자 `TypeId` 시퀀스가 모두 같으면 같은 `TypeId`다. 필드 구조가 같더라도 이름이 다른 두 구조체는 서로 다른 `TypeId`를 가진다.
- **타입 매개변수** (`TypeParam`): `(param_index, name)` 쌍으로 인터닝한다. 서로 다른 위치·이름의 매개변수는 다른 `TypeId`를 가진다.
- **빈 튜플 정규화**: `type_tuple(table, [])`는 새 엔트리를 만들지 않고 `TY_UNIT`을 반환한다. 따라서 `()`를 나타내는 식별자는 `TY_UNIT` 하나뿐이다.
- **불변성**: 한 번 발급된 `TypeId`의 엔트리는 수정하거나 재사용하지 않는다.

### 3.2 `Error`와 `Never`의 동일성 주의

- `TY_ERROR`는 구조적으로 자신과만 같은 `TypeId`(`TY_ERROR == TY_ERROR`)를 가진다. 단, 타입 검사기(L3)의 **호환성 검사**에서는 연쇄 오류를 막기 위해 어느 한쪽이 `TY_ERROR`이면 호환으로 취급한다. 동일성(`==`)과 호환성(assignability)은 명확히 분리한다.
- `TY_NEVER`는 `TY_UNIT`이나 `TY_ERROR`와 별개의 타입이다. 발산 표현식(`return`, `std.process.exit`)은 `TY_NEVER`를 가지며, L3 호환성 규칙에서 임의의 기대 타입에 대입 가능하다.

---

## 4. 타입 분류와 범위 (Classification & Integer Ranges)

### 4.1 분류 술어 표

모든 분류 술어는 `src/sema/types.avo`가 유일하게 정의하며, `TY_ERROR`와 `TY_NEVER`에 대해서는 엄격하게 동작한다(오류 억제는 L3의 호환성 단계에서 명시적으로 수행).

| 술어 | 참이 되는 타입 | 비고 |
| --- | --- | --- |
| `is_int` | `i8..i64`, `u8..u64` | 8종 정수 타입 |
| `is_signed_int` | `i8`, `i16`, `i32`, `i64` | 부호 있는 정수 |
| `is_unsigned_int` | `u8`, `u16`, `u32`, `u64` | 부호 없는 정수 |
| `is_float` | `f32`, `f64` | 부동소수 |
| `is_numeric` | `is_int \|\| is_float` | 수치 타입 전체 |
| `bit_width` | `i8`/`u8`→8, `i16`/`u16`→16, `i32`/`u32`/`f32`→32, `i64`/`u64`/`f64`→64 | 그 외 `none` |
| `is_copy_scalar` | `i8..i64`, `u8..u64`, `f32`, `f64`, `bool`, `Unit`, `Never`, `Error` | RC 불필요, 값 복사/C 스칼라 |
| `is_heap` | `str`, `List`, `Map`, 비어 있지 않은 `Tuple`, `Option`, `Result`, `Fn`, `Struct`, `Enum` | [RFC-0001](../rfcs/0001-compiler-architecture.md)의 RC 공유 힙 객체(COW 대상). `TypeParam`은 단형화 전 미확정(`StorageClass.Unresolved`)이므로 `is_copy_scalar`·`is_heap` 모두 `false` |
| `is_comparable` | 원시 스칼라(`i8..u64`, `f32`, `f64`, `bool`), `str`, `Unit`; 재귀적으로 모든 원소가 비교 가능한 `List`, `Map`, `Tuple`, `Option`, `Result`; 타입 인자가 비교 가능하고 비교 금지 내장 타입이 아닌 `Struct`/`Enum` | `Fn`은 항상 `false`(명세 §2: 함수 값은 동등성 없음). `Struct`/`Enum`의 실제 필드·페이로드 검증은 L3가 선언 정의를 참조해 완성 |
| `is_orderable` | 모든 수치 타입(`i8..u64`, `f32`, `f64`), `str` (및 명목 표준 타입 `std.time.Duration`, `std.time.Instant`) | `bool`은 `<`/`>` 연산 대상이 아님(기준 구현 `is_ordered`와 일치) |
| `is_valid_map_key` | `i64`, `bool`, `str` | 명세 §3 맵 키 계약과 일치 |

> [!NOTE]
> `std.arena.Id<T>`, `std.time.Duration`, `std.time.Instant`, `ffi.Ptr<T>` 등 특수 내장 명목 타입의 인라인/니치(niche) 표현 최적화는 Phase 4(SC-04 레이아웃 RFC)에서 조정할 수 있다. Week 04의 `is_heap`은 [RFC-0001](../rfcs/0001-compiler-architecture.md)의 일반 원칙을 따르되, 내장 스칼라 핸들이 확정되면 `storage_class` 단일 함수만 갱신해 전 레이어에 일괄 반영한다.

### 4.2 정수 값 범위 (`u64` 포함)

Avocet 정수 리터럴 검증(`E4001`)과 산술/변환 검사(`E3021`)를 위해 8종 정수 타입 모두 정확한 폐구간을 제공한다. `u64`의 최댓값(`18446744073709551615`)은 `i64`에 담기지 않고 `i64`의 최솟값(`-9223372036854775808`)은 `u64`에 담기지 않으므로, `IntRange`는 부호 플래그와 함께 `min_signed: i64`, `max_signed: i64`, `max_unsigned: u64`를 함께 보관한다.

| 타입 | 최솟값 | 최댓값 |
| --- | --- | --- |
| `i8` | `-128` | `127` |
| `i16` | `-32768` | `32767` |
| `i32` | `-2147483648` | `2147483647` |
| `i64` | `-9223372036854775808` | `9223372036854775807` |
| `u8` | `0` | `255` |
| `u16` | `0` | `65535` |
| `u32` | `0` | `4294967295` |
| `u64` | `0` | `18446744073709551615` |

리터럴 적합성 검사 `type_int_literal_fits(table, id, raw)`는 선택적 선행 `-`, 밑줄(`_`), 진법 접두사(`0x`/`0X`, `0b`/`0B`, `0o`/`0O`, 10진)를 오버플로 없이 판정하며, `-9223372036854775808` (`i64`) 및 `18446744073709551615` (`u64`) 경계를 정확히 수용하고 범위를 1이라도 벗어나면 거부한다.

### 4.3 표시 이름 (Display Names)

기준 컴파일러(`avocet-hir/src/ty.rs`)의 `Display` 형식과 일치시킨다.

| 타입 | 표시 형식 | 예시 |
| --- | --- | --- |
| 기본/특수 | 이름 그대로 | `i64`, `u64`, `f64`, `bool`, `str`, `()`, `!`, `<error>` |
| `List` | `[<elem>]` | `[i64]` |
| `Map` | `{<key>: <val>}` | `{str: i64}` |
| `Tuple` | 1원소 `(<t0>,)`, 다원소 `(<t0>, <t1>, ...)` | `(i64,)`, `(i64, str)` |
| `Option` | 내부가 `Fn`이면 `(<inner>)?`, 그 외 `<inner>?` | `str?`, `(fn(i64) -> i64)?` |
| `Result` | `Result<<ok>, <err>>` | `Result<i64, str>` |
| `Fn` | 반환이 `()`이면 `fn(<p...>)`, 아니면 `fn(<p...>) -> <ret>` | `fn(i64)`, `fn(i64, str) -> bool` |
| `Struct` / `Enum` | 인자 없으면 `<name>`, 있으면 `<name><<a...>>` | `User`, `Box<str>` |
| `TypeParam` | `<name>` | `T` |

---

## 5. 레이어별 책임 경계

[RFC-0001](../rfcs/0001-compiler-architecture.md)의 의존 방향(`source/diag` → `token/lexer` → `types` → `ast/parser` → `check/hir` → `mir/lower/verify` → `own` → `layout` → `emit_c` → `driver/main`)을 엄격히 유지한다.

| 레이어 | `TypeTable` 접근 권한 | 책임 | 금지 사항 |
| --- | --- | --- | --- |
| **L1 Lexer (`token`, `lexer`)** | 접근 없음 | 토큰과 원시 리터럴 문자열만 생성 | 숫자 범위·타입 판정 금지 |
| **L2 Parser (`ast`, `parser`)** | 접근 없음 | 구문 타입 표기(`TypeExpr`)를 AST에 보존 | 타입 인터닝·이름 해석 금지 |
| **L3 Semantic / L4 HIR (`check*`, `hir`)** | **읽기 + 쓰기(유일한 주요 생성자)** | AST `TypeExpr`을 `TypeTable`에 인터닝, 타입 추론·호환성·정수 리터럴 범위(`type_int_literal_fits`)·비교/정렬/맵 키·명목 필드 구조적 비교 검증, HIR 모든 식/바인딩에 확정 `TypeId` 기록 | 자체 타입 enum 복제, 문자열 비교로 타입 판정 금지 |
| **L5 MIR Lowering & Verify (`mir`, `lower*`, `verify`)** | 읽기 전용 (필요 시 합성 튜플/옵션만 제한적 인터닝) | 모든 MIR 로컬·임시 값·연산에 `TypeId` 보존, 경계 검증기에서 연산자-타입 분류 불변식 재확인 | 스칼라/힙·정수 범위 테이블 중복 정의 금지 |
| **L6 Ownership (`own*`)** | 읽기 전용 | `is_copy_scalar` / `is_heap`을 기준으로 `Dup`·`Drop`·`MakeUnique` 대상 판별 | 별도의 RC 필요 여부 하드코딩 금지 |
| **SC-04 Layout (`layout`)** | 읽기 전용 | `TypeId`와 구조체/열거형 정의로부터 C11 크기·정렬·필드 오프셋 산출 | 타입 동일성 자체 구현 금지 |
| **L8 Backend (`emit_c*`)** | 읽기 전용 | `TypeId`에 대응하는 C11 타입 이름·검사 산술 함수(`int_range`·`is_signed_int`·`bit_width`) 출력 | 백엔드 전용 타입 추측 금지 |
| **L10 Runtime (`runtime/avo_rt.*`)** | 컴파일 타임 표 없음 | 생성된 C11이 넘긴 레이아웃/태그·RC 규약만 실행 | 언어 타입 규칙 재해석 금지 |

---

## 6. 후속 확장 계획 (Phase 1 잔여)

- **Week 06 (타입 검사기):** 엄격한 대입 호환성(`T` → `T?` 암묵 승격, `Never` 승격, `Error` 오류 억제, `[T]` → `[T?]` 비허용), 명시적 수치 변환 규칙, `Struct`/`Enum` 필드 정의를 결합한 완전한 구조적 동등성 검사.
- **Week 07+ (제네릭·트레이트·스코프 제한):** `TypeParam` 치환(`substitute`) 및 단형화 테이블, 트레이트 바운드 검사, 스코프 제한 타입(`TaskHandle`, `TaskScope`, `ffi.View`, `ffi.PinGuard`) 중첩 저장 거부(`E2044`/`E6010`).
