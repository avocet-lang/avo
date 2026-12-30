# Week 30 개발 로그

- **주차**: 30
- **기간**: 2026-12-30
- **관련 작업 계획**: [Week 30](../weekplan/weekplan-30.md)
- **검증 환경**: [Linux x86-64](../reports/bootstrap-environment.md#linux-x86-64). Windows에서는 실행하지 못했다.

## 수행한 작업

- (W30-01) `scripts/bootstrap.mjs`가 고정한 기준 컴파일러로 Avo를 빌드하고 크기, 해시, 라이브러리, 기준 구현의 기호 수를 [JSON](../reports/results/bootstrap-linux.json)으로 남긴다.
- (W30-02) 1세대의 진단과 실행 결과를 Week 03의 기준선과 비교하고, 1세대와 그 결과물의 의존성을 [보고서](../reports/bootstrap-stage1.md)에 적었다.
- (W30-03) Linux에서 모든 시험을 실행하고 차이를 분류했다. Avo 자신의 테스트를 Windows용 코드로 만들어 Linux에서 실행했다. Windows 호스트에서 빌드하지 못해 이 항목은 열어 둔다.
- (W30-04) 고쳐야 할 실패는 없었다. Windows 호스트를 차단 항목으로 기록했다.
- (W30-05) 이 로그와 추적표, 일정, README, 재현 절차를 갱신했다.

## 검증

| 대상 | 결과 |
| --- | --- |
| `node scripts/bootstrap.mjs` | 기준선 26건(Linux와 Windows의 기록 13건씩)과 같음. 시험 22벌 통과 |
| `node scripts/test-windows-target.mjs --no-build` | Avo의 테스트 228개를 포함한 171개와 런타임 시험 7벌 통과 |

## 결정과 문제 해결

1. Windows에서 기록한 기준선도 Linux의 1세대와 비교한다. 진단과 출력은 운영체제에 달리지 않아야 하기 때문이다.
2. 실행 파일의 해시는 기록만 한다. 기준 컴파일러를 빌드한 경로에 따라 달라지므로 통과 조건으로 쓰지 않는다.
3. 시험의 요약과 해시만 저장하고 기계나 사용자의 이름과 경로는 저장하지 않는다.

## 미완 항목과 차단 요인

- Windows 호스트가 없어 1세대를 빌드하지 못했다. 운영체제 계층과 링크는 Linux에서 대신 확인할 수 없다.

## 다음 작업과 일정 변경

[Week 31](../weekplan/weekplan-31.md)에서 2세대를 빌드해 세대 사이의 결과와 기준 구현으로부터의 독립성을 확인한다.
