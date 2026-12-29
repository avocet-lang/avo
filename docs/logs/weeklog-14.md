# Week 14 개발 로그

- **주차**: 14
- **관련 작업 계획**: [Week 14](../weekplan/weekplan-14.md)
- **결과**: 완료 (Linux 기준; Windows 미검증, C11 백엔드·런타임 기반 ASan/UBSan은 Phase 4/6 범위)

## 수행한 작업

- (W14-01) [RC와 COW 변환 계약 및 구현](../design/rc-cow.md)을 확정하고, 두 위치 `Dup`(`dup _dst = _src`) MIR 표현(`src/mir.avo`, `src/verify.avo`, `src/own.avo`, `src/own_borrow.avo`, `src/own_alias.avo`)과 입력 불변 RC 삽입 패스 `src/own_rc.avo` (`insert_rc`)를 구현했다.
  - 소유 소비 위치의 힙 `Copy`를 `Dup` + `Move`로, 비소비 읽기의 힙 `Copy`를 `Borrow`로 낮추고, 스칼라 타입에는 RC 명령을 넣지 않는다.
  - 덮어쓰기 `Drop`(자기 대입 `x = x` 및 우변 평가 순서 보존), 스코프 마커 없는 임시 지역의 마지막 사용 즉시 `Drop`, lowering의 공유 `StorageDead` 접미사를 활용한 단일 `Drop` 공유(`exit_cleanup_product` 복제 없음), 비대칭 간선 `Drop` 및 `Branch`/`Switch` 임계 간선 분할을 구현했다.
  - CLI `avo rc <file>`을 `src/main.avo`에 연결했다.
- (W14-02) `src/own_rc.avo`에 `MakeUnique` 삽입을 구현했다. `own_alias`의 `MutationSite`를 O(1) 인덱싱해 `SkipRootCow`는 생략하고, `CheckCowPath` 지점(`ProjectedAssign` 부모 경로, `MutBuiltinMethod` 대상 경로, 투영 `MutCallArg` 부모 경로)에 평가 순서와 경계·키 트랩 시점을 보존하며 `MakeUnique`를 삽입한다. `src/interp_val.avo`와 `src/interp.avo`는 전체 지역 및 중첩 투영 경로(리스트·맵·튜플·구조체·페이로드 enum/Optional/Result)의 한 단계 `MakeUnique`를 지원한다.
- (W14-03) `src/interp_val.avo`에 세대 번호(`gen`)와 활성 객체 수(`live_objects`) 추적을 추가하고, `src/interp.avo`에 명시적 RC 검사 모드(`rc_checked_options()`, `avo interp --rc [--test]`)를 구현했다.
  - 암묵적 임시 정리와 암묵적 COW 복사를 끄고, (1) 누수(반환·덮어쓰기·`StorageLive`/`StorageDead`·종료 시 `live_objects != 0`), (2) 이중 `Drop`, (3) 해제 후 사용(슬롯 재사용 뒤 `gen` 불일치 포함), (4) 공유 객체(`rc > 1`)의 제자리 변경(투영 대입·변경 내장 메서드·투영 `mut` 인자)을 모두 즉시 검출한다.
  - `tests/run/87_*`..`103_*` (17건)을 포함한 전체 `tests/run/*.avo`(103/103)와 변환 가능한 `tests/ui/pass/*.avo`(96/96, 인라인 테스트 76/76)를 `avo interp --rc`로 실행해 기준 컴파일러와 비교했고, 반복문 내 고유 리스트 갱신 `list_cow_copies == 0`과 `for` 스냅샷 `list_cow_copies == 1`도 검증했다.
- (W14-04) `src/own_rc_verify.avo` (`verify_rc_program`)를 구현하고 `avo rc`와 `avo interp --rc` 파이프라인에 연결했다.
  - 구조(`RC-STRUCT-01`), RC 명령 타입·위치·투영·빌림 매개변수 제약(`RC-PLACE-01`, `RC-TYPE-01`, `RC-DUP-01`, `RC-DROP-01`, `RC-UNIQUE-01`), 미변환 힙 `Copy`(`RC-COPY-01`), 비트 병렬 전방 분석 기반 모든 CFG 경로의 소유권 균형(`RC-BALANCE-JOIN-01`, `RC-LEAK-RETURN-01`, `RC-MUT-RETURN-01`), 문장별 수명 시뮬레이션(`RC-USE-01`, `RC-MOVE-01`, `RC-BORROW-01`, `RC-DOUBLE-MOVE-01`, `RC-DOUBLE-DROP-01`, `RC-OVERWRITE-01`, `RC-STORAGE-01`), 변환 후 `own_alias` 기반 `MakeUnique` 전제 조건(`RC-UNIQUE-MISSING-01`), M-06 스토리지 스코프(`RC-SCOPE-01`)를 검사한다.
  - 모든 오류 클래스를 손으로 만든 손상 MIR 인라인 테스트로 검증했다.
- (W14-05) `scripts/check-own.mjs`, `scripts/compare-run.mjs`, `scripts/check-scale.mjs`(RC 변환·검증 9개 벤치마크 포함 총 81축)를 갱신하고, [RC·COW 변환 계약 및 구현](../design/rc-cow.md), [추적표](../design/traceability.md), [일정](../schedule.md), `README.md`, 이 로그를 최종 상태로 갱신했다.

## 검증

Linux에서 `AVOCET_RT_DIR="$PWD/.avocet/week03-pinned-40cfdff/target-linux-opt/debug"`, `AVOCET_BIN="$AVOCET_RT_DIR/avocet"`, `ulimit -v 8000000`으로 실행했다.

| 대상 | 명령 | 결과 |
| --- | --- | --- |
| 빌드·인라인 | `timeout 180 "$AVOCET_BIN" test`, `timeout 180 "$AVOCET_BIN" build -o target-linux/debug/avo` | **176/176 통과**, `target-linux/debug/avo` 빌드 성공 |
| 어휘·구문 | `timeout 600 node scripts/compare-lex.mjs --no-build --jobs 4`, `timeout 600 node scripts/compare-parse.mjs --no-build --jobs 4` | 어휘 정상 222/222·오류 32/32; 구문 정상 309/309·오류 32/32 |
| 정적 진단 | `timeout 600 node scripts/compare-check.mjs --no-build --jobs 4` | self-check 통과, 285/337 일치, 미지원 48, 알려진 차이 4, 미기록 차이 0 |
| MIR | `timeout 600 node scripts/check-mir.mjs --no-build --jobs 4` | 골든 15, 오류 3, 실패 0; 변환 96, 미지원 128, 기준과 같은 거부 5 |
| 소유권·RC | `timeout 600 node scripts/check-own.mjs --no-build --jobs 4` | 골든 5/5, `tests/run` 전/후/RC 103/103(`dup=767, drop=2352, make_unique=122`), `tests/ui/pass` 변환 96/96 전/후/RC 실행 동등성 일치, 오류 0 |
| RC 검사 실행 | `timeout 600 node scripts/compare-run.mjs --no-build --jobs 4` | `avo interp --rc`로 `tests/run` 103/103 일치, UI 인라인 테스트 76/76 일치(미지원 100, 알려진 차이 2, 불일치 0) |
| 규모 (선형성) | `timeout 900 node scripts/check-scale.mjs --no-build --verbose` | **81/81 축 통과** (제한 7.0배): `exit_cleanup_product/rc` 6.2배, `rc_dup_drop_chain/rc` 5.0배, `rc_cow_mutations/rc` 5.0배, `rc_branch_asymmetric_drops/rc` 6.3배, `rc_loop_cow_snapshots/rc` 5.2배, `loop_move_reassign/rc` 5.1배, `loop_return_fixed_live/rc` 5.8배, `loop_live_fixed_returns/rc` 5.6배, `branch_chain_moves/rc` 5.5배 |
| 적대적 탐침 | 비대칭 분기/자기 대입/중첩 조기 반환, 구조체·맵·리스트·튜플 다단 COW + 투영 `mut` 호출, `mut`+값 별칭 및 재귀 `mut`, 단락 `and`/`or`/`??`/`Result` 4종 프로그램을 `avo rc`·`avo interp --rc`와 기준 `avocet run` 비교 | 4/4 `verify_rc_program` 통과, `avo interp --rc` 누수·오류 0, stdout 바이트 일치 |
| 모듈 크기 | `wc -l src/*.avo` | 최대 모듈 `src/check_expr.avo` 3,799줄(`own_rc.avo` 1,897줄, `own_rc_verify.avo` 1,352줄) — 5,000줄 제한 준수 |

## 결정과 문제 해결

- **이중 위치 `Dup` 설계**: `MirStatement`에 새 필드를 늘리지 않고 `Dup.place`를 투영 없는 새 소유 지역으로, `Dup.value`를 원본 `place` ID로 정의해 기존 MIR 풀 구조와 호환되면서도 투영 경로 복사·연속 지역 범위·검증 단순성을 모두 확보했다.
- **`own_alias`의 `Drop` 생존 연장 해소**: 변환 후 검증(`own_rc_verify`)이 `own_alias.analyze_body_sharing`을 실행할 때 `Drop`이 `sh_note_use`로 기록되어, 장기 생존 변수가 많은 `rc_loop_cow_snapshots/rc`에서 `MayShare` 생존 구간이 함수 끝 `StorageDead` 블록까지 늘어나 7.6배(O(N²))가 되는 문제가 있었다. `Drop`은 공유 상태를 관찰하는 읽기가 아니라 값 소멸(`sh_note_whole_def` + `SYM_UNIQUE`)임을 정확히 반영해 5.2배(O(N))로 해소했다.
- **`remediation_r2_memory.avo` 단계 한도 비교**: 명시적 `Dup`/`Drop` 추가로 동일 50,000,000 단계 한도 도달 줄 번호만 달라지는 알려진 무한 반복 테스트에 대해 `scripts/check-own.mjs`가 단계 한도 종료 동등성을 허용하도록 조정했다.

## 후속 단계 범위 및 미검증 항목

- **Windows 환경**: 현재 Linux 호스트에서만 빌드·테스트했으므로 Windows 실행 검증은 미검증 상태다.
- **C11 백엔드·런타임 및 GCC ASan/UBSan**: Phase 3(MIR·인터프리터) 단계에는 C11 코드 생성기와 C 런타임이 아직 없으며, 해당 구현과 ASan/UBSan 검증은 Phase 4(Memory)·Phase 6(Interoperability) 범위다.
- **미구현 언어 구문 lowering**: `match`, `?`, 맵/문자열 `for`, 사용자 메서드·트레이트·클로저·`Pool`/`Id`·계약·`defer`·비동기·FFI의 MIR lowering은 후속 주차 대상이다.
