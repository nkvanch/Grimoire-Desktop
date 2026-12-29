"""Tests for check.py: each builds a tiny source tree and checks what the architecture check says about it.

  python -m unittest discover -s tools/architecture
"""
import atexit
import json
import os
import re
import shutil
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check  # noqa: E402

CONFIG = {
    "ranks": {"L1": 1, "L2": 2, "L3": 3, "L4": 4, "APP": 5},
    "areas": [
        {"pattern": "tests/*", "layer": "TEST"},
        {"pattern": "core/kernel/*", "layer": "L1"},
        {"pattern": "core/mech/*", "layer": "L2"},
        {"pattern": "core/proto/*", "layer": "PROTO"},
        {"pattern": "core/rules/*", "layer": "L3"},
        {"pattern": "app/*", "layer": "APP"},
        {"pattern": "ui/*", "layer": "APP"},
    ],
    "isolatedLayers": {"PROTO": {"allowedIncluders": ["app/main.cpp"]}},
    "folderLayers": {"core/kernel": ["L1", "APP"]},
    "kernelForbiddenTerms": {"patterns": ["dnd5e", "hitDie", "\"(str|dex)\""]},
    "coreForbiddenIncludes": {"files": "core/*", "regex": r"^[ \t]*#[ \t]*include[ \t]*<Q[A-Za-z]+>"},
    "uiForbiddenPatterns": {"files": "ui/qml/*", "patterns": [
        {"id": "ability-modifier-formula", "regex": r"Math\.floor\(\s*\(\s*[\w.\[\]]+\s*-\s*10\s*\)\s*/\s*2\s*\)"},
        {"id": "point-buy-cost-logic", "regex": r"pointBuy\.costs|\bcostOf\b"},
        {"id": "ability-modifier-in-the-view-model", "files": "ui/*.cpp", "regex": r"std::floor\(\s*\(\s*\w+\s*-\s*10\s*\)\s*/\s*2"},
        {"id": "file-outside-storage", "files": "core/*", "except": "core/kernel/store/*", "regex": r"\bstd::[io]?fstream\b"},
    ]},
}


class Tree:
    def __init__(self):
        self.root = tempfile.mkdtemp()
        atexit.register(shutil.rmtree, self.root, True)

    def write(self, rel, text):
        path = os.path.join(self.root, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)

    def violations(self):
        return check.scan(self.root, CONFIG)


class PlacementTests(unittest.TestCase):
    def test_a_ruleset_folder_and_the_kernel_folder_each_hold_their_own(self):
        t = Tree()
        t.write("core/kernel/Mine.h", "#pragma once\n")
        t.write("core/rules/Wrong.h", "#pragma once\n")
        t.write("core/kernel/Wrong2.h", "#pragma once\n")
        t.write("core/proto/Entity.h", "#pragma once\n")
        self.assertEqual(t.violations(), [])   # the L3 file sits in the rules folder, the kernel folder holds L1

    def test_the_kernel_folder_may_not_hold_a_higher_layer(self):
        cfg = dict(CONFIG)
        cfg["areas"] = [{"pattern": "core/kernel/Dnd*", "layer": "L3"}] + CONFIG["areas"]
        t = Tree()
        t.write("core/kernel/Dnd.h", "#pragma once\n")
        t.write("core/kernel/Plain.h", "#pragma once\n")
        found = check.scan(t.root, cfg)
        self.assertEqual([(v["kind"], v["file"], v["detail"]) for v in found], [("placement", "core/kernel/Dnd.h", "L3")])

    def test_an_application_file_is_allowed_in_the_kernel_folder_when_the_map_says_so(self):
        cfg = dict(CONFIG)
        cfg["areas"] = [{"pattern": "core/kernel/App*", "layer": "APP"}] + CONFIG["areas"]
        t = Tree()
        t.write("core/kernel/App.h", "#pragma once\n")
        self.assertEqual(check.scan(t.root, cfg), [])


class ClassificationTests(unittest.TestCase):
    CFG = dict(CONFIG)

    def cfg(self, listed):
        cfg = dict(CONFIG)
        cfg["rulesClassification"] = {"filesGlob": "core/rules/*", "files": {"core/rules/Rest.h": listed}}
        return cfg

    def scan(self, header, listed):
        t = Tree()
        t.write("core/rules/Rest.h", header)
        return [(v["kind"], v["detail"]) for v in check.scan(t.root, self.cfg(listed))]

    def test_every_public_function_must_be_classified(self):
        header = "#pragma once\nint takeRest(int a);\nvoid reconcile(int b = 3);\n"
        self.assertEqual(self.scan(header, {"takeRest": "L3"}), [("classified", "unclassified: reconcile")])

    def test_an_entry_for_a_function_that_is_gone_is_stale(self):
        self.assertEqual(self.scan("#pragma once\nint takeRest(int a);\n", {"takeRest": "L3", "gone": "L2"}), [("classified", "stale: gone")])

    def test_a_layer_must_be_l1_l2_or_l3(self):
        self.assertEqual(self.scan("#pragma once\nint takeRest(int a);\n", {"takeRest": "L9"}), [("classified", "bad layer for takeRest")])

    def test_members_bodies_variables_and_overloads_are_not_extra_functions(self):
        header = (
            "#pragma once\n#include <string>\nnamespace grimoire {\n"
            "struct Spec { int level() const; std::string name; };\n"
            "enum class Kind { A, B };\n"
            "inline const char* const kNote = \"a (b)\";\n"
            "inline int twice(int x) { return x * 2; }\n"
            "int takeRest(int a);\nint takeRest(int a, int b);\n"
            "} // namespace grimoire\n")
        self.assertEqual(self.scan(header, {"takeRest": "L3", "twice": "L2"}), [])


class MechanicLayerTests(unittest.TestCase):
    def test_a_game_word_in_a_reusable_mechanic_is_a_violation(self):
        t = Tree()
        t.write("core/mech/Alloc.cpp", 'const char* x = "hitDie";\n')
        self.assertEqual([(v["kind"], v["detail"]) for v in t.violations()], [("term", "hitdie")])

    def test_a_reusable_mechanic_may_not_include_a_ruleset_file(self):
        t = Tree()
        t.write("core/rules/Rest.h", "#pragma once\n")
        t.write("core/mech/Alloc.cpp", '#include "../rules/Rest.h"\n')
        self.assertEqual([(v["kind"], v["from"], v["to"]) for v in t.violations()], [("direction", "L2", "L3")])

    def test_a_ruleset_may_use_a_reusable_mechanic_and_a_mechanic_the_kernel(self):
        t = Tree()
        t.write("core/kernel/Json.h", "#pragma once\n")
        t.write("core/mech/Alloc.h", '#include "../kernel/Json.h"\n')
        t.write("core/rules/Buy.cpp", '#include "../mech/Alloc.h"\n')
        self.assertEqual(t.violations(), [])


class UiMutationTests(unittest.TestCase):
    def cfg(self):
        cfg = dict(CONFIG)
        cfg["uiMutationRule"] = {"files": "ui/*.cpp", "except": "ui/tests/*", "headers": "core/rules/*.h",
                                 "directWrite": r"document_->entity\(\)(\[[^\]]+\])+\s*=[^=]"}
        return cfg

    def scan(self, vm_source, tests_source=None):
        t = Tree()
        t.write("core/rules/Rest.h", "#pragma once\nstruct CharacterDocument;\nvoid takeRest(CharacterDocument& character, int kind);\n"
                                     "int peek(const CharacterDocument& character);\n"
                                     "void tweak(OrderedJson& entity, int x);\n"
                                     "int simulate(const CharacterDocument& c, std::function<void(CharacterDocument&)> mutate);\n")
        t.write("ui/Vm.cpp", vm_source)
        if tests_source:
            t.write("ui/tests/VmTest.cpp", tests_source)
        return [(v["kind"], v["file"], v["detail"]) for v in check.scan(t.root, self.cfg())]

    def test_calling_a_mutator_on_the_open_document_is_a_violation(self):
        found = self.scan("void f() { takeRest(*document_, 1); }\n")
        self.assertEqual(found, [("ui-mutation", "ui/Vm.cpp", "takeRest")])

    def test_calling_a_mutator_on_the_entity_is_a_violation(self):
        found = self.scan("void f() { tweak(document_->entity(), 1); }\n")
        self.assertEqual(found, [("ui-mutation", "ui/Vm.cpp", "tweak")])

    def test_reading_the_document_and_changing_a_working_copy_are_fine(self):
        found = self.scan("void f() { peek(*document_); simulate(*document_, [&](CharacterDocument& d) { takeRest(d, 1); }); "
                          "state_.run(*document_, 1, [&](CharacterDocument& working) { takeRest(working, 1); }); }\n")
        self.assertEqual(found, [])

    def test_assigning_into_the_document_is_a_violation(self):
        found = self.scan('void f() { document_->entity()["identity"]["name"] = x; }\n')
        self.assertEqual(found, [("ui-mutation", "ui/Vm.cpp", "writes the document directly")])

    def test_comparing_is_not_assigning_and_tests_are_not_checked(self):
        found = self.scan('bool f() { return document_->entity()["a"] == 1; }\n', 'void g() { takeRest(*document_, 1); }\n')
        self.assertEqual(found, [])


class DirectionTests(unittest.TestCase):
    def test_a_lower_layer_including_a_higher_one_is_a_violation(self):
        t = Tree()
        t.write("core/rules/Rest.h", "#pragma once\n")
        t.write("core/kernel/Schema.cpp", '#include "../rules/Rest.h"\n')
        found = t.violations()
        self.assertEqual([(v["kind"], v["file"], v["detail"]) for v in found],
                         [("direction", "core/kernel/Schema.cpp", "core/rules/Rest.h")])
        self.assertEqual((found[0]["from"], found[0]["to"]), ("L1", "L3"))

    def test_a_higher_layer_including_a_lower_one_is_fine(self):
        t = Tree()
        t.write("core/kernel/Schema.h", "#pragma once\n")
        t.write("core/rules/Rest.cpp", '#include "../kernel/Schema.h"\n')
        t.write("ui/Page.cpp", '#include "core/rules/Rest.h"\n#include "core/kernel/Schema.h"\n')
        t.write("core/rules/Rest.h", "#pragma once\n")
        self.assertEqual(t.violations(), [])

    def test_the_application_may_not_be_included_by_the_rules(self):
        t = Tree()
        t.write("ui/Model.h", "#pragma once\n")
        t.write("core/rules/Rest.cpp", '#include "../../ui/Model.h"\n')
        self.assertEqual([v["kind"] for v in t.violations()], ["direction"])

    def test_system_headers_and_missing_files_are_ignored(self):
        t = Tree()
        t.write("core/kernel/A.cpp", '#include <vector>\n#include "Missing.h"\n#include "QtThing.h"\n')
        self.assertEqual(t.violations(), [])

    def test_an_include_in_a_comment_does_not_count(self):
        t = Tree()
        t.write("core/rules/Rest.h", "#pragma once\n")
        t.write("core/kernel/A.cpp", '// #include "../rules/Rest.h"\n/* #include "../rules/Rest.h" */\n')
        self.assertEqual(t.violations(), [])

    def test_a_file_no_pattern_matches_is_reported(self):
        t = Tree()
        t.write("core/other/X.cpp", "int x;\n")
        self.assertEqual([v["kind"] for v in t.violations()], ["unclassified"])

    def test_tests_are_not_checked(self):
        t = Tree()
        t.write("tests/a.cpp", '#include "../core/rules/Rest.h"\nconst char* s = "dnd5e";\n')
        t.write("core/rules/Rest.h", "#pragma once\n")
        self.assertEqual(t.violations(), [])


class TermTests(unittest.TestCase):
    def test_a_game_word_in_kernel_code_is_a_violation(self):
        t = Tree()
        t.write("core/kernel/A.cpp", "int hitDie = 6;\n")
        self.assertEqual([(v["kind"], v["detail"]) for v in t.violations()], [("term", "hitdie")])

    def test_a_game_word_in_a_kernel_string_is_a_violation(self):
        t = Tree()
        t.write("core/kernel/A.cpp", 'const char* id = "dnd5e.race";\nconst char* k = "str";\n')
        self.assertEqual(sorted(v["detail"] for v in t.violations()), ['"str"', "dnd5e"])

    def test_a_game_word_in_a_comment_is_not(self):
        t = Tree()
        t.write("core/kernel/A.cpp", '// a D&D hitDie and "dnd5e.race"\n/* hitDie\n dnd5e */\nint x;\n')
        self.assertEqual(t.violations(), [])

    def test_whole_words_only(self):
        t = Tree()
        t.write("core/kernel/A.cpp", "int dnd5example = 1; int strong = 2;\n")
        self.assertEqual(t.violations(), [])

    def test_only_the_kernel_is_held_to_it(self):
        t = Tree()
        t.write("core/rules/A.cpp", 'int hitDie = 6; const char* a = "dnd5e";\n')
        t.write("ui/B.cpp", "int hitDie = 6;\n")
        self.assertEqual(t.violations(), [])

    def test_a_raw_string_is_scanned_as_code(self):
        t = Tree()
        t.write("core/kernel/A.cpp", 'const char* j = R"({"id":"dnd5e.race"})";\n')
        self.assertEqual([v["detail"] for v in t.violations()], ["dnd5e"])

    def test_the_same_word_repeated_is_one_violation_per_file(self):
        t = Tree()
        t.write("core/kernel/A.cpp", "int hitDie; int hitDie2; int hitDie;\n")
        self.assertEqual(len(t.violations()), 1)


class IsolationTests(unittest.TestCase):
    """ADR-003: the early prototype may be used only by itself, its demo and tests."""

    def test_the_engine_may_not_include_the_prototype(self):
        t = Tree()
        t.write("core/proto/Entity.h", "#pragma once\n")
        t.write("core/rules/Rest.cpp", '#include "../proto/Entity.h"\n')
        self.assertEqual([(v["kind"], v["file"], v["detail"]) for v in t.violations()],
                         [("isolation", "core/rules/Rest.cpp", "core/proto/Entity.h")])

    def test_the_kernel_and_the_application_may_not_either(self):
        t = Tree()
        t.write("core/proto/Entity.h", "#pragma once\n")
        t.write("core/kernel/A.cpp", '#include "../proto/Entity.h"\n')
        t.write("ui/B.cpp", '#include "core/proto/Entity.h"\n')
        self.assertEqual(sorted(v["file"] for v in t.violations()), ["core/kernel/A.cpp", "ui/B.cpp"])

    def test_the_prototype_may_include_itself_and_the_engine(self):
        t = Tree()
        t.write("core/proto/Entity.h", "#pragma once\n")
        t.write("core/rules/Rest.h", "#pragma once\n")
        t.write("core/proto/Resolver.cpp", '#include "Entity.h"\n#include "../rules/Rest.h"\n')
        self.assertEqual(t.violations(), [])

    def test_the_listed_demo_may_include_it(self):
        t = Tree()
        t.write("core/proto/Entity.h", "#pragma once\n")
        t.write("app/main.cpp", '#include "core/proto/Entity.h"\n')
        t.write("app/other.cpp", '#include "core/proto/Entity.h"\n')
        self.assertEqual([v["file"] for v in t.violations()], ["app/other.cpp"])

    def test_the_prototype_is_not_held_to_the_kernel_word_list(self):
        t = Tree()
        t.write("core/proto/Entity.h", "int hitDie = 6;\n")
        self.assertEqual(t.violations(), [])


class QtTests(unittest.TestCase):
    def test_qt_in_core_is_a_violation_but_not_in_the_application(self):
        t = Tree()
        t.write("core/rules/A.cpp", "#include <QString>\n#include <vector>\n")
        t.write("ui/B.cpp", "#include <QString>\n")
        self.assertEqual([(v["kind"], v["file"]) for v in t.violations()], [("qt", "core/rules/A.cpp")])

    def test_a_commented_qt_include_does_not_count(self):
        t = Tree()
        t.write("core/rules/A.cpp", "// #include <QString>\n")
        self.assertEqual(t.violations(), [])


class UiRuleTests(unittest.TestCase):
    def test_a_gameplay_formula_in_qml_is_a_violation(self):
        t = Tree()
        t.write("ui/qml/Page.qml", "Item {\n  function mod(score) { return Math.floor((score - 10) / 2) }\n}\n")
        found = t.violations()
        self.assertEqual([(v["kind"], v["detail"], v["line"]) for v in found], [("ui-rule", "ability-modifier-formula", 2)])

    def test_the_cost_table_logic_is_a_violation_once_per_file(self):
        t = Tree()
        t.write("ui/qml/Page.qml", "Item { property var a: pointBuy.costs\n function x() { return costOf(1) + costOf(2) } }\n")
        self.assertEqual([v["detail"] for v in t.violations()], ["point-buy-cost-logic"])

    def test_a_commented_formula_does_not_count(self):
        t = Tree()
        t.write("ui/qml/Page.qml", "// Math.floor((score - 10) / 2)\nItem {}\n")
        self.assertEqual(t.violations(), [])

    def test_the_same_text_outside_qml_is_not_this_check(self):
        t = Tree()
        t.write("ui/Model.cpp", "int m = (score - 10) / 2;\n")
        self.assertEqual(t.violations(), [])

    def test_a_pattern_can_name_its_own_files(self):
        t = Tree()
        t.write("ui/Model.cpp", "int m = std::floor((score - 10) / 2.0);\n")
        t.write("ui/qml/Page.qml", "Item {}\n")
        t.write("core/rules/Abilities.cpp", "int m = std::floor((score - 10) / 2.0);\n")
        found = t.violations()
        self.assertEqual([(v["kind"], v["file"], v["detail"]) for v in found], [("ui-rule", "ui/Model.cpp", "ability-modifier-in-the-view-model")])

    def test_a_pattern_can_leave_a_folder_out(self):
        t = Tree()
        t.write("core/rules/Rest.cpp", "std::ifstream in(path);\n")
        t.write("core/kernel/store/Store.cpp", "std::ofstream out(path);\n")
        self.assertEqual([(v["file"], v["detail"]) for v in t.violations()], [("core/rules/Rest.cpp", "file-outside-storage")])


class BaselineTests(unittest.TestCase):
    def setUp(self):
        self.t = Tree()
        self.t.write("core/rules/Rest.h", "#pragma once\n")
        self.t.write("core/kernel/Old.cpp", '#include "../rules/Rest.h"\n')
        self.violations = self.t.violations()
        self.assertEqual(len(self.violations), 1)

    def entry(self, v, task="MIG-001"):
        return {"key": v["key"], "task": task}

    def test_a_listed_violation_passes(self):
        base = {v["key"]: self.entry(v) for v in self.violations}
        new, stale = check.compare(self.violations, base)
        self.assertEqual((new, stale), ([], []))

    def test_an_unlisted_violation_is_new_debt(self):
        new, stale = check.compare(self.violations, {})
        self.assertEqual(len(new), 1)
        self.assertEqual(stale, [])

    def test_a_fixed_violation_still_listed_must_be_removed(self):
        key = "direction|core/kernel/Gone.cpp|core/rules/Rest.h"
        new, stale = check.compare([], {key: {"key": key, "task": "MIG-001"}})
        self.assertEqual(new, [])
        self.assertEqual(len(stale), 1)

    def test_main_ratchet_and_strict(self):
        cfg = os.path.join(self.t.root, "layers.json")
        with open(cfg, "w", encoding="utf-8") as f:
            json.dump(CONFIG, f)
        baseline = os.path.join(self.t.root, "baseline.json")
        with open(baseline, "w", encoding="utf-8") as f:
            json.dump({"violations": [self.entry(v) for v in self.violations]}, f)
        common = ["--root", self.t.root, "--config", cfg, "--baseline", baseline]
        self.assertEqual(check.main(common), 0)                 # known, so the ratchet passes
        self.assertEqual(check.main(common + ["--strict"]), 1)  # but it is not conformance
        with open(baseline, "w", encoding="utf-8") as f:
            json.dump({"violations": []}, f)
        self.assertEqual(check.main(common), 1)                 # an unlisted violation fails


class RealConfigTests(unittest.TestCase):
    def test_every_source_file_in_the_repository_is_classified(self):
        config = check.load_config(os.path.join(check.HERE, "layers.json"))
        unclassified = [f for f in check.source_files(check.DEFAULT_ROOT) if check.layer_of(f, config) is None]
        self.assertEqual(unclassified, [])

    def test_the_real_prototype_is_isolated_and_nothing_else_depends_on_it(self):
        found = check.scan(check.DEFAULT_ROOT, check.load_config(os.path.join(check.HERE, "layers.json")))
        self.assertEqual([v for v in found if v["kind"] == "isolation"], [])

    def test_every_ui_pattern_compiles_and_has_a_reason(self):
        config = check.load_config(os.path.join(check.HERE, "layers.json"))
        for p in config["uiForbiddenPatterns"]["patterns"]:
            re.compile(p["regex"])
            self.assertTrue(p["why"])
        re.compile(config["coreForbiddenIncludes"]["regex"])

    def test_the_real_ui_patterns_catch_the_code_they_were_written_for(self):
        config = check.load_config(os.path.join(check.HERE, "layers.json"))
        by_id = {p["id"]: re.compile(p["regex"]) for p in config["uiForbiddenPatterns"]["patterns"]}
        self.assertTrue(by_id["ability-modifier-formula"].search("Math.floor((score - 10) / 2)"))
        self.assertTrue(by_id["hit-point-average-formula"].search("Math.max(1, Math.floor(d / 2) + 1 + con)"))
        self.assertTrue(by_id["point-buy-cost-logic"].search("const c = pointBuy.costs[String(score)]"))
        self.assertTrue(by_id["skill-pick-padding"].search("for (let i = 0; i < heldSkills.length; ++i)"))
        self.assertFalse(by_id["ability-modifier-formula"].search("width: (parent.width - 10) / 2 + gap"))
        self.assertTrue(by_id["var-in-qml"].search("for (var i in rows)"))
        self.assertTrue(by_id["var-in-qml"].search("var width = 3"))
        self.assertFalse(by_id["var-in-qml"].search("property var origin: null"))   # not "orig" and "in"


class OperationIdTests(unittest.TestCase):
    NL = chr(10)

    def scan(self, ui_source):
        t = Tree()
        t.write("core/rules/Ops.cpp", '{"game.shoot", "game.sail"}' + self.NL)
        t.write("ui/Vm.cpp", ui_source)
        cfg = dict(CONFIG)
        cfg["operationIds"] = {"registry": "core/rules/Ops.cpp", "usedIn": "ui/*.cpp", "idRegex": '"(game[.][a-z_]+)"'}
        return [(v["kind"], v["file"], v["detail"]) for v in check.scan(t.root, cfg)]

    def test_a_step_may_name_an_operation_the_ruleset_registers(self):
        self.assertEqual(self.scan('void f() { step("Shoot", "combat", {"game.shoot"}, op); }' + self.NL), [])

    def test_a_step_may_not_name_an_operation_nobody_registered(self):
        self.assertEqual(self.scan('void f() { step("Shoot", "combat", {"game.shot"}, op); }' + self.NL),
                         [("operation-id", "ui/Vm.cpp", "game.shot")])

    def test_an_id_in_a_comment_does_not_count(self):
        self.assertEqual(self.scan('// step("x", "y", {"game.nothing"}, op)' + self.NL + 'void f() {}' + self.NL), [])

    def test_the_real_pattern_reads_the_real_registry(self):
        config = check.load_config(os.path.join(check.HERE, "layers.json"))
        ids = check.registered_operations(check.DEFAULT_ROOT, config)
        self.assertIn("dnd5e.apply_damage", ids)
        self.assertEqual(len(ids), 27)


class DuplicateBodyTests(unittest.TestCase):
    """MIG-020: two functions with the same body are one rule written twice."""
    BODY = "{ int total = 0; for (int i = 0; i < n; ++i) { if (values[i] > limit) total += values[i] - limit; else total -= 1; } return total > 0 ? total : 0; }"
    NL = chr(10)

    def cfg(self, minimum=60):
        cfg = dict(CONFIG)
        cfg["duplicateBodies"] = {"files": "*", "minChars": minimum}
        return cfg

    def scan(self, files, minimum=60):
        t = Tree()
        for rel, text in files.items():
            t.write(rel, text + self.NL)
        return [(v["kind"], v["file"], v["detail"]) for v in check.scan(t.root, self.cfg(minimum))]

    def test_the_same_body_in_two_files_is_reported_once(self):
        found = self.scan({"core/rules/A.cpp": "int overflow(int n)" + self.BODY, "core/rules/B.cpp": "int excess(int n)" + self.BODY})
        self.assertEqual(found, [("duplicate-body", "core/rules/A.cpp", "overflow is also in core/rules/B.cpp (excess)")])

    def test_blanks_and_a_different_name_do_not_hide_it(self):
        spaced = self.BODY.replace("; ", ";" + self.NL + "        ").replace(" = ", "=")
        found = self.scan({"core/rules/A.cpp": "int overflow(int n)" + self.BODY, "ui/B.cpp": "static int again(int n) const " + spaced})
        self.assertEqual([k for k, _, _ in found], ["duplicate-body"])

    def test_two_copies_in_one_file_count(self):
        found = self.scan({"core/rules/A.cpp": "int one(int n)" + self.BODY + self.NL + "int two(int n)" + self.BODY})
        self.assertEqual([k for k, _, _ in found], ["duplicate-body"])

    def test_different_bodies_and_short_ones_are_not_reported(self):
        other = self.BODY.replace("limit", "cap")
        self.assertEqual(self.scan({"core/rules/A.cpp": "int a(int n)" + self.BODY, "core/rules/B.cpp": "int b(int n)" + other}), [])
        small = "{ return values[0]; }"
        self.assertEqual(self.scan({"core/rules/A.cpp": "int a(int n)" + small, "core/rules/B.cpp": "int b(int n)" + small}), [])

    def test_a_block_inside_a_function_is_not_a_function_and_tests_are_not_scanned(self):
        # the loop body is a block, not a function: only the two whole functions match, once
        loop = "void f() { for (int i = 0; i < 3; ++i) " + self.BODY + " }"
        found = self.scan({"core/rules/A.cpp": loop, "core/rules/B.cpp": loop.replace("f()", "g()")})
        self.assertEqual(found, [("duplicate-body", "core/rules/A.cpp", "f is also in core/rules/B.cpp (g)")])
        self.assertEqual(self.scan({"tests/A.cpp": "int a(int n)" + self.BODY, "core/rules/B.cpp": "int b(int n)" + self.BODY}), [])

    def test_the_real_tree_has_none(self):
        config = check.load_config(os.path.join(check.HERE, "layers.json"))
        self.assertEqual([v for v in check.scan(check.DEFAULT_ROOT, config) if v["kind"] == "duplicate-body"], [])


if __name__ == "__main__":
    unittest.main()
