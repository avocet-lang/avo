# 기존 Avocet 문서 목록과 조사 기준

> 이 목록은 기준 커밋 지정 전의 조사 이력이다. 현재 기준인 `40cfdff`의 문서는 [별도 목록](source-inventory-40cfdff.md)을 따른다.

조사일: 2026-12-29. 기준 저장소: `../avocet`, HEAD `4eeb47a8cfe85e0d12ccd0cda9227ba48af606ec`, Rust workspace 버전 `0.1.7`. 이 버전은 개별 문서의 독립 버전이 아니다. 목록은 조사 시점 파일의 SHA-256으로 내용을 식별한다. Rust 작업 트리에 코드 수정 1건이 있었으며 조사 대상 문서는 수정되지 않았다.

이 조사 당시 이 저장소의 `docs/spec.md`는 `spec/avocet-spec.md`와 SHA-256이 동일했고 명세 메타데이터 버전은 `0.4.23`이었다. 현재 로컬 명세는 기준 커밋의 `0.4.21`이다. RFC·ADR·설계의 당시 상태와 문서 관계는 각 파일 및 각 디렉터리의 README를 확인한다. RFC 승인은 구현 완료와 같지 않다.

범위: 기존 저장소의 `docs/spec`, `docs/rfcs`, `docs/adr`, `docs/design` 아래 모든 파일(하위 폴더 포함). 목록은 문서 식별 자료이며 각 파일의 세부 구현이나 테스트를 검증했다는 뜻은 아니다.

## spec

| 문서 | SHA-256 |
| --- | --- |
| [spec/ai-json-v1.0.schema.json](../../../avocet/docs/spec/ai-json-v1.0.schema.json) | `b56737abab40adca2bb45a33e64f016f6996582ec8d06e1ace77a74d049f82a8` |
| [spec/avocet-spec.ko.md](../../../avocet/docs/spec/avocet-spec.ko.md) | `1b906258798b5c625ffec187e9051a06e3a109548703cafc4959367f2a841e71` |
| [spec/avocet-spec.md](../../../avocet/docs/spec/avocet-spec.md) | `40a64fbbdc420998229421a5f9c22e064ee97827e9559208c770bf5e2173466d` |
| [spec/grammar-ebnf.md](../../../avocet/docs/spec/grammar-ebnf.md) | `f8f0241f93d3fce056921018c99cfcae4f54236a6deb8ac69a616fd67fc37148` |
| [spec/package-manifest.ko.md](../../../avocet/docs/spec/package-manifest.ko.md) | `8583a09ff4f03c89395f28572a886211e0dbb8989e0eae20cbaabcba3d0ff29e` |
| [spec/package-manifest.md](../../../avocet/docs/spec/package-manifest.md) | `76847be4b9e418d3cdc37c35fea79c14bf413577a8b7339cb07e675ae3408c95` |
| [spec/README.md](../../../avocet/docs/spec/README.md) | `7c69e1eccfcffe661cb8a74181320f465e3e8698244e7ca6b863ab38fd9d3ebb` |

## rfcs

| 문서 | SHA-256 |
| --- | --- |
| [rfcs/0001-memory-mvs-perceus.md](../../../avocet/docs/rfcs/0001-memory-mvs-perceus.md) | `c0d9176d02ad7626b4fc429c188e96211b98f103b01c4caffeb02984a874c3a5` |
| [rfcs/0002-ai-json-and-mcp.md](../../../avocet/docs/rfcs/0002-ai-json-and-mcp.md) | `022778bae7665b26e0e9e28b02a8ae3c8eea4c4391adab35556f7b23d5994d9b` |
| [rfcs/0003-backend-mlir-llvm.md](../../../avocet/docs/rfcs/0003-backend-mlir-llvm.md) | `b0dd8da23f98cc222f5fa3ffb861536ea6b13f8c90725a56d0332b54b901caf5` |
| [rfcs/0004-zero-cost-ffi.md](../../../avocet/docs/rfcs/0004-zero-cost-ffi.md) | `310cd3c3470cfff6aa29a11d8318ed1ae2b0aff8fbe3f54af8b39cf684573e2e` |
| [rfcs/0005-avocet-hal-runtime.md](../../../avocet/docs/rfcs/0005-avocet-hal-runtime.md) | `f0bd7669677e6bdeabbb649f9d77807c8595ed00c2757a3f070df4fff0b3205a` |
| [rfcs/0006-self-hosting-compiler.md](../../../avocet/docs/rfcs/0006-self-hosting-compiler.md) | `0208da747eae2f6bbde11a9330b1386fe49b33ad0c606b624f3890422faf2ad4` |
| [rfcs/0007-checked-integer-arithmetic.md](../../../avocet/docs/rfcs/0007-checked-integer-arithmetic.md) | `7df7ced73e1d217d020d1c5be0d59d36d6afc572ebfad6a90fc4f1d9febe3507` |
| [rfcs/0008-generic-map-value-storage.md](../../../avocet/docs/rfcs/0008-generic-map-value-storage.md) | `9aeac97ae2e9c290a7f1c37309e0d7d342a0602d9e5ea560fb163f507faccf90` |
| [rfcs/0009-list-index-out-of-bounds.md](../../../avocet/docs/rfcs/0009-list-index-out-of-bounds.md) | `bd0bc5d88d2a16bf17e181421c80b27ddc63d268e9a6c81e0805f60285c5c5c3` |
| [rfcs/0010-document-comments.md](../../../avocet/docs/rfcs/0010-document-comments.md) | `6da3ebf34a0a80725d9cb0eeddff359814bdccd92200d706c8553164aa7cac1d` |
| [rfcs/0011-borrowed-sort-comparator-elements.md](../../../avocet/docs/rfcs/0011-borrowed-sort-comparator-elements.md) | `a053997f39cdf6cf45eee4602e2a3d5d7c9d507a894eb51bfd234201099952f2` |
| [rfcs/0012-llvm-list-alias-metadata.md](../../../avocet/docs/rfcs/0012-llvm-list-alias-metadata.md) | `405f7020793b31392f0bc7df2d45a488cef00a2370d9ebe183ce421759648f89` |
| [rfcs/0013-sort-merge-element-moves.md](../../../avocet/docs/rfcs/0013-sort-merge-element-moves.md) | `6cfc17692c2e77c54ba64a93b1a93d50f622af20cd06661e11c61ee11b6aa89d` |
| [rfcs/0014-list-index-write-bounds.md](../../../avocet/docs/rfcs/0014-list-index-write-bounds.md) | `b7feca783bef98c0280441e3411d5f41f72d4490d0701c64d905b1576ea64b2f` |
| [rfcs/0015-incremental-mcp-native-selection.md](../../../avocet/docs/rfcs/0015-incremental-mcp-native-selection.md) | `b005e6ca23468b8504952e203ea0de7f508b843acad8a13bfdac860068ec2c6c` |
| [rfcs/0016-incremental-mcp-project-index.md](../../../avocet/docs/rfcs/0016-incremental-mcp-project-index.md) | `5ac8332d6bf3ab2a5c7b466958944fd1e2df21197d5c923d1ef7700da725cc33` |
| [rfcs/0017-functional-iteration-and-early-termination.md](../../../avocet/docs/rfcs/0017-functional-iteration-and-early-termination.md) | `3c705f9561b374202dd8145b6fbcc1936dd34e20ec9f8204c7376543aa4047c6` |
| [rfcs/0018-common-iteration-design.md](../../../avocet/docs/rfcs/0018-common-iteration-design.md) | `7645e53fc2f231275a4d062513b3669628c5d23525f7a7c31f1018dd1237a5ae` |
| [rfcs/0019-structural-value-comparison.md](../../../avocet/docs/rfcs/0019-structural-value-comparison.md) | `4260e13b396120810523ea3652a7ef061dcc91a7a5c5054a1e98b6c67f3c62f6` |
| [rfcs/0020-language-attributes.md](../../../avocet/docs/rfcs/0020-language-attributes.md) | `950f0d4f2f5b8cb77de85cd203aebb5442ee2becbb1dc5d7de1089ab61723e32` |
| [rfcs/0021-memory-exhaustion-optimization-policy.md](../../../avocet/docs/rfcs/0021-memory-exhaustion-optimization-policy.md) | `ebfc107dcfb9390502310717bcf7349572ab64ef5d24b0011940e9590a369544` |
| [rfcs/0022-unified-numeric-operations-and-arithmetic-semantics.md](../../../avocet/docs/rfcs/0022-unified-numeric-operations-and-arithmetic-semantics.md) | `16a9a2477496edec62078678224422a8faca80d1b3235530f4b9532c8b2eabe1` |
| [rfcs/0023-pool-id-identity-stability-and-generation-exhaustion.md](../../../avocet/docs/rfcs/0023-pool-id-identity-stability-and-generation-exhaustion.md) | `b904e245114caab2400d3d5223f798fff483c20e0d0c667ee2e1b296a5b872e8` |
| [rfcs/0024-package-resolution-and-update.md](../../../avocet/docs/rfcs/0024-package-resolution-and-update.md) | `420eda53555f9b921d920aab1c98caf34b07c5639994fe342271ddb1ed590994` |
| [rfcs/0025-unified-value-storage-and-release.md](../../../avocet/docs/rfcs/0025-unified-value-storage-and-release.md) | `f5e291bfbbd0cf55fe61a9d2d706b7a97618edf5a791b591c2d3632b638fbdbf` |
| [rfcs/0026-avocet-stdlib-and-builtin-bindings.md](../../../avocet/docs/rfcs/0026-avocet-stdlib-and-builtin-bindings.md) | `28a42d40abc37797cb4ab798ef14f61d18cb68961ae9de3fed37ce21fc402118` |
| [rfcs/0027-pool64.md](../../../avocet/docs/rfcs/0027-pool64.md) | `a3c477e760517c713e84135c588aa1684c3f1ca8612a8308ac98e2052d4b4fb0` |
| [rfcs/0028-struct-field-visibility.md](../../../avocet/docs/rfcs/0028-struct-field-visibility.md) | `59750c5df56f13500de58ca4b08ae34ac1f8c7b33efdd455791f3caa0c7ab0f5` |
| [rfcs/0029-native-build-support.md](../../../avocet/docs/rfcs/0029-native-build-support.md) | `5f55b8529573b936faad08b4ebe3abafdade918ca05264f258e3b7674746b715` |
| [rfcs/0030-contract-clause-calls.md](../../../avocet/docs/rfcs/0030-contract-clause-calls.md) | `9e95deafd81a5fca303ed467d916fba40dd17b6c1bad2b9599faa04118be0343` |
| [rfcs/0031-native-tensor-abi.md](../../../avocet/docs/rfcs/0031-native-tensor-abi.md) | `25ba31bfeb7a063b0a3a8bc2ad1a3806912d8ddf2abe3cd22fdbf1256d23d20f` |
| [rfcs/README.md](../../../avocet/docs/rfcs/README.md) | `659e171677d3838d281ca291eb78f2a357f3ea1084e7a854b5b42b1a09d68440` |

## adr

| 문서 | SHA-256 |
| --- | --- |
| [adr/0001-mutable-value-semantics.md](../../../avocet/docs/adr/0001-mutable-value-semantics.md) | `2bffa34e2be1ba9641e7821a55e8aea6b96f3672b7e5006d3c92b0763244f6a0` |
| [adr/0002-perceus-memory-management.md](../../../avocet/docs/adr/0002-perceus-memory-management.md) | `44cdfd783d80b32c7cc7869df72a76edf124ce2230e13d3d94b94cff2855801a` |
| [adr/0003-dual-native-backend.md](../../../avocet/docs/adr/0003-dual-native-backend.md) | `c4c3a3c0569c5fc64b30388d537d5295d39a8cafbf2886fbec9c99bf9de820ea` |
| [adr/0004-pool-identity.md](../../../avocet/docs/adr/0004-pool-identity.md) | `c5c0598f375695a55556c3290d4c9ee466a7bacbfe87f64535730fdba8ffab15` |
| [adr/0005-language-name-avocet.md](../../../avocet/docs/adr/0005-language-name-avocet.md) | `4505781efdf69131ed9bac5aee547eba23b9aad0bb62d2d2602fe472bb02a22d` |
| [adr/0006-common-value-layout.md](../../../avocet/docs/adr/0006-common-value-layout.md) | `2e8f01dd4705c75c26681ec2411b526cfa9acd0cfb65ead3f4513072e10e79fc` |
| [adr/0007-checked-integer-arithmetic.md](../../../avocet/docs/adr/0007-checked-integer-arithmetic.md) | `53bdbc5b4fefd5e54ebb39b11fe5d198bae7af3a8865f07ddb12005f7b10b9eb` |
| [adr/0008-native-check-rejected-bodies.md](../../../avocet/docs/adr/0008-native-check-rejected-bodies.md) | `cc049480269cd1364e58362da2456500d73adc7b5d5f4b641656cfd25242fae2` |
| [adr/0009-list-index-out-of-bounds.md](../../../avocet/docs/adr/0009-list-index-out-of-bounds.md) | `94d20fd523103ee88354d6dbdb9e1a5038eeee4dd581aa1206056151f21058be` |
| [adr/0010-document-comments.md](../../../avocet/docs/adr/0010-document-comments.md) | `d9e77c827c6e4b8c92ba08b731f3fb2449d69e89e3f49cebfc3ab147062ffef1` |
| [adr/0011-borrowed-sort-comparator-elements.md](../../../avocet/docs/adr/0011-borrowed-sort-comparator-elements.md) | `64b2deed1b25b791440c6b7ecc28d5640ff1c0d5462cea30b695293b0a63c984` |
| [adr/0012-llvm-list-tbaa.md](../../../avocet/docs/adr/0012-llvm-list-tbaa.md) | `7dba6720c8d79372ca5ce19cbdecf6699520f529535cf7b9d431ccff4f29f187` |
| [adr/0013-sort-merge-element-moves.md](../../../avocet/docs/adr/0013-sort-merge-element-moves.md) | `6e560d5482d696335ff5ea7fc589d9913f30e9067aff7f875100899b887b36c9` |
| [adr/0014-list-index-write-bounds.md](../../../avocet/docs/adr/0014-list-index-write-bounds.md) | `8ba687cc85dfe5a4c2fc30f5cd7c923a908ea84f6a5515a9bc7987359ec14dd0` |
| [adr/0015-incremental-mcp-native-selection.md](../../../avocet/docs/adr/0015-incremental-mcp-native-selection.md) | `acba5cf9c5077caed72024a1b5e74e931687d09b034de48fe5fc94425c763119` |
| [adr/0016-mcp-project-index-cache.md](../../../avocet/docs/adr/0016-mcp-project-index-cache.md) | `dccc564e9b92835ea505cbcb310d3b5a696a13d651490e02023df0ca58603edf` |
| [adr/0017-defer-lang-2-until-iteration-rfc-review.md](../../../avocet/docs/adr/0017-defer-lang-2-until-iteration-rfc-review.md) | `a7f1831681a94331e691af7f22e11c7ac8aad372fdda50a6bc493692f686248a` |
| [adr/0018-generic-map-value-storage.md](../../../avocet/docs/adr/0018-generic-map-value-storage.md) | `ae842578e1bfee9db64b49a58121f7fffd604f3220e2f23eb22d56466c720a5c` |
| [adr/0019-common-iteration-semantics.md](../../../avocet/docs/adr/0019-common-iteration-semantics.md) | `35e996411ba3584156825ee175f5dec15212b9f11f6e149850da1fc3fc9cf9ba` |
| [adr/0020-language-attributes.md](../../../avocet/docs/adr/0020-language-attributes.md) | `5618459f4473414739393b54d1fcc5e25432da3d75f0fc3806f39f11bff889e8` |
| [adr/0021-structural-value-equality.md](../../../avocet/docs/adr/0021-structural-value-equality.md) | `d4bd61aea0fe783b3ae86deb291d5f9ae7ab11fcb7d7941f28c2ca0a81182659` |
| [adr/0022-build-and-run-diagnostic-reports.md](../../../avocet/docs/adr/0022-build-and-run-diagnostic-reports.md) | `aaa04e58b30ba2e3b8fc44fe0d1f8fd3f303b1b7bb0959fb27ed75e8b6e64422` |
| [adr/0023-persistent-object-cache.md](../../../avocet/docs/adr/0023-persistent-object-cache.md) | `b8950ea15bdd208efecae855e1d1a8c21c0e2c799d5b5d01a54200ff72a19144` |
| [adr/0024-structural-equality-functions.md](../../../avocet/docs/adr/0024-structural-equality-functions.md) | `ea55192ad4af3dbce37a409850e27a2935c9d987542c93388100d1f815461f94` |
| [adr/0025-unified-value-storage-and-release.md](../../../avocet/docs/adr/0025-unified-value-storage-and-release.md) | `1e1201205b313739f58edf2a9e4d21b22c309a214397a1ef797cde6be636d62a` |
| [adr/0026-strict-llvm-release-policy-and-async-lowering.md](../../../avocet/docs/adr/0026-strict-llvm-release-policy-and-async-lowering.md) | `0adced02e6e54aeaa9eeca2be540c861d2296008fbb1560a46c873a280a79eff` |
| [adr/0027-declarative-native-builds.md](../../../avocet/docs/adr/0027-declarative-native-builds.md) | `e74b84196641bfa4da9b5302c6ccbaf9e518069e147ddb4213f45da849ad7896` |
| [adr/0028-contract-clause-calls.md](../../../avocet/docs/adr/0028-contract-clause-calls.md) | `c45ee9d90cb1bf9378ea7db4b2af6f65a3e94b8c5ed505fcc4d62d160c7f1261` |
| [adr/0029-associated-function-calls.md](../../../avocet/docs/adr/0029-associated-function-calls.md) | `125c174b6d70ac418afa38593ea5b19262212a0426b60f09f76027960a34a475` |
| [adr/0030-trait-contract-inheritance.md](../../../avocet/docs/adr/0030-trait-contract-inheritance.md) | `b0dd7d89f9c81b4907725d26c3caa1108723aa0533d2bc299614961d8330b1b0` |
| [adr/README.md](../../../avocet/docs/adr/README.md) | `686868d66107342dc577371df0ae48c5ad5a6ce251e1f52c5b7ea53817e25ab0` |

## design

| 문서 | SHA-256 |
| --- | --- |
| [design/codegen/abi-lowering.md](../../../avocet/docs/design/codegen/abi-lowering.md) | `897b57e1ff211fd4fe4d9a24047541fcfcab4840032dde02eeb3eeb7882b6605` |
| [design/codegen/cranelift.md](../../../avocet/docs/design/codegen/cranelift.md) | `669a5d6eb85bf29b9e510ddda9df25545109f791c36718b8f4a22ae78e1906a1` |
| [design/codegen/function-values.md](../../../avocet/docs/design/codegen/function-values.md) | `eca17e60ea97154b6c629084c1bd7306399f1a620d732e87e05bfac5dd7c9079` |
| [design/codegen/llvm.md](../../../avocet/docs/design/codegen/llvm.md) | `c3edabacaf6e1e04ba9ef9f54d459440dc77551e8185335f8a169e0553b5789b` |
| [design/codegen/object-cache.md](../../../avocet/docs/design/codegen/object-cache.md) | `5f7e6090aa4f74ebc7f993d0a8ae21e490d6abc16db945afd8e6ae965d1673f8` |
| [design/codegen/value-representation.md](../../../avocet/docs/design/codegen/value-representation.md) | `1056e95b85ff514a5fbf048a8396c194a6fd40bbf767ca4b1cf858431e1d169e` |
| [design/codegen/wasm.md](../../../avocet/docs/design/codegen/wasm.md) | `c2da959adfa16ff6f9955df04d81a3c48c1d18d9703d832e9d0a8d745ef4223a` |
| [design/frontend/generics-and-type-inference.md](../../../avocet/docs/design/frontend/generics-and-type-inference.md) | `53ba8973980193aefb7dbaaccd66e64680afa200cdf3f414c0f72acbdb29319f` |
| [design/frontend/language-attributes.md](../../../avocet/docs/design/frontend/language-attributes.md) | `8e99bb1ac7b0a92d4f6dfbf23f6d2b958772ee0c6e7db00ee0c4ee76ac771758` |
| [design/frontend/structural-equality-lowering.md](../../../avocet/docs/design/frontend/structural-equality-lowering.md) | `7bd12455653458a9aeee8e453529d1e26304d39916e4d7952d49dd0eab124867` |
| [design/memory/common-map-implementation.md](../../../avocet/docs/design/memory/common-map-implementation.md) | `6b688faa6abcf2d91647351639d481dd2c947e695612b9df274c802c59d5c808` |
| [design/memory/copy-on-write.md](../../../avocet/docs/design/memory/copy-on-write.md) | `17170f71085c8ffa84556a32505b2b4d5ccf150afc0d5472db483ae2f3a005be` |
| [design/memory/deferred-drop.md](../../../avocet/docs/design/memory/deferred-drop.md) | `05e9ad6751ba76113f846b4bb9f8ba54526ba6805aea83b787623ca5b7a6f681` |
| [design/memory/fbip.md](../../../avocet/docs/design/memory/fbip.md) | `07ad9d3349e2ba37149d2c572ec910eef8a3140ad47e4fc0b54a55e2cad29cad` |
| [design/memory/generic-map-value-storage.md](../../../avocet/docs/design/memory/generic-map-value-storage.md) | `14015c2cb5a81e3bdf24f2a1bc597f4ac8cdef0888cce6ee8fbb17120ab97767` |
| [design/memory/object-layout.md](../../../avocet/docs/design/memory/object-layout.md) | `f3c5e150aa223fb7ebfbd6913f60b33eaf90fb53f00ccb69377dbe413dbceccb` |
| [design/memory/perceus.md](../../../avocet/docs/design/memory/perceus.md) | `203352d8ad2b72892fa5c398f8c63fafb9caa5dc11b3d4d0bd501739f7fdf2ad` |
| [design/memory/pool-and-handle.md](../../../avocet/docs/design/memory/pool-and-handle.md) | `03807cede5397544e17419d938a1d5ade656594d96a226be3fb52ab8b501f892` |
| [design/memory/README.md](../../../avocet/docs/design/memory/README.md) | `45a63b74c1a9893b56bfc542400b41c855ad7e74c086e0e436b770aa8c599a39` |
| [design/memory/release-plan.md](../../../avocet/docs/design/memory/release-plan.md) | `29ebb842a2bf8e350974afbd63410fe04bfdda9fbb6e5e6556eaee1c409d1bfe` |
| [design/memory/stack-promotion.md](../../../avocet/docs/design/memory/stack-promotion.md) | `8f4b1aabd1ace3f6a50f61f39924f977019334734a0533fee565e8cf91c68eea` |
| [design/memory/value-layout.md](../../../avocet/docs/design/memory/value-layout.md) | `61d8d6c00d3f5c872afdb5382ed57a2319d92d07c0dba61cf6a22f7a5920bdb3` |
| [design/mir/contract-clauses.md](../../../avocet/docs/design/mir/contract-clauses.md) | `65fbfeb3362a0fc8b7c17492fc3b05ecbfb21b64fb4a54c1b7cc4fa946cf0070` |
| [design/mir/iteration-plan.md](../../../avocet/docs/design/mir/iteration-plan.md) | `3c3c86b14368ccc56a65db7b89929c84364525bc8127fa1dfed64fa104ed4b20` |
| [design/mir/optimization-pipeline.md](../../../avocet/docs/design/mir/optimization-pipeline.md) | `52a73f9acfc8d5842472aa32daec42dcfa3fa902a086235440490d93fceaef4e` |
| [design/mir/sort-merge-element-moves.md](../../../avocet/docs/design/mir/sort-merge-element-moves.md) | `c70920bfff8d0cd4ec08b0af8f004176587322cd07116469eee463bce011e031` |
| [design/mir/value-equality-plan.md](../../../avocet/docs/design/mir/value-equality-plan.md) | `c9b28bf35bbb60daca7505e0a813c96a905b3c57a0718de97b6fd44c3e01ac38` |
| [design/README.md](../../../avocet/docs/design/README.md) | `1a6cfc4909702f7e0d19e8c88386303a85cc25d8659346a5a76e223e03701ade` |
| [design/runtime/ffi.md](../../../avocet/docs/design/runtime/ffi.md) | `6e0cd4a152d9e4512714a450f8b64e576c545e43183ab8fcf7eb706696c807f7` |
| [design/stdlib/api-compatibility.md](../../../avocet/docs/design/stdlib/api-compatibility.md) | `8def69fee5edd638101d46ef10557fe223bc43ea398d9110f1fd549ade0f4e7e` |
| [design/tooling/documentation-comments.md](../../../avocet/docs/design/tooling/documentation-comments.md) | `3e45627ab8413943b50a53e7717baae049fac4c81dc4aa0251f7c3bc0e6db133` |
| [design/tooling/incremental-native-selection.md](../../../avocet/docs/design/tooling/incremental-native-selection.md) | `8c5e214b2c07eff1f3cafdffff3ed2e099426d18faa5bfc027c1a66635f0d60c` |
| [design/tooling/incremental-project-index.md](../../../avocet/docs/design/tooling/incremental-project-index.md) | `5144eebb750cb1daabd4c4b0daffb4ca7059a877dd205ab1a96692a71a7b53ef` |
| [design/tooling/native-build.md](../../../avocet/docs/design/tooling/native-build.md) | `fab528eb6e8ec8f476ef1b9834c4328563624f66fd48ea1fd7915b2653e3e850` |
| [design/tooling/package-manager.md](../../../avocet/docs/design/tooling/package-manager.md) | `949de21e3cd5f43728a19b687a785f753579688a1305e3972fb19f546a81bee8` |
| [design/tooling/workspace-build-cache.md](../../../avocet/docs/design/tooling/workspace-build-cache.md) | `c325fbcd0b61b48c6ff2448400d577447ce3eea014dbc5ac3c95d3e34a8e0959` |
