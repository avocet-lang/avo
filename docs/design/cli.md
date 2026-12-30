# 명령행 인터페이스

- **상태**: 제안. 구현된 부분은 [현재 상태](#현재-상태와-격차)에만 적는다.
- **기준**: 기존 `avocet`의 커밋 `40cfdff`(v0.1.7)
- **관련 문서**: [링크 노트](link-notes.md), [백엔드 인터페이스](backend-interface.md), [RFC-0001](../rfcs/0001-compiler-architecture.md), [자기 빌드 범위](bootstrap-scope.md)
- **구현 위치**: `src/main.avo`, `src/driver.avo`, `src/build.avo`

`avo`의 명령, 옵션, 출력과 종료 코드를 정한다. 목표는 두 가지다.

1. `avocet`을 부르는 스크립트와 도구가 실행 파일 이름만 `avo`로 바꾸어 같은 결과를 얻는다.
2. 기본 백엔드를 C에서 LLVM으로 바꾸어도 명령, 출력 위치와 종료 코드가 그대로다.

## 기준 자료

이 문서는 `avo`가 지킬 계약과 `avocet`과의 차이를 정한다. 기준과 같은 세부 동작은 옮겨 적지 않고 아래 자료를 따른다. 자료끼리 다르면 위에 있는 것이 우선한다.

| 순서 | 자료 | 정하는 것 |
| --- | --- | --- |
| 1 | 기준 커밋으로 빌드한 `avocet`의 실제 동작 | 전부 |
| 2 | `crates/avocet-cli/src/main.rs`의 `Cli`, `Commands`, `PkgCommands` | 옵션 이름, 기본값, 충돌과 필수 조합 |
| 3 | `docs/reference/cli.md`, `docs/spec/ai-json-v1.0.schema.json`, `docs/adr/0022-build-and-run-diagnostic-reports.md` | 출력 위치와 진단 형식 |
| 4 | `docs/guides/avocet-{check,test,build,pkg,doc,mcp}.md`, `docs/spec/package-manifest.md` | 명령별 규칙, 매니페스트 |

`../avocet`의 작업 폴더는 기준 커밋보다 앞서 있다. 내용은 그 저장소에서 기준 커밋을 지정해 읽는다.

```sh
git -C ../avocet show 40cfdff:docs/reference/cli.md
```

## 지원 등급

모든 명령과 옵션은 다음 중 하나에 속한다.

| 등급 | 뜻 |
| --- | --- |
| **동일** | 기준과 같은 입력에 같은 진단, 종료 코드, 출력 파일을 낸다. |
| **대체** | 이름과 목적은 같고 방법이 다르다. 차이를 이 문서에 적는다. |
| **보류** | 지원할 예정이다. 필요한 것이 생기기 전까지 거부한다. |
| **거부** | 지원할 계획이 없다. |

보류와 거부에 속한 것도 **인식한다**. 알 수 없는 옵션으로 다루지 않고, 조용히 무시하지도 않는다. 아무 파일도 쓰기 전에 표준 오류에 한 줄을 쓰고 2로 끝난다.

```text
error: '--fat' is not supported by avo: GPU kernels are not implemented
error: '--emit-llvm-ir' is not available yet: it needs the LLVM backend
```

`--help`는 이런 옵션에 `[not supported]`나 `[not available yet]`을 붙인다.

## 백엔드

### 선택

| 옵션 | 명령 | 뜻 |
| --- | --- | --- |
| `--backend <llvm\|c>` | `build`, `run`, `test` | 코드를 만드는 백엔드. `avo`에만 있다. |

기본값은 다음 순서로 바뀐다.

| 시기 | 기본값 | `--backend c` | `--backend llvm` |
| --- | --- | --- | --- |
| A. 지금 | `c` | 받는다 | 보류. `not available yet`으로 거부한다. |
| B. LLVM 구현 중 | `c` | 받는다 | 받는다. 미지원 구문은 오류다. |
| C. 전환 뒤 | `llvm` | 받는다 | 받는다 |

`--backend`는 시기 A부터 넣는다. C 코드가 필요한 스크립트가 미리 `--backend c`를 적어 두면 전환할 때 고칠 것이 없다.

### 규칙

1. **백엔드를 자동으로 바꾸지 않는다.** LLVM 도구가 없거나 옮길 수 없는 구문이 있어도 C로 다시 시도하지 않는다. 오류로 끝나고 `--backend c`를 도움말로 알려 준다.
2. **백엔드와 프로필은 별개다.** `--release`는 최적화 수준만 정한다. 어느 백엔드와도 함께 쓴다.
3. **선택한 백엔드는 관찰되지 않는다.** 진단, 표준 출력, 트랩의 위치와 종료 코드가 같다. 다른 것은 결과 요약, 실행 속도, 중간 파일뿐이다.
4. **미지원 구문은 코드를 만들기 전에 찾는다.** [백엔드 인터페이스의 실패 규칙](backend-interface.md#실패)이 두 백엔드에 모두 적용된다.
5. **환경 변수로 백엔드를 고르지 않는다.** 같은 명령이 컴퓨터마다 다른 백엔드를 쓰면 문제를 재현하기 어렵다.

### 백엔드에 딸린 옵션

| 옵션 | 백엔드 | `--backend`가 없을 때 | 다른 백엔드를 함께 적었을 때 |
| --- | --- | --- | --- |
| `--emit-c <PATH>` | `c` | C를 고른 것으로 본다. 전환 뒤에도 같다. | 사용법 오류, 2 |
| `--emit-llvm-ir <PATH>` | `llvm` | LLVM을 고른 것으로 본다. | 사용법 오류, 2 |

- 두 옵션을 함께 쓰면 사용법 오류다.
- `--emit-c`는 지금처럼 `-o`가 없으면 코드만 저장한다. `--emit-llvm-ir`은 기준과 같이 항상 실행 파일도 만든다.
- 기준의 Debug 빌드에서 `--emit-llvm-ir`은 분석용 IR을 저장한다. `avo`는 실제로 컴파일한 IR을 저장한다. (대체)

### 프로필

| | `debug`(기본) | `release`(`--release`) |
| --- | --- | --- |
| C | `-O0` | `-O3` |
| LLVM | `-O0` | `-O3` |
| 검사와 트랩 | 같다 | 같다 |

수준은 프로그램 코드에 적용한다. C 런타임은 두 프로필 모두 최적화한다([개선 계획](c-backend-performance.md#cb-1-개발-빌드)). 지금은 프로필이 없고 항상 `-O2`다. 이 표로 바꾸면 자기 빌드의 비용과 재현성 기준이 달라지므로, 부트스트랩 스크립트는 같은 변경에서 `--release`를 쓰도록 고치고 다시 측정한다. `AVO_CFLAGS`는 계속 뒤에 붙어 C 백엔드의 수준을 바꿀 수 있다.

### CLI와 백엔드의 경계

CLI는 백엔드의 이름으로 갈라지는 곳을 한 군데만 둔다. `build`가 다음 요청을 만들고, 선택된 백엔드가 결과를 돌려준다.

| 요청 | 결과 |
| --- | --- |
| 검증을 마친 MIR과 `release.plan`의 결과 | 종료 코드 |
| 진입(`main`, 테스트, 라이브러리) | 만든 파일의 경로 |
| 프로필, 대상 | 사용한 도구와 버전 |
| 결과의 종류(실행 파일, 오브젝트, 정적 라이브러리) | 오브젝트의 크기 |
| 저장할 중간 코드의 경로 | 단계별 시간 |
| 네이티브 라이브러리와 검색 폴더 | |

입력 선택, 진단 출력, 출력 경로, 캐시 판정, 프로그램 실행은 CLI의 공통 코드가 맡는다. 백엔드는 표준 출력에 쓰지 않는다. 이렇게 하면 LLVM을 더할 때 명령을 고치지 않는다.

LLVM을 어떻게 부를지(IR 문자열과 `clang`, 또는 LLVM 라이브러리 링크)는 이 문서가 정하지 않는다. [선행 결정](#선행-결정)의 RFC에서 정하며, 어느 쪽이든 위의 계약은 같다.

## 공통 규칙

### 명령행 해석

- 전역 옵션은 명령의 앞과 뒤에 모두 올 수 있다.
- 값은 `--name value`와 `--name=value`를 모두 받는다. 짧은 옵션은 `-o x`, `-ox`, `-o=x`를 받는다.
- `--` 뒤는 옵션으로 해석하지 않는다. `run`은 프로그램의 인자로 넘기고, 다른 명령은 위치 인자로 다룬다. 지금의 `take_native`는 `--` 뒤의 `-l`, `-L`, `-I`도 가져가므로 함께 고친다.
- 한 번만 쓸 수 있는 옵션을 되풀이하면 오류다. `-I`, `-L`, `-l`은 되풀이할 수 있다.
- 알 수 없는 명령과 옵션, 빠진 값, 잘못된 조합은 표준 오류에 `error: …`와 사용법을 쓰고 2로 끝난다.
- `-h`, `--help`, `help [명령]`과 `-V`, `--version`은 표준 출력에 쓰고 0으로 끝난다. 버전은 `avo <버전>` 한 줄이다.
- 명령 없이 부르면 도움말을 표준 오류에 쓰고 2로 끝난다.

### 전역 옵션

| 옵션 | 등급 | 규칙 |
| --- | --- | --- |
| `--locked`, `--offline`, `--frozen` | 동일 | `check`, `build`, `run`, `test`, `doc`, `pkg tree`, `pkg lock`에만 쓴다. 다른 명령과 함께 쓰면 2로 끝난다. |
| `-I, --include-dir <DIR>` | 동일 | 매니페스트의 `include-dirs`, `-I`, `AVOCET_C_INCLUDE_PATH`를 이 순서로 찾는다. |
| `-L, --lib-dir <DIR>` | 동일 | 매니페스트의 `lib-dirs` 뒤에 붙는다. |
| `-l, --link <LIB>` | 동일 | 매니페스트의 `libs` 뒤에 붙고, 헤더에서 추정한 라이브러리를 대신한다. |

### 입력 선택

`check`, `test`, `build`, `run`, `doc`이 함께 쓴다.

| 입력 | 대상 |
| --- | --- |
| `--manifest-path <PATH>` | 그 매니페스트의 작업 공간. 위치 인자보다 우선한다. |
| `.avo` 파일 | 그 파일과 `use`로 도달하는 형제 모듈 |
| 폴더, `Avocet.toml` | 그 위치에서 위로 올라가며 처음 만나는 매니페스트의 작업 공간 |
| 없음 | 현재 폴더에서 같은 방법으로 찾은 작업 공간 |

없는 경로는 위쪽 폴더를 찾지 않고 오류로 끝난다. `Avocet.toml`이 없는 폴더를 `src/main.avo`로 해석하는 지금의 동작은 매니페스트를 지원할 때 없앤다. 기준은 이런 폴더를 거부한다.

`build`와 `run`은 진입 패키지를 `--package`, `default-member`, `main`이 있는 유일한 구성원, 유일한 구성원의 순서로 고른다. 정하지 못하면 후보를 적고 2로 끝난다.

### 출력의 위치

| 상황 | `human` | `ai-json` |
| --- | --- | --- |
| 컴파일 오류 | 표준 출력에 진단과 요약 | 표준 출력에 보고서 하나 |
| `check` 성공 | 표준 출력에 경고와 요약 | 표준 출력에 보고서 하나 |
| `build` 성공 | 표준 출력에 경고, 그 뒤 결과 | 표준 출력에 보고서 하나 |
| `run`에서 프로그램 시작 | 경고가 있으면 시작 전에 표준 오류 | 시작 전에 표준 오류의 첫 줄에 한 줄짜리 보고서. 경고가 없어도 쓴다. |
| `test` | 표준 출력에 프로그램의 출력, 결과, 실패 진단 | 표준 출력에 보고서 하나. 프로그램의 출력은 버린다. |
| 종료 코드 2 | 표준 오류에 `error: …` | 같다. JSON이 아니다. |

지금의 `avo`는 진단을 표준 오류에 쓴다. `scripts/lib.mjs`의 `parseAvoDiagnostics`를 비롯한 비교 스크립트가 여기에 기대므로 같은 변경에서 고친다.

### 진단 형식

`--error-format <human|ai-json>`은 `check`, `test`, `build`, `run`, `fmt`가 받고 기본값은 `human`이다.

`human`의 모양은 다음과 같다. 진단이 없으면 `ok: 0 errors, 0 warnings` 한 줄이다.

```text
error[E4001]: <메시지>
  --> main.avo:2:23
   | let factor: f64 = points
   = <설명>
  help (p1, auto=true): <제안>
summary: 1 error(s), 0 warning(s), 1 auto-fixable
```

`ai-json`은 기준의 AI-JSON v1.0 스키마를 따른다. 스키마가 모르는 필드를 막으므로 `avo` 전용 필드를 더하지 않는다.

`base/diag.avo`의 `Diagnostic`에는 위치 하나, 코드, 메시지와 설명만 있다. 스키마에 맞추려면 다음을 더한다.

| 필드 | 필수 | 할 일 |
| --- | --- | --- |
| `category` | 예 | 코드에서 분류를 얻는 표를 둔다. 기준과 비교해 채운다. |
| `id` | 예 | 보고서 안의 순서로 `diag_01`부터 붙인다. |
| `spans[].role` | 예 | 주 위치는 `primary`. 관련 위치(`conflict`, `secondary`)를 담도록 구조를 넓힌다. |
| `patches` | 아니요 | 기준이 내는 제안을 진단별로 옮긴다. 없는 제안은 필드를 뺀다. |
| `context_symbols` | 아니요 | `patches` 다음에 옮긴다. |

`patches`가 없는 보고서도 스키마에는 맞지만 기준과 같지 않다. 이 필드를 비교하기 전까지 `--error-format`의 등급은 **대체**다. 메시지 문구는 [RFC-0001](../rfcs/0001-compiler-architecture.md#진단)에 따라 비교하지 않는다.

### 종료 코드

| 코드 | 뜻 |
| --- | --- |
| 0 | 성공. 경고가 있을 수 있다. |
| 1 | 소스의 오류, 실패한 테스트, 형식이 다른 파일(`fmt --check`), 오래된 잠금 파일(`pkg lock --check`) |
| 2 | 사용법, 파일, 매니페스트와 의존성의 오류. 지원하지 않는 옵션과 대상. 도구가 없음. 코드 생성, 컴파일, 링크의 실패. 내부 오류 |
| 그 밖 | `run`이 전달한 프로그램의 종료 코드. 트랩은 101이다. |

지금과 달라지는 것은 다음과 같다.

| 상황 | 지금 | 이 문서 |
| --- | --- | --- |
| C 컴파일러가 없거나 실패함, 런타임을 찾지 못함 | 1 | 2 |
| `internal compiler error` | 1 | 2. 소스를 고쳐서 해결할 수 없으므로 진단의 1과 구분한다. |
| `run`의 프로그램이 신호로 끝남(Unix) | 128 + 신호 | 1. 기준과 같다. 신호 번호는 표준 오류에 쓴다. |

`run`은 1–255 밖의 종료 코드를 기준과 같이 그 범위로 자른다.

## 명령

### `check`

| 옵션 | 등급 | 비고 |
| --- | --- | --- |
| `[FILE]`, `--manifest-path`, `--error-format` | 동일 | |
| `--target <TRIPLE>` | 대체 | [대상](#대상)의 범위만 받는다. |
| `--dump-mir` | 대체 | `avo`의 MIR을 출력한다. 기준도 형식을 보장하지 않는다. 진단이 있으면 경고뿐이어도 진단을 출력한다. |

`check`가 통과하면 `build`에서 새 진단이 나오지 않아야 한다. 지금은 HIR까지만 검사하므로 `build`가 MIR 하강, 빌림 분석과 `release.plan`에서 내는 진단을 놓친다. `build`와 같은 단계까지 실행하도록 바꾼다.

### `test`

| 옵션 | 등급 | 비고 |
| --- | --- | --- |
| `[FILE]`, `--manifest-path`, `-p, --package`, `--filter`, `--error-format` | 동일 | |
| `--backend` | `avo` 전용 | |

- 기준은 JIT로, `avo`는 실행 파일을 만들어 실행한다. (대체) 결과의 `jit compile` 자리에는 `compile`을 쓴다.
- 이름은 단일 파일이면 `이름`, 작업 공간이면 `모듈::이름`이다. 지금은 단일 파일에도 모듈 이름을 붙인다.
- 기본으로 구성원의 테스트만 실행한다. 의존 패키지의 테스트는 `-p`로 고른다.
- 테스트 블록 안의 컴파일 오류는 그 테스트만 실패시킨다. 밖의 오류는 전체를 멈춘다.
- 맞는 테스트가 없으면 0으로 끝난다.

### `build`

| 옵션 | 등급 | 비고 |
| --- | --- | --- |
| `[FILE]`, `--manifest-path`, `-p, --package`, `-o, --output`, `--error-format` | 동일 | |
| `--release` | 대체 | [프로필](#프로필). 백엔드를 바꾸지 않는다. |
| `--target <TRIPLE>` | 대체 | [대상](#대상) |
| `--emit-obj` | 대체 | 프로그램의 오브젝트만 만든다. 런타임은 넣지 않는다. |
| `--verbose` | 대체 | 단계별 시간을 표준 오류에 쓴다. 단계의 이름은 `avo`의 것이다. |
| `--emit-llvm-ir <PATH>` | 보류 | LLVM 백엔드가 필요하다. |
| `--allow-cranelift-fallback` | 거부 | Cranelift가 없고, 백엔드를 자동으로 바꾸지 않는다. |
| `--fat`, `--strict-gpu` | 거부 | GPU 커널이 없다. |
| `--emit-wit <PATH>` | 거부 | WASM 대상이 없다. |
| `--backend`, `--emit-c <PATH>`, `--test`, `--lto` | `avo` 전용 | `--test`는 테스트를 실행하는 파일을 만든다. `--lto`는 `--release`와 함께만 쓴다([CB-4](c-backend-performance.md#cb-4-런타임-lto)). |

`-o`가 없을 때의 출력은 기준과 같고 백엔드에 따라 달라지지 않는다.

| 대상 | 출력 |
| --- | --- |
| 단일 파일 | 소스 옆의 `<이름>[.exe]` |
| 실행 패키지 | `<루트>/target/<debug\|release>/<패키지>[.exe]` |
| 라이브러리 패키지(`main`이 없음) | 같은 폴더의 `<패키지>.lib`(Windows), `lib<패키지>.a`(Unix) |
| `--emit-obj` | 위와 같은 자리의 `.obj`(Windows), `.o` |

Windows의 정적 라이브러리 이름은 기준을 따르지만 MinGW-w64로 만들면 MSVC와 섞어 링크할 수 없다. 이 차이는 `--verbose`와 도움말에 적는다.

결과의 첫 줄은 기준과 같다. 나머지 줄은 `packages`, `object`, `time`, `backend`이며 비교하지 않는다. `backend`에는 항상 이름과 도구를 적는다.

```text
Built [debug] target/debug/app
  packages: 2
  object:   18432 bytes, linked by gcc
  time:     812.40 ms (frontend 9.10 ms, code generation 640.20 ms, link 163.10 ms)
  backend:  c (gcc 15.2.0)
```

오류로 끝나면 출력 파일을 만들거나 바꾸지 않는다. 임시 폴더에서 만든 뒤 마지막에 옮긴다.

### `run`

| 옵션 | 등급 | 비고 |
| --- | --- | --- |
| `[FILE]`, `--manifest-path`, `-p, --package`, `--error-format`, `-- ARGS` | 동일 | |
| `--release`, `--verbose` | 대체 | `build`와 같다. `--verbose`는 실행 시간과 종료 코드도 쓴다. |
| `--allow-cranelift-fallback`, `--fat`, `--strict-gpu` | 거부 | `build`와 같다. |
| `--backend`, `--lto` | `avo` 전용 | `build`와 같다. |

- 프로그램은 `avo`의 표준 입력, 출력, 오류를 그대로 물려받는다. 출력을 모았다가 쓰는 지금의 방식은 [선행 결정](#선행-결정)을 거쳐 바꾼다.
- 작업 공간이면 `build`와 같은 자리에 만들고 캐시를 함께 쓴다. 단일 파일은 임시 폴더에 만들고 지운다.
- `lib-dirs`와 `runtime-files`의 폴더를 라이브러리 검색 경로에 더한다.
- `main`이 없는 패키지는 실행하지 않고 2로 끝난다.

### `fmt`

`<PATHS>...`, `--check`, `--stdout`, `--error-format` 모두 **동일**이다. 정규 형식은 [언어 명세](../spec.md)가 정하고, 출력은 기준과 바이트까지 같아야 한다.

- 경로가 하나 이상 필요하다. 폴더는 아래의 모든 `.avo`를 이름순으로 다룬다.
- `--check`는 다른 파일마다 `would reformat <경로>`를 쓰고 1로 끝난다.
- `--check`와 `--stdout`을 함께 쓰면 기준과 같이 `--stdout`만 적용한다.
- 구문 오류가 있는 파일은 고치지 않는다. 진단을 쓰고 나머지 파일을 계속 다룬 뒤 1로 끝난다.

지금의 AST에는 주석과 빈 줄의 정보가 없다. 포매터를 만들기 전에 이 정보를 렉서에서 넘겨받는 방법을 정한다.

### `pkg`

모두 **동일**이다. 규칙은 기준의 `avocet-pkg.md`와 `package-manifest.md`를 따른다.

| 명령 | 옵션 |
| --- | --- |
| `pkg init [DIR]` | `--name <NAME>`, `--lib` |
| `pkg add <NAME>` | `--path`, `--git`과 `--branch`·`--tag`·`--rev`, `--registry`와 `--version`, `--manifest-path` |
| `pkg remove <NAME>` | `--manifest-path` |
| `pkg update [NAME...]` | `--dry-run`, `--manifest-path` |
| `pkg lock` | `--check`, `--verify-sources`(`--check` 필요), `--manifest-path` |
| `pkg tree` | `--manifest-path` |
| `pkg publish` | `--registry <DIR>`(필수), `--manifest-path` |

`Avocet.toml`, `Avocet.lock`, `.avocet/deps`와 로컬 레지스트리는 두 컴파일러가 같은 폴더에서 번갈아 쓴다. 이름과 형식을 바꾸지 않으며, 한쪽이 쓴 잠금 파일은 다른 쪽의 `--locked`를 통과해야 한다. Git은 외부 `git`을 부른다. 메시지 속의 명령 이름만 `avo`로 바꾼다.

### `doc`과 `spec`

| 명령, 옵션 | 등급 | 비고 |
| --- | --- | --- |
| `doc [FILE]`, `--manifest-path`, `-o, --output` | 동일 | 기본 출력은 현재 폴더의 `target/doc` |
| `doc --stdlib` | 보류 | 표준 라이브러리의 선언이 필요하다. `avo`는 연산 표(`ir/std_ops`)만 갖고 있다. |
| `spec` | 대체 | 배포에 포함된 명세 파일을 출력한다. 내용은 `avocet spec`과 같아야 한다. |

Avocet에는 파일을 실행 파일에 넣는 기능이 없다. 명세는 런타임과 같은 방법으로 찾는 `share/spec.md`에 둔다.

### `lsp`와 `mcp`

| 명령, 옵션 | 등급 | 막고 있는 것 |
| --- | --- | --- |
| `lsp [--workspace <DIR>]` | 보류 | 표준 입력에서 정해진 바이트 수 읽기 |
| `mcp --transport stdio`, `--workspace <DIR>` | 보류 | 한 줄 형식은 `io.read_line`으로 읽을 수 있다. `Content-Length` 형식은 `lsp`와 같은 기능이 필요하다. |
| `mcp --transport http`, `--bind <ADDR>` | 보류 | `std.net`. `avo`는 아직 `E4017`로 거부한다. |

- LSP 메시지는 끝에 줄바꿈이 없다. `io.read_line`은 줄바꿈을 기다리므로 멈춘다. 명세의 표준 라이브러리에는 바이트를 읽는 함수가 없다.
- 제공할 LSP 기능은 진단, 호버, 정의, 자동 완성, 빠른 수정, 코드 렌즈, 문서와 작업 공간의 심볼, 형식 정리, `avocet.runTest`다.
- MCP의 도구 이름(`avocet_check` 등)과 리소스 주소(`avocet://…`)는 클라이언트 설정이 쓰는 이름이므로 바꾸지 않는다. `serverInfo.name`만 `avo-mcp`, `avo-lsp`로 한다.
- 두 서버는 `fmt`, AI-JSON의 `patches`와 심볼 색인에 의존한다. 마지막에 구현한다.

### `emit-mlir`

**거부**한다. `avo`는 MLIR을 쓰지 않는다. LLVM 백엔드가 생겨도 LLVM IR은 `build --emit-llvm-ir`로 얻는다.

### 개발용 명령

`lex`, `parse`, `hir`, `mir`, `own`, `rc`, `escape`, `layout`, `release-plan`, `header`, `interp`는 `avo`에만 있다. 시험 스크립트가 쓰므로 유지하되 호환성은 보장하지 않고, 도움말에서 별도의 묶음으로 보인다. 진단을 표준 오류에 쓰는 지금의 방식도 이 명령들에는 남긴다.

## 대상

| `--target` | `check` | `build` |
| --- | --- | --- |
| 없음, `native`, `host`, `auto` | 지원 | 지원 |
| `x86_64-unknown-linux-gnu`와 기준의 짧은 이름 | 지원 | 호스트가 Linux일 때 |
| `x86_64-pc-windows-gnu`(`avo` 전용) | 지원 | 호스트가 Windows일 때 |
| `x86_64-pc-windows-msvc`, `x86_64-windows` | 보류 | 보류. C 백엔드는 MinGW-w64만 쓴다. |
| `aarch64-*`, `riscv64*`, `x86_64-apple-darwin` | 보류 | 보류. 배치 계산이 두 x86-64 대상만 안다. |
| `wasm32-wasip2` | 거부 | 거부 |

- `run`과 `test`는 호스트에서만 실행한다.
- 다른 대상의 `build`는 교차 컴파일러를 고르는 방법을 정할 때까지 보류한다. LLVM 백엔드는 코드 생성을 쉽게 하지만 대상의 링커와 런타임은 여전히 필요하다.
- `[native.windows]`와 `[native.linux]`는 호스트가 아니라 대상에 따라 고른다.
- `layout.host_target()`은 지금 항상 `x86_64-linux`를 돌려준다. 실제 호스트를 알아내도록 고치지 않으면 Windows의 네이티브 빌드에 이 표를 적용할 수 없다.

## 환경 변수

두 컴파일러를 한 셸에서 함께 쓰므로 도구의 경로는 `AVO_`로 구분한다. 소스의 뜻에 관한 것은 기준의 이름을 그대로 쓴다.

| `avo` | 기준 | 백엔드 | 뜻 |
| --- | --- | --- | --- |
| `AVOCET_C_INCLUDE_PATH` | 같음 | 공통 | C 헤더 검색 폴더 |
| `AVO_HOME` | `AVOCET_RT_DIR` | 공통 | `runtime/`과 `share/`가 있는 폴더 |
| `AVO_CC` | `AVOCET_CC` | 공통 | C 컴파일러이자 링커. LLVM 백엔드에서는 링크에만 쓴다. |
| `AVO_CFLAGS` | 없음 | `c` | 추가 컴파일 옵션 |
| `AVO_CLANG` | `AVOCET_LLVM_CLANG` | `llvm` | LLVM IR을 컴파일할 도구. RFC에서 라이브러리 링크를 고르면 없앤다. |
| `AVO_AR` | `AVOCET_AR` | 공통 | 정적 라이브러리를 만들 도구 |

적은 경로에 도구가 없으면 다른 곳을 찾지 않고 오류를 낸다. `AVOCET_STRICT_ALLOC_AUDIT`은 보류한다. GPU, Python, DB의 변수는 해당 기능과 함께 정한다.

## 빌드 캐시

작업 공간의 `build`와 `run`에만 쓴다. 바뀐 것이 없으면 기준과 같이 다음을 쓰고 저장한 경고를 다시 보고한다.

```text
Reused cached [debug] build target/debug/app
```

- 표시 파일은 `<출력>.avo-cache`다. 기준의 `.avocet-cache`와 나누어, 두 컴파일러가 서로의 표시 파일을 읽지 않게 한다.
- 키에는 소스와 매니페스트의 체크섬, 진입 패키지, 출력 경로, 프로필, LTO 여부, 대상, **백엔드**, **도구의 경로와 버전**, `avo`와 런타임의 체크섬, 네이티브 옵션과 위의 환경 변수가 들어간다.
- 출력 파일이 표시 파일을 쓴 뒤 바뀌었으면 다시 빌드한다. 같은 자리에 `avocet`이나 다른 백엔드가 쓴 파일을 재사용하지 않기 위해서다.
- 중간 오브젝트를 보관하게 되면 `target/<프로필>/avo-<백엔드>/`에 둔다.
- `--emit-c`나 `--emit-llvm-ir`을 쓰면 캐시를 쓰지 않는다.
- 캐시를 읽거나 쓰지 못하면 다시 빌드한다. 빌드를 실패시키지 않는다.

## 현재 상태와 격차

| 항목 | 지금 | 필요한 것 |
| --- | --- | --- |
| 명령행 해석 | 명령마다 따로 해석한다. `=` 형식, `--help`, `--version`이 없다. | 옵션 표 하나로 해석과 도움말을 만든다. |
| 진단 | 표준 오류, 위치 하나, 텍스트만 | 표준 출력, AI-JSON |
| `check` | HIR까지. 단일 파일만 | `build`와 같은 단계, 작업 공간 |
| `build` | 단일 파일과 `src/main.avo`. 폴더는 `-o`가 필요하다. | 작업 공간, 프로필, 라이브러리, 오브젝트, 캐시 |
| `run` | 인자를 넘기지 않는다. 출력을 모았다가 쓰고 입력이 없다. | `-- ARGS`, 스트림 연결 |
| `test` | `--filter` | `-p`, AI-JSON, 오류가 있는 테스트의 분리 |
| 매니페스트 | 읽지 않는다. | TOML 부분집합, 의존성 해석, 잠금 파일 |
| `fmt`, `pkg`, `doc`, `spec`, `lsp`, `mcp` | 없다. | 전체 |
| 백엔드 | C만 있다. | `--backend`, 요청과 결과의 경계 |

## 선행 결정

| 번호 | 정할 것 | 막는 것 | 제안 |
| --- | --- | --- | --- |
| D1 | LLVM을 부르는 방법, 런타임을 제공하는 방법, 기본값을 바꾸는 조건 | 시기 B, C | RFC로 정한다. 먼저 검토할 안은 LLVM IR 문자열을 `clang`에 넘기는 것이다. LLVM 라이브러리를 링크하면 버전에 묶이고 Avo의 자기 빌드가 큰 라이브러리에 의존한다. |
| D2 | 자식 프로세스에 표준 스트림을 물려주는 방법 | `run`의 등급 | `std.process.run`은 출력을 모으기만 한다. 명세에 없는 함수를 더하면 기준 `avocet`이 1세대를 빌드하지 못한다. 작은 C 함수를 `use c`로 부르는 안을 먼저 검토한다. |
| D3 | 표준 입력에서 바이트를 읽는 방법 | `lsp`, `mcp` | D2와 같은 C 함수에 넣는다. |
| D4 | `src/`에서 CLI 모듈의 위치 | 1단계 | `codegen` 다음 층으로 `cli` 폴더를 둔다. 옵션 해석, 보고서, 매니페스트, 작업 공간, 캐시를 나눈다. RFC-0001의 층 목록과 `check-modules.mjs`를 함께 고친다. |

D2와 D3의 C 함수는 [자기 빌드 부분집합](../rfcs/0001-compiler-architecture.md#자기-빌드-부분집합)을 넓히고 1세대의 링크 방법도 바꾼다. 부트스트랩 스크립트에서 먼저 확인한다.

RFC-0001이 LLVM IR 출력을 고르지 않은 이유 중 하나는 Windows에 LLVM 도구가 없다는 것이었다. 2026-12-30에 확인한 개발용 Windows 컴퓨터에는 `C:\Program Files\LLVM`에 clang 23.1.7(대상 `x86_64-pc-windows-msvc`)이 있다. 이 이유는 더는 맞지 않으므로 D1에서 다시 판단한다. 복합 값의 호출 규약을 직접 구현해야 한다는 다른 이유는 그대로다. clang의 기본 대상이 MSVC이고 지금의 C 백엔드는 MinGW-w64를 쓰므로 Windows의 ABI도 함께 정한다.

### 기본값을 LLVM으로 바꾸는 조건

D1의 RFC가 확정할 최소 조건이다.

1. C 백엔드가 통과하는 `compare-native`, `compare-programs`, `test-ffi`, `test-abi`, `test-build`를 LLVM 백엔드도 모두 통과한다.
2. 두 백엔드의 표준 출력, 트랩의 위치와 종료 코드가 두 프로필에서 같다.
3. LLVM 백엔드로 자기 빌드를 하고 2·3세대가 재현된다.
4. Linux와 Windows에서 모두 확인한다.
5. 전환 뒤에도 C 백엔드의 시험을 계속 실행한다.

## 구현 순서

각 단계는 앞 단계에만 의존한다. 끝난 단계의 동작은 다음 단계에서 바뀌지 않는다.

| 단계 | 내용 | 완료 기준 |
| --- | --- | --- |
| 1 | 옵션 표와 도움말, 종료 코드, 보류·거부 오류, `--backend c`, D4 | 기준의 모든 명령과 옵션이 인식된다. 사용법 오류의 종료 코드가 같다. |
| 2 | 진단의 표준 출력 전환, `human` 형식, AI-JSON(`patches` 제외), `check`의 단계 확장 | 보고서가 스키마를 통과하고 코드, 위치, 순서가 같다. `check`가 통과한 프로그램에서 `build`가 새 진단을 내지 않는다. |
| 3 | 프로필, 백엔드의 요청과 결과, `--emit-obj`, `run -- ARGS`, D2 | 두 프로필의 실행 결과가 같다. 대화형 프로그램이 `run`에서 동작한다. 부트스트랩이 통과한다. |
| 4 | 매니페스트, 경로 의존성, 작업 공간, 진입 패키지, 라이브러리 패키지, `[native]` | `check`, `build`, `run`, `test`의 작업 공간 결과가 같다. |
| 5 | `pkg`, Git 의존성, 잠금 파일, `--locked`·`--offline`·`--frozen`, 캐시 | 두 컴파일러가 만든 잠금 파일을 서로 받아들인다. |
| 6 | `fmt`, `spec`, `doc` | `fmt`의 결과가 바이트까지 같고 두 번 적용해도 바뀌지 않는다. |
| 7 | `patches`와 `context_symbols`, D3, `lsp`, `mcp`(stdio) | 기준의 프로토콜 시험에 해당하는 요청과 응답이 같다. |
| 8 | `mcp`(HTTP), `doc --stdlib` | `std.net`과 표준 라이브러리 선언이 생긴 뒤 정한다. |

LLVM 백엔드(시기 B, C)는 3단계의 경계가 생긴 뒤 언제든 시작할 수 있고 4단계 이후와 나란히 진행할 수 있다.

## 검증

`scripts/compare-cli.mjs`를 새로 만든다. 같은 폴더의 복사본 두 개에서 `avocet`과 `avo`를 같은 인자로 실행하고 종료 코드, 표준 출력, 표준 오류와 만들어진 파일의 목록을 비교한다.

| 비교 | 방법 |
| --- | --- |
| 종료 코드, 파일 목록, 출력의 위치 | 그대로 비교한다. |
| AI-JSON | 스키마로 검사하고 메시지, 설명과 제목을 뺀 필드를 비교한다. |
| `human` 진단 | 코드와 위치를 비교한다. |
| 시간, 크기, 도구, 절대 경로, 운영체제의 오류 문구, 명령 이름 | 지우고 비교한다. |
| `대체` 항목 | 이 문서에 적은 차이만 예외 목록으로 둔다. 목록에 없는 차이는 실패다. |
| `보류`, `거부` 항목 | 종료 코드 2, `error:` 한 줄, 새 파일 없음을 확인한다. |

시험의 입력은 기준의 `crates/avocet-cli/tests/`에서 `cli_*`와 `packages_*`, `crates/avocet-lsp/tests/`와 `crates/avocet-mcp/tests/`를 근거로 만든다. 경계 사례로 빈칸과 한글이 있는 경로, 쓸 수 없는 출력 폴더, 없는 도구, 순환 의존성, 동시에 실행한 두 빌드를 넣는다.

LLVM 백엔드가 생기면 `build`, `run`, `test`의 모든 사례를 `--backend c`와 `--backend llvm`으로 실행한다. 모든 시험은 Linux와 Windows에서 실행한다.
