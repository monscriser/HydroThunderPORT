"""Tests for validate.py. Run:  python -m unittest -v test_validate   (from this folder)

Set RECOMPLAUNCHER_SCHEMA to the official schema file to include the schema tests;
without it they are skipped and reported as skipped (not as passed).
"""
import copy
import json
import os
import unittest
from pathlib import Path

import validate

HERE = Path(__file__).resolve().parent
SCHEMA = os.environ.get("RECOMPLAUNCHER_SCHEMA")
HAVE_SCHEMA = bool(SCHEMA) and Path(SCHEMA).is_file()
MANIFEST = json.loads((HERE / "recomplauncher.json").read_text(encoding="utf-8"))
SOURCES = validate.Sources(validate.DEFAULT_REPO)


def cross(manifest):
    report = validate.Report()
    validate.check_rules(manifest, report)
    validate.cross_check(manifest, SOURCES, report)
    return report


def has(report, text):
    return any(text in e for e in report.errors)


class SourcesExist(unittest.TestCase):
    def test_repo_facts_found(self):
        self.assertTrue(SOURCES.ok())
        self.assertIn("ht_direct_launch", SOURCES.cvars)
        self.assertIn("hydrothunder.exe", SOURCES.package_exes)


class ShippedManifest(unittest.TestCase):
    def test_cross_check_clean(self):
        self.assertEqual(cross(MANIFEST).errors, [])

    @unittest.skipUnless(HAVE_SCHEMA, "RECOMPLAUNCHER_SCHEMA not set")
    def test_schema_clean(self):
        report = validate.validate(HERE / "recomplauncher.json", SCHEMA)
        self.assertEqual(report.errors, [])

    def test_declares_what_the_importer_supports(self):
        self.assertEqual([i["id"] for i in MANIFEST["inputs"]], ["game", "update", "dlc"])
        self.assertTrue(MANIFEST["inputs"][2]["optional"])
        self.assertFalse(MANIFEST["inputs"][0].get("optional"))
        self.assertFalse(MANIFEST["inputs"][1].get("optional"))


class NegativeCases(unittest.TestCase):
    def test_unknown_executable(self):
        m = copy.deepcopy(MANIFEST)
        m["start"]["program"] = ["NaoExiste.exe"]
        self.assertTrue(has(cross(m), "not a Windows executable"))

    def test_unknown_argument(self):
        m = copy.deepcopy(MANIFEST)
        m["start"]["args"] = ["--ht_inventado=true"]
        self.assertTrue(has(cross(m), "no REXCVAR_DEFINE for 'ht_inventado'"))

    def test_bool_argument_needs_true_false(self):
        m = copy.deepcopy(MANIFEST)
        m["start"]["args"] = ["--ht_direct_launch=1"]
        self.assertTrue(has(cross(m), "is boolean"))

    def test_unknown_env(self):
        m = copy.deepcopy(MANIFEST)
        m["start"]["env"] = {"HT_NAO_LIDO": "1"}
        self.assertTrue(has(cross(m), "never reads this variable"))

    def test_known_env_ok(self):
        m = copy.deepcopy(MANIFEST)
        m["start"]["env"] = {"HT_SETTINGS_ROOT": "{data}/settings"}
        self.assertEqual(cross(m).errors, [])

    def test_unused_input(self):
        m = copy.deepcopy(MANIFEST)
        m["inputs"].append({"id": "extra", "label": "x", "formats": [{"type": "file"}]})
        self.assertTrue(has(cross(m), "input 'extra' is asked"))

    def test_input_without_declaration(self):
        m = copy.deepcopy(MANIFEST)
        m["start"]["args"] = ["--ht_direct_launch=true", "{input:fantasma}"]
        self.assertTrue(has(cross(m), "no matching input"))

    def test_optional_input_split_flag(self):
        m = copy.deepcopy(MANIFEST)
        m["prepare"]["args"] = ["--game={input:game}", "--update={input:update}", "--dlc", "{input:dlc}"]
        self.assertTrue(has(cross(m), "must be ONE argument"))

    def test_readonly_path_in_args(self):
        m = copy.deepcopy(MANIFEST)
        m["start"]["args"] = ["--ht_direct_launch=true", "{appdata}/HydroThunderRecompiled"]
        self.assertTrue(has(cross(m), "read-only"))

    def test_duplicate_input_ids(self):
        m = copy.deepcopy(MANIFEST)
        m["inputs"].append(copy.deepcopy(m["inputs"][0]))
        self.assertTrue(has(cross(m), "duplicate input id"))

    def test_saves_outside_install_and_data(self):
        m = copy.deepcopy(MANIFEST)
        m["saves"] = ["C:/Users/x/AppData/Roaming/HydroThunderRecompiled"]
        self.assertTrue(has(cross(m), "must start with"))

    def test_importer_flag_that_does_not_exist(self):
        m = copy.deepcopy(MANIFEST)
        m["prepare"]["args"][3] = "--dlc2={input:dlc}"
        self.assertTrue(has(cross(m), "no flag --dlc2"))

    def test_saves_unknown_profile(self):
        m = copy.deepcopy(MANIFEST)
        m["saves"] = ["{data}/library/user_data/B13EBABEBABE0000"]
        self.assertTrue(has(cross(m), "profile id not in"))

    def test_saves_wrong_folder(self):
        m = copy.deepcopy(MANIFEST)
        m["saves"] = ["{data}/saves"]
        self.assertTrue(has(cross(m), "expected {data}/library/user_data"))

    def test_done_file_not_checked_by_the_game(self):
        m = copy.deepcopy(MANIFEST)
        m["prepare"]["done"] = ["{data}/library/game_data/outro.bin"]
        self.assertTrue(has(cross(m), "ReadyForLaunch checks"))

    def test_library_somewhere_else(self):
        m = copy.deepcopy(MANIFEST)
        m["prepare"]["args"][0] = "--library={data}/outra"
        self.assertTrue(has(cross(m), "only looks in {data}/library"))

    def test_data_layout_needs_app_support(self):
        fake = validate.Sources(validate.DEFAULT_REPO)
        fake.getenvs = fake.getenvs - {"RECOMPLAUNCHER_DATA"}
        r = validate.Report()
        validate.check_data_layout(MANIFEST, fake, r)
        self.assertTrue(has(r, "never reads RECOMPLAUNCHER_DATA"))

    def setting(self, change):
        m = copy.deepcopy(MANIFEST)
        change(m, {s["id"]: s for s in m["settings"]})
        return cross(m)

    def test_settings_problems(self):
        self.assertTrue(has(self.setting(lambda m, s: s["logs"]["choices"][0]["set"].update(ht_write_logs="1")), "is true or false"))
        self.assertTrue(has(self.setting(lambda m, s: s["logs"]["choices"][0].update(set={"inventado": "true"})), "does not save 'inventado'"))
        self.assertTrue(has(self.setting(lambda m, s: s["output"]["choices"][0]["set"].pop("window_height")), "same keys"))
        self.assertTrue(has(self.setting(lambda m, s: s["logs"].pop("defaults")), "defaults must name"))
        self.assertTrue(has(self.setting(lambda m, s: s["logs"].update(id="output")), "duplicate id"))
        self.assertTrue(has(self.setting(lambda m, s: m["config"][0]["file"][0].update(path="{install}/data/hydrothunder.toml")), "config must be"))

    @unittest.skipUnless(HAVE_SCHEMA, "RECOMPLAUNCHER_SCHEMA not set")
    def test_schema_rejects_invented_field(self):
        schema = json.loads(Path(SCHEMA).read_text(encoding="utf-8"))
        m = copy.deepcopy(MANIFEST)
        m["campo_inventado"] = True
        r = validate.Report()
        validate.check_schema(m, schema, r)
        self.assertTrue(has(r, "campo_inventado"))

    @unittest.skipUnless(HAVE_SCHEMA, "RECOMPLAUNCHER_SCHEMA not set")
    def test_schema_rejects_wrong_format_and_missing_program(self):
        schema = json.loads(Path(SCHEMA).read_text(encoding="utf-8"))
        m = copy.deepcopy(MANIFEST)
        m["format"] = 2
        del m["start"]["program"]
        r = validate.Report()
        validate.check_schema(m, schema, r)
        self.assertTrue(has(r, "format"))
        self.assertTrue(has(r, "program"))


class CommandLine(unittest.TestCase):
    def test_missing_manifest_returns_2(self):
        self.assertEqual(validate.main([str(HERE / "nao-existe.json")]), 2)

    def test_missing_schema_returns_2(self):
        self.assertEqual(validate.main(["--schema", str(HERE / "nao-existe.schema.json")]), 2)

    def test_clean_run_returns_0(self):
        args = ["--quiet"] + (["--schema", SCHEMA] if HAVE_SCHEMA else [])
        self.assertEqual(validate.main(args), 0)

    def test_bad_manifest_returns_1(self):
        import tempfile
        bad = copy.deepcopy(MANIFEST)
        bad["start"]["args"] = ["--ht_inventado=true"]
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "bad.json"
            path.write_text(json.dumps(bad), encoding="utf-8")
            self.assertEqual(validate.main([str(path), "--quiet"]), 1)


if __name__ == "__main__":
    unittest.main()
