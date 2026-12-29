# 기준 커밋 40cfdff 실행 기준선

기준: 기존 Avocet 커밋 `40cfdffa1e694b59bf4f99f11788d460498d6a71` (`v0.1.7`). 이전 [출처 미확정 바이너리의 실행 결과](README.md)는 이력으로 보존하며 이 문서의 결과를 우선한다. 조사일: 2026-12-29.

## 출처와 환경

기존 저장소의 작업 트리는 수정 중이므로 해당 커밋을 `git archive`로 별도 디렉터리에 추출했다. 빌드 후 추출된 추적 파일 **1,645개**의 Git blob 해시를 기준 커밋의 트리와 대조해 불일치가 없음을 확인했다. 각 플랫폼의 빌드 출력 디렉터리는 별도로 두고 `cargo build --offline --locked -p avocet-cli -p avocet-rt`를 실행했다. 기존 저장소의 작업 트리나 빌드 산출물은 사용하거나 변경하지 않았다.

| 항목 | Windows | Linux |
| --- | --- | --- |
| 환경 | Windows NT 10.0.26300.0, x86-64 | Ubuntu 24.04.5 LTS, WSL2 Linux 6.6.87.2, x86-64 |
| 컴파일러 SHA-256 | `eca29b2da34e798190e3e86d9056e46e3f7527231367d88bf78f2c27c0db792b` | `fc29eb12cf7632a03fbf577e0340fe73efc3849466d25d1390483c797f482ae1` |
| 컴파일러 빌드 | `avocet 0.1.7`, Cargo Debug, 기본 기능 | `avocet 0.1.7`, Cargo Debug, 기본 기능 |
| Rust | rustc 1.100.1, cargo 1.100.1 | rustc 1.100.1, cargo 1.100.1 |
| 명시한 런타임 경로 | 별도 Windows `target-windows/debug` | 별도 Linux `target-linux/debug` |
| 관찰된 프로그램 링크 | `rustc`와 런타임 | `cc + lld`와 staticlib |

공통 `Cargo.lock`의 SHA-256은 `3da75cebee0107a0d49e2f68562adab2a60ebce1d4daf92a452593bddb7aa278`, 기준 압축 명세 `0.4.21`의 SHA-256은 `9ed3b38d96b329a86394e6194d43d1014f20af8c4979e21fa1aec6db6303ed67`이다. 기존 while sum 테스트 파일의 SHA-256은 `ea6401eadbbb96f6a389fa38833c0f9a406e51c235e6bfba437665cc33c25248`이다. 실행에 사용한 런타임 후보의 SHA-256은 Windows `libavocet_rt.rlib`이 `d0dbdb57cea064918519979280aabcdddb1d2f798931026feb1662085c297ac7`, Linux `libavocet_rt.a`가 `1a21adef4481dccec4c0263376cbe94a28d57703eba5811d54620340c1b7efdb`다. 해시는 산출물 식별값이며 빌드 간 바이너리 결정성을 의미하지 않는다.

## 실행 결과

동일한 로컬 입력과 같은 기준 커밋의 기존 테스트를 양쪽에서 실행했다. [Windows 전체 출력](results/pinned-40cfdff-windows.json) · [Linux 전체 출력](results/pinned-40cfdff-linux.json). 각 JSON의 `exit`, `stdout`, `stderr`는 관찰값이며 절대 경로·컴파일 시간·객체 크기는 환경에 따라 바뀐다.

| 명령·사례 | 양쪽에서 관찰한 결과 |
| --- | --- |
| 정상 프로그램 `check`, `test`, `build`, 실행 | 모두 종료 0; 테스트 1건 통과, 실행 출력 `10` |
| 기준 커밋의 while sum 테스트 | 종료 0; 1건 통과 |
| 타입·별칭·scope-bound 오류 | 각각 종료 1; E4001, E2041, E2044 |
| 구문 오류 | 종료 1; E1021, E1020, E1024, E1020 순서 |
| 0 나눗셈 프로그램 | 빌드 0; 실행 101, E3020 |
| 존재하지 않는 LLVM 경로의 Release | 기본 종료 2; 명시적 Cranelift 폴백은 경고 후 종료 0 |
| `1 + 2 << 3` 실행 | 빌드·실행 종료 0; 출력 `24` |

이 결과는 선택한 사례와 도구 환경의 관찰이며, 전체 명세·플랫폼·백엔드의 동등성이나 `avo`의 구현 완료를 뜻하지 않는다.

## 명세와 문법의 불일치: P40-01

기준 커밋의 [압축 명세 §5](../../spec.md#5-contracts--inline-tests)는 시프트가 덧셈보다 우선한다고 기술한다. 이 규칙을 `1 + 2 << 3`에 적용하면 `1 + (2 << 3)`으로 `17`이다. 반면 같은 커밋의 `docs/spec/grammar-ebnf.md`는 `ShiftExpr → RangeExpr → AddExpr` 순서로 덧셈을 더 강하게 묶고, `crates/avocet-parser/src/parser.rs`는 시프트 결합력 55, 덧셈 결합력 60을 사용한다. 두 플랫폼의 [관찰 사례](cases/precedence.avo)는 `(1 + 2) << 3`의 결과인 `24`였다.

문법과 구현의 관찰은 일치하지만 압축 명세와 충돌한다. 어느 규칙을 Avo의 계약으로 채택할지는 미결정이며, 명세를 임의로 고치거나 실행 결과만으로 판정하지 않는다. 고정된 원문은 기존 저장소에서 `git show 40cfdff:docs/spec/grammar-ebnf.md`와 `git show 40cfdff:crates/avocet-parser/src/parser.rs`로 확인할 수 있다.

## 재현 방법

기존 저장소의 정확한 커밋이 있어야 한다. 아래 Windows PowerShell 예시는 새 디렉터리에서 수행하며 기존 `target`이나 현재 작업 트리를 건드리지 않는다. 실행할 때마다 새 출력 디렉터리를 사용한다.

```powershell
$base = Join-Path (Get-Location) '.avocet/week03-40-repro'
New-Item -ItemType Directory -Path (Join-Path $base 'source')
git -C ../avocet archive --format=tar --output="$base/source.tar" 40cfdffa1e694b59bf4f99f11788d460498d6a71
tar -xf "$base/source.tar" -C "$base/source"
$env:CARGO_TARGET_DIR = "$base/target-windows"
cargo build --manifest-path "$base/source/Cargo.toml" --offline --locked -p avocet-cli -p avocet-rt
$env:AVOCET_RT_DIR = "$base/target-windows/debug"
.\docs\research\baseline\run-windows.ps1 -Compiler "$base/target-windows/debug/avocet.exe" -OutputDirectory "$base/results-windows" -ExistingTest "$base/source/tests/ui/pass/alpha3_col_06_while_sum.avo"
.\docs\research\baseline\pack-results.ps1 -InputDirectory "$base/results-windows" -OutputFile "$base/windows.json"
.\docs\research\baseline\verify-results.ps1 -Results "$base/windows.json"
```

Linux에서는 같은 스냅샷의 Linux용 런타임과 컴파일러를 별도 빌드하고 해당 런타임 경로를 지정한다. `rustc`·`cargo`·C 링크 도구가 PATH에 있어야 한다.

```sh
base=/mnt/c/avocet/avo/.avocet/week03-40-repro
cd "$base/source"
CARGO_TARGET_DIR="$base/target-linux" CARGO_INCREMENTAL=0 cargo build --offline --locked -p avocet-cli -p avocet-rt
cd /mnt/c/avocet/avo
AVOCET_RT_DIR="$base/target-linux/debug" sh docs/research/baseline/run-linux.sh \
  "$base/target-linux/debug/avocet" "$base/results-linux" \
  "$base/source/tests/ui/pass/alpha3_col_06_while_sum.avo"
```

생성된 `results-linux`는 Windows PowerShell의 `pack-results.ps1`과 `verify-results.ps1`로 묶고 확인할 수 있다. 검증기는 이 표본의 관찰값만 검사하며 P40-01의 올바른 언어 규칙을 결정하지 않는다. 실험의 산출 실행 파일은 임시 디렉터리에 남고 스크립트가 그 위치를 출력한다.
