# SPDX-License-Identifier: BSD-3-Clause
"""Runs the test host (tests/auto) on an Android emulator or device over adb.

Used by compare_physics.py and compare_route.py (--android): installs the host's package,
starts it with test switches, waits until it has quit and fetches the CSVs it wrote.

- The switches travel in the start intent (`am start -e applicationArguments "..."`). Qt for
  Android hands them to the app only if its package is debuggable.
- The host writes into its own files directory, which adb reads with `run-as`: again only
  for a debuggable package. tests/auto/CMakeLists.txt therefore packages the host as a
  debug package in every build type.
- Nothing reports an app's exit code. The host logs "NativeExtrasTestHost: exit code <n>"
  when it quits (tests/auto/main.cpp); a run without that line in the device's log has
  crashed or was killed and counts as failed, whatever CSVs it left behind.

adb is taken from PATH, then from $ANDROID_SDK_ROOT or $ANDROID_HOME (platform-tools/adb),
then from Android Studio's default SDK location. Standard library only.
"""

import os
import re
import shlex
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
DEFAULT_APK = os.path.join(ROOT, "build-android/tests/auto/android-build/NativeExtrasTestHost.apk")
# Qt's default package name for a target without a manifest of its own
PACKAGE = "org.qtproject.example.NativeExtrasTestHost"
ACTIVITY = "org.qtproject.qt.android.bindings.QtActivity"
EXIT_LINE = re.compile(r"NativeExtrasTestHost: exit code (-?\d+)")
# what to show of the device's log when a run fails: Qt's messages and the system's crash reports
LOG_TAGS = ("default", "qt.", "Qt", "DEBUG", "libc", "AndroidRuntime")


def add_arguments(parser):
    """The options both compare scripts share."""
    parser.add_argument("--android", nargs="?", const="", metavar="SERIAL",
                        help="run the test host on an Android emulator or device over adb "
                             "(SERIAL as in `adb devices`; not needed if only one is connected)")
    parser.add_argument("--apk", default=DEFAULT_APK,
                        help="the test host's package for --android (installed before the run)")


def find_adb():
    adb = shutil.which("adb")
    if adb:
        return adb
    sdks = [os.environ.get("ANDROID_SDK_ROOT"), os.environ.get("ANDROID_HOME"),
            os.path.expanduser("~/Library/Android/sdk"), os.path.expanduser("~/Android/Sdk")]
    for sdk in sdks:
        adb = os.path.join(sdk, "platform-tools", "adb") if sdk else ""
        if os.path.isfile(adb):
            return adb
    sys.exit("adb not found: put it on PATH or set ANDROID_SDK_ROOT")


class Device:
    """One emulator or device; every step exits the script with a message if it fails."""

    def __init__(self, serial=""):
        self.adb = [find_adb()] + (["-s", serial] if serial else [])
        r = self._adb("get-state", check=False)
        if r.returncode != 0 or r.stdout.strip() != "device":
            sys.exit(f"No usable Android device ({(r.stderr or r.stdout).strip()}); see `adb devices`")

    def _adb(self, *args, check=True, text=True, timeout=120):
        r = subprocess.run(self.adb + list(args), capture_output=True, text=text, timeout=timeout)
        if check and r.returncode != 0:
            sys.exit(f"adb {' '.join(args)} failed ({r.returncode}):\n{r.stderr if text else r.stderr.decode()}")
        return r

    def _shell(self, command, **kwargs):
        """command: one string, parsed by the device's shell."""
        return self._adb("shell", command, **kwargs)

    def install(self, apk):
        if not os.path.isfile(apk):
            sys.exit(f"No package at {apk}: build the `apk` target of the Android build, or pass --apk")
        self._adb("install", "-r", apk, timeout=300)
        r = self._shell(f"run-as {PACKAGE} pwd", check=False)
        if r.returncode != 0:
            sys.exit(f"The installed package is not debuggable ({(r.stderr or r.stdout).strip()}); "
                     "the test host needs a debug package, see tests/auto/CMakeLists.txt")
        self.data = r.stdout.strip()

    def out_dir(self, name):
        """An empty directory in the host's files directory -> its path on the device."""
        self._shell(f"run-as {PACKAGE} sh -c 'rm -rf files/{name} && mkdir -p files/{name}'")
        return f"{self.data}/files/{name}"

    def run(self, switches, timeout=300):
        """Starts the host with the switches and waits until it has quit. Exits the script
        unless the host reported exit code 0."""
        if any(c.isspace() for s in switches for c in s):
            sys.exit("A switch for the test host on Android must not contain spaces")
        # nothing draws, and no frame clock runs, behind a dark screen or the lock screen
        self._shell("input keyevent KEYCODE_WAKEUP; wm dismiss-keyguard", check=False)
        self._shell(f"am force-stop {PACKAGE}")
        since = self._shell("date +'%m-%d %H:%M:%S.000'").stdout.strip()
        r = self._shell(f"am start -W -n {PACKAGE}/{ACTIVITY} -e applicationArguments "
                        + shlex.quote(" ".join(switches)))
        if "Error" in r.stdout + r.stderr:
            sys.exit(f"Could not start the test host:\n{r.stdout}{r.stderr}")
        deadline = time.monotonic() + timeout
        while self._shell(f"pidof {PACKAGE}", check=False).stdout.strip():
            if time.monotonic() > deadline:
                self._shell(f"am force-stop {PACKAGE}")
                sys.exit(f"The test host did not quit within {timeout} s:\n{self._log(since)}")
            time.sleep(0.5)
        log = self._adb("logcat", "-d", "-v", "brief", "-T", since).stdout
        m = EXIT_LINE.search(log)
        if not m:
            sys.exit(f"The test host ended without reporting an exit code (crashed?):\n{self._log(since)}")
        if m.group(1) != "0":
            sys.exit(f"App run failed ({m.group(1)}):\n{self._log(since)}")

    def _log(self, since, lines=40):
        log = self._adb("logcat", "-d", "-v", "brief", "-T", since, check=False).stdout.splitlines()
        ours = [ln for ln in log if ln[2:].startswith(LOG_TAGS)]
        return "\n".join(ours[-lines:])

    def fetch(self, remote_dir, local_dir):
        """Copies the files of a directory made by out_dir() -> their number."""
        rel = remote_dir[len(self.data) + 1:]
        names = self._shell(f"run-as {PACKAGE} ls {rel}").stdout.split()
        os.makedirs(local_dir, exist_ok=True)
        for name in names:
            # exec-out: the bytes as they are, no terminal in between
            r = self._adb("exec-out", f"run-as {PACKAGE} cat {rel}/{name}", text=False)
            with open(os.path.join(local_dir, name), "wb") as f:
                f.write(r.stdout)
        return len(names)
