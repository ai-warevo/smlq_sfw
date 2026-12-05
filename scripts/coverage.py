"""`make coverage`: build the coverage preset, run the suite on a clean counter set, and report with gcovr.

Counters from an earlier run would be summed into this one, so every .gcda is deleted before the tests; the suite
runs serially because test cases of one binary share fixed temp directories; the report covers app/ and lib/ minus
the tests and main.cpp (--filters, --excludes). The Makefile's GCOVR_OPTS carries the flags gcovr needs for the
known gcov bug (GCC PR 68080, a negative hit count after an exhaustive switch).
"""

import argparse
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


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--make", default="make", help="the make executable, for `make build` and `make ctest-only`")
    parser.add_argument("--preset", required=True, help="the coverage preset (COVERAGE_PRESET)")
    parser.add_argument("--gcov", required=True, help="gcov executable matching the compiler (GCOV)")
    parser.add_argument("--filters", nargs="*", default=[], help="directories to report on (GCOVR_FILTERS)")
    parser.add_argument("--excludes", nargs="*", default=[], help="paths to leave out of the report (GCOVR_EXCLUDES)")
    parser.add_argument("--xml", required=True, help="Cobertura report path (COVERAGE_XML)")
    parser.add_argument("--html", required=True, help="HTML report directory (COVERAGE_HTML)")
    parser.add_argument("gcovr_options", nargs="*", help="further gcovr options (GCOVR_OPTS), after --")
    args = parser.parse_args()

    for tool in ("gcovr", args.gcov):
        if shutil.which(tool) is None:
            print(f"ERROR: {tool} not found", file=sys.stderr)
            return 1
    if status := run([args.make, "build", f"PRESET={args.preset}"]):
        return status
    tree = Path("build") / args.preset
    for counter in tree.rglob("*.gcda"):
        counter.unlink()
    if status := run([args.make, "ctest-only", f"PRESET={args.preset}", "CTEST_JOBS="]):
        return status
    shutil.rmtree(args.html, ignore_errors=True)
    Path(args.xml).unlink(missing_ok=True)
    Path(args.html).mkdir(parents=True, exist_ok=True)

    root = os.getcwd()  # the filters are absolute: gcovr matches them against the object paths gcov reports
    status = run([
        "gcovr", "--root", ".", str(tree), "--gcov-executable", args.gcov,
        *(part for path in args.filters for part in ("--filter", os.path.join(root, path))),
        *(part for path in args.excludes for part in ("--exclude", os.path.join(root, path))),
        *args.gcovr_options,
        "--xml", args.xml, "--html-details", os.path.join(args.html, "index.html"),
    ])
    if status:
        return status
    print(f"Coverage report: {os.path.join(args.html, 'index.html')}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
