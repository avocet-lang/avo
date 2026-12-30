# ABI 검증 환경: Linux x86-64

> 이 문서는 `node scripts/env-info.mjs --write`가 만든다. 손으로 고치지 않는다. 검증을 마친 시점의 기록이며 소스가 바뀔 때마다 고치지는 않는다.

- **기록일**: 2026-12-30

| 항목 | 값 |
| --- | --- |
| Node.js | v26.15.0 |
| GCC | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 |
| GCC의 대상 | x86_64-linux-gnu |
| clang | Ubuntu clang version 19.1.1 (1ubuntu1~24.04.2) |
| 어셈블러 | GNU assembler (GNU Binutils for Ubuntu) 2.42 |
| 링커 | GNU ld (GNU Binutils for Ubuntu) 2.42 |
| C 라이브러리 | ldd (Ubuntu GLIBC 2.39-0ubuntu8.14) 2.39 |
| 커널 | Linux 6.8.0-151-generic x86_64 |
| 기준 컴파일러 | avocet 0.1.7 |
| 기준 컴파일러의 SHA-256 | 15ebba1a4c23d04f6233e847bc0e7a8de26f2bdd24c5c02b04fcfbcd37c82d45 |
| 런타임 ABI | 버전 3, 지문 6b0fe713d3c13d9a |
| `runtime/`의 SHA-256 | ebb6f943889c09cce6e8ec003bd96e9d9bd0faa6dbf259e958aeaa5d6d08cfab (파일 18개) |
| `src/`의 SHA-256 | abe1a4c562aea1b4af70d25e3458adb5cb6ae42c40b61515b2ae687ae03907b4 (파일 55개) |

SHA-256은 파일 이름과 내용의 해시를 이름순으로 모아 다시 구한 값이다. 줄 끝의 차이는 무시한다.

## 다시 확인하기

기준 컴파일러를 `--avocet`으로 지정하거나 기본 위치에 두고 다음을 실행한다. `SUMMARY: PASS`가 나와야 한다.

```sh
node scripts/test-abi.mjs
node scripts/check-layout.mjs
node scripts/check-runtime-abi.mjs
node scripts/test-windows-target.mjs
node scripts/test-runtime.mjs
node scripts/compare-native.mjs
```
