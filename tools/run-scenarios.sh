#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
#
# The gallery's scenarios on the Mac: builds the scenario program in build-macos/ and runs
# it. The step log, the pictures and summary.json land in
# build-macos/scenario-runs/<run id>/, beside build.log (configure and build) and run.log
# (the program's whole output).
#
# The shared parts of a start script come from qt-quick-uitest. The script fetches it at
# the pinned commit into build-quickuitest/ before anything else (the first time from the
# network) and gives the build the same checkout; tests/scenarios/QuickUiTestPin.cmake
# names the commit.
#
# Without a window by default (the program runs offscreen unless a platform is named), so a
# run needs nobody at the Mac and takes no focus. --visible sets QT_QPA_PLATFORM=cocoa for
# the real rendering; the window must then stay in front for the whole run.
#
# QT_CMAKE names Qt's qt-cmake for macOS (default: qt-cmake on PATH). It is needed only
# while build-macos/ is not configured yet. NATIVEEXTRAS_TEST_VERBOSE=1 shows the build's
# and the program's output live.
#
# Usage:
#   tools/run-scenarios.sh [--scenarios a,b] [--visible]
#   tools/run-scenarios.sh --help
#
# Exit codes: 0 passed, 1 failed (also a failed build, or no result marker), 2 usage error.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT/build-macos"
PROGRAM="$BUILD_DIR/tests/scenarios/NativeExtrasGalleryScenarios"
RUNS_DIR="$BUILD_DIR/scenario-runs"
HARNESS_DIR="$ROOT/build-quickuitest"

usage() {
  cat <<'USAGE'
usage: tools/run-scenarios.sh [--scenarios a,b] [--visible]
       tools/run-scenarios.sh --help

Builds the gallery's scenario program (build-macos/) and runs its scenarios; the pictures,
steps.jsonl and summary.json land in build-macos/scenario-runs/<run id>/.

  --scenarios a,b   run only these scenarios (comma list of scenario names)
  --visible         show the window (the real rendering; it must stay in front); without
                    it the run is offscreen

Environment:
  QT_CMAKE                      Qt's qt-cmake for macOS, for the first configure
                                (default: qt-cmake on PATH)
  NATIVEEXTRAS_TEST_VERBOSE=1   show the build's and the program's output live

Exit codes: 0 passed, 1 failed, 2 usage error.
USAGE
}

# What the harness's script library asks the caller for.
# shellcheck disable=SC2034  # read by the sourced library
{
  QUICKUITEST_TAG="run-scenarios"
  QUICKUITEST_PROGRAM="NativeExtrasGalleryScenarios"
  QUICKUITEST_RESULT_MARKER="NATIVEEXTRAS_TEST_RESULT"
  QUICKUITEST_EXIT_FAILED=1
  QUICKUITEST_EXIT_USAGE=2
  # The gallery is always ready; the harness still wants a code for a run that is not.
  QUICKUITEST_EXIT_NOT_READY=3
  QUICKUITEST_VERBOSE="${NATIVEEXTRAS_TEST_VERBOSE:-}"
}

# Help needs no harness. Everything else waits for its functions, so the two messages
# before them are this script's own.
case "${1:-}" in
  -h | --help)
    usage
    exit 0
    ;;
esac
if ! command -v cmake >/dev/null 2>&1; then
  echo "$QUICKUITEST_TAG: cmake is not on PATH" >&2
  exit "$QUICKUITEST_EXIT_FAILED"
fi
if ! cmake "-DDEST=$HARNESS_DIR" -P "$ROOT/tests/scenarios/FetchQuickUiTest.cmake"; then
  echo "$QUICKUITEST_TAG: could not fetch the harness into $HARNESS_DIR (no network?)" >&2
  exit "$QUICKUITEST_EXIT_FAILED"
fi
# shellcheck source=/dev/null
. "$HARNESS_DIR/src/scripts/scenario-run.sh"

SCENARIOS=""
VISIBLE=0
while [ $# -gt 0 ]; do
  case "$1" in
    -h | --help)
      usage
      exit 0
      ;;
    --visible) VISIBLE=1 ;;
    --scenarios)
      [ $# -ge 2 ] || quickuitest_usage_error "$1 needs a value"
      SCENARIOS="$2"
      shift
      ;;
    --scenarios=*) SCENARIOS="${1#*=}" ;;
    *) quickuitest_usage_error "unknown argument: $1" ;;
  esac
  shift
done
quickuitest_check_scenarios --scenarios "$SCENARIOS"

command -v ninja >/dev/null 2>&1 ||
  quickuitest_die "$QUICKUITEST_EXIT_FAILED" "ninja is not on PATH"

RUN_ID="$(date -u +%Y%m%d-%H%M%S)"
DEST="$RUNS_DIR/$RUN_ID"
BUILD_LOG="$DEST/build.log"
RUN_LOG="$DEST/run.log"
# Run ids have a resolution of one second: never write into another run's folder.
[ ! -e "$DEST" ] ||
  quickuitest_die "$QUICKUITEST_EXIT_FAILED" "the run folder $DEST exists already; run again"

# A configured build directory knows its Qt; only the first configure needs qt-cmake.
if [ -f "$BUILD_DIR/CMakeCache.txt" ]; then
  CONFIGURE=(cmake -S "$ROOT" -B "$BUILD_DIR")
else
  QT_CMAKE="${QT_CMAKE:-qt-cmake}"
  command -v "$QT_CMAKE" >/dev/null 2>&1 ||
    quickuitest_die "$QUICKUITEST_EXIT_FAILED" "no qt-cmake at '$QT_CMAKE' (QT_CMAKE names Qt's qt-cmake for macOS)"
  CONFIGURE=("$QT_CMAKE" -S "$ROOT" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release)
fi
# The checkout this script's libraries come from, so the build and the script agree.
CONFIGURE+=(-DNATIVEEXTRAS_BUILD_SCENARIOS=ON
  "-DFETCHCONTENT_SOURCE_DIR_QUICKUITEST=$HARNESS_DIR/src")

# Runs the commands of a build, whose words are the arguments up to `--` and after it.
configure_and_build() {
  local configure=()
  while [ "$1" != "--" ]; do
    configure+=("$1")
    shift
  done
  shift
  "${configure[@]}" && "$@"
}

mkdir -p "$DEST"
quickuitest_say "run $RUN_ID"
quickuitest_say "building the scenario program; log: $BUILD_LOG"
status=0
quickuitest_run_logged "$BUILD_LOG" configure_and_build "${CONFIGURE[@]}" -- \
  cmake --build "$BUILD_DIR" --target NativeExtrasGalleryScenarios || status=$?
if [ "$status" != 0 ]; then
  tail -n 40 "$BUILD_LOG" >&2 || true
  quickuitest_die "$QUICKUITEST_EXIT_FAILED" "the build failed (exit $status); nothing was started"
fi
[ -x "$PROGRAM" ] ||
  quickuitest_die "$QUICKUITEST_EXIT_FAILED" "the build left no program at $PROGRAM"

# A variable inherited from the caller's shell must not narrow the run or pick the platform.
# env takes its options before the first assignment.
cmd=(env)
[ -n "$SCENARIOS" ] || cmd+=(-u NATIVEEXTRAS_TEST_SCENARIOS)
cmd+=("NATIVEEXTRAS_TEST_RUN_ID=$RUN_ID" "NATIVEEXTRAS_TEST_OUTPUT_DIR=$DEST")
[ -z "$SCENARIOS" ] || cmd+=("NATIVEEXTRAS_TEST_SCENARIOS=$SCENARIOS")
if [ "$VISIBLE" = 1 ]; then
  cmd+=("QT_QPA_PLATFORM=cocoa")
else
  cmd+=("QT_QPA_PLATFORM=offscreen")
fi
cmd+=("$PROGRAM")

quickuitest_say "running the scenarios; log: $RUN_LOG"
status=0
quickuitest_run_logged "$RUN_LOG" "${cmd[@]}" || status=$?

result="$(quickuitest_marker "$QUICKUITEST_RESULT_MARKER" "$RUN_LOG")"
quickuitest_say "results: $DEST"
quickuitest_print_summary "$DEST/summary.json"
quickuitest_finish_run "$result" "$status" "$RUN_LOG" "$DEST"
