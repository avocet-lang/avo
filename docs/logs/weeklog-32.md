# Week 32 개발 로그

- **주차**: 32
- **기간**: 2026-12-30
- **관련 작업 계획**: [Week 32](../weekplan/weekplan-32.md)
- **검증 환경**: [Linux x86-64](../reports/bootstrap-environment.md#linux-x86-64)

## 수행한 작업

- (W32-01) 같은 호스트와 대상에서 C 도구 체인, 소스·런타임 입력 바이트, 상대 입력 경로, 링크 출력 이름과 빌드 환경을 고정했다. 생성 C와 실행 파일 전체의 바이트 일치를 판정 기준으로 삼았다.
- (W32-02) `bootstrap.mjs --reproducible`로 2세대가 3세대를 빌드하게 하고, 두 빌드의 산출물과 SHA-256 및 기능 결과를 비교했다.
- 새 작업 디렉터리에서 입력 검사에 기존 Avo 실행 파일이 필요하던 문제를 고쳤다. 기준 컴파일러와 고정 소스가 있으면 1세대 빌드 전에도 입력을 검사한다.
- (W32-03) 고정 범위에서는 차이가 없었다. 상대·절대 경로를 바꾸면 진단용 경로가 생성 C에 들어가 해시가 달라지는 사례와 차이 조사 절차를 기록했다.
- (W32-04) Linux의 통과 판정과 Windows에서 실행할 순서를 기록했다. Windows 호스트의 기능·재현성 결과는 미확인이다.
- (W32-05) [재현성 보고서](../reports/bootstrap-reproducibility.md), [의미 규칙 추적표](../research/semantic-trace.md#sc-11-safety-sc-12-compilation), [개발 일정](../schedule.md#진행-현황)을 갱신했다.

## 검증

| 명령 또는 방법 | 결과 |
| --- | --- |
| `node scripts/bootstrap.mjs --reproducible --jobs 4` | 생성 C와 ELF가 바이트 단위로 같았다. 기준선은 두 세대가 각각 26건 일치했다. 세대 간 명령 13건과 공통 시험 21벌의 결과가 같았다. |
| 새 작업 디렉터리의 `--reproducible --no-suites` | 기존 Avo 없이 1세대부터 빌드했다. 기준선과 세대 간 비교가 통과했고 두 산출물의 해시도 전체 실행 기록과 같았다. |
| 상대·절대 입력 경로로 `trap.avo` 변환 후 생성 C 대조 | 파일을 가리키는 `F0`의 경로가 달라지는 것을 확인했다. |
| `node scripts/bootstrap-env.mjs --no-build` | 기준 소스와 환경을 확인하고 기존 줄 끝 정규화 해시가 유지됨을 확인했다. |
| 새 작업 디렉터리의 `--self-build --no-suites`와 기존 `--no-suites` | 두 모드의 기준선 비교가 통과했다. `--self-build`는 2세대와 예제의 링크·실행 및 세대 간 명령 13건도 확인했다. |

산출물과 시험의 해시는 [Linux 실행 기록](../reports/results/bootstrap-repro-linux.json)에 있다.

## 미완 항목과 차단 요인

- Windows x64 호스트와 MinGW-w64가 확보되면 [플랫폼별 재현 절차](../reports/bootstrap-reproducibility.md#재현-절차)대로 1·2세대 빌드와 2·3세대 비교를 실행한다. Windows 결과가 기록되면 W32-04와 부트스트랩 통합 상태를 판정한다.
