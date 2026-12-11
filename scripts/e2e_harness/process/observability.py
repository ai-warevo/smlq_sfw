"""Process cases for observability: /health and /metrics over the running test-mode app."""

from __future__ import annotations

from e2e_harness import support
from e2e_harness.registry import case


@case("E2E-OBS-01")
def obs_01_health_is_200_and_zeroed(sandbox: support.Sandbox) -> None:
    support.free_port(9090)
    sandbox.write_config({"metrics_bind": "127.0.0.1:9090", "telemetry_enabled": True})
    sandbox.write_scenario({"authorize": False})
    sandbox.start("app")
    health = sandbox.wait_health()
    values = {}
    for line in health.splitlines():
        if not line or line.startswith("#"):
            continue
        name, _, value = line.partition(" ")
        values[name] = value.strip()
    assert values.get("tg_health_authorized") == "0", health
    assert values.get("tg_health_connected") == "0", health
    assert values.get("tg_health_last_received_timestamp_seconds") == "0", health
    assert values.get("tg_health_last_sent_timestamp_seconds") == "0", health
    assert values.get("llm_health_last_ok_timestamp_seconds") == "0", health
    assert float(values["tg_health_uptime_seconds"]) >= 0.0, health
