# Avo의 소스가 사용하는 기능

> 이 문서는 `node scripts/check-subset.mjs --write`가 만든다. 손으로 고치지 않는다. 옵션 없이 실행하면 문서가 소스와 같은지, 소스가 [자기 빌드 부분집합](../rfcs/0001-compiler-architecture.md#자기-빌드-부분집합) 안에 있는지 확인한다.

Avo가 자기 소스를 검사해 만든 타입 있는 HIR에서 뽑았다. 범위와 빈자리는 [자기 빌드 범위](bootstrap-scope.md)에서 다룬다.

| 구분 | 요소 |
| --- | --- |
| 선언 | `async fn`과 `await`, `mut` 매개변수, `use`, 구조체, 모듈 상수, 시험, 열거형, 함수 |
| 문장 | `assert`, `let`, `return`, `while`, 대입, 리스트의 `for`, 복합 대입, 정수 범위의 `for` |
| 식 | `Err`, `Ok`, `Some`, `bool`, `if`, `len`, `match`, `none`, `print`·`println`, 값에서 `T?`로의 변환, 구조체 생성, 리스트 리터럴, 맵 리터럴, 문자열, 문자열 보간, 블록, 상수 참조, 식 자리의 `return`, 열거형 생성, 인덱스 (리스트), 인덱스 (맵), 인덱스 (문자열), 정수, 튜플, 필드, 함수 호출 |
| 연산 | `!=`, `!=` (문자열), `%`, `&`, `*`, `+`, `+` (문자열), `-`, `/`, `<<`, `<=`, `<=` (문자열), `<`, `<` (문자열), `==`, `==` (문자열), `>=`, `>=` (문자열), `>>`, `>`, `>` (문자열), `??`, `^`, `and`, `not`, `or`, `\|`, 수의 변환 |
| 패턴 | `Err`, `Ok`, `Some`, `_`, `none`, 문자열, 열거형, 이름, 정수, 튜플 |
| 타입 | `Result`, `T?`, `[T]`, `bool`, `i32`, `i64`, `str`, `u64`, `u8`, `{K: V}`, 튜플 |
| 내장 메서드 | `[T].clear`, `[T].concat`, `[T].contains`, `[T].index_of`, `[T].insert`, `[T].is_empty`, `[T].join`, `[T].pop`, `[T].push`, `[T].remove`, `[T].reversed`, `[T].slice`, `[T].sorted`, `i64.abs`, `i64.clamp`, `i64.max`, `i64.min`, `i64.to_str`, `std 타입.as_nanos`, `std 타입.elapsed`, `std 타입.to_str`, `str.chars`, `str.compare`, `str.contains`, `str.ends_with`, `str.find`, `str.is_empty`, `str.lines`, `str.pad_left`, `str.pad_right`, `str.parse_int`, `str.repeat`, `str.replace`, `str.slice`, `str.split`, `str.starts_with`, `str.to_lower`, `str.to_upper`, `str.trim_end`, `str.trim_start`, `str.trim`, `{K: V}.contains`, `{K: V}.get`, `{K: V}.keys`, `{K: V}.remove` |
| 표준 라이브러리 | `std.env.args`, `std.env.var`, `std.fs.append_text`, `std.fs.copy`, `std.fs.create_dir`, `std.fs.current_dir`, `std.fs.exists`, `std.fs.file_size`, `std.fs.is_dir`, `std.fs.is_file`, `std.fs.list_dir`, `std.fs.modified_ms`, `std.fs.read_bytes`, `std.fs.read_lines`, `std.fs.read_text`, `std.fs.remove_dir_all`, `std.fs.remove_dir`, `std.fs.remove_file`, `std.fs.rename_new`, `std.fs.rename`, `std.fs.temp_dir`, `std.fs.write_bytes`, `std.fs.write_new`, `std.fs.write_text`, `std.io.eprint`, `std.io.eprintln`, `std.io.read_line`, `std.json.decode`, `std.mime.from_extension`, `std.path.components`, `std.path.extension`, `std.path.file_name`, `std.path.is_absolute`, `std.path.join`, `std.path.normalize`, `std.path.parent`, `std.path.separator`, `std.path.stem`, `std.path.to_native`, `std.path.with_extension`, `std.process.run`, `std.time.now`, `std.time.ns`, `std.time.sleep`, `std.time.unix_ms`, `std.url.parse` |
