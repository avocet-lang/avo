# 탈출 분석, 클로저 경계와 스레드 전달 계약

- **상태**: 채택 (Week 15 설계·구현; 보수적 탈출 분류 MIR 저장, 일급 클로저·간접 호출·어댑터 RC 검증, `task.scope`/`spawn` 정적 `E2044` 거부 완료; 비동기·스레드 실행은 Phase 8 대상)
- **기준**: [RFC-0001](../rfcs/0001-compiler-architecture.md), [언어 명세 §2·§3·§6·§7](../spec.md), [소유권 모델](ownership-model.md), [빌림과 생명주기](borrow-and-lifetime.md), [별칭과 공유](aliasing-and-sharing.md), [RC·COW 변환 계약](rc-cow.md)
- **구현 모듈**: `src/sema/hir.avo`, `src/sema/check_env.avo`, `src/sema/check_expr.avo`, `src/sema/check_resolve.avo`, `src/sema/check_safety.avo`, `src/ir/mir.avo`, `src/ir/lower.avo`, `src/ir/verify.avo`, `src/ownership/own.avo`, `src/ownership/own_alias.avo`, `src/ownership/own_borrow.avo`, `src/ownership/own_rc.avo`, `src/ownership/own_rc_verify.avo`, `src/ownership/own_escape.avo`, `src/interpreter/interp_val.avo`, `src/interpreter/interp.avo`, `src/main.avo`

---

## 1. 목적과 설계 결정 요약

Phase 3(SC-03 Ownership)의 마지막 단계인 Week 15는 함수·클로저·스레드 경계에서 값의 수명과 소유권이 어떻게 이전되는지 명시적 계약으로 고정하고, 다음을 구현·검증한다.

1. **보수적 탈출 분석(`src/ownership/own_escape.avo`)**: 모든 MIR 지역 변수에 대해 선형 시간($O(V+E)$) 절차 간(interprocedural) 탈출 분류를 계산해 `MirProgram.local_escapes`에 저장한다.
2. **클로저 캡처 분석과 일급 함수 값**: 불변 바인딩 스냅샷 캡처, `mut`·스코프 능력 캡처 거부(`E4017` / `E2043`), 인라인 어댑터 람다의 지역 직접 접근 및 제어 흐름 탈출 거부(`E4015`), 소유 캡처를 보유하는 클로저 MIR(`RvalueKind.Closure`, `MirBody.capture_count`)과 간접 호출(`CalleeKind.Indirect`), 레코드·리스트·맵·튜플·Optional·Result·enum 저장과 모든 컬렉션·Optional/Result 어댑터를 RC 검사 인터프리터(`avo interp --rc`)까지 완전히 구현한다.
3. **`task.scope` / `s.spawn` 경계 규칙**: `task.scope(|s| ...)`와 `s.spawn(|| ...)` 본문을 정적으로 검사해 스코프 탈출(`E2044`)을 검출하고, 실제 비동기·병렬 실행은 `E4017`로 명시 거부한다.

### 기준 구현·명세와의 정합성 결정

- **컬렉션 어댑터의 클로저 변수 전달**: `Option.map`, `Result.map`, `Result.map_err`뿐 아니라 리스트 어댑터(`map`, `filter`, `any`, `all`, `count`, `find`, `fold`, `sort_by`)도 인라인 람다 리터럴(`|x| ...`), 직접 함수 이름·생성자(`FnRef`), 변수·필드 등에 저장된 일급 클로저 값을 모두 지원한다. 인라인 람다 리터럴은 호출 지점에 인라인 전개되어 외부 `let`/`let mut` 지역에 직접 접근할 수 있고 `return`/`?`는 `E4015`로 거부한다. 일급 클로저 값은 반복·분기 진입 전 좌→우 순서로 한 번 평가한 뒤 `CalleeKind.Indirect`로 호출한다. (참고: 기준 컴파일러 `40cfdff`는 `Option.map`/`Result.map`/`Result.map_err`에는 클로저 변수를 허용하면서 리스트 어댑터에는 `E4001`을 보고한다. Avo는 [명세 §2](../spec.md#2-syntax--type-cheatsheet)의 균일한 함수 값 계약과 Week 15 요구사항에 따라 모든 어댑터에서 일급 클로저 값을 일관되게 지원한다.)
- **일급 클로저 내부의 `return`**: 인라인 어댑터 람다와 달리 일급 클로저는 독립된 `MirBody`로 아웃라인되므로, 클로저 본문 안의 `return expr`은 감싸는 함수가 아니라 해당 클로저에서 반환한다(기준 구현 실행 동작 확인 완료). 인라인 어댑터 람다 안에 중첩된 일급 클로저는 자신의 `return` 범위를 가지며 바깥 어댑터의 `E4015`를 오탐하지 않는다.
- **불변/가변 및 스코프 능력 캡처 진단 코드**:
  - 일급 클로저가 `mut` 바인딩(`let mut` 지역 또는 `mut` 매개변수)이나 스코프 제한 타입(`TaskScope`, `TaskHandle<T>`, `ffi.View<T>`, `ffi.PinGuard<T>`)을 캡처하면 클로저 리터럴 위치에 `E4017`을 보고한다(기준 구현과 일치).
  - 추가로, 반환 식이나 구조체 필드·열거형·컬렉션·래퍼 구성에 포함된 일급 클로저가 외부 `mut` 매개변수(2급 참조)를 캡처하면 캡처 참조 위치에 `E2043`을 함께 보고한다(`tests/ui/fail_mir/err_second_class_ref_escape.avo`와 일치).
- **`MirProgram.local_escapes` 저장 방식**: 탈출 분류는 `MirProgram.local_escapes: [EscapeClass]`에 지역 ID 순서로 저장한다. `own_escape.classify_program` 호출 전에는 빈 배열로 두어 기존 `tests/mir/*.mir`·`tests/own/*.own.mir` 덤프 호환성을 유지하고, `avo escape <file>`과 `avo rc <file>`·`avo interp --rc` 파이프라인에서 항상 계산·보관한다.

---

## 2. 보수적 탈출 분석 계약 (`src/ownership/own_escape.avo`)

### 2.1 탈출 분류 격자 (`mir.EscapeClass`)

모든 MIR 지역 변수는 높이 5의 단조 격자에 속하는 `EscapeClass` 값을 갖는다.

| 단계 | 값 | 의미 |
| --- | --- | --- |
| 0 | `NoEscape` | 스칼라 값이거나, 현재 함수 프레임 밖으로 절대 나가지 않는 지역 힙 값(반환·`mut` 매개변수 저장·클로저 캡처·탈출 함수 전달 없음). Phase 4 스택 승격 후보 |
| 1 | `ArgEscape` | 직접 호출의 인자로만 전달되며, 피호출자의 절차 간 요약이 해당 매개변수가 피호출자 프레임 밖으로 탈출하지 않음을 증명한 값(예: `manhattan(p)`). 호출 수명에 묶여 있으며 현재 프레임을 넘지 않음 |
| 2 | `ClosureEscape` | 일급 클로저(`RvalueKind.Closure`)의 소유 캡처로 저장된 값. 클로저 자체의 수명이 현재 프레임에 묶여 있는 경우 `ClosureEscape`, 클로저가 반환·저장되면 `ReturnOrStoreEscape`로 승격 |
| 3 | `ReturnOrStoreEscape` | 함수 반환(`Return`), `mut` 매개변수로의 저장(직접 대입, 투영 대입, `list.push`/`list.insert`), 탈출하는 컨테이너·클로저로의 저장, 탈출 매개변수를 받는 직접 호출(상호 재귀 포함), 간접 호출(`Indirect`) 또는 불투명 표준 라이브러리 호출(`Std`) 인자로 전달되어 현재 프레임을 벗어날 수 있는 값 |
| 4 | `ThreadEscape` | 스레드·태스크 경계(`s.spawn`, `task.timeout`)를 넘어 다른 실행 컨텍스트로 전달되는 값. Phase 8 원자적 RC 승격 대상(Phase 3에서는 비동기 실행이 `E4017`이므로 예약 등급으로 유지) |

격자 합류는 `max(a, b)`이며 모든 스칼라(`TypeOwnClass.ScalarCopy`) 지역은 항상 `NoEscape`로 고정한다.

### 2.2 보수적 건전성 원칙 (Sound Over-Approximation)

탈출 분석은 **거짓 음성(실제로 탈출하는 값을 `NoEscape`로 오분류)을 절대 허용하지 않는다**. 불확실한 정보는 항상 상위 등급(`ReturnOrStoreEscape`)으로 올린다.

1. **역방향 값 흐름 전파**: 목적지 `dst`에 원본 `src`가 저장되는 모든 MIR 문장(`Assign(Use/Tuple/List/Map/Struct/Enum/Some/Ok/Err/Closure)`, `Dup`, `list.push`/`list.insert`, 컨테이너 추출 내장 메서드 `slice`/`concat`/`reversed`/`sorted`/`get`/`first`/`last`/`pop`/`remove`/`keys`/`enumerate`)에 대해 역간선 `dst -> src`를 둔다. `dst`의 탈출 등급이 올라가면 `src`도 같은 등급 이상으로 승격한다.
2. **투영 읽기의 보수적 처리**: `let f = s.field`에서 `f`가 탈출하면 `f -> s` 간선을 통해 소유 컨테이너 `s`의 탈출 등급도 함께 승격해 부분 객체 수명이 부모 할당보다 길어지는 위험을 차단한다.
3. **`mut` 매개변수 경계**: 본문의 `MutPlace` 매개변수에 저장되는 값은 `ReturnOrStoreEscape` 쓰기 시드를 받는다. 따라서 `push_rect(scene: mut Scene, r: Rect)`처럼 `mut` 매개변수 내부에 저장되는 모든 값 `r`은 즉시 `ReturnOrStoreEscape`로 분류된다. 호출자 측에서는 피호출자가 해당 `mut` 매개변수 자체의 값을 반환하거나 다른 `mut` 매개변수·클로저로 탈출시키는 경우에만 호출자 지역을 `ReturnOrStoreEscape`로 올리고, 제자리 갱신만 수행하면 호출자 지역은 `ArgEscape`를 유지한다.
4. **절차 간 고정점과 상호 재귀**: 직접 호출(`DirectBody`)의 각 값 인자 `(caller_local -> callee_body, param_idx)`를 호출 간선으로 기록한다. 전역 작업 목록은 어떤 `(body, local)`의 등급이 증가할 때마다 역방향 내부 간선과 호출자 간선을 전파하며, 각 지역의 등급은 최대 4회만 증가하므로 전체 시간 복잡도는 상호 재귀(`even_store` ↔ `odd_store`)를 포함해 **엄격한 선형 시간 $O(V + E)$** 이다.
5. **간접 호출과 불투명 호출**: `CalleeKind.Indirect`의 인자들과 알 수 없는 `CalleeKind.Std` 인자들은 동적 대상의 요약을 알 수 없으므로 보수적으로 `ReturnOrStoreEscape`로 분류한다. 간접 호출의 피호출자 클로저 자체는 호출 동안 빌림(`ArgEscape`)만 발생한다.
6. **Phase 3의 적용 범위**: Phase 3에서는 탈출 분류를 계산해 `MirProgram.local_escapes`에 저장하고 검증한다. 실제 스택 할당 변환(`StackStructInit`/`StackListInit`)과 RC 생략은 C11 레이아웃·코드 생성이 도입되는 Phase 4/5에서 이 분류를 소비해 적용한다.

---

## 3. 함수·클로저 경계의 소유권 이전

### 3.1 함수 호출 경계

| 위치 | 소유권 모드 | RC·COW 동작 |
| --- | --- | --- |
| 일반 매개변수 (`x: T`) | `LocalOwnClass.BorrowedParam` | 호출 시 무복사 읽기 전용 빌림(`OperandKind.Borrow`). 피호출자는 `Drop`·`Move`·대입 불가. 피호출자가 반환·컨테이너 저장·클로저 캡처에 사용할 때만 `Dup` 삽입 |
| `mut` 매개변수 (`x: mut T`) | `LocalOwnClass.MutPlace` | 배타적 가변 접근(`E2041`·`E2042`). 진입·반환 시 항상 초기화(`Owned`) 보장. 투영 갱신 전 `MakeUnique`로 유일성 확보 |
| 반환값 (`-> T`) | 소유 이전 (`Owned`) | `Return`은 소비 위치. 마지막 사용 지역은 `Move`, 재사용 지역이나 `BorrowedParam`은 `Dup` + `Move` |
| 간접 호출 (`f(a, b)`) | 피호출자 `Borrow`, 값 인자 `Borrow`, 반환 `Owned` | 직접 호출과 동일한 소유권 규칙 적용. 함수 타입(`fn(A) -> B`)에는 `mut` 매개변수가 없으므로 호출 중 피호출자 클로저가 드롭되지 않음 |

### 3.2 클로저 분류와 소유 캡처 표현

1. **인라인 어댑터 클로저 (`HirExpr.flag == true`)**:
   - 대상: `[T]`의 `map`, `filter`, `any`, `all`, `count`, `find`, `fold`, `sort_by`와 `T?.map`, `Result.map`, `Result.map_err`에 직접 전달된 람다 리터럴(`|...| ...`).
   - 힙 클로저 객체를 만들지 않고 감싸는 `MirBody`의 제어 흐름에 직접 전개한다.
   - 외부 `let`·`let mut` 지역과 `mut` 매개변수에 직접 접근(읽기·쓰기)할 수 있다.
   - 감싸는 함수의 제어 흐름을 깨는 `return`과 `?`는 `E4015`로 거부한다.
2. **일급 클로저 (`HirExpr.flag == false`)**:
   - 변수 바인딩, 함수 인자·반환, 레코드·제네릭 레코드 필드, 리스트·맵·튜플·Optional·Result·enum 페이로드, 어댑터의 변수 인자 등 어디든 저장·전달할 수 있다.
   - **캡처 분석 (`src/sema/check_safety.avo`)**: 본문과 중첩 클로저를 후위 순회해 자유 외부 지역 목록(`HirExpr.captures_start/len`)을 결정적 순서로 확정한다.
     - 불변 `let` 바인딩과 불변 매개변수만 캡처할 수 있다.
     - `let mut` 지역, `mut` 매개변수, `TaskScope`/`TaskHandle<T>`/`ffi.View<T>`/`ffi.PinGuard<T>` 캡처는 거부한다(`E4017`, 탈출 `mut` 매개변수는 `E2043` 병행).
   - **MIR 표현 (`RvalueKind.Closure`, `BodyKind.Closure`, `MirBody.capture_count`)**:
     - 각 일급 클로저는 독립된 `MirBody`로 아웃라인된다. `param_count = user_params + capture_count`이며, 앞쪽은 사용자 매개변수, 뒤쪽은 캡처 매개변수(`LocalOrigin.Param`, `is_mut = false`)다.
     - 생성 지점에는 `assign _cl = closure[body=B;](cap0, cap1, ...)`를 방출한다. `RvalueKind.Closure`는 소유권 소비 문맥이므로 힙 캡처는 마지막 사용 시 `Move`, 재사용 시 `Dup` + `Move`로 소유권 스냅샷을 획득한다.
     - 아웃라인된 클로저 본문 안에서 캡처 매개변수는 `BorrowedParam`으로 분류되어 호출마다 무복사 빌림으로 읽히며, 본문이 캡처를 반환·저장·중첩 캡처할 때만 `Dup`한다.
     - 클로저 객체가 `Dup`되면 클로저 헤더의 RC만 증가하고, 마지막 참조가 `Drop`될 때 클로저가 소유한 모든 캡처가 재귀적으로 `Drop`된다.
   - **함수 참조와 열거형 튜플 생성자 (`FnRef`)**:
     - 일반 함수, 명시적·추론 단형화 제네릭 함수(`ident<i64>`), 타 모듈 공개 함수(`mod.f`)는 캡처 0개의 `closure[body=B;]()`로 균일하게 표현한다.
     - 열거형 튜플 생성자(`Msg.Add`, `Maybe<i64>.Just`)는 `(enum_def, variant_idx)`당 한 번 생성되는 합성 래퍼 `MirBody`를 가리키는 `closure[body=W;]()`로 낮춘다.
   - **순환 참조 방지**: 클로저는 불변 바인딩의 생성 시점 스냅샷만 소유하고 자기 자신이나 가변 셀을 캡처할 수 없으며, 구조체·리스트의 클로저 필드 갱신도 COW를 거치므로 힙 객체 그래프는 항상 비순환(acyclic)으로 유지된다.

---

## 4. 스레드 간 소유권 전달 제약과 미지원 범위

### 4.1 구조적 동시성 스코프 탈출 정적 거부 (`E2044`)

`task.scope(|s| ...)`의 콜백도 독립된 캡처 경계로 검사하므로 바깥 `mut` 또는 스코프 제한 값 캡처는 `E4017`이다. 스코프 매개변수 자체는 콜백의 지역이다.

`task.scope(|s| ...)`와 `s.spawn(|| ...)`는 Phase 3에서 실행하지 않지만, 정적 검사기(`src/sema/check_expr.avo`, `src/sema/check_safety.avo`)는 명세 §3 규칙 8과 §6.1에 따른 스코프 탈출 사례를 검사한다. 모든 전파 경로의 완전성은 추가 검증이 필요하다.

| 거부 사례 | 진단 코드 | 검사 위치 |
| --- | --- | --- |
| `TaskHandle<T>` / `TaskScope`를 구조체 필드·열거형 페이로드·Optional·Result·튜플·리스트·맵·제네릭 인스턴스 안에 저장 | `E2044` | `check_safety.find_stored_scope_bound` |
| 함수 반환 타입에 `TaskHandle<T>` / `TaskScope` 노출 | `E2044` | `check_safety.check_scope_bound_return` |
| `task.scope(\|s\| ...)` 클로저의 꼬리 식 또는 `return`으로 `TaskHandle<T>` / `TaskScope` 반환 | `E2044` | `check_safety.check_task_scope_escapes` |
| `task.scope(\|s\| ...)` 내부에서 바깥 스코프 변수에 `TaskHandle<T>` / `TaskScope` 대입 | `E2044` | `check_safety.check_task_scope_escapes` |
| 활성 `task.scope(\|s\| ...)` 밖에서 `s.spawn(...)` 호출 | `E2044` | `check_safety.check_task_scope_escapes` |
| 일급 클로저가 `TaskScope` 또는 `TaskHandle<T>` 캡처 | `E4017` | `check_safety.check_closure_captures` |

### 4.2 스레드 간 소유권 전달 계약 (Phase 8 인수 명세)

향후 Phase 8(Concurrency & Parallelism)에서 스레드·태스크 실행을 구현할 때 준수해야 할 소유권 계약은 다음과 같다.

1. **비원자적 RC → 원자적 RC 승격**: `s.spawn(|| ...)` 또는 `task.timeout(ms, || ...)` 경계를 넘는 모든 힙 캡처 객체 그래프는 스레드 전달 전 비원자적 RC(`kind=00`)에서 원자적 RC(`kind=01`)로 재귀 승격되어야 한다(`EscapeClass.ThreadEscape`). 스레드 경계를 넘지 않는 객체는 비원자적 RC를 유지한다.
2. **가변 상태 공유 금지**: `let mut` 지역과 `mut` 매개변수는 `s.spawn` 클로저로 캡처할 수 없다(데이터 경합 원천 차단). 스레드 간 전달 값은 불변 스냅샷 + COW로만 공유한다.
3. **스코프 제한 자원 및 외래 스레드 격리**:
   - `TaskScope`, `TaskHandle<T>`, `ffi.View<T>`, `ffi.PinGuard<T>`는 스폰된 태스크 경계를 넘을 수 없다(`E2044`/`E6010`).
   - `py.Object`는 CPython GIL 격리 원칙([명세 §7.2](../spec.md#72-python-ffi-use-py))에 따라 `s.spawn`으로 직접 전달할 수 없으며, Avocet 값 타입으로 변환하거나 `py.Shared<T>`로 감싸야 한다.
   - `ffi.Callback<F>`는 생성 스레드에서만 실행되며 타 C 스레드 호출은 큐를 통해 `ffi.poll_callbacks()`로 전달된다.
4. **취소와 정리**: `task.scope` 종료 시 미완료 자식 태스크를 취소·조인한 뒤에만 스코프 외부의 지역과 캡처가 해제되므로, 스코프 내 대여가 스코프 수명을 넘지 않는다.

### 4.3 현재 명시적 미지원 범위 (`E4017`)

Phase 3(Week 15) 기준 다음 기능은 구현 범위 밖이며, 조용히 통과시키지 않고 `E4017`로 거부한다.

- `async { ... }` 블록과 태스크 핸들의 `await`. `async fn`의 직접 호출은 [실행 순서](execution-order.md#async-fn의-호출)를 따른다.
- `task.scope`, `s.spawn`, `task.timeout`, `task.sleep_ms`, `task.is_cancelled`의 런타임·MIR 실행(`check` 단계에서 `E2044` 스코프 탈출 검사를 수행한 뒤 실행 미지원으로 `E4017` 보고).
- `std.par` 데이터 병렬 커널(`E5010` GPU 커널 검사 포함)과 원자적 RC 승격 런타임.
- `ffi.Callback` 런타임, `py.*` 런타임. 호출하는 동안만 쓰는 콜백과 고정은 [RFC-0008](../rfcs/0008-ffi.md)에서 구현했다.
- `std.url`·`std.mime`·`std.json`, 비동기 파일 함수의 MIR 변환.


### 4.4 태스크 호출의 정적 오류

실행을 지원하지 않더라도 `task.scope`·`task.timeout`·`TaskScope.spawn`의 인자 수와 시간 인자 타입을 검사한다. `task.scope`·`task.timeout`의 직접 호출은 `await`가 필요하며, 태스크 콜백 본문 전체인 호출은 암묵적으로 대기한다(`E4029`). `await`는 비동기 함수·블록 또는 테스트에서 허용하며 그 밖에서는 `E4018`을 보고한다. 호출 대상의 AST ID를 추적해 바깥 `await`나 태스크 콜백이 중첩된 다른 호출의 진단을 억제하지 않게 한다. 알려진 태스크 연산은 실행 미지원 `E4017`도 보고한다. 알 수 없는 `task` 이름과 `TaskScope` 메서드는 각각 `E4002`와 `E4008`이다.


### 4.5 함수 타입에 중첩된 스코프 제한 타입

구조체·열거형 필드와 함수 반환 타입을 검사할 때는 함수 타입의 매개변수와 반환 타입도 탐색한다. 제네릭 구조체 생성에서 구체화된 필드 타입 역시 검사한다. 함수 매개변수로 받는 함수 타입은 같은 규칙으로 일괄 거부하지 않는다. 기준 구현도 해당 선언의 정적 스코프 검사와 필드·반환 검사를 구분하며, 일부 함수 시그니처는 별도의 네이티브 ABI 제한으로 `E4017`을 보고한다. Avo의 태스크 실행은 별도로 미지원이다.


### 4.6 중첩 캡처 진단의 분석 비용

반환과 각 필드 저장은 서로 다른 탈출 경계이므로 같은 `mut` 매개변수 캡처에 각각 `E2043`을 보고한다. 캡처 분석은 식 ID별로 캡처 잎과 이진 결합 노드로 이루어진 요약을 한 번만 만든다. 자식이 하나인 경로는 같은 요약을 공유하며, 각 경계에서는 요약의 잎을 순회한다. 따라서 빈 중첩 구조는 반복 순회하지 않고, 진단이 존재하는 경우에는 실제 출력할 캡처 수에 비례해 처리한다.


### 4.7 スコープ制限値の診断位置

同じ行の異なる構築は別の保存境界なので、スコープ制限診断の重複排除はファイル・バイト位置・コード・対象型で行う。ネストした構築の報告位置は式 ID と具体化後の型をキーに記憶し、同じ部分式を上位コンテナごとに再走査しない。初期化子の構築自体で診断した場合は同じ型の `let` 診断を重複させず、空コンテナや既存値の束縛は別途検査する。
