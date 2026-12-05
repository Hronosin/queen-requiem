"""Teacher-style errors. Every error says what happened, where, and what to try.
Runtime errors also come with an autopsy: what was in memory at the moment of death."""

import os
import sys

LANG = "ru"      # language of messages for the human (errors, inspect); set by the runner
QUIET = False    # silence the Queen's advice notes (--quiet / QUEEN_QUIET=1)
DISPLAY = "en"   # language the program itself speaks (true/false/nothing, type names); set by the runner


class QueenError(Exception):
    def __init__(self, *where, **params):
        # QueenError(key, line, col, length=..., hints=..., **message_params).
        # Positional-only by hand, so ANY name (even `key` or `line`) can be a message parameter.
        key, line, col = (tuple(where) + (None, None, None))[:3]
        length = params.pop("length", 1)
        hints = params.pop("hints", None)
        super().__init__(key)
        self.key = key
        self.line = line
        self.col = col
        self.length = max(1, length or 1)
        self.hints = hints  # list of (hint_key, params) or None -> default hint
        self.params = params
        self.details = []   # extra lines shown under the message (e.g. a plan's game record)
        self.scope = None   # filled in by KING at the moment of death
        self.stack = None


# key: (ru, en)
# key: (ru, en) — loaded from lang/messages.<code> (see catalog.py)
from .catalog import CATALOG  # noqa: E402

MSG = CATALOG["msg"]
NO_MENTOR = False   # --no-mentor: no hints and no advice, just the errors (D-036)
HINT = CATALOG["hint"]
NOTES = CATALOG["note"]
UI = CATALOG["ui"]


def t(table, key):
    pair = table[key]
    return pair[0] if LANG == "ru" else pair[1]


class _Safe(dict):
    def __missing__(self, key):
        return "{" + key + "}"


def keyword_params():
    """Code words used inside messages and hints. They are in the PROGRAM's language,
    because a hint is code the user will paste into that program."""
    from .langs import word_for
    code = DISPLAY
    return {
        "LET": word_for("let", code), "FOR": word_for("for", code), "IN": word_for("in", code),
        "IF": word_for("if", code), "RETURN": word_for("return", code), "ASK": word_for("ask", code),
        "T": word_for("true", code), "F": word_for("false", code),
        "RANGE": word_for("range", code), "NUM": word_for("number", code),
        "TXT": word_for("text", code), "LEN": word_for("length", code),
        "PLAN": word_for("plan", code), "MOVE": word_for("move", code), "ELSE": word_for("else", code),
        "NEED": word_for("need", code),
        "BREAK": word_for("break", code), "WHEN": word_for("when", code), "GET": word_for("get", code),
        "FUNC": word_for("func", code), "AND": word_for("and", code),
        "EXISTS": word_for("exists", code), "SAVE": word_for("save", code),
        "INIT": word_for("init", code), "SELF": word_for("self", code), "IS": word_for("is", code),
    }


def fill(template, params):
    p = _Safe(keyword_params())
    p.update(params)
    return template.format_map(p)


_noted = set()


def note(key, line, **params):
    """Advice, not an error: the Queen grumbles once and lets you carry on."""
    if QUIET or NO_MENTOR or (key, line) in _noted:
        return
    _noted.add((key, line))
    head = t(UI, "advice")
    where = f" ({t(UI, 'line')} {line})" if line else ""
    color = sys.stderr.isatty() and not os.environ.get("NO_COLOR")
    print(_color("35", f"{head}{where}: " + fill(t(NOTES, key), params), color), file=sys.stderr, flush=True)


def short_message(err, same_line=None):
    """One-line version of an error, for game reviews."""
    key = "plan_lost_short" if err.key == "plan_lost" else err.key
    msg = fill(t(MSG, key), err.params) if key in MSG else key
    if err.line and err.line != same_line:
        msg += f" ({t(UI, 'line')} {err.line})"
    return msg


def _color(code, s, on):
    return f"\033[{code}m{s}\033[0m" if on else s


def render(err, source, filename, color=None):
    """Builds the full human-readable error report."""
    from .values import fmt
    if color is None:
        color = sys.stderr.isatty() and not os.environ.get("NO_COLOR")
    out = []
    head = t(UI, "error")
    if err.line:
        head += f" — {filename}, {t(UI, 'line')} {err.line}"
    out.append(_color("1;31", head, color))

    lines = source.split("\n") if source else []
    if err.line and 1 <= err.line <= len(lines):
        code = lines[err.line - 1].rstrip("\r").replace("\t", "    ")
        num = str(err.line)
        out.append(f"  {num} │ {code}")
        if err.col:
            pad = " " * (len(num) + 3 + err.col - 1)
            out.append(_color("31", "  " + pad + "^" * err.length, color))

    msg = fill(t(MSG, err.key), err.params) if err.key in MSG else err.key
    out.append("  " + msg)
    for d in err.details:
        out.append("     " + d)

    hints = err.hints
    if hints is None:
        hints = [(err.key, {})] if err.key in HINT else []
    if NO_MENTOR:                   # the error stays, the teacher goes quiet (D-036)
        hints = []
    for hkey, hp in hints:
        params = dict(err.params)
        params.update(hp)
        out.append(_color("33", "  " + t(UI, "hint_mark") + " " + fill(t(HINT, hkey), params), color))

    if err.scope is not None:
        shown = []
        s = err.scope
        seen = set()
        while s is not None and s.parent is not None:     # stop at the Weathergirl scope (D-034)
            for name, val in s.vars.items():
                if name not in seen:
                    seen.add(name)
                    shown.append((name, val))
            s = s.parent
        if shown or err.stack:
            out.append("")
            out.append(_color("36", "  " + t(UI, "autopsy"), color))
        if not shown and err.stack:
            out.append("     " + t(UI, "autopsy_empty"))
        for name, val in shown[:12]:
            v = fmt(val, nested=True)
            if len(v) > 60:
                v = v[:57] + "..."
            out.append(f"     {name} = {v}")
        if len(shown) > 12:
            out.append("     " + t(UI, "more_vars").format(n=len(shown) - 12))
        if err.stack:
            # collapse repeats: f → f → f → f  becomes  f ×4
            steps = []
            for n, ln in err.stack:
                label = n if ln is None else f"{n} ({t(UI, 'from_line')} {ln})"
                if steps and steps[-1][0] == label:
                    steps[-1][1] += 1
                else:
                    steps.append([label, 1])
            parts = [t(UI, "main")] + [lab if k == 1 else f"{lab} ×{k}" for lab, k in steps]
            if len(parts) > 8:
                parts = parts[:3] + ["…"] + parts[-4:]
            out.append(_color("36", "  " + t(UI, "path") + " " + " → ".join(parts), color))
    return "\n".join(out)
