"""Conan dependency setup for `make deps`: package the first-party recipes, then install the locked closure.

create: `conan create` each recipe directory for the preset's profile — the sibling libraries (make create-deps)
and conan/recipes/ (make ext-deps), built from source when the cache has no matching package.
install: `conan install` the conanfile with the committed partial lock into build/<preset>, which generates the CMake
toolchain and presets there. A failure names the usual cause: a remote without a matching binary.
"""

import argparse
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
    commands = parser.add_subparsers(dest="command", required=True)
    create = commands.add_parser("create", help="conan create each recipe directory")
    create.add_argument("recipes", nargs="+")
    install = commands.add_parser("install", help="conan install the locked closure into --output")
    install.add_argument("--file", required=True, help="the conanfile (CONAN_FILE)")
    install.add_argument("--lockfile", required=True, help="the committed partial lock (CONAN_LOCK)")
    install.add_argument("--build", required=True, help="--build policy (CONAN_DEPS_BUILD)")
    install.add_argument("--output", required=True, help="where the toolchain is generated: build/<preset>")
    install.add_argument("--preset", required=True, help="names the preset in the failure message")
    for command in (create, install):
        command.add_argument("--profile", required=True, help="Conan profile path (CONAN_PROFILE_PATH)")
        command.add_argument("--build-type", required=True)
    args = parser.parse_args()

    if args.command == "create":
        for recipe in args.recipes:
            status = run([
                "conan", "create", recipe, f"-pr:a={args.profile}", "-s", f"build_type={args.build_type}",
                "--build=missing",
            ])
            if status:
                return status
        return 0

    Path(args.output).mkdir(parents=True, exist_ok=True)
    status = run([
        "conan", "install", args.file, f"--lockfile={args.lockfile}", "--lockfile-partial",
        f"-pr:a={args.profile}", "-s", f"build_type={args.build_type}",
        f"--output-folder={args.output}", f"--build={args.build}",
    ])
    if status:
        print(
            f"\nPackage installation failed for PRESET={args.preset}. If the remote has no matching binary, use "
            "--build=missing or build the dependency recipe explicitly.",
            file=sys.stderr,
        )
    return status


if __name__ == "__main__":
    sys.exit(main())
