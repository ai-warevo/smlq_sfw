"""`make local-lock` and `make ci-lock-check`: regenerate the Conan lock closure, then write it or compare it.

conan.lock pins every ConanCenter recipe of the closure, transitive ones included. The first-party recipes are
removed from the fresh closure so they stay out of the committed lock — a sibling's VERSION is shared by many
commits, so a lock entry could not be reproducible, only harder to update (the full reasons are in
docs/ARCHITECTURE.md, Build and Test: What is pinned, and what floats) — and `check` compares the two files by
recipe name/version: the identity the two must share, because package ids, recipe revisions and timestamps
differ per configuration.

The two modes seed Conan differently on purpose. `check` resolves against the committed lock (`--lockfile=<it>`,
partial and clean, never --update), so a ConanCenter range cannot resolve to a newer release in CI than it did
when the lock was written; a conanfile.py that disagrees with the lock still shows as drift. `create` is the
explicit refresh: an empty `--lockfile=` stops Conan from seeding the result with the committed conan.lock it finds
next to the conanfile (without it a recipe dropped from conanfile.py would survive every regeneration), and
`--update` asks ConanCenter what is newest today.
"""

import argparse
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path


def run(cmd: list[str]) -> int:
    """Run a tool by argument list (never through a shell) and return its status; 127 when it is not on PATH."""
    try:
        return subprocess.run(cmd).returncode
    except FileNotFoundError:
        print(f"ERROR: {cmd[0]} not found on PATH", file=sys.stderr)
        return 127


def regenerate(args: argparse.Namespace) -> int:
    """Write the closure of the conanfile to args.out, without the first-party recipes."""
    cmd = ["conan", "lock", "create", args.file]
    cmd.extend(
        [f"--lockfile={args.committed}", "--lockfile-partial", "--lockfile-clean"]
        if args.mode == "check"
        else ["--lockfile=", "--update"]
    )
    cmd.extend([f"--lockfile-out={args.out}", f"-pr:a={args.profile}", "-s", f"build_type={args.build_type}"])
    status = run(cmd)
    if status:
        return status
    for pattern in args.strip:
        status = run([
            "conan", "lock", "remove", f"--lockfile={args.out}", f"--lockfile-out={args.out}",
            f"--requires={pattern}",
        ])
        if status:
            return status
    return 0


def names(path: str) -> list[str]:
    """The recipe name/version of every entry in a lockfile, sorted: the reference without its '#' recipe revision."""
    with open(path, encoding="utf-8") as handle:
        lock = json.load(handle)
    return sorted(reference.split("#", 1)[0] for reference in lock["requires"] + lock.get("build_requires", []))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("mode", choices=["create", "check"])
    parser.add_argument("--file", required=True, help="the conanfile (CONAN_FILE)")
    parser.add_argument("--profile", required=True, help="Conan profile path (CONAN_PROFILE_PATH)")
    parser.add_argument("--build-type", required=True)
    parser.add_argument("--out", required=True, help="scratch file the fresh closure is written to (under build/)")
    parser.add_argument(
        "--committed", required=True, help="the committed lock (CONAN_LOCK): written by create, compared by check"
    )
    parser.add_argument(
        "--strip", action="append", default=[], help="a require removed from the fresh closure, repeatable "
        "(FIRST_PARTY_REQUIRES)"
    )
    parser.add_argument("--preset", required=True, help="names the preset in the diagnostics")
    args = parser.parse_args()

    if os.name == "nt":
        print(
            "SKIP: the committed lock is the Linux closure "
            "(tdlib adds openssl/zlib/gperf on Windows)"
        )
        return 0
    Path(args.out).parent.mkdir(parents=True, exist_ok=True)

    status = regenerate(args)
    if status:
        if args.mode == "check":
            print(
                f"ERROR: the dependency graph of {args.file} does not resolve against {args.committed} (see above). "
                f"On a development box run\n"
                f"       'make deps PRESET={args.preset}' first; a version conflicting with a locked or transitive\n"
                f"       entry is another cause — then 'make local-lock PRESET={args.preset}' and commit the result",
                file=sys.stderr,
            )
        return status

    if args.mode == "create":
        shutil.copyfile(args.out, args.committed)
        print(f"wrote {args.committed} ({args.preset}, {args.build_type}); commit it")
        return 0

    committed, fresh = names(args.committed), names(args.out)
    if committed != fresh:
        # All of it on stderr: a reader of the merged CI log sees the drift before the line that says "above".
        for name in sorted(set(committed) - set(fresh)):
            print(f"< {name}", file=sys.stderr)
        for name in sorted(set(fresh) - set(committed)):
            print(f"> {name}", file=sys.stderr)
        print(
            f"ERROR: {args.committed} is out of date with {args.file} "
            "(recipe name/version above: < committed, > fresh)\n"
            f"       run 'make local-lock PRESET={args.preset}' and commit the result",
            file=sys.stderr,
        )
        return 1
    print(f"LOCK OK ({args.preset})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
