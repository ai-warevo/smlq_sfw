"""Run and validate the repository's Compose scenarios.

The user-facing scenarios are base, local, local-wiremock and prod. The small LLM files are technical
fragments because Compose cannot choose one dynamic ``depends_on`` key from a variable. Nothing is passed
through a shell.
"""

import argparse
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
COMPOSE_DIR = "docker"
SCENARIOS = ("base", "local", "local-wiremock", "prod")
LLM_PROFILES = ("cpu", "gpu", "integration")
LLM_SERVER = {"cpu": "llama-server-cpu", "gpu": "llama-server-gpu", "integration": "http-mock"}
SCENARIO_FILES = {
    "base": (),
    "local": ("compose.local.yml",),
    "local-wiremock": ("compose.local.yml", "compose.local-wiremock.yml"),
    "prod": ("compose.prod.yml",),
}
CHECK_COMBINATIONS = (
    ("base", ""), ("base", "cpu"), ("base", "gpu"),
    ("local", ""), ("local", "cpu"), ("local", "gpu"),
    ("local-wiremock", "integration"),
    ("prod", ""), ("prod", "cpu"), ("prod", "gpu"),
)
OBS_PROFILE = "observability"
BOT = "smlq_sfw"


def choice(value: str, allowed: tuple[str, ...], name: str) -> str:
    """Return ``value`` or the empty string, otherwise fail before Docker is called."""
    if value and value not in allowed:
        print(f"ERROR: {name}={value!r} is not one of {', '.join(allowed)}", file=sys.stderr)
        sys.exit(2)
    return value


def effective_scenario(scenario: str, llm: str) -> tuple[str, str]:
    """Select the mock scenario automatically when integration is requested locally."""
    if llm == "integration" and scenario in ("base", "prod"):
        print(f"ERROR: COMPOSE_LLM=integration requires --scenario=local or local-wiremock", file=sys.stderr)
        sys.exit(2)
    if scenario == "local" and llm == "integration":
        return "local-wiremock", llm
    if scenario == "local-wiremock" and not llm:
        return scenario, "integration"
    return scenario, llm


def compose_argv(scenario: str, llm: str, profiles_all: bool, rest: list[str], obs: bool = False) -> list[str]:
    """Build one complete ``docker compose`` argument vector."""
    scenario, llm = effective_scenario(scenario, llm)
    argv = ["docker", "compose", f"--project-directory={ROOT}", "-f", f"{COMPOSE_DIR}/compose.yml"]
    for filename in SCENARIO_FILES[scenario]:
        argv += ["-f", f"{COMPOSE_DIR}/{filename}"]
    if llm:
        argv += ["-f", f"{COMPOSE_DIR}/profiles/llm-{llm}.yml"]
    profiles = ["*"] if profiles_all else [p for p in (llm, OBS_PROFILE if obs else "") if p] or [""]
    for profile in profiles:
        argv += ["--profile", profile]
    return argv + rest


def render(scenario: str, llm: str) -> tuple[int, dict]:
    """Render one scenario without starting services."""
    argv = compose_argv(scenario, llm, profiles_all=True, rest=["config", "--format", "json"])
    try:
        proc = subprocess.run(argv, stdout=subprocess.PIPE, stderr=subprocess.PIPE, encoding="utf-8", errors="replace")
    except OSError as error:
        print(f"ERROR: docker: {error}", file=sys.stderr)
        sys.exit(127)
    if proc.returncode:
        sys.stderr.write(proc.stderr)
        return proc.returncode, {}
    return 0, json.loads(proc.stdout)


def pinned(image: str) -> bool:
    """Accept a digest or an explicit tag other than ``latest``."""
    name, _, _ = image.partition("@")
    tag = name.rsplit("/", 1)[-1]
    return ("@" in image or ":" in tag) and not tag.endswith(":latest")


def check() -> int:
    failures: list[str] = []
    base_services: set[str] | None = None
    for scenario, llm in CHECK_COMBINATIONS:
            status, model = render(scenario, llm)
            label = f"scenario={scenario} llm={llm or 'none'}"
            if status:
                failures.append(f"{label}: `config` exited with status {status}")
                continue
            services = model.get("services", {})
            names = set(services)
            if base_services is None:
                base_services = names
            expected_names = base_services | ({"http-mock"} if llm == "integration" or scenario == "local-wiremock" else set())
            if names != expected_names:
                failures.append(f"{label}: services {sorted(names ^ expected_names)} differ from the scenario graph")
            for name, service in sorted(services.items()):
                image = service.get("image", "")
                if not image or not pinned(image):
                    failures.append(f"{label}: {name} image {image!r} is not pinned by digest or a tag other than latest")
            depends = {name: spec.get("condition") for name, spec in services.get(BOT, {}).get("depends_on", {}).items()}
            expected_llm = "integration" if scenario == "local-wiremock" and not llm else llm
            expected = {} if not expected_llm else {LLM_SERVER[expected_llm]: "service_healthy"}
            if depends != expected:
                failures.append(f"{label}: {BOT} depends_on {json.dumps(depends, sort_keys=True)}, expected {json.dumps(expected, sort_keys=True)}")
    if failures:
        for line in failures:
            print(f"ERROR: {line}", file=sys.stderr)
        return 1
    print(f"COMPOSE OK ({len(CHECK_COMBINATIONS)} combinations)")
    return 0


def run(args: argparse.Namespace, rest: list[str]) -> int:
    argv = compose_argv(args.scenario, args.llm, args.profiles_all, rest, obs=args.obs)
    try:
        return subprocess.run(argv, cwd=ROOT).returncode
    except FileNotFoundError:
        print("ERROR: docker not found on PATH (the compose plugin is needed)", file=sys.stderr)
        return 127


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    runner = commands.add_parser("run", help="docker compose with the selected scenario")
    runner.add_argument("--scenario", default="base", choices=SCENARIOS)
    runner.add_argument("--llm", default="", help="cpu, gpu or integration")
    runner.add_argument("--profiles-all", action="store_true")
    runner.add_argument("--obs", action="store_true")
    runner.add_argument("rest", nargs=argparse.REMAINDER)
    commands.add_parser("check", help="render every scenario and assert the Compose rules")
    args = parser.parse_args()
    if args.command == "check":
        return check()
    args.llm = choice(args.llm, LLM_PROFILES, "COMPOSE_LLM")
    return run(args, args.rest)


if __name__ == "__main__":
    sys.exit(main())
