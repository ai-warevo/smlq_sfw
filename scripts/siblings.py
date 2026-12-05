"""`make install`'s first step: the sibling libraries ../tpl and ../tobus exist, and the commit of each is named.

The siblings float on their default branch by owner decision (docs/ARCHITECTURE.md, Build and Test), so the one
record of what a build linked is the line printed here: `conan create` packages whatever is checked out, and a
release is rebuilt from the commit it names. --dirty marks a tree with uncommitted changes, which is not a
rebuildable source.
"""

import os
import subprocess
import sys

SIBLINGS = {"tpl": "https://github.com/ai-warevo/tpl.git", "tobus": "https://github.com/ai-warevo/tobus.git"}


def main() -> int:
    commits = {}
    for name, url in SIBLINGS.items():
        path = os.path.join("..", name)
        try:
            if not os.path.isdir(path) and subprocess.run(["git", "clone", url, path]).returncode:
                return 1
            describe = subprocess.run(
                ["git", "-C", path, "describe", "--always", "--dirty"],
                stdout=subprocess.PIPE, encoding="utf-8", errors="replace",
            )
        except OSError as error:
            print(f"ERROR: git: {error}", file=sys.stderr)
            return 1
        commits[name] = describe.stdout.strip() if describe.returncode == 0 else ""
    print("siblings: " + " ".join(f"{name}={commit}" for name, commit in commits.items()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
