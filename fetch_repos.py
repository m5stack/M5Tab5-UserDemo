import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile


def git(directory, *args):
    return subprocess.run(
        ["git", *args], cwd=directory, check=True, stdout=subprocess.PIPE, text=True
    ).stdout.strip()


def verify(directory, commit):
    if not (directory / ".git").exists():
        raise RuntimeError(f"{directory} is not a Git checkout")
    actual = git(directory, "rev-parse", "HEAD")
    if actual != commit:
        raise RuntimeError(f"{directory} is at {actual}, expected {commit}")
    if git(directory, "status", "--porcelain", "--untracked-files=normal"):
        raise RuntimeError(f"{directory} has local changes")


def fetch(directory, url, commit):
    if not re.fullmatch(r"[0-9a-f]{40}", commit):
        raise ValueError(f"Invalid commit for {directory}: {commit}")
    if directory.exists() or directory.is_symlink():
        verify(directory, commit)
        return

    directory.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=directory.parent) as temp:
        checkout = Path(temp) / directory.name
        git(temp, "init", "-q", checkout.name)
        git(checkout, "remote", "add", "origin", url)
        git(checkout, "fetch", "--depth=1", "--no-tags", "origin", commit)
        git(checkout, "checkout", "-q", "--detach", "FETCH_HEAD")
        verify(checkout, commit)
        checkout.rename(directory)


def main():
    root = Path(__file__).resolve().parent
    repos = json.loads((root / "repos.json").read_text(encoding="utf-8"))
    for repo in repos:
        fetch(root / repo["path"], repo["url"], repo["commit"])
        print(f"{repo['path']} @ {repo['commit'][:12]}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.CalledProcessError) as exc:
        sys.exit(f"Dependency setup failed: {exc}")
