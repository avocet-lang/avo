# 기준 커밋 40cfdff 문서 목록

기준: 기존 Avocet 커밋 `40cfdffa1e694b59bf4f99f11788d460498d6a71` (v0.1.7), `git archive`로 추출한 추적 파일. 각 SHA-256은 해당 커밋의 문서 내용이다. 표의 경로는 기준 커밋 안의 경로이며 현재 작업 트리와 다를 수 있다. 정확한 내용은 `git -C ../avocet show 40cfdff:docs/<경로>`로 확인한다.

언어 압축 명세 버전은 `0.4.21`이다. 개별 RFC·ADR·설계 문서의 버전과 상태는 해당 커밋의 문서와 색인을 확인하며, Rust 패키지 버전을 개별 문서의 버전으로 간주하지 않는다.

## spec

| 문서 | SHA-256 |
| --- | --- |
| `spec/ai-json-v1.0.schema.json` | `d27ad93bce1047361228440682ee12f7e6ff1f883e210828d40f723e1c3e6670` |
| `spec/avocet-spec.ko.md` | `ec85d2726a67fa33cc6c34beb3ee4487ecd6a26828259c5a9be1c34196328701` |
| `spec/avocet-spec.md` | `9ed3b38d96b329a86394e6194d43d1014f20af8c4979e21fa1aec6db6303ed67` |
| `spec/grammar-ebnf.md` | `c3ba3b99e313991766bb7447c0f0c44abc66112411ae8ee8488ed85372df37a5` |
| `spec/package-manifest.ko.md` | `8583a09ff4f03c89395f28572a886211e0dbb8989e0eae20cbaabcba3d0ff29e` |
| `spec/package-manifest.md` | `76847be4b9e418d3cdc37c35fea79c14bf413577a8b7339cb07e675ae3408c95` |
| `spec/README.md` | `7c69e1eccfcffe661cb8a74181320f465e3e8698244e7ca6b863ab38fd9d3ebb` |

## rfcs

| 문서 | SHA-256 |
| --- | --- |
| `rfcs/0001-memory-mvs-perceus.md` | `c0d9176d02ad7626b4fc429c188e96211b98f103b01c4caffeb02984a874c3a5` |
| `rfcs/0002-ai-json-and-mcp.md` | `022778bae7665b26e0e9e28b02a8ae3c8eea4c4391adab35556f7b23d5994d9b` |
| `rfcs/0003-backend-mlir-llvm.md` | `b0dd8da23f98cc222f5fa3ffb861536ea6b13f8c90725a56d0332b54b901caf5` |
| `rfcs/0004-zero-cost-ffi.md` | `310cd3c3470cfff6aa29a11d8318ed1ae2b0aff8fbe3f54af8b39cf684573e2e` |
| `rfcs/0005-avocet-hal-runtime.md` | `f0bd7669677e6bdeabbb649f9d77807c8595ed00c2757a3f070df4fff0b3205a` |
| `rfcs/0006-self-hosting-compiler.md` | `0208da747eae2f6bbde11a9330b1386fe49b33ad0c606b624f3890422faf2ad4` |
| `rfcs/0007-checked-integer-arithmetic.md` | `7df7ced73e1d217d020d1c5be0d59d36d6afc572ebfad6a90fc4f1d9febe3507` |
| `rfcs/0008-generic-map-value-storage.md` | `a1af81c7b3fbd38b8cd493904279cca2799d4279087c9816d2d00794db66e700` |
| `rfcs/0009-list-index-out-of-bounds.md` | `bd0bc5d88d2a16bf17e181421c80b27ddc63d268e9a6c81e0805f60285c5c5c3` |
| `rfcs/0010-document-comments.md` | `6da3ebf34a0a80725d9cb0eeddff359814bdccd92200d706c8553164aa7cac1d` |
| `rfcs/0011-borrowed-sort-comparator-elements.md` | `a053997f39cdf6cf45eee4602e2a3d5d7c9d507a894eb51bfd234201099952f2` |
| `rfcs/0012-llvm-list-alias-metadata.md` | `405f7020793b31392f0bc7df2d45a488cef00a2370d9ebe183ce421759648f89` |
| `rfcs/0013-sort-merge-element-moves.md` | `6cfc17692c2e77c54ba64a93b1a93d50f622af20cd06661e11c61ee11b6aa89d` |
| `rfcs/0014-list-index-write-bounds.md` | `b7feca783bef98c0280441e3411d5f41f72d4490d0701c64d905b1576ea64b2f` |
| `rfcs/0015-incremental-mcp-native-selection.md` | `b3933d086d7643495ac281d0494b049491f0094f1e056a2a6c3e561087bf3a56` |
| `rfcs/0016-incremental-mcp-project-index.md` | `5ac8332d6bf3ab2a5c7b466958944fd1e2df21197d5c923d1ef7700da725cc33` |
| `rfcs/0017-functional-iteration-and-early-termination.md` | `3c705f9561b374202dd8145b6fbcc1936dd34e20ec9f8204c7376543aa4047c6` |
| `rfcs/0018-common-iteration-design.md` | `7645e53fc2f231275a4d062513b3669628c5d23525f7a7c31f1018dd1237a5ae` |
| `rfcs/0019-structural-value-comparison.md` | `4260e13b396120810523ea3652a7ef061dcc91a7a5c5054a1e98b6c67f3c62f6` |
| `rfcs/0020-language-attributes.md` | `950f0d4f2f5b8cb77de85cd203aebb5442ee2becbb1dc5d7de1089ab61723e32` |
| `rfcs/0021-memory-exhaustion-optimization-policy.md` | `ebfc107dcfb9390502310717bcf7349572ab64ef5d24b0011940e9590a369544` |
| `rfcs/0022-unified-numeric-operations-and-arithmetic-semantics.md` | `e441bb1a50189471eeefb83dd79f19ac044c4450b42743c354f1b1363f6fa66a` |
| `rfcs/0023-pool-id-identity-stability-and-generation-exhaustion.md` | `b904e245114caab2400d3d5223f798fff483c20e0d0c667ee2e1b296a5b872e8` |
| `rfcs/0024-package-resolution-and-update.md` | `f968ebd6a994e9a1ba9f3fa48ef1d034da58742d10a0389c3e3c448a29516486` |
| `rfcs/0025-unified-value-storage-and-release.md` | `f5e291bfbbd0cf55fe61a9d2d706b7a97618edf5a791b591c2d3632b638fbdbf` |
| `rfcs/0026-avocet-stdlib-and-builtin-bindings.md` | `28a42d40abc37797cb4ab798ef14f61d18cb68961ae9de3fed37ce21fc402118` |
| `rfcs/0027-pool64.md` | `a3c477e760517c713e84135c588aa1684c3f1ca8612a8308ac98e2052d4b4fb0` |
| `rfcs/0028-struct-field-visibility.md` | `ced9558d5bfb659fc091425e0c57ee8ff07f7a9b5497152fc815329d624bbb4b` |
| `rfcs/0029-native-build-support.md` | `5f55b8529573b936faad08b4ebe3abafdade918ca05264f258e3b7674746b715` |
| `rfcs/0030-contract-clause-calls.md` | `86292439faae57955150e7e8126a4c7d09697a10cc37f4c13b76113345cd14c9` |
| `rfcs/README.md` | `1af9e3985a771e7748bf65a8c8b5f0c721c0d7425e86018ba03c6e0d00dd8fe4` |

## adr

| 문서 | SHA-256 |
| --- | --- |
| `adr/0001-mutable-value-semantics.md` | `2bffa34e2be1ba9641e7821a55e8aea6b96f3672b7e5006d3c92b0763244f6a0` |
| `adr/0002-perceus-memory-management.md` | `44cdfd783d80b32c7cc7869df72a76edf124ce2230e13d3d94b94cff2855801a` |
| `adr/0003-dual-native-backend.md` | `c4c3a3c0569c5fc64b30388d537d5295d39a8cafbf2886fbec9c99bf9de820ea` |
| `adr/0004-pool-identity.md` | `c5c0598f375695a55556c3290d4c9ee466a7bacbfe87f64535730fdba8ffab15` |
| `adr/0005-language-name-avocet.md` | `4505781efdf69131ed9bac5aee547eba23b9aad0bb62d2d2602fe472bb02a22d` |
| `adr/0006-common-value-layout.md` | `2e8f01dd4705c75c26681ec2411b526cfa9acd0cfb65ead3f4513072e10e79fc` |
| `adr/0007-checked-integer-arithmetic.md` | `53bdbc5b4fefd5e54ebb39b11fe5d198bae7af3a8865f07ddb12005f7b10b9eb` |
| `adr/0008-native-check-rejected-bodies.md` | `715af0daeb707439bd46c0afedb0d6edf0955a08c6a6218efd29c7f65fd07e90` |
| `adr/0009-list-index-out-of-bounds.md` | `94d20fd523103ee88354d6dbdb9e1a5038eeee4dd581aa1206056151f21058be` |
| `adr/0010-document-comments.md` | `d9e77c827c6e4b8c92ba08b731f3fb2449d69e89e3f49cebfc3ab147062ffef1` |
| `adr/0011-borrowed-sort-comparator-elements.md` | `64b2deed1b25b791440c6b7ecc28d5640ff1c0d5462cea30b695293b0a63c984` |
| `adr/0012-llvm-list-tbaa.md` | `7dba6720c8d79372ca5ce19cbdecf6699520f529535cf7b9d431ccff4f29f187` |
| `adr/0013-sort-merge-element-moves.md` | `6e560d5482d696335ff5ea7fc589d9913f30e9067aff7f875100899b887b36c9` |
| `adr/0014-list-index-write-bounds.md` | `8ba687cc85dfe5a4c2fc30f5cd7c923a908ea84f6a5515a9bc7987359ec14dd0` |
| `adr/0015-incremental-mcp-native-selection.md` | `acba5cf9c5077caed72024a1b5e74e931687d09b034de48fe5fc94425c763119` |
| `adr/0016-mcp-project-index-cache.md` | `dccc564e9b92835ea505cbcb310d3b5a696a13d651490e02023df0ca58603edf` |
| `adr/0017-defer-lang-2-until-iteration-rfc-review.md` | `a7f1831681a94331e691af7f22e11c7ac8aad372fdda50a6bc493692f686248a` |
| `adr/0018-generic-map-value-storage.md` | `ae842578e1bfee9db64b49a58121f7fffd604f3220e2f23eb22d56466c720a5c` |
| `adr/0019-common-iteration-semantics.md` | `35e996411ba3584156825ee175f5dec15212b9f11f6e149850da1fc3fc9cf9ba` |
| `adr/0020-language-attributes.md` | `5618459f4473414739393b54d1fcc5e25432da3d75f0fc3806f39f11bff889e8` |
| `adr/0021-structural-value-equality.md` | `d4bd61aea0fe783b3ae86deb291d5f9ae7ab11fcb7d7941f28c2ca0a81182659` |
| `adr/0022-build-and-run-diagnostic-reports.md` | `aaa04e58b30ba2e3b8fc44fe0d1f8fd3f303b1b7bb0959fb27ed75e8b6e64422` |
| `adr/0023-persistent-object-cache.md` | `b8950ea15bdd208efecae855e1d1a8c21c0e2c799d5b5d01a54200ff72a19144` |
| `adr/0024-structural-equality-functions.md` | `ea55192ad4af3dbce37a409850e27a2935c9d987542c93388100d1f815461f94` |
| `adr/0025-unified-value-storage-and-release.md` | `1e1201205b313739f58edf2a9e4d21b22c309a214397a1ef797cde6be636d62a` |
| `adr/0026-strict-llvm-release-policy-and-async-lowering.md` | `0adced02e6e54aeaa9eeca2be540c861d2296008fbb1560a46c873a280a79eff` |
| `adr/0027-declarative-native-builds.md` | `e96afe99329bf4a292c63e672f22b093984c58592de37ee9eb32e0419ae746ec` |
| `adr/README.md` | `7b57829fe2a6bcd5a9ca9207ccd26c76173c6bf3f985991520b9ef63614e5336` |

## design

| 문서 | SHA-256 |
| --- | --- |
| `design/codegen/abi-lowering.md` | `141a8cf6f317cb302574214f9e2bd30181fc40525abde3b27c65759ef0756e8a` |
| `design/codegen/cranelift.md` | `bb89f36228a882c3834ca5d6c96a173354e51f197062d4d5733df4b15a9e99a3` |
| `design/codegen/function-values.md` | `efa3908a561aa5b9a509ece5f2e2a2620f97aee8357a84124f5fecd7e2309ad7` |
| `design/codegen/llvm.md` | `46632ab7fb8663ab762da3dee5322ba59b7f27d2b36b515771c2789ee3257a25` |
| `design/codegen/object-cache.md` | `5f7e6090aa4f74ebc7f993d0a8ae21e490d6abc16db945afd8e6ae965d1673f8` |
| `design/codegen/value-representation.md` | `1056e95b85ff514a5fbf048a8396c194a6fd40bbf767ca4b1cf858431e1d169e` |
| `design/codegen/wasm.md` | `8171eb175d3f5254e5240877adf17fe4f2f53efaa8a3983d8bfc41f9c9dbf1bd` |
| `design/frontend/generics-and-type-inference.md` | `53ba8973980193aefb7dbaaccd66e64680afa200cdf3f414c0f72acbdb29319f` |
| `design/frontend/language-attributes.md` | `8e99bb1ac7b0a92d4f6dfbf23f6d2b958772ee0c6e7db00ee0c4ee76ac771758` |
| `design/frontend/structural-equality-lowering.md` | `10b4f3620b1419ff70e5cedf60399e4b51bc0db6f0960dd8db1d30080916f73d` |
| `design/memory/common-map-implementation.md` | `6b688faa6abcf2d91647351639d481dd2c947e695612b9df274c802c59d5c808` |
| `design/memory/copy-on-write.md` | `2e64ad6b305f3c939153312b7f5671df258a6b5908804b339f1cdaba69f5ef53` |
| `design/memory/deferred-drop.md` | `1bc56537edfa040e2d57bb5bf56477549f3a284088e45174b748ed262915ee74` |
| `design/memory/fbip.md` | `31183430c0f01e8d9dacf98fb3f6b9ce29087c952e3b9d262b3ea96b284f4a89` |
| `design/memory/generic-map-value-storage.md` | `9c65acc39681bd4e33d44b2dc30812a7dceb05ef977c68cf165775f07f977d45` |
| `design/memory/object-layout.md` | `f3c5e150aa223fb7ebfbd6913f60b33eaf90fb53f00ccb69377dbe413dbceccb` |
| `design/memory/perceus.md` | `790b154a04ba7a04db37c3ffd2e09a713237895820d3476fb0e31adfeef5e88e` |
| `design/memory/pool-and-handle.md` | `03807cede5397544e17419d938a1d5ade656594d96a226be3fb52ab8b501f892` |
| `design/memory/README.md` | `45a63b74c1a9893b56bfc542400b41c855ad7e74c086e0e436b770aa8c599a39` |
| `design/memory/release-plan.md` | `7d9039eb1fcc848cec2604a7caff03ea5b6fab88223ea6293c16b7f385a6824c` |
| `design/memory/stack-promotion.md` | `8f4b1aabd1ace3f6a50f61f39924f977019334734a0533fee565e8cf91c68eea` |
| `design/memory/value-layout.md` | `61d8d6c00d3f5c872afdb5382ed57a2319d92d07c0dba61cf6a22f7a5920bdb3` |
| `design/mir/iteration-plan.md` | `c673aa0ba347f173dbbfc06b799517566922612b12b4c3131f09eba16716eb91` |
| `design/mir/optimization-pipeline.md` | `7dc4b25cf69527b18d6f8cd1f84ccbc1d74366623e8af0b801763d142b923eed` |
| `design/mir/sort-merge-element-moves.md` | `c1f05b1bf64e6bcb232c3e51ebe3c7eef10180a96de177f398f12a6fb84053ee` |
| `design/mir/value-equality-plan.md` | `c9b28bf35bbb60daca7505e0a813c96a905b3c57a0718de97b6fd44c3e01ac38` |
| `design/README.md` | `1a6f6957f635732c2c34c3a90b712ba885c602b80cbbb1c9f920999d864c4388` |
| `design/runtime/ffi.md` | `ad79db46201c548a9482ccada997d27ddc192072c54f636ae2798ef90e02b1e8` |
| `design/stdlib/api-compatibility.md` | `8def69fee5edd638101d46ef10557fe223bc43ea398d9110f1fd549ade0f4e7e` |
| `design/tooling/documentation-comments.md` | `3e45627ab8413943b50a53e7717baae049fac4c81dc4aa0251f7c3bc0e6db133` |
| `design/tooling/incremental-native-selection.md` | `1bdd3ee9fe2f6b21cc4c8ec8e3ee80b316ed9f40d33b57c9b352345d266119de` |
| `design/tooling/incremental-project-index.md` | `5144eebb750cb1daabd4c4b0daffb4ca7059a877dd205ab1a96692a71a7b53ef` |
| `design/tooling/native-build.md` | `c05846974f8e5301fad9403cbb84959b34618ef90af44798a76affa2cca78b29` |
| `design/tooling/package-manager.md` | `1120dfbe4df6cd963b6c3080fb28461e3efe28b9a08b8945edcbc68985d453fe` |
| `design/tooling/workspace-build-cache.md` | `09e15914872c0a5a9a3a7e4b8fce5252433673a5b504a75f19615baddd5d58f2` |

