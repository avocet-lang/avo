# Avo

Avo는 Avocet 언어로 작성하는 Avocet 컴파일러 프로젝트입니다. 목표는 기존 Rust 구현으로 Avo를 빌드하고, 이후 Avo가 자신의 소스 코드를 컴파일하는 셀프 호스팅을 달성하는 것입니다.

| 구현 | 소스 위치 | 실행 파일 |
| --- | --- | --- |
| Rust로 작성한 기존 Avocet 컴파일러 | `../avocet` | `avocet` |
| Avocet으로 작성하는 이 프로젝트의 컴파일러 | 이 저장소 | `avo` |

## 현재 상태

Phase 2 진행 중이며 Week 08까지 완료했습니다. Week 07부터의 결과는 Linux에서만 검증했습니다. 현재 구현된 범위는 다음과 같습니다.

- `src/source.avo`, `src/diag.avo`: 바이트 오프셋 기반 소스 위치, 줄·열(1-based Unicode scalar) 매핑, 진단 구조와 결정적 텍스트 출력
- `src/token.avo`, `src/lexer.avo`: Avocet 전체 어휘 문법(식별자·키워드·수치 리터럴·이스케이프·삼중 문자열·보간 중첩·중첩 블록/문서 주석·shebang·연산자·어휘 진단)을 처리하는 선형 시간 렉서
- `src/types.avo`, `docs/design/type-model.md`: 평탄한 배열 기반 인터닝 타입 표(SC-01), 동일성·분류 술어·`u64` 포함 정수 범위·표준 표시 이름
- `src/ast.avo`, `src/parser*.avo`: 전체 문법의 파서와 평탄한 배열 AST, 구문 진단과 오류 복구
- `src/loader.avo`, `src/check*.avo`: 다중 모듈 적재, 이름·타입 분석, 제네릭·트레잇·`impl`, 가변성과 패턴 완전성 검사
- `src/hir.avo`: 타입이 확정된 HIR과 불변식 검증기
- `src/mir.avo`, `src/lower.avo`, `src/verify.avo`: 값 생성과 초기화의 HIR → MIR 변환과 MIR 검증기
- `src/main.avo`: `avo lex|parse|check|hir|mir <file>` CLI

계약, `defer`, 비동기, FFI는 `E4017`로 거부합니다. 프로그램을 실행하거나 빌드하는 기능은 없으며 소유권 분석, C11 코드 생성과 셀프 호스팅은 아직 구현되지 않았습니다. `Avocet.toml`의 패키지 버전은 컴파일러 기능의 완성을 뜻하지 않습니다.

## 시작하기

기존 Rust 구현의 `avocet` 실행 파일이 필요합니다. `avocet`을 PATH에 추가하거나 아래 명령에서 실행 파일의 경로를 직접 지정하세요. 설치와 빌드 방법은 [기존 컴파일러 저장소](../avocet/README.md)를 참고하세요.

이 저장소의 루트에서 실행합니다.

```sh
avocet test                  # 전체 모듈 인라인 테스트 실행
avocet build                 # avo 실행 파일 빌드
avocet run -- lex <file.avo> # 지정 파일의 토큰과 어휘 진단 출력
```

이 명령은 부트스트랩용 기존 `avocet`을 사용합니다. 현재 `avo`는 `lex` 하위 명령만 제공하며, 전체 컴파일 파이프라인은 후속 주차에서 구현합니다.

## 개발 방향

Windows와 Linux를 우선 지원하고, 다른 환경은 안정성과 효율성을 확보한 뒤 확장합니다. 안정성과 정확성을 먼저 확보하고 성능 최적화는 이후에 고려합니다. 기존 구현을 기준으로 컴파일러의 각 레이어와 공통 의미 모델을 단계적으로 구현하고 검증합니다.

기존 `avocet`의 런타임과 백엔드 모듈은 재사용하지 않고 Avo의 런타임과 백엔드를 새로 구현합니다. 기존 언어 명세와 테스트는 호환성 검증에 활용합니다. Rust `avocet`은 초기 부트스트랩 컴파일러와 비교 기준으로 사용합니다.

기존 Avocet의 기준 버전은 커밋 `40cfdffa1e694b59bf4f99f11788d460498d6a71` (`v0.1.7`)이며, 이 저장소의 언어 명세는 해당 커밋의 `0.4.21`입니다.

부트스트랩 목표는 Rust로 작성된 `avocet`으로 Avocet 작성 컴파일러를 빌드한 다음, 그 결과로 다시 컴파일러를 빌드하는 것입니다. 초기 계획은 후속 빌드의 바이너리 해시를 비교하는 결정적 빌드 검증을 제안합니다. 범위, 일정, 백엔드와 재현성 기준은 아직 확정된 계획이 아닙니다.

## 저장소 구성

```text
avo/
├── Avocet.toml              # 패키지 매니페스트
├── src/
│   ├── source.avo           # 소스 파일, 스팬, 줄·열 매핑
│   ├── diag.avo             # 진단 구조와 결정적 출력
│   ├── token.avo            # 토큰·주석 종류 정의
│   ├── lexer.avo            # 선형 시간 어휘 분석기
│   ├── types.avo            # 인터닝 타입 표 (SC-01)
│   └── main.avo             # `avo lex <file>` CLI 진입점
├── scripts/
│   └── compare-lex.mjs      # 기존 컴파일러와 어휘 진단 비교 스크립트
└── docs/                    # 언어 명세, 설계 문서, 개발 계획과 일정
```

## 참고 문서

- [Avocet 언어 명세](docs/spec.md)
- [문서 안내와 관리 계획](docs/README.md)
- [개발 계획](docs/development-plan.md) · [개발 일정](docs/schedule.md)
