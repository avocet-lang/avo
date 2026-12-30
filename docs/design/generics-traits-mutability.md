# SC-01 제네릭·트레이트·가변성·스코프 제한 타입 및 속성 계약

- **상태**: 채택 (Week 07 구현 계약 · Phase 1 마무리)
- **작성일**: 2026-12-29
- **관련 문서**: [RFC-0001](../rfcs/0001-compiler-architecture.md), [타입 모델](type-model.md), [타입 호환성과 변환](type-compatibility.md), [복합 타입과 HIR](composite-types-and-hir.md), [언어 명세](../spec.md), [Week 07 계획](../weekplan/weekplan-07.md)
- **구현 모듈**: `src/sema/types.avo`, `src/sema/hir.avo`, `src/sema/check_env.avo`, `src/sema/check_attr.avo`, `src/sema/check_gen.avo`, `src/sema/check_safety.avo`, `src/sema/check_pat.avo`, `src/sema/check_expr.avo`, `src/sema/check.avo`

## 1. 목적과 범위

이 문서는 Phase 1 타입 시스템의 마지막 구성 요소인 **제네릭과 타입 추론**, **트레이트·바운드·`impl` 메서드·`Display`**, **단형화(monomorphization) 인스턴스 수집**, **가변성(`E2042`)**, **스코프 제한 타입 저장 금지(`E2044`, `E6010`)**, 그리고 **선언 속성 검증(`E4020`–`E4024`, `W4025`–`W4026`)** 의 계약을 정의한다.

설계 원칙은 다음과 같다.

1. **단일 타입 표와 평탄한 배열 IR 유지:** 제네릭 매개변수(`TypeParam`), 치환(`type_substitute`), 트레이트·`impl`·단형화 인스턴스 모두 [RFC-0001](../rfcs/0001-compiler-architecture.md)의 평탄한 배열과 `i64` 식별자로 표현한다.
2. **명확한 추론 우선순위:** 제네릭 타입 인자 추론은 항상 **명시적 인자 → 호출 값 인자 → 기대 타입(expected type)** 순서를 따르며, 충돌 시 값 인자가 우선해 `E4001`을 보고한다.
3. **인스턴스 단위 검증:** 제네릭 본문 안의 동등성 비교와 스코프 제한 타입 저장은 제네릭 정의 시점이 아니라 **구체 단형화 인스턴스마다** 검증한다.
4. **미지원 기능의 명시적 거부:** 태스크와 `async` 블록, 트레이트 메서드 선언의 계약 절, FFI 블록(`use c`/`use py`/`ffi {}`), 2급 참조(`View`/`MutRef`), GPU 커널 등 Phase 1 범위 밖 기능은 계속 `E4017`로 거부한다.

---

## 2. 제네릭 선언과 타입 추론

### 2.1 제네릭 선언과 매개변수 색인 규약

제네릭 타입 매개변수를 가질 수 있는 선언은 다음과 같다.

- 제네릭 구조체: `struct Box<T> { value: T }`, `struct Pair<A, B> { ... }`
- 제네릭 열거형: `enum Node<M> { Text(str), Button(str, M), Column([Node<M>]) }`
- 제네릭 함수: `fn ident<T>(x: T) -> T`, `fn render<T: Printable>(item: T) -> str`
- 제네릭 `impl` 블록과 메서드 자체 제네릭 매개변수:
  - `impl<A, B> Pair<A, B> { fn left(self) -> A { ... } }`
  - `impl Counter { fn wrap<T>(self, x: T) -> [T] { ... } }`
  - `impl<A> Box<A> { fn map<B>(self, f: fn(A) -> B) -> Box<B> { ... } }`

`TypeTable`에서 제네릭 매개변수는 `TypeTag.TypeParam(arg0 = param_index, name)`으로 인터닝한다. 메서드가 속한 `impl`에 `K`개의 타입 매개변수가 있고 메서드 자체에 `M`개의 타입 매개변수가 있으면, `impl` 매개변수는 `0 .. K-1`, 메서드 자체 매개변수는 `K .. K+M-1` 색인을 사용한다. 따라서 모든 치환(`type_substitute(t, ty, subst)`)은 길이 `K + M`의 배열 조회 한 번으로 완료된다.

### 2.2 타입 인자 결정 및 추론 순서

제네릭 함수·메서드 호출, 제네릭 구조체 리터럴, 제네릭 열거형 생성자, 제네릭 함수 값(`ident<i64>`, `ui.text<Msg>`)에서 타입 인자는 다음 순서로 결정한다.

1. **명시적 타입 인자:** `<T0, T1, ...>`가 주어지면 개수 불일치 시 `E4003`을 보고하고, 각 타입 인자를 확정 바인딩으로 고정한다.
2. **기대 타입 기반 사전 힌트 및 제네릭 생성자 전파:** 명시적 인자가 없고 외부 문맥에 기대 타입(`let` 주석, `return`, 함수·메서드 매개변수, 구조체 필드, 리스트 원소, `if`/`match` 분기, 기본값 표현식 등)이 있으면, 반환/결과 타입 템플릿을 기대 타입과 구조적으로 대조한다.
   - **제네릭 함수·메서드 호출:** 기대 타입은 **잠정 힌트**로만 계산하여 중첩 호출과 복합 인자(예: `column([text("a"), button("b", Msg.Inc)])`, `size(left((text("ab"), 1)))`)의 내부 식에 전파하되 확정 바인딩으로 잠그지 않는다.
   - **제네릭 구조체 리터럴·열거형 생성자 (`Box { v: id(3) }`, `Maybe.Just(id(3))`, `Maybe.Named { v: id(3) }`):** 외부 기대 타입(선택적 `T?` 한 겹 벗김 포함)이 생성 대상 명목 타입과 구조적으로 일치하면, 기대 타입에서 얻은 구체 타입 인자를 필드·페이로드 검사 전에 바인딩으로 고정한다. 이로써 기대 타입과 충돌하는 내부 필드·페이로드 식(`id(3)` 등)의 정확한 위치에 `E4001`을 보고한다.
3. **값 인자 기반 추론 (최우선 확정):** 각 값 인자(또는 구조체 리터럴 필드)를 검사한 뒤, 매개변수 타입 템플릿과 실제 인자 타입을 구조적으로 매칭(`type_match_pattern`)하여 타입 매개변수를 **확정 바인딩**한다.
   - 리스트(`[T]`), 튜플(`(A, B)`), Optional(`T?`), Result(`Result<T, E>`), 함수 타입(`fn(T) -> U`), 제네릭 구조체·열거형 내부의 매개변수도 재귀적으로 매칭한다.
   - `none`(`Option(<error>)`)·`[]`(`List(<error>)`)처럼 내부가 열린 인자는 타입 매개변수를 `<error>`로 고정하지 않으며, 다른 인자(예: `or_else(none, 4)`)나 기대 타입이 타입 매개변수를 결정하도록 둔다.
   - 값 인자가 결정한 타입이 기대 타입과 충돌하면 **값 인자가 우선**하고, 호출 결과의 호환성 검사에서 `E4001`을 보고한다.
4. **기대 타입 기반 보충 확정:** 모든 값 인자를 처리한 뒤에도 바인딩되지 않은 타입 매개변수는 기대 타입과 결과 타입 템플릿을 매칭해 확정한다(예: `let n: Node<Msg> = text("x")`, `let ys: [str] = empty()`, `let o: i64? = nothing()`, `let b: Box<i64> = Box { value: 4 }`, `let mut p: Pool<Handler> = Pool.new()`).
   - 리스트 리터럴 `[text("a"), button("b", Msg.Inc)]`처럼 외부 기대 타입은 없으나 형제 원소가 원소 타입을 결정하는 경우, 미결정 제네릭 원소를 잠시 보류했다가 리스트의 통일된 원소 타입(`Node<Msg>`)으로 후속 확정한다.
5. **추론 실패 (`E4001`):** 위 단계를 모두 마친 뒤에도 결정되지 않은 타입 매개변수 `P`가 남으면 `E4001`("Cannot infer type parameter 'P' of '<name>' from the arguments or the expected type.")을 보고한다.

### 2.3 교차 모듈 제네릭과 기본값

- 다른 모듈의 제네릭 함수·구조체·열거형·메서드는 호출자 모듈의 비공개·공개 타입으로 자유롭게 인스턴스화할 수 있다(예: `mid.wrap(User { ... })`, `ui.text<Msg>`).
- 제네릭 본문이나 기본값 표현식 내부의 이름과 트레이트 바운드는 **선언 모듈** 기준으로 해석된다. 따라서 `lib.first_name<T: Named>`의 `Named`는 `lib.Named`이며, 호출자 모듈의 타입이 `impl lib.Named for MyType`을 구현하면 바운드를 만족한다.

---

## 3. 트레이트, 바운드, `impl` 메서드와 `Display`

### 3.1 트레이트 선언과 `impl` 검증

- **트레이트 선언 (`trait Name { fn ... }`):**
  - 내부의 `Self`는 트레이트 대상 타입 자리표시자로 해석한다.
  - 같은 모듈의 중복 이름과 트레이트 내 중복 메서드 이름은 `E4004`다.
  - `pub trait`의 모든 메서드 시그니처는 같은 모듈의 비공개 타입을 노출할 수 없다(`E4028`).
- **고유 `impl` (`impl<...> Target { fn ... }`):**
  - `Self`는 `Target`으로 해석한다.
  - 메서드 이름이 대상 구조체의 함수 값 필드 이름과 같으면 `E4004`다(명세 §2).
  - 같은 대상 타입에 같은 이름의 고유 메서드를 중복 정의하면 `E4004`다.
  - 다른 모듈에서 비공개 고유 메서드를 호출하면 `E4011`이다.
  - `pub` 메서드의 시그니처에 비공개 타입이 포함되면 `E4028`이다. 단, `impl` 대상 타입 자체가 비공개이거나 비공개 타입 인자를 포함하면 외부 모듈에서 호출할 수 없으므로 면제한다(명세 §2).
- **트레이트 `impl` (`impl<...> Trait for Target { fn ... }`):**
  - 존재하지 않는 트레이트: `E4002` (트레이트 경로 위치).
  - 다른 모듈의 비공개 트레이트: `E4011`.
  - 트레이트에 없는 메서드를 구현: `E4008` (메서드 이름 위치).
  - 트레이트의 필수 메서드를 누락: `E4010` (`impl` 선언 위치).
  - 메서드 시그니처(매개변수 개수, `self`/`mut self`, 매개변수 타입, 반환 타입; `Self -> Target` 치환 후) 불일치: `E4001` (메서드 이름 위치).
  - 같은 `(Trait, Target)` 쌍의 중복 구현: `E4004`.

### 3.2 트레이트 바운드 검사 (`E4014`)

- 제네릭 매개변수의 바운드 `T: A + B`를 선언 시점에 선언 모듈의 트레이트 ID로 해석한다(미정의 `E4002`, 비공개 `E4011`).
- 제네릭 본문 안에서 `x: T`에 대해 메서드를 호출하면 `T`에 선언된 모든 바운드 트레이트에서 메서드를 찾는다.
- 구체 호출·인스턴스화 지점에서 각 바운드 `(param_idx, trait_id)`에 대해 `subst[param_idx]`가 `trait_id`를 구현하는지 확인한다.
  - 대상이 또 다른 `TypeParam`이면 현재 스코프의 바운드 집합에 `trait_id`가 포함되는지 확인한다.
  - 내장 마커 트레이트 `std.json.Serialize` / `std.json.Deserialize`는 명세 §2 JSON 규칙에 따라 구조적으로 유도 가능 여부를 판정한다.
  - 조건을 만족하지 않으면 호출/인스턴스화 식 위치에 **`E4014`** 를 보고한다.

### 3.3 `Display`와 출력·문자열 보간

- 명목 사용자 타입(`Struct`, `Enum`)은 로컬 이름이 `Display`이고 `fn show(self) -> str` 메서드를 정의하는 트레이트를 구현했을 때(또는 제네릭 타입 매개변수에 해당 `Display` 바운드가 있을 때) `print`, `println`, 문자열 보간 `"{x}"`에 사용할 수 있다.
- HIR에서는 해당 피연산자를 `x.show()` 메서드 호출(`HirExprKind.CallMethod`, 결과 타입 `str`)로 탈설탕화한다.
- 보간 형식 지정자(`"{x:>10}"`)는 반환된 `str`에 적용되므로 `TY_STR` 규칙으로 검증한다(`E4016`).
- `Display` 구현이 없는 사용자 타입이나 내장 복합 타입(튜플, 리스트, 맵, Optional, Result, 함수 값)을 출력·보간하면 `E4001`이다.

### 3.4 제네릭 동등성(`==`/`!=`) 검사

- 제네릭 본문 안에서 `a == b` 또는 `a != b`를 검사할 때 피연산자 타입이 `TypeParam`을 포함하면, 정의 시점에 즉시 거부하지 않고 **제네릭 동등성 의무(`GenericEqObligation`)** 를 기록한다.
- 단, 한쪽이 `none` 리터럴인 비교(`value == none`, `none != value`)는 내부 페이로드 타입의 동등성을 요구하지 않으므로 의무를 기록하지 않는다(명세 §2, `pass/generic_equality.avo`).
- 단형화 인스턴스 수집 단계에서 각 구체 타입 인자를 의무 타입에 치환해 `is_type_comparable_deep`으로 검사하며, 함수 값 등 비교 불가 타입을 포함하면 `E4001`을 보고한다.

---

## 4. HIR 타입 인자 보존과 단형화 인스턴스 수집

### 4.1 HIR 표현 확장 (`src/sema/hir.avo`)

후속 Phase(MIR lowering, C11 코드 생성)가 타입 추론을 다시 수행하지 않도록 HIR은 다음을 보존한다.

1. **`HirTrait`, `HirImpl` 및 `HirFn` 통합:** 고유 메서드와 트레이트 구현 메서드 모두 `HirFn` 테이블에 저장하고 `impl_id`, `gparams_count`, `is_inline` 메타데이터를 부여한다.
2. **사용 지점의 구체 타입 인자:** `HirExpr`은 `targs_start`, `targs_len`(`h.id_pool` 슬라이스)을 가진다.
   - `CallFn`, `FnRef`: 호출/참조되는 제네릭 함수의 타입 인자 `[T0, ...]`.
   - `CallMethod`: 대상 메서드의 결합 타입 인자 `[impl_targs..., method_targs...]`.
   - `StructLit`, `EnumUnit`, `EnumTuple`, `EnumStruct`: 생성되는 명목 타입의 타입 인자(노드의 `ty`에도 동일하게 인터닝).
3. **단형화 인스턴스 목록 (`HirProgram.mono_instances: [HirMonoInstance]`):**
   - 비제네릭 진입점(일반 함수, 인라인 `test`, 상수 초기식)에서 출발하는 작업 목록(worklist) 순회로 도달 가능한 모든 구체 `(def_kind, def_id, concrete_targs)` 인스턴스를 중복 없이 수집한다.
   - 중첩된 제네릭 호출(예: `mid.wrap<User>` → `base.ident<User>`, `base.twice<User>` → `base.repeat<User>`)은 현재 치환 `subst`를 전파해 재귀적으로 수집한다.
   - **무한 인스턴스화 깊이 제한 (`MAX_MONO_DEPTH = 64`):** `fn f<T>(x: T) { f([x]) }`처럼 타입이 끝없이 커지는 재귀 인스턴스화가 깊이 한계를 넘으면 **`E4001`** ("Monomorphization recursion depth limit (64) exceeded while instantiating '...'")을 보고하고 확장을 중단한다. 진단 메시지에 출력하는 타입 이름은 중첩 깊이 5단계까지만 전개하고 그 이후는 `...`로 축약한다(예: `rec<[[[[[[...]]]]]]>`).

### 4.2 추가 HIR 불변식 (`hir_verify`)

기존 `H-01..H-09`에 더해 다음 불변식을 검증한다.

- **H-01 확장:** 비제네릭 함수·테스트·상수의 모든 타입은 `TY_ERROR`와 `TypeParam`을 모두 포함하지 않는다. 제네릭 템플릿 본문은 `TypeParam`을 가질 수 있으나 `TY_ERROR`는 금지한다.
- **H-10 (단형화 인스턴스 무결성):** 모든 `HirMonoInstance`는 유효한 `def_id`와 선언 `gparams_count`와 일치하는 `targs_len`을 가지며, 모든 타입 인자가 `TY_ERROR`·`TypeParam` 없는 완전한 구체 타입이다.
- **H-11 (제네릭 호출 인자 정합성):** `CallFn`/`CallMethod`/`FnRef`의 `targs_len`이 대상 `HirFn.gparams_count`와 일치하며 `targs` 슬라이스가 범위 내에 있다.

---

## 5. 가변성 (`E2042`)과 스코프 제한 타입 (`E2044`, `E6010`)

### 5.1 가변성 규칙 (`E2042`)

다음 변경 위치(place)는 루트 바인딩이 `let mut`, `mut` 매개변수, 또는 `mut self`일 때만 허용하며 위반 시 `E2042`를 보고한다.

- 대입 및 복합 대입 대상 (`x = ...`, `x += ...`, `s.field = ...`, `t.0 = ...`, `xs[i] = ...`, `m[k] = ...`).
- `mut` 매개변수 자리에 전달하는 인자.
- `mut self` 메서드(`impl` 메서드, 리스트 `push`/`pop`/`insert`/`remove`/`clear`, 맵 `remove`, `Pool` `insert`/`set`/`remove`/`clear`)의 수신자.
- `self`(비-`mut`) 메서드 본문에서 `self` 또는 `self.field`를 변경하거나 `mut self` 메서드를 호출하는 경우.
- `const` 바인딩이나 임시 값(rvalue)에 대한 변경 시도.
- 읽기 전용 내장 핸들 필드(`Id<T>.index`, `Id<T>.generation`)에 대한 변경 시도.

### 5.2 스코프 제한 타입 저장 제한 (`E2044`, `E6010`)

명세 §3 규칙 8에 따라 다음 네 타입은 **평범한 지역 변수와 매개변수로만** 사용할 수 있다.

| 구분 | 타입 | 진단 코드 | 단독 반환 허용 여부 |
| --- | --- | --- | --- |
| 태스크 스코프 제한 | `TaskHandle<T>`, `TaskScope` | `E2044` | 금지 (`E2044`) |
| FFI 스코프 제한 | `ffi.View<T>` | `E6010` | 금지 (`E6010`) |
| FFI 스코프 제한 | `ffi.PinGuard<T>` | `E6010` | **허용** (호출자로 이동) |

다음 규칙을 **임의 중첩 깊이**와 **제네릭 인스턴스화** 전체에 적용한다.

1. **금지되는 컨테이너 저장:** Optional(`T?`), `Result<T, E>`(Ok/Err 양쪽), 튜플, 리스트, 맵, `Pool<T>`, 사용자 구조체 필드, 사용자 열거형 variant 페이로드, 제네릭 구조체/열거형 타입 인자 안에 스코프 제한 타입이 직접 또는 중첩되어 들어가면 진단한다.
2. **예외(허용):**
   - `TaskHandle<T>` 자신의 타입 인자 `T`는 태스크의 결과 타입이지 저장소가 아니므로 `TaskHandle<i64?>`, `TaskHandle<[i64]>` 등은 허용한다.
   - `ffi.Ptr<T>`와 `std.arena.Id<T>`는 일반 값이므로 `ffi.Ptr<u8>?`, `[Id<T>?]` 등은 허용한다.
   - 평범한 지역 변수 복사(`let same = v`)와 매개변수 전달(`fn take(v: ffi.View<u8>)`)은 허용한다.
3. **검사 위치:**
   - 구조체 필드 선언, 열거형 variant 페이로드/필드 선언(직접 포함도 금지).
   - 함수·메서드·람다 매개변수 타입(컨테이너 내부 포함 금지), 반환 타입(컨테이너 내부 포함 금지 및 `TaskHandle`/`TaskScope`/`ffi.View` 단독 반환 금지).
   - 지역 변수 주석(`let mut empty: [ffi.View<u8>] = []`) 및 컨테이너 생성 식(`Some(v)`, `Ok(v)`, `Err(v)`, `(v, 1)`, `[v]`, `{"k": v}`, `Holder { value: v }`, `wrap(v)`).
   - 제네릭 인스턴스화(`Holder<TaskHandle<i64>>`, `keep(task_handle)` 등): 단형화 시 치환된 로컬·생성 식·필드 타입을 재검사해 스코프 제한 타입이 컨테이너에 저장되는 인스턴스마다 보고한다.

---

## 6. 선언 속성 검증 (`E4020`–`E4024`, `W4025`–`W4026`)

명세 §2 Declaration Attributes(RFC-0020)에 따라 닫힌 내장 속성 표로 검증한다.

| 속성 | 허용 인자 | 허용 대상 | 효과 |
| --- | --- | --- | --- |
| `@inline` | 없음 | 본문이 있는 함수·고유 메서드·트레이트 구현 메서드 | `HirFn.is_inline = true` |
| `@deprecated` | `since`(패키지 버전), `replacement`(비어 있지 않은 문자열), `note`(문자열) | 함수, 고유 메서드, 트레이트 메서드 선언, `extern fn`, 구조체, 열거형, 트레이트, `const` | 사용처마다 `W4025` 경고 |
| `@experimental` | `since`(패키지 버전), `note`(문자열) | `@deprecated`와 동일 | 사용처마다 `W4026` 경고 |

- **오류 코드:** 미지정 속성(`E4020`, 대소문자 구분, 속성 이름 위치), 잘못된 인자(`E4021`: 빈 `()`, 알 수 없는 키, 비문자열·보간 문자열, 빈 `replacement`, 잘못된 `since` 버전), 허용되지 않는 대상(`E4022`: 속성 전체 위치, 트레이트 구현 메서드의 `@deprecated`/`@experimental` 포함), 동일 선언의 중복 속성(`E4023`), 동일 속성의 중복 인자 키(`E4024`).
- **경고 코드:** `@deprecated` 선언 사용(`W4025`), `@experimental` 선언 사용(`W4026`). 선언 자체는 경고하지 않으며, 호출·함수 값·메서드(트레이트 메서드는 구현이나 바운드를 통해 호출해도 트레이트 메서드의 상태를 따름)·타입 참조·구조체 리터럴·열거형 경로·트레이트 바운드·`impl ... for`·`const` 읽기를 추적한다. 같은 사용 경로 안에서 중첩되는 동일 종류 경고는 하나로 병합한다.

---

## 7. 구문 오류 시 의미 검사 중단 및 기준 구현과의 수용된 차이

### 7.1 구문 오류 후 연쇄 의미 진단 금지

적재된 모듈(진입 모듈 및 가져온 모든 의존 모듈) 중 어느 하나라도 어휘·구문 오류(`E10xx`)를 포함하면, 검사기는 모든 모듈의 구문 진단만 정렬해 보고하고 의미 분석·HIR 검증을 실행하지 않는다. 이는 매개변수 목록이나 선언이 불완전하게 파싱된 결과로 발생하는 거짓 `E4003`/`E2042`/`E4001` 연쇄 진단을 방지하며 기준 구현(`avocet` 40cfdff)의 동작과 일치한다(`tests/check/syntax_no_cascade.avo`, `tests/check/modules/syntax_err_main.avo`, `tests/ui/fail_syntax` 32/32 일치).

### 7.2 기준 구현(`avocet` 40cfdff)과의 수용된 차이

다음 네 항목은 언어 명세와 진단 코드 정의에 충실하게 동작하는 Avo의 설계 결정이며, 기준 구현과의 의도적 차이로 수용한다. 모든 항목은 `tests/check/generics_spec_stricter.avo`와 `tests/check/expected-differences.json`에 회귀 테스트로 고정되어 있다.

| 항목 | Avo 동작 | 기준 구현(`40cfdff`) 동작 | 명세 근거 |
| --- | --- | --- | --- |
| **사용자 타입의 연관 함수 호출 (`Cnt.new()`)** | `impl Cnt { fn new() -> Cnt }`를 정상 연관 함수로 해석하고 호출 결과를 `Cnt`로 검사한다. 이후 `c.inc()`(`E2042`), `d.inc(3)`(`E4003`), `Cnt.new().inc()`(`E2042`), `Cnt.inc(d)`(`E4008`)를 정확히 진단한다. | `Cnt`를 미정의 심볼 `E4002`로 거부하여 연관 함수 호출 자체를 실패시킨다. | [docs/spec.md](../spec.md) §1 규칙 2 ("Use `.` for modules, enum variants, and associated functions") |
| **`impl<T: Named> W<T>` 메서드의 바운드 해석 및 호출 검증** | `impl<T: Named> W<T>` 본문 안에서 `self.x.name()`을 바운드 `Named`로 정상 해석하고, 비만족 인스턴스화 `W { x: 5 }.show()`에 `E4014` + `E4008`을 진단한다. | `impl<T: Named> W<T>` 본문의 `self.x.name()`을 `E4008`("Unknown method 'name' on type 'T'")으로 오진단한다. | [docs/spec.md](../spec.md) §2 제네릭 바운드 규칙 및 `diagnostics.md` `E4014` |
| **타입 주석의 타입 인자 개수 불일치 (`let w: P = p`, `let z: P<i64, i64> = p`)** | 타입 주석 위치에서 타입 인자 수 불일치를 `E4003`("Type 'P' expects 1 type argument(s), found ...")으로 직접 진단한다. | 잘못된 타입 주석을 미해석 상태로 남겨 초기식 위치에 `E4001`(타입 불일치)을 보고한다. | `diagnostics.md` `E4003` (인자 수 불일치) |
| **호출되지 않은 함수 시그니처의 미정의 타입 (`fn f(x: MissingType) -> MissingType`)** | 함수 호출 여부와 무관하게 선언 시그니처의 모든 매개변수·반환 타입을 검사해 각 위치에 `E4002`를 진단한다. | 호출되지 않은 함수 시그니처의 미정의 타입을 검사하지 않고 조용히 통과시킨다. | [docs/spec.md](../spec.md) §1 규칙 4 (명시적 경계 타입 검사) 및 `diagnostics.md` `E4002` |
