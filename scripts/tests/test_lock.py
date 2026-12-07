"""Regression checks for scripts/lock.py: the two Conan command shapes and the drift verdict.

Conan itself is replaced by a fake `run` that records the command, answers a scripted exit status and, for
`lock create`, writes the lock the real tool would. Every case drives `main()` or `regenerate()` and asserts on the
commands issued, the exit code, the diagnostics and the files written — what the script did, never a copy of it.
"""

import contextlib
import fnmatch
import importlib.util
import io
import json
import tempfile
import unittest
from argparse import Namespace
from pathlib import Path
from unittest.mock import patch

SCRIPT = Path(__file__).parents[1] / "lock.py"
SPEC = importlib.util.spec_from_file_location("lock", SCRIPT)
lock = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(lock)

STRIP = ["aw_tpl/*", "aw_tobus/*", "tdlib/*"]
COMMITTED = ["fmt/12.1.0", "openssl/3.3.2", "prometheus-cpp/1.3.0", "zlib/1.3.1"]


def make_args(mode: str, tmp: Path, **overrides) -> Namespace:
    """The namespace the Makefile's LOCK_ARGS produce, rooted in a temporary directory."""
    values = dict(
        mode=mode,
        file=str(tmp / "conanfile.py"),
        profile="conan/profiles/clang-22-libcxx",
        build_type="Debug",
        out=str(tmp / "out" / "conan.lock.fresh"),
        committed=str(tmp / "conan.lock"),
        strip=STRIP,
        preset="clang-22-libcxx-debug",
    )
    values.update(overrides)
    return Namespace(**values)


def write_lock(path: Path, requires: list[str]) -> None:
    path.write_text(json.dumps({"version": "0.5", "requires": requires, "build_requires": []}), encoding="utf-8")


class FakeConan:
    """Answers `conan` like the real tool: `lock create` writes the fresh closure, every other command succeeds."""

    def __init__(self, fresh: list[str], create_status: int = 0) -> None:
        self.fresh = fresh
        self.create_status = create_status
        self.commands: list[list[str]] = []

    def __call__(self, cmd: list[str]) -> int:
        self.commands.append(cmd)
        if cmd[:3] == ["conan", "lock", "create"]:
            if self.create_status == 0:
                out = next(arg for arg in cmd if arg.startswith("--lockfile-out=")).split("=", 1)[1]
                write_lock(Path(out), self.fresh)
            return self.create_status
        if cmd[:3] == ["conan", "lock", "remove"]:
            self.remove(Path(next(arg for arg in cmd if arg.startswith("--lockfile=")).split("=", 1)[1]),
                        next(arg[len("--requires="):] for arg in cmd if arg.startswith("--requires=")))
        return 0

    @staticmethod
    def remove(path: Path, pattern: str) -> None:
        """What `conan lock remove --requires=<pattern>` does to the file: drop every matching reference."""
        lock = json.loads(path.read_text(encoding="utf-8"))
        lock["requires"] = [r for r in lock["requires"] if not fnmatch.fnmatch(r, pattern)]
        path.write_text(json.dumps(lock), encoding="utf-8")


class LockTests(unittest.TestCase):
    def run_main(self, args: Namespace, conan: FakeConan) -> tuple[int, str]:
        """Run `main()` with argv pointing at args and the fake Conan; return its exit status and output."""
        out, err = io.StringIO(), io.StringIO()
        argv = [
            args.mode, f"--file={args.file}", f"--profile={args.profile}", f"--build-type={args.build_type}",
            f"--out={args.out}", f"--committed={args.committed}", f"--preset={args.preset}",
            *(f"--strip={pattern}" for pattern in args.strip),
        ]
        with (
            patch.object(lock.sys, "argv", ["lock.py", *argv]),
            patch.object(lock, "run", conan),
            patch.object(lock.os, "name", "posix"),
            contextlib.redirect_stdout(out),
            contextlib.redirect_stderr(err),
        ):
            status = lock.main()
        return status, out.getvalue() + err.getvalue()

    def test_check_resolves_against_the_committed_lock_and_never_updates(self) -> None:
        # The reason this task exists: with --update, CI's ConanCenter had openssl/3.6.5 and zlib/1.4 while the
        # committed lock says 3.3.2 and 1.3.1. Pinned to the lock, the fresh closure keeps them and the check passes.
        with tempfile.TemporaryDirectory() as tmp:
            args = make_args("check", Path(tmp))
            write_lock(Path(args.committed), COMMITTED)
            conan = FakeConan(fresh=[*COMMITTED, "aw_tpl/4.2.12", "tdlib/1.8.71"])
            status, output = self.run_main(args, conan)
        create = next(c for c in conan.commands if c[:3] == ["conan", "lock", "create"])
        self.assertIn(f"--lockfile={args.committed}", create)
        self.assertIn("--lockfile-partial", create)
        self.assertIn("--lockfile-clean", create)
        self.assertNotIn("--update", create)
        self.assertEqual((status, output), (0, "LOCK OK (clang-22-libcxx-debug)\n"))

    def test_create_is_the_explicit_update_and_writes_the_committed_lock(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            args = make_args("create", Path(tmp))
            write_lock(Path(args.committed), ["stale/0.1"])
            conan = FakeConan(fresh=[*COMMITTED, "aw_tpl/4.2.12", "aw_tobus/0.5.11", "tdlib/1.8.71"])
            status, output = self.run_main(args, conan)
            self.assertEqual(status, 0)
            self.assertTrue(Path(args.committed).read_text(encoding="utf-8").startswith("{"))
            committed = lock.names(args.committed)
        create = next(c for c in conan.commands if c[:3] == ["conan", "lock", "create"])
        self.assertIn("--lockfile=", create)
        self.assertIn("--update", create)
        self.assertNotIn("--lockfile-partial", create)
        self.assertIn("wrote ", output)
        # First-party recipes are stripped before the file is committed.
        self.assertEqual(committed, COMMITTED)

    def test_create_leaves_the_committed_lock_untouched_when_conan_fails(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            args = make_args("create", Path(tmp))
            write_lock(Path(args.committed), ["stale/0.1"])
            before = Path(args.committed).read_text(encoding="utf-8")
            conan = FakeConan(fresh=[], create_status=1)
            status, output = self.run_main(args, conan)
            self.assertEqual(Path(args.committed).read_text(encoding="utf-8"), before)
        self.assertEqual(status, 1)
        self.assertNotIn("wrote", output)

    def test_first_party_recipes_are_stripped_in_both_modes(self) -> None:
        for mode in ("create", "check"):
            with self.subTest(mode=mode), tempfile.TemporaryDirectory() as tmp:
                args = make_args(mode, Path(tmp))
                write_lock(Path(args.committed), COMMITTED)
                conan = FakeConan(fresh=[*COMMITTED, "aw_tpl/4.2.12", "aw_tobus/0.5.11", "tdlib/1.8.71"])
                self.assertEqual(self.run_main(args, conan)[0], 0)
                removals = [c for c in conan.commands if c[:3] == ["conan", "lock", "remove"]]
                self.assertEqual([c[-1] for c in removals], [f"--requires={pattern}" for pattern in STRIP])
                self.assertTrue(all(f"--lockfile={args.out}" in c for c in removals))

    def test_check_fails_on_a_unique_added_recipe(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            args = make_args("check", Path(tmp))
            write_lock(Path(args.committed), COMMITTED)
            conan = FakeConan(fresh=[*COMMITTED, "sqlite3/3.49.1"])
            status, output = self.run_main(args, conan)
            self.assertEqual(status, 1)
            self.assertIn("> sqlite3/3.49.1", output)
            self.assertIn("run 'make local-lock PRESET=clang-22-libcxx-debug'", output)

    def test_check_fails_when_a_recipe_is_removed_or_its_version_changes(self) -> None:
        for label, fresh, expected in (
            ("removed", ["fmt/12.1.0", "openssl/3.3.2", "zlib/1.3.1"], "< prometheus-cpp/1.3.0"),
            ("changed", ["fmt/12.1.0", "prometheus-cpp/1.3.0", "openssl/3.3.2", "zlib/1.4"], ("> zlib/1.4", "< zlib/1.3.1")),
        ):
            with self.subTest(label), tempfile.TemporaryDirectory() as tmp:
                args = make_args("check", Path(tmp))
                write_lock(Path(args.committed), COMMITTED)
                status, output = self.run_main(args, FakeConan(fresh))
                self.assertEqual(status, 1)
                for line in expected:
                    self.assertIn(line, output)

    def test_check_reports_a_graph_conan_cannot_resolve(self) -> None:
        # Conan refuses fmt/12.2.0 against spdlog's locked fmt/12.1.0 (exit 1): the verdict must say how to fix it.
        with tempfile.TemporaryDirectory() as tmp:
            args = make_args("check", Path(tmp))
            write_lock(Path(args.committed), COMMITTED)
            status, output = self.run_main(args, FakeConan(fresh=[], create_status=1))
        self.assertEqual(status, 1)
        self.assertIn("does not resolve", output)
        self.assertIn("'make deps PRESET=clang-22-libcxx-debug'", output)
        self.assertIn("'make local-lock PRESET=clang-22-libcxx-debug'", output)
        self.assertNotIn("LOCK OK", output)

    def test_names_ignores_recipe_revisions_and_timestamps(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "lock.json"
            path.write_text(json.dumps({
                "requires": ["zlib/1.3.1#cac0f6daea041b0ccf42934163defb20%1765284699.337", "fmt/12.1.0#abc"],
                "build_requires": ["cmake/4.5.1#60efa24751433668330c83a45b149047%1795694694.031"],
            }), encoding="utf-8")
            self.assertEqual(lock.names(str(path)), ["cmake/4.5.1", "fmt/12.1.0", "zlib/1.3.1"])


if __name__ == "__main__":
    unittest.main()
