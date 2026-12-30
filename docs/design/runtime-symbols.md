# 런타임 기호 목록

> 이 문서는 `node scripts/check-runtime-abi.mjs --write`가 `runtime/avo_rt.h`에서 만든다. 손으로 고치지 않는다. 표시의 뜻과 버전 규칙은 [RFC-0007](../rfcs/0007-runtime-abi.md)이 정한다.

- **버전**: 3
- **지문**: `6b0fe713d3c13d9a`

인자 열에는 객체와 값의 자리만 적는다. 정수, 문자열 상수, 기술자 번호는 값으로 넘긴다.

## Objects

| 함수 | 객체 인자 | 결과 | 정의 |
| --- | --- | --- | --- |
| `avo_class_of` | `o` 빌림 | `avo_class` | 헤더 |

## Process

| 함수 | 객체 인자 | 결과 | 정의 |
| --- | --- | --- | --- |
| `avo_rt_start` |  |  | `avo_mem.c` |
| `avo_exit` |  | 돌아오지 않음 | `avo_mem.c` |
| `avo_trap` |  | 돌아오지 않음 | `avo_mem.c` |
| `avo_finish` |  | 돌아오지 않음 | `avo_mem.c` |
| `avo_run_test` |  |  | `avo_mem.c` |
| `avo_finish_tests` |  | 돌아오지 않음 | `avo_mem.c` |
| `avo_shift_trap` |  | 돌아오지 않음 | `avo_num.c` |
| `avo_shift_trap_unsigned` |  | 돌아오지 않음 | `avo_num.c` |
| `avo_clamp_trap` |  | 돌아오지 않음 | `avo_num.c` |
| `avo_clamp_trap_unsigned` |  | 돌아오지 않음 | `avo_num.c` |
| `avo_clamp_trap_float` |  | 돌아오지 않음 | `avo_num.c` |
| `avo_trap_with` | `detail` 빌림 | 돌아오지 않음 | `avo_num.c` |
| `avo_stack_overflow` |  | 돌아오지 않음 | `avo_mem.c` |
| `avo_internal_error` |  | 돌아오지 않음 | `avo_mem.c` |

## Memory

| 함수 | 객체 인자 | 결과 | 정의 |
| --- | --- | --- | --- |
| `avo_mem_alloc` |  | `void *` | `avo_mem.c` |
| `avo_mem_grow` |  | `void *` | `avo_mem.c` |
| `avo_mem_free` |  |  | `avo_mem.c` |
| `avo_mem_live` |  | `uint64_t` | `avo_mem.c` |

## Storage

| 함수 | 객체 인자 | 결과 | 정의 |
| --- | --- | --- | --- |
| `avo_obj_new` |  | 소유 | `avo_mem.c` |
| `avo_str_new` |  | 소유 | `avo_mem.c` |
| `avo_str_uninit` |  | 소유 | `avo_mem.c` |
| `avo_list_new` |  | 소유 | `avo_mem.c` |
| `avo_closure_new` |  | 소유 | `avo_mem.c` |
| `avo_list_reserve` | `l` 변경 |  | `avo_mem.c` |
| `avo_obj_free` | `o` 옮김 |  | `avo_mem.c` |

## Counting

| 함수 | 객체 인자 | 결과 | 정의 |
| --- | --- | --- | --- |
| `avo_dup` | `object` 공유 | 소유 | 헤더 |
| `avo_drop` | `object` 옮김 |  | `avo_value.c` |
| `avo_clone` | `object` 빌림 | 소유 | `avo_value.c` |
| `avo_unique` | `object` 옮김 | 소유 | 헤더 |
| `avo_equal` | `a` 빌림, `b` 빌림 | `_Bool` | `avo_value.c` |

## Tagged values

| 함수 | 객체 인자 | 결과 | 정의 |
| --- | --- | --- | --- |
| `avo_none` |  | 소유 | `avo_value.c` |
| `avo_some` | `value` 옮김 | 소유 | `avo_value.c` |

## Lists

| 함수 | 객체 인자 | 결과 | 정의 |
| --- | --- | --- | --- |
| `avo_list_push` | `l` 변경, `value` 옮김 |  | `avo_list.c` |
| `avo_list_insert` | `l` 변경, `value` 옮김 |  | `avo_list.c` |
| `avo_list_pop` | `l` 변경 | 소유 | `avo_list.c` |
| `avo_list_remove` | `l` 변경 | 소유 | `avo_list.c` |
| `avo_list_clear` | `l` 변경 |  | `avo_list.c` |
| `avo_list_get` | `l` 빌림 | 소유 | `avo_list.c` |
| `avo_list_contains` | `l` 빌림, `value` 빌림 | `_Bool` | `avo_list.c` |
| `avo_list_index_of` | `l` 빌림, `value` 빌림 | 소유 | `avo_list.c` |
| `avo_list_slice` | `l` 빌림 | 소유 | `avo_list.c` |
| `avo_list_concat` | `a` 빌림, `b` 빌림 | 소유 | `avo_list.c` |
| `avo_list_reversed` | `l` 빌림 | 소유 | `avo_list.c` |
| `avo_list_sorted` | `l` 빌림 | 소유 | `avo_list.c` |
| `avo_list_sum` | `l` 빌림 |  | `avo_list.c` |
| `avo_list_min` | `l` 빌림 | 소유 | `avo_list.c` |
| `avo_list_max` | `l` 빌림 | 소유 | `avo_list.c` |
| `avo_list_join` | `l` 빌림, `separator` 빌림 | 소유 | `avo_list.c` |
| `avo_list_enumerate` | `l` 빌림 | 소유 | `avo_list.c` |
| `avo_index_trap` |  | 돌아오지 않음 | `avo_list.c` |

## Maps

| 함수 | 객체 인자 | 결과 | 정의 |
| --- | --- | --- | --- |
| `avo_map_new` |  | 소유 | `avo_map.c` |
| `avo_map_find` | `m` 빌림, `key` 빌림 | 인자의 내부 | `avo_map.c` |
| `avo_map_at` | `m` 빌림, `key` 빌림 | 인자의 내부 | `avo_map.c` |
| `avo_map_set` | `m` 변경, `key` 빌림, `value` 옮김 |  | `avo_map.c` |
| `avo_map_get` | `m` 빌림, `key` 빌림 | 소유 | `avo_map.c` |
| `avo_map_remove` | `m` 변경, `key` 빌림 | 소유 | `avo_map.c` |
| `avo_map_key_at` | `m` 빌림 | 인자의 내부 | `avo_map.c` |
| `avo_map_value_at` | `m` 빌림 | 인자의 내부 | `avo_map.c` |
| `avo_map_keys` | `m` 빌림 | 소유 | `avo_map.c` |
| `avo_map_enumerate` | `m` 빌림 | 소유 | `avo_map.c` |

## Pools

| 함수 | 객체 인자 | 결과 | 정의 |
| --- | --- | --- | --- |
| `avo_pool_new` |  | 소유 | `avo_pool.c` |
| `avo_pool_insert` | `p` 변경, `value` 옮김 | `avo_id` | `avo_pool.c` |
| `avo_pool_contains` | `p` 빌림 | `_Bool` | `avo_pool.c` |
| `avo_pool_get` | `p` 빌림 | 소유 | `avo_pool.c` |
| `avo_pool_set` | `p` 변경, `value` 옮김 | `_Bool` | `avo_pool.c` |
| `avo_pool_remove` | `p` 변경 | 소유 | `avo_pool.c` |
| `avo_pool_clear` | `p` 변경 |  | `avo_pool.c` |

## Strings

| 함수 | 객체 인자 | 결과 | 정의 |
| --- | --- | --- | --- |
| `avo_str_compare` | `a` 빌림, `b` 빌림 | `int` | `avo_str.c` |
| `avo_str_equal` | `a` 빌림, `b` 빌림 | `_Bool` | `avo_str.c` |
| `avo_str_concat` | `a` 빌림, `b` 빌림 | 소유 | `avo_str.c` |
| `avo_str_contains` | `s` 빌림, `part` 빌림 | `_Bool` | `avo_str.c` |
| `avo_str_starts_with` | `s` 빌림, `part` 빌림 | `_Bool` | `avo_str.c` |
| `avo_str_ends_with` | `s` 빌림, `part` 빌림 | `_Bool` | `avo_str.c` |
| `avo_str_find` | `s` 빌림, `part` 빌림 | 소유 | `avo_str.c` |
| `avo_str_trim` | `s` 빌림 | 소유 | `avo_str.c` |
| `avo_str_to_upper` | `s` 빌림 | 소유 | `avo_str.c` |
| `avo_str_to_lower` | `s` 빌림 | 소유 | `avo_str.c` |
| `avo_str_replace` | `s` 빌림, `from` 빌림, `to` 빌림 | 소유 | `avo_str.c` |
| `avo_str_repeat` | `s` 빌림 | 소유 | `avo_str.c` |
| `avo_str_split` | `s` 빌림, `separator` 빌림 | 소유 | `avo_str.c` |
| `avo_str_lines` | `s` 빌림 | 소유 | `avo_str.c` |
| `avo_str_chars` | `s` 빌림 | 소유 | `avo_str.c` |
| `avo_str_char_at` | `s` 빌림 | 소유 | `avo_str.c` |
| `avo_str_slice` | `s` 빌림 | 소유 | `avo_str.c` |
| `avo_str_parse_int` | `s` 빌림 | 소유 | `avo_str.c` |
| `avo_str_pad` | `s` 빌림, `fill` 빌림 | 소유 | `avo_str.c` |
| `avo_str_char_count` |  | `uint64_t` | `avo_str.c` |
| `avo_str_parse_float` | `s` 빌림 | 소유 | `avo_num.c` |

## Text of values

| 함수 | 객체 인자 | 결과 | 정의 |
| --- | --- | --- | --- |
| `avo_sb_start` |  |  | `avo_num.c` |
| `avo_sb_str` | `s` 빌림 |  | `avo_num.c` |
| `avo_sb_bool` |  |  | `avo_num.c` |
| `avo_sb_i64` |  |  | `avo_num.c` |
| `avo_sb_u64` |  |  | `avo_num.c` |
| `avo_sb_f64` |  |  | `avo_num.c` |
| `avo_sb_finish` |  | 소유 | `avo_num.c` |
| `avo_i64_to_str` |  | 소유 | `avo_num.c` |
| `avo_u64_to_str` |  | 소유 | `avo_num.c` |
| `avo_bool_to_str` |  | 소유 | `avo_num.c` |
| `avo_f64_to_str` |  | 소유 | `avo_num.c` |
| `avo_f64_to_fixed` |  | 소유 | `avo_num.c` |
| `avo_print` | `s` 빌림 |  | `avo_num.c` |

## Standard library

| 함수 | 객체 인자 | 결과 | 정의 |
| --- | --- | --- | --- |
| `avo_rt_args` |  |  | `avo_sys.c` |
| `avo_rt_args_fixed` |  |  | `avo_sys.c` |
| `avo_env_args` |  | 소유 | `avo_sys.c` |
| `avo_env_var` | `name` 빌림 | 소유 | `avo_sys.c` |
| `avo_io_eprint` | `text` 빌림 |  | `avo_sys.c` |
| `avo_io_read_line` |  | 소유 | `avo_sys.c` |
| `avo_process_exit` |  | 돌아오지 않음 | `avo_sys.c` |
| `avo_process_run` | `program` 빌림, `args` 빌림, `input` 빌림 | 소유 | `avo_sys.c` |
| `avo_time_now` |  | `int64_t` | `avo_sys.c` |
| `avo_time_unix_ms` |  | `int64_t` | `avo_sys.c` |
| `avo_time_sleep` |  |  | `avo_sys.c` |
| `avo_duration_to_str` |  | 소유 | `avo_sys.c` |
| `avo_path_join` | `a` 빌림, `b` 빌림 | 소유 | `avo_sys.c` |
| `avo_path_normalize` | `path` 빌림 | 소유 | `avo_sys.c` |
| `avo_path_is_absolute` | `path` 빌림 | `_Bool` | `avo_sys.c` |
| `avo_path_parent` | `path` 빌림 | 소유 | `avo_sys.c` |
| `avo_path_file_name` | `path` 빌림 | 소유 | `avo_sys.c` |
| `avo_path_stem` | `path` 빌림 | 소유 | `avo_sys.c` |
| `avo_path_extension` | `path` 빌림 | 소유 | `avo_sys.c` |
| `avo_path_with_extension` | `path` 빌림, `extension` 빌림 | 소유 | `avo_sys.c` |
| `avo_path_components` | `path` 빌림 | 소유 | `avo_sys.c` |
| `avo_path_to_native` | `path` 빌림 | 소유 | `avo_sys.c` |
| `avo_path_separator` |  | 소유 | `avo_sys.c` |
| `avo_fs_read_text` | `name` 빌림 | 소유 | `avo_sys.c` |
| `avo_fs_read_lines` | `name` 빌림 | 소유 | `avo_sys.c` |
| `avo_fs_read_bytes` | `name` 빌림 | 소유 | `avo_sys.c` |
| `avo_fs_write_text` | `name` 빌림, `text` 빌림 | 소유 | `avo_sys.c` |
| `avo_fs_write_bytes` | `name` 빌림, `bytes` 빌림 | 소유 | `avo_sys.c` |
| `avo_fs_write_new` | `name` 빌림, `text` 빌림 | 소유 | `avo_sys.c` |
| `avo_fs_append_text` | `name` 빌림, `text` 빌림 | 소유 | `avo_sys.c` |
| `avo_fs_exists` | `name` 빌림 | `_Bool` | `avo_sys.c` |
| `avo_fs_is_file` | `name` 빌림 | `_Bool` | `avo_sys.c` |
| `avo_fs_is_dir` | `name` 빌림 | `_Bool` | `avo_sys.c` |
| `avo_fs_file_size` | `name` 빌림 | 소유 | `avo_sys.c` |
| `avo_fs_modified_ms` | `name` 빌림 | 소유 | `avo_sys.c` |
| `avo_fs_create_dir` | `name` 빌림 | 소유 | `avo_sys.c` |
| `avo_fs_list_dir` | `name` 빌림 | 소유 | `avo_sys.c` |
| `avo_fs_copy` | `from` 빌림, `to` 빌림 | 소유 | `avo_sys.c` |
| `avo_fs_rename` | `from` 빌림, `to` 빌림 | 소유 | `avo_sys.c` |
| `avo_fs_rename_new` | `from` 빌림, `to` 빌림 | 소유 | `avo_sys.c` |
| `avo_fs_remove_file` | `name` 빌림 | 소유 | `avo_sys.c` |
| `avo_fs_remove_dir` | `name` 빌림 | 소유 | `avo_sys.c` |
| `avo_fs_remove_dir_all` | `name` 빌림 | 소유 | `avo_sys.c` |
| `avo_fs_temp_dir` |  | 소유 | `avo_sys.c` |
| `avo_fs_current_dir` |  | 소유 | `avo_sys.c` |
| `avo_json_encode` | `value` 빌림 | 소유 | `avo_json.c` |
| `avo_json_decode` | `text` 빌림 | 소유 | `avo_json.c` |
| `avo_url_parse` | `input` 빌림 | 소유 | `avo_url.c` |
| `avo_mime_from_extension` | `extension` 빌림 | 소유 | `avo_url.c` |

## Calls to C

| 함수 | 객체 인자 | 결과 | 정의 |
| --- | --- | --- | --- |
| `avo_ffi_pin` | `object` 빌림 | 소유 | `avo_ffi.c` |
| `avo_ffi_release` | `guard` 변경 |  | `avo_ffi.c` |
| `avo_ffi_bytes` | `object` 빌림 | 인자의 내부 | `avo_ffi.c` |
| `avo_ffi_unique` | `object` 옮김 | 소유 | `avo_ffi.c` |
| `avo_ffi_pointer` |  | 소유 | `avo_ffi.c` |
| `avo_ffi_raw` | `optional` 빌림 | 소유 | `avo_ffi.c` |
| `avo_ffi_is_null` |  | `_Bool` | 헤더 |
| `avo_ffi_c_str_view` |  | 소유 | 헤더 |
| `avo_ffi_to_owned` |  | 소유 | `avo_ffi.c` |
| `avo_ffi_view_len` |  | `int64_t` | `avo_ffi.c` |
| `avo_ffi_run` |  |  | `avo_mem.c` |
| `avo_ffi_failed` |  | 돌아오지 않음 | `avo_mem.c` |
| `avo_ffi_returned` |  |  | 헤더 |
| `avo_ffi_code` |  | `avo_code` | 헤더 |
| `avo_ffi_captures` |  | 인자의 내부 | 헤더 |
