"""Weathergirl — the standard library. Every morning she tells you what's available.
Core functions live here and need no 'use'. Big modules (window, sound...) come later."""

import os
import random as _random
import time as _time
from decimal import Decimal, ROUND_HALF_UP

from .errors import QueenError
from .langs import BUILTIN_ALIASES
from .values import Builtin, fmt, is_num, is_int, is_key, tn, type_name, deep_eq

BUILTINS = {}

if os.environ.get("QUEEN_SEED"):            # reproducible randomness (used by `queen test`)
    _random.seed(int(os.environ["QUEEN_SEED"]))

# module name (any language) -> canonical module name
MODULES = {
    "text": "text", "текст": "text",
    "math": "math", "математика": "math",
    "random": "random", "случайное": "random",
    "files": "files", "файлы": "files",
    "window": "window", "окно": "window",
    "sound": "sound", "звук": "sound",
}
READY_MODULES = {"text", "math", "random"}   # already built into the core


def builtin(name, min_args, max_args=None):
    def wrap(fn):
        BUILTINS[name] = (fn, min_args, min_args if max_args is None else max_args)
        return fn
    return wrap


def install(scope):
    for canon, (fn, mn, mx) in BUILTINS.items():
        b = Builtin(canon, fn, mn, mx)
        scope.vars[canon] = b
        for alias, c in BUILTIN_ALIASES.items():
            if c == canon:
                scope.vars[alias] = b


def want(node, fname, n, value, ok, *kinds):
    if not ok:
        raise QueenError("bad_arg", node.line, node.col, length=node.length, fn=fname, n=n,
                         want=" / ".join(tn(k) for k in kinds), got=type_name(value),
                         val=fmt(value, nested=True))


# --- the functions themselves -------------------------------------------------

@builtin("length", 1)
def _length(a, node, fname):
    want(node, fname, 1, a[0], isinstance(a[0], (str, list, dict)), "text", "list", "dict")
    return len(a[0])


@builtin("split", 1, 2)
def _split(a, node, fname):
    want(node, fname, 1, a[0], isinstance(a[0], str), "text")
    if len(a) == 1 or a[1] is None:
        return a[0].split()
    want(node, fname, 2, a[1], isinstance(a[1], str), "text")
    if a[1] == "":
        return list(a[0])
    return a[0].split(a[1])


@builtin("join", 1, 2)
def _join(a, node, fname):
    want(node, fname, 1, a[0], isinstance(a[0], list), "list")
    sep = ""
    if len(a) == 2:
        want(node, fname, 2, a[1], isinstance(a[1], str), "text")
        sep = a[1]
    return sep.join(fmt(x) for x in a[0])


@builtin("number", 1)
def _number(a, node, fname):
    v = a[0]
    if is_num(v):
        return v
    want(node, fname, 1, v, isinstance(v, str), "text", "number")
    s = v.strip().replace(",", ".").replace(" ", "")
    try:
        return int(s)
    except ValueError:
        pass
    try:
        return float(s)
    except ValueError:
        raise QueenError("not_a_number", node.line, node.col, length=node.length, text=v)


@builtin("text", 1)
def _text(a, node, fname):
    return fmt(a[0])


@builtin("random", 0, 2)
def _random_fn(a, node, fname):
    if not a:
        return _random.random()
    if len(a) == 1:
        want(node, fname, 1, a[0], isinstance(a[0], list), "list")
        if not a[0]:
            raise QueenError("empty_choice", node.line, node.col, length=node.length)
        return _random.choice(a[0])
    want(node, fname, 1, a[0], is_int(a[0]), "number")
    want(node, fname, 2, a[1], is_int(a[1]), "number")
    lo, hi = sorted((a[0], a[1]))
    return _random.randint(lo, hi)


@builtin("push", 2)
def _push(a, node, fname):
    want(node, fname, 1, a[0], isinstance(a[0], list), "list")
    a[0].append(a[1])
    return None


@builtin("remove", 2)
def _remove(a, node, fname):
    if isinstance(a[0], dict):                       # remove(dict, key)
        if is_key(a[1]) and a[1] in a[0]:
            del a[0][a[1]]
            return None
        raise QueenError("key_missing", node.line, node.col, length=node.length, hints=[],
                         k=fmt(a[1], nested=True))
    want(node, fname, 1, a[0], isinstance(a[0], list), "list", "dict")
    for i, x in enumerate(a[0]):
        if deep_eq(x, a[1]):
            del a[0][i]
            return None
    raise QueenError("remove_missing", node.line, node.col, length=node.length, val=fmt(a[1], nested=True))


@builtin("range", 1, 2)
def _range(a, node, fname):
    for i, v in enumerate(a):
        want(node, fname, i + 1, v, is_int(v), "number")
    if len(a) == 1:
        return list(range(a[0]))              # range(5) -> 0..4, exactly 5 numbers
    step = 1 if a[1] >= a[0] else -1
    return list(range(a[0], a[1] + step, step))   # range(1, 5) -> 1..5 inclusive


@builtin("round", 1, 2)
def _round(a, node, fname):
    want(node, fname, 1, a[0], is_num(a[0]), "number")
    digits = 0
    if len(a) == 2:
        want(node, fname, 2, a[1], is_int(a[1]) and a[1] >= 0, "number")
        digits = a[1]
    # school rounding: 2.5 -> 3, -2.5 -> -3 (not Python's "banker's" 2.5 -> 2)
    q = Decimal(1).scaleb(-digits)
    r = Decimal(str(a[0])).quantize(q, rounding=ROUND_HALF_UP)
    return int(r) if digits == 0 else float(r)


@builtin("type", 1)
def _type(a, node, fname):
    from . import errors
    return type_name(a[0], errors.DISPLAY)   # part of the program's output, so the program's language


@builtin("wait", 1)
def _wait(a, node, fname):
    want(node, fname, 1, a[0], is_num(a[0]) and a[0] >= 0, "number")
    _time.sleep(a[0])
    return None


def _items(a, node, fname):
    items = a[0] if len(a) == 1 and isinstance(a[0], list) else list(a)
    if not items:
        raise QueenError("empty_choice", node.line, node.col, length=node.length)
    ok = all(is_num(x) for x in items) or all(isinstance(x, str) for x in items)
    want(node, fname, 1, items, ok, "number", "text")
    return items


@builtin("min", 1, 99)
def _min(a, node, fname):
    return min(_items(a, node, fname))


@builtin("max", 1, 99)
def _max(a, node, fname):
    return max(_items(a, node, fname))


@builtin("sum", 1)
def _sum(a, node, fname):
    want(node, fname, 1, a[0], isinstance(a[0], list) and all(is_num(x) for x in a[0]), "list")
    return sum(a[0])


@builtin("keys", 1)
def _keys(a, node, fname):
    want(node, fname, 1, a[0], isinstance(a[0], dict), "dict")
    return list(a[0].keys())


@builtin("values", 1)
def _values(a, node, fname):
    want(node, fname, 1, a[0], isinstance(a[0], dict), "dict")
    return list(a[0].values())


@builtin("get", 2, 3)
def _get(a, node, fname):
    """get(dict, key[, fallback]) — like dict[key], but gives the fallback (or nothing) instead of an error."""
    want(node, fname, 1, a[0], isinstance(a[0], dict), "dict")
    fallback = a[2] if len(a) == 3 else None
    return a[0].get(a[1], fallback) if is_key(a[1]) else fallback
