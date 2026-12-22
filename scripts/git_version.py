Import("env")
import subprocess

def get_git_hash():
    try:
        h = subprocess.check_output(
            ["git", "rev-parse", "--short", "HEAD"],
            stderr=subprocess.DEVNULL,
            text=True,
        ).strip()
        dirty = subprocess.call(
            ["git", "diff", "--quiet"],
            stderr=subprocess.DEVNULL,
        ) != 0
        return f"{h}-dirty" if dirty else h
    except Exception:
        return "unknown"

git_hash = get_git_hash()
env.Append(CPPDEFINES=[("LOFTED_GIT_HASH", env.StringifyMacro(git_hash))])
