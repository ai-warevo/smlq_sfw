"""`make tdlib-pin`: how far the pinned TDLib is behind upstream master — the report, never the bump.

TDLib is pinned by the commit and `sha256` in `conan/recipes/tdlib/conanfile.py`, and a bump is a source change
that only `channel_tg`'s tests can accept (docs/ARCHITECTURE.md, Build and Test — What is pinned, and what
floats). This script is the missing signal: the pinned version and its date, the version upstream master declares,
and the commits master has that the pin does not (GitHub's compare `ahead_by`). The scheduled workflow turns a
non-zero `--stale-exit` into one issue and closes it again when the pin catches up; nothing here edits the recipe.

Upstream is compared at `master`, not at a tag. TDLib's last tag is `v1.8.0` (2021) and its version has lived in
master's `project(TDLib VERSION …)` line ever since, so a tag's version would read as years old and never as
"behind" — the pin itself is already thousands of commits past the newest tag.

Exit codes: 0 when the pin is current — or behind without `--stale-exit`, the flag being the workflow's — 1 when
behind and `--stale-exit` was given, 2 when the answer cannot be read (the network, or a source that no longer
carries the literals read here). Never a silent 0: a failed report must not read as "current".
"""

import argparse
import json
import os
import pathlib
import re
import sys
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parents[1]
RECIPE = "conan/recipes/tdlib/conanfile.py"
API = "https://api.github.com/repos/tdlib/td"
SOURCE = "https://raw.githubusercontent.com/tdlib/td"


def fetch(url: str) -> str:
    """The body of one GitHub answer; a token in GITHUB_TOKEN keeps CI off the unauthenticated per-IP limit."""
    request = urllib.request.Request(
        url, headers={"Accept": "application/vnd.github+json", "User-Agent": "smlq_sfw-tdlib-pin"}
    )
    if token := os.environ.get("GITHUB_TOKEN"):
        request.add_header("Authorization", f"Bearer {token}")
    with urllib.request.urlopen(request, timeout=30) as response:
        return response.read().decode("utf-8")


def pinned(recipe: str) -> tuple[str, str]:
    """The `version` literal and the commit in the archive URL: two of the three fields a bump edits."""
    version = re.search(r'^\s*version = "([^"]+)"', recipe, re.MULTILINE)
    commit = re.search(r"/td/archive/([0-9a-f]{40})\.tar\.gz", recipe)
    if version is None or commit is None:
        raise ValueError(f"{RECIPE} carries no `version` literal and no 40-character archive commit")
    return version.group(1), commit.group(1)


def upstream_version(cmake: str) -> str:
    """The version master's CMakeLists declares — TDLib stopped tagging, so this is what "newest" means here."""
    found = re.search(r"^project\(TDLib VERSION ([\d.]+)", cmake, re.MULTILINE)
    if found is None:
        raise ValueError("upstream CMakeLists.txt carries no `project(TDLib VERSION …)` line")
    return found.group(1)


def report(root: pathlib.Path) -> dict[str, str | int]:
    """The pin against upstream master: what the report prints, and what the workflow reads back as JSON."""
    version, commit = pinned((root / RECIPE).read_text(encoding="utf-8"))
    at_pin = json.loads(fetch(f"{API}/commits/{commit}"))
    at_upstream = json.loads(fetch(f"{API}/commits/master"))
    newest = at_upstream["sha"]
    return {
        "pinned_version": version,
        "pinned_commit": commit,
        "pinned_date": at_pin["commit"]["committer"]["date"],
        "upstream_version": upstream_version(fetch(f"{SOURCE}/{newest}/CMakeLists.txt")),
        "upstream_commit": newest,
        "upstream_date": at_upstream["commit"]["committer"]["date"],
        "ahead_by": json.loads(fetch(f"{API}/compare/{commit}...{newest}"))["ahead_by"],
        "compare_url": f"https://github.com/tdlib/td/compare/{commit}...{newest}",
    }


def render(answer: dict[str, str | int]) -> str:
    """The report the workflow posts as the issue body, so the lines and their order are what a reader sees."""
    lines = [
        "TDLib pin report",
        f"  pinned:   {answer['pinned_version']} ({answer['pinned_commit'][:7]}, {answer['pinned_date'][:10]})",
        f"  upstream: {answer['upstream_version']} ({answer['upstream_commit'][:7]}, {answer['upstream_date'][:10]})",
        f"  behind:   {answer['ahead_by']} commits",
    ]
    if answer["ahead_by"]:
        lines.append(f"  compare:  {answer['compare_url']}")
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--stale-exit", action="store_true", help="exit 1 while the pin is behind upstream")
    parser.add_argument("--json", metavar="PATH", help="also write the report's fields as JSON, for the workflow")
    args = parser.parse_args()
    try:
        answer = report(ROOT)
        text = render(answer)
        if args.json:
            pathlib.Path(args.json).write_text(json.dumps(answer, indent=2) + "\n", encoding="utf-8")
    except (OSError, ValueError, KeyError) as error:
        # OSError covers the URL and the recipe; ValueError the parse and the JSON; KeyError an answer whose shape
        # changed. All three mean the same thing: no report, and exit 2 rather than a 0 that reads as current.
        print(f"ERROR: {error}", file=sys.stderr)
        return 2
    print(text)
    return 1 if args.stale_exit and answer["ahead_by"] else 0


if __name__ == "__main__":
    sys.exit(main())
