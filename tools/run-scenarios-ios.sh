#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
#
# The gallery's scenarios on a cable-connected iPhone: builds the scenario program for the
# phone (Xcode generator, build directory build-ios-scenarios/), signed for your
# development team, installs it as an app of its own, starts it and copies the step log
# and the pictures to build-ios-scenarios/scenario-runs/<run id>/, the layout of
# tools/run-scenarios.sh. The script adds build.log (configure and build), run.log (the
# console: the program's output) and devicectl.log (install and copy).
#
# The shared parts of a start script come from qt-quick-uitest. The script fetches it at
# the pinned commit into build-quickuitest/ before anything else (the first time from the
# network) and gives the build the same checkout; tests/scenarios/QuickUiTestPin.cmake
# names the commit.
#
# Do not interrupt a run. The program is started with `devicectl device process launch
# --console`, which waits until the program ends by itself and forwards every catchable
# signal to the app: Ctrl-C ends the app on the phone at once, and its run is lost.
#
# The phone: connected by USB cable and unlocked for the whole run. On an iPhone the
# gallery's bars are native views, which the harness does not reach and which are not in
# the pictures: the scenarios stay inside the Qt content there.
#
# One run at a time: the script holds a lock file and asks the phone whether the scenario
# program runs already; either one ends a second start.
#
# Settings of this machine and this account: read from tools/scenarios.local.env (ignored
# by git; copy it from tools/scenarios.env.example and fill it in). It is read as KEY=value
# lines, never sourced; a variable set in the shell environment wins over the file. All are
# required, there are no defaults (exit 2 without them, also for --dry-run):
#   NATIVEEXTRAS_TEST_IOS_DEVICE     the phone (udid, devicectl identifier or name)
#   NATIVEEXTRAS_TEST_IOS_TEAM       the Apple development team id the program is signed for
#   NATIVEEXTRAS_TEST_IOS_BUNDLE_ID  the program's bundle id, registrable for that team
#   QT_IOS_CMAKE                     the iOS Qt's qt-cmake
#   QT_HOST_PATH                     the host Qt (the macOS one of the same version)
# NATIVEEXTRAS_TEST_VERBOSE=1 shows the build's and the program's output live.
#
# Usage:
#   tools/run-scenarios-ios.sh [--scenarios a,b] [--dry-run]
#   tools/run-scenarios-ios.sh --help
#
# Exit codes: 0 passed, 1 failed (also a failed build or install, no result, or a run in
# progress), 2 usage error (also a missing or malformed setting), 6 no cable-connected,
# unlocked iPhone.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
BUILD_DIR="$ROOT/build-ios-scenarios"
XCODE_PROJECT="$BUILD_DIR/NativeExtras.xcodeproj"
TARGET_NAME="NativeExtrasGalleryScenarios"
APP_BUNDLE="$BUILD_DIR/tests/scenarios/Release-iphoneos/$TARGET_NAME.app"
HARNESS_DIR="$ROOT/build-quickuitest"

# Inside the program's data container: its data directory and its run folders
# (tests/scenarios/main.cpp derives them).
DATA_NAME="NativeExtrasGalleryScenarios"
RUNS_IN_CONTAINER="Library/Application Support/$DATA_NAME/integration-runs"
# The local run folders and the lock of a run in progress.
RUNS_DIR="$BUILD_DIR/scenario-runs"
LOCK_FILE="$RUNS_DIR/.lock"

LOCAL_SETTINGS="$HERE/scenarios.local.env"
REQUIRED_SETTINGS="NATIVEEXTRAS_TEST_IOS_DEVICE NATIVEEXTRAS_TEST_IOS_TEAM NATIVEEXTRAS_TEST_IOS_BUNDLE_ID QT_IOS_CMAKE QT_HOST_PATH"

usage() {
  cat <<'USAGE'
usage: tools/run-scenarios-ios.sh [--scenarios a,b] [--dry-run]
       tools/run-scenarios-ios.sh --help

Builds the gallery's scenario program for the iPhone (build-ios-scenarios/), installs it on
the cable-connected phone, runs it and copies the pictures, steps.jsonl and summary.json to
build-ios-scenarios/scenario-runs/<run id>/.

  --scenarios a,b   run only these scenarios (comma list of scenario names)
  --dry-run         print the device, the variables and the commands; never builds,
                    installs or starts anything

Do not interrupt a run: Ctrl-C reaches the app on the phone through devicectl and ends it
at once. The app ends by itself when the scenarios are done. The iPhone must be connected
by USB cable and unlocked for the whole run.

Settings: read from tools/scenarios.local.env (ignored by git; template
tools/scenarios.env.example). A variable set in the shell environment wins over the file.
Required, also for --dry-run (exit 2 without them):
  NATIVEEXTRAS_TEST_IOS_DEVICE      udid, devicectl identifier or name of the iPhone
  NATIVEEXTRAS_TEST_IOS_TEAM        the Apple development team id that signs the program
  NATIVEEXTRAS_TEST_IOS_BUNDLE_ID   the program's bundle id (your development team)
  QT_IOS_CMAKE                      the iOS Qt's qt-cmake
  QT_HOST_PATH                      the host Qt (the macOS one of the same version)

Environment:
  NATIVEEXTRAS_TEST_VERBOSE=1       show the build's and the program's output live

Exit codes: 0 passed, 1 failed, 2 usage error, 6 no cable-connected, unlocked iPhone.
USAGE
}

# What the harness's script libraries ask the caller for.
# shellcheck disable=SC2034  # read by the sourced libraries
{
  QUICKUITEST_TAG="run-scenarios-ios"
  QUICKUITEST_PROGRAM="$TARGET_NAME"
  QUICKUITEST_RESULT_MARKER="NATIVEEXTRAS_TEST_RESULT"
  QUICKUITEST_EXIT_FAILED=1
  QUICKUITEST_EXIT_USAGE=2
  # The gallery is always ready; the harness still wants a code for a run that is not.
  QUICKUITEST_EXIT_NOT_READY=3
  QUICKUITEST_EXIT_NO_CABLE=6
  QUICKUITEST_DEVICE_HINT="NATIVEEXTRAS_TEST_IOS_DEVICE picks another"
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
# shellcheck source=/dev/null
. "$HARNESS_DIR/src/scripts/local-settings.sh"
# shellcheck source=/dev/null
. "$HARNESS_DIR/src/scripts/scenario-iphone.sh"

# --- arguments ------------------------------------------------------------------------------

SCENARIOS=""
DRY_RUN=0
while [ $# -gt 0 ]; do
  case "$1" in
    -h | --help)
      usage
      exit 0
      ;;
    --dry-run) DRY_RUN=1 ;;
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

# --- settings -------------------------------------------------------------------------------

# shellcheck disable=SC2086 # the keys are separate words
quickuitest_read_settings "$LOCAL_SETTINGS" "$REQUIRED_SETTINGS" $REQUIRED_SETTINGS

MISSING=""
for KEY in $REQUIRED_SETTINGS; do
  [ -n "${!KEY:-}" ] || MISSING="${MISSING:+$MISSING, }$KEY"
done
if [ -n "$MISSING" ]; then
  quickuitest_die "$QUICKUITEST_EXIT_USAGE" "$MISSING not set: neither in the environment nor in tools/scenarios.local.env.
Create the local file from the template and fill it in (from the repository root):
  cp tools/scenarios.env.example tools/scenarios.local.env"
fi
# Both go into the build's command line and the Xcode project.
if ! [[ "$NATIVEEXTRAS_TEST_IOS_BUNDLE_ID" =~ ^[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)+$ ]]; then
  quickuitest_die "$QUICKUITEST_EXIT_USAGE" "NATIVEEXTRAS_TEST_IOS_BUNDLE_ID is not a bundle id (letters, digits, '-', dot-separated): '$NATIVEEXTRAS_TEST_IOS_BUNDLE_ID'"
fi
if ! [[ "$NATIVEEXTRAS_TEST_IOS_TEAM" =~ ^[A-Za-z0-9]+$ ]]; then
  quickuitest_die "$QUICKUITEST_EXIT_USAGE" "NATIVEEXTRAS_TEST_IOS_TEAM is not a team id (letters and digits)"
fi
BUNDLE_ID="$NATIVEEXTRAS_TEST_IOS_BUNDLE_ID"

# --- the run --------------------------------------------------------------------------------

check_tools() {
  [ -x "$QT_IOS_CMAKE" ] ||
    quickuitest_die "$QUICKUITEST_EXIT_FAILED" "no qt-cmake at $QT_IOS_CMAKE (QT_IOS_CMAKE names the iOS Qt's qt-cmake)"
  [ -d "$QT_HOST_PATH" ] ||
    quickuitest_die "$QUICKUITEST_EXIT_FAILED" "no host Qt at $QT_HOST_PATH (QT_HOST_PATH names the macOS Qt of the same version)"
  command -v xcodebuild >/dev/null 2>&1 ||
    quickuitest_die "$QUICKUITEST_EXIT_FAILED" "xcodebuild is not on PATH (Xcode missing?)"
}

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

run() {
  local run_id
  run_id="$(date -u +%Y%m%d-%H%M%S)"
  local dest="$RUNS_DIR/$run_id"
  local build_log="$dest/build.log"
  local log="$dest/run.log"
  local device_log="$dest/devicectl.log"

  # No NATIVEEXTRAS_TEST_OUTPUT_DIR: the program derives the run folder inside its
  # container. The app gets these variables and nothing of this shell's environment.
  local run_env=("NATIVEEXTRAS_TEST_RUN_ID=$run_id")
  [ -z "$SCENARIOS" ] || run_env+=("NATIVEEXTRAS_TEST_SCENARIOS=$SCENARIOS")

  if [ "$DRY_RUN" = 1 ]; then
    quickuitest_say "dry run, nothing built, installed or started"
    quickuitest_dry_run_device "$NATIVEEXTRAS_TEST_IOS_DEVICE"
  else
    mkdir -p "$RUNS_DIR"
    # A signal ends the script through exit, so the EXIT trap gives the lock back for
    # Ctrl-C, TERM and HUP too. It never touches the app on the phone.
    trap quickuitest_release_lock EXIT
    trap 'exit 130' INT
    trap 'exit 143' TERM
    trap 'exit 129' HUP
    quickuitest_take_lock "$LOCK_FILE"
    check_tools
    quickuitest_require_device "$NATIVEEXTRAS_TEST_IOS_DEVICE"
    quickuitest_check_app_not_running "/$TARGET_NAME.app/$TARGET_NAME" "before the build"
  fi

  local env_json
  env_json="$(quickuitest_environment_json "${run_env[@]}")" ||
    quickuitest_die "$QUICKUITEST_EXIT_FAILED" "could not write the program's environment as JSON (python3)"

  local configure_cmd=("$QT_IOS_CMAKE" -S "$ROOT" -B "$BUILD_DIR" -G Xcode
    -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64
    "-DQT_HOST_PATH=$QT_HOST_PATH" -DNATIVEEXTRAS_BUILD_SCENARIOS=ON
    "-DFETCHCONTENT_SOURCE_DIR_QUICKUITEST=$HARNESS_DIR/src"
    "-DNATIVEEXTRAS_DEVELOPMENT_TEAM=$NATIVEEXTRAS_TEST_IOS_TEAM"
    "-DNATIVEEXTRAS_SCENARIOS_BUNDLE_ID=$BUNDLE_ID")
  local build_cmd=(xcodebuild -project "$XCODE_PROJECT" -scheme "$TARGET_NAME"
    -configuration Release -sdk iphoneos -destination generic/platform=iOS
    -allowProvisioningUpdates build)
  local install_cmd=(xcrun devicectl device install app
    --device "$QUICKUITEST_DEVICE_CTL_ID" "$APP_BUNDLE")
  local launch_cmd=(xcrun devicectl device process launch
    --device "$QUICKUITEST_DEVICE_CTL_ID" --console
    --environment-variables "$env_json" "$BUNDLE_ID")

  if [ "$DRY_RUN" = 1 ]; then
    local line
    quickuitest_say "signing: bundle id $BUNDLE_ID, team from NATIVEEXTRAS_TEST_IOS_TEAM"
    quickuitest_say "environment of the program:"
    for line in "${run_env[@]}"; do
      echo "  $line"
    done
    quickuitest_say "build (log $build_log):"
    quickuitest_print_command "${configure_cmd[@]}"
    quickuitest_print_command "${build_cmd[@]}"
    quickuitest_say "install:"
    quickuitest_print_command "${install_cmd[@]}"
    quickuitest_say "scenarios (log $log; waits until the app has ended by itself, never interrupt it):"
    quickuitest_print_command "${launch_cmd[@]}"
    quickuitest_say "then the run folder $RUNS_IN_CONTAINER/$run_id out of the container"
    quickuitest_say "results would land in $dest"
    return
  fi

  # Run ids have a resolution of one second: never write into another run's folder.
  [ ! -e "$dest" ] ||
    quickuitest_die "$QUICKUITEST_EXIT_FAILED" "the run folder $dest exists already (another run started in the same second); run again"
  mkdir -p "$dest"
  quickuitest_say "run $run_id"
  quickuitest_say "building the scenario program for the iPhone; log: $build_log"
  local status=0
  quickuitest_run_logged "$build_log" configure_and_build "${configure_cmd[@]}" -- "${build_cmd[@]}" || status=$?
  if [ "$status" != 0 ]; then
    echo "$QUICKUITEST_TAG: the build failed (exit $status). Last lines of $build_log:" >&2
    tail -n 40 "$build_log" >&2 || true
    quickuitest_die "$QUICKUITEST_EXIT_FAILED" "the build failed (exit $status); nothing was installed or started"
  fi
  [ -d "$APP_BUNDLE" ] ||
    quickuitest_die "$QUICKUITEST_EXIT_FAILED" "the build left no app at $APP_BUNDLE"

  # Again, right before the app is replaced and started: the build may have taken minutes.
  quickuitest_check_app_not_running "/$TARGET_NAME.app/$TARGET_NAME" "before the install"
  quickuitest_say "installing the scenario program on $QUICKUITEST_DEVICE_NAME; log: $device_log"
  if ! "${install_cmd[@]}" >>"$device_log" 2>&1; then
    echo "$QUICKUITEST_TAG: the install failed. Last lines of $device_log:" >&2
    tail -n 20 "$device_log" >&2 || true
    quickuitest_die "$QUICKUITEST_EXIT_FAILED" "the install failed; nothing was started (is the phone still connected and unlocked?)"
  fi

  quickuitest_say "running the scenarios on $QUICKUITEST_DEVICE_NAME; log: $log"
  quickuitest_say "do not interrupt: Ctrl-C would end the app on the phone; it ends by itself"
  status=0
  quickuitest_run_logged "$log" quickuitest_launch "${launch_cmd[@]}" || status=$?

  if ! quickuitest_copy_from_container "$BUNDLE_ID" "$RUNS_IN_CONTAINER" "$run_id" "$dest"; then
    quickuitest_warn "could not copy the run folder out of the app's container (see $device_log)"
  fi

  # summary.json decides; the console's markers are the cross-check and the fallback.
  local console result
  console="$(quickuitest_marker "$QUICKUITEST_RESULT_MARKER" "$log")"
  result="$(quickuitest_summary_result "$dest/summary.json")"
  if [ -z "$result" ]; then
    result="$console"
    [ -z "$console" ] ||
      quickuitest_warn "no result in a copied summary.json: the result is the console's marker"
  elif [ -n "$console" ] && [ "$console" != "$result" ]; then
    quickuitest_warn "the console's marker says $console, the copied summary.json says $result; summary.json counts"
  fi

  quickuitest_say "results: $dest"
  quickuitest_print_summary "$dest/summary.json"
  quickuitest_finish_run "$result" "$status" "$log" "$dest"
}

run
