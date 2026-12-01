"""Weathergirl — the standard library. Every morning she tells you what's available.
Core functions live here and need no 'use'. Big modules (window, sound...) come later."""

import os
import re as _re
import random as _random
import time as _time
from decimal import Context, Decimal, ROUND_HALF_UP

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
READY_MODULES = {"text", "math", "random", "files"}
MODULE_WORDS = {"files": {"en": "files", "ru": "файлы"}, "window": {"en": "window", "ru": "окно"},
                "sound": {"en": "sound", "ru": "звук"}}

MODULE_OF = {}          # canonical function name -> module it lives in (None = core, always available)
BASE_DIR = "."          # folder of the running program: relative file paths start here


def builtin(name, min_args, max_args=None, module=None):
    def wrap(fn):
        BUILTINS[name] = (fn, min_args, min_args if max_args is None else max_args)
        MODULE_OF[name] = module
        return fn
    return wrap


def install(scope, module=None):
    """Puts functions into the Weathergirl scope: the core at start, a module on `use`."""
    for canon, (fn, mn, mx) in BUILTINS.items():
        if MODULE_OF[canon] != module:
            continue
        b = Builtin(canon, fn, mn, mx)
        scope.vars[canon] = b
        for alias, c in BUILTIN_ALIASES.items():
            if c == canon:
                scope.vars[alias] = b


def module_of_name(name):
    """For hints: which not-yet-used module would give this name?"""
    return MODULE_OF.get(BUILTIN_ALIASES.get(name, name))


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
    s = v.strip().replace(" ", "").replace("_", "")
    # exactly the numbers QUEEN itself can write (plus a sign and a decimal comma): no nan, inf, 1e5, 0x10
    if not _re.fullmatch(r"[+-]?\d+([.,]\d+)?", s):
        raise QueenError("not_a_number", node.line, node.col, length=node.length, text=v)
    s = s.replace(",", ".")
    if "." not in s:
        return int(s)
    f = float(s)
    if f in (float("inf"), float("-inf")):       # 400 digits don't fit a fraction: no silent ∞ (D-034)
        raise QueenError("number_too_big", node.line, node.col, length=node.length)
    return f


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
        r = range(a[0])                       # range(5) -> 0..4, exactly 5 numbers
    else:
        step = 1 if a[1] >= a[0] else -1
        r = range(a[0], a[1] + step, step)    # range(1, 5) -> 1..5 inclusive
    if (r.stop - r.start) * r.step > 2 ** 60:     # can never fit in memory (and len() would overflow)
        raise MemoryError
    return list(r)


@builtin("round", 1, 2)
def _round(a, node, fname):
    want(node, fname, 1, a[0], is_num(a[0]), "number")
    digits = 0
    if len(a) == 2:
        want(node, fname, 2, a[1], is_int(a[1]) and a[1] >= 0, "number")
        digits = a[1]
    x = a[0]
    if is_int(x):                             # a whole number is already exact (D-034)
        if digits == 0:
            return x
        try:
            return float(x)
        except OverflowError:
            raise QueenError("number_too_big", node.line, node.col, length=node.length)
    # school rounding of the number AS SHOWN: 2.5 -> 3, -2.5 -> -3 (not Python's "banker's" 2.5 -> 2)
    d = Decimal(repr(x))
    if d.as_tuple().exponent < -digits:       # only round when there are digits to drop
        d = d.quantize(Decimal(1).scaleb(-digits), rounding=ROUND_HALF_UP, context=Context(prec=1000))
    return int(d) if digits == 0 else float(d)


@builtin("type", 1)
def _type(a, node, fname):
    from . import errors
    return type_name(a[0], errors.DISPLAY)   # part of the program's output, so the program's language


@builtin("wait", 1)
def _wait(a, node, fname):
    want(node, fname, 1, a[0], is_num(a[0]) and a[0] >= 0, "number")
    left = a[0]
    while left > 86400:                       # the OS can't sleep 10 ** 30 seconds in one go (D-034)
        _time.sleep(86400)
        left -= 86400
    _time.sleep(left)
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
    from .king import binop                   # plain left-to-right `+`, same on every Python (D-034)
    total = 0
    for x in a[0]:
        total = binop("+", total, x, node)
    return total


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


# --- module `files` (use files) -------------------------------------------------------
# Relative paths start at the folder of the running program, not wherever you happened to
# launch it from: `save("inventory.json", bag)` lands next to your .qn file.

import json as _json
import difflib as _difflib


def _path(a, node, fname, n=1):
    want(node, fname, n, a[n - 1], isinstance(a[n - 1], str), "text")
    p = os.path.expanduser(a[n - 1])
    return p if os.path.isabs(p) else os.path.join(BASE_DIR, p)


def _file_error(key, node, shown, full, **extra):
    hints = []
    if key == "file_not_found":
        folder = os.path.dirname(full) or "."
        try:
            near = _difflib.get_close_matches(os.path.basename(full), os.listdir(folder), n=1, cutoff=0.6)
        except OSError:
            near = []
        if near:
            hints.append(("did_you_mean", {"s": os.path.join(os.path.dirname(shown), near[0])}))
        hints.append(("file_not_found", {}))
    return QueenError(key, node.line, node.col, length=node.length, hints=hints or None,
                      path=shown, **extra)


def _open(path, mode, node, shown):
    try:
        if os.path.isdir(path):
            raise _file_error("file_is_folder", node, shown, path)
        return open(path, mode, encoding="utf-8")
    except FileNotFoundError:
        if "r" in mode:
            raise _file_error("file_not_found", node, shown, path)
        raise _file_error("folder_not_found", node, shown, path)
    except PermissionError:
        raise _file_error("file_no_permission", node, shown, path)


def _read_text(a, node, fname):
    full = _path(a, node, fname)
    with _open(full, "r", node, a[0]) as f:
        try:
            return f.read()
        except UnicodeDecodeError:
            raise _file_error("file_not_text", node, a[0], full)


def _write_text(a, node, fname, mode):
    full = _path(a, node, fname)
    if not isinstance(a[1], str):
        raise QueenError("write_needs_text", node.line, node.col, length=node.length,
                         fn=fname, type=type_name(a[1]), val=fmt(a[1], nested=True))
    with _open(full, mode, node, a[0]) as f:
        f.write(a[1])
    return None


@builtin("read", 1, module="files")
def _read(a, node, fname):
    return _read_text(a, node, fname)


@builtin("lines", 1, module="files")
def _lines(a, node, fname):
    return _read_text(a, node, fname).splitlines()


@builtin("write", 2, module="files")
def _write(a, node, fname):
    return _write_text(a, node, fname, "w")


@builtin("append", 2, module="files")
def _append(a, node, fname):
    return _write_text(a, node, fname, "a")


@builtin("exists", 1, module="files")
def _exists(a, node, fname):
    return os.path.exists(_path(a, node, fname))


@builtin("delete", 1, module="files")
def _delete(a, node, fname):
    full = _path(a, node, fname)
    if os.path.isdir(full):
        raise _file_error("file_is_folder", node, a[0], full)
    try:
        os.remove(full)
    except FileNotFoundError:
        raise _file_error("file_not_found", node, a[0], full)
    except PermissionError:
        raise _file_error("file_no_permission", node, a[0], full)
    return None


def _to_json(v, where, node):
    """QUEEN value -> JSON-able. Only plain data can be saved; `where` says which part failed."""
    from .values import is_num as _isnum
    if v is None or isinstance(v, (bool, str)) or _isnum(v):
        if isinstance(v, float) and (v != v or v in (float("inf"), float("-inf"))):
            raise QueenError("save_bad", node.line, node.col, length=node.length, where=where, type=fmt(v))
        return v
    if isinstance(v, list):
        return [_to_json(x, f"{where}[{i}]", node) for i, x in enumerate(v)]
    if isinstance(v, dict):
        out = {}
        for k, x in v.items():
            if not isinstance(k, str):
                raise QueenError("save_number_key", node.line, node.col, length=node.length,
                                 where=where, key=fmt(k))
            out[k] = _to_json(x, f'{where}["{k}"]', node)
        return out
    from .values import Instance as _Instance
    raise QueenError("save_bad", node.line, node.col, length=node.length, where=where, type=type_name(v),
                     hints=[("save_bad", {})] if isinstance(v, _Instance) else [])


@builtin("save", 2, module="files")
def _save(a, node, fname):
    full = _path(a, node, fname)
    from . import errors as _errors
    arg = node.args[1] if len(node.args) > 1 else None
    root = arg.name if arg is not None and arg.kind == "Name" else ("значение" if _errors.LANG == "ru" else "value")
    data = _to_json(a[1], root, node)
    text = _json.dumps(data, ensure_ascii=False, indent=2) + "\n"
    with _open(full, "w", node, a[0]) as f:
        f.write(text)
    return None


@builtin("load", 1, 2, module="files")
def _load(a, node, fname):
    """load(path) or load(path, fallback): the fallback is used ONLY when the file doesn't exist.
    A file that exists but is broken is still an error — a damaged save must not vanish silently."""
    if len(a) == 2 and not os.path.exists(_path(a, node, fname)):
        return a[1]
    text = _read_text(a, node, fname)
    try:
        return _json.loads(text)
    except ValueError as e:
        line = getattr(e, "lineno", "?")
        raise QueenError("load_bad", node.line, node.col, length=node.length, path=a[0], at=line)
