import datetime
import json
import os
import shutil
import tempfile
import unittest

import support_report

TODAY = datetime.date(2026, 11, 13)
HERE = os.path.dirname(os.path.abspath(__file__))


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(data, handle)


def case(case_id, status="passed", **flags):
    return dict({"id": case_id, "status": status}, **flags)


class LayerFixture:
    """A base layer and an extension in a temp dir."""

    def __init__(self, test):
        self.root = tempfile.mkdtemp()
        test.addCleanup(shutil.rmtree, self.root)
        self.base_config = os.path.join(self.root, "base", "config.json")
        self.ext_config = os.path.join(self.root, "ext", "config.json")

    def base(self, features, web_cases, rules=None, generated_at=None):
        write(os.path.join(self.root, "base", "features.json"), {"features": features})
        web_results = {"cases": web_cases}
        if generated_at:
            web_results["generatedAt"] = generated_at
        write(os.path.join(self.root, "base", "results", "web.json"), web_results)
        config = {
            "manifest": "features.json",
            "results": {"web": "results/web.json"},
            "assumed": {"ios": "supported", "android": "supported"},
            "output": {"page": "out.md"},
            "rules": rules or {"tickets": "public-url-only", "stale_after_days": 90},
        }
        write(self.base_config, config)

    def extension(self, manifest, results=None):
        write(os.path.join(self.root, "ext", "features.json"), manifest)
        config = {
            "extends": "../base/config.json",
            "manifest": "features.json",
            "results": {},
            "output": {"page": "out.md"},
            "rules": {"tickets": "any"},
        }
        if results is not None:
            write(os.path.join(self.root, "ext", "results", "web.json"), {"cases": results})
            config["results"] = {"web": "results/web.json"}
        write(self.ext_config, config)


def feature(fid, cases=(), **extra):
    return dict({"id": fid, "group": "G", "name": fid, "cases": list(cases)}, **extra)


class DerivationTest(unittest.TestCase):
    def derive(self, results):
        by_id = {c["id"]: c for c in results}
        return support_report.derive_from_cases(list(by_id), by_id)

    def test_all_pass_is_supported(self):
        self.assertEqual(self.derive([case("a"), case("b")])["status"], "supported")

    def test_all_expected_failures_is_unsupported(self):
        self.assertEqual(self.derive([case("a", "failed", expectedFailure=True)])["status"], "unsupported")

    def test_mixed_pass_and_expected_failure_is_partial(self):
        self.assertEqual(self.derive([case("a"), case("b", "failed", expectedFailure=True)])["status"], "partial")

    def test_unexpected_failure_is_a_regression(self):
        derived = self.derive([case("a"), case("b", "failed")])
        self.assertEqual(derived["status"], "partial")
        self.assertTrue(derived["regression"])

    def test_hand_set_entry_still_shows_a_regression_from_its_cases(self):
        entry = {"status": "partial", "evidence": "e", "as_of": "2026-11-13"}
        results = {"web": {"a": case("a", "failed")}}
        status = support_report.effective_platform_status(feature("one", ["a"], platforms={"web": entry}), "web", results, {})
        self.assertEqual(status["status"], "partial")
        self.assertTrue(status["regression"])

    def test_override_silences_a_regression(self):
        entry = {"status": "unsupported", "evidence": "e", "as_of": "2026-11-13", "overridden": True}
        results = {"web": {"a": case("a", "failed")}}
        status = support_report.effective_platform_status(feature("one", ["a"], platforms={"web": entry}), "web", results, {})
        self.assertNotIn("regression", status)

    def test_skipped_only_is_not_applicable(self):
        self.assertEqual(self.derive([case("a", "failed", skipped=True)])["status"], "not-applicable")

    def test_no_results_is_none(self):
        self.assertIsNone(support_report.derive_from_cases(["a"], {}))


class ReportTest(unittest.TestCase):
    def run_report(self, config, check=False):
        return support_report.run(config, TODAY, check)

    def test_unmapped_suite_case_is_an_error(self):
        fx = LayerFixture(self)
        fx.base([feature("one", ["a"])], [case("a"), case("orphan")])
        errors, _ = self.run_report(fx.base_config)
        self.assertTrue(any("orphan" in e for e in errors))

    def test_case_missing_from_suite_is_an_error(self):
        fx = LayerFixture(self)
        fx.base([feature("one", ["a", "gone"])], [case("a")])
        errors, _ = self.run_report(fx.base_config)
        self.assertTrue(any("gone" in e for e in errors))

    def test_public_layer_rejects_issue_keys_and_non_public_hosts(self):
        fx = LayerFixture(self)
        fx.base(
            [
                feature("one", ["a"], note="see ABC-6493"),
                feature("two", note="https://tracker.private.example/x"),
                feature("three", note="https://github.com/o/r/issues/1 and https://docs.github.com/y"),
            ],
            [case("a")],
        )
        errors, _ = self.run_report(fx.base_config)
        self.assertTrue(any("ABC-6493" in e for e in errors))
        self.assertTrue(any("tracker.private.example" in e for e in errors))
        self.assertFalse(any("github.com" in e for e in errors))

    def test_hand_set_status_needs_evidence_and_date(self):
        fx = LayerFixture(self)
        fx.base([feature("one", platforms={"web": {"status": "unsupported"}})], [])
        errors, _ = self.run_report(fx.base_config)
        self.assertTrue(any("evidence" in e for e in errors))

    def test_stale_status_warns(self):
        fx = LayerFixture(self)
        entry = {"status": "unsupported", "evidence": "x", "as_of": "2026-01-01", "ticket": "https://github.com/o/r/issues/1"}
        fx.base([feature("one", platforms={"web": entry})], [])
        errors, warnings = self.run_report(fx.base_config)
        self.assertEqual(errors, [])
        self.assertTrue(any("days old" in w for w in warnings))

    def test_unsupported_without_ticket_warns(self):
        fx = LayerFixture(self)
        entry = {"status": "unsupported", "evidence": "x", "as_of": "2026-11-01"}
        fx.base([feature("one", platforms={"web": entry})], [])
        _, warnings = self.run_report(fx.base_config)
        self.assertTrue(any("no ticket" in w for w in warnings))

    def test_ios_and_android_are_assumed_without_results(self):
        fx = LayerFixture(self)
        fx.base([feature("one", ["a"])], [case("a")])
        self.run_report(fx.base_config)
        page = support_report.read_text(os.path.join(fx.root, "base", "out.md"))
        self.assertIn("| ✅* | ✅* | ✅ |", page)


class LayeringTest(unittest.TestCase):
    def setUp(self):
        self.fx = LayerFixture(self)
        self.fx.base([feature("one", ["a"]), feature("two")], [case("a")])

    def test_extension_adds_features_and_annotates_without_changing_status(self):
        self.fx.extension(
            {
                "features": [feature("internal-one", platforms={"web": {"status": "partial", "evidence": "e", "as_of": "2026-11-13", "ticket": "https://jira.example/X-1"}})],
                "annotate": {"one": {"note": "internal note", "ticket": "https://jira.example/X-2"}},
            }
        )
        errors, _ = support_report.run(self.fx.ext_config, TODAY, False)
        self.assertEqual(errors, [])
        page = support_report.read_text(os.path.join(self.fx.root, "ext", "out.md"))
        self.assertIn("internal-one", page)
        self.assertIn("internal note", page)
        self.assertIn("| one | `a` | ✅* | ✅* | ✅ |", page)

    def test_duplicate_id_across_layers_is_an_error(self):
        self.fx.extension({"features": [feature("one")]})
        errors, _ = support_report.run(self.fx.ext_config, TODAY, False)
        self.assertTrue(any("duplicate feature id" in e for e in errors))

    def test_override_requires_a_reason_and_is_reported(self):
        override = {"platforms": {"web": {"status": "unsupported", "evidence": "e", "as_of": "2026-11-13", "ticket": "t"}}}
        self.fx.extension({"features": [], "override": {"one": dict(override)}})
        errors, _ = support_report.run(self.fx.ext_config, TODAY, False)
        self.assertTrue(any("no reason" in e for e in errors))
        self.fx.extension({"features": [], "override": {"one": dict(override, reason="host lacks it")}})
        errors, _ = support_report.run(self.fx.ext_config, TODAY, False)
        self.assertEqual(errors, [])
        page = support_report.read_text(os.path.join(self.fx.root, "ext", "out.md"))
        self.assertIn("Overrides of the base layer", page)
        self.assertIn("host lacks it", page)

    def test_bad_or_missing_status_is_an_error_not_a_crash(self):
        self.fx.extension({"features": [feature("ext", platforms={"web": {"evidence": "e", "as_of": "2026-11-13"}})]})
        errors, _ = support_report.run(self.fx.ext_config, TODAY, False)
        self.assertTrue(any("bad status None" in e for e in errors))
        override = {"reason": "r", "platforms": {"web": {"status": "broken"}, "tv": {"status": "supported"}}}
        self.fx.extension({"features": [], "override": {"one": override}})
        errors, _ = support_report.run(self.fx.ext_config, TODAY, False)
        self.assertTrue(any("bad status 'broken'" in e for e in errors))
        self.assertTrue(any("unknown platform 'tv'" in e for e in errors))

    def test_extension_cannot_delete_a_base_feature(self):
        self.fx.extension({"features": [], "remove": ["one"]})
        errors, _ = support_report.run(self.fx.ext_config, TODAY, False)
        self.assertTrue(any("delete base feature" in e for e in errors))

    def test_extension_suite_results_merge_with_base_results(self):
        self.fx.extension({"features": [feature("internal-one", ["b"])]}, results=[case("b", "failed", expectedFailure=True)])
        errors, _ = support_report.run(self.fx.ext_config, TODAY, False)
        self.assertEqual(errors, [])
        page = support_report.read_text(os.path.join(self.fx.root, "ext", "out.md"))
        self.assertIn("| internal-one | `b` | ✅* | ✅* | ❌ |", page)

    def test_annotation_of_unknown_feature_is_an_error(self):
        self.fx.extension({"features": [], "annotate": {"missing": {"note": "x"}}})
        errors, _ = support_report.run(self.fx.ext_config, TODAY, False)
        self.assertTrue(any("unknown feature" in e for e in errors))


class SourceLinksTest(unittest.TestCase):
    def setUp(self):
        self.fx = LayerFixture(self)
        self.fx.base([feature("one", ["a"]), feature("two", ["b"])], [case("a"), case("b")])
        self.write_source("base/src/cases.ts", ["export const CASES = [", "  {", "    id: 'a',", "  },", "  {", '    id: "b",', "  },", "];"])

    def write_source(self, relative, lines):
        path = os.path.join(self.fx.root, relative)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as handle:
            handle.write("\n".join(lines) + "\n")

    def set_links(self, files, url="https://example.com/{path}#L{line}"):
        config = json.loads(support_report.read_text(self.fx.base_config))
        config["source_links"] = {"root": "..", "files": files, "url": url}
        write(self.fx.base_config, config)

    def page(self):
        return support_report.read_text(os.path.join(self.fx.root, "base", "out.md"))

    def test_cases_link_to_their_definition_line(self):
        self.set_links(["src/cases.ts"])
        errors, _ = support_report.run(self.fx.base_config, TODAY, False)
        self.assertEqual(errors, [])
        self.assertIn("[`a`](https://example.com/base/src/cases.ts#L3)", self.page())
        self.assertIn("[`b`](https://example.com/base/src/cases.ts#L6)", self.page())

    def test_case_without_a_definition_is_an_error(self):
        self.write_source("base/src/cases.ts", ["    id: 'a',"])
        self.set_links(["src/cases.ts"])
        errors, _ = support_report.run(self.fx.base_config, TODAY, False)
        self.assertTrue(any("'b'" in e and "no definition" in e for e in errors))

    def test_duplicate_definition_is_an_error(self):
        self.write_source("base/src/cases.ts", ["    id: 'a',", "    id: 'a',", "    id: 'b',"])
        self.set_links(["src/cases.ts"])
        errors, _ = support_report.run(self.fx.base_config, TODAY, False)
        self.assertTrue(any("defined more than once" in e for e in errors))

    def test_missing_source_file_is_an_error(self):
        self.set_links(["src/nope.ts"])
        errors, _ = support_report.run(self.fx.base_config, TODAY, False)
        self.assertTrue(any("not found" in e for e in errors))

    def test_no_source_links_config_leaves_plain_case_ids(self):
        errors, _ = support_report.run(self.fx.base_config, TODAY, False)
        self.assertEqual(errors, [])
        self.assertIn("| `a` |", self.page())

    def test_extension_can_point_base_cases_at_its_own_url(self):
        self.set_links(["src/cases.ts"])
        self.fx.extension({"features": []})
        config = json.loads(support_report.read_text(self.fx.ext_config))
        config["source_links"] = {"root": "../base", "files": ["../base/src/cases.ts"], "url": "https://internal.example/{path}#L{line}"}
        write(self.fx.ext_config, config)
        errors, _ = support_report.run(self.fx.ext_config, TODAY, False)
        self.assertEqual(errors, [])
        page = support_report.read_text(os.path.join(self.fx.root, "ext", "out.md"))
        self.assertIn("[`a`](https://internal.example/src/cases.ts#L3)", page)
        self.assertNotIn("example.com/base", page)


class CheckModeTest(unittest.TestCase):
    def test_check_fails_when_page_is_stale_and_passes_after_regeneration(self):
        fx = LayerFixture(self)
        fx.base([feature("one", ["a"])], [case("a")])
        errors, _ = support_report.run(fx.base_config, TODAY, True)
        self.assertTrue(any("out of date" in e for e in errors))
        support_report.run(fx.base_config, TODAY, False)
        errors, _ = support_report.run(fx.base_config, TODAY + datetime.timedelta(days=1), True)
        self.assertEqual(errors, [])

    def test_page_is_dated_by_its_results_not_the_run(self):
        fx = LayerFixture(self)
        fx.base([feature("one", ["a"])], [case("a")], generated_at="2026-11-02T18:12:20.843Z")
        support_report.run(fx.base_config, TODAY, False)
        page_path = os.path.join(fx.root, "base", "out.md")
        first = support_report.read_text(page_path)
        self.assertIn("Measured results: Web 2026-11-02.", first)
        self.assertNotIn(TODAY.isoformat(), first)
        support_report.run(fx.base_config, TODAY + datetime.timedelta(days=30), False)
        self.assertEqual(support_report.read_text(page_path), first)

    def test_new_results_date_makes_the_page_out_of_date(self):
        fx = LayerFixture(self)
        fx.base([feature("one", ["a"])], [case("a")], generated_at="2026-11-02T00:00:00Z")
        support_report.run(fx.base_config, TODAY, False)
        fx.base([feature("one", ["a"])], [case("a")], generated_at="2026-11-09T00:00:00Z")
        errors, _ = support_report.run(fx.base_config, TODAY, True)
        self.assertTrue(any("out of date" in e for e in errors))

    def test_results_without_a_date_say_so(self):
        fx = LayerFixture(self)
        fx.base([feature("one", ["a"])], [case("a")])
        support_report.run(fx.base_config, TODAY, False)
        self.assertIn("No measured results yet.", support_report.read_text(os.path.join(fx.root, "base", "out.md")))


class OpenSourceLayerTest(unittest.TestCase):
    def test_runs_alone_with_only_the_open_source_tree(self):
        root = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, root)
        # The layer needs the suite sources it links to, so copy the whole integration_test app.
        shutil.copytree(os.path.dirname(HERE), os.path.join(root, "apps", "integration_test"), ignore=shutil.ignore_patterns("__pycache__"))
        config = os.path.join(root, "apps", "integration_test", "feature_support", "config.json")
        self.assertNotIn("extends", json.loads(support_report.read_text(config)))
        errors, _ = support_report.run(config, TODAY, False)
        self.assertEqual(errors, [])

    def test_committed_page_is_current(self):
        errors, _ = support_report.run(os.path.join(HERE, "config.json"), TODAY, True)
        self.assertEqual(errors, [])


if __name__ == "__main__":
    unittest.main()
