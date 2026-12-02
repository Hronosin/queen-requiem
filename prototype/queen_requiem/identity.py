"""identity — the magnifying glass. Shows what any value really is, down to the bytes."""

import struct
from decimal import Decimal

from . import errors
from .values import BoundMethod, Builtin, ClassV, Func, Game, Instance, Tactic, fmt, is_num, type_name

def _methods(cls):
    """Methods visible on a class, most derived first; overridden parent methods are hidden."""
    seen, out = set(), []
    for c in cls.chain():
        for m, f in c.methods.items():
            if m not in seen:
                seen.add(m)
                out.append(f"{m}({', '.join(f.params)})" + (f" ← {c.name}" if c is not cls else ""))
    return out


def review_lines(game):
    """The game review of a plan: one line per move, plus the way out if it was played."""
    t = lambda key, **p: errors.fill(errors.t(errors.UI, key), p)
    lines = []
    for m in game.moves:
        status = {"ok": t("move_ok"), "lost": t("move_lost"), "unplayed": t("move_unplayed")}[m["status"]]
        line = f"{t('move_word')} {m['n']} ({t('line_word')} {m['line']}): {status}"
        if m["reason"]:
            line += f" — {m['reason']}"
        lines.append(line)
    if game.fallback:
        lines.append(t("fallback_played"))
    return lines


CHAR_NAMES = {" ": "char_space", "\n": "char_newline", "\t": "char_tab"}


def _bits(byte_values):
    return " ".join(format(b, "08b") for b in byte_values)


def _hex(byte_values):
    return " ".join(format(b, "02x") for b in byte_values)


def T(key, **params):
    """A line of the magnifying glass, from lang/messages.<code> [inspect], in the message language."""
    return errors.fill(errors.t(errors.CATALOG["inspect"], key), params)


def inspect(v):
    L = [T("title", v=fmt(v, nested=True))]
    add = lambda key, **p: L.append("   " + T(key, **p))

    if v is None:
        add("nothing")

    elif isinstance(v, bool):
        add("bool", type=type_name(v), bit=int(v))

    elif is_num(v) and isinstance(v, int):
        add("int_type", type=type_name(v))
        add("int_binary", bits=format(v, "b"))
        if -2**63 <= v < 2**63:
            add("int_memory", bytes=_hex(v.to_bytes(8, "little", signed=True)))
        else:
            add("int_big")

    elif is_num(v):
        bits = "".join(format(b, "08b") for b in struct.pack(">d", v))
        add("float_type", type=type_name(v))
        add("float_bits", sign=bits[0], exp=bits[1:12], mant=bits[12:])
        exact = str(Decimal(v))
        if exact != repr(v) and "E" not in exact:
            add("float_exact", exact=exact[:30] + ("…" if len(exact) > 30 else ""))
            add("float_note")

    elif isinstance(v, str):
        add("text_type", type=type_name(v), chars=len(v), bytes=len(v.encode("utf-8")))
        for ch in v[:12]:
            shown = T(CHAR_NAMES[ch]) if ch in CHAR_NAMES else f"'{ch}'"
            add("char", ch=shown, code=ord(ch), bits=_bits(ch.encode("utf-8")))
        if len(v) > 12:
            add("text_more", n=len(v) - 12)
        if not v:
            add("text_empty")

    elif isinstance(v, list):
        add("list_type", type=type_name(v), n=len(v))
        for i, x in enumerate(v[:20]):
            add("item", i=i, v=fmt(x, nested=True), type=type_name(x))
        if len(v) > 20:
            add("more", n=len(v) - 20)

    elif isinstance(v, dict):
        add("dict_type", type=type_name(v), n=len(v))
        for i, (k, x) in enumerate(v.items()):
            if i == 20:
                add("more", n=len(v) - 20)
                break
            add("pair", k=fmt(k, nested=True), v=fmt(x, nested=True), type=type_name(x))

    elif isinstance(v, Instance):
        add("object", chain=" ← ".join(c.name for c in v.cls.chain()))
        for k, x in v.fields.items():
            add("field", name=k, v=fmt(x, nested=True), type=type_name(x))
        methods = _methods(v.cls)
        if methods:
            add("methods", list=", ".join(methods))

    elif isinstance(v, ClassV):
        add("class", chain=" ← ".join(c.name for c in v.chain()))
        add("fields", list=", ".join(v.field_names()) or "—")
        add("methods", list=", ".join(_methods(v)) or "—")

    elif isinstance(v, BoundMethod):
        add("bound", owner=v.owner.name, name=v.func.name, obj=fmt(v.obj, nested=True))

    elif isinstance(v, Func):
        add("func", name=v.name, params=", ".join(v.params) or T("no_params"), n=len(v.body))

    elif isinstance(v, Game):
        L.append("   " + errors.fill(errors.t(errors.UI, "game_title"), {"name": v.name}))
        for line in review_lines(v):
            L.append("   " + line)

    elif isinstance(v, Tactic):
        state = errors.t(errors.UI, "on" if v.active else "off")
        L.append("   " + errors.fill(errors.t(errors.UI, "tactic_title"), {"name": v.name, "state": state}))
        for i, w in enumerate(v.rules, 1):
            L.append("   " + errors.fill(errors.t(errors.UI, "rule_line"),
                                         {"n": i, "line": w.node.line, "cond": w.node.cond_text, "fired": w.fired}))

    elif isinstance(v, Builtin):
        add("builtin")

    return "\n".join(L)
