#!/bin/sh
# Run from any directory: sh run-linux.sh /path/to/avocet /new/output/directory [existing-test]
set -u
compiler=$1
output=$2
existing_test=${3:-../avocet/tests/ui/pass/alpha3_col_06_while_sum.avo}
root=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
cd "$root" || exit 1
case "$compiler" in /*) ;; *) echo 'Use an absolute compiler path' >&2; exit 1;; esac
case "$output" in /*) ;; *) echo 'Use an absolute output path' >&2; exit 1;; esac
if [ -e "$output" ]; then echo 'Output directory already exists' >&2; exit 1; fi
mkdir -p "$output" || exit 1
scratch=$(mktemp -d "${TMPDIR:-/tmp}/avo-week03.XXXXXXXX") || exit 1
cases=docs/research/baseline/cases
run() {
    name=$1
    shift
    "$@" >"$output/$name.stdout.txt" 2>"$output/$name.stderr.txt"
    code=$?
    printf '%s\n' "$code" >"$output/$name.exit.txt"
}
run version "$compiler" --version
run check-good "$compiler" check "$cases/good.avo"
run test-good "$compiler" test "$cases/good.avo"
run test-existing "$compiler" test "$existing_test"
run check-type-error "$compiler" check --error-format ai-json "$cases/type-error.avo"
run check-alias-error "$compiler" check --error-format ai-json "$cases/alias-error.avo"
run check-syntax-error "$compiler" check --error-format ai-json "$cases/syntax-error.avo"
run check-scoped-error "$compiler" check --error-format ai-json "$cases/scoped-error.avo"
run build-good "$compiler" build "$cases/good.avo" -o "$scratch/good"
if [ "$(cat "$output/build-good.exit.txt")" = 0 ] && [ -f "$scratch/good" ]; then run run-good "$scratch/good"; fi
run build-trap "$compiler" build "$cases/trap.avo" -o "$scratch/trap"
if [ "$(cat "$output/build-trap.exit.txt")" = 0 ] && [ -f "$scratch/trap" ]; then run run-trap "$scratch/trap"; fi
run build-precedence "$compiler" build "$cases/precedence.avo" -o "$scratch/precedence"
if [ "$(cat "$output/build-precedence.exit.txt")" = 0 ] && [ -f "$scratch/precedence" ]; then run run-precedence "$scratch/precedence"; fi
run release-missing-llvm env AVOCET_LLVM_CLANG="$scratch/missing-clang" "$compiler" build --release "$cases/good.avo" -o "$scratch/strict"
run release-fallback env AVOCET_LLVM_CLANG="$scratch/missing-clang" "$compiler" build --release --allow-cranelift-fallback "$cases/good.avo" -o "$scratch/fallback"
printf 'Results: %s; scratch: %s\n' "$output" "$scratch"
