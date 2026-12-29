# 기준 커밋 40cfdff 규칙별 경로 확인

기준: `40cfdffa1e694b59bf4f99f11788d460498d6a71`의 `git archive`. [이전 대응표](implementation-map.md)의 38개 ID와 경로를 해당 커밋과 대조했다. 표는 파일 존재 여부만 확인한 것이며 파일 내 규칙의 구현·테스트 범위나 실행 결과는 확인하지 않았다. `없음`은 이전 조사 경로가 이 커밋에 없다는 뜻이며 다른 경로에서 구현이나 테스트가 없다는 단정이 아니다.

각 경로의 고정된 내용은 기존 저장소에서 `git show 40cfdff:<경로>`로 확인한다. 현재 작업 트리에 대한 링크는 커밋이 바뀌면 내용이 달라질 수 있어 이 표에는 사용하지 않는다.

| 규칙 ID | 이 커밋에 존재하는 이전 조사 경로 | 이 커밋에 없는 이전 조사 경로 |
| --- | --- | --- |
| T-01 | `crates/avocet-hir/src/ty.rs`<br>`crates/avocet-hir/src/lower.rs`<br>`crates/avocet-hir/tests/ui_hir_tests.rs` | — |
| T-02 | `crates/avocet-hir/src/ty.rs`<br>`crates/avocet-mir/src/cfg_builder.rs`<br>`crates/avocet-mir/tests/typed_numeric_conversion_tests.rs`<br>`crates/avocet-cli/tests/numerics_typed_numeric_conversion_e2e.rs` | — |
| T-03 | `crates/avocet-hir/src/ty.rs`<br>`crates/avocet-mir/src/monomorph.rs`<br>`crates/avocet-cli/tests/language_generic_inference_e2e.rs` | — |
| T-04 | `crates/avocet-mir/src/scoped_storage.rs`<br>`crates/avocet-mir/src/release_plan.rs`<br>`crates/avocet-mir/tests/scoped_storage_tests.rs`<br>`crates/avocet-mir/tests/release_plan_tests.rs` | — |
| V-01 | `crates/avocet-hir/src/lower.rs`<br>`crates/avocet-hir/src/const_eval.rs`<br>`crates/avocet-hir/tests/declaration_defaults_tests.rs` | — |
| V-02 | `crates/avocet-mir/src/uniqueness.rs`<br>`runtime/avocet-rt/src/core.rs`<br>`crates/avocet-mir/tests/mvs_copy_on_write_tests.rs`<br>`runtime/avocet-rt/tests/rt_copy_on_write_tests.rs` | — |
| V-03 | `crates/avocet-hir/src/value_eq.rs`<br>`crates/avocet-mir/src/value_eq_glue.rs`<br>`crates/avocet-hir/tests/value_eq_plan_tests.rs`<br>`crates/avocet-cli/tests/language_generated_equality_functions_e2e.rs` | — |
| V-04 | `crates/avocet-mir/src/map_value.rs`<br>`crates/avocet-cli/tests/numerics_sized_integer_overflow_e2e.rs`<br>`crates/avocet-cli/tests/collections_map_matrix_e2e.rs` | `crates/avocet-codegen-mlir/src/lower/checked_ops.rs` |
| O-01 | `crates/avocet-mir/src/perceus.rs`<br>`crates/avocet-mir/src/cfg_builder.rs`<br>`crates/avocet-mir/tests/perceus_liveness_tests.rs`<br>`crates/avocet-cli/tests/memory_inline_borrowed_rc_e2e.rs` | — |
| O-02 | `crates/avocet-mir/src/aliasing.rs`<br>`crates/avocet-mir/src/mvs.rs`<br>`crates/avocet-mir/tests/mvs_aliasing_matrix_tests.rs` | — |
| O-03 | `crates/avocet-mir/src/perceus.rs`<br>`crates/avocet-mir/src/uniqueness.rs`<br>`crates/avocet-cli/tests/memory_ffi_and_closure_snapshots_e2e.rs`<br>`runtime/avocet-rt/tests/rt_copy_on_write_tests.rs` | — |
| O-04 | `crates/avocet-mir/src/escape.rs`<br>`crates/avocet-mir/src/promote.rs`<br>`crates/avocet-mir/tests/escape_analysis_tests.rs`<br>`crates/avocet-mir/tests/atomic_promotion_tests.rs` | — |
| M-01 | `crates/avocet-hir/src/value_layout.rs`<br>`crates/avocet-abi/src/lib.rs`<br>`crates/avocet-cli/tests/memory_pool_id_layout_e2e.rs` | — |
| M-02 | `crates/avocet-mir/src/release_plan.rs`<br>`runtime/avocet-rt/src/deferred.rs`<br>`crates/avocet-mir/tests/release_plan_tests.rs`<br>`runtime/avocet-rt/tests/rt_deferred_drop_tests.rs` | — |
| M-03 | `runtime/avocet-rt/src/arena.rs`<br>`crates/avocet-hir/src/value_layout.rs`<br>`crates/avocet-cli/tests/memory_pool_id_layout_e2e.rs` | — |
| M-04 | `runtime/avocet-rt/src/alloc.rs`<br>`runtime/avocet-rt/src/pin.rs`<br>`runtime/avocet-rt/tests/rt_pin_release_tests.rs`<br>`runtime/avocet-rt/tests/rt_header_and_alloc_tests.rs` | — |
| X-01 | `crates/avocet-mir/src/cfg_builder/evaluation_order.rs`<br>`crates/avocet-mir/src/cfg_builder.rs`<br>`crates/avocet-cli/tests/collections_map_entry_update_order_e2e.rs`<br>`crates/avocet-cli/tests/language_generated_equality_functions_e2e.rs` | — |
| X-02 | `crates/avocet-hir/src/exhaustiveness.rs`<br>`crates/avocet-mir/src/cfg_builder.rs`<br>`crates/avocet-hir/tests/ui_hir_tests.rs` | — |
| X-03 | `crates/avocet-mir/src/cfg_builder.rs`<br>`crates/avocet-mir/src/escape.rs`<br>`crates/avocet-cli/tests/memory_ffi_and_closure_snapshots_e2e.rs` | — |
| E-01 | `crates/avocet-mir/src/kernel_safety.rs`<br>`crates/avocet-mir/tests/kernel_safety_tests.rs` | `crates/avocet-hir/src/lower/contract_calls.rs`<br>`crates/avocet-hir/tests/contract_call_tests.rs` |
| E-02 | `crates/avocet-mir/src/cfg_builder/evaluation_order.rs`<br>`crates/avocet-mir/src/fbip.rs`<br>`crates/avocet-cli/tests/collections_map_entry_update_order_e2e.rs` | — |
| R-01 | `crates/avocet-hir/src/exhaustiveness.rs`<br>`crates/avocet-mir/src/cfg_builder.rs`<br>`crates/avocet-hir/tests/ui_hir_tests.rs` | — |
| R-02 | `crates/avocet-hir/src/const_eval.rs`<br>`crates/avocet-cli/tests/numerics_sized_integer_overflow_e2e.rs`<br>`crates/avocet-cli/tests/numerics_shift_and_clamp_traps_e2e.rs` | `crates/avocet-codegen-mlir/src/lower/checked_ops.rs` |
| R-03 | `crates/avocet-diag/src/ai_json.rs`<br>`crates/avocet-diag/src/code.rs` | `crates/avocet-cli/tests/wasm_build_diagnostics_e2e.rs` |
| C-01 | `crates/avocet-cli/tests/language_contract_conditions_e2e.rs` | `crates/avocet-mir/src/contracts.rs`<br>`crates/avocet-codegen-mlir/src/lower/contracts.rs` |
| C-02 | — | `crates/avocet-hir/src/lower/contract_calls.rs`<br>`crates/avocet-hir/tests/contract_call_tests.rs`<br>`crates/avocet-cli/tests/language_contract_clause_calls_e2e.rs` |
| N-01 | `crates/avocet-mir/src/async_lower.rs`<br>`runtime/avocet-rt/src/task.rs`<br>`crates/avocet-cli/tests/async_task_scope_cancellation_e2e.rs`<br>`runtime/avocet-rt/tests/rt_task_scope_tests.rs` | — |
| N-02 | `crates/avocet-mir/src/promote.rs`<br>`crates/avocet-mir/src/kernel_safety.rs`<br>`crates/avocet-mir/tests/atomic_promotion_tests.rs`<br>`crates/avocet-mir/tests/kernel_safety_tests.rs` | — |
| I-01 | `crates/avocet-mir/src/ffi_safety.rs`<br>`runtime/avocet-rt/src/pin.rs`<br>`crates/avocet-mir/tests/ffi_safety_tests.rs`<br>`crates/avocet-cli/tests/ffi_callbacks_e2e.rs` | — |
| I-02 | `crates/avocet-hir/src/lower/py.rs`<br>`runtime/avocet-rt/src/python.rs`<br>`crates/avocet-cli/tests/ffi_llvm_python_e2e.rs` | — |
| I-03 | `crates/avocet-abi/src/lib.rs`<br>`crates/avocet-cli/tests/ffi_lists_and_structs_e2e.rs` | `crates/avocet-codegen-cranelift/src/support/c_abi.rs` |
| S-01 | `crates/avocet-hir/src/lower.rs`<br>`crates/avocet-mir/src/cfg_builder.rs`<br>`crates/avocet-hir/tests/declaration_defaults_tests.rs`<br>`crates/avocet-cli/tests/numerics_integer_boundary_matrix_e2e.rs` | — |
| S-02 | `crates/avocet-mir/src/scoped_storage.rs`<br>`runtime/avocet-rt/src/pin.rs`<br>`crates/avocet-mir/tests/scoped_storage_tests.rs`<br>`runtime/avocet-rt/tests/rt_pin_release_tests.rs` | — |
| S-03 | `runtime/avocet-rt/src/arena.rs`<br>`runtime/avocet-rt/src/promote.rs`<br>`runtime/avocet-rt/tests/rt_atomic_promote_stress_tests.rs`<br>`crates/avocet-cli/tests/memory_pool_id_layout_e2e.rs` | — |
| K-01 | `crates/avocet-parser/src/ast.rs`<br>`crates/avocet-hir/src/hir.rs`<br>`crates/avocet-mir/src/cfg.rs`<br>`crates/avocet-mir/tests/fuzz_lowering.rs` | — |
| K-02 | `crates/avocet-mir/src/lib.rs`<br>`crates/avocet-mir/src/fbip.rs`<br>`crates/avocet-mir/tests/perceus_fbip_tests.rs`<br>`crates/avocet-mir/tests/fuzz_lowering.rs` | — |
| K-03 | `crates/avocet-mir/src/codegen_support.rs`<br>`crates/avocet-codegen-mlir/src/wasm_lower.rs`<br>`crates/avocet-cli/tests/language_contract_conditions_e2e.rs` | `crates/avocet-cli/tests/wasm_build_diagnostics_e2e.rs` |
| K-04 | `crates/avocet-cli/src/main.rs` | — |

K-04의 자기 빌드 세대 해시 비교 테스트와 E-01·C-02의 대체 경로 및 기준 명세에서 계약식 호출 제한의 규칙은 별도 확인이 필요하다.
