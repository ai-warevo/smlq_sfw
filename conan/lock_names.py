"""List the recipe name/version of every entry in a Conan lockfile, one per line, sorted.

`make lock-check` compares this list between the committed conan.lock and a fresh regeneration, because that is
the identity the two must share: package ids, recipe revisions and timestamps differ per configuration.
"""

import json
import sys


def main() -> int:
    with open(sys.argv[1], encoding="utf-8") as handle:
        lock = json.load(handle)
    for reference in sorted(lock["requires"] + lock.get("build_requires", [])):
        print(reference.split("#", 1)[0])
    return 0


if __name__ == "__main__":
    sys.exit(main())
