# Week 31 개발 로그

- **주차**: 31
- **기간**: 2026-12-30
- **관련 작업 계획**: [Week 31](../weekplan/weekplan-31.md)
- **검증 환경**: [Linux x86-64](../reports/bootstrap-environment.md#linux-x86-64)

## 수행한 작업

- (W31-01) `bootstrap.mjs --self-build`에서 고정한 Rust 기준 컴파일러로 빌드한 1세대가 같은 Avo 소스의 2세대를 빌드하도록 했다.
- (W31-02) 두 세대의 진단·실행·시험 결과를 기준선과 각각 비교하고 세대 간 결과도 직접 비교했다.
- (W31-03) [Linux와 Windows의 명령 및 도구 의존성](../reports/bootstrap-environment.md#절차)을 기록했다.
- (W31-04) 기존 미지원 경로와 남은 플랫폼 검증을 [2세대 보고서](../reports/bootstrap-stage2.md)에 기록했다.
- (W31-05) [의미 규칙 추적표](../research/semantic-trace.md#sc-11-safety-sc-12-compilation)와 [개발 일정](../schedule.md#진행-현황)을 갱신했다.
- (W31-06) Linux에서 2세대와 두 세대가 각각 생성한 예제의 링크 맵, 기호, 동적 의존성과 실행을 확인했다.

## 검증

| 명령 | 결과 |
| --- | --- |
| `node scripts/bootstrap.mjs --self-build --jobs 4` | 두 세대의 기준선 각각 26건과 세대 간 명령 13건이 일치했다. 공통 시험 21벌과 Avo 인라인 테스트 228개가 두 세대에서 같았다. Linux의 링크 독립성 검사가 통과했다. |
| `node scripts/bootstrap.mjs --self-build --no-suites --jobs 4` | 최신 스크립트에서 두 세대의 빌드, 기준선 비교, 링크 독립성 검사와 13개 명령의 세대 간 비교가 통과했다. |
| `node scripts/bootstrap.mjs --no-suites --jobs 4` | 기존 1세대 경로에서 기준선 26건이 일치했다. |
| `git diff --check` | 통과 |

상세 수치와 링크 입력은 [실행 기록](../reports/results/bootstrap-self-linux.json)에 있다.

첫 실행에서 샌드박스가 Node.js 자식 프로세스의 출력 수집을 막아 시험 요약을 읽을 수 없었다. 샌드박스 밖에서 같은 명령을 실행해 전체 결과를 수집했다.

## 미완 항목과 차단 요인

- W31-06의 Windows 검증은 Windows x64 호스트와 MinGW-w64가 확보되면 실행한다. 그때 Windows에서의 빌드, DLL 가져오기와 런타임 기호, 예제 실행 결과를 기록한다. [실행 절차](../reports/bootstrap-environment.md#windows)
- 후속 세대의 재빌드와 바이너리 재현성은 [Week 32](../weekplan/weekplan-32.md)에서 판정한다.
