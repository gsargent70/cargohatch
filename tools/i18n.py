#!/usr/bin/env python3
"""The translation catalogues in src/i18n (LOOK-06).

  tools/i18n.py strings [OUT.json]   every string the code marks for
                                     translation, in source order, with
                                     whether it is counted (%n)
  tools/i18n.py check [--strict] [CODE...]
                                     check src/i18n/CODE.json (all of them
                                     by default) against the code: the same
                                     placeholders, the menu letter kept,
                                     the plural forms the language needs.
                                     Strings not translated yet, and ones
                                     the code no longer has, are counted;
                                     with --strict they fail too
  tools/i18n.py check --file F --lang CODE
                                     the same, strictly, for one file
                                     anywhere

Catalogues are flat JSON objects from the English text to its translation;
a counted string maps to its plural forms by CLDR category, as
src/translator.cpp reads them.
"""
import glob
import json
import os
import re
import sys
from collections import Counter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "src")
CATALOGUES = os.path.join(SRC, "i18n")

# The CLDR categories each language uses for whole numbers, as
# Translator::pluralCategory gives them.
_CATEGORIES = {
    ("ja", "ko", "zh-CN", "zh-TW", "th", "vi", "id", "ms"): ["other"],
    ("fr", "pt-BR", "ca", "es-MX", "it", "pt"): ["one", "many", "other"],
    ("cs", "sk", "hr", "sr", "lt", "ro"): ["one", "few", "other"],
    ("pl", "ru", "uk"): ["one", "few", "many", "other"],
    ("sl",): ["one", "two", "few", "other"],
    ("lv",): ["zero", "one", "other"],
    ("ar",): ["zero", "one", "two", "few", "many", "other"],
    ("he",): ["one", "two", "other"],
    ("ga",): ["one", "two", "few", "many", "other"],
}


def categories(code):
    for codes, cats in _CATEGORIES.items():
        if code in codes:
            return cats
    return ["one", "other"]


_CALL = re.compile(r"(?<![A-Za-z0-9_])(tr|translate|QT_TR_NOOP|QT_TRANSLATE_NOOP)\s*\(")
_LITERAL = re.compile(r'\s*(?:u8|u|L)?"((?:[^"\\]|\\.)*)"')


def _unescape(text):
    return text.encode("utf-8").decode("unicode_escape").encode("latin-1").decode("utf-8")


def _argument_count(text, start):
    depth, count, quoted, escaped = 0, 1, False, False
    for ch in text[start:start + 300]:
        # Commas inside a string (a translator's note) aren't arguments.
        if quoted:
            if escaped:
                escaped = False
            elif ch == "\\":
                escaped = True
            elif ch == '"':
                quoted = False
            continue
        if ch == '"':
            quoted = True
        elif ch in "([{":
            depth += 1
        elif ch in ")]}":
            if depth == 0:
                break
            depth -= 1
        elif ch == "," and depth == 0:
            count += 1
    return count


def strings():
    """{english: {"plural": bool, "files": [...]}} in source order."""
    found = {}
    files = sorted(glob.glob(os.path.join(SRC, "*.cpp")) + glob.glob(os.path.join(SRC, "*.h")))
    for path in files:
        name = os.path.basename(path)
        if name.startswith(("translator", "testcontrol")):
            continue
        text = open(path, encoding="utf-8").read()
        for call in _CALL.finditer(text):
            i = call.end()
            if call.group(1) in ("translate", "QT_TRANSLATE_NOOP"):
                context = _LITERAL.match(text, i)
                if not context:
                    continue
                comma = re.match(r"\s*,", text[context.end():])
                if not comma:
                    continue
                i = context.end() + comma.end()
            parts = []
            while (literal := _LITERAL.match(text, i)):
                parts.append(literal.group(1))
                i = literal.end()
            if not parts:
                continue
            english = _unescape("".join(parts))
            plural = "%n" in english or _argument_count(text, i) >= 3
            entry = found.setdefault(english, {"plural": False, "files": []})
            entry["plural"] |= plural
            if name not in entry["files"]:
                entry["files"].append(name)
    return found


_PLACEHOLDER = re.compile(r"%L?\d|%n")
_TAG = re.compile(r"</?[a-z]+>")


def _accelerators(text):
    return len(re.findall(r"(?<!&)&(?!&)(?=\S)", text.replace("&&", "")))


def _problems(english, translated, plural, code):
    found = []
    forms = translated if isinstance(translated, dict) else None
    if plural:
        if forms is None:
            return ["is counted, so needs plural forms " + ", ".join(categories(code))]
        missing = [c for c in categories(code) if not forms.get(c)]
        if missing:
            found.append("lacks plural forms " + ", ".join(missing))
        texts = [v for v in forms.values() if isinstance(v, str)]
    else:
        if not isinstance(translated, str):
            return ["should be text, not plural forms"]
        texts = [translated]
    want = Counter(_PLACEHOLDER.findall(english))
    for text in texts:
        if not text.strip():
            found.append("is empty")
            continue
        have = Counter(_PLACEHOLDER.findall(text))
        # A form for one thing may say "one" rather than %n.
        if plural and have != want:
            relaxed = Counter(have)
            relaxed["%n"] = want["%n"]
            if relaxed == want:
                have = relaxed
        if have != want:
            found.append(f"has placeholders {sorted(have.elements())}, not {sorted(want.elements())}: {text!r}")
        if _accelerators(english) and _accelerators(text) != 1:
            found.append(f"needs exactly one & before its menu letter: {text!r}")
        if Counter(_TAG.findall(english)) != Counter(_TAG.findall(text)):
            found.append(f"changes the markup: {text!r}")
        if "CargoHatch" in english and "CargoHatch" not in text:
            found.append(f"drops the name CargoHatch: {text!r}")
    return found


def check(path, code, source):
    try:
        catalogue = json.load(open(path, encoding="utf-8"))
    except (OSError, ValueError) as error:
        return [f"{path}: can't be read: {error}"], []
    if not isinstance(catalogue, dict):
        return [f"{path}: should be one JSON object"], []
    problems, missing, extra = [], [], []
    for english, info in source.items():
        if english not in catalogue:
            missing.append(f"not translated: {english!r}")
            continue
        for problem in _problems(english, catalogue[english], info["plural"], code):
            problems.append(f"{english!r} {problem}")
    for english in catalogue:
        if english not in source:
            extra.append(f"not in the code (left over?): {english!r}")
    return problems, missing + extra


def main(argv):
    if not argv or argv[0] in ("-h", "--help"):
        print(__doc__.strip())
        return 0
    source = strings()
    if argv[0] == "strings":
        data = json.dumps(source, ensure_ascii=False, indent=1)
        if len(argv) > 1:
            open(argv[1], "w", encoding="utf-8").write(data + "\n")
        else:
            print(data)
        plural = sum(1 for v in source.values() if v["plural"])
        print(f"{len(source)} strings, {plural} counted", file=sys.stderr)
        return 0
    if argv[0] == "check":
        strict = "--strict" in argv
        argv = [a for a in argv if a != "--strict"]
        if "--file" in argv:
            # A single file being written: everything counts.
            strict = True
            path = argv[argv.index("--file") + 1]
            jobs = [(path, argv[argv.index("--lang") + 1])]
        else:
            codes = argv[1:] or sorted(os.path.basename(p)[:-5] for p in glob.glob(os.path.join(CATALOGUES, "*.json")))
            jobs = [(os.path.join(CATALOGUES, c + ".json"), c) for c in codes if c != "en"]
        failed = 0
        for path, code in jobs:
            problems, gaps = check(path, code, source)
            if strict:
                problems, gaps = problems + gaps, []
            summary = "ok" if not problems else f"{len(problems)} problems"
            if gaps:
                summary += f" ({len(gaps)} strings not translated or left over)"
            print(f"{code}: {summary}")
            for problem in problems[:200]:
                print("  " + problem)
            failed += bool(problems)
        return 1 if failed else 0
    print(__doc__.strip(), file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
