#!/usr/bin/env bash
#
# mayhem/build.sh — build libfixmath's fuzz harnesses and its own test suite.
#
# Runs inside the commit image as `mayhem` in /mayhem; CC/SANITIZER_FLAGS/LIB_FUZZING_ENGINE/
# STANDALONE_FUZZ_MAIN come from the base image ENV. Re-runnable and offline (no dependencies
# beyond libm). Outputs:
#   /mayhem/fuzz_<t> and /mayhem/fuzz_<t>-standalone  (sanitized library + harness, DWARF 3)
#   mayhem/build-tests/tests_<variant>                (upstream's 24 test variants, normal flags)
# Both build dirs match upstream's `*build-*` .gitignore pattern, so `git clean -ffdX` removes them.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

# UBSan relaxation (recorded in the PR): only `shift-base`. libfixmath left-shifts negative
# fix16_t values throughout (e.g. `product_hi << 16` in fix16_mul, fix16.c), which clang
# implements as the two's-complement result; it is well defined in C++20 and floods every target.
# Signed overflow, negation overflow, out-of-range shift exponents etc. stay on and halting.
FUZZ_FLAGS="$SANITIZER_FLAGS -fno-sanitize=shift-base $DEBUG_FLAGS"

cd "$SRC"
OUT="$SRC/mayhem/build-fuzz"
mkdir -p "$OUT"

# LSan off at build time (leaks are not this fleet's bug class); ASan/UBSan stay on.
$CXX $FUZZ_FLAGS -c mayhem/lsan_off.cc -o "$OUT/lsan_off.o"
$CC $FUZZ_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"

# build_lib <libdir> <extra cflags> <defines...>: the whole library, sanitized, as
# $OUT/<libdir>/libfixmath.a. The same defines must reach the harness (fix16.h inlines use them).
build_lib() {
  local d="$1" extra="$2"; shift 2
  mkdir -p "$OUT/$d"
  rm -f "$OUT/$d"/*.o "$OUT/$d/libfixmath.a"
  local objs=()
  for src in libfixmath/*.c; do
    local o="$OUT/$d/$(basename "${src%.c}").o"
    $CC -std=c11 $FUZZ_FLAGS $extra "$@" -I. -c "$src" -o "$o"
    objs+=("$o")
  done
  ${AR:-ar} rcs "$OUT/$d/libfixmath.a" "${objs[@]}"
}

# Each configuration twice: with SanCov edge instrumentation (fuzzer-no-link) for the libFuzzer
# binary, and without it for the -standalone reproducer (which links no libFuzzer runtime).
# build_variant <variant> <defines...>
build_variant() {
  local v="$1"; shift
  build_lib "$v-fuzz" "-fsanitize=fuzzer-no-link" "$@"
  build_lib "$v-standalone" "" "$@"
}

# build_fuzzer <name> <harness.c> <variant> <defines...>
build_fuzzer() {
  local name="$1" harness="$2" v="$3"; shift 3
  $CC -std=c11 $FUZZ_FLAGS "$@" -I. $LIB_FUZZING_ENGINE \
      "$harness" "$OUT/$v-fuzz/libfixmath.a" "$OUT/lsan_off.o" -lm -lstdc++ -o "/mayhem/$name"
  $CC -std=c11 $FUZZ_FLAGS "$@" -I. \
      "$harness" "$OUT/standalone_main.o" "$OUT/$v-standalone/libfixmath.a" "$OUT/lsan_off.o" \
      -lm -lstdc++ -o "/mayhem/$name-standalone"
}

ALT_DEFS=(-DFIXMATH_NO_64BIT -DFIXMATH_NO_HARD_DIVISION)
build_variant default
build_variant no64 "${ALT_DEFS[@]}"

H=mayhem/harnesses
build_fuzzer fuzz_str        $H/fuzz_str.c   default
build_fuzzer fuzz_arith      $H/fuzz_arith.c default
build_fuzzer fuzz_trig       $H/fuzz_trig.c  default
build_fuzzer fuzz_fft        $H/fuzz_fft.c   default
build_fuzzer fuzz_arith_no64 $H/fuzz_arith.c no64 "${ALT_DEFS[@]}"

# Upstream's own test suite (tests/tests.cmake: 24 configuration variants), NORMAL flags.
cmake -S . -B mayhem/build-tests -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_C_FLAGS="$COVERAGE_FLAGS" -DCMAKE_CXX_FLAGS="$COVERAGE_FLAGS" \
      -DCMAKE_EXE_LINKER_FLAGS="$COVERAGE_FLAGS"
cmake --build mayhem/build-tests -j"$MAYHEM_JOBS" --target make_tests
