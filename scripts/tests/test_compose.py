"""Regression checks for scripts/compose.py and the docker-* Make targets: the argv they assemble, the verdicts
`check` reaches, and the Makefile against make's own database.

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
    "http-mock": "wiremock/wiremock:3.13.2",
    "prometheus": "prom/prometheus:v3.16.0",
    "grafana": "grafana/grafana:13.3.2",
}


def model(depends_on: dict | None = None, images: dict | None = None) -> dict:
    """A rendered model shaped like the real one (every profile on, so every service is listed): every service
    pinned, the bot's depends_on as Compose normalises it — a condition plus the `required: true` it fills in."""
    services = {name: {"image": image} for name, image in (images or PINNED).items()}
    services[compose.BOT] = {"image": PINNED[compose.BOT]}
    if depends_on:
        services[compose.BOT]["depends_on"] = {name: {"condition": cond, "required": True} for name, cond in depends_on.items()}
    return {"services": services}


def fake_docker(answer: dict):
    """A render() replacement: the same model for every combination, recording each call."""
    calls: list[tuple[str, str]] = []

    def render(llm: str, flavour: str) -> tuple[int, dict]:
        calls.append((llm, flavour))
        return 0, answer

    return render, calls


class ArgvTests(unittest.TestCase):
    def test_base_graph_is_the_bot_alone_under_no_profile(self) -> None:
        argv = compose.compose_argv("", "", profiles_all=False, rest=["up", "-d"])
        self.assertEqual(argv, ["docker", "compose", f"--project-directory={compose.ROOT}", "-f", "docker/compose.yml",
                                "--profile", "", "up", "-d"])

    def test_llm_and_flavour_add_their_overlays_in_order(self) -> None:
        argv = compose.compose_argv("cpu", "prod", profiles_all=False, rest=["config"])
        self.assertEqual(argv, ["docker", "compose", f"--project-directory={compose.ROOT}", "-f", "docker/compose.yml",
                                "-f", "docker/compose.prod.yml", "-f", "docker/compose.llm-cpu.yml", "--profile", "cpu",
                                "config"])

    def test_profiles_all_covers_every_service_for_down_and_logs(self) -> None:
        argv = compose.compose_argv("", "", profiles_all=True, rest=["down"])
        self.assertEqual(argv[-3:], ["--profile", "*", "down"])

    def test_obs_adds_its_profile_beside_the_bare_graph_and_beside_an_llm_profile(self) -> None:
        """Each service group is its own --profile flag: Compose's --profile takes one value, and a profile named
        twice would start nothing new while the flag for the other group is missing."""
        self.assertEqual(compose.compose_argv("", "", profiles_all=False, rest=["up", "-d"], obs=True)[-4:],
                         ["--profile", "observability", "up", "-d"])
        self.assertEqual(compose.compose_argv("cpu", "", profiles_all=False, rest=["up", "-d"], obs=True)[-6:],
                         ["--profile", "cpu", "--profile", "observability", "up", "-d"])
        # '*' already covers the observability services; a second flag would be redundant.
        self.assertEqual(compose.compose_argv("", "", profiles_all=True, rest=["down"], obs=True)[-3:], ["--profile", "*", "down"])


class RunTests(unittest.TestCase):
    def test_run_passes_the_vector_through_and_returns_docker_status(self) -> None:
        recorded: list[list[str]] = []

        def fake_run(argv: list[str], cwd=None):
            recorded.append(argv)
            return Namespace(returncode=3)

        with patch.object(compose.subprocess, "run", fake_run):
            code = compose.run(Namespace(llm="gpu", flavour="dev", profiles_all=False, obs=False), ["logs", "-f"])
        self.assertEqual(code, 3)
        self.assertEqual(recorded[0][-4:], ["--profile", "gpu", "logs", "-f"])

    def test_run_passes_obs_through_as_the_profile_flag(self) -> None:
        recorded: list[list[str]] = []
        with patch.object(compose.subprocess, "run", lambda argv, cwd=None: recorded.append(argv) or Namespace(returncode=0)):
            compose.run(Namespace(llm="", flavour="", profiles_all=False, obs=True), ["up", "-d"])
        self.assertEqual(recorded[0][-4:], ["--profile", "observability", "up", "-d"])

    def test_composes_own_flags_reach_compose_verbatim(self) -> None:
        """`up -d` and `exec … bash` carry docker compose's flags; argparse must not read or reject them."""
        argv = ["compose.py", "run", "--llm=cpu", "up", "-d", "--remove-orphans"]
        with patch.object(compose.sys, "argv", argv), patch.object(compose.sys, "exit") as exit_, \
                patch.object(compose.subprocess, "run", return_value=Namespace(returncode=0)) as run_:
            compose.main()
        exit_.assert_not_called()
        self.assertEqual(run_.call_args.args[0][-5:], ["--profile", "cpu", "up", "-d", "--remove-orphans"])

    def test_main_reads_obs_from_the_flag(self) -> None:
        """The Makefile passes --obs before the subcommand; argparse's REMAINDER keeps it ours, never compose's."""
        with patch.object(compose.sys, "argv", ["compose.py", "run", "--obs", "config"]), \
                patch.object(compose.subprocess, "run", return_value=Namespace(returncode=0)) as run_:
            compose.main()
        self.assertEqual(run_.call_args.args[0][-3:], ["--profile", "observability", "config"])

    def test_run_reports_a_missing_docker_as_127(self) -> None:
        with patch.object(compose.subprocess, "run", side_effect=FileNotFoundError("docker")), \
                contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(compose.run(Namespace(llm="", flavour="", profiles_all=False, obs=False), ["up"]), 127)


class ChoiceTests(unittest.TestCase):
    def test_an_unknown_llm_or_flavour_exits_2_before_docker_runs(self) -> None:
        for name, value in (("DOCKER_LLM", "tpu"), ("DOCKER_FLAVOUR", "staging")):
            with self.subTest(name=name), contextlib.redirect_stderr(io.StringIO()) as err, self.assertRaises(SystemExit) as exit:
                compose.choice(value, compose.LLM_PROFILES if name == "DOCKER_LLM" else compose.FLAVOURS, name)
            self.assertEqual(exit.exception.code, 2)
            self.assertIn(f"{name}={value!r}", err.getvalue())

    def test_empty_and_known_values_pass(self) -> None:
        self.assertEqual(compose.choice("", compose.LLM_PROFILES, "DOCKER_LLM"), "")
        self.assertEqual(compose.choice("integration", compose.LLM_PROFILES, "DOCKER_LLM"), "integration")


class RenderTests(unittest.TestCase):
    def test_render_enables_every_profile_so_the_twelve_renders_are_comparable(self) -> None:
        seen: list[list[str]] = []

        def fake_run(argv, stdout=None, stderr=None, encoding=None, errors=None):
            seen.append(argv)
            return Namespace(returncode=0, stdout='{"services": {}}', stderr="")

        with patch.object(compose.subprocess, "run", fake_run):
            self.assertEqual(compose.render("", ""), (0, {"services": {}}))
        self.assertEqual(seen[0][-5:], ["--profile", "*", "config", "--format", "json"])


class CheckTests(unittest.TestCase):
    def test_a_conforming_graph_passes_and_renders_every_combination(self) -> None:
        render, calls = fake_docker({})

        def render_m(llm: str, flavour: str) -> tuple[int, dict]:
            calls.append((llm, flavour))
            return 0, model({compose.LLM_SERVER[llm]: "service_healthy"} if llm else None)

        with patch.object(compose, "render", render_m), contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(compose.check(), 0)
        self.assertEqual(len(calls), 12)
        self.assertIn("COMPOSE OK (12 combinations)", out.getvalue())

    def test_a_depends_on_in_the_base_graph_fails_naming_the_combination(self) -> None:
        with patch.object(compose, "render", lambda l, f: (0, model({"llama-server-cpu": "service_healthy"}))), \
                contextlib.redirect_stderr(io.StringIO()) as err:
            self.assertEqual(compose.check(), 1)
        self.assertIn("flavour=none llm=none: smlq_sfw depends_on", err.getvalue())

    def test_an_unpinned_image_fails_naming_the_service(self) -> None:
        images = dict(PINNED, **{"comfyui": "ghcr.io/ai-dock/comfyui:latest"})
        with patch.object(compose, "render", lambda l, f: (0, model(None, images))), \
                contextlib.redirect_stderr(io.StringIO()) as err:
            self.assertEqual(compose.check(), 1)
        self.assertIn("comfyui image 'ghcr.io/ai-dock/comfyui:latest' is not pinned", err.getvalue())

    def test_the_right_server_with_the_wrong_condition_fails(self) -> None:
        with patch.object(compose, "render", lambda l, f: (0, model({compose.LLM_SERVER[l]: "service_started"} if l else None))), \
                contextlib.redirect_stderr(io.StringIO()) as err:
            self.assertEqual(compose.check(), 1)
        self.assertIn('smlq_sfw depends_on {"llama-server-cpu": "service_started"}, expected {"llama-server-cpu": "service_healthy"}', err.getvalue())

    def test_an_overlay_that_adds_a_service_fails(self) -> None:
        def render_m(llm: str, flavour: str) -> tuple[int, dict]:
            answer = model({compose.LLM_SERVER[llm]: "service_healthy"} if llm else None)
            if flavour == "prod":
                answer["services"]["sidecar"] = {"image": "x:1"}
            return 0, answer

        with patch.object(compose, "render", render_m), contextlib.redirect_stderr(io.StringIO()) as err:
            self.assertEqual(compose.check(), 1)
        self.assertIn("flavour=prod llm=none: services ['sidecar'] differ from compose.yml", err.getvalue())

    def test_a_failing_config_render_is_reported_not_crashed(self) -> None:
        with patch.object(compose, "render", lambda l, f: (15, {}) if (l, f) == ("gpu", "dev") else (0, model(None))), \
                contextlib.redirect_stderr(io.StringIO()) as err:
            self.assertEqual(compose.check(), 1)
        self.assertIn("flavour=dev llm=gpu: `config` exited with status 15", err.getvalue())


class PinnedTests(unittest.TestCase):
    def test_digest_and_tag_forms(self) -> None:
        self.assertTrue(compose.pinned("img:1.0"))
        self.assertTrue(compose.pinned("ghcr.io/o/img@sha256:abc"))
        self.assertTrue(compose.pinned("ghcr.io:443/o/img:2"))  # a registry port is not a tag
        self.assertFalse(compose.pinned("img"))
        self.assertFalse(compose.pinned("ghcr.io/o/img"))
        self.assertFalse(compose.pinned("img:latest"))
        self.assertFalse(compose.pinned("img:latest@sha256:abc"))


class MakeTargetTests(unittest.TestCase):
    """The docker-* targets of the Makefile, by the argv they produce: a host-run bot depends on these shapes. Every
    DOCKER_* variable is prefixed like CONAN_*, COVERAGE_* and LINT_*: no bare word owns a make namespace."""

    def argv_of(self, target: str, *variables: str) -> list[str]:
        # --no-print-directory: under `make lint` MAKEFLAGS is inherited and the child would print its Entering/
        # Leaving lines; the recipe line is the one that runs the script, whatever else make prints around it.
        output = subprocess.run(["make", "--no-print-directory", "-n", target, *variables], stdout=subprocess.PIPE,
                                encoding="utf-8", cwd=compose.ROOT, check=True).stdout
        recipe = [line for line in output.splitlines() if "scripts/compose.py" in line]
        self.assertEqual(len(recipe), 1, output)
        return shlex.split(recipe[0])

    def test_llm_defaults_to_the_cpu_server_on_the_bare_graph(self) -> None:
        argv = self.argv_of("docker-llm")
        self.assertEqual(argv[-3:], ["up", "-d", "llama-server-cpu"])
        self.assertNotIn("docker/compose.dev.yml", argv)

    def test_llm_gpu_and_dev_override(self) -> None:
        argv = self.argv_of("docker-llm", "DOCKER_GPU=1", "DOCKER_FLAVOUR=dev")
        self.assertEqual(argv[-3:], ["up", "-d", "llama-server-gpu"])
        self.assertIn("--flavour=dev", argv)  # the script maps it to -f docker/compose.dev.yml (ArgvTests)

    def test_wiremock_defaults_to_dev_so_the_host_reaches_it(self) -> None:
        argv = self.argv_of("docker-wiremock")
        self.assertEqual(argv[-3:], ["up", "-d", "http-mock"])
        self.assertEqual(argv[-4], "--flavour=dev")  # the last --flavour wins; the empty one from DOCKER is first

    def test_up_adds_obs_only_when_asked_for(self) -> None:
        self.assertIn("--obs", self.argv_of("docker-up", "DOCKER_OBS=1"))
        self.assertNotIn("--obs", self.argv_of("docker-up"))


class MakefileTests(unittest.TestCase):
    """The Makefile against make's own database. A `?=` line glued onto the comment above it is accepted silently
    and the target that reads the variable runs with it empty — `make asan` once became `make test PRESET=`, a
    plain build that passes while sanitising nothing. The gate never invokes asan, so nothing caught it."""

    # Inputs the user sets on the command line, and make's own built-ins: never defined in the file, on purpose.
    INPUTS = {"CTEST_ARGS", "DOMAIN", "OS"}

    @staticmethod
    def defined_in_database() -> set:
        """Every variable `make -pn` names, minus the environment's. The database lists inherited variables too,
        each under a `# environment` origin line, and `OS` is always inherited on Windows — an INPUTS entry that
        counts as defined there fails the oracle below for a reason the Makefile cannot change."""
        database = subprocess.run(["make", "-pn"], stdout=subprocess.PIPE, encoding="utf-8", cwd=compose.ROOT,
                                  check=True).stdout
        defined = set()
        origin = ""
        for line in database.splitlines():
            if line.startswith("# "):
                origin = line
                continue
            match = re.match(r"^([A-Z][A-Z0-9_]*)\s*[:?+]?=", line)
            if match and origin != "# environment":
                defined.add(match.group(1))
        return defined

    def test_every_variable_the_recipes_reference_is_defined(self) -> None:
        makefile = (compose.ROOT / "Makefile").read_text(encoding="utf-8")
        referenced = set(re.findall(r"\$\(([A-Z][A-Z0-9_]*)\)", makefile))
        undefined = sorted(referenced - self.defined_in_database() - self.INPUTS)
        self.assertEqual(undefined, [], f"referenced but never defined (a definition swallowed by a comment?)")

    def test_the_input_list_names_only_really_undefined_variables(self) -> None:
        """Otherwise the allow-list could hide the next swallowed definition."""
        defined = self.defined_in_database()
        self.assertEqual(sorted(self.INPUTS & defined), [], "an INPUTS entry is defined — remove it from the list")


if __name__ == "__main__":
    unittest.main()
