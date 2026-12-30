# SC-01 복합 타입 규칙과 L4 HIR 계약

- **상태**: 채택 (Week 06 구현 계약; 제네릭 단형화·트레이트·FFI·비동기 전체는 후속 주차에서 확장)
- **작성일**: 2026-12-29
- **관련 문서**: [RFC-0001](../rfcs/0001-compiler-architecture.md), [타입 모델](type-model.md), [타입 호환성과 변환](type-compatibility.md), [언어 명세](../spec.md), [Week 06 계획](../weekplan/weekplan-06.md)
- **구현 모듈**: `src/sema/types.avo`, `src/sema/hir.avo`, `src/syntax/loader.avo`, `src/sema/check_env.avo`, `src/sema/check_props.avo`, `src/sema/check_std.avo`, `src/sema/check_pat.avo`, `src/sema/check_const.avo`, `src/sema/check_resolve.avo`, `src/sema/check_expr.avo`, `src/sema/check.avo`

## 1. 목적과 범위

이 문서는 Week 04–05의 원시 타입·스칼라 검사 계약 위에 **복합 타입(튜플, 리스트, 맵, Optional, Result, 함수 타입, 구조체, 열거형)의 동일성·호환성·추론 규칙**과 **L3 의미 분석에서 L4 HIR로의 경계 계약 및 불변식**을 정의한다.

이번 단계의 목표는 다음과 같다.

1. 비제네릭·비트레이트 Avocet 언어 전체(자기 빌드 부분집합 포함)와 다중 파일 모듈 적재를 `check*`에서 검사한다.
2. 검사 결과를 평탄한 배열 기반의 **타입 확정 HIR(`HirProgram`)** 로 산출해, 후속 L5 MIR lowering이 이름 해석·오버로드 판별·암묵적 `Some` 주입·구조체 기본값 보충을 다시 수행하지 않게 한다.
3. HIR 경계 검증기(`hir_verify`)와 결정적 텍스트 덤프(`avo hir <file>`)를 두어 레이어 불변식을 기계적으로 검증한다.
4. 아직 구현하지 않은 기능(태스크, Python FFI 등)은 조용히 통과시키지 않고 `E4017`로 거부한다.

---

## 2. 복합 타입의 동일성과 호환성

모든 타입은 `TypeTable`([타입 모델](type-model.md))에 구조적으로 인터닝되며, 같은 `TypeTable` 안에서 **`TypeId` 동등성(`a == b`)이 곧 타입 동일성**이다.

### 2.1 타입별 동일성·호환성·제약 표

| 타입 | 구문 | 동일성 (`==`) | 호환성 (`type_is_compatible(exp, act)`) | 주요 제약 |
| --- | --- | --- | --- | --- |
| **Tuple** | `()`, `(T,)`, `(T0, T1, ...)` | `()`는 `TY_UNIT`으로 정규화. 비어 있지 않은 튜플은 원소 길이와 각 원소 `TypeId` 시퀀스 일치 | 길이 일치 및 각 위치 `compatible(e_i, a_i)` | `(T)`는 괄호 식/타입이며 1원소 튜플은 `(T,)`로 구분한다. |
| **List** | `[T]` | 원소 `TypeId` 일치 | `e`가 `Option`이고 `a`가 비-`Option`(단 `Error`/`Never` 제외)이면 거부; 그 외 `compatible(e, a)` | `[T]`는 `[T?]`로 암묵 변환 불가(`E4001`). 리터럴 `[1, 2]`가 `[i64?]` 문맥이면 원소별 `CoerceSome` 주입. |
| **Map** | `{K: V}` | `(key_id, val_id)` 쌍 일치 | `compatible(ek, ak) && compatible(ev, av)` (단, 비-`Option` 값을 `Option` 값 맵으로의 컨테이너 공변성은 거부) | 맵 키는 `i64`, `bool`, `str`만 허용(`E4001`, 명세 §3). |
| **Optional** | `T?` / `Option<T>` | 두 표기는 동일한 `TypeTag.Option(inner)`로 인터닝 | `Option(e)`는 `Option(a)`(`compatible(e, a)`) 및 비-`Option` `a`(`compatible(e, a)`) 모두 수용 | 비-`Option` 수용 시 HIR에 명시적 `CoerceSome` 노드 삽입. 역방향 `T? -> T` 금지(`E4001`). `==`/`!=`는 `Some` 주입 미적용. |
| **Result** | `Result<T, E>` | `(ok_id, err_id)` 쌍 일치 | `compatible(eo, ao) && compatible(ee, ae)` | `T -> Result<T, E>` 암묵 래핑 없음(`Ok(...)` 필수). |
| **Fn** | `fn(P0, ...) -> R` | 반환 생략 시 `TY_UNIT` 정규화. 매개변수 시퀀스와 반환 `TypeId` 일치 | 매개변수 수 일치, 각 매개변수 및 반환 호환 | 동등성 비교(`==`/`!=`)와 출력(`print`/보간) 불가(`E4001`). `(fn(...) -> R)?`는 `Option(Fn)`. |
| **Struct** | `Name` / `mod.Name` | 명목(nominal): `(TypeTag.Struct, canonical_name, type_args)` 일치 | 같은 `Struct` 태그·정규화 이름·인자 수 및 각 인자 호환 | 필드 구조가 같아도 다른 이름·다른 모듈의 구조체는 별개 타입. 모든 필드가 비교 가능할 때만 `==`/`!=` 허용. |
| **Enum** | `Name` / `mod.Name` | 명목(nominal): `(TypeTag.Enum, canonical_name, type_args)` 일치 | 같은 `Enum` 태그·정규화 이름·인자 수 및 각 인자 호환 | `Struct`와 서로 다른 태그 사용. 모든 variant 페이로드가 비교 가능할 때만 `==`/`!=` 허용. |

### 2.2 모듈 간 명목 타입 정규화 이름

- 진입 모듈(모듈 인덱스 0)의 구조체·열거형은 로컬 이름(예: `User`, `TokenKind`)으로 인터닝한다.
- 임포트된 모듈 `m`(예: `geometry.temp`, `ast`)의 구조체·열거형은 정규화 경로 `<module_path>.<Name>`(예: `geometry.temp.Temperature`, `ast.TypeKind`)으로 인터닝한다.
- 따라서 서로 다른 두 모듈이 같은 이름의 `struct Item`을 선언해도 `TypeTable`에서 결코 충돌하지 않으며, 같은 모듈을 다른 별칭(`use a as x`, `use a as y`)으로 임포트해도 동일한 `TypeId`를 공유한다.

### 2.3 분기 합류 (`type_unify`)와 지연 추론 (Delayed Inference)

#### 분기 합류
`if`/`else`, `match` 팔, 리스트/맵 리터럴 원소는 `type_unify(t, a, b)`로 타입을 합류한다.

- `TY_NEVER`는 반대쪽 타입으로 흡수된다.
- `TY_ERROR`는 부분 미확정 위치(예: `none`의 `Option(<error>)`, `[]`의 `List(<error>)`, `{:}`의 `Map(<error>, <error>)`, `Ok(v)`의 `Result<T, <error>>`, `Err(e)`의 `Result<<error>, E>`)를 구체 타입으로 정제(refine)하는 와일드카드 역할을 겸한다.
- `T`와 `T?`의 합류 결과는 `T?`이며, `T` 쪽 표현식에는 `CoerceSome`이 삽입된다.
- `Ok(1)`(`Result<i64, <error>>`)과 `Err("e")`(`Result<<error>, str>`)의 합류 결과는 `Result<i64, str>`다.

#### 지연 추론
타입 주석 없는 `let x = init`에서 `init`이 `none`, `[]`, `{:}`, `Ok(v)`, `Err(e)`처럼 부분 미확정 타입(`type_contains_error(t, ty)`이면서 `ty != TY_ERROR`)을 가지면 다음 규칙을 따른다.

1. 심볼 `x`를 **열린(open) 바인딩**으로 등록하고 초기화 HIR 노드와 이후 참조 HIR 노드 목록을 추적한다.
2. `let y = x`처럼 열린 바인딩을 복사하면 `y`도 `x`와 연결한다.
3. 이후 대입, `return`, 꼬리 식, 타입이 명시된 `let`, 함수·메서드 인자(`xs.push(v)`, `m[k] = v`, `m.get(k)` 포함), 구조체 필드, 튜플·리스트·맵 원소, 열거형 페이로드, `if`/`match` 분기 합류에서 기대 타입 `E`가 주어지면 `x`의 타입을 `E`로 정제한다.
   - 단, `E`가 `T?`이고 `x`가 `Option`이 아닌 경우(예: `let xs = []`를 `[i64]?` 자리에 사용) `T`로 정제하고 해당 사용 위치에 `CoerceSome`을 삽입한다(명세 §2 규칙).
4. 타입이 정제되면 초기화 HIR 노드(`NoneLit`, `ListLit`, `MapLit`, `Ok`, `Err`)와 기록된 모든 참조 HIR 노드 및 연결된 복사 바인딩의 `TypeId`를 함께 갱신한다.
5. 함수·블록 검사 종료 시점에도 앞선 오류 없이 여전히 `<error>`가 남아 있는 열린 바인딩은 `E4001`(타입 추론 실패, 타입 주석 필요)로 보고한다.

---

## 3. 모듈 적재와 가시성 규칙

- **진입 상대 해석:** 단일 파일 `dir/main.avo`에서 `use a.b`는 `dir/a/b.avo`로 해석한다. 임포트된 모듈 안의 `use`도 동일하게 진입 파일의 디렉터리 `dir` 기준이다(명세 §2).
- **내장 표준 모듈:** `std.fs`, `std.path`, `std.env`, `std.io`, `std.process`, `std.time`, `std.url`, `std.mime` 등은 내장 모듈로 해석하며 `use std.fs` → 별칭 `fs`, `use std.fs as f` → 별칭 `f`를 제공한다. `std.fs.read_text(...)` 같은 직접 경로 호출도 허용한다.
- **미해결 모듈 (`E4002`):** 내장 모듈도 아니고 진입 디렉터리 아래 대응 `.avo` 파일도 없으면 `use` 경로 위치에 `E4002`를 보고한다.
- **비공개 접근 (`E4011`):** 다른 모듈의 함수·상수·구조체·열거형·구조체 필드가 `pub`이 아닌데 접근하면 해당 식별자 위치에 `E4011`을 보고한다.
- **공개 시그니처의 비공개 타입 노출 (`E4028`):** `pub fn`의 매개변수·반환 타입(중첩 복합 타입 내부 포함)이 같은 모듈의 비공개 `struct` 또는 `enum`을 참조하면 해당 타입 이름 위치에 `E4028`을 보고한다.

---

## 4. L4 HIR 표현과 탈설탕화 계약 (`src/sema/hir.avo`)

### 4.1 평탄한 배열 구조

[RFC-0001](../rfcs/0001-compiler-architecture.md)에 따라 HIR은 재귀 힙 객체 없이 단일 `HirProgram` 안의 평탄한 배열과 `i64` 인덱스로 표현한다.

```text
HirProgram
├── types: TypeTable            // SC-01 단일 타입 표
├── modules: [HirModule]        // 0번이 진입 모듈, 이후 의존 모듈
├── symbols: [HirSymbol]        // 전역·지역 심볼 메타데이터
├── structs / struct_fields     // 정규화된 구조체 정의와 필드 기본값
├── enums / enum_variants / variant_payload_tys / variant_fields
├── consts: [HirConst]          // 상수 선언과 검사된 초기식
├── fns / fn_params / locals    // 함수 선언, 매개변수, 지역 변수 슬롯
├── tests: [HirTest]            // 인라인 test 본문
├── blocks / stmts / exprs      // 제어 흐름과 타입 확정 식
├── pats / field_pats / match_arms
├── string_parts / map_entries / struct_inits
└── id_pool: [i64]              // 가변 길이 자식 ID 슬라이스 풀
```

모든 `HirExpr`은 `(kind, ty, sym_id, span)`을 필수로 가지며, 모든 `HirStmt`, `HirPat`, `HirBlock`도 소스 위치(`span`, 파일 ID 포함)를 보존한다. `HirConst.owner_fn`은 함수 안의 상수가 속한 함수 ID이며 최상위 또는 테스트 상수는 `-1`이다. 이 정보로 제네릭 함수의 각 구체 인스턴스에 해당하는 상수 초기화 본체를 만든다.

### 4.2 HIR 경계의 명시적 변환과 정규화 (Desugaring)

AST와 달리 HIR은 다음 의미를 모두 명시적 노드로 고정한다.

1. **`CoerceSome` 명시화:** `T -> T?` 암묵적 주입이 일어나는 모든 지점에 `HirExprKind.CoerceSome` 노드를 삽입한다.
2. **명시적 수치 변환 분리 (`Cast`):** `i64(x)`, `f32(n)` 등은 일반 함수 호출이 아닌 `HirExprKind.Cast`로 구분한다.
3. **호출 대상 정규화:**
   - `CallFn`: 정적으로 해석된 사용자 함수 호출(`sym_id`, `fn_idx`). 일반 함수의 이름 붙인 인자는 기준 구현처럼 `E4003`으로 거부한다. HIR 인자 배열은 매개변수 순서이며, 외부에서 만든 이름 붙인 호출 HIR은 lowering에서 `E4017`로 거부한다.
   - `CallStd`: 내장 표준 라이브러리 함수 호출(`module.fn`)
   - `CallMethod`: 내장 메서드 호출(`str`, `[T]`, `{K: V}`, 수치, `Option`, `Result`, `Duration`/`Instant`)
   - `CallIndirect`: `fn(...)` 값(함수 참조·변수·필드·람다)을 통한 간접 호출
   - `CallPrint`: `print` / `println` 내장 출력 호출
4. **접근 정규화:**
   - `Field`: 구조체 필드 접근(필드 이름뿐 아니라 정규 `field_index` 확정)
   - `TupleIndex`: 튜플 원소 접근 `t.0` (`extra_id = index`)
   - `Len`: `str`/`[T]`/`{K: V}`의 `.len` 속성 및 `.len()` 호출을 단일 `HirExprKind.Len`으로 통일
   - `Index`: 리스트 인덱싱(`flag = false`)과 맵 조회(`flag = true`) 구분
5. **구조체 리터럴 기본값 구체화:** 생략된 기본값 필드는 선언 기본식을 검사해 `HirStructInitField`로 명시 추가한다. 명시 인자 뒤에 생략된 기본값을 두어 명세 §2·§5의 평가 순서를 보존하면서 각 항목에 정규 `field_index`를 기록한다.
6. **열거형 생성 구분:** `EnumUnit`, `EnumTuple`, `EnumStruct`, 그리고 내장 `Some`, `Ok`, `Err`, `NoneLit`을 별도 노드로 구분한다.
7. **`for` 반복 소스 구분 (`HirForKind`):** `ForRange`(시작·끝·선택적 단계, 구체 정수 원소 타입), `ForList`(원소 타입 `T`), `ForMap`(항목 타입 `(K, V)`)으로 확정한다.
8. **`?` / `??` 대상 구분:** `Try`와 `Coalesce`에 `flag = is_result`를 기록해 `Option` 경로와 `Result` 경로를 명시한다. `o.unwrap_or(d)` / `r.unwrap_or(d)`는 `Coalesce`로 정규화한다.
9. **패턴 정규화 (`HirPatKind`):** `Wildcard`, `Binding(local_id)`, `IntLit`, `FloatLit`, `StringLit`, `BoolLit`, `NoneLit`, `Some`, `Ok`, `Err`, `Tuple`, `EnumUnit`, `EnumTuple`, `EnumStruct`로 해석 완료하며, 모든 패턴 노드에 확정 `TypeId`를 기록한다.

---

## 5. HIR 불변식과 검증기 (`hir_verify`)

오류가 없는 프로그램에 대해 `hir_verify(prog: HirProgram) -> [str]`는 다음 불변식을 전수 검사하며, 위반 시 빈 리스트가 아닌 오류 목록을 반환한다.

| ID | 불변식 | 검증 내용 |
| --- | --- | --- |
| **H-01** | **타입 확정성** | 모든 `HirExpr`, `HirPat`, `HirLocal`, `HirParam`, `HirConst`, `HirStructField`의 `ty`가 `0 <= ty < types.entries.len`, `ty != TY_ERROR`, `not type_contains_error(types, ty)`를 만족한다. |
| **H-02** | **인덱스 무결성** | 모든 `block`, `stmt`, `expr`, `pat`, `local`, `fn`, `struct`, `enum`, `id_pool` 참조와 슬라이스 구간 `[start, start + len)`이 배열 범위 안에 있다. |
| **H-03** | **`CoerceSome` 정합성** | `CoerceSome`의 타입은 `Option(inner)`이고, 피연산자 타입은 `inner` 또는 `TY_NEVER`다. |
| **H-04** | **`Cast` 정합성** | `Cast`의 결과 타입과 피연산자 타입은 모두 수치 타입(또는 피연산자가 `TY_NEVER`)이다. |
| **H-05** | **지역 변수 참조 정합성** | `HirExprKind.Local`의 `sym_id`(로컬 ID)가 유효하며 식의 `ty`가 해당 `HirLocal.ty`와 일치한다. |
| **H-06** | **호출 정합성** | `CallFn`은 유효한 `HirFn`을 가리키며 인자 개수가 `params_len`과 일치한다. |
| **H-07** | **구조체·열거형 정합성** | `StructLit`은 유효한 `HirStruct`를 가리키며 모든 필드가 정확히 한 번씩 초기화된다. `Field`는 유효한 `field_index`를 가진다. `EnumUnit`/`EnumTuple`/`EnumStruct`는 유효한 variant와 일치하는 페이로드 형태·인자 수를 가진다. |
| **H-08** | **제어 흐름 조건 타입** | `If`, `While`, `Assert` 조건과 `Match` 가드의 타입은 `TY_BOOL` 또는 `TY_NEVER`다. |
| **H-09** | **배정 대상(Place) 정합성** | `HirStmtKind.Assign`의 대상 식은 `Local`, `Field`, `TupleIndex`, `Index` 중 하나다. |

---

## 6. CLI 및 검증 경로

- `avo check <file>`: 진입 파일과 로컬 의존 모듈을 적재·검사하고 오류·경고를 소스 위치 순으로 출력한다. 오류가 없으면 HIR을 생성하고 검증기(`hir_verify`)까지 통과한 뒤 종료 코드 `0`을 반환한다.
- `avo hir <file>`: `check` + `hir_verify`를 실행하고 결정적 텍스트 형식의 타입 확정 HIR을 표준 출력에 덤프한다.
- 핵심 수용 테스트: `avo check src/main.avo`가 Avo 자기 자신의 전체 소스 그래프를 진단 0건으로 통과한다.

## 검사기 모듈의 책임

모듈은 줄 수가 아니라 책임으로 나눈다. 3,000줄을 넘으면 구조를 검토하되, 독립된 책임이 없거나 한 규칙이 여러 파일로 흩어지면 나누지 않는다.

| 모듈 | 책임 |
| --- | --- |
| `check` | 모듈·선언 수집과 함수 본문 검사의 진입 |
| `check_contract` | `requires`·`ensures`·`old`·`invariant`의 검사와 HIR 변환 |
| `check_env` | 검사기 상태, 심볼과 타입 표기 해석, 호환성 보고 |
| `check_resolve` | 식별자와 경로가 가리키는 대상, 값으로 쓰인 함수·상수·variant의 HIR |
| `check_gen` | 제네릭 추론, 바운드, 트레잇·메서드 조회 |
| `check_expr` | 식·문장·블록의 검사와 HIR 생성 |
| `check_const` | 상수식의 허용 범위와 정수 상수 평가 |
| `check_safety` | scope-bound 저장, place의 가변성, 단형화 인스턴스 수집 |
| `check_pat`, `check_std`, `check_attr` | 패턴과 완전성, 내장 메서드·표준 라이브러리, 선언 속성 |

`check_expr`은 4,108줄(Week 16에 다시 검토)이지만 더 나누지 않는다. 여러 함수가 `check_expr` 함수를 통해 서로 재귀 호출하고, 호출·리터럴·연산자 검사는 하위 식 검사와 타입 규칙이 번갈아 나온다. 람다·캡처 검사도 본문을 `check_expr`로 검사하고 호출 검사가 다시 람다를 검사하므로 마찬가지다. 이를 떼면 언어가 허용하지 않는 순환 `use`가 생기거나 규칙 하나를 두 파일에서 읽어야 한다. 대신 호출 검사는 같은 모듈 안에서 대상 종류별 함수로 나누었다.

값의 발산 여부는 HIR만 보는 질의이므로 `hir`에 둔다.

## 선언에 의존하는 타입 성질과 색인

- `check_props`는 값 동등성과 JSON 지원 여부를 판정한다. 타입 그래프를 깊이 우선으로 한 번만 걷고 결과를 `TypeId`별로 기억한다. 자기 자신의 `T?` 필드를 제외한 순환 타입은 명세대로 비교할 수 없다(`E4001`). 이전 구현은 순환을 비교 가능하다고 잘못 판정했다.
- 스코프 제한 타입의 저장 검사는 타입 인자까지만 살핀다. `struct`와 `enum`의 필드는 선언에서 검사하므로 사용하는 곳에서 다시 펼치지 않는다.
- `impl` 메서드, trait 구현, 연관 함수는 `ImplIndex`로 찾는다. 키는 대상 타입의 머리(`type_head_key`)와 이름이며, 버킷 안에서는 선언 순서를 지킨다. 필드와 variant는 처음 쓸 때 만든 이름 표로 찾는다.
- 모듈 전역 이름은 `mod_globals`에만 있고 `scopes[0]`은 비어 있다.
- `match` 완전성 검사는 행을 생성자별로 한 번에 묶는다. 중첩 패턴의 최악의 경우는 알고리즘의 성질상 여전히 지수적이다.
- 인자가 끝없이 커지는 재귀 제네릭 타입은 비교할 수 없는 타입으로 처리한다. 이런 타입 자체를 거부하는 진단은 아직 없다.
