"""Regression checks for scripts/docs_check.py: the split index, the one-way rule and the link facts.

Each case builds a throwaway repository — a README, an AGENTS.md router, human and agent pages, a tiny mk/ module —
and runs the script against it, asserting on what it did: the exit code, the summary, and the message naming the
offending path. Never a copy of the script's logic.
"""

import contextlib
import importlib.util
import io
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).parents[1] / "docs_check.py"
SPEC = importlib.util.spec_from_file_location("docs_check", SCRIPT)
docs_check = importlib.util.module_from_spec(SPEC)
assert SPEC.loader is not None
SPEC.loader.exec_module(docs_check)

# A scenario page case in the full grammar; `run_catalog` swaps it for a broken variant per test.
CASE = """### E2E-T-01 — the husband's message is answered
- **Tag:** [auto-e2e] · drive=graph
- **Setup:** `husband_user_id=1`; the fake TDLib client has named him
- **Action:** the fake delivers a text message from the husband
- **Assert:**
  - reply: one send on the bus
  - metrics: `tg_messages_received_total{status="accepted"}` == 1
"""


class DocsCheckTests(unittest.TestCase):
    def run_check(self, files: dict[str, str]) -> tuple[int, str, str]:
        """Run the script against a temporary repository made of `files`; the exit code, stdout, stderr."""
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name, text in files.items():
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(text, encoding="utf-8")
            out, err = io.StringIO(), io.StringIO()
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                code = docs_check.main(root)
        return code, out.getvalue(), err.getvalue()

    def test_a_page_readme_does_not_link_is_a_finding(self) -> None:
        code, _, err = self.run_check({"README.md": "# Docs\n", "docs/x.md": "# X\n"})
        self.assertEqual(code, 1)
        self.assertIn("docs/x.md:1: not linked from README.md", err)

    def test_an_agent_page_agents_md_does_not_link_is_a_finding(self) -> None:
        code, _, err = self.run_check({
            "README.md": "# Docs\n",
            "AGENTS.md": "# Agents\n",
            "docs/skills/X.md": "# X\n",
        })
        self.assertEqual(code, 1)
        self.assertIn("docs/skills/X.md:1: not linked from AGENTS.md", err)

    def test_a_human_page_naming_agents_md_is_a_finding(self) -> None:
        code, _, err = self.run_check({
            "README.md": "# Docs\n\nSee [rules](AGENTS.md).\n",
            "AGENTS.md": "# Agents\n",
        })
        self.assertEqual(code, 1)
        self.assertIn("README.md:3: mentions an agent-only document (AGENTS.md)", err)

    def test_a_human_page_linking_the_agent_tree_relatively_is_a_finding(self) -> None:
        """`skills/Y.md` carries no banned name; the resolved target is what makes it a leak."""
        code, _, err = self.run_check({
            "README.md": "[x](docs/x.md)\n",
            "AGENTS.md": "[y](docs/skills/Y.md)\n",
            "docs/x.md": "# X\n\n[s](skills/Y.md)\n",
            "docs/skills/Y.md": "# Y\n",
        })
        self.assertEqual(code, 1)
        self.assertIn("docs/x.md:3: links to an agent-only document: skills/Y.md", err)

    def test_a_human_page_naming_the_agent_tree_in_prose_is_a_finding(self) -> None:
        code, _, err = self.run_check({
            "README.md": "[x](docs/x.md)\n",
            "AGENTS.md": "# Agents\n",
            "docs/x.md": "# X\n\nSee docs/ai-agents/ for the guardrails.\n",
        })
        self.assertEqual(code, 1)
        self.assertIn("docs/x.md:3: mentions an agent-only document (docs/ai-agents/)", err)

    def test_security_md_is_scanned(self) -> None:
        code, _, err = self.run_check({
            "README.md": "# Docs\n",
            "AGENTS.md": "# Agents\n",
            "SECURITY.md": "See [rules](AGENTS.md).\n",
        })
        self.assertEqual(code, 1)
        self.assertIn("SECURITY.md:1: mentions an agent-only document (AGENTS.md)", err)

    def test_an_agent_page_may_link_a_human_page(self) -> None:
        code, out, err = self.run_check({
            "README.md": "[x](docs/x.md)\n",
            "AGENTS.md": "[s](docs/skills/S.md)\n",
            "docs/x.md": "# X\n",
            "docs/skills/S.md": "# S\n\nSee [X](../x.md).\n",
        })
        self.assertEqual((code, err), (0, ""))
        self.assertEqual(out, "docs-check: 1 human pages, 1 agent pages, 0 targets, every link resolves\n")

    def test_a_broken_link_in_an_agent_page_is_a_finding(self) -> None:
        code, _, err = self.run_check({
            "README.md": "# Docs\n",
            "AGENTS.md": "[s](docs/skills/S.md)\n",
            "docs/skills/S.md": "# S\n\n[g](missing.md)\n",
        })
        self.assertEqual(code, 1)
        self.assertIn("docs/skills/S.md:3: link missing.md: no such file", err)

    def test_agents_md_over_the_router_ceiling_is_a_finding(self) -> None:
        agents = "\n".join(["# Agents"] + [""] * 131)
        code, _, err = self.run_check({"README.md": "# Docs\n", "AGENTS.md": agents})
        self.assertEqual(code, 1)
        self.assertIn("over the 130-line router ceiling", err)

    def test_changelog_is_not_scanned(self) -> None:
        """Generated by the release workflow, so its history cannot be rewritten."""
        code, _, err = self.run_check({
            "README.md": "# Docs\n",
            "AGENTS.md": "# Agents\n",
            "CHANGELOG.md": "AGENTS.md and docs/skills/ and docs/ai-agents/\n",
        })
        self.assertEqual((code, err), (0, ""))

    def test_an_undocumented_target_is_a_finding(self) -> None:
        """`make local-other` mentions another target: a mention of a longer name must not document this one."""
        code, _, err = self.run_check({
            "README.md": "[x](docs/index.md)\n",
            "AGENTS.md": "# Agents\n",
            "docs/index.md": "# Index\n\n`make local-other` is somewhere else.\n",
            "mk/x.mk": ".PHONY: local-thing\n\nlocal-thing:\n\t@echo hi\n",
        })
        self.assertEqual(code, 1)
        self.assertIn("mk/x.mk:3: target local-thing is named in no docs page", err)

    def test_a_missing_link_target_is_a_finding(self) -> None:
        code, _, err = self.run_check({
            "README.md": "[x](docs/index.md)\n",
            "AGENTS.md": "# Agents\n",
            "docs/index.md": "# Index\n\n[l](missing.md)\n",
        })
        self.assertEqual(code, 1)
        self.assertIn("docs/index.md:3: link missing.md: no such file", err)

    def test_a_missing_anchor_is_a_finding(self) -> None:
        code, _, err = self.run_check({
            "README.md": "[x](docs/index.md)\n",
            "AGENTS.md": "# Agents\n",
            "docs/index.md": "# Index\n\n[l](DEVELOPMENT.md#no-such-heading)\n",
            "docs/DEVELOPMENT.md": "# Development\n\n## Build loop\n",
        })
        self.assertEqual(code, 1)
        self.assertIn("docs/index.md:3: link DEVELOPMENT.md#no-such-heading: no such heading in DEVELOPMENT.md", err)

    def test_a_clean_tree_passes_with_the_summary(self) -> None:
        code, out, err = self.run_check({
            "README.md": "[i](docs/index.md) and [d](docs/DEVELOPMENT.md)\n",
            "AGENTS.md": "# Agents\n\n[t](docs/skills/TASK.md)\n",
            "docs/index.md": "# Index\n\nSee [Development](DEVELOPMENT.md#build-loop) and `make local-thing`.\n",
            "docs/DEVELOPMENT.md": "# Development\n\n## Build loop\n",
            "docs/skills/TASK.md": "# Task\n",
            "mk/x.mk": "local-thing:\n\t@echo hi\n",
        })
        self.assertEqual((code, err), (0, ""))
        self.assertEqual(out, "docs-check: 2 human pages, 1 agent pages, 1 targets, every link resolves\n")

    def test_a_link_quoted_in_backticks_is_not_checked(self) -> None:
        """The backlog tasks quote links a future change writes; Doxyfile excludes them for the same reason."""
        code, _, err = self.run_check({
            "README.md": "[x](docs/index.md)\n",
            "AGENTS.md": "# Agents\n",
            "docs/index.md": "# Index\n\nA page gains `[Debt](docs/DEBT.md)` later.\n",
        })
        self.assertEqual(code, 0, err)

    # ── The E2E catalog: its own index, the human-page rules, and the case grammar ──

    def catalog(self, page: str) -> dict[str, str]:
        """A three-level catalog: README, the scenario index, and one scenario page holding `page`."""
        return {
            "README.md": "[e](docs/E2E_SCENARIOS.md)\n",
            "AGENTS.md": "# Agents\n",
            "docs/E2E_SCENARIOS.md": "# E2E scenarios\n\n[x](e2e/x.md)\n",
            "docs/e2e/x.md": "# X\n\n" + page,
        }

    def test_a_clean_catalog_passes(self) -> None:
        """A scenario page is a human page but is indexed from `docs/E2E_SCENARIOS.md`, and is not counted as one."""
        code, out, err = self.run_check(self.catalog(CASE))
        self.assertEqual((code, err), (0, ""), err)
        self.assertEqual(out, "docs-check: 1 human pages, 0 agent pages, 0 targets, every link resolves\n")

    def test_a_scenario_page_the_index_does_not_link_is_a_finding(self) -> None:
        files = self.catalog(CASE)
        files["docs/e2e/y.md"] = CASE
        code, _, err = self.run_check(files)
        self.assertEqual(code, 1)
        self.assertIn("docs/e2e/y.md:1: not linked from docs/E2E_SCENARIOS.md", err)

    def test_a_scenario_page_without_its_index_is_a_finding(self) -> None:
        files = self.catalog(CASE)
        del files["docs/E2E_SCENARIOS.md"]
        code, _, err = self.run_check(files)
        self.assertEqual(code, 1)
        self.assertIn("docs/E2E_SCENARIOS.md:1: docs/E2E_SCENARIOS.md is missing while docs/e2e/ has pages", err)

    def test_a_scenario_page_over_its_ceiling_is_a_finding(self) -> None:
        code, _, err = self.run_check(self.catalog(CASE + "\n" + "filler\n" * 200))
        self.assertEqual(code, 1)
        self.assertIn("docs/e2e/x.md:201: 210 lines, over the 200-line scenario ceiling", err)

    def test_a_scenario_page_naming_an_agent_document_is_a_finding(self) -> None:
        code, _, err = self.run_check(self.catalog(CASE + "\nSee docs/ai-agents/ for the guardrails.\n"))
        self.assertEqual(code, 1)
        self.assertIn("docs/e2e/x.md:11: mentions an agent-only document (docs/ai-agents/)", err)

    def test_a_broken_link_in_a_scenario_page_is_a_finding(self) -> None:
        code, _, err = self.run_check(self.catalog(CASE + "\nSee [D](../NOPE.md).\n"))
        self.assertEqual(code, 1)
        self.assertIn("docs/e2e/x.md:11: link ../NOPE.md: no such file", err)

    def test_a_case_without_its_fields_is_a_finding(self) -> None:
        broken = CASE.replace("- **Setup:** `husband_user_id=1`; the fake TDLib client has named him\n", "")
        code, _, err = self.run_check(self.catalog(broken))
        self.assertEqual(code, 1)
        self.assertIn("docs/e2e/x.md:3: E2E-T-01: setup is missing", err)

    def test_a_case_that_asserts_nothing_is_a_finding(self) -> None:
        broken = CASE.replace("""- **Assert:**
  - reply: one send on the bus
  - metrics: `tg_messages_received_total{status="accepted"}` == 1
""", "- **Assert:** prose, no signal\n")
        code, _, err = self.run_check(self.catalog(broken))
        self.assertEqual(code, 1)
        self.assertIn("docs/e2e/x.md:3: E2E-T-01: asserts no machine-checkable surface", err)

    def test_an_unknown_assertion_surface_is_a_finding(self) -> None:
        broken = CASE.replace("  - metrics: `tg_messages_received_total{status=\"accepted\"}` == 1\n",
                              "  - vibes: the reply feels in character\n")
        code, _, err = self.run_check(self.catalog(broken))
        self.assertEqual(code, 1)
        self.assertIn("docs/e2e/x.md:9: E2E-T-01: unknown assertion surface: vibes", err)

    def test_a_live_case_naming_no_automation_block_is_a_finding(self) -> None:
        broken = CASE.replace("- **Tag:** [auto-e2e] · drive=graph",
                              "- **Tag:** [manual-live] · drive=telegram-live")
        code, _, err = self.run_check(self.catalog(broken))
        self.assertEqual(code, 1)
        self.assertIn("docs/e2e/x.md:3: E2E-T-01: [manual-live] names no auto-blocked seam", err)

    def test_a_case_heading_that_is_not_an_id_is_a_finding(self) -> None:
        broken = CASE.replace("### E2E-T-01 — the husband's message is answered", "### The husband is answered")
        code, _, err = self.run_check(self.catalog(broken))
        self.assertEqual(code, 1)
        self.assertIn("docs/e2e/x.md:3: case heading is not '### E2E-<KIND>-<NN> — title'", err)

    def test_a_tag_that_is_neither_class_is_a_finding(self) -> None:
        broken = CASE.replace("- **Tag:** [auto-e2e] · drive=graph", "- **Tag:** [todo] · drive=graph")
        code, _, err = self.run_check(self.catalog(broken))
        self.assertEqual(code, 1)
        self.assertIn("docs/e2e/x.md:3: E2E-T-01: tag is neither [auto-e2e] nor [manual-live]", err)


if __name__ == "__main__":
    unittest.main()
