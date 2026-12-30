# RC와 COW 변환 계약 및 구현

- **상태**: MIR 변환과 C11 런타임 구현·검증 완료 (Linux 기준. Windows는 실행하지 못함)
- **관련 문서**: [RFC-0001](../rfcs/0001-compiler-architecture.md), [값 의미론](value-semantics.md), [소유권 모델](ownership-model.md), [빌림과 생명주기](borrow-and-lifetime.md), [별칭과 공유](aliasing-and-sharing.md), [RFC-0003](../rfcs/0003-runtime-memory.md), [RFC-0004](../rfcs/0004-value-descriptors.md)

## 개요와 모듈 구성

Week 14는 `own`·`own_borrow`·`own_alias`가 산출한 소유권·빌림·공유 분석을 실제 명시적 참조 계수(RC) 및 Copy-on-Write(COW) MIR로 낮추고, 변환 결과의 모든 제어 흐름 경로에서 소유권 균형과 변경 유일성을 정적·동적으로 검증한다.

- `src/ir/mir.avo`: 두 위치 형식의 `StatementKind.Dup` (`dup _dst = _src`; `place`는 투영 없는 소유 목적지 지역, `value`는 원본 `place` ID), `Drop`, `MakeUnique` 표현 및 결정적 덤프.
- `src/ownership/own_rc.avo`: 입력 `MirProgram`을 변경하지 않고 새 `MirProgram`을 생성하는 `insert_rc(p, borrow)` 패스.
- `src/ownership/own_rc_verify.avo`: 변환 후 MIR의 구조·명령 타입·피연산자 형태·모든 CFG 경로의 소유권 균형·`MakeUnique` 전제 조건·스토리지 스코프(M-06)를 검사하는 `verify_rc_program(p)`.
- `src/interpreter/interp_val.avo`, `src/interpreter/interp.avo`: 세대 번호(`gen`)와 활성 객체 수(`live_objects`)를 추적하는 RC 검사 모드(`rc_checked_options()`, `avo interp --rc [--test]`).
- `src/main.avo`: `avo rc <file>` (변환 + `verify_rc_program` + MIR 덤프)와 `avo interp --rc [--test] <file>` CLI.

## 소유권 계약과 MIR 표현

1. **4종 지역 책임**:
   - `ScalarCopy`: 힙 소유가 없는 타입에는 `Dup`·`Drop`·`MakeUnique`를 삽입하지 않는다.
   - `OwnedHeap`: 각 소유 참조는 정확히 한 번 `Move`로 소비되거나 `Drop`으로 해제된다.
   - `BorrowedParam`: 읽기 전용 빌림 매개변수는 `Drop`이나 `MakeUnique` 대상이 될 수 없으며, 소유 목적지로 넘길 때만 원본에서 `Dup`으로 새 소유 참조를 만든다.
   - `MutPlace`: 함수 진입 시 초기화된 소유 슬롯을 보유하며, 반환 시 모든 정상 경로에서 반드시 초기화된 상태를 유지해야 한다.
2. **이중 위치 `Dup` (`dup _dst = _src`)**:
   - `MirStatement`의 기존 5개 필드를 유지하면서 `Dup`의 `place`를 투영 없는 새 임시 목적지 지역으로, `value`를 원본 `place` ID(전체 지역 또는 투영 경로)로 사용한다.
   - 소유 소비 위치(대입 `Use`, 집합체/컬렉션/래퍼 구성, `list.push`/`list.insert` 원소 인자, `Return`)의 힙 `Copy`는 `dup _tmp = <src>` + `move(_tmp)`로 변환한다.
   - 비소비 읽기 위치(비교, `.len`, 인덱스/키, 일반 호출 값 인자, 분기/스위치 조건 등)의 힙 `Copy`는 계수 증가 없는 `Borrow`로 낮춘다.

## `src/ownership/own_rc.avo` 변환 규칙

1. **입력 불변성과 연속 ID 보존**: 본문별 `locals`와 `blocks`를 연속 구간으로 재구성하고, 새로 추가되는 임시 지역과 간선 분할 블록도 본문 범위에 맞춘다. 도달 불가 블록은 빈 `Unreachable` 블록으로 내보낸다.
2. **선형 시간 CFG 분석**:
   - `StorageLive`/`StorageDead`로 스코프가 완결되고 이동·해제가 없으며 시작 블록에서 초기화되는 지역은 별도 CFG 전파 없이 `StorageDead` 직전 단일 `Drop`으로 처리한다.
   - 그 외 교차 블록 소유 힙 지역은 64비트 워드 배치(최대 512지역/배치)와 2단계 비트셋 RPO 작업 목록으로 전방 `may-OWNED`/`may-NOT-OWNED`(비표시 임시 지역은 후방 `live_in`으로 제한)와 후방 `want_in`/`want_out`을 계산한다.
3. **`Drop` 배치와 공유 종료 정리**:
   - **덮어쓰기**: 전체 지역 대입·호출 결과 저장 전 기존 값이 소유 상태이면 `Drop`을 삽입한다. 자기 대입(`x = x`)과 우변/트랩 평가 순서를 보존하기 위해 우변이 대상 지역을 참조하면 먼저 임시 지역에 계산한 뒤 이전 값을 `Drop`하고 이동한다.
   - **스코프 종료 공유**: lowering이 영속 스택으로 공유한 `StorageDead` 접미사 블록에서는 진입 상태가 동일한 소유 지역에 대해 `StorageDead` 직전 단일 `Drop`만 배치해 코드 복제를 방지한다(`exit_cleanup_product/rc` 증가율 6.2배).
   - **비대칭 간선 분할**: 한 선행 경로에서만 소유 상태가 남아 합류점이나 후속 블록이 소유를 기대하지 않는 경우(`live_exit[cur] & ~want_in[succ]`), 해당 간선에만 `Drop` 블록을 생성하고 `Branch`/`Switch` 임계 간선을 분할한다.
   - **블록 내 임시 지역 즉시 해제**: 스코프 마커가 없는 임시 소유 힙 지역은 마지막 사용 직후 즉시 `Drop`하여 반복문 내 리스트/맵 갱신이 불필요한 COW 복사 없이 제자리에서 동작(`list_cow_copies == 0`)하게 한다.
4. **`MakeUnique` 배치**:
   - `own_alias`의 `MutationSite` 결과를 문장 ID 기준 O(1) 인덱스로 조회한다.
   - `CowRequirement.SkipRootCow`인 단일 깊이 변경은 `MakeUnique`를 생략하고, `CheckCowPath` 지점에는 평가 순서와 경계·키 검사 시점을 유지한 채 변경 직전에 `MakeUnique`를 삽입한다:
     - `ProjectedAssign`: 부모 경로 `parent(P)`에 `MakeUnique` (인덱스/키 평가는 기존 순서 유지)
     - `MutBuiltinMethod`: 대상 경로 `P`에 `MakeUnique`
     - `MutCallArg`: 투영된 `mut` 인자의 부모 경로 `parent(P)`에 `MakeUnique`

## `src/ownership/own_rc_verify.avo` 변환 후 검증기

`verify_rc_program(p)`는 다음 불변식을 모든 도달 가능 블록과 CFG 경로에서 검사한다.

- `RC-STRUCT-01`: `verify.verify_structural(p)` 통과
- `RC-PLACE-01`, `RC-TYPE-01`, `RC-DUP-01`, `RC-DROP-01`, `RC-UNIQUE-01`: `Dup`/`Drop`/`MakeUnique`의 위치·타입·투영·빌림 매개변수 제약
- `RC-COPY-01`: 소비 위치의 힙 피연산자는 `Move`/`Constant`만 허용, 비소비 위치의 미변환 힙 `Copy` 금지
- `RC-BALANCE-JOIN-01`, `RC-LEAK-RETURN-01`, `RC-MUT-RETURN-01`: 비트 병렬 전방 소유권 균형 분석으로 모든 합류점에서 소유/비소유 불일치 거부, 반환 시 소유 힙 지역 누수 거부, `mut` 매개변수 미초기화 반환 거부
- `RC-USE-01`, `RC-MOVE-01`, `RC-BORROW-01`, `RC-DOUBLE-MOVE-01`, `RC-DOUBLE-DROP-01`, `RC-OVERWRITE-01`, `RC-STORAGE-01`: 문장 단위 시뮬레이션으로 해제/이동 후 사용, 이중 이동, 이중 해제, `Drop` 없는 덮어쓰기 및 스토리지 경계 통과 거부
- `RC-UNIQUE-MISSING-01`: 변환 후 MIR에 `own_alias.analyze_body_sharing`을 다시 실행해 모든 변경 지점의 `MakeUnique` 전제 조건 충족 여부 확인(`own_alias`는 `Drop`을 공유 상태 관찰 사용이 아닌 값 소멸로 처리해 선형 시간 유지)
- `RC-SCOPE-01`: `verify.verify_storage_scopes_program(p)`로 M-06 스토리지 스코프 일관성 검증

## RC 검사 인터프리터 모드 (`--rc`)

`interp.rc_checked_options()` (`avo interp --rc [--test]`)는 일반 인터프리터의 암묵적 수명 정리와 암묵적 COW를 모두 비활성화하고 명시적 RC 명령만으로 프로그램을 실행한다.

1. **세대 기반 아레나 추적 (`src/interpreter/interp_val.avo`)**: 모든 힙 객체와 값 핸들에 단조 증가 세대 번호(`gen`)와 활성 객체 카운터(`live_objects`)를 유지해 슬롯 재사용 이후의 오래된 핸들 접근(해제 후 사용, UAF)과 이중 해제를 검출한다.
2. **명시적 RC 강제 (`src/interpreter/interp.avo`)**:
   - `build_temp_kills` 및 `StorageDead` 암묵적 해제를 비활성화하고, 소유 힙 지역이 `Drop` 없이 덮어써지거나 `StorageLive`/`StorageDead` 또는 `Return`에 도달하면 즉시 누수(`RC leak`) 오류를 보고한다.
   - 미변환 힙 `Copy`와 소비 위치 `Borrow`를 거부하며, 비소비 `Borrow`는 계수를 올리지 않고 원본 생존 여부만 확인한다.
   - 투영 대입, 변경 내장 메서드, 투영 `MutPlace` 인자는 암묵적 COW 복사를 금지하고 경로 상 모든 객체가 `rc == 1`인지 단언한다(`shared heap object` 오류).
   - 실행 종료 시 반환값과 상수 캐시를 해제한 뒤 `arena.live_objects == 0`을 단언한다.

## 런타임 계약

C11 런타임(`runtime/avo_value.c`, `avo_list.c`, `avo_map.c`, `avo_str.c`)은 위의 MIR 명령을 다음과 같이 실행한다.

| MIR | 런타임 | 동작 |
| --- | --- | --- |
| `Dup` | `avo_dup` | 참조를 하나 더한다. NULL과 정적 객체는 세지 않는다. |
| `Drop` | `avo_drop` | 참조를 하나 뺀다. 마지막이었으면 자식까지 해제한다. |
| `MakeUnique` | `avo_unique` | 호출자만 소유한 객체면 그대로 돌려준다. 아니면 객체 하나를 복제하고 원래 참조를 포기한다. |

### 참조 계수

- 계수는 64비트다. 참조 하나가 메모리 8바이트를 차지하므로 2^64개는 존재할 수 없다. 넘침 검사를 두지 않는다.
- 원자적이지 않다. 값이 스레드 경계를 넘는 기능은 Phase 8에서 다룬다.
- 정적 객체(`AVO_F_IMMORTAL`)는 소유자가 하나여도 유일하지 않다. 바꾸기 전에 항상 복제한다. 빈 문자열과 한 바이트 문자열은 런타임이 정적 객체로 하나씩만 둔다.

### 지연 해제

자식을 재귀로 해제하지 않고 작업 목록에 미룬다. 목록은 죽은 객체의 `rc` 자리로 이어지므로 할당이 없다. 백만 단계의 사슬도 스택을 쓰지 않는다. `avo_drop`이 돌아올 때는 목록이 비어 있다. 즉 해제를 다음 연산으로 미루지는 않는다. 한 객체는 자식의 참조를 모두 포기한 뒤에 해제된다. 형제 사이의 순서는 정하지 않는다. 소멸자가 없어 관찰할 수 없기 때문이다.

### 복제

`avo_unique`는 한 단계만 복제하고 자식은 공유한다. MIR의 `MakeUnique P`는 `P`의 바깥 객체부터 `P`까지 차례로 `avo_unique`를 부르는 것이다. 중첩된 장소 `a.b[i].c = v`를 바꾸면 경로에 있는 객체만 복제된다. 복제에 필요한 메모리를 모두 얻은 뒤에 계수를 바꾼다. 문자열은 바뀌지 않으므로 복제하지 않는다.

### 인자와 결과

런타임 함수의 객체 인자는 빌린 것이고, 돌려주는 객체는 호출자가 소유한다. 리스트에 넣는 원소와 맵에 넣는 값만 이동한다. 맵의 키는 빌려 쓰고, 새 항목을 만들 때만 참조를 더한다. 트랩이 나는 함수는 상태를 바꾸기 전에 검사한다.

### 맵

- 엔트리는 삽입 순서대로 빈틈없이 놓인다. 항목을 지우면 마지막 엔트리가 그 자리로 온다. 이 순서가 `for`, `keys()`, `enumerate()`의 순서이며 인터프리터와 같다. 해시 값과 무관하므로 실행마다 결과가 같다.
- 엔트리 뒤의 `u32` 색인은 엔트리 번호에 1을 더한 값을 담는다. 0은 빈칸이다. 크기는 용량의 두 배이고 용량은 8부터 두 배씩 커진다. 절반 이상이 항상 비어 있어 선형 탐사가 짧다.
- 삭제할 때 같은 묶음의 뒤쪽 색인을 당겨 빈틈을 메운다. 삭제 표시를 남기지 않으므로 삽입과 삭제를 되풀이해도 느려지지 않는다.
- 해시는 고정된 식이다. 악의적으로 고른 키로 충돌을 일으킬 수 있다. 외부 입력을 다루는 서버가 목표가 되면 다시 정한다.
- 항목은 2^31개까지다. 넘으면 메모리 부족으로 처리한다.

### 동등성과 순서

- `avo_equal`은 작업 목록으로 비교하므로 깊은 값에서 스택을 쓰지 않는다. 같은 객체라도 NaN이 들어 있으면 같지 않으므로 주소로 빠르게 판정하지 않는다. 문자열만 예외다.
- `sorted`는 안정 병합 정렬이고 부동소수점은 IEEE 754 `totalOrder`를 따른다. `min`·`max`는 `<`·`>`로 앞에서부터 고른다.

### 문자열

대소문자 변환, 공백, 어말 시그마 규칙은 유니코드 전체를 따른다. 표(`runtime/avo_unicode.h`)는 `scripts/gen-unicode.mjs`가 기준 컴파일러의 모든 문자에 대한 결과에서 만든다. 기준 구현은 유니코드 18이고 이 호스트의 다른 도구는 더 오래된 판이라 203자가 달랐다. 검색은 최악의 입력에서도 두 길이의 합에 비례한다.

## RC 제거와 FBIP

둘 다 구현하지 않는다. 관찰되는 결과를 바꾸지 않는 최적화이므로 다음 조건을 갖춘 뒤에만 추진한다.

| 조건 | RC 제거 (짝이 맞는 `Dup`·`Drop` 삭제) | FBIP (죽는 객체의 저장 공간 재사용) |
| --- | --- | --- |
| 정확성 기준 | `Dup`한 원본이 구간 내내 살아 있고, 그 사이에 `MakeUnique`가 계수를 보지 않는다. 계수를 보는 지점이 있으면 복제 여부가 달라진다. | 재사용할 객체의 계수가 1이고 정적 객체가 아니며, 크기와 저장 종류가 같다. 재사용 뒤의 실패 경로에서도 옛 자식이 정확히 한 번 해제된다. |
| 검증기 | `own_rc_verify`가 변환 뒤에도 그대로 통과한다. | 재사용 토큰을 새 소유 상태로 추가하고, 모든 경로에서 쓰이거나 해제되는지 검사한다. |
| 시험 | 모든 실행 예제에서 켠 결과와 끈 결과의 출력과 남은 할당 수가 같다. | 왼쪽에 더해 할당 실패 주입에서 누수가 없다. |
| 근거 | 자기 컴파일 측정에서 계수 조작이 의미 있는 비율을 차지한다. | 같은 측정에서 할당이 의미 있는 비율을 차지한다. |

Week 29의 [자기 컴파일 측정](bootstrap-scope.md#자기-컴파일의-결과와-비용)에서 계수를 줄이는 함수가 실행 시간의 약 35%를 차지했고, 11억 번의 호출 중 객체를 실제로 해제한 것은 2천만 번이었다. RC 제거의 근거는 갖춰졌다. 객체의 할당은 2천만 번으로 계수 조작보다 훨씬 적어 FBIP는 우선하지 않는다. 최적화는 부트스트랩 판정이 끝난 뒤에 계획한다.

## 검증 결과와 후속 범위

- Linux에서 `avocet test` 176/176 통과, `check-own.mjs` (`tests/run` 103/103 + `tests/ui/pass` 96/96에서 `avo rc` 및 `avo interp --rc` 동등성 확인, `dup=767, drop=2352, make_unique=122`), `compare-run.mjs` (`avo interp --rc`로 `tests/run` 103/103 및 UI 인라인 테스트 76건 일치), `check-scale.mjs` 81개 축 전부 통과(RC 축 9개 포함, 최대 증가율 6.3배 < 제한 7.0배).
- 런타임은 `runtime/tests/collections.c`, `strings.c`, `value.c`를 GCC `-O2`, 검사 빌드, ASan·UBSan·LSan, clang `-O2`에서 실행해 확인했다. 맵은 무작위 연산 60,000회를 단순 배열 모형과 비교했다. 모든 실행 예제의 타입은 `scripts/check-release.mjs`가 복제와 비교까지 확인한다. 계수 누락, 해제 누락, 색인 손상, 불안정 정렬 등 결함 8개를 하나씩 넣었을 때 모두 검출됐다.
- 생성된 프로그램이 이 런타임을 부르는 경로는 `scripts/compare-native.mjs`가 검증한다. Windows에서는 실행하지 못했다.
