"""Regression checks for scripts/compose.py and the Compose targets of the Makefile: the argv they assemble, the
verdicts `check` reaches, the one rule of the scenario files a render cannot see, and the Makefile against make's
own database.

Docker is replaced: `run` gets a fake `subprocess.run` that records the command, `check` a patched `render` that
answers a scripted model. Every case asserts on what the script did — the exact `docker compose` vector, the exit
code, the diagnostics — never on a copy of its logic.
"""

import contextlib
import importlib.util
import io
import re
import shlex
import subprocess
import unittest
from argparse import Namespace
from pathlib import Path
from unittest.mock import patch

SCRIPT = Path(__file__).parents[1] / "compose.py"
SPEC = importlib.util.spec_from_file_location("compose", SCRIPT)
compose = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(compose)

PINNED = {
    "smlq_sfw": "ghcr.io/ai-warevo/smlq_sfw:1.0.0",
    "llama-server-cpu": "ghcr.io/ggml-org/llama.cpp:server-v1.1.1",
    "llama-server-gpu": "ghcr.io/ggml-org/llama.cpp:server-cuda-v1.1.1",
    "comfyui": "ghcr.io/ai-dock/comfyui:latest-cuda@sha256:9f99d5383690f85f3f8eb8ccdde41ca3edfbfaecf41dcf53291741c1e8db297e",
    "tts": "rhasspy/wyoming-piper:2.5.5",
    "prometheus": "prom/prometheus:v3.16.0",
    "grafana": "grafana/grafana:13.3.2",
    "http-mock": "wiremock/wiremock:3.13.2",
}
ROOT_ARG = f"--project-directory={compose.ROOT}"


def model(depends_on: dict | None = None, images: dict | None = None, include_mock: bool = True) -> dict:
    """A rendered model shaped like the real one (every profile on, so every service is listed): every service
    pinned, the bot's depends_on as Compose normalises it — a condition plus the `required: true` it fills in."""
    sources = images or PINNED
    services = {name: {"image": image} for name, image in sources.items() if include_mock or name != compose.MOCK}
    services[compose.BOT] = {"image": sources[compose.BOT]}
    if depends_on:
        services[compose.BOT]["depends_on"] = {name: {"condition": cond, "required": True} for name, cond in depends_on.items()}
    return {"services": services}


def files(*names: str) -> list[str]:
    """The -f arguments for a list of files under docker/, as compose.py emits them."""
    argv: list[str] = []
    for name in names:
        argv += ["-f", f"docker/{name}"]
    return argv


class ArgvTests(unittest.TestCase):
    def test_base_graph_is_the_bot_alone_under_no_profile(self) -> None:
        argv = compose.compose_argv("base", "", profiles_all=False, rest=["up", "-d"])
        self.assertEqual(argv, ["docker", "compose", ROOT_ARG, *files("compose.yml"), "--profile", "", "up", "-d"])

    def test_each_scenario_adds_exactly_its_files_after_the_base(self) -> None:
        prefix = ["docker", "compose", ROOT_ARG]
        for scenario, llm, names in (("local", "", ["compose.local.yml"]), ("prod", "", ["compose.prod.yml"]),
                                     ("local-wiremock", "integration", ["compose.local.yml", "compose.local-wiremock.yml",
                                                                        "profiles/llm-integration.yml"])):
            with self.subTest(scenario=scenario):
                self.assertEqual(compose.compose_argv(scenario, llm, False, ["config"]),
                                 prefix + files("compose.yml", *names) + ["--profile", llm, "config"])

    def test_llm_adds_its_fragment_last_and_its_profile(self) -> None:
        """The fragment comes after every scenario file: a later -f overrides an earlier one, so the bot's
        depends_on is the one this server's file states, whatever the scenario put under it."""
        self.assertEqual(compose.compose_argv("prod", "cpu", profiles_all=False, rest=["config"]),
                         ["docker", "compose", ROOT_ARG, *files("compose.yml", "compose.prod.yml", "profiles/llm-cpu.yml"),
                          "--profile", "cpu", "config"])
        gpu = compose.compose_argv("local", "gpu", profiles_all=False, rest=["config"])
        self.assertEqual(gpu[-3:], ["--profile", "gpu", "config"])
        self.assertIn("docker/profiles/llm-gpu.yml", gpu)

    def test_integration_is_bound_to_the_wiremock_scenario(self) -> None:
        """COMPOSE_LLM=integration on a local target is the WireMock scenario, with or without the explicit flag;
        base and prod refuse it before docker is called, so a test double never reaches a production graph."""
        promoted = compose.compose_argv("local", "integration", profiles_all=False, rest=["up", "-d"])
        self.assertEqual(promoted, compose.compose_argv("local-wiremock", "integration", profiles_all=False, rest=["up", "-d"]))
        self.assertEqual(compose.compose_argv("local-wiremock", "", profiles_all=False, rest=["up", "-d"]), promoted)
        for scenario in ("base", "prod"):
            with self.subTest(scenario=scenario), contextlib.redirect_stderr(io.StringIO()) as err, self.assertRaises(SystemExit) as exit:
                compose.compose_argv(scenario, "integration", profiles_all=False, rest=["up", "-d"])
            self.assertEqual(exit.exception.code, 2)
            self.assertIn("COMPOSE_LLM=integration", err.getvalue())

    def test_profiles_all_covers_every_service_for_down_and_logs(self) -> None:
        argv = compose.compose_argv("local", "", profiles_all=True, rest=["down"])
        self.assertEqual(argv[-3:], ["--profile", "*", "down"])

    def test_obs_adds_its_profile_beside_the_bare_graph_and_beside_an_llm_profile(self) -> None:
        """Each service group is its own --profile flag: Compose's --profile takes one value, and a profile named
        twice would start nothing new while the flag for the other group is missing."""
        self.assertEqual(compose.compose_argv("prod", "", profiles_all=False, rest=["up", "-d"], obs=True)[-4:],
                         ["--profile", "observability", "up", "-d"])
        self.assertEqual(compose.compose_argv("prod", "cpu", profiles_all=False, rest=["up", "-d"], obs=True)[-6:],
                         ["--profile", "cpu", "--profile", "observability", "up", "-d"])
        # '*' already covers the observability services; a second flag would be redundant.
        self.assertEqual(compose.compose_argv("prod", "", profiles_all=True, rest=["down"], obs=True)[-3:], ["--profile", "*", "down"])


class ChoiceTests(unittest.TestCase):
    def test_an_unknown_llm_exits_2_before_docker_runs(self) -> None:
        with patch.object(compose.sys, "argv", ["compose.py", "run", "--llm=tpu", "up", "-d"]), \
                patch.object(compose.subprocess, "run") as docker, contextlib.redirect_stderr(io.StringIO()) as err, \
                self.assertRaises(SystemExit) as exit:
            compose.main()
        self.assertEqual(exit.exception.code, 2)
        self.assertIn("COMPOSE_LLM='tpu'", err.getvalue())
        docker.assert_not_called()

    def test_empty_and_known_values_pass(self) -> None:
        self.assertEqual(compose.choice("", compose.LLM_PROFILES, "COMPOSE_LLM"), "")
        self.assertEqual(compose.choice("integration", compose.LLM_PROFILES, "COMPOSE_LLM"), "integration")


class RunTests(unittest.TestCase):
    def test_run_passes_the_vector_through_and_returns_docker_status(self) -> None:
        recorded: list[list[str]] = []

        def fake_run(argv: list[str], cwd=None):
            recorded.append(argv)
            return Namespace(returncode=3)

        with patch.object(compose.subprocess, "run", fake_run):
            code = compose.run(Namespace(scenario="prod", llm="gpu", profiles_all=False, obs=False), ["logs", "-f"])
        self.assertEqual(code, 3)
        self.assertEqual(recorded[0][2], ROOT_ARG)
        self.assertEqual(recorded[0][-4:], ["--profile", "gpu", "logs", "-f"])

    def test_run_passes_obs_through_as_the_profile_flag(self) -> None:
        recorded: list[list[str]] = []
        with patch.object(compose.subprocess, "run", lambda argv, cwd=None: recorded.append(argv) or Namespace(returncode=0)):
            compose.run(Namespace(scenario="prod", llm="", profiles_all=False, obs=True), ["up", "-d"])
        self.assertEqual(recorded[0][-4:], ["--profile", "observability", "up", "-d"])

    def test_composes_own_flags_reach_compose_verbatim(self) -> None:
        """`up -d` and `exec … bash` carry docker compose's flags; argparse must not read or reject them."""
        argv = ["compose.py", "run", "--llm=cpu", "up", "-d", "--remove-orphans"]
        with patch.object(compose.sys, "argv", argv), patch.object(compose.sys, "exit") as exit_, \
                patch.object(compose.subprocess, "run", return_value=Namespace(returncode=0)) as run_:
            self.assertEqual(compose.main(), 0)
        exit_.assert_not_called()
        self.assertEqual(run_.call_args.args[0][-5:], ["--profile", "cpu", "up", "-d", "--remove-orphans"])

    def test_main_reads_its_own_flags_before_the_subcommand(self) -> None:
        """The Makefile passes --obs before the subcommand; argparse's REMAINDER keeps it ours, never compose's."""
        with patch.object(compose.sys, "argv", ["compose.py", "run", "--obs", "config"]), \
                patch.object(compose.subprocess, "run", return_value=Namespace(returncode=0)) as run_:
            compose.main()
        self.assertEqual(run_.call_args.args[0][-3:], ["--profile", "observability", "config"])

    def test_run_reports_a_missing_docker_as_127(self) -> None:
        with patch.object(compose.subprocess, "run", side_effect=FileNotFoundError("docker")), \
                contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(compose.run(Namespace(scenario="base", llm="", profiles_all=False, obs=False), ["up"]), 127)


class RenderTests(unittest.TestCase):
    def test_render_enables_every_profile_so_the_renders_are_comparable(self) -> None:
        seen: list[list[str]] = []

        def fake_run(argv, stdout=None, stderr=None, encoding=None, errors=None):
            seen.append(argv)
            return Namespace(returncode=0, stdout='{"services": {}}', stderr="")

        with patch.object(compose.subprocess, "run", fake_run):
            self.assertEqual(compose.render("local", ""), (0, {"services": {}}))
        self.assertEqual(seen[0][-5:], ["--profile", "*", "config", "--format", "json"])

    def test_a_failing_render_reports_docker_status_and_stderr(self) -> None:
        with patch.object(compose.subprocess, "run", return_value=Namespace(returncode=15, stdout="", stderr="bad yaml\n")), \
                contextlib.redirect_stderr(io.StringIO()) as err:
            self.assertEqual(compose.render("prod", ""), (15, {}))
        self.assertIn("bad yaml", err.getvalue())


class CheckTests(unittest.TestCase):
    @staticmethod
    def conforming(scenario: str, llm: str) -> tuple[int, dict]:
        """What a correct repository renders for one combination."""
        dependency = {compose.LLM_SERVER[llm]: "service_healthy"} if llm else None
        if llm in compose.EMBED_SERVER:
            dependency[compose.EMBED_SERVER[llm]] = "service_healthy"
        return 0, model(dependency, include_mock=llm == "integration")

    def test_a_conforming_graph_passes_and_renders_every_combination(self) -> None:
        calls: list[tuple[str, str]] = []

        def render(scenario: str, llm: str) -> tuple[int, dict]:
            calls.append((scenario, llm))
            return self.conforming(scenario, llm)

        with patch.object(compose, "render", render), contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(compose.check(), 0)
        self.assertEqual(calls, list(compose.CHECK_COMBINATIONS))
        self.assertEqual({scenario for scenario, _ in calls}, set(compose.SCENARIOS))
        self.assertIn(f"COMPOSE OK ({len(compose.CHECK_COMBINATIONS)} combinations)", out.getvalue())

    def test_a_depends_on_in_the_base_graph_fails_naming_the_combination(self) -> None:
        with patch.object(compose, "render", lambda s, l: (0, model({"llama-server-cpu": "service_healthy"}, include_mock=False))), \
                contextlib.redirect_stderr(io.StringIO()) as err:
            self.assertEqual(compose.check(), 1)
        self.assertIn("scenario=base llm=none: smlq_sfw depends_on", err.getvalue())

    def test_an_unpinned_image_fails_naming_the_service(self) -> None:
        images = dict(PINNED, **{"comfyui": "ghcr.io/ai-dock/comfyui:latest"})
        with patch.object(compose, "render", lambda s, l: (0, model(None, images))), contextlib.redirect_stderr(io.StringIO()) as err:
            self.assertEqual(compose.check(), 1)
        self.assertIn("comfyui image 'ghcr.io/ai-dock/comfyui:latest' is not pinned", err.getvalue())

    def test_the_right_server_with_the_wrong_condition_fails(self) -> None:
        def render(scenario: str, llm: str) -> tuple[int, dict]:
            wrong = {compose.LLM_SERVER[llm]: "service_started"} if llm else None
            if llm in compose.EMBED_SERVER:
                wrong[compose.EMBED_SERVER[llm]] = "service_healthy"
            return 0, model(wrong, include_mock=llm == "integration")

        with patch.object(compose, "render", render), contextlib.redirect_stderr(io.StringIO()) as err:
            self.assertEqual(compose.check(), 1)
        self.assertIn('"llama-server-cpu": "service_started"', err.getvalue())
        self.assertIn('"llama-embed-cpu": "service_healthy"', err.getvalue())

    def test_a_scenario_that_adds_a_service_fails(self) -> None:
        def render(scenario: str, llm: str) -> tuple[int, dict]:
            answer = self.conforming(scenario, llm)[1]
            if scenario == "prod":
                answer["services"]["sidecar"] = {"image": "x:1"}
            return 0, answer

        with patch.object(compose, "render", render), contextlib.redirect_stderr(io.StringIO()) as err:
            self.assertEqual(compose.check(), 1)
        self.assertIn("scenario=prod llm=none: services ['sidecar'] differ from compose.yml", err.getvalue())

    def test_the_double_in_the_base_graph_fails(self) -> None:
        """The double is defined in compose.local-wiremock.yml alone; a base that carries it would put it into
        the local scenario without the mock, which is the thing the split set out to end."""
        with patch.object(compose, "render", lambda s, l: (0, model())), contextlib.redirect_stderr(io.StringIO()) as err:
            self.assertEqual(compose.check(), 1)
        self.assertIn("scenario=base llm=none: http-mock is defined in the base graph", err.getvalue())

    def test_the_double_in_prod_fails(self) -> None:
        def render(scenario: str, llm: str) -> tuple[int, dict]:
            return 0, model(None, include_mock=scenario == "prod" or llm == "integration")

        with patch.object(compose, "render", render), contextlib.redirect_stderr(io.StringIO()) as err:
            self.assertEqual(compose.check(), 1)
        self.assertIn("scenario=prod llm=none: services ['http-mock'] differ from compose.yml", err.getvalue())

    def test_a_failing_config_render_is_reported_not_crashed(self) -> None:
        with patch.object(compose, "render", lambda s, l: (15, {}) if (s, l) == ("local", "gpu") else self.conforming(s, l)), \
                contextlib.redirect_stderr(io.StringIO()) as err:
            self.assertEqual(compose.check(), 1)
        self.assertIn("scenario=local llm=gpu: `config` exited with status 15", err.getvalue())


class PinnedTests(unittest.TestCase):
    def test_digest_and_tag_forms(self) -> None:
        self.assertTrue(compose.pinned("img:1.0"))
        self.assertTrue(compose.pinned("ghcr.io/o/img@sha256:abc"))
        self.assertTrue(compose.pinned("ghcr.io:443/o/img:2"))  # a registry port is not a tag
        self.assertFalse(compose.pinned("img"))
        self.assertFalse(compose.pinned("ghcr.io/o/img"))
        self.assertFalse(compose.pinned("img:latest"))
        self.assertFalse(compose.pinned("img:latest@sha256:abc"))


class ScenarioFileTests(unittest.TestCase):
    """The one rule of the scenario files a render cannot see: which file carries the double. `check` reads the
    merged model, where a port is a port; the point of compose.local-wiremock.yml is that no other file has the
    service at all."""

    def test_the_double_is_defined_and_published_by_the_wiremock_file_alone(self) -> None:
        text = {name: (compose.ROOT / "docker" / name).read_text(encoding="utf-8") for name in
                ("compose.yml", "compose.local.yml", "compose.local-wiremock.yml", "compose.prod.yml")}
        self.assertIn("127.0.0.1:8080:8080", text["compose.local-wiremock.yml"])  # the host-run bot's way in
        for name, body in text.items():
            self.assertEqual(compose.MOCK in body, name == "compose.local-wiremock.yml", name)

    def test_only_the_local_files_publish_the_ports_a_host_run_bot_needs(self) -> None:
        """A bot on the host reaches the server and the double through the loopback publications of the local files;
        base and prod keep those ports on smlq-net, so a production host exposes neither."""
        text = {name: (compose.ROOT / "docker" / name).read_text(encoding="utf-8") for name in
                ("compose.yml", "compose.local.yml", "compose.local-wiremock.yml", "compose.prod.yml")}
        self.assertIn("127.0.0.1:6969:6969", text["compose.local.yml"])
        self.assertIn("127.0.0.1:8080:8080", text["compose.local-wiremock.yml"])
        for name in ("compose.yml", "compose.prod.yml"):
            self.assertNotIn("127.0.0.1:6969", text[name], name)
            self.assertNotIn("8080:8080", text[name], name)


class MakeTargetTests(unittest.TestCase):
    """The Compose targets of the Makefile, by the argv they produce: a host-run bot depends on these shapes. Every
    COMPOSE_* input is prefixed like CONAN_* and LINT_*: no bare word owns a make namespace."""

    def argv_of(self, target: str, *variables: str) -> list[str]:
        # --no-print-directory: under `make lint` MAKEFLAGS is inherited and the child would print its Entering/
        # Leaving lines; the recipe line is the one that runs the script, whatever else make prints around it.
        output = subprocess.run(["make", "--no-print-directory", "-n", target, *variables], stdout=subprocess.PIPE,
                                encoding="utf-8", cwd=compose.ROOT, check=True).stdout
        recipe = [line for line in output.splitlines() if "scripts/compose.py" in line]
        self.assertEqual(len(recipe), 1, output)
        return shlex.split(recipe[0])

    def test_local_up_selects_the_local_scenario(self) -> None:
        argv = self.argv_of("local-docker-up")
        self.assertIn("--scenario=local", argv)
        self.assertEqual(argv[-2:], ["up", "-d"])

    def test_prod_up_selects_the_prod_scenario_whatever_the_llm(self) -> None:
        self.assertIn("--scenario=prod", self.argv_of("prod-up"))
        self.assertIn("--llm=gpu", self.argv_of("prod-up", "COMPOSE_LLM=gpu"))

    def test_up_adds_obs_only_when_asked_for(self) -> None:
        self.assertIn("--obs", self.argv_of("prod-up", "COMPOSE_OBS=1"))
        self.assertNotIn("--obs", self.argv_of("prod-up"))
        self.assertNotIn("--obs", self.argv_of("local-docker-up"))

    def test_llm_defaults_to_the_cpu_server_under_the_local_scenario(self) -> None:
        argv = self.argv_of("local-docker-llm")
        self.assertIn("--scenario=local", argv)  # the scenario that publishes 6969/6970 on loopback for a host-run bot
        self.assertEqual(argv[-4:], ["up", "-d", "llama-server-cpu", "llama-embed-cpu"])

    def test_llm_gpu_switch(self) -> None:
        self.assertEqual(self.argv_of("local-docker-llm", "COMPOSE_GPU=1")[-4:],
                         ["up", "-d", "llama-server-gpu", "llama-embed-gpu"])
        self.assertEqual(self.argv_of("prod-llm", "COMPOSE_GPU=1")[-4:],
                         ["up", "-d", "llama-server-gpu", "llama-embed-gpu"])

    def test_obs_alone_starts_only_the_two_dashboards_for_a_host_run_bot(self) -> None:
        """The host-run bot (make local-run) is scraped through the smlq_sfw_host job; this target brings up the
        dashboards without the development container the host does not need."""
        argv = self.argv_of("local-docker-obs")
        self.assertIn("--scenario=local", argv)
        self.assertEqual(argv[-4:], ["up", "-d", "prometheus", "grafana"])

    def test_stack_runs_the_sidecars_then_the_bot_by_sub_make(self) -> None:
        """One target for the host-run setup: the server (the double with COMPOSE_LLM=integration), the dashboards
        only with COMPOSE_OBS=1, then local-run — in that order, each its own make so PRESET and the COMPOSE_*
        inputs reach it unchanged."""
        def sub_makes(*variables: str) -> list[str]:
            output = subprocess.run(["make", "--no-print-directory", "-n", "local-stack", *variables], stdout=subprocess.PIPE,
                                    encoding="utf-8", cwd=compose.ROOT, check=True).stdout
            # The recipe writes "$(MAKE)" quoted, so the echoed line reads "make" <target>.
            return [line.replace('"', "").split()[1] for line in output.splitlines() if line.replace('"', "").startswith("make local-")]

        self.assertEqual(sub_makes("COMPOSE_GPU=1", "COMPOSE_OBS=1"), ["local-docker-llm", "local-docker-obs", "local-run"])
        self.assertEqual(sub_makes(), ["local-docker-llm", "local-run"])
        self.assertEqual(sub_makes("COMPOSE_LLM=integration", "COMPOSE_OBS=1"), ["local-wiremock-up", "local-docker-obs", "local-run"])

    def test_wiremock_up_starts_the_double_under_its_own_scenario(self) -> None:
        argv = self.argv_of("local-wiremock-up")
        self.assertIn("--scenario=local-wiremock", argv)
        self.assertIn("--llm=integration", argv)
        self.assertEqual(argv[-3:], ["up", "-d", "http-mock"])

    def test_local_down_renders_the_widest_local_model(self) -> None:
        """http-mock is defined in compose.local-wiremock.yml alone: a `down` rendered without that file treats the
        double's container as an orphan and leaves it running."""
        argv = self.argv_of("local-docker-down")
        self.assertIn("--scenario=local-wiremock", argv)
        self.assertIn("--profiles-all", argv)
        self.assertEqual(argv[-1], "down")

    def test_prod_down_and_logs_reach_every_profile(self) -> None:
        for target in ("prod-down", "prod-logs"):
            with self.subTest(target=target):
                argv = self.argv_of(target)
                self.assertIn("--scenario=prod", argv)
                self.assertIn("--profiles-all", argv)

    def test_prod_login_runs_the_entrypoint_under_prod_three_times(self) -> None:
        output = subprocess.run(["make", "--no-print-directory", "-n", "prod-login"], stdout=subprocess.PIPE, encoding="utf-8",
                                cwd=compose.ROOT, check=True).stdout
        lines = [shlex.split(line) for line in output.splitlines() if "scripts/compose.py" in line]
        self.assertEqual(len(lines), 3, output)
        for line in lines:
            self.assertIn("--scenario=prod", line)
            self.assertNotIn("--scenario=local", line)
        self.assertEqual([line[-2:] for line in lines], [["stop", "smlq_sfw"], ["-it", "smlq_sfw"], ["up", "-d"]])
        self.assertEqual(lines[1][-5:-2], ["run", "--rm", "--no-deps"])

    def test_ci_docker_check_renders_through_the_check_command(self) -> None:
        output = subprocess.run(["make", "--no-print-directory", "-n", "ci-docker-check"], stdout=subprocess.PIPE, encoding="utf-8",
                                cwd=compose.ROOT, check=True).stdout
        self.assertIn("scripts/compose.py check", output)


class MakefileTests(unittest.TestCase):
    """The Makefile and the mk/ modules it includes, against make's own database. A `?=` line glued onto the comment
    above it is accepted silently and the target that reads the variable runs with it empty — `make asan` once became
    `make test PRESET=`, a plain build that passes while sanitising nothing. The gate never invokes asan, so nothing
    caught it. The same database lists every rule, which is how the zones are checked without running a target:
    `make -n deps` would execute its `$(MAKE) install` line for real."""

    # Inputs the user sets on the command line, and make's own built-ins: never defined in the file, on purpose.
    INPUTS = {"DOMAIN", "OS"}
    # The map docs/DEVELOPMENT.md draws: "Targets are grouped by ownership".
    COMMON = {"build", "test", "deps", "ext-deps", "configure", "ctest-only", "lint", "format", "smoke", "coverage", "asan", "tsan", "rules-check"}
    ZONES = {
        "CI": {"ci-lock-check", "ci-docker-check"},
        "local-docker": {"local-docker-up", "local-docker-all", "local-docker-down", "local-docker-logs", "local-docker-shell", "local-docker-config", "local-docker-llm",
                         "local-docker-models", "local-docker-obs", "local-stack"},
        "local-wiremock": {"local-wiremock-up"},
        "prod": {"prod-up", "prod-down", "prod-logs", "prod-shell", "prod-login", "prod-config", "prod-llm", "prod-models"},
    }
    # Renamed without an alias on purpose: the old name would keep the ambiguity the split removed.
    RENAMED = {"lock-check", "docker-check", "docker-up", "docker-down", "docker-logs", "docker-shell", "docker-login",
               "docker-config", "docker-llm", "docker-wiremock", "docker-models"}
    _database: str | None = None

    @classmethod
    def database(cls) -> str:
        """`make -pn` from its `# Make data base` header on: before that, -n echoes the default target's recipe —
        the help text, whose `make <target>` words are not rules."""
        if cls._database is None:
            output = subprocess.run(["make", "-pn"], stdout=subprocess.PIPE, encoding="utf-8", cwd=compose.ROOT, check=True).stdout
            cls._database = output[output.index("# Make data base"):]
        return cls._database

    @classmethod
    def defined_in_database(cls) -> set:
        """Every variable `make -pn` names, minus the environment's. The database lists inherited variables too,
        each under a `# environment` origin line, and `OS` is always inherited on Windows — an INPUTS entry that
        counts as defined there fails the oracle below for a reason the Makefile cannot change."""
        defined = set()
        origin = ""
        for line in cls.database().splitlines():
            if line.startswith("# "):
                origin = line
                continue
            match = re.match(r"^([A-Z][A-Z0-9_]*)\s*[:?+]?=", line)
            if match and origin != "# environment":
                defined.add(match.group(1))
        return defined

    @classmethod
    def targets_in_database(cls) -> set:
        """Every rule's targets: a line at column 0 whose `:` starts a rule, not an assignment (`:=`, `::=`)."""
        targets = set()
        for line in cls.database().splitlines():
            before, colon, after = line.partition(":")
            if colon and before and not before.startswith(("#", "\t")) and "=" not in before and not after.startswith(("=", ":=")):
                targets.update(before.split())
        return targets

    @classmethod
    def makefiles(cls) -> list[Path]:
        """The root Makefile and the modules it includes — every file whose variables make reads. A module on disk
        that the root does not include is not read by make either, so it is not read here."""
        root = compose.ROOT / "Makefile"
        included = re.findall(r"^include\s+(.+)$", root.read_text(encoding="utf-8"), re.MULTILINE)
        return [root, *(compose.ROOT / name for name in " ".join(included).split())]

    def test_every_variable_the_recipes_reference_is_defined(self) -> None:
        makefile = "\n".join(path.read_text(encoding="utf-8") for path in self.makefiles())
        referenced = set(re.findall(r"\$\(([A-Z][A-Z0-9_]*)\)", makefile))
        undefined = sorted(referenced - self.defined_in_database() - self.INPUTS)
        self.assertEqual(undefined, [], "referenced but never defined (a definition swallowed by a comment?)")

    def test_the_input_list_names_only_really_undefined_variables(self) -> None:
        """Otherwise the allow-list could hide the next swallowed definition."""
        defined = self.defined_in_database()
        self.assertEqual(sorted(self.INPUTS & defined), [], "an INPUTS entry is defined — remove it from the list")

    def test_the_zones_are_reachable_under_their_prefix_and_the_old_names_are_gone(self) -> None:
        targets = self.targets_in_database()
        self.assertFalse(self.COMMON - targets, f"common targets missing: {sorted(self.COMMON - targets)}")
        for zone, names in self.ZONES.items():
            self.assertFalse(names - targets, f"{zone} targets missing: {sorted(names - targets)}")
        self.assertFalse(self.RENAMED & targets, f"renamed targets still defined: {sorted(self.RENAMED & targets)}")
        phony = next(line for line in self.database().splitlines() if line.startswith(".PHONY:")).split()[1:]
        zonal = set().union(*self.ZONES.values())
        self.assertEqual(sorted(zonal - set(phony)), [], "zonal targets missing from .PHONY")

    def test_help_lists_every_zonal_target(self) -> None:
        """`make help` is the map of the zones; a target it does not name is a target nobody finds."""
        output = subprocess.run(["make", "--no-print-directory", "help"], stdout=subprocess.PIPE, encoding="utf-8", cwd=compose.ROOT, check=True).stdout
        for name in sorted(set().union(*self.ZONES.values())):
            self.assertIn(name, output)

    @classmethod
    def dry_run(cls, target: str, *variables: str) -> str:
        """`make -n <target>`: the recipe as make expands it, with nothing run — none of these targets recurses."""
        return subprocess.run(
            ["make", "--no-print-directory", "-n", target, *variables],
            stdout=subprocess.PIPE, encoding="utf-8", cwd=compose.ROOT, check=True,
        ).stdout

    def test_the_file_lists_reach_their_tools_nul_separated(self) -> None:
        """A path in a branch is data, not shell code: `find -print0` writes each list, and `xargs -0` or a
        NUL-separated list file reads it back, so a name with a space or a `;` arrives as one word."""
        for target in ("format", "docs"):
            with self.subTest(target=target):
                output = self.dry_run(target)
                self.assertIn("-print0", output)
                self.assertIn("xargs -0", output)
        lint = self.dry_run("lint")
        self.assertIn("--format-files-from=build/lint/format-files.list", lint)
        self.assertIn("--sources-from=build/lint/sources.list", lint)

    def test_an_operator_variable_reaches_its_command_quoted(self) -> None:
        """`COMPOSE_SERVICE='x;y'` is one container name, not a command; the coverage paths are quoted too, and the
        removal `local-clean` runs gets `--`."""
        for target in ("local-docker-logs", "local-docker-shell", "prod-logs", "prod-shell", "prod-login"):
            with self.subTest(target=target):
                self.assertIn('"x;y"', self.dry_run(target, "COMPOSE_SERVICE=x;y"))
        self.assertIn('--xml="coverage.xml" --html="htmlcov"', self.dry_run("coverage"))
        self.assertIn('rm -rf -- "htmlcov" "coverage.xml"', self.dry_run("local-clean"))

    def test_an_unknown_domain_fails_before_anything_is_built(self) -> None:
        """An unknown DOMAIN is a typo, never a ctest label: it fails while the makefiles are read."""
        result = subprocess.run(
            ["make", "--no-print-directory", "-n", "local-quick", "DOMAIN=bogus"],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, encoding="utf-8", cwd=compose.ROOT,
        )
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertIn("DOMAIN=bogus is not one of:", result.stderr)


if __name__ == "__main__":
    unittest.main()
