"""Run and validate the repository's Compose scenarios: the local-docker-*, local-wiremock-*, prod-* and
ci-docker-check targets of the Makefile.

`run` assembles the one command line every target shares. --project-directory is the repository root, so the
relative paths inside the files (./config.json, ./data, ./tools/wiremock, build.context: .) keep meaning the
root although the files live under docker/ — Compose would otherwise resolve them against the first -f file's
directory. A scenario is a base file plus its overlays, each a later -f: compose.yml alone is `base`;
`local` adds the development container, `local-wiremock` the WireMock double on top of it, `prod` the
production override. Beside the scenario, --llm adds docker/profiles/llm-<llm>.yml — the bot's depends_on,
which lives in its own file because a depends_on in the base file would start the server even under no
profile, and in one file per server because Compose cannot choose one depends_on key from a variable — and
--obs the observability profile (Prometheus + Grafana, which no bot code calls, so it is a profile for the
same reason). Nothing is passed through a shell.

`check` renders every combination with `config --format json` and asserts on the rendered model the rules
AGENTS.md states in prose: no scenario adds or removes a service except the one the double is, every image is
pinned by digest or by a tag other than `latest`, and the bot depends on exactly the servers its -f files name.
A rule the checker cannot see break is a rule that is only remembered.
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
# The embedding server each model profile also starts. The double answers embeddings itself, so integration has none.
EMBED_SERVER = {"cpu": "llama-embed-cpu", "gpu": "llama-embed-gpu"}
MOCK = "http-mock"
SCENARIO_FILES = {
    "base": (),
    "local": ("compose.local.yml",),
    "local-wiremock": ("compose.local.yml", "compose.local-wiremock.yml"),
    "prod": ("compose.prod.yml",),
}
# Every combination a target can reach: the double exists only in the local-wiremock files, so base and prod
# get cpu and gpu only, and local + integration is local-wiremock (effective_scenario promotes it).
CHECK_COMBINATIONS = (
    ("base", ""), ("base", "cpu"), ("base", "gpu"),
    ("local", ""), ("local", "cpu"), ("local", "gpu"),
    ("local-wiremock", "integration"),
    ("prod", ""), ("prod", "cpu"), ("prod", "gpu"),
)
OBS_PROFILE = "observability"
BOT = "smlq_sfw"


def choice(value: str, allowed: tuple[str, ...], name: str) -> str:
    """Return ``value`` or the empty string, else exit 2 naming the allowed set — before docker is ever called."""
    if value and value not in allowed:
        print(f"ERROR: {name}={value!r} is not one of {', '.join(allowed)} (or empty)", file=sys.stderr)
        sys.exit(2)
    return value


def effective_scenario(scenario: str, llm: str) -> tuple[str, str]:
    """Bind the double to its scenario: integration is local only, local-wiremock is integration."""
    if llm == "integration" and scenario in ("base", "prod"):
        print("ERROR: COMPOSE_LLM=integration is the local test double: --scenario=local or local-wiremock only",
              file=sys.stderr)
        sys.exit(2)
    if scenario == "local" and llm == "integration":
        return "local-wiremock", llm
    if scenario == "local-wiremock" and not llm:
        return scenario, "integration"
    return scenario, llm


def compose_argv(scenario: str, llm: str, profiles_all: bool, rest: list[str], obs: bool = False) -> list[str]:
    """The full `docker compose` argument vector for one invocation."""
    scenario, llm = effective_scenario(scenario, llm)
    argv = ["docker", "compose", f"--project-directory={ROOT}", "-f", f"{COMPOSE_DIR}/compose.yml"]
    for filename in SCENARIO_FILES[scenario]:
        argv += ["-f", f"{COMPOSE_DIR}/{filename}"]
    if llm:
        argv += ["-f", f"{COMPOSE_DIR}/profiles/llm-{llm}.yml"]
    # --profile '*' selects every service; otherwise each named group gets its own flag (the flag takes one value,
    # and a profile named twice would start nothing new while the other group's flag is missing), and the bare
    # graph still passes an empty one so the vector's shape never depends on the variables (the tests assert on it).
    profiles = ["*"] if profiles_all else [p for p in (llm, OBS_PROFILE if obs else "") if p] or [""]
    for profile in profiles:
        argv += ["--profile", profile]
    return argv + rest


def render(scenario: str, llm: str) -> tuple[int, dict]:
    """`config --format json` of one combination: its exit status and the model ({} when docker failed).

    Every profile is on: a render lists only the services its profiles select, so comparing a bare render
    (profiled services absent) with an overlay one (its server present) would report the profile as a
    difference. With all profiles on, the only thing that varies between the renders is the -f files."""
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
    for combination in CHECK_COMBINATIONS:
        scenario, llm = effective_scenario(*combination)
        status, model = render(scenario, llm)
        label = f"scenario={scenario} llm={llm or 'none'}"
        if status:
            failures.append(f"{label}: `config` exited with status {status}")
            continue
        services = model.get("services", {})
        names = set(services)
        if base_services is None:
            base_services = names
            if MOCK in base_services:
                failures.append(f"{label}: {MOCK} is defined in the base graph; compose.local-wiremock.yml alone defines it")
        # The double is the one service a scenario may add, and only the integration fragment's render has it.
        expected_names = base_services | ({MOCK} if llm == "integration" else set())
        if names != expected_names:
            failures.append(f"{label}: services {sorted(names ^ expected_names)} differ from compose.yml")
        for name, service in sorted(services.items()):
            image = service.get("image", "")
            if not image or not pinned(image):
                failures.append(f"{label}: {name} image {image!r} is not pinned by digest or a tag other than latest")
        # Compose fills in `required: true` for every dependency; compare the condition, which is what the files state.
        depends = {name: spec.get("condition") for name, spec in services.get(BOT, {}).get("depends_on", {}).items()}
        expected = {} if not llm else {LLM_SERVER[llm]: "service_healthy"}
        if llm in EMBED_SERVER:
            expected[EMBED_SERVER[llm]] = "service_healthy"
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
    runner = commands.add_parser("run", help="docker compose with the right -f files; the arguments after -- are its")
    runner.add_argument("--scenario", default="base", choices=SCENARIOS, help="the overlay set: base, local, local-wiremock or prod")
    runner.add_argument("--llm", default="", help="COMPOSE_LLM=<cpu|gpu|integration>: the server whose profile and depends_on fragment are applied")
    runner.add_argument("--profiles-all", action="store_true", help="--profile '*' instead of the LLM profile: a command that must reach every service")
    runner.add_argument("--obs", action="store_true", help="COMPOSE_OBS=1: add the observability profile (Prometheus + Grafana)")
    # REMAINDER, never parsed: `up -d`, `logs -f`, `exec … bash` carry docker compose's own flags, and argparse
    # would reject them as its own — or read a `-d` meant for compose. Every option goes before the subcommand.
    runner.add_argument("rest", nargs=argparse.REMAINDER, help="the compose subcommand and its arguments")
    commands.add_parser("check", help="render every combination and assert the rules; make ci-docker-check")
    args = parser.parse_args()
    if args.command == "check":
        return check()
    args.llm = choice(args.llm, LLM_PROFILES, "COMPOSE_LLM")
    return run(args, args.rest)


if __name__ == "__main__":
    sys.exit(main())
