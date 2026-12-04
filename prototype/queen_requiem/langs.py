"""Language maps: every human language is just a dictionary on top of the
canonical English core. The KING engine never sees anything but canonical
tokens, so remapping costs one dictionary lookup per word, once, at lex time."""

import os

KEYWORDS = {
    "let", "if", "else", "while", "for", "in", "not", "and", "or",
    "true", "false", "nothing", "func", "return", "break", "continue",
    "say", "ask", "repeat", "times", "inspect", "use",
    "plan", "move", "resign", "need",
    "when", "tactic", "enable", "disable",
    "class", "self", "super", "is",
}

LANG_DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "lang")
LANG_CODES = ("en", "ru")


def _load(code):
    """Returns a list of (canonical_tuple, [alternative_word_tuples])."""
    entries = []
    path = os.path.join(LANG_DIR, code + ".map")
    with open(path, encoding="utf-8") as f:
        for raw in f:
            line = raw.split("#", 1)[0].strip()
            if not line or "=" not in line or line.startswith("["):   # "[1.2] …": newer than 1.0 (D-060)
                continue
            left, right = line.split("=", 1)
            canon = tuple(left.split())
            alts = [tuple(a.lower().split()) for a in right.split("|") if a.strip()]
            entries.append((canon, alts))
    return entries


MAPS = {code: _load(code) for code in LANG_CODES}

# phrase (tuple of lowercase words) -> (canonical tuple, set of languages)
PHRASES = {}
# builtin alias word -> canonical builtin name
BUILTIN_ALIASES = {}

# The prototype is frozen at 1.0 (D-046), but lang/ is shared with KING and keeps growing: names that
# appeared after 1.0 (Weathergirl 1.1: upper, find, count, ...) are not functions here, just names.
PROTOTYPE_BUILTINS = {"append", "delete", "exists", "get", "init", "join", "keys", "length", "lines", "load",
                      "max", "min", "number", "push", "random", "range", "read", "remove", "round", "save",
                      "split", "sum", "text", "type", "values", "wait", "write"}

for _code, _entries in MAPS.items():
    for _canon, _alts in _entries:
        _is_kw = all(c in KEYWORDS for c in _canon)
        for _alt in _alts:
            if _is_kw:
                if _alt in PHRASES:
                    PHRASES[_alt][1].add(_code)
                else:
                    PHRASES[_alt] = (_canon, {_code})
            elif len(_alt) == 1 and _canon[0] in PROTOTYPE_BUILTINS:
                BUILTIN_ALIASES[_alt[0]] = _canon[0]

MAX_PHRASE = max(len(p) for p in PHRASES)


def word_for(canon, code):
    """How a canonical keyword (or builtin) is written in a given language."""
    if isinstance(canon, str):
        canon = (canon,)
    for c, alts in MAPS.get(code, []):
        if c == canon and alts:
            return " ".join(alts[0])
    if len(canon) > 1:
        return " ".join(word_for(c, code) for c in canon)
    return canon[0]


def is_constructor(name):
    """`init` in any language (e.g. `создать`) is the constructor method of a class."""
    return name == "init" or BUILTIN_ALIASES.get(name) == "init"
