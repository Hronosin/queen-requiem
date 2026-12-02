"""The message catalog: every text QUEEN says to a human lives in lang/messages.<code>, not in code.
Both engines (this Python reference and KING v1 in C) read the same files, so they can't drift apart."""

import os

from .langs import LANG_DIR, LANG_CODES


def _decode(text):
    out, i = [], 0
    while i < len(text):
        c = text[i]
        if c == "\\" and i + 1 < len(text) and text[i + 1] in "n\\":
            out.append("\n" if text[i + 1] == "n" else "\\")
            i += 2
        else:
            out.append(c)
            i += 1
    return "".join(out)


def _load(code):
    sections, current = {}, None
    path = os.path.join(LANG_DIR, f"messages.{code}")
    with open(path, encoding="utf-8") as f:
        for n, raw in enumerate(f, 1):
            line = raw.rstrip("\n")
            if not line.strip() or line.lstrip().startswith("#"):
                continue
            if line.startswith("[") and line.endswith("]"):
                current = sections.setdefault(line[1:-1], {})
                continue
            key, sep, text = line.partition(" = ")
            if not sep or current is None or not key or " " in key:
                raise ValueError(f"{path}:{n}: expected `key = text` inside a [section]")
            current[key] = _decode(text)
    return sections


def _build():
    """{section: {key: (ru, en)}} — the shape the rest of the code uses."""
    per_lang = {code: _load(code) for code in LANG_CODES}
    ru, en = per_lang["ru"], per_lang["en"]
    if ru.keys() != en.keys():
        raise ValueError(f"message sections differ between languages: {sorted(ru.keys() ^ en.keys())}")
    catalog = {}
    for section in en:
        missing = ru[section].keys() ^ en[section].keys()
        if missing:
            raise ValueError(f"[{section}] keys differ between languages: {sorted(missing)}")
        catalog[section] = {k: (ru[section][k], en[section][k]) for k in en[section]}
    return catalog


CATALOG = _build()
