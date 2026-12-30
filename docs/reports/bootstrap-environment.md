# 부트스트랩 환경과 재현 절차

- **기준 컴파일러**: `avocet 0.1.7`, 커밋 `40cfdffa1e694b59bf4f99f11788d460498d6a71`
- **관련 문서**: [자기 빌드 범위](../design/bootstrap-scope.md), [기준 커밋의 실행 기준선](../research/baseline/pinned-40cfdff.md)

첫 `avo`를 만드는 데 쓰는 입력과 도구를 고정하고, 같은 결과를 다시 만드는 절차를 적는다. `scripts/bootstrap-env.mjs`가 입력이 고정한 것과 같은지 확인하고 아래 표를 만든다.

## 고정하는 것과 기록하는 것

| 항목 | 방법 | 이유 |
| --- | --- | --- |
| 기준 소스 | 고정. 커밋의 파일 1,645개의 이름과 내용으로 만든 해시가 다르면 실패한다. | 비교의 기준이다. |
| 기준 컴파일러의 버전 | 고정. `avocet 0.1.7`이 아니면 실패한다. | 같음 |
| 기준 컴파일러 실행 파일의 해시 | 기록 | Cargo의 결과는 빌드한 경로에 따라 달라진다. 같은 소스라도 해시가 다를 수 있다. |
| Rust, C 컴파일러, 링커, 운영체제 | 기록 | 다른 버전에서도 빌드된다. 결과가 다를 때 원인을 찾는 자료다. |
| Avo의 소스와 런타임 | 기록 | 결과를 만든 입력을 찾는 자료다. |

해시는 CRLF를 LF로 보고 계산한다. Windows에서 git이 줄 끝을 바꾼 사본도 같은 값이 된다.

## Linux x86-64

<!-- linux -->
- **기록일**: 2026-12-30

| 항목 | 값 |
| --- | --- |
| 운영체제 | Linux 6.8.0-151-generic x86_64 |
| Node.js | v26.15.0 |
| C 컴파일러 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 |
| C 컴파일러의 대상 | x86_64-linux-gnu |
| clang | Ubuntu clang version 19.1.1 (1ubuntu1~24.04.2) |
| 링커 | GNU ld (GNU Binutils for Ubuntu) 2.42 |
| C 라이브러리 | ldd (Ubuntu GLIBC 2.39-0ubuntu8.14) 2.39 |
| rustc | rustc 1.100.1 (20ddd0171 2026-11-25) |
| cargo | cargo 1.100.1 (3acc79c0c 2026-11-05) |
| 기준 커밋 | 40cfdffa1e694b59bf4f99f11788d460498d6a71 |
| 기준 소스의 SHA-256 | 50c6794730422962bf716ac3c50ad02fbee01af7aa66c10685cffea63be3948c (파일 1645개, 커밋과 같음) |
| 기준 컴파일러 | avocet 0.1.7 |
| 기준 컴파일러의 SHA-256 | 15ebba1a4c23d04f6233e847bc0e7a8de26f2bdd24c5c02b04fcfbcd37c82d45 |
| 기준 런타임의 SHA-256 | 50d382c0aa99585cf8a5d8d77cffeb8049c5d04c5e9e5d5b31538fb829f2ee70 |
| Avo의 `src/` | abe1a4c562aea1b4af70d25e3458adb5cb6ae42c40b61515b2ae687ae03907b4 (파일 55개) |
| Avo의 `runtime/` | ebb6f943889c09cce6e8ec003bd96e9d9bd0faa6dbf259e958aeaa5d6d08cfab (파일 18개) |
<!-- /linux -->

기준 컴파일러는 `CARGO_PROFILE_DEV_OPT_LEVEL=2`로 빌드했다. 디버그 검사와 넘침 검사는 그대로 있고 약 7배 빠르다.

## Windows x86-64

<!-- windows -->
기록하지 못했다. Windows 호스트에서 `node scripts/bootstrap-env.mjs --no-build --write`를 실행하면 이 자리에 들어간다. Week 03에 확인한 기준 컴파일러의 해시와 도구 버전은 [기준선](../research/baseline/pinned-40cfdff.md#출처와-환경)에 있다.
<!-- /windows -->

## 절차

기준 저장소의 사본이 `../avocet`에 있어야 한다. 모든 명령은 이 저장소의 루트에서 실행한다. Cargo는 의존 패키지를 미리 받아 둔 상태에서 `--offline`으로 실행한다.

### Linux

GCC나 clang, Rust, Node.js가 필요하다.

```sh
P="$PWD/.avocet/week03-pinned-40cfdff"

# 1. 기준 소스를 꺼낸다.
mkdir -p "$P/source"
git -C ../avocet archive 40cfdffa1e694b59bf4f99f11788d460498d6a71 | tar -x -C "$P/source"

# 2. 기준 컴파일러를 빌드한다.
CARGO_TARGET_DIR="$P/target-linux-opt" CARGO_PROFILE_DEV_OPT_LEVEL=2 CARGO_INCREMENTAL=0 \
  cargo build --manifest-path "$P/source/Cargo.toml" --offline --locked -p avocet-cli -p avocet-rt

# 3. 입력을 확인한다. 기준 컴파일러는 이 두 변수로 찾는다.
export AVOCET_RT_DIR="$P/target-linux-opt/debug" AVOCET_BIN="$P/target-linux-opt/debug/avocet"
node scripts/bootstrap-env.mjs --no-build

# 4. 1세대를 빌드하고 시험한다.
"$AVOCET_BIN" build -o target-linux/debug/avo
"$AVOCET_BIN" test

# 5. 2세대를 빌드하고 시험한다.
mkdir -p target-linux/bootstrap
target-linux/debug/avo build . -o target-linux/bootstrap/avo2
target-linux/bootstrap/avo2 test

# 6. 비교 시험을 2세대로 실행한다. 나머지 스크립트도 같은 방법으로 실행한다.
AVO_BIN="$PWD/target-linux/bootstrap/avo2" node scripts/compare-check.mjs --no-build
```

2세대 실행 파일은 자신의 폴더와 그 위 두 폴더에서 `runtime/`을 찾으므로 `target-linux/bootstrap/`에 둔다. 다른 곳에 두면 `AVO_HOME`을 지정한다.

### Windows

**실행해 보지 못한 절차다.** MinGW-w64의 GCC, Rust, Node.js가 `PATH`에 있어야 한다. PowerShell에서 실행한다.

```powershell
$P = "$PWD/.avocet/week03-pinned-40cfdff"

# 1. 기준 소스를 꺼낸다.
New-Item -ItemType Directory -Force "$P/source" | Out-Null
git -C ../avocet archive --output="$P/source.tar" 40cfdffa1e694b59bf4f99f11788d460498d6a71
tar -xf "$P/source.tar" -C "$P/source"

# 2. 기준 컴파일러를 빌드한다.
$env:CARGO_TARGET_DIR = "$P/target-windows"
$env:CARGO_PROFILE_DEV_OPT_LEVEL = "2"
cargo build --manifest-path "$P/source/Cargo.toml" --offline --locked -p avocet-cli -p avocet-rt
Remove-Item Env:CARGO_TARGET_DIR, Env:CARGO_PROFILE_DEV_OPT_LEVEL

# 3. 입력을 확인하고 기록한다.
$env:AVOCET_RT_DIR = "$P/target-windows/debug"
$env:AVOCET_BIN = "$P/target-windows/debug/avocet.exe"
node scripts/bootstrap-env.mjs --no-build --write

# 4. 1세대를 빌드하고 시험한다.
& $env:AVOCET_BIN build -o target-windows/debug/avo.exe
& $env:AVOCET_BIN test

# 5. 2세대를 빌드하고 시험한다.
New-Item -ItemType Directory -Force target-windows/bootstrap | Out-Null
target-windows/debug/avo.exe build . -o target-windows/bootstrap/avo2.exe
target-windows/bootstrap/avo2.exe test

# 6. 비교 시험을 2세대로 실행한다.
$env:AVO_BIN = "$PWD/target-windows/bootstrap/avo2.exe"
node scripts/compare-check.mjs --no-build
```

MSVC의 `cl`은 쓸 수 없다. Windows에 달린 가정은 [링크 노트](../design/link-notes.md#플랫폼별-제약)에 있다.
