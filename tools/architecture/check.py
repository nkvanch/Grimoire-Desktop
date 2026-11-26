#!/usr/bin/env python3
"""Architecture checks for docs/architecture/ARCHITECTURE_CONSTITUTION_v1.0.md.

Eight checks, run over core/, ui/ and app/ (tests are not checked):

  direction  Law A / CORE-002: a source file may include files of its own layer or a lower one, never a higher one.
  terms      CORE-003: a file in the universal kernel (L1) or a reusable mechanic (L2) may not contain game-specific words in code or string literals.
  isolation  ADR-003: the early typed-entity prototype is used only by itself, its demo and tests.
  classified MIG-014: every public function of a rules header is classified L1, L2 or L3 in rules_classification.json, and no entry is stale.
  ui-mutation MIG-017: ui/ may not call a rules function that changes a document with the document itself; changes go through the state service.
  placement  MIG-012: a folder named for the kernel holds only files of the layers it lists (a ruleset's files live in its own folder).
  qt         core/ builds without Qt, so the rules can be validated without the UI.
  ui-rule    Law B / GOV-03 / GOV-08: gameplay formulas listed in layers.json may not be re-implemented in QML.
             The same list holds the coding rules that a pattern can check (docs/CODING_RULES.md D-02, D-03, D-07), each naming its own files.

Known violations are recorded in baseline.json, each tied to a migration task in docs/architecture/MIGRATION_PLAN.md. The default run fails on

  * a violation that is not in the baseline (new debt), and
  * a baseline entry that no longer occurs (fixed: delete it, so the list only ever shrinks).

--strict ignores the baseline and fails on any violation. Grimoire does not claim to implement the architecture until --strict passes.

  python tools/architecture/check.py            # the ratchet
  python tools/architecture/check.py --strict   # full conformance
  python tools/architecture/check.py --list     # every current violation as baseline-ready JSON
"""
import argparse
import fnmatch
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
SOURCE_DIRS = ("core", "ui", "app", "tests")
SOURCE_EXT = (".h", ".hpp", ".cpp", ".cc", ".qml")
INCLUDE_RE = re.compile(r'^[ \t]*#[ \t]*include[ \t]+"([^"]+)"', re.M)


def load_config(path):
    with open(path, encoding="utf-8") as f:
        config = json.load(f)
    # the classification of the rules functions is long, so it lives in its own file beside this one
    if isinstance(config.get("rulesClassification"), str):
        with open(os.path.join(os.path.dirname(os.path.abspath(path)), config["rulesClassification"]), encoding="utf-8") as f:
            config["rulesClassification"] = json.load(f)
    return config


def posix(path):
    return path.replace("\\", "/")


def layer_of(rel, config):
    for area in config["areas"]:
        if fnmatch.fnmatch(rel, area["pattern"]):
            return area["layer"]
    return None


def source_files(root):
    for top in SOURCE_DIRS:
        base = os.path.join(root, top)
        for dirpath, _dirs, files in os.walk(base):
            for name in files:
                if name.endswith(SOURCE_EXT):
                    yield posix(os.path.relpath(os.path.join(dirpath, name), root))


def forbidden_patterns(rel, code, config, tests_only=False):
    """the uiForbiddenPatterns a file breaks (one violation per pattern, at its first match)"""
    out = []
    ui = config.get("uiForbiddenPatterns")
    for pat in (ui or {}).get("patterns", []):
        if tests_only and not pat.get("tests"):
            continue
        if not fnmatch.fnmatch(rel, pat.get("files", ui["files"])) or fnmatch.fnmatch(rel, pat.get("except", "\0")):
            continue
        m = re.search(pat["regex"], code)
        if m:
            out.append({"kind": "ui-rule", "file": rel, "detail": pat["id"], "line": code.count("\n", 0, m.start()) + 1})
    return out


def _block_end(s, i):
    depth = 0
    for j in range(i, len(s)):
        if s[j] == "{":
            depth += 1
        elif s[j] == "}":
            depth -= 1
            if depth == 0:
                return j
    return len(s)


def _own_text(s, a, b):
    """what is written in the object s[a:b] itself, not in the objects inside it"""
    out, depth = [], 0
    for j in range(a + 1, b):
        c = s[j]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
        elif depth == 0:
            out.append(c)
    return "".join(out)


def undeclared_delegate_roles(code):
    """W-03: a view's delegate that reads modelData or index declares it (`required property`); otherwise QML hands it over as a
    context property, which a delegate that declares any other required property silently loses. Returns (line, names) per delegate."""
    s = re.sub(r'"(?:\\.|[^"\\\n])*"', lambda m: '"' + " " * (len(m.group(0)) - 2) + '"', code)
    starts = [m.end() - 1 for m in re.finditer(r"\bdelegate\s*:\s*[A-Z][\w.]*\s*\{", s)]
    # a Repeater with no delegate: line has its delegate as its child object
    for m in re.finditer(r"\bRepeater\s*\{", s):
        ra = m.end() - 1
        rb = _block_end(s, ra)
        if re.search(r"\bdelegate\s*:", _own_text(s, ra, rb)):
            continue
        depth, j = 0, ra + 1
        while j < rb:
            c = s[j]
            if c == "{":
                if depth == 0 and not s[:j].rstrip().endswith(":") and re.search(r"[A-Z][\w.]*\s*$", s[:j]):
                    head = re.search(r"([\w.:]+)\s*[A-Z][\w.]*\s*$", s[ra + 1:j])
                    if not (head and head.group(1).endswith(":")):
                        starts.append(j)
                        break
                depth += 1
            elif c == "}":
                depth -= 1
            j += 1
    found = []
    for a in starts:
        b = _block_end(s, a)
        body = s[a:b]
        # the delegates inside this one answer for themselves
        for inner in re.finditer(r"\bdelegate\s*:\s*[A-Z][\w.]*\s*\{", body):
            ia = inner.end() - 1
            ib = _block_end(body, ia)
            body = body[:ia] + " " * (ib - ia) + body[ib:]
        uses = set(re.findall(r"(?<![\w.])(modelData|index)(?![\w])", body))
        declared = set(re.findall(r"property\s+\w+\s+(\w+)", _own_text(s, a, b)))
        missing = sorted(uses - declared)
        if missing:
            found.append((s.count("\n", 0, a) + 1, missing))
    return found


def strip_comments(text):
    """Blanks // and /* */ comments but keeps string literals (a game-specific word in a string is still an assumption)."""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if c == '"':  # string literal: copy through
            j = i + 1
            while j < n and text[j] != '"':
                j += 2 if text[j] == "\\" else 1
            out.append(text[i : j + 1])
            i = j + 1
        elif c == "R" and nxt == '"':  # raw string R"delim( ... )delim"
            m = re.match(r'R"([^(\s]*)\(', text[i:])
            if m:
                end = text.find(")" + m.group(1) + '"', i)
                end = n if end < 0 else end + len(m.group(1)) + 2
                out.append(text[i:end])
                i = end
            else:
                out.append(c)
                i += 1
        elif c == "/" and nxt == "/":
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        elif c == "/" and nxt == "*":
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r"[^\n]", " ", text[i:j]))
            i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)


def declared_functions(code, signatures=None):
    """The names of the functions a header declares at namespace scope (members of a struct or class, and bodies, are skipped).
    `code` has its comments blanked. A name declared twice (an overload, or a repeated declaration) is listed once.
    If `signatures` is a dict, it receives each name's first declaration text."""
    names, seen = [], set()
    depth, segment = 0, []
    namespace_open = re.compile(r"\bnamespace\b[^;{]*$")
    i, n = 0, len(code)
    while i < n:
        c = code[i]
        if c == '"':  # a string literal inside a declaration (a default argument)
            j = i + 1
            while j < n and code[j] != '"':
                j += 2 if code[j] == "\\" else 1
            if depth == 0:
                segment.append(code[i : j + 1])
            i = j + 1
            continue
        if c == "{":
            if depth == 0 and namespace_open.search("".join(segment)):
                segment = []  # `namespace x {` does not add a level
                i += 1
                continue
            depth += 1
        elif c == "}":
            if depth == 0:
                i += 1  # the end of a namespace
                continue
            depth -= 1
            if depth == 0:
                _end_segment(segment, names, seen, signatures)
                segment = []
        elif c == ";" and depth == 0:
            _end_segment(segment, names, seen, signatures)
            segment = []
        elif depth == 0:
            segment.append(c)
        i += 1
    return names


_SKIP_STARTS = ("struct", "class", "enum", "union", "using", "typedef", "template", "extern", "static_assert")


def _end_segment(segment, names, seen, signatures=None):
    text = " ".join("".join(segment).split())
    while text.startswith("#"):  # a preprocessor line runs to its end; the lines were joined, so drop through the include
        text = re.sub(r"^#\s*\w+\s*(<[^>]*>|\"[^\"]*\"|\S*)\s*", "", text)
    if not text or text.startswith(_SKIP_STARTS) or "(" not in text:
        return
    before_paren = text.split("(")[0]
    if "=" in before_paren:
        return  # a variable with an initializer
    m = re.search(r"([A-Za-z_]\w*)\s*$", before_paren)
    if m and m.group(1) not in seen:
        seen.add(m.group(1))
        names.append(m.group(1))
        if signatures is not None:
            signatures[m.group(1)] = text


_MUTABLE_DOCUMENT = re.compile(r"(?<!const )(?<!const\s)\bCharacterDocument\s*&|(?<!const )(?<!const\s)\bOrderedJson\s*&\s*entity\b")


def first_parameter(declaration):
    """The text of a declaration's first parameter (up to the first comma that is not inside <> or ())."""
    start = declaration.index("(") + 1
    depth = 0
    for i in range(start, len(declaration)):
        c = declaration[i]
        if c in "<(":
            depth += 1
        elif c in ">)":
            if depth == 0:
                return declaration[start:i]
            depth -= 1
        elif c == "," and depth == 0:
            return declaration[start:i]
    return declaration[start:]


def mutating_functions(code):
    """The functions of a rules header that take a document (or its entity) to change: a non-const CharacterDocument& or `OrderedJson& entity`."""
    signatures = {}
    declared_functions(code, signatures)
    out = []
    for name, text in signatures.items():
        if _MUTABLE_DOCUMENT.search(first_parameter(text)):
            out.append(name)
    return out


def resolve_include(root, rel, name):
    here = os.path.dirname(os.path.join(root, rel))
    for base in (here, root, os.path.join(root, "core"), os.path.join(root, "ui")):
        cand = os.path.normpath(os.path.join(base, name))
        if os.path.isfile(cand):
            return posix(os.path.relpath(cand, root))
    return None


_MUTATORS = {}


def mutators_of(root, headers_glob):
    key = (root, headers_glob)
    if key not in _MUTATORS:
        names = set()
        for rel in source_files(root):
            if rel.endswith(".h") and fnmatch.fnmatch(rel, headers_glob):
                with open(os.path.join(root, rel), encoding="utf-8", errors="ignore") as f:
                    names.update(mutating_functions(strip_comments(f.read())))
        _MUTATORS[key] = names
    return _MUTATORS[key]


def registered_operations(root, config):
    # the operation ids a ruleset registers: the ids a step may name (MIG-018 step 4)
    spec = config.get("operationIds")
    if not spec:
        return None
    path = os.path.join(root, spec["registry"])
    if not os.path.isfile(path):
        return set()
    with open(path, encoding="utf-8", errors="ignore") as f:
        return set(re.findall(spec["idRegex"], strip_comments(f.read())))


_CONTROL_WORDS = {"if", "for", "while", "switch", "catch", "else", "do", "try", "TEST_CASE", "SECTION"}
_QUALIFIERS = re.compile(r"(?:\b(?:const|override|noexcept|final)\b\s*)+$")


def function_bodies(code):
    """(name, body) of each function definition in comment-free code: a brace block that follows a parameter list (and const/override/noexcept),
    found outside any other function body. Namespaces, classes and initializer lists are looked inside, not taken."""
    out = []
    i, n = 0, len(code)
    while i < n:
        if code[i] != "{":
            i += 1
            continue
        j = i - 1
        while j >= 0 and code[j].isspace():
            j -= 1
        k = j
        m = _QUALIFIERS.search(code[:j + 1])
        if m:
            k = m.start() - 1
            while k >= 0 and code[k].isspace():
                k -= 1
        name = ""
        if k >= 0 and code[k] == ")":
            depth, p = 0, k
            while p >= 0:
                if code[p] == ")":
                    depth += 1
                elif code[p] == "(":
                    depth -= 1
                    if depth == 0:
                        break
                p -= 1
            q = p - 1
            while q >= 0 and code[q].isspace():
                q -= 1
            e = q
            while q >= 0 and (code[q].isalnum() or code[q] in "_:~"):
                q -= 1
            name = code[q + 1:e + 1]
            if name in _CONTROL_WORDS:
                name = ""
        depth, e = 0, i
        while e < n:
            if code[e] == "{":
                depth += 1
            elif code[e] == "}":
                depth -= 1
                if depth == 0:
                    break
            e += 1
        if name:
            out.append((name, code[i:e + 1]))
            i = e + 1
        else:
            i += 1
    return out


def shipped_content_ids(root, spec):
    """The ids of the shipped packs' records of the listed kinds, and of the records nested in them (subraces, subclasses)."""
    ids = set()
    for pack in spec["packs"]:
        path = os.path.join(root, pack)
        if not os.path.exists(path):
            continue
        with open(path, encoding="utf-8") as f:
            content = json.load(f).get("homebrew", {})
        for kind in spec["recordKinds"]:
            for record in content.get(kind) or []:
                if not isinstance(record, dict):
                    continue
                if isinstance(record.get("id"), str):
                    ids.add(record["id"])
                for nested in spec.get("nestedKinds", []):
                    for inner in record.get(nested) or []:
                        if isinstance(inner, dict) and isinstance(inner.get("id"), str):
                            ids.add(inner["id"])
    return ids - set(spec.get("notIds", {}))


def content_id_literals(rel, code, spec, ids):
    """A-18: a string literal in the rules that is the id of a shipped record (the rules ask the ruleset's declarations instead)."""
    if not ids or not fnmatch.fnmatch(rel, spec["files"]) or rel in spec.get("except", []):
        return []
    found = []
    for m in re.finditer(r'"([A-Za-z0-9_-]+)"', code):
        if m.group(1) in ids:
            found.append({"kind": "content-id", "file": rel, "detail": m.group(1), "line": code.count("\n", 0, m.start()) + 1})
    return found


def scan(root, config):
    ranks = config["ranks"]
    violations = []
    content_spec = config.get("contentIds")
    content_ids = shipped_content_ids(root, content_spec) if content_spec else set()
    operation_ids = registered_operations(root, config)
    bodies = {}
    terms = [re.compile(r"(?<![A-Za-z0-9_])(?:%s)(?![A-Za-z0-9_])" % p, re.I) if not p.startswith('"') else re.compile(p, re.I)
             for p in config["kernelForbiddenTerms"]["patterns"]]
    for rel in sorted(source_files(root)):
        layer = layer_of(rel, config)
        if layer is None:
            violations.append({"kind": "unclassified", "file": rel, "detail": "no layer pattern matches this file", "line": 0})
            continue
        with open(os.path.join(root, rel), encoding="utf-8", errors="ignore") as f:
            text = f.read()
        code = strip_comments(text)
        if layer == "TEST":
            # tests keep only the style patterns that say so ("tests": true); the layer rules are for the product's code
            violations += forbidden_patterns(rel, code, config, tests_only=True)
            continue
        for m in INCLUDE_RE.finditer(code):
            target = resolve_include(root, rel, m.group(1))
            if not target:
                continue  # a system or Qt header
            target_layer = layer_of(target, config)
            if target_layer in (None, "TEST"):
                continue
            isolated = config.get("isolatedLayers", {})
            if target_layer in isolated:
                # an isolated layer (the early prototype, ADR-003) is used only by itself and by the files listed
                if layer != target_layer and rel not in isolated[target_layer].get("allowedIncluders", []):
                    line = code.count("\n", 0, m.start()) + 1
                    violations.append({"kind": "isolation", "file": rel, "detail": target, "line": line, "from": layer, "to": target_layer})
                continue
            if layer in isolated:
                continue  # a prototype file may include whatever it needs
            if ranks[target_layer] > ranks[layer]:
                line = code.count("\n", 0, m.start()) + 1
                violations.append({"kind": "direction", "file": rel, "detail": target, "line": line,
                                   "from": layer, "to": target_layer})
        classification = config.get("rulesClassification")
        if classification and fnmatch.fnmatch(rel, classification["filesGlob"]) and rel.endswith(".h") and layer != "PROTO":
            listed = classification["files"].get(rel, {})
            declared = declared_functions(code)
            for name in declared:
                if name not in listed:
                    violations.append({"kind": "classified", "file": rel, "detail": "unclassified: " + name, "line": 0})
            for name, value in listed.items():
                if name not in declared:
                    violations.append({"kind": "classified", "file": rel, "detail": "stale: " + name, "line": 0})
                elif value not in ("L1", "L2", "L3"):
                    violations.append({"kind": "classified", "file": rel, "detail": "bad layer for " + name, "line": 0})
        spec = config.get("operationIds")
        if spec and operation_ids is not None and fnmatch.fnmatch(rel, spec["usedIn"]):
            for m in re.finditer(spec["idRegex"], code):
                if m.group(1) not in operation_ids:
                    violations.append({"kind": "operation-id", "file": rel, "detail": m.group(1), "line": code.count(chr(10), 0, m.start()) + 1})
        rule = config.get("uiMutationRule")
        if rule and fnmatch.fnmatch(rel, rule["files"]) and not fnmatch.fnmatch(rel, rule.get("except", "\0")):
            names = mutators_of(root, rule["headers"])
            if names:
                call = re.compile(r"(?<![\w:])(?:grimoire::)?(%s)\s*\(\s*(?:\*document_\b|document_->entity\(\))" % "|".join(sorted(names)))
                for m in call.finditer(code):
                    violations.append({"kind": "ui-mutation", "file": rel, "detail": m.group(1), "line": code.count("\n", 0, m.start()) + 1})
            write = rule.get("directWrite")
            if write:
                for m in re.finditer(write, code):
                    violations.append({"kind": "ui-mutation", "file": rel, "detail": "writes the document directly", "line": code.count("\n", 0, m.start()) + 1})
        for folder, allowed in config.get("folderLayers", {}).items():
            if rel.startswith(folder.rstrip("/") + "/") and layer not in allowed:
                violations.append({"kind": "placement", "file": rel, "detail": layer, "line": 0})
        qt = config.get("coreForbiddenIncludes")
        if qt and fnmatch.fnmatch(rel, qt["files"]):
            for m in re.finditer(qt["regex"], code, re.M):
                violations.append({"kind": "qt", "file": rel, "detail": m.group(0).strip(), "line": code.count("\n", 0, m.start()) + 1})
        violations += forbidden_patterns(rel, code, config)
        if content_spec:
            violations += content_id_literals(rel, code, content_spec, content_ids)
        if rel.endswith(".qml"):
            for line, names in undeclared_delegate_roles(code):
                violations.append({"kind": "ui-rule", "file": rel, "detail": "delegate-without-required-property", "line": line})
        dup = config.get("duplicateBodies")
        if dup and fnmatch.fnmatch(rel, dup["files"]):
            for name, body in function_bodies(code):
                squeezed = re.sub(r"\s+", "", body)
                if len(squeezed) >= dup["minChars"]:
                    bodies.setdefault(squeezed, []).append((rel, name))
        if layer in ("L1", "L2"):
            for ln, line in enumerate(code.split("\n"), 1):
                found = sorted({m.group(0).lower() for t in terms for m in t.finditer(line)})
                for word in found:
                    violations.append({"kind": "term", "file": rel, "detail": word, "line": ln})
    # one rule, one place: two functions with the same body are one rule written twice (CORE-004, GOV-08)
    for places in bodies.values():
        if len(places) > 1:
            places = sorted(places)
            violations.append({"kind": "duplicate-body", "file": places[0][0], "line": 0,
                               "detail": "%s is also in %s" % (places[0][1], ", ".join("%s (%s)" % (r, n) for r, n in places[1:]))})
    for v in violations:
        v["key"] = "%s|%s|%s" % (v["kind"], v["file"], v["detail"])
    # one entry per (kind, file, detail): the first line stands for the rest
    seen, unique = set(), []
    for v in violations:
        if v["key"] not in seen:
            seen.add(v["key"])
            unique.append(v)
    return unique


def load_baseline(path):
    if not os.path.isfile(path):
        return {}
    with open(path, encoding="utf-8") as f:
        return {e["key"]: e for e in json.load(f)["violations"]}


def compare(violations, baseline):
    now = {v["key"]: v for v in violations}
    new = [v for k, v in now.items() if k not in baseline]
    stale = [e for k, e in baseline.items() if k not in now]
    return new, stale


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--root", default=DEFAULT_ROOT)
    ap.add_argument("--config", default=os.path.join(HERE, "layers.json"))
    ap.add_argument("--baseline", default=os.path.join(HERE, "baseline.json"))
    ap.add_argument("--strict", action="store_true", help="fail on any violation, baseline ignored")
    ap.add_argument("--list", action="store_true", help="print every violation as baseline-ready JSON and exit")
    ap.add_argument("--summary", action="store_true", help="print how many source files and lines each layer holds, and exit")
    args = ap.parse_args(argv)

    config = load_config(args.config)
    if args.summary:
        totals = {}
        for rel in source_files(args.root):
            layer = layer_of(rel, config) or "UNCLASSIFIED"
            with open(os.path.join(args.root, rel), encoding="utf-8", errors="ignore") as f:
                lines = sum(1 for _ in f)
            files, count = totals.get(layer, (0, 0))
            totals[layer] = (files + 1, count + lines)
        for layer, (files, count) in sorted(totals.items()):
            print("%-13s %4d files  %7d lines" % (layer, files, count))
        return 0
    violations = scan(args.root, config)

    if args.list:
        print(json.dumps({"violations": [{"key": v["key"], "task": "MIG-UNASSIGNED"} for v in violations]}, indent=1))
        return 0

    by_kind = {}
    for v in violations:
        by_kind[v["kind"]] = by_kind.get(v["kind"], 0) + 1
    summary = ", ".join("%d %s" % (n, k) for k, n in sorted(by_kind.items())) or "none"

    if args.strict:
        for v in violations:
            print("VIOLATION %s:%d  %s  %s" % (v["file"], v["line"], v["kind"], v["detail"]))
        print("architecture (strict): %d violation(s): %s" % (len(violations), summary))
        return 1 if violations else 0

    baseline = load_baseline(args.baseline)
    new, stale = compare(violations, baseline)
    for v in new:
        print("NEW VIOLATION %s:%d  %s  %s" % (v["file"], v["line"], v["kind"], v["detail"]))
    for e in stale:
        print("FIXED, remove from baseline.json: %s  (%s)" % (e["key"], e.get("task", "")))
    print("architecture: %d known violation(s) (%s); %d new; %d fixed and still listed" % (len(baseline), summary, len(new), len(stale)))
    return 1 if (new or stale) else 0


if __name__ == "__main__":
    sys.exit(main())
