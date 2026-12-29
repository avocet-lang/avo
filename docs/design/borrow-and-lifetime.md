# 빌림과 생명주기: 설계와 구현 계약

- **상태**: 채택 (Week 12 구현·검증 완료; MIR `StorageLive`/`StorageDead` 스코프 마커, M-06 범위 검증기, 호출·재빌림·반복 빌림 영역 분석, `E2041` 진단 연결, Week 14/18 소비용 `ReleasePlan` 구조)
- **기준**: [명세 §3](../spec.md#3-memory-model--aliasing-rules-mvs--perceus), [RFC-0001](../rfcs/0001-compiler-architecture.md), [소유권 모델](ownership-model.md).
- **구현 모듈**: `src/mir.avo`, `src/lower.avo`, `src/verify.avo`, `src/own.avo`, `src/own_borrow.avo`, `src/check_safety.avo`, `src/check_expr.avo`, `src/interp.avo`, `src/main.avo`

---

## 1. 표면 언어의 빌림·스냅샷·수명 의미

1. **일반 매개변수와 `mut` 매개변수:**
   - 일반 매개변수는 무복사 읽기 전용 빌림이며, 값을 저장하거나 반환할 때 언어의 값 의미론(공유 + COW)을 보존한다. 같은 호출에서 일반 인자와 `mut` 인자에 같은 바인딩을 써도 일반 인자는 평가 시점의 스냅샷이다.
   - `mut` 인자는 변경 가능한 지역 또는 그 필드·튜플 원소·리스트 원소·맵 항목이다. 수신자와 인덱스는 인자 순서로 한 번 평가하며, 위치 검사와 호출은 나머지 인자 평가 이후다. 불변 위치 변경은 `E2042`다.
2. **수신자와 `match` scrutinee:**
   - 일반 수신자는 읽기 전용 값이고 `mut self` 수신자는 변경 위치다. 일반 인자가 수신자의 일부를 읽어도 평가 시점 스냅샷을 유지한다(기준 컴파일러와 `tests/check/lifetime_receiver_snapshot.avo`로 대조).
   - `match`의 scrutinee는 한 번 평가한 값이며 갈래 바인딩은 논리적 사본이다(`tests/check/lifetime_match_snapshot.avo` 대조). 사용자 메서드와 `match`의 MIR lowering은 후속 범위(`E4017`)다.
3. **배타적 가변 접근(`E2041`):**
   - 단일 호출에서 두 `mut` 인자(또는 `mut self` 수신자와 `mut` 인자)가 겹치는 위치를 가리키면 `E2041`이다.
   - 같은 루트 지역의 전체 대 필드(`f(p, p.x)`), 동일 경로(`swap(x, x)`, `swap(xs[0], xs[0])`), 동적 인덱스(`swap(xs[i], xs[j])`, `swap(xs[0], xs[i])`)는 겹침으로 거부한다.
   - 서로 다른 구조체 필드·튜플 원소(`swap(pt.x, pt.y)`, `swap(ps[i].x, ps[j].y)`), 구별되는 컴파일 타임 상수 인덱스·맵 키(`swap(xs[0], xs[1])`, `swap(xs[FIRST_IDX], xs[SECOND_IDX])`, `swap(m["a"], m["b"])`)는 분리된 위치로 허용한다.
   - 중첩 호출(`two(x, xs[bump(x)])`)은 안쪽 호출의 빌림 기간이 바깥 호출 시작 전에 끝나므로 허용하고, 바깥 호출의 `mut` 위치 자체가 겹치면(`two(xs[0], xs[bump(x)])`) 거부한다.
   - HIR 단계(`src/check_safety.avo` `check_hir_call_mut_borrows`)와 MIR 단계(`src/own_borrow.avo` `analyze_program`) 모두 같은 경로 겹침 규칙으로 `E2041` 진단을 생성한다.
4. **빌림 탈출(`E2043`)과 스코프 제한 타입(`E2044`/`E6010`):**
   - 표면 참조(`&T`, `&mut T`)는 저장 가능한 타입이 아니며, 일반 값의 반환·저장은 논리적 사본이다. `TaskHandle`·`TaskScope` 저장·반환 제한(`E2044`)과 `ffi.View`·`ffi.PinGuard` 저장 제한(`E6010`)은 `src/check_safety.avo`에서 임의 중첩 깊이와 제네릭 인스턴스화까지 검사한다. `ffi.View`/`PinGuard` 런타임 수명과 `task.scope` 실행, 일급 클로저의 `E2043` 탈출 검사는 각각 Phase 6·Phase 8 범위다.

---

## 2. MIR 어휘 스코프 마커와 범위 검증 (M-06)

1. **MIR 표현 (`src/mir.avo`):**
   - `StatementKind.StorageLive`와 `StatementKind.StorageDead`를 추가했다. 각 문장은 투영이 없는 비-매개변수 지역 `MirPlace`를 가리키며 `mir_dump`에 `storage_live _k` / `storage_dead _k`로 결정적으로 출력된다.
2. **어휘 스코프 lowering (`src/lower.avo`):**
   - `Lowerer`는 평탄한 스택(`scope_starts`, `scope_places`)으로 블록·`for` 반복 바인딩·인라인 람다 매개변수의 어휘 스코프를 추적한다.
   - `let`·`for`·인라인 람다 바인딩은 우변 평가가 끝난 뒤 `StorageLive` 직후 대입된다.
   - 블록 정상 종료 시 꼬리 식(또는 unit 결과)을 바깥 임시로 구체화한 뒤 선언의 역순으로 `StorageDead`를 방출한다.
   - `for` 바인딩은 본문 블록 진입 시 스코프를 열고 역간선·종료 분기 전에 `StorageDead`로 닫는다.
   - `return` 문·식은 반환 값을 임시에 평가한 뒤 모든 활성 스코프를 안쪽에서 바깥쪽, 선언의 역순으로 `StorageDead`로 닫고 `TerminatorKind.Return`을 방출한다.
   - `Trap` 종결자는 정상 종료 간선이 아니므로 스코프 정리를 방출하지 않는다.
3. **범위 밖 사용 검증기 (`src/verify.avo` M-06):**
   - 구조 검사: `StorageLive`/`StorageDead`가 투영 위치나 매개변수에 붙으면 거부한다.
   - 초기화 연계(M-04): `StorageLive`/`StorageDead`는 해당 지역의 초기화를 무효화한다.
   - 데이터 흐름 검사(`verify_storage_scopes`):
     - 단일 블록 바인딩은 문장 단위 선형 시뮬레이션으로 즉시 검증한다.
     - 루프·조기 반환 등 일반 다중 블록 바인딩은 64개 지역 단위 RPO 작업 목록 희소 데이터 흐름으로 `{DEAD, LIVE}` 집합을 계산한다.
     - `StorageLive` 이전·`StorageDead` 이후·일부 경로만 닫힌 합류 지점의 접근은 `"use of local outside its live storage scope"`, 활성 중 재시작은 `"storage live on already live local"`, 비활성 종료는 `"storage dead on inactive local"`, `Return` 시 활성 잔류는 `"local storage still live at return"`으로 거부한다.
4. **소유권·인터프리터 연동 (`src/own.avo`, `src/interp.avo`):**
   - `src/own.avo`는 `StorageLive`/`StorageDead`를 상태 초기화(`STATE_UNINIT`, `gu` 비트) 및 생존 종료로 처리해 스코프 경계를 넘는 이동·합류 불변식을 보존한다.
   - `src/interp.avo`는 `StorageDead` 실행 시 실제로 스택 슬롯의 힙 값을 해제하고 `Uninit`으로 되돌려 실행 중 조기 해제 결함을 동적으로 검증한다.

---

## 3. 빌림 영역 분석, 진단 연결 및 후속 해제 계획 (`src/own_borrow.avo`)

`own_borrow.analyze_program(p: mir.MirProgram) -> BorrowAnalysis`는 검증과 소유권 표시를 마친 MIR에서 다음을 한 번에 계산한다.

1. **빌림 영역 (`BorrowRegion`):**
   - `CallShared`(호출 값 인자·간접 피호출자 `Borrow`), `CallMutable`(호출 `mut` 위치 인자), `ReborrowMut`(`mut` 매개변수 또는 그 투영을 내부 호출에 다시 `mut`로 전달하는 중첩 재빌림), `EvalBorrow`(대입·투영 인덱스·종결자 평가 중 공유 빌림).
   - 각 항목은 본문·블록·문장·인자 번호·`MirPlace`·루트 지역·`scope_depth`(어휘 스코프 중첩 깊이)·`in_loop`(Tarjan SCC 기반 반복 소속 여부)·`parent_is_mut_param`·`span`을 보존한다.
   - 기존 `CallBorrow` 목록도 함께 유지해 `avo own`이 `call-borrow ...`로 출력한다.
2. **진단 연결 (`BorrowAnalysis.diagnostics`) 및 변경 지점 (`BorrowAnalysis.mutations`):**
   - 본문당 한 번 생성한 공유 CFG(`own_alias.MirCfg`)와 프로그램당 한 번 메모화한 `own_alias.ConstBodyCache`를 사용해 `own_alias.check_call_mut_conflicts`로 호출 내 `MutPlace` 겹침(`E2041`)을 검사하고, `own_alias.analyze_body_sharing`으로 힙 변경 지점의 COW 요구(`MutationSite`)를 수집한다([별칭과 공유](aliasing-and-sharing.md)).
   - `E2041` 진단이 있으면 `avo own`과 `avo interp --own`(`src/main.avo`)이 `diag.diag_render_all_files`로 출력하고 종료 코드 `1`을 반환한다.
   - `src/own.avo`는 같은 호출에서 공유 빌림 루트를 통째로 이동하는 MIR을 내부 오류 `MoveWhileBorrowed`로 계속 거부한다.
3. **해제 계획 (`ReleasePlan`, Week 14/18 소비용):**
   - `edges: [ReleaseEdge]`: 각 항목은 `(body, from_block, to_block, kind, locals_start, locals_len)`을 가진다. `to_block == -1`은 함수 반환 출구다. `ReleaseEdgeKind`는 `Return`, `ScopeExit`, `LoopBack`(DFS 역간선), `BranchExit` 네 가지다.
   - `edge_locals: [i64]`: 각 간선에서 해제해야 할 `OwnedHeap` 지역 ID의 평탄한 배열. 바인딩은 선언의 역순이며, 이미 `Move`/`Drop`된 지역, `Uninit` 경로가 섞인 비대칭 합류 지역, `ScalarCopy`, `BorrowedParam`, `MutPlace`는 제외한다.
   - `mid_block: [MidBlockRelease]`: 단일 기본 블록 중간에서 닫히는 인라인 블록(`{ let mut m = ... }`)의 `StorageDead` 해제 지점을 `(body, block, statement, local)`로 노출한다.
   - 트랩 없는 정상 종료 간선(`Return`, `Goto`, `Branch`, `Switch`)만 계획에 포함하며 `Trap`/`Unreachable`에는 간선을 생성하지 않는다. Avocet 문법에는 `break`가 없고 `?`는 현재 `E4017`이다(향후 `?` lowering이 조기 `Return`으로 내려가면 기존 `Return` 경로가 그대로 처리한다).
   - `avo own`은 `release-mid ...`와 `release-edge ...`로 계획을 결정적으로 출력한다.
   - **Week 14 미해결:** 각 조기 반환은 활성 지역의 `StorageDead`를 복제하므로 비용과 MIR 출력은 반환 수 × 활성 지역 수에 비례한다. 공유 정리 블록을 이용한 구조적 해결은 `Drop` 삽입을 결정하는 Week 14에서 다룬다. `exit_cleanup_product`는 실패 판정 없이 시간과 MIR 바이트 수를 관측한다.

---

## 4. 후속 주차 경계

- **Week 13 (별칭과 공유, 구현 완료):** [별칭과 공유](aliasing-and-sharing.md) 및 `src/own_alias.avo`에 경로 충돌 `E2041`과 비트 병렬 공유·유일성 분석(`MutationSite`)을 구현했다.
- **Week 14 (RC와 COW 계약):** `ReleasePlan`과 `MutationSite`를 소비해 실제 `Dup`·`Drop`·`MakeUnique` 문장을 MIR에 삽입하고, 비대칭 분기 `Drop` 보충 및 변환 전후 불변식을 검증한다.
- **Week 18+ / Phase 5–8:** `ReleasePlan`의 C11 코드 생성 연결, `match`/`?`/사용자 메서드 lowering의 빌림·해제 통합, FFI 뷰·태스크 스코프·일급 클로저의 `E2043`/`E2044`/`E6010` 런타임·탈출 검사.
- **미검증 환경:** Linux에서만 검증했으며 Windows 검증은 미수행이다.

스토리지 마커는 같은 지역의 장소 객체를 공유하며, 각 마커 문장은 자신의 발생 위치를 별도로 보존한다. 구조 검증은 같은 본문과 장소에서 성공한 마커 검증 결과를 재사용하고 실패는 각 문장에 대해 반복 보고한다.
