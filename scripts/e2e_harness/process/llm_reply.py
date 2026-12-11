"""The model-reply process cases: nine cases against the WireMock double and the test-mode app."""

from __future__ import annotations

import json

from e2e_harness import support
from e2e_harness.registry import case

SUCCESS = ("Привет! Я всегда на связи, готова помочь или просто поболтать. А у тебя как настроение?")


def start(sandbox: support.Sandbox, text: str, overrides: dict | None = None) -> None:
    support.free_port(9090)
    support.MOCK.start()
    support.MOCK.clear()
    config = {
        "metrics_bind": "127.0.0.1:9090",
        "brain.typos_enabled": False,
        "logging.level": "DEBUG",
        "telegram.husband_user_id": 1000,
    }
    config.update(overrides or {})
    sandbox.write_config(config)
    sandbox.write_scenario({"self": 900, "husband": 1000, "chats": [403], "contacts": [],
                            "messages": [{"chat": 403, "id": 2001, "sender": 1000, "text": text, "after_ms": 200}]})
    sandbox.start("app")
    sandbox.wait_running()


def admin_requests() -> list[dict]:
    document = json.loads(support.http_get(support.MOCK.endpoint + "/__admin/requests"))
    return document.get("requests", [])


def body(request: dict) -> dict:
    raw = request.get("request", {}).get("body")
    try:
        return json.loads(raw) if isinstance(raw, str) else (raw or {})
    except json.JSONDecodeError:
        return {}


def completions() -> list[dict]:
    return [request for request in admin_requests()
            if str(request.get("request", {}).get("url", "")).endswith("/v1/chat/completions")]


def reply_attempts() -> list[dict]:
    return [request for request in completions() if "response_format" not in body(request)]


def reply(sandbox: support.Sandbox, timeout: float = 60.0) -> str:
    return sandbox.wait_for_trace("sendMessage", timeout)["text"]


def wait_log(sandbox: support.Sandbox, needle: str, timeout: float = 10.0) -> str:
    support.wait_until(lambda: needle in sandbox.log_text(), timeout, f"the log line {needle!r}")
    return sandbox.log_text()


def metric(sandbox: support.Sandbox, name: str, labels: str = "") -> float:
    needle = name + labels
    for line in sandbox.wait_metrics().splitlines():
        if line.startswith(needle + " "):
            return float(line[len(needle) + 1:])
    return 0.0


def trace_status(sandbox: support.Sandbox, node: str) -> list[str]:
    with sandbox.db() as db:
        return [row[0] for row in db.execute("SELECT status FROM turn_traces WHERE node_name=?", (node,))]


def wait_trace(sandbox: support.Sandbox, node: str, timeout: float = 10.0) -> list[str]:
    def found():
        statuses = trace_status(sandbox, node)
        return statuses or None

    return support.wait_until(found, timeout, f"the {node} journal row")


@case("E2E-LLM-01")
def llm_01_markerless(sandbox: support.Sandbox) -> None:
    start(sandbox, "привет")
    assert reply(sandbox) == SUCCESS
    attempts = reply_attempts()
    assert len(attempts) == 1, attempts
    payload = body(attempts[0])
    assert payload["model"] == "gemma-3-12b-it-abliterated.q4_k_m.gguf"
    assert payload["temperature"] == 0.7 and payload["top_p"] == 0.9 and payload["max_tokens"] == 1024
    assert "response_format" not in payload
    assert metric(sandbox, "llm_requests_total", '{status="ok"}') == 1
    assert metric(sandbox, "tg_messages_sent_total", '{status="ok"}') == 1
    assert wait_trace(sandbox, "model_turn") == ["ok"]
    logs = wait_log(sandbox, "brain: llm reply")
    assert "llm: completion ok" in logs


@case("E2E-LLM-02")
def llm_02_unavailable(sandbox: support.Sandbox) -> None:
    start(sandbox, "привет LLM_TEST_UNAVAILABLE")
    text = reply(sandbox)
    assert text != SUCCESS
    assert len(reply_attempts()) == 3
    assert metric(sandbox, "llm_requests_total", '{status="unavailable"}') == 1
    assert metric(sandbox, "tg_messages_sent_total", '{status="ok"}') == 1
    assert wait_trace(sandbox, "model_turn") == ["fallback"]
    logs = wait_log(sandbox, "brain: llm failed")
    assert "transport failed" in logs
    assert logs.count("transient failure") >= 2


@case("E2E-LLM-03")
def llm_03_server_500(sandbox: support.Sandbox) -> None:
    start(sandbox, "привет LLM_TEST_500")
    first = reply(sandbox)
    assert first != SUCCESS
    assert len(reply_attempts()) == 3
    assert metric(sandbox, "llm_requests_total", '{status="unavailable"}') == 1
    assert wait_trace(sandbox, "model_turn") == ["fallback"]


@case("E2E-LLM-04")
def llm_04_rate_limited(sandbox: support.Sandbox) -> None:
    start(sandbox, "привет LLM_TEST_429")
    assert reply(sandbox) != SUCCESS
    assert len(reply_attempts()) == 3
    assert metric(sandbox, "llm_requests_total", '{status="rate_limited"}') == 1
    assert wait_trace(sandbox, "model_turn") == ["fallback"]
    logs = wait_log(sandbox, "brain: llm failed")
    assert "HTTP 429" in logs


@case("E2E-LLM-05")
def llm_05_timeout(sandbox: support.Sandbox) -> None:
    start(sandbox, "привет LLM_TEST_TIMEOUT")
    assert reply(sandbox, timeout=90.0) != SUCCESS
    assert len(reply_attempts()) == 1
    assert metric(sandbox, "llm_requests_total", '{status="timeout"}') == 1
    assert wait_trace(sandbox, "model_turn") == ["fallback"]
    assert "transient failure" not in sandbox.log_text()


@case("E2E-LLM-06")
def llm_06_malformed(sandbox: support.Sandbox) -> None:
    start(sandbox, "привет LLM_TEST_MALFORMED")
    assert reply(sandbox) != SUCCESS
    assert len(reply_attempts()) == 1
    assert metric(sandbox, "llm_requests_total", '{status="invalid_response"}') == 1
    assert wait_trace(sandbox, "model_turn") == ["fallback"]
    assert "llm: rejecting completion" in wait_log(sandbox, "llm: rejecting completion")


@case("E2E-LLM-07")
def llm_07_empty(sandbox: support.Sandbox) -> None:
    start(sandbox, "привет LLM_TEST_EMPTY")
    assert reply(sandbox) != SUCCESS
    assert len(reply_attempts()) == 1
    assert metric(sandbox, "llm_requests_total", '{status="invalid_response"}') == 1
    assert wait_trace(sandbox, "model_turn") == ["fallback"]
    logs = wait_log(sandbox, "brain: llm failed")
    assert "llm: rejecting completion" in logs


@case("E2E-LLM-08")
def llm_08_embedding_mismatch(sandbox: support.Sandbox) -> None:
    start(sandbox, "привет", {"llm.embedding_dimension": 512})
    assert reply(sandbox) == SUCCESS
    assert metric(sandbox, "embedding_requests_total", '{status="dimension_mismatch"}') >= 1
    with sandbox.db() as db:
        rows = db.execute("SELECT COUNT(*) FROM embeddings").fetchone()[0]
    assert rows == 0
    assert "app: embedding skipped" in sandbox.log_text()


@case("E2E-LLM-09")
def llm_09_schema_tails(sandbox: support.Sandbox) -> None:
    start(sandbox, "запомни: я люблю зелёный чай", {"metrics_bind": "127.0.0.1:9090"})
    assert reply(sandbox) == SUCCESS
    schema_posts = [request for request in completions() if "response_format" in body(request)]
    names = [body(request).get("response_format", {}).get("json_schema", {}).get("name") for request in schema_posts]
    assert names == ["facts", "mood"], names
    mood = next(request for request in schema_posts if "mood" in str(body(request).get("response_format")))
    assert body(mood).get("max_tokens") == 64
    assert metric(sandbox, "facts_written_total") == 1
    assert metric(sandbox, "mood_proposals_total", '{outcome="applied"}') == 1
    assert metric(sandbox, "llm_requests_total", '{status="ok"}') == 1
    with sandbox.db() as db:
        fact = db.execute("SELECT key, value, confidence FROM facts LIMIT 1").fetchone()
    assert fact is not None and 0.0 <= fact[2] <= 1.0
    assert wait_trace(sandbox, "facts_extract") == ["ok"]
    assert wait_trace(sandbox, "mood_proposal") == ["ok"]
    logs = wait_log(sandbox, "brain: mood proposal applied")
    assert "brain: fact stored" in logs
