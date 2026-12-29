# Week 05 개발 로그

- **주차**: 05
- **기간**: 2026-12-29
- **관련 작업 계획**: [Week 05](../weekplan/weekplan-05.md)

## 수행한 작업

- (J05-01) 타입 호환성, `T`→`T?` 주입, 명시적 수치 변환의 [규칙](../design/type-compatibility.md)을 정의하였다. (W05-01)
- (J05-02) 전체 문법의 AST와 파서를 `src/ast.avo`, `src/parser*.avo`에 구현하고 `avo parse` 덤프를 추가하였다. 중첩 깊이는 128로 제한한다. (W05-02)
- (J05-03) `src/check.avo`, `src/check_env.avo`에서 스칼라·문자열 범위의 이름·타입 검사를 연결하였다. 식별 타입과 심볼을 식마다 기록한다. (W05-03)
- (J05-04) `scripts/lib.mjs`와 `scripts/compare-parse.mjs`를 작성하고 비교 스크립트에 WSL용 `--linux` 모드를 추가하였다. (W05-04)

구현은 Antigravity가, 검토와 Linux 검증은 Claude Code가 수행하였다.

## 검증

| 대상 | 방법 및 실행 환경 | 결과와 근거 |
| --- | --- | --- |
| 인라인 테스트 | 기준 커밋 `avocet test`, Windows와 WSL | 양쪽 36건 통과 |
| 구문 | `node scripts/compare-parse.mjs`와 `--linux` | 양쪽 정상 파일 283/283, `fail_syntax` 32/32 (진단 110건의 코드·순서·위치 일치) |
| 어휘 | `node scripts/compare-lex.mjs`와 `--linux` | 양쪽 통과 |
| 타입 오류 | `tests/check/scalar_errors.avo`를 기준 구현과 수동 비교, Windows | 3건 불일치. 아래 참조 |

## 미완 항목과 차단 요인

`tests/check/scalar_errors.avo`에서 다음 차이가 남았으며 Week 06의 첫 작업으로 수정한다.

1. `const C: u8 = 1 << 8`: 기준은 `E4001`, Avo는 `E3024`.
2. 반환 타입이 있는 함수가 `else` 없는 `if`로 끝날 때: 기준은 해당 식의 `E4001`, Avo는 함수의 `E4006`.
3. `if`/`else` 갈래 불일치의 위치: 기준은 마지막 식, Avo는 블록.

복합 타입, 모듈, 제네릭 등은 `E4017`로 거부하며 Week 06–07에서 구현한다. 부동소수 상수의 정적 범위 검사는 아직 없다.

## 결정 사항과 관련 자료

진단은 소스 위치 순서로 안정 정렬해 출력한다. 기준 구현의 출력 순서와 맞추기 위한 것이다.

## 다음 작업과 일정 변경

Week 06에서 복합 타입 검사, 모듈 적재와 HIR을 구현한다.
