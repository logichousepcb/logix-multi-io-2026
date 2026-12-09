# PlatformIO pre-build script: stamps the git revision into the firmware.
# FW_VERSION (semantic version) lives in src/config.h; FW_GIT_REV comes from
# `git describe`, e.g. "v0.2.0" on a tagged commit or "v0.2.0-3-gabc1234-dirty".
import subprocess

Import("env")  # noqa: F821  (provided by PlatformIO)


def git_rev():
    try:
        return subprocess.check_output(
            ["git", "describe", "--tags", "--always", "--dirty"],
            cwd=env["PROJECT_DIR"], stderr=subprocess.DEVNULL).decode().strip()  # noqa: F821
    except Exception:
        return "unknown"


rev = git_rev()
print("Firmware git revision: " + rev)
env.Append(CPPDEFINES=[("FW_GIT_REV", env.StringifyMacro(rev))])  # noqa: F821
