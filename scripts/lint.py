"""`make lint`: clang-format on every C/C++ file, then clang-tidy through the lint tree.

The steps run fail-fast, in the order the recipe always ran them. The clang-22 tools must be present; the caller
passes --skip-if-missing only for the explicit LINT_SKIP=1 opt-out, because a skip that reads as success is how an
unlinted change reaches CI. The two file lists arrive as NUL-separated files written by `find -print0`, never as
argv: a name in a contributor's branch may hold a space, a `;` or a newline, and a list on the command line would
come back as shell words. Every source under app/ and lib/ outside tests/fuzz must be in the lint tree's
compile_commands.json, or clang-tidy cannot see it; a fuzz target is compiled only under SMLQ_FUZZ, so `make fuzz`
builds it in its own sanitizer tree and the recipe leaves it out of the sources list (clang-format still checks it).
The other OS's platform twins are in no CMake target on this host, so the ones that include only standard headers are
syntax-checked here; the other OS's CI job compiles the rest. Last, every object the database names must exist: an
EXCLUDE_FROM_ALL target missing from --targets would otherwise be linted by nobody.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys

# A twin including its own OS's headers (windows.h, termios.h, ...) cannot be checked here and is skipped; the
# Windows CI job compiles those. So is a twin that calls the MSVC CRT's secure API (getenv_s, _putenv_s,
# _wsopen_s, localtime_s, _mktime64, ...): those names exist only in the UCRT, so a check against glibc headers
# would fail on the declaration, not on the code. What remains is checked: that catches the incomplete-type pimpl
# destructor and plain typos in the twins CI never builds (two shipped that way).
OS_HEADER_PATTERN = re.compile(
    r"<(windows|winsock2|ws2tcpip|conio|termios|unistd|signal|sys/)[^>]*>" r"|<io\.h>|<share\.h>"
)
MSVC_CRT_PATTERN = re.compile(
    r"\b(getenv_s|_putenv_s|_wputenv_s|_wsopen_s|_sopen_s|_wopen_s|localtime_s|gmtime_s|_mktime64)\b"
)


def run(cmd: list[str]) -> int:
    """Run a tool by argument list (never through a shell) and return its status; 127 when it is not on PATH."""
    try:
        return subprocess.run(cmd).returncode
    except FileNotFoundError:
        print(f"ERROR: {cmd[0]} not found on PATH", file=sys.stderr)
        return 127


def fail(message: str) -> int:
    print(f"ERROR: {message}", file=sys.stderr)
    return 1


def read_nul_list(path: str) -> list[str]:
    """Read a `find -print0` list: only NUL separates names, so `a b.cpp` and `c;d.cpp` stay one element each."""
    with open(path, "rb") as handle:
        return [os.fsdecode(name) for name in handle.read().split(b"\0") if name]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--make", default="make", help="the make executable, for `make configure` of the lint tree")
    parser.add_argument("--preset", required=True, help="the lint preset (LINT_PRESET)")
    parser.add_argument("--targets", nargs="+", required=True, help="targets built so clang-tidy sees them")
    parser.add_argument("--clang-format", required=True, help="clang-format executable (CLANG_FORMAT)")
    parser.add_argument("--clang-tidy", required=True, help="clang-tidy executable (CLANG_TIDY)")
    parser.add_argument("--clangxx", required=True, help="compiler for the twin syntax check (CLANGXX)")
    parser.add_argument(
        "--skip-if-missing", action="store_true", help="LINT_SKIP=1: report SKIP and succeed when a tool is missing"
    )
    parser.add_argument(
        "--format-files-from", required=True, help="NUL-separated list of every C/C++ file (`find -print0`)"
    )
    parser.add_argument(
        "--sources-from", required=True, help="NUL-separated list that must be in compile_commands.json"
    )
    parser.add_argument("--twins", nargs="*", default=[], help="other OS's platform sources (OTHER_OS_TWIN_SOURCES)")
    args = parser.parse_args()

    missing = [tool for tool in (args.clang_format, args.clang_tidy) if shutil.which(tool) is None]
    if missing:
        if args.skip_if_missing:
            print(f"SKIP: lint tools not found: {' '.join(missing)} (LINT_SKIP=1)")
            return 0
        return fail(
            f"lint tools not found: {' '.join(missing)} -- install them, or pass LINT_SKIP=1 to skip lint explicitly."
        )

    format_files = read_nul_list(args.format_files_from)
    sources = read_nul_list(args.sources_from)
    if format_files and (status := run([args.clang_format, "--dry-run", "--Werror", *format_files])):
        return status
    if status := run([args.make, "configure", f"PRESET={args.preset}"]):
        return status

    with open(os.path.join("build", args.preset, "compile_commands.json"), encoding="utf-8") as handle:
        entries = json.load(handle)
    compiled = {os.path.normcase(os.path.abspath(entry["file"])) for entry in entries if "file" in entry}
    for source in sources:
        if os.path.normcase(os.path.abspath(source)) not in compiled:
            return fail(f"{source} is in no CMake target, clang-tidy cannot see it")

    for twin in args.twins:
        with open(twin, encoding="utf-8", errors="replace") as handle:
            text = handle.read()
        if OS_HEADER_PATTERN.search(text) or MSVC_CRT_PATTERN.search(text):
            continue
        status = run([
            args.clangxx, "-std=c++23", "-stdlib=libc++", "-fsyntax-only", "-I", "lib/shared/platform/include", twin,
        ])
        if status:
            print(f"ERROR: {twin} (the other OS's half, in no target here) does not compile", file=sys.stderr)
            return status

    status = run(
        ["cmake", "--build", "--preset", args.preset, "--parallel", "--target", *args.targets, "--", "-k", "0"]
    )
    if status:
        return status
    for entry in entries:
        output = entry.get("output")
        if output and not os.path.isfile(output):
            return fail(f"{output} was not built, add its target to LINT_TARGETS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
