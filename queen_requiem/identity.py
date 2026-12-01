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


CHAR_NAMES = {" ": ("пробел", "space"), "\n": ("перенос строки", "newline"), "\t": ("таб", "tab")}


def _bits(byte_values):
    return " ".join(format(b, "08b") for b in byte_values)


def _hex(byte_values):
    return " ".join(format(b, "02x") for b in byte_values)


def inspect(v):
    ru = errors.LANG == "ru"
    L = []
    title = "🔍 лупа" if ru else "🔍 inspect"
    L.append(f"{title}: {fmt(v, nested=True)}")

    if v is None:
        L.append("   " + ("ничего — это пустота. Не ноль и не пустой текст, а отсутствие значения."
                         if ru else "nothing — emptiness. Not zero, not empty text: the absence of a value."))

    elif isinstance(v, bool):
        L.append("   " + (f"тип: {type_name(v)}. Внутри это просто {int(v)} — один бит смысла, хотя занимает целый байт."
                         if ru else f"type: {type_name(v)}. Inside it's just {int(v)} — one bit of meaning in a whole byte."))

    elif is_num(v) and isinstance(v, int):
        L.append("   " + (f"тип: {type_name(v)} (целое)" if ru else f"type: {type_name(v)} (whole)"))
        L.append("   " + ("в двоичной записи: " if ru else "in binary: ") + format(v, "b"))
        if -2**63 <= v < 2**63:
            raw = v.to_bytes(8, "little", signed=True)
            L.append("   " + ("в памяти (8 байт, младший байт первым): " if ru
                              else "in memory (8 bytes, little-endian): ") + _hex(raw))
        else:
            L.append("   " + ("число больше 64 бит — хранится как длинное, без ограничений"
                              if ru else "bigger than 64 bits — stored as an unlimited big number"))

    elif is_num(v):
        raw = struct.pack(">d", v)
        bits = "".join(format(b, "08b") for b in raw)
        L.append("   " + (f"тип: {type_name(v)} (дробное, IEEE 754, 8 байт)" if ru
                          else f"type: {type_name(v)} (fractional, IEEE 754, 8 bytes)"))
        L.append("   " + ("знак | порядок | мантисса: " if ru else "sign | exponent | mantissa: ")
                 + f"{bits[0]} | {bits[1:12]} | {bits[12:]}")
        exact = str(Decimal(v))
        if exact != repr(v) and "E" not in exact:
            exact = exact[:30] + ("…" if len(exact) > 30 else "")
            L.append("   " + (f"на самом деле в памяти лежит: {exact}" if ru else f"what's really stored: {exact}"))
            L.append("   " + ("(дробные числа хранятся в двоичном виде, поэтому почти всегда чуть-чуть неточны)"
                              if ru else "(fractions are stored in binary, so they're almost always slightly off)"))

    elif isinstance(v, str):
        data = v.encode("utf-8")
        L.append("   " + (f"тип: {type_name(v)}, символов: {len(v)}, байт в UTF-8: {len(data)}" if ru
                          else f"type: {type_name(v)}, characters: {len(v)}, UTF-8 bytes: {len(data)}"))
        for ch in v[:12]:
            name = CHAR_NAMES.get(ch)
            shown = (name[0] if ru else name[1]) if name else f"'{ch}'"
            b = ch.encode("utf-8")
            L.append(f"   {shown} → " + ("код" if ru else "code") + f" {ord(ch)} → "
                     + ("байты" if ru else "bytes") + f" {_bits(b)}")
        if len(v) > 12:
            L.append("   " + (f"... и ещё {len(v) - 12} символов" if ru else f"... and {len(v) - 12} more characters"))
        if not v:
            L.append("   " + ("пустой текст — ноль символов" if ru else "empty text — zero characters"))

    elif isinstance(v, list):
        L.append("   " + (f"тип: {type_name(v)}, элементов: {len(v)}" if ru
                          else f"type: {type_name(v)}, items: {len(v)}"))
        for i, x in enumerate(v[:20]):
            L.append(f"   [{i}] = {fmt(x, nested=True)}  ({type_name(x)})")
        if len(v) > 20:
            L.append("   " + (f"... и ещё {len(v) - 20}" if ru else f"... and {len(v) - 20} more"))

    elif isinstance(v, dict):
        L.append("   " + (f"тип: {type_name(v)}, ключей: {len(v)}" if ru else f"type: {type_name(v)}, keys: {len(v)}"))
        for i, (k, x) in enumerate(v.items()):
            if i == 20:
                L.append("   " + (f"... и ещё {len(v) - 20}" if ru else f"... and {len(v) - 20} more"))
                break
            L.append(f"   {fmt(k, nested=True)} → {fmt(x, nested=True)}  ({type_name(x)})")

    elif isinstance(v, Instance):
        chain = " ← ".join(c.name for c in v.cls.chain())
        L.append("   " + (f"объект класса {chain}" if ru else f"object of class {chain}"))
        for k, x in v.fields.items():
            L.append(f"   .{k} = {fmt(x, nested=True)}  ({type_name(x)})")
        methods = _methods(v.cls)
        if methods:
            L.append("   " + ("методы: " if ru else "methods: ") + ", ".join(methods))

    elif isinstance(v, ClassV):
        chain = " ← ".join(c.name for c in v.chain())
        L.append("   " + (f"класс {chain}" if ru else f"class {chain}"))
        L.append("   " + ("поля: " if ru else "fields: ") + (", ".join(v.field_names()) or "—"))
        methods = _methods(v)
        L.append("   " + ("методы: " if ru else "methods: ") + (", ".join(methods) or "—"))

    elif isinstance(v, BoundMethod):
        L.append("   " + (f"метод {v.owner.name}.{v.func.name}, привязан к объекту {fmt(v.obj, nested=True)}" if ru
                          else f"method {v.owner.name}.{v.func.name}, bound to {fmt(v.obj, nested=True)}"))

    elif isinstance(v, Func):
        L.append("   " + (f"твоя функция «{v.name}», параметры: {', '.join(v.params) or 'нет'}, команд внутри: {len(v.body)}"
                          if ru else f"your function '{v.name}', parameters: {', '.join(v.params) or 'none'}, commands inside: {len(v.body)}"))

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
        L.append("   " + ("встроенная функция из Weathergirl" if ru else "built-in function from Weathergirl"))

    return "\n".join(L)
