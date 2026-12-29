# Week 03 — 기존 컴파일러 실행 기준선

> 아래 기존 관찰은 빌드 출처가 확인되지 않은 바이너리로 수행한 이력이다. 현재 기준은 `40cfdffa1e694b59bf4f99f11788d460498d6a71`이며, [고정 커밋으로 새로 수집한 결과](pinned-40cfdff.md)를 우선한다.

조사일: 2026-12-29. 이 자료는 기존 `avocet`의 관찰 결과이며 새 Avo의 지원이나 전체 명세와의 일치를 보증하지 않는다. [구현 범위 제안](../week03-scope.md) · [의미 규칙 추적표](../semantic-trace.md)

## 환경과 출처

| 항목 | Windows | Linux |
| --- | --- | --- |
| 환경 | Windows NT 10.0.26300.0, x86-64 | Ubuntu 24.04.5 LTS, WSL2 Linux 6.6.87.2, x86-64 |
| 컴파일러 | `../avocet/target/release/avocet.exe`, `avocet 0.1.7` | `../avocet/target/debug/avocet`, `avocet 0.1.7` |
| 실행 파일 SHA-256 | `1037273409e17d83acc584689794442ac5dfc3c452c481f21524e4fa7d91f970` | `08f381efe68cb440f9470ebc7ef2060b3f257031fdd21613d0d330f917926c20` |
| 도구 | rustc 1.100.1, cargo 1.100.1, clang 23.1.7, MSYS2 cc 16.2.0 | rustc 1.100.1, cargo 1.100.1, Ubuntu clang 18.1.3 |
| 링크 | 관찰된 Debug 빌드: `rustc` | 관찰된 Debug 빌드: `cc + lld (staticlib)`, 아래 런타임 경로 지정 |

기존 소스 저장소의 조사 시점 HEAD는 `a168b7cad8493ee46fbcd724bfa16b0eb2b263b7`이고 `crates/avocet-codegen-mlir/src/lower.rs`, `lower/rvalues.rs`에 미커밋 수정, `lower/calls.rs`에 미추적 파일이 있었다. **두 실행 파일이 이 HEAD 또는 서로 같은 소스에서 빌드됐는지는 확인하지 못했다.** 동일 버전 문자열은 동일 바이너리의 증거가 아니다. 소스 저장소와 기존 산출물은 변경하지 않았다.

조사 진행 중 외부 저장소 HEAD가 `eecea8db7bcf37095eaee4b975a0c61480b1fb3b`로 바뀌었다. 작업 종료 전 두 컴파일러 실행 파일과 기존 테스트 입력의 해시를 다시 확인해 동일함을 확인했다. 다만 별도 Linux 런타임의 빌드 중 소스 트리가 바뀌지 않았는지와 정확한 소스 커밋은 확정할 수 없다. 아래 런타임 해시는 당시 산출물 식별자로만 사용하며, 이후 수집한 고정 커밋 기준선은 위 링크를 따른다.

기존 테스트 [while sum](../../../../avocet/tests/ui/pass/alpha3_col_06_while_sum.avo)의 SHA-256은 `b05fbcaa16192d25d63220381231d39dd50376d1771310c8c0528619dd6bbb97`이었다. 조사 당시의 로컬 명세와 기존 영문 명세는 SHA-256 `40a64fbbdc420998229421a5f9c22e064ee97827e9559208c770bf5e2173466d`을 가졌다. 현재 로컬 명세는 기준 커밋의 `0.4.21`로 변경되었다. 당시 테스트·명세와 실행 파일의 정확한 빌드 관계는 미확인이다.

## 관찰 결과

각 셀은 종료 코드와 핵심 결과다. 전체 표준 출력·표준 오류·종료 코드는 [Windows 결과](results/windows-complete.json), [Linux 결과](results/linux-complete.json)에 보존했다. 절대 경로와 시간은 실행 환경에 따라 달라진다.

| 명령과 입력 | Windows | Linux | 관련 조사 단위 |
| --- | --- | --- | --- |
| `check good.avo` | 0, 오류 0 | 0, 오류 0 | T-01, X-02 |
| `test good.avo` | 0, 1건 통과 | 0, 1건 통과 | X-01, X-02 |
| 기존 while sum `test` | 0, 1건 통과 | 0, 1건 통과 | X-02 |
| `check type-error.avo` | 1, E4001 | 1, E4001 | T-01, S-01 |
| `check alias-error.avo` | 1, E2041 | 1, E2041 | O-02 |
| `check scoped-error.avo` | 1, E2044 | 1, E2044 | T-04, O-04 |
| `check syntax-error.avo` | 1, E1021·E1020·E1024·E1020 | 1, 동일 코드 순서 | K-01 |
| `build good.avo`, 생성 프로그램 실행 | 각각 0; 출력 `10` | 각각 0; 출력 `10` | X-02, K-03 |
| `build trap.avo`, 생성 프로그램 실행 | 빌드 0; 실행 101, E3020 | 빌드 0; 실행 101, E3020 | R-02 |
| 없는 LLVM 경로 지정 후 `build --release` | 2, LLVM unavailable | 2, LLVM unavailable | K-03, D-03 |
| 같은 조건에서 `--allow-cranelift-fallback` 추가 | 0, 경고와 Cranelift fallback | 0, 경고와 Cranelift fallback | K-03, D-03 |

오류 검사는 `--error-format ai-json`을 사용했다. 스코프 한정 타입의 결과는 프런트엔드 진단 사례이며 ReleasePlanner의 독립적인 방어선까지 실행해 검증한 것은 아니다. 기존 README의 자동 폴백 설명과 달리 **지정된 LLVM 경로가 존재하지 않는 실험 조건**에서는 두 실행 파일 모두 기본 Release가 실패하고 명시적 폴백만 성공했다. 이 결과를 모든 LLVM 장애나 다른 버전에 일반화하지 않는다.

## 추적 관계와 미해결 사항

- [구현·테스트 대응표](../implementation-map.md)의 규칙 ID 38개와 대표 링크를 확인했다. K-04의 자기 빌드 세대 해시 비교 테스트는 위치를 찾지 못해 공백으로 남아 있다. 링크 존재는 해당 테스트의 전체 적용 범위나 통과를 뜻하지 않는다.
- 이 실행에서는 위 표에 연결한 규칙만 표본으로 다뤘다. 나머지 규칙의 경계, 런타임 ABI, 모든 백엔드 및 실패 경로는 미검증이다. 특히 D-01의 ReleasePlanner 이중 방어선, D-02의 표준 라이브러리 정의 불일치 재집계, D-04의 Pool generation 경계는 후속 조사에 남긴다.
- D-03의 기본 실패·명시적 폴백은 표에 기록한 조건과 두 바이너리에서 재현했다. 외부 README와 현행 명세의 불일치는 확인되었으나 외부 저장소의 문서를 수정하지 않았다.

## Linux 환경 문제와 해결

WSL 비로그인 셸의 첫 실행에서는 `rustc`가 PATH에 없어 빌드가 실패했다([출력](results/linux.json)). 로그인 셸에서 다시 실행하자 이번에는 기존 공유 `target`에서 Windows용 `avocet-rt`를 선택해 `E0461`이 발생했다([출력](results/linux-with-rust-path.json)). 이후 네트워크 없이 별도 `CARGO_TARGET_DIR`에 Linux 런타임을 빌드하고 `AVOCET_RT_DIR`로 지정해 최종 결과를 얻었다. 이때 런타임 staticlib의 SHA-256은 `4090cb8454d6a4c8b77f522a5495f5d879144dc824dc7af57a4ed59b18dd530`이었다. 런타임은 위의 현재 작업 트리에서 별도 빌드한 것이므로 Linux 컴파일러 바이너리와 완전히 같은 소스 상태라고 가정하지 않는다.

## 재현 절차

아래 스크립트는 실행할 컴파일러와 **아직 존재하지 않는 출력 디렉터리**를 받는다. 각 명령의 종료 코드와 출력 파일을 만들며, 실행 파일은 시스템 임시 디렉터리에 생성하고 위치를 표시한다. 재현 시 임시 경로·시간·객체 크기 및 도구 버전은 달라질 수 있다. Linux에서 기존 테스트 경로는 같은 부모의 `../avocet` 저장소를 전제로 한다.

Windows PowerShell, 저장소 루트:

```powershell
.\docs\research\baseline\run-windows.ps1 -Compiler 'C:\avocet\avocet\target\release\avocet.exe' -OutputDirectory '.\baseline-windows-new'
```

Linux 셸, 저장소 루트. `avocet`과 별도로 호환되는 Linux 런타임을 준비해야 한다. 아래는 조사 당시 사용한 경로이며 다른 환경에서는 변경한다.

```sh
cd /mnt/c/avocet/avocet
CARGO_TARGET_DIR=/mnt/c/avocet/avo/.avocet/week03-linux-target cargo build --offline --locked -p avocet-rt
cd /mnt/c/avocet/avo
AVOCET_RT_DIR=/mnt/c/avocet/avo/.avocet/week03-linux-target/debug \
  sh docs/research/baseline/run-linux.sh /mnt/c/avocet/avocet/target/debug/avocet /mnt/c/avocet/avo/baseline-linux-new
```

Linux에서는 `rustc`와 C 링크 도구가 PATH에 있어야 한다. 런타임을 다시 빌드하면 소스·도구 체인과 해시를 다시 기록해야 한다. 스크립트는 없는 `AVOCET_LLVM_CLANG` 경로를 자식 명령에만 지정해 Release 오류와 폴백을 시험한다. 빌드 실패 시 해당 실행 명령은 건너뛰며 결과가 없음을 뜻한다.
