"""What values look like inside QUEEN and how they are shown to humans."""

from . import errors


class Func:
    def __init__(self, name, params, body, closure):
        self.name = name
        self.params = params
        self.body = body
        self.closure = closure


class Builtin:
    def __init__(self, name, fn, min_args, max_args):
        self.name = name
        self.fn = fn
        self.min_args = min_args
        self.max_args = max_args


def is_num(v):
    return isinstance(v, (int, float)) and not isinstance(v, bool)


def is_int(v):
    return isinstance(v, int) and not isinstance(v, bool)


TYPE_NAMES = {
    "number": ("число", "number"),
    "text": ("текст", "text"),
    "bool": ("правда/ложь", "true/false"),
    "list": ("список", "list"),
    "nothing": ("ничего", "nothing"),
    "func": ("функция", "function"),
}


def type_key(v):
    if v is None:
        return "nothing"
    if isinstance(v, bool):
        return "bool"
    if is_num(v):
        return "number"
    if isinstance(v, str):
        return "text"
    if isinstance(v, list):
        return "list"
    return "func"


def tn(key):
    """Localized type name by key."""
    return errors.t(TYPE_NAMES, key)


def type_name(v):
    return tn(type_key(v))


def _num(v):
    if isinstance(v, float):
        if v != v:
            return "NaN"
        if v in (float("inf"), float("-inf")):
            return "∞" if v > 0 else "-∞"
        if v.is_integer() and abs(v) < 1e16:
            return str(int(v))
        return repr(v)
    return str(v)


def fmt(v, nested=False, _depth=0):
    """Turns a value into text the way a human expects to see it."""
    from .langs import word_for
    if _depth > 20:
        return "[...]"
    if v is None:
        return word_for("nothing", errors.LANG)
    if v is True:
        return word_for("true", errors.LANG)
    if v is False:
        return word_for("false", errors.LANG)
    if is_num(v):
        return _num(v)
    if isinstance(v, str):
        return '"' + v + '"' if nested else v
    if isinstance(v, list):
        return "[" + ", ".join(fmt(x, True, _depth + 1) for x in v) + "]"
    if isinstance(v, Func):
        return f"<{tn('func')} {v.name}({', '.join(v.params)})>"
    if isinstance(v, Builtin):
        return f"<{tn('func')} {word_for(v.name, errors.LANG)} — Weathergirl>"
    return str(v)


def deep_eq(a, b):
    """Equality without surprises: 1 is not true, "1" is not 1."""
    ka, kb = type_key(a), type_key(b)
    if ka != kb:
        return False
    if ka == "list":
        return len(a) == len(b) and all(deep_eq(x, y) for x, y in zip(a, b))
    if ka == "func":
        return a is b
    return a == b
