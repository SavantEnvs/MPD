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

# Run MPD's own suite (meson test over output/test, built by build.sh with -Dtest=true, normal flags).
# A test counts as passed only if meson reports OK AND, for gtest tests, gtest itself printed its
# "[  PASSED  ]" summary -- so a no-op binary that just exits 0 is counted as failed.
T=output/test
if [ ! -f "$T/build.ninja" ]; then
  echo "test.sh: $T not built -- run mayhem/build.sh first" >&2
  emit_ctrf "meson-gtest" 0 1 0
  exit 1
fi

rm -f "$T/meson-logs/testlog.json"
meson test -C "$T" --no-rebuild --num-processes "$MAYHEM_JOBS" --print-errorlogs || true

read -r passed failed skipped < <(python3 - "$T" <<'PY'
import json, subprocess, sys
build = sys.argv[1]
proto = {t["name"]: t["protocol"] for t in json.loads(subprocess.check_output(["meson", "introspect", "--tests", build]))}
passed = failed = skipped = 0
seen = set()
try:
    lines = open(f"{build}/meson-logs/testlog.json").read().splitlines()
except OSError:
    lines = []
for line in lines:
    r = json.loads(line)
    name = r["name"]; seen.add(name)
    if r["result"] == "SKIP":
        skipped += 1
    elif r["result"] == "OK" and (proto.get(name) != "gtest" or "[  PASSED  ]" in (r.get("stdout") or "")):
        passed += 1
    else:
        print(f"FAILED: {name} ({r['result']})", file=sys.stderr)
        failed += 1
missing = [n for n in proto if n not in seen]
for n in missing:
    print(f"FAILED: {n} (no result)", file=sys.stderr)
failed += len(missing)
print(passed, failed, skipped)
PY
)
emit_ctrf "meson-gtest" "$passed" "$failed" "$skipped"
