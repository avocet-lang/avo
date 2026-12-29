# SC-03 소유권 모델 설계: 분류, 값 이전과 제어 흐름 합류 상태

- **상태**: 채택 (L6 소유권 분류·이동 표시·상태 검증 계약; [빌림과 생명주기](borrow-and-lifetime.md)·[별칭과 공유](aliasing-and-sharing.md)로 확장 완료, `Dup`/`Drop`/`MakeUnique` 삽입은 Week 14 예정)
- **작성일**: 2026-12-29
- **관련 문서**: [RFC-0001](../rfcs/0001-compiler-architecture.md), [언어 명세 §3·§5](../spec.md), [타입 모델](type-model.md), [값 의미론 설계](value-semantics.md), [MIR 설계](mir.md), [Week 11 계획](../weekplan/weekplan-11.md)
- **구현 모듈**: `src/types.avo`, `src/mir.avo`, `src/own.avo`, `src/own_test.avo`, `src/interp.avo`, `src/main.avo`

---

## 1. 목적과 범위

이 문서는 Semantic Core **SC-03(Ownership)** 의 1단계인 **소유권 분류, MIR 내부 값 이전(Move)·복사(Copy)·빌림(Borrow) 표시, 제어 흐름 합류 지점의 상태 격자(State Lattice), 그리고 언어 표면 의미론과 MIR 내부 이동 불변식의 경계**를 고정한다.

Week 11 범위에서 구현하고 검증하는 항목은 다음과 같다.

1. `src/types.avo`의 저장 분류(`StorageClass`)와 스코프 제한 판정(`type_scope_bound_kind`)에서 도출되는 타입·지역 소유권 분류.
2. MIR CFG 위의 희소 생존(liveness)·마지막 사용(last-use) 분석과 피연산자의 `Copy` / `Move` / `Borrow` 표시(`src/own.avo`).
3. 4비트 부분집합 상태 격자 기반의 정방향·역방향 소유권 불변식 검사기(이동 후 사용, 이중 이동, 이중 해제, 합류 상태 불일치, 빌린 매개변수 이동/해제, `mut` 매개변수 반환 미초기화 등).
4. 표시 전후 MIR의 독립 인터프리터 실행 결과 보존 검증(`avo interp` 대 `avo interp --own`, `src/own_test.avo`).

### 제어 흐름 lowering 범위 결정 (기존 코드·설계와의 정합성)

Week 11 작업 지시서의 초기 문안은 실제 CFG를 확보하기 위해 필요 시 `if`/`while`/`for`/`match`/`break`류 제어 흐름과 단락 연산을 낮추도록 언급한다. 현재 저장소(`src/lower.avo`, `src/token.avo`)와 대조한 결과와 결정은 다음과 같다.

- `if`/`else`/`else if`, `while`, 범위 `for`, 리스트 `for`, `return`, `and`/`or` 단락 연산, `??`/`unwrap_or` 지연 병합은 Week 08–10에서 이미 다중 기본 블록 CFG(`Goto`, `Branch`, `Trap`, `Return`, `Unreachable`)로 lowering되어 있다.
- Avocet 언어 명세([spec.md](../spec.md), `src/token.avo`)에는 `break`와 `continue` 문이 존재하지 않는다.
- `match` 식과 중첩 패턴 분해는 현재 `src/lower.avo`에서 의도적으로 `E4017`로 거부하며 `tests/mir/unsupported_match.avo`와 `tests/mir/expected-errors.json`이 이 계약을 검증하고 있다. 전체 패턴 결정 트리 컴파일은 Phase 5(X-02/R-01) 범위이므로 Week 11에서는 `match`의 `E4017` 계약을 유지한다.
- 대신 `src/own.avo`는 `TerminatorKind.Switch`와 `RvalueKind.Discriminant`를 포함한 **모든 MIR 종결자**를 완전 지원하여, 손으로 작성한 `Switch` MIR 테스트로 검증하고 향후 `match` lowering 연결 시 추가 수정 없이 동작하도록 설계한다.

---

## 2. 언어 표면 의미론 대 MIR 내부 이동

Avocet은 **가변 값 의미론(Mutable Value Semantics, MVS)** 과 컴파일러가 관리하는 **Perceus 참조 계수 + COW/FBIP** 를 따른다([명세 §3](../spec.md#3-memory-model--aliasing-rules-mvs--perceus), [값 의미론 설계](value-semantics.md)). 이는 Rust식 표면 이동(affine move) 의미론과 근본적으로 다르다.

### 2.1 언어 표면에서 대입은 공유하며 원본을 무효화하지 않는다

Avocet 표면 문법에서는 일반 값(`str`, `[T]`, `{K: V}`, 튜플, `struct`, `enum`, `T?`, `Result<T, E>`, 함수 값)의 대입, 인자 전달, 컨테이너 저장이 항상 **논리적 사본(내부적으로는 참조 계수 공유 + COW)** 을 만든다.

```avocet
let a = [1, 2, 3]
let b = a          // 힙 객체를 공유한다. `a`는 절대 무효화되지 않는다.
println(a.len)     // 정상: 3
println(b.len)     // 정상: 3
```

따라서 Avocet 표면 언어에는 일반 값에 대한 "이동 후 사용(use-after-move)" 컴파일 오류가 **존재하지 않는다**. 컴파일러가 언어에 없는 가상의 이동 오류를 만들어 사용자 코드를 거부해서는 안 된다.

### 2.2 MIR 내부 `Move`의 역할

MIR 계층의 `OperandKind.Move`는 언어 표면 규칙을 바꾸는 기능이 아니라, **관찰 가능한 동작을 완전히 보존하는 컴파일러 내부 소유권 이전 표현**이다.

- 어떤 `OwnedHeap` 지역 변수 `x`가 소유권을 소비하는 지점(`let y = x`, `return x`, `[x]`, `S { f: x }`, `xs.push(x)` 등)에서 마지막으로 사용되고 그 이후 모든 실행 경로에서 죽어(dead) 있다면, `Copy(x)`를 `Move(x)`로 바꿀 수 있다.
- `Move(x)`는 `x`의 참조 계수 소유권을 목적지로 직접 이전하여, Week 14 이후의 `Dup`(참조 계수 증가) + `Drop`(참조 계수 감소) 쌍을 제거하고 참조 계수를 `1`로 유지해 제자리 갱신(FBIP)을 가능하게 한다.
- `Move(x)`로 전환된 뒤 `x`는 MIR 내부 상태에서 `Moved`가 되며, 다시 전체 대입(`x = new_val`)으로 재초기화되기 전에는 어떤 MIR 연산도 `x`를 읽거나 다시 이동·해제할 수 없다.

### 2.3 사용자 가시적 오류 대 컴파일러 내부 불변식 위반

| 범주 | 항목 | 성격 | 진단 코드 / 처리 |
| --- | --- | --- | --- |
| 불변 위치 변경 | `let` 바인딩·불변 매개변수·상수·임시값·`Id<T>` 읽기 전용 필드 변경 | **사용자 가시적 오류** | `E2042` (`src/check_safety.avo` 구현 완료) |
| 배타적 가변 별칭 위반 | 단일 호출에서 겹치는 경로를 두 `mut` 매개변수에 전달 (`f(p, p.x)`, `swap(xs[i], xs[j])`) | **사용자 가시적 오류** | `E2041` (`src/check_safety.avo`·`src/own_alias.avo` 구현 완료; [별칭과 공유](aliasing-and-sharing.md)) |
| 빌림 탈출 | 빌린 참조가 호출·뷰 수명 밖으로 나감 | **사용자 가시적 오류** | `E2043` (Phase 6·8 예정) |
| 스코프 제한 타입 위반 | `TaskHandle`/`TaskScope`(`E2044`), `ffi.View`/`ffi.PinGuard`(`E6010`)의 컨테이너 저장·스코프 탈출. 예외적으로 `ffi.PinGuard<T>` 단독 반환은 호출자로 소유권 이전(명세 §3 규칙 8) | **사용자 가시적 오류** | `E2044` / `E6010` (저장 제한 구현 완료; FFI 뷰/태스크 런타임 수명은 Phase 6·8 예정) |
| 일반 값의 이동 후 사용 | MIR `Move` 이후 동일 지역을 `Copy`/`Borrow`/투영 쓰기/`mut` 인자/`Dup`/`MakeUnique`로 접근 | **컴파일러 내부 불변식 위반(ICE)** | `own.OwnErrorKind.UseAfterMove` |
| 이중 이동·이중 해제 | 이미 `Moved` 상태인 지역을 다시 `Move`하거나 `Drop` | **컴파일러 내부 불변식 위반(ICE)** | `own.OwnErrorKind.DoubleMove`, `DoubleDrop` |
| 합류 상태 불일치 | 도달 가능한 CFG 합류 지점에 한 경로는 `Owned`/`Borrowed`, 다른 경로는 `Moved`로 진입 | **컴파일러 내부 불변식 위반(ICE)** | `own.OwnErrorKind.InconsistentJoin` |
| 빌린 매개변수 이동·해제·대입 | `BorrowedParam`에 대한 `Move`, `Drop`, 대입 | **컴파일러 내부 불변식 위반(ICE)** | `MoveOfBorrowedParam`, `DropOfBorrowedParam`, `AssignToBorrowedParam` |
| `mut` 매개변수 반환 미초기화 | `Return` 종결자 시점에 `MutPlace` 매개변수가 `Owned` 상태가 아님(호출자 writeback 불가) | **컴파일러 내부 불변식 위반(ICE)** | `own.OwnErrorKind.UninitMutParamAtReturn` |
| 미초기화 사용 / 투영 이동·해제 | 초기화 전 지역 읽기, 투영 경로(`x.f`, `xs[i]`)의 `Move`/`Drop` | **컴파일러 내부 불변식 위반(ICE)** | `UseOfUninitialized`, `MoveOfProjectedPlace`, `DropOfProjectedPlace` |
| 호출 중 빌린 지역 이동 | 공유 빌림 인자 또는 간접 호출 대상의 루트를 같은 호출에서 `Move` | **컴파일러 내부 불변식 위반(ICE)** | `MoveWhileBorrowed` |

> [!IMPORTANT]
> 정상적으로 타입 검사와 MIR lowering을 통과한 모든 Avocet 프로그램은 `own.mark_program` 이후 `own.check_program`과 `verify.verify`를 **오류 0건**으로 통과해야 한다. `own.check_program`의 오류는 사용자 코드 오류가 아니라 MIR 생성 또는 소유권 변환 단계의 결함을 잡는 내부 검증기다.

---

## 3. 소유권 분류 (Ownership Classes)

분류는 `src/types.avo`의 단일 진실 원천(`type_storage_class`, `type_scope_bound_kind`)과 `src/mir.avo`의 `MirLocal`(`origin`, `is_mut`)에서 결정한다.

### 3.1 타입 수준 소유권 분류 (`TypeOwnClass`)

| 분류 | `types.avo` 조건 | 해당 타입 | 의미 |
| --- | --- | --- | --- |
| `ScalarCopy` | `StorageClass.Scalar` | `i8..i64`, `u8..u64`, `f32`, `f64`, `bool`, `()`, `Never`, `Error` | 비트 단위 값 복사. 힙 할당·RC·`Dup`/`Drop`/`MakeUnique` 없음. 항상 `Copy` |
| `OwnedHeap` | `StorageClass.Heap` 이고 `scope_bound_kind == 0` | `str`, `[T]`, `{K: V}`, 비어 있지 않은 튜플, `T?`, `Result<T, E>`, `Fn`, 일반 `struct`, `enum` | 참조 계수 공유 힙 객체(COW 대상). `Copy`/`Move`/`Borrow` 구분과 `Dup`/`Drop` 추적 대상 |
| `ScopeBound` | `StorageClass.Heap` 이고 `scope_bound_kind != 0` | `TaskHandle<T>`, `TaskScope`, `ffi.View<T>`, `ffi.PinGuard<T>` | 컨테이너 저장 금지(T-04). `ffi.PinGuard<T>` 단독 반환 등 선형 자원 이전 규칙의 기반 |
| `Unresolved` | `StorageClass.Unresolved` | 단형화 전 `TypeParam` | MIR에 도달할 수 없음(M-01/M-02 거부) |

### 3.2 MIR 지역 수준 소유권 분류 (`LocalOwnClass`)

| 분류 | 조건 | 진입 시 상태 | 허용 연산 및 종료 조건 |
| --- | --- | --- | --- |
| `ScalarCopy` | `mut` 매개변수가 아닌 `TypeOwnClass.ScalarCopy` 지역 | 매개변수: `Owned`, 그 외: `Uninit` | 자동 표시는 항상 `Copy`. (손으로 작성한 MIR에 명시 `Move`가 있으면 검사기는 상태 전이를 그대로 추적) |
| `OwnedHeap` | `Param`이 아닌(`Binding`, `Temp`, `Return`) `OwnedHeap`/`ScopeBound` 지역 | `Uninit` | 전체 대입으로 `Owned`가 됨. 읽기 전용 지점은 `Borrow`, 마지막 소유권 소비 지점은 `Move`(`Owned → Moved`), 그 외 소비 지점은 `Copy`. 전체 대입으로 재초기화(`Moved → Owned`) 가능 |
| `BorrowedParam` | `origin == Param`, `is_mut == false`, `TypeOwnClass != ScalarCopy` | `Borrowed` | 명세 §3 규칙 2의 무복사 읽기 전용 빌림. 피호출자는 소유권이 없으므로 **`Move`·`Drop`·대입 금지**. 읽기 전용 지점은 `Borrow`, 소유 목적지 저장 시 `Copy`(Week 14 `Dup` 삽입 대상) |
| `MutPlace` | `origin == Param`, `is_mut == true` (스칼라·힙 공통; 값 저장 분류는 `TypeOwnClass` 병행 조회) | `Owned` | 호출자 가변 위치에 대한 배타적 가변 접근. 투영 갱신과 `MutPlace` 전달 가능. **모든 `Return` 종결자에서 반드시 `Owned` 상태**여야 함(호출자 writeback 보장). 힙 타입 `MutPlace`는 후속 `Return`·읽기 전에 반드시 전체 덮어쓰기가 보장되는 소비 지점에서만 `Move` 가능 |

---

## 4. 피연산자 전달 모드 (`Copy` · `Move` · `Borrow`)

`src/mir.avo`의 `OperandKind`는 `Constant`, `Copy`, `Move`, `Borrow` 네 가지를 가진다. `lower.avo`는 모든 위치 피연산자를 `Copy`로 생성하며(L5), L6 `own.mark_program`이 각 사용 지점의 문맥과 생존 분석 결과에 따라 `Copy` / `Move` / `Borrow`로 분류한다.

### 4.1 사용 지점별 소비 vs 빌림 문맥

| MIR 사용 지점 | 문맥 | 이유 |
| --- | --- | --- |
| `Assign`: `Use`, `Tuple`, `List`, `Map`, `Struct`, `Enum`, `Some`, `Ok`, `Err` | **소유권 소비 (Consuming)** | 목적지 지역이나 복합값 내부에 소유 값을 저장 |
| `Terminator.Return` 피연산자 | **소유권 소비 (Consuming)** | 호출자에게 반환값 소유권을 이전 |
| `Call` (`Builtin`): `list.push`의 2번째 인자(`elem`), `list.insert`의 3번째 인자(`elem`) | **소유권 소비 (Consuming)** | 리스트 내부 저장소로 원소 소유권을 저장 |
| `Assign`: `Len`, `Discriminant`, `Unary`, `Binary`(`==`, `!=`, `<`, `str + str` 포함), `Cast`, `Interpolate` | **읽기 전용 빌림 (Borrowing)** | 연산 수행 중 값을 읽기만 하고 소유권을 가져가지 않음 |
| `Terminator.Branch`, `Switch`, `Trap` 피연산자 | **읽기 전용 빌림 (Borrowing)** | 조건·판별자·오류 메시지만 검사 |
| `Projection`: `ListIndex`, `MapKey`의 인덱스·키 피연산자 | **읽기 전용 빌림 (Borrowing)** | 경로 탐색에 사용(맵 삽입 시 런타임/인터프리터가 키 참조 계수를 내부 보유) |
| `Call` (`DirectBody`, `DirectInstance`, `Indirect`)의 `Value` 인자 및 간접 피호출자 | **읽기 전용 빌림 (Borrowing)** | 명세 §3 규칙 2: Avocet 기본 매개변수는 무복사 읽기 전용 빌림(`BorrowedParam`)으로 전달 |
| 그 외 `Call` (`Builtin` / `Std`): `print`/`println`, `str.*`, 읽기 전용 `list.*`/`map.*`, `map.remove`의 `key` | **읽기 전용 빌림 (Borrowing)** | 인자를 읽기만 하고 소비하지 않음 |

### 4.2 표시 결정 규칙

비상수 피연산자 `op`(위치 `place`, 루트 지역 `v`, 피연산자 타입 `op.ty`)에 대해:

1. `classify_type(op.ty) == ScalarCopy` → 항상 **`Copy`** (힙 구조체의 스칼라 필드 `s.n: i64` 포함).
2. 비소비(빌림) 문맥 → 항상 **`Borrow`**.
3. 소비 문맥:
   - `place.projections`가 비어 있고(전체 지역),
   - `v`가 `OwnedHeap` 또는 힙 타입 `MutPlace`이며,
   - 해당 피연산자 평가 이후 `v`가 죽어 있음(`not live(v)`)이 생존 분석으로 증명되면 → **`Move`**.
   - 그 외(투영 위치, `BorrowedParam`, 이후 재사용되거나 `Return`까지 살아 있는 `MutPlace`) → **`Copy`**.

> [!NOTE]
> `lower.avo`가 하나의 `MirOperand` ID를 여러 문장·종결자에서 공유하는 경우(예: 반복문의 상한·보폭 피연산자), `own.mark_program`은 이미 다른 모드가 부여된 공유 피연산자를 제자리 덮어쓰기하지 않고 새 `MirOperand`를 복제·할당해 해당 참조 슬롯만 갱신한다.

### 4.3 MIR 실행 순서와 역방향 생존 갱신

`src/verify.avo`와 `src/interp.avo`의 실제 MIR 문장 실행 순서를 정확히 역순으로 따라가야 같은 문장 내 다중 사용(`tuple(x, x)`, `struct(x, x.a)`, `m[k] = k`, `call f(mut x, x)`)에서 이동 후 사용이 생기지 않는다.

- **`Assign(place, value)` 역순:** (1) `place` 쓰기 효과(전체 대입이면 `place.local` kill, 투영 대입이면 `place.local` live)와 `place.projections` 피연산자 역순 처리 → (2) `value.operands` 역순 처리.
  - 따라서 `a = Some(a)`에서는 `a`가 전체 덮어쓰기로 kill된 뒤 RHS `a`를 보므로 `Move(a)`가 되고, `a.next = Some(a)`에서는 투영 쓰기가 `a`를 live로 유지하므로 `Copy(a)`가 되어 명세 §3 규칙 5의 비순환 COW 계약을 보존한다.
  - `tuple(x, x)`에서는 뒤쪽 `x`가 먼저 처리되어 `Move(x)`가 된 뒤 `x`를 live로 표시하므로 앞쪽 `x`는 `Copy(x)`가 된다.
- **`Call(place, call)` 역순:** (1) `place` 쓰기 효과와 `place.projections` 피연산자 역순 → (2) 모든 `MutPlace` 인자의 루트 지역을 live 표시 → (3) `call.args` 역순 처리 → (4) `Indirect` 피호출자 피연산자 처리.
- **`Drop(place)` / `Dup(place)` / `MakeUnique(place)`:** 해당 지역이 직전에 살아 있어야 하므로 역방향 생존 분석에서 `place.local`을 live로 표시한다.
- **`Terminator.Return`:** 본문의 모든 `MutPlace` 매개변수를 `Return` 출구에서 live로 시드한 뒤 반환 피연산자를 처리한다.

---

## 5. 제어 흐름 합류 시의 상태 격자 (State Lattice)

도달 가능한 모든 기본 블록에서 각 지역 변수 `v`의 소유권 상태는 4가지 원자 상태의 부분집합 격자(4비트 비트마스크) $\mathcal{L} = \mathcal{P}(\{\text{Uninit}, \text{Owned}, \text{Borrowed}, \text{Moved}\})$ 로 표현한다.

| 비트 | 상수 | 의미 |
| --- | --- | --- |
| `0` | `STATE_BOTTOM` | 미도달 (합류의 항등원) |
| `1` (`1 << 0`) | `STATE_UNINIT` | 초기화되지 않음 |
| `2` (`1 << 1`) | `STATE_OWNED` | 소유 중 / 가변 위치 활성 / 스칼라 초기화 완료 |
| `4` (`1 << 2`) | `STATE_BORROWED` | 불변 힙 매개변수 빌림 활성 |
| `8` (`1 << 3`) | `STATE_MOVED` | `Move` 또는 `Drop`으로 소유권이 떠남 |

합류 연산은 비트 OR이다:
$$\text{join}(a, b) = a \mid b$$

이 격자는 교환·결합·멱등 법칙을 만족하고 높이가 최대 4이므로 고정점 수렴이 보장된다.

### 5.1 주요 합류 상태 해석

| 합류 결과 | 조합 | 의미와 검사 규칙 |
| --- | --- | --- |
| `Owned` (`2`) | 모든 경로 `Owned` | 정상. 읽기·복사·빌림·이동·투영 갱신 모두 허용 |
| `Borrowed` (`4`) | 모든 경로 `Borrowed` | 정상. 읽기·복사·빌림 허용, `Move`/`Drop`/대입 거부 |
| `Moved` (`8`) | 모든 경로 `Moved` | 읽기·복사·빌림·투영 갱신 시 `UseAfterMove`, 재이동 시 `DoubleMove`, 재해제 시 `DoubleDrop`. **전체 지역 대입 시 `Owned`로 재초기화 허용** |
| `Uninit` (`1`) | 모든 경로 `Uninit` | 사용·이동·해제 시 `UseOfUninitialized`. 전체 대입으로 `Owned` 전환 |
| `Uninit \| Owned` (`3`) | 한 분기에서만 선언·초기화된 블록 지역/임시값 | 분기 합류 자체는 정상(오류 아님). 합류 이후 사용·이동·해제 시 `UseOfUninitialized` |
| `Uninit \| Moved` (`9`) | 한 분기(또는 루프 본문)에서 초기화 후 이동하고 다른 경로는 미초기화 | 양쪽 경로 모두 활성 힙 값을 들고 있지 않으므로 합류 자체는 정상. 이후 사용 시 `UseAfterMove`, 재이동 시 `DoubleMove` |
| `Owned \| Moved` (`10`, `11`, 또는 `Borrowed \| Moved`) | 한 경로는 활성 소유/빌림, 다른 경로는 `Moved` | **불일치 합류(`InconsistentJoin`)!** 후속 사용 여부와 무관하게 합류 블록에서 즉시 보고하며, 이후 사용 시 `UseAfterMove`, 재이동 시 `DoubleMove` 보고 |

### 5.2 전이 규칙 (단일 문장·종결자)

- **진입 블록(`entry`):** `BorrowedParam`은 `STATE_BORROWED`, 그 외 `Param`(`ScalarCopy`·`MutPlace`)은 `STATE_OWNED`, 비-매개변수(`Binding`·`Temp`·`Return`)는 `STATE_UNINIT`.
- **읽기 (`Copy`, `Borrow`, `Dup`, `MakeUnique`, `MutPlace` 인자, 투영 대입 루트):**
  - `state == STATE_OWNED` 또는 `state == STATE_BORROWED` → 정상, 상태 유지.
  - `(state & STATE_MOVED) != 0` → `UseAfterMove`, 상태 유지.
  - `(state & STATE_UNINIT) != 0` → `UseOfUninitialized`, 상태 유지.
- **`Move(v)` (전체 지역):**
  - `v`가 `BorrowedParam` → `MoveOfBorrowedParam`, 상태 `STATE_BORROWED` 유지(연쇄 오탐 방지).
  - `state == STATE_OWNED` → 정상, 상태를 `STATE_MOVED`로 전이.
  - `(state & STATE_MOVED) != 0` → `DoubleMove`, 상태 `STATE_MOVED`.
  - `(state & STATE_UNINIT) != 0` → `UseOfUninitialized`, 상태 `STATE_MOVED`.
- **`Drop(v)` (전체 지역):**
  - `v`가 `BorrowedParam` → `DropOfBorrowedParam`, 상태 `STATE_BORROWED` 유지.
  - `state == STATE_OWNED` → 정상, 상태를 `STATE_MOVED`로 전이.
  - `(state & STATE_MOVED) != 0` → `DoubleDrop`, 상태 `STATE_MOVED`.
  - `(state & STATE_UNINIT) != 0` → `UseOfUninitialized`, 상태 `STATE_MOVED`.
- **전체 지역 대입 (`Assign` / `Call`의 비투영 목적지 `v`):**
  - `v`가 `BorrowedParam` → `AssignToBorrowedParam`.
  - 그 외 → 상태를 무조건 `STATE_OWNED`로 설정(이동 후 재할당 허용).
- **`Return` 종결자:**
  - 반환 피연산자를 먼저 검사·전이한 뒤, 모든 `MutPlace` 매개변수 `p`의 상태가 `STATE_OWNED`인지 검사한다. 아니면 `UninitMutParamAtReturn`.

### 5.3 Week 11 비대칭 분기 이동과 Week 14 `Drop` 삽입의 연결

```avocet
let x = "hello"
let mut r = ""
if cond {
    r = x          // then 분기에서만 x를 소비
} else {
    r = "world"    // else 분기는 x를 건드리지 않음
}
return r
```

Week 14에서 `Drop` 삽입이 추가되면 `else` 분기 끝에 `Drop(x)`가 삽입되어 양쪽 분기 모두 `Moved`로 합류하게 된다. 반면 `Drop` 삽입 전인 Week 11에서는 `then`에서 `r = move(x)`로 표시하고 `else`를 그대로 두면 합류 블록에 `Owned | Moved`(`InconsistentJoin`)가 발생한다.

따라서 `own.mark_program`은 시험 표시(tentative marking) 직후, 블록 밖으로 빠져나가는 이동을 가진 다중 블록 지역에 한해 불일치 합류 여부를 선형 시간으로 검사한다. 불일치 합류를 유발하는 비대칭 분기 이동만 `Copy`로 유지하고, 단일 블록·대칭 분기(`then`/`else` 모두 소비)·조기 반환(`return move(x)`)·분기 내 이동 후 재할당(`y = move(x); x = "b"`)은 모두 `Move`로 유지한다. 이로써 Week 11 단계에서도 모든 정상 프로그램이 엄격한 `InconsistentJoin` 불변식을 100% 만족한다.

---

## 6. 비트 병렬 분석과 남은 한계

소유권 분석은 본문마다 CFG의 도달 가능성, 간선 및 역후위 순서를 한 번 구해 표시와 상태 검사에서 공유한다. 블록별 지역 사용·정의 이벤트를 한 번 모은 뒤 블록 경계를 통과하는 지역을 최대 64개씩 묶는다. 생존 분석은 워드 단위 역방향 고정점을 계산하고 실제 사용 블록에만 결과를 기록한다. 이동 없는 지역의 소유 상태도 입력 상태가 필요한 읽기에서 역방향 수요를 구해 그 경로에만 전파한다. 상태 검사는 미초기화·소유·빌림·이동을 각각 한 워드로 표현하며 역후위 우선 작업 목록으로 고정점을 구한다. 이동하지 않는 값은 사용 전 정의를 통과하지 않는 역방향 영역에 한해 상태를 전파한다.

표시 단계의 합류 검사는 먼저 소유 상태가 도달할 수 있는 합류점을 찾고, 그 합류점까지 도달할 수 있는 영역에서만 이동 상태를 전파한다. 이전 검사가 놓친 합류를 발견해 `escape_borrowed_call_args.avo`와 `std_core_collections.avo`에서는 이동 하나가 복사로 바뀌었다. 이는 소유·이동 상태가 만나는 내부 불변식을 지키지만 기존 덤프와 바이트 단위 동일성 조건은 충족하지 않는다. 오류가 여러 합류점에 있을 때 이전 검사와 첫 보고 위치가 항상 같은지도 아직 검증되지 않았다.

각 묶음은 블록별 고정 크기 워드 배열을 재사용하므로 데이터 흐름 작업 메모리는 블록·간선·이벤트 수에 비례한다. 한 차례 전체 순회는 대략 `(블록 + 간선) × ceil(교차 지역 / 64)`이며, 실제 작업 목록은 고정점까지의 재방문 횟수와 우선순위 큐의 로그 비용을 추가한다. MIR M-04는 별도 CFG를 만들고 사용 지점에서 초기화·이동 이벤트까지 역방향 비트 작업 목록을 사용한다. CFG를 M-04와 공유하지 않으며 전체 컴파일의 요구 시간 경계가 입증된 것은 아니다.

---

## 7. 후속 단계와의 경계 (Week 12–14)

| 주차 | 책임 | Week 11과의 연결 |
| --- | --- | --- |
| **Week 11 (본 문서)** | 소유권 분류, `Copy`/`Move`/`Borrow` 표시, 4비트 합류 상태 격자 및 이동 불변식 검사 | `src/own.avo`의 `classify_type`, `classify_local`, `mark_program`, `check_program` |
| **Week 12 (구현 완료)** | `StorageLive`/`StorageDead` 스코프 마커(M-06), 빌림 영역(`BorrowRegion`), 종료 간선별 해제 계획(`ReleasePlan`) ([빌림과 생명주기](borrow-and-lifetime.md)) | `LocalOwnClass.BorrowedParam`, `TypeOwnClass.ScopeBound`, `OperandKind.Borrow` 활용 |
| **Week 13 (구현 완료)** | HIR·MIR 배타적 가변 접근 분석(`E2041`), 공유·유일성 분석(`ShareState`) 및 변경 지점 COW 분류(`MutationSite`) ([별칭과 공유](aliasing-and-sharing.md)) | `LocalOwnClass.MutPlace`·`MirPlace` 경로 겹침 및 `src/own_alias.avo` 연결 |
| **Week 14 (예정)** | `Dup`·`Drop`·`MakeUnique` 삽입, 비대칭 분기 `Drop` 보충, RC/COW 변환 전후 불변식 검증 | `Copy`→`Dup`, `Move`→무복사 이전, `Borrow`→RC 무증감, 죽는 `Owned`→`Drop` |

조기 반환 정리의 출력 크기와 Week 14 공유 정리 블록 과제는 [빌림과 생명주기](borrow-and-lifetime.md)의 해제 계획에 기록한다. 소유권 표시·검사 내부에서는 CFG를 공유하지만 검증 및 빌림 분석과는 아직 별도 CFG를 생성한다.
