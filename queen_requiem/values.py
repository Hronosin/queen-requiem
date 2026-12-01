"""What values look like inside QUEEN and how they are shown to humans."""

from . import errors


class Func:
    def __init__(self, name, params, body, closure):
        self.name = name
        self.params = params
        self.body = body
        self.closure = closure


class Game:
    """The record of a played plan: which moves were tried and how each went."""
    def __init__(self, name, line):
        self.name = name
        self.line = line
        self.moves = []        # dicts: {"n", "line", "status": ok|lost|unplayed, "reason"}
        self.won = False       # some move succeeded
        self.fallback = False  # the fail: block was played

    def winning_move(self):
        for m in self.moves:
            if m["status"] == "ok":
                return m["n"]
        return None


class Watcher:
    """One `when` rule, alive in a particular scope."""
    def __init__(self, node, scope, tactic=None):
        self.node = node
        self.scope = scope
        self.tactic = tactic
        self.last = False      # was the condition true at the previous check?
        self.fired = 0


class Tactic:
    """A named, switchable group of `when` rules."""
    def __init__(self, name, line, scope):
        self.name = name
        self.line = line
        self.scope = scope
        self.rules = []        # Watchers
        self.active = False


class ClassV:
    """A class: an ordered list of fields with default expressions, and methods."""
    def __init__(self, name, parent, line, scope):
        self.name = name
        self.parent = parent
        self.line = line
        self.scope = scope
        self.fields = []        # (name, default expression node, scope to evaluate it in), parent's first
        self.methods = {}       # own methods: name -> Func

    def chain(self):
        c = self
        while c is not None:
            yield c
            c = c.parent

    def find_method(self, name):
        for c in self.chain():
            if name in c.methods:
                return c.methods[name], c
        return None, None

    def field_names(self):
        return [f[0] for f in self.fields]


class Instance:
    """An object: a fixed set of fields (declared by its class) plus the class's methods."""
    def __init__(self, cls):
        self.cls = cls
        self.fields = {}


class BoundMethod:
    def __init__(self, func, obj, owner):
        self.func = func
        self.obj = obj
        self.owner = owner      # the class where the method was found (for `super`)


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
    "bool": ("логическое", "boolean"),
    "list": ("список", "list"),
    "dict": ("словарь", "dictionary"),
    "nothing": ("ничего", "nothing"),
    "func": ("функция", "function"),
    "game": ("партия", "game"),
    "tactic": ("тактика", "tactic"),
    "class": ("класс", "class"),
    "object": ("объект", "object"),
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
    if isinstance(v, dict):
        return "dict"
    if isinstance(v, Game):
        return "game"
    if isinstance(v, Tactic):
        return "tactic"
    if isinstance(v, ClassV):
        return "class"
    if isinstance(v, Instance):
        return "object"
    return "func"


def tn(key, lang=None):
    """Localized type name by key (message language unless another is given)."""
    pair = TYPE_NAMES[key]
    return pair[0] if (lang or errors.LANG) == "ru" else pair[1]


def type_name(v, lang=None):
    if isinstance(v, Instance):
        return v.cls.name          # an object's type is its class
    return tn(type_key(v), lang)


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


def fmt(v, nested=False, _depth=0, _seen=None):
    """Turns a value into text the way a human expects to see it."""
    from .langs import word_for
    lang = errors.DISPLAY       # values speak the language of the program, not of the reader
    if isinstance(v, (list, dict, Instance)):
        _seen = _seen or set()
        if id(v) in _seen:      # a list that contains itself: show the loop, don't print forever
            return "[...]" if isinstance(v, list) else "{...}"
        _seen = _seen | {id(v)}
    if _depth > 100:
        return "[...]"
    if v is None:
        return word_for("nothing", lang)
    if v is True:
        return word_for("true", lang)
    if v is False:
        return word_for("false", lang)
    if is_num(v):
        return _num(v)
    if isinstance(v, str):
        return '"' + v + '"' if nested else v
    if isinstance(v, list):
        return "[" + ", ".join(fmt(x, True, _depth + 1, _seen) for x in v) + "]"
    if isinstance(v, dict):
        return "{" + ", ".join(f"{fmt(k, True)}: {fmt(x, True, _depth + 1, _seen)}" for k, x in v.items()) + "}"
    if isinstance(v, Func):
        return f"<{tn('func', lang)} {v.name}({', '.join(v.params)})>"
    if isinstance(v, Builtin):
        return f"<{tn('func', lang)} {word_for(v.name, lang)} — Weathergirl>"
    if isinstance(v, Game):
        if v.won:
            state = f"✓ {word_for('move', lang)} {v.winning_move()}"
        else:
            state = "✗ " + word_for("fail", lang)
        return f"<{tn('game', lang)} {v.name}: {state}>"
    if isinstance(v, Instance):
        inner = ", ".join(f"{k}: {fmt(x, True, _depth + 1, _seen)}" for k, x in v.fields.items())
        return f"{v.cls.name}{{{inner}}}"
    if isinstance(v, ClassV):
        return f"<{tn('class', lang)} {v.name}>"
    if isinstance(v, BoundMethod):
        return f"<{tn('func', lang)} {v.owner.name}.{v.func.name}({', '.join(v.func.params)})>"
    if isinstance(v, Tactic):
        state = ("вкл" if v.active else "выкл") if lang == "ru" else ("on" if v.active else "off")
        return f"<{tn('tactic', lang)} {v.name}: {state}, {len(v.rules)} × {word_for('when', lang)}>"
    return str(v)


def deep_eq(a, b, _seen=None):
    """Equality without surprises: 1 is not true, "1" is not 1."""
    if a is b:
        return True
    ka, kb = type_key(a), type_key(b)
    if ka != kb:
        return False
    if ka in ("list", "dict"):
        pair = (id(a), id(b))
        _seen = _seen or set()
        if pair in _seen:       # already comparing these two further up: cycles are equal so far
            return True
        _seen = _seen | {pair}
    if ka == "list":
        return len(a) == len(b) and all(deep_eq(x, y, _seen) for x, y in zip(a, b))
    if ka == "dict":
        return a.keys() == b.keys() and all(deep_eq(a[k], b[k], _seen) for k in a)
    if ka == "func":
        return a is b
    return a == b


def is_key(v):
    """Dictionary keys: text or number (not true/false — they would collide with 1 and 0)."""
    return isinstance(v, str) or is_num(v)
