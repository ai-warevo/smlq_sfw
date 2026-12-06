"""`make docker-up|down|logs|shell|login|config` and `make docker-check`: Docker Compose through the files under docker/.

`run` assembles the one command line every target shares: --project-directory is the repository root, so the
relative paths inside the files (./config.json, ./data, ./build, ./tools/wiremock, build.context: .) keep meaning
the root after the files moved under docker/ — Compose would otherwise resolve them against the first -f file's
directory. DOCKER_LLM=<profile> adds that profile's overlay (the bot's depends_on lives there, not in compose.yml, because
a depends_on in the base file would start a model server even under no profile), DOCKER_FLAVOUR=<dev|prod> the
environment override, --obs the observability profile (Prometheus + Grafana, which no bot code calls: it is a
profile for the same reason, and --profile takes one value per service group, so each group gets its own flag).
Nothing is passed through a shell.

`check` renders every combination with `config --format json` and asserts on the rendered model the rules
AGENTS.md states in prose: the base graph has no depends_on and each overlay adds exactly its own server, every
image is pinned by digest or by a tag other than `latest`, and no override adds or removes a service. A rule the
checker cannot see break is a rule that is only remembered.
"""

import argparse
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
COMPOSE_DIR = "docker"
LLM_PROFILES = ("cpu", "gpu", "integration")
FLAVOURS = ("dev", "prod")
LLM_SERVER = {"cpu": "llama-server-cpu", "gpu": "llama-server-gpu", "integration": "http-mock"}
OBS_PROFILE = "observability"
BOT = "smlq_sfw"


def choice(value: str, allowed: tuple[str, ...], name: str) -> str:
    """`value` or the empty string, else exit 2 naming the allowed set — before docker is ever called."""
    if value and value not in allowed:
        print(f"ERROR: {name}={value!r} is not one of {', '.join(allowed)} (or empty)", file=sys.stderr)
        sys.exit(2)
    return value


def compose_argv(llm: str, flavour: str, profiles_all: bool, rest: list[str], obs: bool = False) -> list[str]:
    """The full `docker compose` argument vector for one invocation."""
    argv = ["docker", "compose", f"--project-directory={ROOT}", "-f", f"{COMPOSE_DIR}/compose.yml"]
    if flavour:
        argv += ["-f", f"{COMPOSE_DIR}/compose.{flavour}.yml"]
    if llm:
        argv += ["-f", f"{COMPOSE_DIR}/compose.llm-{llm}.yml"]
    # --profile '*' selects every service; otherwise each named group gets its own flag, and the bare graph still
    # passes an empty one so the vector's shape never depends on the variables (the tests assert on it).
    profiles = ["*"] if profiles_all else [p for p in (llm, OBS_PROFILE if obs else "") if p] or [""]
    for profile in profiles:
        argv += ["--profile", profile]
    return argv + rest


def render(llm: str, flavour: str) -> tuple[int, dict]:
    """`config --format json` of one combination: its exit status and the model ({} when docker failed).

    Every profile is on: a render lists only the services its profiles select, so comparing a bare render
    (profiled services absent) with an overlay one (its server present) would report the profile as a
    difference. With all profiles on, the only thing that varies between the twelve renders is the -f files."""
    argv = compose_argv(llm, flavour, profiles_all=True, rest=["config", "--format", "json"])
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
    """By digest, or by an explicit tag other than `latest`. A bare name has no tag and means `:latest`.
    `name:tag@digest` is still unpinned when the tag says latest: tools that ignore the digest would float."""
    name, _, _ = image.partition("@")
    tag = name.rsplit("/", 1)[-1]
    return ("@" in image or ":" in tag) and not tag.endswith(":latest")


def check() -> int:
    failures: list[str] = []
    base_services: set[str] | None = None
    for flavour in ("",) + FLAVOURS:
        for llm in ("",) + LLM_PROFILES:
            status, model = render(llm, flavour)
            label = f"flavour={flavour or 'none'} llm={llm or 'none'}"
            if status:
                failures.append(f"{label}: `config` exited with status {status}")
                continue
            services = model.get("services", {})
            names = set(services)
            if base_services is None:
                base_services = names
            elif names != base_services:
                failures.append(f"{label}: services {sorted(names ^ base_services)} differ from compose.yml")
            for name, service in sorted(services.items()):
                image = service.get("image", "")
                if not image or not pinned(image):
                    failures.append(f"{label}: {name} image {image!r} is not pinned by digest or a tag other than latest")
            # Compose fills in `required: true` for every dependency; compare the condition, which is what the
            # files state.
            depends = {name: spec.get("condition") for name, spec in services.get(BOT, {}).get("depends_on", {}).items()}
            expected = {} if not llm else {LLM_SERVER[llm]: "service_healthy"}
            if depends != expected:
                failures.append(f"{label}: {BOT} depends_on {json.dumps(depends, sort_keys=True)}, expected {json.dumps(expected, sort_keys=True)}")
    if failures:
        for line in failures:
            print(f"ERROR: {line}", file=sys.stderr)
        return 1
    print(f"COMPOSE OK ({(len(FLAVOURS) + 1) * (len(LLM_PROFILES) + 1)} combinations)")
    return 0


def run(args: argparse.Namespace, rest: list[str]) -> int:
    argv = compose_argv(args.llm, args.flavour, args.profiles_all, rest, obs=args.obs)
    try:
        return subprocess.run(argv, cwd=ROOT).returncode
    except FileNotFoundError:
        print("ERROR: docker not found on PATH (the compose plugin is needed)", file=sys.stderr)
        return 127



def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    runner = commands.add_parser("run", help="docker compose with the right -f files; the arguments after -- are its")
    runner.add_argument("--llm", default="", help="DOCKER_LLM=<cpu|gpu|integration>: the profile whose overlay is applied")
    runner.add_argument("--flavour", default="", help="DOCKER_FLAVOUR=<dev|prod>: the environment override")
    runner.add_argument("--profiles-all", action="store_true", help="--profile '*' instead of the LLM profile: a command that must reach every service")
    runner.add_argument("--obs", action="store_true", help="DOCKER_OBS=1: add the observability profile (Prometheus + Grafana)")
    # REMAINDER, never parsed: `up -d`, `logs -f`, `exec … bash` carry docker compose's own flags, and argparse
    # would reject them as its own — or read a `-d` meant for compose. Every option goes before the subcommand.
    runner.add_argument("rest", nargs=argparse.REMAINDER, help="the compose subcommand and its arguments")
    commands.add_parser("check", help="render every combination and assert the rules; make docker-check")
    args = parser.parse_args()
    if args.command == "check":
        return check()
    args.llm = choice(args.llm, LLM_PROFILES, "DOCKER_LLM")
    args.flavour = choice(args.flavour, FLAVOURS, "DOCKER_FLAVOUR")
    return run(args, args.rest)


if __name__ == "__main__":
    sys.exit(main())
