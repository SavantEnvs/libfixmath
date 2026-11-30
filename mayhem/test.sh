#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

# Upstream's suite: tests/tests.cmake builds one tests_<variant> per configuration (24), each
# run twice like upstream's ctest (main suite, and `staging`). Each run prints an "OK:" line per
# passing assertion group and "FAILED:" on a mismatch; a run passes only if it exits 0, prints no
# FAILED, and prints the OK line of its last top-level group (so a no-op binary fails).
B="$SRC/mayhem/build-tests"
mapfile -t BINS < <(ls "$B"/tests_* 2>/dev/null | grep -E '/tests_[a-z0-9]+$' | sort)
if [ "${#BINS[@]}" -ne 24 ]; then
  echo "expected 24 test variants in $B, found ${#BINS[@]} — run mayhem/build.sh" >&2
  emit_ctrf "libfixmath-tests" 0 1 0; exit 1
fi
pass=0; fail=0
for bin in "${BINS[@]}"; do
  for mode in main staging; do
    if [ "$mode" = main ]; then out=$("$bin" 2>&1); rc=$?; want='OK:.*test_trig\(\)'
    else out=$("$bin" staging 2>&1); rc=$?; want='OK:.*test_str_below_minimum\(\)'; fi
    if [ $rc -eq 0 ] && ! grep -q 'FAILED' <<<"$out" && grep -qE "$want" <<<"$out"; then
      pass=$((pass+1))
    else
      fail=$((fail+1)); echo "FAIL: $(basename "$bin") $mode (rc=$rc)"; tail -5 <<<"$out"
    fi
  done
done
emit_ctrf "libfixmath-tests" "$pass" "$fail" 0
