# Avo

Avo는 Avocet 언어로 작성하는 Avocet 컴파일러 프로젝트입니다. 목표는 기존 Rust 구현으로 Avo를 빌드하고, 이후 Avo가 자신의 소스 코드를 컴파일하는 셀프 호스팅을 달성하는 것입니다.

| 구현 | 소스 위치 | 실행 파일 |
| --- | --- | --- |
| Rust로 작성한 기존 Avocet 컴파일러 | `../avocet` | `avocet` |
| Avocet으로 작성하는 이 프로젝트의 컴파일러 | 이 저장소 | `avo` |

## 현재 상태

Phase 2(Week 08–10)를 완료하고 Phase 3의 Week 11 소유권 분석, Week 12 빌림·생명주기·스코프·해제 계획, Week 13 별칭 충돌(`E2041`)·공유 값 유일성 분석, Week 14 명시적 RC(`Dup`/`Drop`)·COW(`MakeUnique`) MIR 삽입·경로별 소유권 균형 검증·RC 검사 인터프리터까지 마쳤습니다. Week 15에서는 일급 클로저 캡처·간접 호출과 보수적 탈출 분류를 구현하고 태스크 실행은 미지원으로 거부합니다. Week 16에서는 두 x86-64 대상의 값 슬롯과 힙 객체 배치를 계산하고 C 컴파일러로 대조합니다([값 레이아웃 설계](docs/design/value-layout.md)). Week 17부터 새 C11 런타임(`runtime/`)을 만들고 있으며 C 백엔드는 아직 없습니다. Week 07부터의 결과는 Linux에서만 검증했습니다. 현재 구현된 범위는 다음과 같습니다.

- `src/source.avo`, `src/diag.avo`: 바이트 오프셋 기반 소스 위치, 줄·열(1-based Unicode scalar) 매핑, 진단 구조와 결정적 텍스트 출력
- `src/token.avo`, `src/lexer.avo`: Avocet 전체 어휘 문법(식별자·키워드·수치 리터럴·이스케이프·삼중 문자열·보간 중첩·중첩 블록/문서 주석·shebang·연산자·어휘 진단)을 처리하는 선형 시간 렉서
- `src/types.avo`, `docs/design/type-model.md`: 평탄한 배열 기반 인터닝 타입 표(SC-01), 동일성·분류 술어·`u64` 포함 정수 범위·표준 표시 이름
- `src/ast.avo`, `src/parser*.avo`: 전체 문법의 파서와 평탄한 배열 AST, 구문 진단과 오류 복구
- `src/ieee754.avo`: RFC-0001 자기 빌드 부분집합을 준수하는 순수 정수(`u64`/`i64`) 기반 IEEE 754 `f32`/`f64` 연산·비교·변환·파싱·Dragon4 최단/고정/과학 형식화 엔진
- `src/loader.avo`, `src/check*.avo`: 다중 모듈 적재, 이름·타입 분석, 제네릭·트레잇·`impl`, 가변성(`E2042`), 배타적 가변 별칭(`E2041`, 제네릭 트레이트 경계 `mut` 메서드·교차 모듈 상수·진법 정규화 포함), 패턴 완전성, 전체 스칼라 `const` 평가(`E3020`/`E3021`/`E3024`/`E3025`), 불변 리스트 정적 범위 검사(`E3023`), 알려진 0 범위 보폭 거부(`E4001`), 형식 지정자 검사(`E4016`)
- `src/hir.avo`: 타입이 확정된 HIR과 불변식 검증기
- `src/mir.avo`, `src/lower.avo`, `src/verify.avo`: 값 생성·초기화, 변수·중첩 place 대입, 복합 대입(명세 §5 순서), 일반/`mut` 인자 직접 호출, 반환, 인덱스 읽기/쓰기, `.len`, `if`/`else`·`while`·`match`·범위/리스트/맵/문자열 `for`·`?`·`and`/`or`·`??`/`unwrap_or`·`assert`([실행 순서](docs/design/execution-order.md)), 사용자 메서드와 트레이트 호출, 전체 내장 메서드(`str`/`[T]`/`{K: V}`/수치/`bool`/`Option`/`Result`/`std.math.sqrt`/`range.enumerate`), 인라인 람다/`FnRef` 컬렉션 어댑터, `defer`, `Pool<T>`/`Id<T>`([RFC-0005](docs/rfcs/0005-resources-and-pool-id.md)), 어휘 스코프 `StorageLive`/`StorageDead` 마커의 HIR → MIR 변환과 희소 데이터 흐름 MIR·스코프 검증기(M-01–M-06)
- `src/interp_val.avo`, `src/interp_ops.avo`, `src/interp_builtins.avo`, `src/interp.avo`: 세대 번호(`gen`)와 활성 객체 수(`live_objects`)를 추적하는 COW 평탄 아레나, 8종 정수 폭(`u64` 전 범위 포함)과 IEEE 754 `f32`/`f64` 연산·변환·형식화, 구조적 동등성(NaN 비반사성), 전체 내장 메서드, 트랩(`E3020`/`E3021`/`E3023`/`E3024`/`E3025`/`E3099`, 종료 코드 `101`), 단계·호출 깊이 제한(100,000 프레임) 및 명시적 RC 검사 모드(`--rc`: 누수·이중 해제·해제 후 사용·공유 객체 제자리 변경 검출)를 갖춘 MIR 참조 인터프리터
- `src/own.avo`, `src/own_alias.avo`, `src/own_borrow.avo`, `src/own_rc.avo`, `src/own_rc_verify.avo`, `src/own_escape.avo`, `src/own_test.avo`: 타입별 소유권 분류, 희소 CFG 생존 분석과 MIR `Copy`/`Move`/`Borrow` 표시, 이동 상태 불변식 검사, 공유 CFG(`MirCfg`)·메모화 상수 본문 평가(`ConstBodyCache`) 기반 MIR `E2041` 경로 충돌 분석, 비트 병렬 공유·유일성 분석 및 변경 지점 COW 분류(`MutationSite`), 호출·재빌림·반복 빌림 영역 분석, 해제 계획(`ReleasePlan`), 명시적 `Dup`/`Drop`/`MakeUnique` 삽입 패스(`own_rc.insert_rc`, 공유 종료 정리 및 비대칭 임계 간선 분할), 보수적 탈출 분류와 변환 후 모든 CFG 경로의 소유권 균형·유일성·스코프 검증기(`own_rc_verify.verify_rc_program`)
- `src/layout.avo`: 두 x86-64 대상의 값 슬롯·객체·필드·태그·리스트 stride·맵 엔트리·클로저 캡처 레이아웃 계산
- `src/release.avo`: 타입별 값 기술자와 해제 지점 계산, C 표 출력([RFC-0004](docs/rfcs/0004-value-descriptors.md))
- `runtime/avo_rt.h`, `runtime/*.c`: 할당과 트랩([RFC-0003](docs/rfcs/0003-runtime-memory.md)), 참조 계수와 COW, 리스트·맵·문자열·pool 연산([RC와 COW](docs/design/rc-cow.md#런타임-계약))을 맡는 C11 런타임
- `src/main.avo`: `avo lex|parse|check|hir|mir|own|rc|escape|layout|release-plan|interp [--own|--rc] [--test] <file>` CLI
- `src/driver.avo`: 컴파일 단계를 순서대로 실행하고 진단을 출력

`std.math.sqrt` 외 표준 라이브러리, 계약, 비동기, FFI는 MIR/인터프리터에서 `E4017`로 거부합니다. 네이티브 실행 파일 빌드와 C11 코드 생성·런타임(Phase 4/6), 셀프 호스팅은 미구현입니다. `Avocet.toml`의 패키지 버전은 컴파일러 기능의 완성을 뜻하지 않습니다.

## 시작하기

고정된 기준 커밋으로 빌드한 기존 Rust 구현의 `avocet` 실행 파일이 필요합니다. 설치와 빌드 방법은 [기존 컴파일러 저장소](../avocet/README.md)를 참고하세요.

이 저장소의 루트에서 실행합니다.

```sh
export AVOCET_RT_DIR="$PWD/.avocet/week03-pinned-40cfdff/target-linux-opt/debug"
export AVOCET_BIN="$AVOCET_RT_DIR/avocet"
ulimit -v 8000000
timeout 180 "$AVOCET_BIN" test           # 전체 모듈 인라인 테스트 실행
timeout 180 "$AVOCET_BIN" build -o target-linux/debug/avo # avo 실행 파일 빌드 (Linux 기준)
./target-linux/debug/avo check <file>    # 이름·타입·상수·정적 경계·HIR 검사
./target-linux/debug/avo mir <file>      # MIR 변환·검증 및 덤프 출력
./target-linux/debug/avo own <file>      # 소유권·빌림·별칭·공유·해제 계획 분석 및 MIR 덤프
./target-linux/debug/avo rc <file>       # 명시적 RC(Dup/Drop)·COW(MakeUnique) 변환·검증 및 MIR 덤프
./target-linux/debug/avo escape <file>   # 소유권 변환 후 지역별 탈출 등급 출력
./target-linux/debug/avo layout <file> --target x86_64-linux # 대상별 값·객체 레이아웃
./target-linux/debug/avo layout <file> --target x86_64-linux --type <id> # 추가 명목 타입 객체
./target-linux/debug/avo release-plan <file> # 값 기술자와 해제 지점 (--emit-c: C 표)
./target-linux/debug/avo interp --rc <file>  # 명시적 RC 검사 모드로 main 실행
./target-linux/debug/avo interp --own <file> # 소유권·별칭 분석 후 인터프리터 실행
./target-linux/debug/avo interp <file>   # MIR 인터프리터로 main 실행
./target-linux/debug/avo interp --test <file> # MIR 인터프리터로 인라인 test 실행
node scripts/compare-lex.mjs --no-build       # 기준 컴파일러와 어휘 비교
node scripts/compare-parse.mjs --no-build     # 기준 컴파일러와 구문 비교
node scripts/compare-check.mjs --no-build     # 기준 컴파일러와 정적 진단 비교
node scripts/check-own.mjs --no-build         # 소유권·별칭·공유·RC 덤프 및 전후 실행 비교
node scripts/check-mir.mjs --no-build         # MIR 덤프·검증 회귀 확인
node scripts/compare-run.mjs --no-build       # 기준 컴파일러와 RC 검사 모드 실행·트랩 대조
node scripts/check-scale.mjs --no-build       # 컴파일 시간 증가율(97축) 검증
node scripts/check-layout.mjs --no-build      # GCC·clang(Windows 대상 포함) C11 정적 크기·정렬·오프셋 검증
node scripts/test-runtime.mjs --no-build      # C 런타임 시험(GCC·clang, 검사 빌드, ASan/UBSan)
node scripts/check-release.mjs --no-build     # 값 기술자 표를 런타임과 컴파일해 중첩·부분 값 해제 검증
node scripts/check-layout.mjs --no-build --sanitize # Linux ASan/UBSan 실행 (LSan 제외)
```

이 명령은 부트스트랩용 기존 `avocet`으로 `avo`를 빌드합니다. 현재 `avo`는 `lex`, `parse`, `check`, `hir`, `mir`, `own`, `rc`, `escape`, `layout`, `release-plan`, `interp [--own|--rc] [--test]` 하위 명령을 제공합니다. C11 백엔드는 후속 작업입니다.

## 개발 방향

Windows와 Linux를 우선 지원하고, 다른 환경은 안정성과 효율성을 확보한 뒤 확장합니다. 안정성과 정확성을 먼저 확보하고 성능 최적화는 이후에 고려합니다. 기존 구현을 기준으로 컴파일러의 각 레이어와 공통 의미 모델을 단계적으로 구현하고 검증합니다.

기존 `avocet`의 런타임과 백엔드 모듈은 재사용하지 않고 Avo의 런타임과 백엔드를 새로 구현합니다. 기존 언어 명세와 테스트는 호환성 검증에 활용합니다. Rust `avocet`은 초기 부트스트랩 컴파일러와 비교 기준으로 사용합니다.

기존 Avocet의 기준 버전은 커밋 `40cfdffa1e694b59bf4f99f11788d460498d6a71` (`v0.1.7`)이며, 이 저장소의 언어 명세는 해당 커밋의 `0.4.21`입니다.

부트스트랩 목표는 Rust로 작성된 `avocet`으로 Avocet 작성 컴파일러를 빌드한 다음, 그 결과로 다시 컴파일러를 빌드하는 것입니다. 초기 계획은 후속 빌드의 바이너리 해시를 비교하는 결정적 빌드 검증을 제안합니다. 범위, 일정, 백엔드와 재현성 기준은 아직 확정된 계획이 아닙니다.

## 저장소 구성

```text
avo/
├── Avocet.toml                  # 패키지 매니페스트
├── src/
│   ├── source.avo, diag.avo     # 소스 위치, 줄·열 매핑, 진단 출력
│   ├── token.avo, lexer.avo     # 선형 시간 어휘 분석기
│   ├── types.avo                # 인터닝 타입 표 (SC-01)
│   ├── ieee754.avo              # 순수 정수 소프트웨어 IEEE 754 f32/f64 엔진
│   ├── ast*.avo, parser*.avo    # 평탄 배열 AST와 구문 분석기
│   ├── loader.avo, check*.avo   # 다중 모듈 적재, 타입·상수·정적 경계 검사기
│   ├── hir.avo                  # 타입 확정 HIR과 불변식 검증기
│   ├── mir.avo, lower.avo       # 평탄 배열 MIR과 HIR → MIR 변환기
│   ├── verify.avo               # MIR 구조·선형 시간 초기화·스코프 검증기
│   ├── own*.avo                 # 소유권 분류·이동·별칭(E2041)·공유/유일성·빌림·RC/COW 변환(`own_rc`) 및 검증(`own_rc_verify`)
│   ├── interp*.avo              # 세대 번호 기반 COW 평탄 아레나 MIR 참조 인터프리터(RC 검사 모드 포함)와 내장 메서드
│   ├── driver.avo               # 컴파일 단계 실행
│   └── main.avo                 # `avo lex|parse|check|hir|mir|own|rc|interp` CLI 진입점
├── tests/
│   ├── check/                   # 타입·가변성(E2042)·별칭(E2041)·초기화·상수·정적 경계 진단 비교 테스트
│   ├── mir/                     # MIR 기대 덤프와 E4017 위치 테스트
│   ├── own/                     # 소유권·빌림·공유(mutation-site)·해제 계획 골든 덤프 테스트
│   └── run/                     # `avo interp` vs 기준 구현 실행·트랩 비교 테스트 (107건)
├── scripts/                     # 비교·회귀·선형 시간 검증 스크립트 (`compare-*.mjs`, `check-*.mjs`)
└── docs/                        # 언어 명세, 설계 문서, 개발 계획·일정·로그
```

## 참고 문서

- [Avocet 언어 명세](docs/spec.md)
- [문서 안내와 관리 계획](docs/README.md)
- [개발 계획](docs/development-plan.md) · [개발 일정](docs/schedule.md)
