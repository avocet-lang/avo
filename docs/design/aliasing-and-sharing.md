# 별칭과 공유: 배타적 변경(`E2041`), 공유 소유권 및 RC/COW 경계

- **상태**: 채택 (Week 13 설계 및 구현 계약; HIR·MIR 경로 충돌 `E2041`, 비트 병렬 공유·유일성 분석 및 변경 지점 COW 분류, RC/COW 책임 경계)
- **작성일**: 2026-12-29
- **기준**: [명세 §3](../spec.md#3-memory-model--aliasing-rules-mvs--perceus), [RFC-0001](../rfcs/0001-compiler-architecture.md), [소유권 모델](ownership-model.md), [빌림과 생명주기](borrow-and-lifetime.md), [값 의미론](value-semantics.md)
- **구현 모듈**: `src/hir.avo`, `src/check.avo`, `src/check_expr.avo`, `src/check_safety.avo`, `src/own_alias.avo`, `src/own_borrow.avo`, `src/main.avo`

---

## 1. 목적과 범위

Avocet의 메모리 모델(MVS + Perceus + COW)은 두 가지 상보적 메커니즘으로 별칭(aliasing) 문제를 해결한다.

1. **컴파일 타임 배타적 가변 접근(`E2041`):** 단일 함수·메서드 호출에서 두 개 이상의 `mut` 위치(또는 `mut self` 수신자와 `mut` 인자)가 같은 메모리 경로를 겹쳐 가리키는 호출을 정적으로 거부한다.
2. **값 공유와 변경 시 복사(COW) + 정적 유일성 분석:** 일반 대입·인자 전달·컨테이너 저장은 힙 객체를 참조 계수로 공유하며, 변경이 일어날 때 공유된 경로만 복사해 논리적 독립성을 보존한다. Week 13의 공유·유일성 분석(`src/own_alias.avo`)은 각 힙 변경 지점이 정적으로 유일 소유(`Unique`)인지 공유 가능(`MayShare`)인지 판별해 Week 14의 `MakeUnique` 삽입 계약을 제공한다.

---

## 2. 접근 경로 모델과 충돌 판별 (`E2041`)

### 2.1 접근 경로 (`AccessPath` / `MirPlace`)

변경 가능한 위치는 루트 지역 변수 `r`과 0개 이상의 투영 단계 `s_0, s_1, ..., s_{k-1}`의 열로 표현한다.

| 투영 종류 | HIR 표현 | MIR 표현 | 식별자 / 정규화 |
| --- | --- | --- | --- |
| 구조체 필드 | `HirExprKind.Field` | `ProjectionKind.Field` | 필드 인덱스(`extra_id` / `index`) |
| 튜플 원소 | `HirExprKind.TupleIndex` | `ProjectionKind.TupleIndex` | 튜플 위치 번호(`0`, `1`, ...) |
| 리스트 인덱스 | `HirExprKind.Index` (`flag=false`) | `ProjectionKind.ListIndex` | 정적 상수 키 또는 동적(`*`) |
| 맵 키 | `HirExprKind.Index` (`flag=true`) | `ProjectionKind.MapKey` | 정적 상수 키 또는 동적(`*`) |

#### 정적 상수 인덱스·키 정규화 규칙

명세 §3 규칙 3은 "인덱스가 같을 수 있는 두 원소"를 거부하며, 기준 컴파일러와 `tests/ui/pass/mvs_disjoint_field_and_index.avo`는 구별되는 컴파일 타임 상수 인덱스·키(`xs[0]` 대 `xs[1]`, `xs[FIRST_IDX]` 대 `xs[SECOND_IDX]`, `m["a"]` 대 `m["b"]`)를 분리된 위치로 허용한다.

- **허용되는 상수 형태:**
  1. 정수 리터럴 및 단항 음수 정수 리터럴(`0`, `1`, `1_0`, `0x10`, `-1`, `-0`). 밑줄을 제거하고 진법(`0x`, `0b`, `0o`, 10진)을 해석해 정규 수치 키(`i:<부호><크기>`, `-0`은 `0`으로 정규화)로 비교한다.
  2. 문자열 리터럴(`"a"`, `"b"`, 이스케이프 `"\x41"`, `"\u{41}"`, `"\n"`, 다중 줄 `"""A"""`): 비교 키는 디코딩된 `s:<내용>`을 쓰고, 진단 메시지 표시 문자열은 제어 문자(`\n`, `\r`, `\t`, `\0`, `\\`, `\"`)를 이스케이프해 단일 줄 헤더 형식을 보존한다.
  3. 불리언 리터럴(`true`, `false`): `b:true` / `b:false`.
  4. `const` 참조(`ConstRef`, 같은 모듈·로컬 `const`·교차 모듈 `mod.K` 포함): HIR은 상수 평가 표(`c.const_vals`), MIR은 프로그램당 1회 메모화되는 다중 문장 `ConstInitializer` 평가기(`own_alias.ConstBodyCache`, 순환 방어 포함)로 정수·불리언·문자열 상수 값을 해석한다.
- **동적(`*`)으로 취급하는 형태:**
  - 지역 `let` 바인딩(`let idx = 0; sw(xs[idx], xs[1])`은 HIR·MIR 모두 동적 인덱스로 간주해 `E2041`로 거부한다. MIR 상수 전파는 컴파일러가 리터럴·`ConstRef`를 구체화한 `LocalOrigin.Temp` 임시 지역에만 적용한다).
  - 일반 산술/함수 호출 식(`xs[0 + 1]`, `xs[i]`, `xs[bump(x)]`).
- **기준 컴파일러와의 차이 및 근거:**
  - 기준 컴파일러는 16진수 리터럴을 10진수로만 파싱해 `m[0x10]`과 `m[16]`을 서로 다른 키로 오판(미검출)한다. Avo는 진법을 정규화해 `m[0x10]`과 `m[16]`의 충돌을 `E2041`로 정확히 거부한다(건전성 우선).
  - 기준 컴파일러는 `BoolLit` 맵 키(`m[true]` 대 `m[false]`)와 산술 `const`(`const B: i64 = 1 + 0`)를 상수 인덱스 표에 넣지 않아 보수적으로 `E2041`을 보고한다. Avo는 명세 §2·§3의 모든 유효한 맵 키(`i64`, `bool`, `str`)와 `const` 평가 결과를 일관되게 정규화한다.

### 2.2 경로 관계 격자 (`AliasRelation`)

두 경로 $A = (r_a, [a_0, \dots, a_{m-1}])$와 $B = (r_b, [b_0, \dots, b_{n-1}])$의 관계는 다음 알고리즘으로 판정한다.

1. $r_a \ne r_b$이면 **`Disjoint`** (서로 다른 지역 변수는 Avocet에서 절대 같은 저장 위치를 가리키지 않는다. 힙 값을 공유하더라도 변경 시 COW가 적용되므로 `mut` 바인딩 위치 자체는 독립적이다).
2. 공통 접두사 길이 $L = \min(m, n)$에 대해 $k = 0 \dots L - 1$을 순서대로 비교한다.
   - 투영 종류가 다르면 `Disjoint`.
   - `Field` 또는 `TupleIndex`: 번호가 다르면 즉시 **`Disjoint`**.
   - `ListIndex` 또는 `MapKey`: 양쪽 모두 정적 상수 키이고 값이 다르면 즉시 **`Disjoint`**. 그 외(하나라도 동적 `*`)이면 `saw_dynamic = true`를 표시하고 **더 깊은 투영 단계를 계속 검사**한다.
3. 루프가 끝날 때까지 분리 증거가 없으면:
   - `saw_dynamic == true` → **`MayAliasDynamic`** (`E2041`).
   - `saw_dynamic == false` → **`MustAlias`** (`E2041`, 동일 경로 또는 부모-자식 접두사 겹침).

이 규칙으로 다음 사례가 모두 일관되게 판별된다.

| 범주 | 사례 | 판정 | 근거 |
| --- | --- | --- | --- |
| 같은 변수 | `swap(x, x)` | 거부 (`E2041`) | `MustAlias` (동일 루트, 길이 0) |
| 구조체 대 필드 (양방향) | `f(p, p.x)`, `f(p.y, p)`, `f(r, r.tl.x)` | 거부 (`E2041`) | `MustAlias` (접두사 겹침) |
| 같은 필드·원소·키 | `sw(p.x, p.x)`, `sw(t.0, t.0)`, `sw(xs[0], xs[0])`, `sw(m["a"], m["a"])` | 거부 (`E2041`) | `MustAlias` |
| 동적 인덱스 | `sw(xs[i], xs[j])`, `sw(xs[0], xs[i])`, `sw(ps[i].x, ps[j].x)`, `sw(m[k1], m["a"])` | 거부 (`E2041`) | `MayAliasDynamic` |
| 서로 다른 필드·튜플 원소 | `sw(p.x, p.y)`, `sw(r.tl.x, r.br.x)`, `sw(t.0, t.1)`, `sw((t.0).0, (t.0).1)` | 허용 | `Disjoint` |
| 동적 인덱스 뒤 다른 필드 | `sw(ps[i].x, ps[j].y)`, `sw(m[k1].x, m[k2].y)`, `sw(lm[i]["k"].0, lm[j]["k"].1)` | 허용 | `i == j`여도 `.x` ≠ `.y` (`Disjoint`) |
| 구별되는 상수 인덱스·키 | `sw(xs[0], xs[1])`, `sw(xs[K0], xs[K1])`, `sw(xs[lib.K0], xs[lib.K1])`, `sw(m["a"], m["b"])`, `sw(grid[0][i], grid[1][j])` | 허용 | 상수 단계에서 `Disjoint` |
| `mut self` 수신자 | `p.merge(p)`, `p.absorb(p.x)`, `r.tl.absorb(r.br.x)` | 앞 둘 거부 (`E2041`), 셋째 허용 | 수신자를 첫 번째 `mut` 위치로 포함 |
| 제네릭 트레이트 경계 메서드 | `fn run<T: Mixer>(v: mut T, n: mut i64) { v.mix(n, n) }` | 거부 (`E2041`) | `HirTraitMethod`의 `mut` 매개변수 정보 검사 |
| 일반 인자 + `mut` 인자 | `f(xs, xs)`, `xs.push(xs[0])`, `b.p.mix(b.q.x, b.p.x)` | 허용 | 일반 인자는 평가 시점 스냅샷(비-`mut`) |
| 중첩 호출 | `sw(x, xs[bump(x)])`, `sw(xs[bump(p.x)], p.x)` | 허용 | 안쪽 호출의 `mut` 빌림은 바깥 호출 진입 전 종료 |
| 중첩 호출의 바깥 충돌 | `sw(xs[0], xs[bump(x)])`, `sw(xs[bump(xs[0])], xs[0])` | 거부 (`E2041`) | 바깥 호출의 `xs[0]` 대 `xs[*]` 충돌 |
| 불변 위치와 겹침 동시 발생 | `let x = 1; sw(x, x)`, `let p = Pt {..}; p.absorb(p.x)` | `E2042` + `E2041` 모두 보고 | 기준 컴파일러와 동일한 다중 진단 |

### 2.3 HIR과 MIR의 이중 검사 역할 및 계산량

- **HIR (`src/check_safety.avo`, `src/check_expr.avo`):** `avo check` 단계에서 모든 호출(`CallFn`, `CallMethod`, `CallTrait`, 교차 모듈 호출, 제네릭 함수/메서드 본문)에 대해 `E2041`을 검사한다. 아직 MIR lowering 대상이 아닌 구문(`match`, 사용자 메서드)에서도 즉시 정확한 진단을 보고한다. `src/check.avo`는 모든 모듈의 `const` 선언을 역순(의존 모듈 우선)으로 먼저 평가한 뒤 본문을 검사하므로 교차 모듈 상수(`lib.K0`)도 항상 해석된다.
- **MIR (`src/own_alias.avo`, `src/own_borrow.avo`):** lowering과 소유권 표시를 마친 MIR에 대해 `MirPlace` 기준으로 `E2041`을 다시 검증한다. `avo own`과 `avo interp --own`이 이를 소비한다.
- **선형 시간 보장:** 두 계층 모두 호출 내 `mut` 인자들을 루트 지역 ID별 연결 리스트(HIR은 해시 맵 헤드, MIR은 스탬프 배열 헤드)로 묶어 서로 다른 변수를 가진 많은 `mut` 인자 사이에서 제곱 비교가 발생하지 않는다.

---

## 3. 공유 소유권과 유일성 분석 (`src/own_alias.avo`)

### 3.1 분석의 목표

명세 §3 규칙 4에 따라 Avocet에서 힙 값의 대입·저장·복사는 객체를 공유하고, 변경 시에는 공유된 경로만 복사(COW)한다. 컴파일러가 **정적으로 유일 소유(참조 계수 == 1)** 임을 증명할 수 있는 변경 지점은 런타임 유일성 검사(`MakeUnique`)를 생략해 즉시 제자리 갱신할 수 있으며, 공유 가능성이 있는 변경 지점은 반드시 런타임 COW 검사를 거쳐야 한다.

### 3.2 공유 상태 격자 (`ShareState`)

각 힙 지역 변수(`OwnedHeap` 및 힙 타입 `MutPlace` 매개변수)에 대해 제어 흐름 지점마다 다음 격자를 추적한다.

| 상태 | 의미 | 합류(`join`) |
| --- | --- | --- |
| `Bottom` | 미도달·스칼라·미초기화 | 항등원 (`join(Bottom, x) = x`) |
| `Unique` | 정적으로 이 지역이 해당 힙 객체의 유일한 소유 참조임(`rc == 1` 보장) | `join(Unique, Unique) = Unique` |
| `MayShare` | 다른 지역·컨테이너·매개변수·호출자와 힙 객체를 공유할 수 있음(`rc >= 1`) | `join(_, MayShare) = MayShare` |

스칼라 타입(`ScalarCopy`)은 힙 참조 계수와 COW가 없으므로 추적 대상에서 제외한다.

### 3.3 건전성 규칙 (전이 함수)

공유 분석은 **보수적으로 건전(sound)** 해야 한다. 즉 실제로 공유된 값을 `Unique`로 오판하면 안 되며, 반대로 불확실한 경우 `MayShare`로 근사한다.

1. **진입 상태:**
   - `BorrowedParam`: `MayShare` (호출자가 소유 참조 유지).
   - 힙 타입 `MutPlace` 매개변수: `MayShare` (호출자의 다른 바인딩과 공유 중일 수 있음).
   - 비-매개변수 `OwnedHeap`: `Bottom` (초기화 전).
2. **생성·재초기화 (`→ Unique`):**
   - `StorageLive(v)` / `StorageDead(v)`: `Bottom`.
   - `Assign(v, rv)` (투영 없는 전체 대입)에서 `rv`가 새 힙 객체를 할당하는 연산(`Tuple`, `List`, `Map`, `Struct`, `Enum`, `Some`, `Ok`, `Err`, `Interpolate`, 문자열 `+`): `v → Unique`.
     - 단, `rv` 내부 피연산자 중 `Copy(src)`(비-스칼라, 투영 없음)가 있으면 `src`의 힙 객체가 새 컨테이너와 공유되므로 **`src → MayShare`** 로 승격한다.
   - 새 힙 객체를 할당하는 내장 호출(`str.*` 변환, `list.slice`/`concat`/`reversed`/`sorted`/`join`/`enumerate`, `map.keys`/`enumerate`, `to_str`/`to_fixed`)의 전체 대입 결과: `dst → Unique`.
   - `MakeUnique(place)`: 루트 지역 `→ Unique`.
3. **이동 이전 (`v = move(u)`):**
   - 투영 없는 `Move(u)`는 소유권을 그대로 이전하므로 `v`는 직전 `u`의 공유 상태를 정확히 계승한다(`u`가 `Unique`이면 `v`도 `Unique`, `u`가 `MayShare`이면 `v`도 `MayShare`).
4. **공유 발생 (`→ MayShare`):**
   - `Assign(v, Use(Constant))` (문자열 리터럴 등 정적 상수): `v → MayShare`.
   - `Assign(v, Use(Copy(src)))`: 전체 `src`면 **`src → MayShare` 및 `v → MayShare`**. 투영 `Copy(src.f)`/`Copy(src[i])`면 컨테이너와 자식이 공유되므로 `v → MayShare`.
   - `Dup(place)`: 루트 지역 `→ MayShare`.
   - **호출의 `Borrow(src)` 인자:** Avocet에는 가변 전역 변수가 없고 클로저도 불변 바인딩만 캡처한다(명세 §3 규칙 6). 따라서 반환 타입이 스칼라(`ScalarCopy`)이고 `mut` 인자가 없는 호출(예: `println(xs)`, `sum(xs)`)에 `Borrow(src)`로 전달된 값은 호출 종료 시 새 소유 참조를 남길 수 없어 `Unique`를 유지한다. 반대로 **힙 타입을 반환하거나 `mut` 인자가 있는 사용자/간접 호출**(예: `let ys = id(xs)`)이나 컨테이너 원소를 꺼내는 내장 호출에 `Borrow(src)`로 전달되면 피호출자가 `Dup`으로 참조를 탈출시킬 수 있으므로 **`src → MayShare`** 로 승격한다.
   - **사용자/간접 호출의 `MutPlace` 인자:** 투영 없는 `f(mut x)` 호출 이후에는 피호출자가 공유 값을 `x`에 대입했을 수 있으므로 `x → MayShare`.
   - **사용자/간접 호출 및 원소 추출 내장 호출의 힙 반환값:** 피호출자가 공유 값을 반환할 수 있으므로 `dst → MayShare`.
5. **변경 지점(`MutationSite`) 분류와 갱신 후 상태:**
   - **투영 대입 (`v.f = ...`, `v[i] = ...`, `v.a.b = ...`):**
     - 반드시 **우변(`rv`) 피연산자의 공유 승격을 먼저 적용**한 뒤 목적지 루트 `v`의 상태를 판정한다. 따라서 `a.next = Some(a)`에서는 우변 `Some(copy(a))`가 `a`를 `MayShare`로 승격시킨 직후 쓰기를 판정해 `CheckCowPath`로 분류한다(명세 §3 규칙 5 비순환 COW 보장).
     - **깊이 1(`projection_depth == 1`)이고 `v == Unique`** 일 때만 **`CowRequirement.SkipRootCow`** (루트 컨테이너의 `rc == 1`이 보장되어 COW 검사 생략 가능).
     - `v == MayShare`이거나 **깊이 2 이상(`projection_depth >= 2`, 예: `r.tl.x = 1`, `grid[0][0] = 1`)** 이면 중간 힙 컨테이너가 외부와 공유될 수 있으므로 **`CowRequirement.CheckCowPath`** 로 분류한다.
     - 투영 대입이 트랩 없이 완료되면 Week 14가 삽입할 COW가 루트 `v`를 유일하게 만들므로 이후 `v → Unique`.
   - **가변 내장 메서드 (`list.push`, `list.insert`, `list.pop`, `list.remove`, `list.clear`, `map.remove`):**
     - **깊이 0(`projection_depth == 0`, 즉 `xs.push(...)`)이고 `xs == Unique`** 일 때만 **`CowRequirement.SkipRootCow`**.
     - `xs == MayShare`이거나 **깊이 1 이상(`s.xs.push(...)`, `grid[0].push(...)`)** 이면 자식 컨테이너가 공유될 수 있으므로 **`CowRequirement.CheckCowPath`**.
     - 갱신 후 상태: 무조건 구조를 변경하는 `list.push`·`list.insert`는 깊이 0에서 `xs → Unique`. 빈 컨테이너/없는 키에서 무동작(no-op)일 수 있는 `list.pop`·`list.remove`·`list.clear`·`map.remove`는 `MayShare`를 해제하지 않고 유지한다.
   - **사용자/간접 호출의 투영 `MutPlace` 인자 (`swap(xs[0], xs[1])`, `inc(p.x)`):**
     - 호출자 writeback이 컨테이너 `xs`/`p`를 변경하므로 `MutationKind.MutCallArg`로 기록한다(`projection_depth == 1 && root == Unique`일 때만 `SkipRootCow`, 그 외 `CheckCowPath`). 호출 후 `MayShare`는 보수적으로 유지한다.

### 3.4 선형 시간 알고리즘 (비트 병렬 + 희소 작업 목록)

`src/own_alias.avo`는 `src/own_borrow.avo`가 본문마다 한 번 생성한 CFG(`BorrowCfg`: 도달 가능성, 인접 리스트, RPO 순서)를 그대로 공유한다.

1. 블록별 1회 선형 순회로 각 블록의 기호적 전이 요약(`SYM_SHARE`, `SYM_UNIQUE`, `SYM_FROM(u)`), 교차 블록 `Move` 간선 `(b, u -> v)`, 및 생존성용 `ue_gen`/`def_kill`을 수집한다.
2. 단일 블록에서만 쓰이는 지역은 CFG 고정점 계산에서 완전히 제외한다.
3. 교차 블록 지역은 최대 64개씩 묶어 비트 병렬 역방향 RPO 생존 분석으로 전파 범위를 제한한 뒤, RPO 작업 목록으로 `MayShare` 비트(단조 `0 → 1`)를 전파한다.
4. 묶음 경계를 넘는 `v = move(u)` 간선이 있을 때만 묶음별 비트 상태를 유지하고 해당 간선이 `0 → 1`로 발화한 블록만 대상 묶음의 작업 목록에 재등록한다. 각 `(블록, 지역)` 비트는 최대 한 번만 `0 → 1`로 바뀌므로 전체 계산량은 입력 크기와 블록·간선·배치 수에 비례한다.
5. 마지막으로 도달 가능한 블록을 한 번 선형 시뮬레이션해 모든 `MutationSite`를 결정적 순서로 생성한다.

---

## 4. 참조 계수(RC) 및 COW와의 책임 경계 [W13-04]

L6 소유권 파이프라인과 런타임 사이의 책임은 다음과 같이 엄격히 분리된다.

| 단계 / 계층 | 책임 | 입력 → 출력 | 하지 않는 일 |
| --- | --- | --- | --- |
| **Week 11 (`src/own.avo`)** | 소유권 분류(`ScalarCopy`/`OwnedHeap`/`BorrowedParam`/`MutPlace`), 마지막 사용 `Move` 승격, 읽기 전용 `Borrow` 표시, 4비트 합류 상태 불변식 검사 | 검증된 MIR → 표시된 MIR + 내부 불변식 검증 | 사용자 `E2041` 진단, 공유·유일성 분석, `Dup`/`Drop`/`MakeUnique` 삽입 |
| **Week 12 (`src/own_borrow.avo`, `src/verify.avo` M-06)** | `StorageLive`/`StorageDead` 범위 검증, 빌림 영역(`BorrowRegion`) 수집, 종료 간선별 해제 계획(`ReleasePlan`) 생성 | 표시된 MIR → `BorrowRegion` + `ReleasePlan` | MIR 문장 변형(`Drop` 삽입) |
| **Week 13 (`src/check_safety.avo`, `src/own_alias.avo`)** | ① HIR·MIR 배타적 가변 별칭 검사(`E2041`), ② CFG 기반 공유·유일성 분석(`ShareState`) 및 힙 변경 지점 COW 요구 분류(`MutationSite`: `SkipRootCow` / `CheckCowPath`) | HIR / 표시된 MIR + 공유 CFG → `E2041` 진단 + `AliasAnalysis` (`MutationSite` 목록) | **MIR을 변형하지 않음.** `Dup`/`Drop`/`MakeUnique` 삽입, 런타임 RC 증감·복사 수행 |
| **Week 14 (RC/COW 삽입 패스, 예정)** | `ReleasePlan`, `Copy`/`Move`/`Borrow`, `MutationSite`를 소비해 실제 `Dup`, `Drop`, `MakeUnique` 문장을 MIR에 삽입하고 비대칭 분기 `Drop`을 보충 | 표시된 MIR + `ReleasePlan` + `AliasAnalysis` → RC/COW가 명시된 MIR | 정적 별칭 거부 규칙 재정의, 런타임 메모리 할당 구현 |
| **Phase 4 / 6 런타임 (`avo_rt.c`, 예정)** | 힙 객체 헤더의 참조 계수 증감, `MakeUnique` 시 `rc > 1`이면 1단계 얕은 복사 + 자식 `rc++`, `rc == 1`이면 제자리 갱신(FBIP), `rc == 0` 시 재귀 해제 | C11 코드 생성 호출 → 실행 시 독립 값 의미론 보장 | 컴파일 타임 `E2041` 검사 |

### 핵심 경계 불변식

1. **정확성은 `E2041` + 런타임 COW가 보장한다:** Week 13의 `SkipRootCow` 판정은 정적으로 `rc == 1`이 증명된 경우에만 발행되는 보수적 최적화 근거다. 분기 한쪽에서만 공유된 값, `mut` 매개변수, 함수 반환값, 깊이 2 이상 중첩 컨테이너는 모두 `CheckCowPath`로 분류되어 Week 14의 `MakeUnique`와 런타임 참조 계수 검사에 위임된다.
2. **상호 의존 순서:** `own.mark_program`(Week 11)이 먼저 `Move`/`Copy`/`Borrow`를 확정한 뒤 `own_alias`가 실행되므로, 마지막 사용 `Move`로 소유권을 독점 이전받은 지역(`let mut b = a; b.push(1)`)은 불필요한 `MayShare` 없이 `SkipRootCow`로 판정된다. 반대로 공유 `Copy`가 남아 있는 지역(`let b = a; a.push(1)`)은 정확히 `CheckCowPath`로 판정된다.
3. **비순환 객체 그래프 보존:** `a.next = Some(a)`와 같은 자기 참조 대입은 Week 11의 역방향 생존 분석이 우변 `a`를 `Copy`로 유지하고, Week 13의 공유 분석이 우변 `Copy(a)`를 쓰기 판정 전에 적용해 `CheckCowPath`로 분류함으로써 Week 14/런타임의 COW가 항상 루트 `a`를 복사해 순환을 원천 차단하도록 연결된다.

---

## 5. 미지원·후속 범위 경계

- `match`, `?`, 사용자 `impl`/`trait` 메서드의 MIR lowering은 후속 주차 범위이므로 현재 `E4017`이다. 단, HIR 단계(`avo check`)는 이 구문들에 대해서도 `E2041`을 완전 검사한다.
- 계약 절(`requires`/`ensures`)과 `defer`, `async`/`task.scope`, `View`/`MutRef` 기반 `E2043` 탈출 검사는 각각 Week 15 및 Phase 6·8 범위다.
- `avo own` 출력은 `mutation-site ...` 줄을 추가해 각 힙 변경 지점의 `unique`/`may-share` 상태와 `skip-root-cow`/`check-cow-path` 판정을 결정적으로 노출하며, Week 14가 `MutationSite` 구조체를 직접 소비한다.
- 허용·거부 및 실행 동등성은 `tests/check/aliasing_nested_branches_calls.avo`, `tests/check/aliasing_contexts_and_generics.avo`, `tests/check/modules/aliasing_cross.avo`, `tests/check/aliasing_spec_soundness.avo`, `tests/own/aliasing_and_sharing.avo`, `tests/run/83_*`–`86_*`와 `scripts/compare-check.mjs`, `scripts/check-own.mjs`, `scripts/compare-run.mjs`, `scripts/check-scale.mjs`로 검증한다.
