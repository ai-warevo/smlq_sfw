"""The process harness: a sandboxed config and scenario, the test-mode app, the double and the assertions' readers."""

from __future__ import annotations

import json
import os
import pathlib
import shutil
import signal
import socket
import sqlite3
import subprocess
import tempfile
import time
import urllib.error
import urllib.request
from typing import Any

ROOT = pathlib.Path(__file__).resolve().parents[2]
MOCK_IMAGE = "wiremock/wiremock:3.13.2"
MOCK_NAME = "smlq-e2e-http-mock"


class HarnessError(Exception):
    """The process harness cannot run: no Docker, a busy port, a missing binary."""


def binary(preset: str, name: str) -> pathlib.Path:
    suffix = ".exe" if os.name == "nt" else ""
    path = ROOT / "build" / preset / "app" / "tests" / "e2e" / f"{name}{suffix}"
    if not path.exists():
        raise HarnessError(f"{path} is not built; run `make e2e` (or pass --preset)")
    return path


def installed(preset: str) -> pathlib.Path:
    suffix = ".exe" if os.name == "nt" else ""
    path = ROOT / "dist" / preset / "bin" / f"smlq_sfw{suffix}"
    if not path.exists():
        raise HarnessError(f"{path} is not installed; run `make build PRESET={preset}`")
    return path


def free_port(port: int) -> None:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as probe:
        if probe.connect_ex(("127.0.0.1", port)) == 0:
            raise HarnessError(f"127.0.0.1:{port} is already in use; stop it before `make e2e`")


def http_get(url: str, timeout: float = 2.0) -> str:
    with urllib.request.urlopen(url, timeout=timeout) as response:
        return response.read().decode("utf-8")


def wait_until(predicate, timeout: float, what: str):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        value = predicate()
        if value:
            return value
        time.sleep(0.02)
    raise AssertionError(f"timed out waiting for {what}")


def _merge(target: dict[str, Any], key: str, value: Any) -> None:
    parts = key.split(".")
    node = target
    for part in parts[:-1]:
        node = node.setdefault(part, {})
    node[parts[-1]] = value


class Sandbox:
    """One process case's scratch state: a standalone config, a scenario, the trace and the log."""

    def __init__(self, preset: str, keep: bool = False) -> None:
        self.preset = preset
        self.keep = keep
        self.dir = pathlib.Path(tempfile.mkdtemp(prefix="smlq-e2e-"))
        self.config_path = self.dir / "config.json"
        self.scenario_path = self.dir / "scenario.json"
        self.trace_path = self.dir / "trace.jsonl"
        self.log_path = self.dir / "bot.log"
        self.stdout_path = self.dir / "stdout.txt"
        self.stderr_path = self.dir / "stderr.txt"
        self.process: subprocess.Popen[bytes] | None = None
        self._stdout = None
        self._stderr = None

    def __enter__(self) -> "Sandbox":
        return self

    def __exit__(self, *_) -> None:
        self.stop()
        if not self.keep:
            shutil.rmtree(self.dir, ignore_errors=True)
        else:
            print(f"e2e: kept {self.dir}")

    def write_config(self, overrides: dict[str, Any]) -> None:
        """A standalone config: the local-wiremock template, its one-level `extends` resolved, then the overrides."""
        template = json.loads((ROOT / "app" / "config.local-wiremock.json").read_text(encoding="utf-8"))
        base = json.loads((ROOT / "app" / "config.base.json").read_text(encoding="utf-8"))
        template.pop("extends", None)
        for key, value in template.items():
            if isinstance(value, dict) and isinstance(base.get(key), dict):
                base[key].update(value)
            else:
                base[key] = value
        base["telegram"]["proxy"] = ""
        base["telegram"]["phone"] = ""
        base["telegram"]["tdlib_db_path"] = str(self.dir / "tdlib")
        base["telegram"]["tdlib_db_key"] = ""
        base["storage"]["path"] = str(self.dir / "state.sqlite3")
        base["logging"]["file"] = str(self.log_path)
        base.setdefault("llm", {})["use_mock"] = True
        base.setdefault("http_mock", {})["endpoint"] = "http://127.0.0.1:8080"
        for key, value in overrides.items():
            _merge(base, key, value)
        self.config_path.write_text(json.dumps(base, indent=2), encoding="utf-8")

    def write_scenario(self, scenario: dict[str, Any]) -> None:
        self.scenario_path.write_text(json.dumps(scenario), encoding="utf-8")

    def start(self, which: str = "app") -> subprocess.Popen[bytes]:
        target = binary(self.preset, "smlq_sfw_e2e_app") if which == "app" else installed(self.preset)
        environment = dict(os.environ)
        environment["SMLQ_E2E_SCENARIO"] = str(self.scenario_path)
        environment["SMLQ_E2E_TRACE"] = str(self.trace_path)
        self._stdout = self.stdout_path.open("wb")
        self._stderr = self.stderr_path.open("wb")
        self.process = subprocess.Popen([str(target), "--config", str(self.config_path)], cwd=ROOT,
                                        env=environment, stdout=self._stdout, stderr=self._stderr)
        return self.process

    def stop(self, sig: int = signal.SIGTERM) -> int:
        if self.process is None:
            return 0
        if self.process.poll() is None:
            self.process.send_signal(sig)
            try:
                self.process.wait(timeout=20)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait(timeout=10)
        code = self.process.returncode
        self.process = None
        for handle in (self._stdout, self._stderr):
            if handle is not None:
                handle.close()
        self._stdout = self._stderr = None
        return code

    def wait_running(self, timeout: float = 20.0) -> None:
        await_log = lambda: "app: running" in self.log_text()
        wait_until(await_log, timeout, "the start-up Info record")

    def wait_health(self, timeout: float = 20.0) -> str:
        def probe():
            try:
                return http_get("http://127.0.0.1:9090/health")
            except (urllib.error.URLError, ConnectionError):
                return None

        return wait_until(probe, timeout, "GET /health")

    def wait_metrics(self, timeout: float = 20.0) -> str:
        def probe():
            try:
                return http_get("http://127.0.0.1:9090/metrics")
            except (urllib.error.URLError, ConnectionError):
                return None

        return wait_until(probe, timeout, "GET /metrics")

    def log_text(self) -> str:
        try:
            return self.log_path.read_text(encoding="utf-8", errors="replace")
        except FileNotFoundError:
            return ""

    def trace(self) -> list[dict[str, Any]]:
        try:
            lines = self.trace_path.read_text(encoding="utf-8").splitlines()
        except FileNotFoundError:
            return []
        return [json.loads(line) for line in lines if line.strip()]

    def wait_for_trace(self, name: str, timeout: float = 20.0) -> dict[str, Any]:
        def found():
            for entry in reversed(self.trace()):
                if entry.get("name") == name:
                    return entry
            return None

        return wait_until(found, timeout, f"a {name} request in the trace")

    def replies(self) -> list[str]:
        return [entry.get("text", "") for entry in self.trace() if entry.get("name") == "sendMessage"]

    def db(self) -> sqlite3.Connection:
        return sqlite3.connect(f"file:{self.dir / 'state.sqlite3'}?mode=ro", uri=True)


class WireMock:
    """The pinned double, one container per run, removed in `stop()`."""

    def __init__(self) -> None:
        self.started = False

    def start(self) -> None:
        if self.started:
            return
        try:
            subprocess.run(["docker", "info"], capture_output=True, check=True)
        except (OSError, subprocess.CalledProcessError) as error:
            raise HarnessError("Docker is not available; the process cases need the WireMock double "
                               "(`--graph-only` runs the in-process suite)") from error
        free_port(8080)
        mappings = ROOT / "tools" / "wiremock" / "mappings"
        files = ROOT / "tools" / "wiremock" / "__files"
        subprocess.run(["docker", "rm", "-f", MOCK_NAME], capture_output=True, check=False)
        subprocess.run(["docker", "run", "-d", "--name", MOCK_NAME, "-p", "127.0.0.1:8080:8080",
                        "-v", f"{mappings}:/home/wiremock/mappings:ro",
                        "-v", f"{files}:/home/wiremock/__files:ro", MOCK_IMAGE, "--disable-gzip"],
                       capture_output=True, check=True)
        self.started = True

        def healthy() -> bool:
            try:
                http_get("http://127.0.0.1:8080/__admin/health", timeout=1.0)
                return True
            except (urllib.error.URLError, ConnectionError):
                return False

        wait_until(healthy, 30, "the WireMock double")

    def stop(self) -> None:
        if self.started:
            subprocess.run(["docker", "rm", "-f", MOCK_NAME], capture_output=True, check=False)
            self.started = False


MOCK = WireMock()
