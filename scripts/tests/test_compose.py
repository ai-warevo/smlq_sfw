"""Regression checks for Compose scenarios and Makefile target wiring."""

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
    "http-mock": "wiremock/wiremock:3.13.2",
}


def model(depends_on=None, include_mock=False):
    services = {name: {"image": image} for name, image in PINNED.items() if name != "http-mock" or include_mock}
    if depends_on:
        services[compose.BOT]["depends_on"] = {
            name: {"condition": condition, "required": True} for name, condition in depends_on.items()
        }
    return {"services": services}


class ArgvTests(unittest.TestCase):
    def test_base_graph_uses_only_base_file(self):
        argv = compose.compose_argv("base", "", False, ["up", "-d"])
        self.assertIn("docker/compose.yml", argv)
        self.assertNotIn("docker/compose.local.yml", argv)
        self.assertNotIn("docker/compose.prod.yml", argv)
        self.assertEqual(argv[-3:], ["--profile", "", "up"] if argv[-1] == "up" else ["", "up", "-d"])

    def test_local_wiremock_selects_local_files_and_profile(self):
        argv = compose.compose_argv("local-wiremock", "integration", False, ["up", "-d"])
        self.assertIn("docker/compose.local.yml", argv)
        self.assertIn("docker/compose.local-wiremock.yml", argv)
        self.assertIn("docker/profiles/llm-integration.yml", argv)
        self.assertIn(["--profile", "integration"], [argv[i:i + 2] for i in range(len(argv) - 1)])

    def test_prod_selects_production_and_cpu_fragment(self):
        argv = compose.compose_argv("prod", "cpu", False, ["config"])
        self.assertIn("docker/compose.prod.yml", argv)
        self.assertIn("docker/profiles/llm-cpu.yml", argv)
        self.assertNotIn("docker/compose.local.yml", argv)

    def test_local_integration_promotes_to_wiremock(self):
        argv = compose.compose_argv("local", "integration", False, ["up", "-d"])
        self.assertIn("docker/compose.local-wiremock.yml", argv)

    def test_invalid_prod_integration_is_rejected(self):
        with self.assertRaises(SystemExit) as raised, contextlib.redirect_stderr(io.StringIO()):
            compose.compose_argv("prod", "integration", False, ["config"])
        self.assertEqual(raised.exception.code, 2)


class RunTests(unittest.TestCase):
    def test_run_passes_scenario_and_status(self):
        recorded = []
        with patch.object(compose.subprocess, "run", lambda argv, cwd=None: recorded.append(argv) or Namespace(returncode=3)):
            code = compose.run(Namespace(scenario="prod", llm="gpu", profiles_all=False, obs=False), ["logs"])
        self.assertEqual(code, 3)
        self.assertIn("docker/compose.prod.yml", recorded[0])

    def test_missing_docker_returns_127(self):
        with patch.object(compose.subprocess, "run", side_effect=FileNotFoundError("docker")), contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(compose.run(Namespace(scenario="base", llm="", profiles_all=False, obs=False), ["up"]), 127)


class CheckTests(unittest.TestCase):
    def test_conforming_scenarios_pass(self):
        def render(scenario, llm):
            dependency = {compose.LLM_SERVER[llm]: "service_healthy"} if llm else None
            return 0, model(dependency, scenario == "local-wiremock")

        with patch.object(compose, "render", render), contextlib.redirect_stdout(io.StringIO()) as output:
            self.assertEqual(compose.check(), 0)
        self.assertIn("COMPOSE OK", output.getvalue())

    def test_wrong_dependency_fails(self):
        with patch.object(compose, "render", lambda scenario, llm: (0, model({"llama-server-cpu": "service_healthy"}, scenario == "local-wiremock"))), contextlib.redirect_stderr(io.StringIO()) as error:
            self.assertEqual(compose.check(), 1)
        self.assertIn("scenario=base llm=none", error.getvalue())

    def test_unpinned_image_fails(self):
        broken = model()
        broken["services"][compose.BOT]["image"] = "ghcr.io/ai-warevo/smlq_sfw:latest"
        with patch.object(compose, "render", lambda scenario, llm: (0, broken)), contextlib.redirect_stderr(io.StringIO()) as error:
            self.assertEqual(compose.check(), 1)
        self.assertIn("is not pinned", error.getvalue())


class MakeTargetTests(unittest.TestCase):
    def argv_of(self, target, *variables):
        output = subprocess.run(["make", "--no-print-directory", "-n", target, *variables], stdout=subprocess.PIPE,
                                encoding="utf-8", cwd=compose.ROOT, check=True).stdout
        recipe = [line for line in output.splitlines() if "scripts/compose.py" in line]
        self.assertEqual(len(recipe), 1, output)
        return shlex.split(recipe[0])

    def test_local_target_is_namespaced(self):
        self.assertIn("--scenario=local", self.argv_of("local-docker-up"))

    def test_wiremock_target_is_namespaced(self):
        argv = self.argv_of("local-wiremock-up")
        self.assertIn("--scenario=local-wiremock", argv)
        self.assertIn("--llm=integration", argv)

    def test_prod_target_is_namespaced(self):
        self.assertIn("--scenario=prod", self.argv_of("prod-up"))

    def test_ci_check_target_is_namespaced(self):
        output = subprocess.run(["make", "-n", "ci-docker-check"], stdout=subprocess.PIPE, encoding="utf-8", cwd=compose.ROOT, check=True).stdout
        self.assertIn("scripts/compose.py check", output)


class MakefileTests(unittest.TestCase):
    INPUTS = {"CTEST_ARGS", "DOMAIN", "OS"}

    @staticmethod
    def defined_in_database():
        database = subprocess.run(["make", "-pn"], stdout=subprocess.PIPE, encoding="utf-8", cwd=compose.ROOT, check=True).stdout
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

    def test_every_referenced_variable_is_defined(self):
        makefile = (compose.ROOT / "Makefile").read_text(encoding="utf-8")
        referenced = set(re.findall(r"\$\(([A-Z][A-Z0-9_]*)\)", makefile))
        self.assertEqual(sorted(referenced - self.defined_in_database() - self.INPUTS), [])

    def test_input_allowlist_contains_only_undefined_variables(self):
        self.assertEqual(sorted(self.INPUTS & self.defined_in_database()), [])


if __name__ == "__main__":
    unittest.main()
