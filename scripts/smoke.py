"""`make smoke`: the installed binary starts and answers --version and --help with no config.json and no credentials.

The binary's own exit status is checked before its output: a binary that prints the right line and then crashes, or
that the loader cannot start, fails here with its message instead of behind the status of a grep.
"""

import argparse
import subprocess
import sys


def run(cmd: list[str]) -> subprocess.CompletedProcess[str]:
    """Run the binary by argument list, keeping its stdout: its status is checked before its output."""
    return subprocess.run(cmd, stdout=subprocess.PIPE, encoding="utf-8", errors="replace")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary", help="the installed executable (SMLQ_BIN)")
    parser.add_argument("version", help="./VERSION: the first line of --version must be 'smlq_sfw <version>'")
    args = parser.parse_args()

    checks = (("--version", f"smlq_sfw {args.version}", True), ("--help", "--config", False))
    for flag, expected, whole_line in checks:
        try:
            process = run([args.binary, flag])
        except OSError as error:
            print(f"ERROR: {args.binary} {flag}: {error}", file=sys.stderr)
            return 1
        found = expected in process.stdout.splitlines() if whole_line else expected in process.stdout
        if process.returncode == 0 and found:
            continue
        # The binary's output is part of the diagnostic, so it goes to stderr too: buffered stdout would be
        # flushed only at exit, after the line below, and the merged CI log would show them in the wrong order.
        sys.stderr.write(process.stdout)
        if process.returncode < 0:
            state = f"killed by signal {-process.returncode}"
        elif process.returncode:
            state = f"exited with status {process.returncode}"
        else:
            state = f"does not print {expected!r}"
        print(f"ERROR: `{args.binary} {flag}` {state}", file=sys.stderr)
        return 1
    print(f"SMOKE PASSED ({args.binary})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
