#!/usr/bin/env python3
"""Differential test of VMOON: `king run` must print exactly what the reference prints — output, error report
(with its autopsy) and exit code — on every test and example program it can run, AND on thousands of
randomly GENERATED programs: arithmetic on small, huge and fractional numbers, texts in several scripts,
lists, dictionaries, functions and recursion, every kind of loop, Weathergirl's functions with good and bad
arguments, `inspect`, `ask`, seeded randomness — in English and in Russian, read in both message languages.

    python3 diff_run.py path/to/king [programs] [seed] [--gc-stress]

With --gc-stress the C engine collects garbage at EVERY statement (KING_GC_STRESS=1): under AddressSanitizer
any object freed while still in use crashes at once instead of hiding.

Programs that write files run in their own copy of the folder per engine, and the files they leave
behind must be the same too. Some runs add --no-mentor.
"""
import contextlib
import io
import os
import random
import re
import shutil
import signal
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "prototype"))

ENV = {"LANG": "C", "LC_ALL": "C", "NO_COLOR": "1", "QUEEN_SEED": "42",
       "QUEEN_LEVEL": "1.0"}   # the prototype is frozen at 1.0: KING shows only what 1.0 has (D-048)
os.environ.update(ENV)
os.environ.pop("QUEEN_LANG", None)

from queen_requiem import cli, errors, weathergirl  # noqa: E402

class Timeout(BaseException):
    pass


def _alarm(signum, frame):
    raise Timeout()


def flags(lang):
    """lang: None, "en", "ru", or "ru-nomentor" / "en-nomentor" / "nomentor" """
    f = []
    if lang and lang.split("-")[0] in ("en", "ru"):
        f += ["--lang", lang.split("-")[0]]
    if lang and "nomentor" in lang:
        f.append("--no-mentor")
    return f


def reference(path, stdin, lang):
    weathergirl._random.seed(42)
    errors._noted.clear()
    errors.NO_MENTOR = False
    out, err = io.StringIO(), io.StringIO()
    args = flags(lang) + ["run", path]
    old_stdin = sys.stdin
    sys.stdin = io.StringIO(stdin)
    signal.signal(signal.SIGALRM, _alarm)
    signal.setitimer(signal.ITIMER_REAL, 10)
    try:
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = cli.main(args)
    except Timeout:
        return None
    finally:
        signal.setitimer(signal.ITIMER_REAL, 0)
        sys.stdin = old_stdin
    return out.getvalue().encode("utf-8"), err.getvalue().encode("utf-8"), code


GC_STRESS = False     # --gc-stress: Episode X collects at every statement


def king(binary, path, stdin, lang):
    args = [binary] + flags(lang) + ["run", path]
    env = dict(os.environ, **ENV)
    if GC_STRESS:
        env["KING_GC_STRESS"] = "1"
    try:
        p = subprocess.run(args, input=stdin.encode("utf-8"), capture_output=True, env=env, timeout=20)
    except subprocess.TimeoutExpired:
        return None
    return p.stdout, p.stderr, p.returncode


# ---------------------------------------------------------------------------- the program generator

KW = {
    "en": {"let": "let", "if": "if", "else": "else", "while": "while", "for": "for each", "in": "in", "not": "not",
           "and": "and", "or": "or", "true": "true", "false": "false", "nothing": "nothing", "func": "func",
           "return": "return", "break": "break", "continue": "continue", "say": "say", "ask": "ask",
           "repeat": "repeat", "times": "times", "inspect": "inspect", "use": "use",
           "plan": "plan", "move": "move", "need": "need", "resign": "resign", "when": "when", "tactic": "tactic",
           "enable": "enable", "disable": "disable", "class": "class", "self": "self", "super": "super",
           "is": "is", "init": "init"},
    "ru": {"let": "запомни", "if": "если", "else": "иначе", "while": "пока", "for": "для каждого", "in": "в",
           "not": "не", "and": "и", "or": "или", "true": "правда", "false": "ложь", "nothing": "ничего",
           "func": "функция", "return": "верни", "break": "хватит", "continue": "дальше", "say": "скажи",
           "ask": "спроси", "repeat": "повтори", "times": "раз", "inspect": "лупа", "use": "используй",
           "plan": "план", "move": "ход", "need": "нужно", "resign": "сдаюсь", "when": "когда", "tactic": "тактика",
           "enable": "включи", "disable": "выключи", "class": "класс", "self": "сам", "super": "родитель",
           "is": "это", "init": "создать"},
}
BUILTIN_RU = {"length": "длина", "split": "разрежь", "join": "склей", "number": "число", "text": "текст",
              "random": "случайное", "push": "добавь", "remove": "убери", "range": "диапазон", "round": "округли",
              "type": "тип", "min": "минимум", "max": "максимум", "sum": "сумма", "keys": "ключи",
              "values": "значения", "get": "возьми", "read": "прочитай", "lines": "строки", "write": "запиши",
              "append": "допиши", "exists": "существует", "delete": "удали", "save": "сохрани", "load": "загрузи"}
FILES = ["a.txt", "b.json", "notes.txt", "a.tx", "b.jsn", "", ".", "a.txt/x", "missing/c.txt", "данные.json",
         "ДАННЫЕ.json", "./a.txt", "../nope.txt"]
TYPES = ["num", "text", "list", "bool", "dict"]
TEXTS = ["", "a", "hi", "QUEEN", "абоба", "ёлка", "Ёж", "😀", "x y  z", " 12 ", "3,5", "1e5", "nan", "a\\tb",
         "日本", "٣", "-7", "1_000", "Requiem!", "{{}}", "  ", "١٢.٥"]
FLOATS = ["0.1", "0.5", "2.5", "3.14", "1.0", "100.0", "0.000123", "123456.789", "2.675", "1.005", "0.3",
          "9007199254740993.0", "1234567890123456789.0", "0.0"]


class Gen:
    def __init__(self, rng):
        self.r = rng
        self.safe = rng.random() < 0.5       # half the programs avoid errors on purpose: they run longer
        self.lang = "ru" if rng.random() < 0.3 else "en"
        self.vars = {}            # name -> type
        self.funcs = []           # (name, nparams)
        self.lines = []
        self.indent = 0
        self.loop = 0
        self.guard = 0
        self.inputs = []
        self.names = 0
        self.moves = 0            # moves we are inside of (need / resign allowed)
        self.in_func = 0
        self.in_rule = 0
        self.rules = 0
        self.plans, self.tactics = [], []
        self.classes = []         # (name, fields, methods: [(name, nparams)])
        self.objects = []         # (variable, class name)
        self.files = False        # `use files` at the top

    def kw(self, k):
        return KW[self.lang][k]

    def bi(self, name):
        if self.lang == "ru" and self.r.random() < 0.7:
            return BUILTIN_RU.get(name, name)
        return name

    def emit(self, s):
        r = self.r
        if r.random() < 0.04:                     # comments of every kind, where they're allowed
            s = r.choice(["/* note */ ", "/*/* nested */*/ "]) + s
        if r.random() < 0.05:
            s += r.choice(["  # why", " // why", " /* why */", " /* a\n" + "    " * self.indent + "   b */"])
        self.lines.append("    " * self.indent + s)
        if r.random() < 0.02:
            self.lines.append(r.choice(["/* the whole", "   block, at any indent */", "// back at the left edge",
                                        "        # far right"]) if r.random() < 0.5 else "/* x */")

    def new_name(self):
        self.names += 1
        base = self.r.choice(["x", "val", "кот", "ёж", "item", "n", "data", "счёт"])
        return f"{base}{self.names}"

    def var_of(self, t):
        names = [n for n, vt in self.vars.items() if vt == t]
        return self.r.choice(names) if names else None

    # ---- expressions
    def expr(self, t, d=0):
        r = self.r
        if not self.safe and r.random() < 0.02:   # the wrong type on purpose: errors must match too
            t = r.choice(TYPES)
        if d > 3 or r.random() < 0.25:
            return self.leaf(t)
        if t == "num":
            k = r.randrange(12)
            if k < 5:
                op = r.choice(["+", "-", "*", "/", "%", "+", "-", "*"])
                right = self.expr('num', d + 1)
                if self.safe and op in "/%":
                    right = r.choice(["3", "7", "0.5", "2", "1000000007", "(-4)"])
                return f"({self.expr('num', d + 1)} {op} {right})"
            if k == 5:
                if self.safe:
                    return f"({r.choice(['2', '3', '7', '10', '1.5', '0.1'])} ** {r.choice(['2', '3', '0', '-1', '10', '64', '200'])})"
                return f"({self.expr('num', d + 1)} ** {r.choice(['2', '3', '0', '-1', '0.5', '10', '64', '200', '-2'])})"
            if k == 6:
                return f"-{self.expr('num', d + 1)}"
            if k == 7:
                return f"{self.bi('length')}({self.expr(r.choice(['text', 'list', 'dict']), d + 1)})"
            if k == 8:
                return f"{self.bi('round')}({self.expr('num', d + 1)}" + (f", {r.randrange(4)})" if r.random() < 0.5 else ")")
            if k == 9:
                return f"{self.bi(r.choice(['min', 'max']))}({self.expr('num', d + 1)}, {self.expr('num', d + 1)})"
            if self.safe:
                return self.leaf("num")
            if k == 10:
                if self.safe:
                    return f"{self.bi('sum')}([{self.leaf('num')}, {self.leaf('num')}])"
                return f"{self.bi('sum')}({self.expr('list', d + 1)})"
            lit = r.choice(["42", "-3,25", "1 000", "0.5", "٣", "x", "12345678901234567890", "+7", "1.", " 5 "])
            return self.bi("number") + '("' + lit + '")'
        if t == "text":
            k = r.randrange(9)
            if k < 2:
                return f"({self.expr('text', d + 1)} + {self.expr('text', d + 1)})"
            if k == 2:
                return '"' + r.choice(["a", "", "Ж"]) + "{" + self.inner() + "}" + r.choice(["!", "", " x"]) + '"'
            if k == 3:
                return f"({self.expr('text', d + 1)} * {r.randrange(4)})"
            if k == 4:
                return f"{self.bi('join')}({self.expr('list', d + 1)}" + (f", {self.leaf('text')})" if r.random() < 0.5 else ")")
            if k == 5:
                return f"{self.bi('text')}({self.expr(r.choice(TYPES), d + 1)})"
            if k == 6:
                return f"{self.bi('type')}({self.expr(r.choice(TYPES + ['nothing']), d + 1)})"
            if k == 7:
                if self.safe:
                    return '"' + r.choice(["abc", "ёжик", "😀!"]) + f'"[{r.randint(-3, 2)}]'
                return f"{self.expr('text', d + 1)}[{r.randint(-3, 4)}]"
            if self.safe:
                return f"{self.bi('random')}([{self.leaf('text')}, {self.leaf('text')}])"
            return f"{self.bi('random')}({self.expr('list', d + 1)})"
        if t == "list":
            k = r.randrange(8)
            if k < 3:
                return "[" + ", ".join(self.expr(r.choice(TYPES), d + 1) for _ in range(r.randrange(4))) + "]"
            if k == 3:
                return f"({self.expr('list', d + 1)} + {self.expr('list', d + 1)})"
            if k == 4:
                return f"{self.bi('range')}({r.randint(-2, 6)}" + (f", {r.randint(-5, 8)})" if r.random() < 0.5 else ")")
            if k == 5:
                sep = ', "' + r.choice([" ", "", "a", ","]) + '")' if r.random() < 0.5 else ")"
                return f"{self.bi('split')}({self.expr('text', d + 1)}" + sep
            if k == 6:
                return f"{self.bi(r.choice(['keys', 'values']))}({self.expr('dict', d + 1)})"
            return f"({self.expr('list', d + 1)} * {r.randrange(3)})"
        if t == "bool":
            k = r.randrange(7)
            if k < 2:
                a = r.choice(["num", "text", "num"])
                return f"({self.expr(a, d + 1)} {r.choice(['<', '>', '<=', '>=', '==', '!=', '='])} {self.expr(a, d + 1)})"
            if k == 2:
                return f"({self.expr(r.choice(TYPES), d + 1)} == {self.expr(r.choice(TYPES), d + 1)})"
            if k == 3:
                box = r.choice(['list', 'text', 'dict'])
                item = ("text" if box != "list" else r.choice(TYPES)) if self.safe else r.choice(TYPES)
                return f"({self.expr(item, d + 1)} {self.kw('in')} {self.expr(box, d + 1)})"
            if k == 4:
                return f"({self.kw('not')} {self.expr('bool', d + 1)})"
            return f"({self.expr('bool', d + 1)} {self.kw(r.choice(['and', 'or']))} {self.expr('bool', d + 1)})"
        if t == "dict":
            if r.random() < 0.7:
                items, used = [], set()
                for _ in range(r.randrange(4)):
                    key = r.choice(["name", "hp", "gold", '"x y"', "1", "2.0", "1.0", '"ёж"', "-3"])
                    norm = key.replace(".0", "")
                    if norm in used and (self.safe or r.random() < 0.8):
                        continue
                    used.add(norm)
                    items.append(f"{key}: {self.expr(r.choice(TYPES), d + 1)}")
                return "{" + ", ".join(items) + "}"
            return self.leaf("dict")
        return self.leaf(t)

    def inner(self):
        """An expression inside {...} of a text: no quotes, no braces."""
        r = self.r
        names = [n for n, t in self.vars.items() if t != "dict"]
        parts = [r.choice(names) if names and r.random() < 0.6 else str(r.randint(-3, 99)) for _ in range(r.randint(1, 2))]
        return f" {r.choice(['+', '*', '-'])} ".join(parts) if len(parts) == 2 else parts[0]

    def leaf(self, t):
        r = self.r
        if r.random() < 0.5:
            v = self.var_of(t)
            if v:
                return v
        if t == "num":
            k = r.randrange(6)
            if k < 2:
                return str(r.randint(0, 20))
            if k == 2:
                return str(r.choice([10 ** r.randint(15, 60) + r.randint(-5, 5), 2 ** 63, 2 ** 63 - 1, 2 ** 64]))
            if k == 3:
                return r.choice(FLOATS)
            if k == 4:
                return f"({r.randint(-9, -1)})"
            return f"{self.bi('random')}({r.randint(-5, 5)}, {r.choice([0, 10, 10 ** 20])})"
        if t == "text":
            return '"' + r.choice(TEXTS) + '"'
        if t == "list":
            return "[" + ", ".join(str(r.randint(0, 9)) for _ in range(r.randrange(4))) + "]"
        if t == "bool":
            return self.kw(r.choice(["true", "false"]))
        if t == "dict":
            return '{"a": 1, "b": [2]}'
        return self.kw("nothing")

    # ---- statements
    def block(self, n):
        self.indent += 1
        for _ in range(n):
            self.stmt()
        self.indent -= 1

    def stmt(self, top=False):
        before = len(self.lines)
        self.stmt1()
        if len(self.lines) == before:
            self.emit(f"{self.kw('say')} {self.expr(self.r.choice(TYPES))}")

    def stmt1(self):
        r = self.r
        top = 28 if self.classes else 24
        k = r.randrange(top + (6 if self.files else 0))
        if k >= top:
            self.file_stmt()
        elif k < 4 or not self.vars:
            t = r.choice(TYPES)
            name = self.new_name()
            self.emit(f"{self.kw('let')} {name} = {self.expr(t)}")
            self.vars[name] = t
        elif k < 6:
            self.emit(f"{self.kw('say')} " + ", ".join(self.expr(r.choice(TYPES)) for _ in range(r.randint(1, 3))))
        elif k == 6:
            self.emit(f"{self.kw('inspect')} {self.expr(r.choice(TYPES), 2)}")
        elif k == 7:
            name, t = r.choice(list(self.vars.items()))
            if t == "loop":
                t = r.choice(TYPES)
                self.vars[name] = t
            if t in ("num", "text", "list") and r.random() < 0.5:
                op = r.choice(["+=", "-=", "*=", "/="]) if t == "num" else "+="
                self.emit(f"{name} {op} {self.expr(t if op == '+=' else 'num', 2)}")
            else:
                self.emit(f"{name} = {self.expr(t, 1)}")
        elif k == 8:
            lst = self.var_of("list")
            if lst and self.safe:
                v = self.leaf("num")
                self.emit(f"{self.bi('push')}({lst}, {v})")
                if r.random() < 0.5:
                    self.emit(f"{lst}[-1] = {self.expr(r.choice(TYPES), 2)}")
                else:
                    self.emit(f"{self.bi('remove')}({lst}, {v})")
            elif lst:
                c = r.randrange(4)
                if c == 0:
                    self.emit(f"{self.bi('push')}({lst}, {self.expr(r.choice(TYPES), 2)})")
                elif c == 1:
                    self.emit(f"{self.bi('remove')}({lst}, {self.expr(r.choice(TYPES), 3)})")
                elif c == 2:
                    self.emit(f"{lst}[{r.randint(-3, 3)}] = {self.expr(r.choice(TYPES), 2)}")
                else:
                    self.emit(f"{lst}[{r.randint(-2, 2)}] += {self.expr('num', 3)}")
        elif k == 9:
            dct = self.var_of("dict")
            if dct:
                c = r.randrange(4) if not self.safe else r.choice([0, 0, 2])
                key = r.choice(['"name"', '"hp"', "1", "1.0", '"zz"'])
                if c == 0:
                    self.emit(f"{dct}[{key}] = {self.expr(r.choice(TYPES), 2)}")
                elif c == 1:
                    self.emit(f"{dct}.{r.choice(['name', 'hp', 'gold', 'nope'])} = {self.expr(r.choice(TYPES), 2)}")
                elif c == 2 and self.safe:
                    self.emit(f"{self.kw('say')} {self.bi('get')}({dct}, {key}, 0), {key} {self.kw('in')} {dct}")
                elif c == 2:
                    self.emit(f"{self.kw('say')} {dct}[{key}], {self.bi('get')}({dct}, {key}, 0)")
                else:
                    self.emit(f"{self.bi('remove')}({dct}, {key})")
        elif k == 10 and self.indent < 3:
            self.emit(f"{self.kw('if')} {self.expr('bool')}:")
            self.block(r.randint(1, 3))
            if r.random() < 0.5:
                self.emit(f"{self.kw('else')}:")
                self.block(r.randint(1, 2))
        elif k == 11 and self.indent < 3:
            var = self.new_name()
            two = r.random() < 0.3
            it = self.expr(r.choice(["list", "text", "dict", "list"]), 2)
            self.emit(f"{self.kw('for')} {var}{', ' + self.new_name() if two else ''} {self.kw('in')} {it}:")
            self.vars[var] = "num" if two else "loop"     # the item's type is unknown
            self.loop += 1
            self.block(r.randint(1, 3))
            if r.random() < 0.3:
                self.indent += 1
                self.emit(f"{self.kw('if')} {self.expr('bool', 2)}: {self.kw(r.choice(['break', 'continue']))}")
                self.indent -= 1
            self.loop -= 1
        elif k == 12 and self.indent < 3:
            counts = ['0', '1', '2', '3', '2.0'] + ([] if self.safe else ['-1', '1.5', 'true'])
            self.emit(f"{self.kw('repeat')} {r.choice(counts)} {self.kw('times')}:")
            self.loop += 1
            self.block(r.randint(1, 2))
            self.loop -= 1
        elif k == 13 and self.indent < 3:
            self.guard += 1
            g = f"guard{self.guard}"
            self.emit(f"{self.kw('let')} {g} = {r.randint(0, 4)}")
            self.emit(f"{self.kw('while')} {g} > 0:")
            self.indent += 1
            self.emit(f"{g} -= 1")
            self.indent -= 1
            self.loop += 1
            self.block(r.randint(1, 2))
            self.loop -= 1
        elif k == 14 and self.funcs:
            name, n = r.choice(self.funcs)
            args = ", ".join(self.expr(r.choice(TYPES), 2) for _ in range(n if r.random() < 0.95 else n + 1))
            self.emit(f"{self.kw('say')} {name}({args})")
        elif k == 15 and self.loop:
            self.emit(f"{self.kw('if')} {self.expr('bool', 2)}: {self.kw(r.choice(['break', 'continue']))}")
        elif k == 16 and r.random() < 0.3:
            self.inputs.append(r.choice(["42", "hello", "", "3,5", "ёж", "  x  "]))
            name = self.new_name()
            prompt = "" if r.random() < 0.3 else " " + self.expr(r.choice(["text", "num"]), 3)
            self.emit(f"{self.kw('let')} {name} = {self.kw('ask')}{prompt}")
            self.vars[name] = "text"
        elif k == 17 and r.random() < 0.5 and self.vars:
            # a typo: the report suggests the right name ("did you mean")
            name = r.choice(list(self.vars))
            bad = list(name)
            i = r.randrange(len(bad))
            op = r.randrange(3)
            if op == 0 and len(bad) > 1:
                del bad[i]
            elif op == 1:
                bad.insert(i, r.choice("xeoёеа_"))
            else:
                bad[i] = r.choice("xeoёеа")
            bad = "".join(bad)
            if bad[0].isdigit():
                bad = "q" + bad
            c = r.randrange(4)
            dct = self.var_of("dict")
            if c == 0:
                self.emit(f"{self.kw('say')} {bad}")
            elif c == 1:
                self.emit(f"{bad} = 1")
            elif c == 2 and dct:
                self.emit(f'{self.kw("say")} {dct}["{r.choice(["nmae", "hP", "gld", "name ", "ёж", "x  y"])}"]')
            elif dct:
                self.emit(f"{dct}.{r.choice(['nmae', 'hp2', 'gold_', 'naem'])} = 1")
            else:
                self.emit(f"{self.kw('say')} {r.choice(['lenght', 'lengt', 'длна', 'sum_', 'rnage', 'raed'])}(1)")
        elif k == 19 and self.indent < 3:
            self.plan()
        elif k == 20 and self.indent < 3 and self.rules < 4:
            self.when()
        elif k == 21 and self.indent < 2 and self.rules < 4:
            self.tactic()
        elif k == 22 and self.tactics:
            self.emit(f"{self.kw(r.choice(['enable', 'enable', 'disable']))} {r.choice(self.tactics)}")
        elif k == 23 and self.plans:
            self.emit(f"{self.kw(r.choice(['say', 'inspect']))} {r.choice(self.plans)}")
        elif k == 24:                             # a new object
            cname, fields, methods = r.choice(self.classes)
            name = self.new_name()
            ctor = next((m for m in methods if m[0] == self.kw("init")), None)
            n = ctor[1] if ctor else r.randint(0, len(fields))
            if r.random() < 0.05:
                n += 1
            self.emit(f"{self.kw('let')} {name} = {cname}({', '.join(self.expr(r.choice(TYPES), 3) for _ in range(n))})")
            self.objects.append((name, cname))
            self.vars[name] = "obj"
        elif k == 25 and self.objects:             # call a method
            obj, cname = r.choice(self.objects)
            _, fields, methods = next(c for c in self.classes if c[0] == cname)
            if methods and r.random() < 0.9:
                m, n = r.choice(methods)
                if m == self.kw("init"):
                    m, n = methods[-1]
                args = ", ".join(self.expr(r.choice(TYPES), 3) for _ in range(n))
                self.emit(f"{self.kw('say')} {obj}.{m}({args})")
            else:
                self.emit(f"{self.kw('say')} {obj}.{r.choice(['nope', 'helath', 'hp2'])}()")
        elif k == 26 and self.objects:             # fields
            obj, cname = r.choice(self.objects)
            _, fields, methods = next(c for c in self.classes if c[0] == cname)
            f = r.choice(fields + ["hpp", "nmae"]) if fields else "nmae"
            c = r.randrange(4)
            if c == 0:
                self.emit(f"{self.kw('say')} {obj}.{f}")
            elif c == 1:
                self.emit(f"{obj}.{f} = {self.expr(r.choice(TYPES), 3)}")
            elif c == 2:
                self.emit(f"{obj}.{f} += {self.expr('num', 3)}")
            else:
                self.emit(f"{self.kw('inspect')} {obj}")
        elif k == 27 and self.objects:             # who is who
            obj, _ = r.choice(self.objects)
            other = r.choice(self.classes)[0]
            right = other if r.random() < 0.95 else r.choice(['"x"', "5"])
            self.emit(f"{self.kw('say')} {obj} {self.kw('is')} {right}, {obj} == {r.choice(self.objects)[0]}, {self.bi('type')}({obj})")
        elif k == 18 and r.random() < 0.2:
            self.emit(f"{self.kw('use')} {r.choice(['text', 'math', 'random', 'текст', 'window', 'нечто'])}")
        else:
            self.emit(f"{self.kw('say')} {self.expr(r.choice(TYPES))}")

    def file_stmt(self):
        """read / lines / write / append / exists / delete / save / load. Safe programs stick to two files
        they create first; the others also try missing files, folders, typos and values that can't be saved."""
        r = self.r
        if self.safe:
            name = '"a.txt"' if r.random() < 0.5 else '"b.json"'
        else:
            name = '"' + r.choice(FILES) + '"' if r.random() < 0.95 else self.expr(r.choice(TYPES), 3)
        c = r.randrange(8)
        if c == 0 or (self.safe and name == '"a.txt"' and c < 3):
            what = self.expr("text", 2) if self.safe or r.random() < 0.9 else self.expr(r.choice(TYPES), 2)
            self.emit(f"{self.bi(r.choice(['write', 'append']))}({name}, {what})")
            if self.safe:
                self.emit(f"{self.kw('say')} {self.bi(r.choice(['read', 'lines']))}({name})")
        elif c == 1:
            self.emit(f"{self.kw('say')} {self.bi(r.choice(['read', 'lines']))}({name})")
        elif c == 2:
            self.emit(f"{self.kw('say')} {self.bi('exists')}({name})")
        elif c == 3 and not self.safe:
            self.emit(f"{self.bi('delete')}({name})")
        elif c in (4, 5):
            if r.random() < 0.5 and self.vars:
                var, t = r.choice(list(self.vars.items()))
                if self.safe and t in ("obj", "loop"):
                    var = self.expr("dict", 2)
            else:
                var = self.expr(r.choice(["list", "dict", "num", "text", "bool"]), 2)
            self.emit(f"{self.bi('save')}({name}, {var})")
            if self.safe:
                self.emit(f"{self.kw('say')} {self.bi('load')}({name}), {self.bi('read')}({name})")
        else:
            fallback = f", {self.expr(r.choice(TYPES), 3)}" if r.random() < 0.5 or self.safe else ""
            if self.safe and name == '"a.txt"':
                return
            v = self.new_name()
            self.emit(f"{self.kw('let')} {v} = {self.bi('load')}({name}{fallback})")
            self.vars[v] = "loop"           # whatever came back: only said or replaced later

    def plan(self):
        r = self.r
        name = f"plan{len(self.plans) + 1}"
        self.emit(f"{self.kw('plan')} {name}:")
        self.indent += 1
        for _ in range(r.randint(1, 3)):
            self.emit(f"{self.kw('move')}:")
            self.indent += 1
            self.moves += 1
            for _ in range(r.randint(1, 3)):
                c = r.randrange(7)
                if c == 0:
                    self.emit(f"{self.kw('need')} {self.expr('bool', 2)}")
                elif c == 1 and r.random() < 0.5:
                    self.emit(f"{self.kw('resign')}" + (" " + self.expr(r.choice(TYPES), 3) if r.random() < 0.5 else ""))
                elif c == 2:
                    self.emit(f"{self.expr('bool', 2)}")                  # a line that may give false: advice
                elif c == 3:
                    self.emit(f"{self.kw('say')} {self.expr(r.choice(TYPES), 2)}")
                elif c == 4 and self.loop and r.random() < 0.4:
                    self.emit(f"{self.kw(r.choice(['break', 'continue']))}")
                elif c == 5 and self.in_func and r.random() < 0.4:
                    self.emit(f"{self.kw('return')} {self.expr(r.choice(TYPES), 3)}")
                else:
                    self.stmt()
            self.moves -= 1
            self.indent -= 1
        if r.random() < 0.6:
            self.emit(f"{self.kw('else')}:")
            self.block(r.randint(1, 2))
        self.indent -= 1
        self.plans.append(name)

    def when(self):
        r = self.r
        self.rules += 1
        self.emit(f"{self.kw('when')} {self.expr('bool', 1)}:")
        saved = (self.loop, self.moves, self.in_func)
        self.loop = self.moves = self.in_func = 0
        self.in_rule += 1
        self.block(r.randint(1, 2))
        self.in_rule -= 1
        self.loop, self.moves, self.in_func = saved

    def tactic(self):
        r = self.r
        name = f"tactic{len(self.tactics) + 1}"
        self.emit(f"{self.kw('tactic')} {name}:")
        self.indent += 1
        for _ in range(r.randint(1, 2)):
            self.when()
        self.indent -= 1
        self.tactics.append(name)

    def functions(self):
        r = self.r
        for _ in range(r.randint(0, 3)):
            name = f"f{len(self.funcs) + 1}"
            n = r.randint(0, 2)
            params = [f"p{i}" for i in range(n)]
            self.emit(f"{self.kw('func')} {name}({', '.join(params)}):")
            saved = dict(self.vars)
            self.in_func = 1
            for p in params:
                self.vars[p] = r.choice(TYPES)
            self.block(r.randint(1, 3))
            self.indent += 1
            self.emit(f"{self.kw('return')} {self.expr(r.choice(TYPES), 1)}")
            self.indent -= 1
            self.vars = saved
            self.in_func = 0
            self.funcs.append((name, n))
        if r.random() < 0.3:                      # recursion, sometimes too deep
            self.emit(f"{self.kw('func')} rec(n):")
            self.indent += 1
            self.emit(f"{self.kw('if')} n <= 0: {self.kw('return')} 0")
            self.emit(f"{self.kw('return')} n + rec(n - 1)")
            self.indent -= 1
            self.funcs.append(("rec", 1))
            self.emit(f"{self.kw('say')} rec({r.choice([5, 50, 398, 399, 400, 1000] if not self.safe else [5, 50, 398])})")

    def classes_(self):
        r = self.r
        for _ in range(r.randint(0, 3) if r.random() < 0.6 else 0):
            cname = r.choice(["Unit", "Mage", "Box", "Кот", "Ёж", "Point"]) + str(len(self.classes) + 1)
            parent = r.choice(self.classes) if self.classes and r.random() < 0.5 else None
            self.emit(f"{self.kw('class')} {cname}" + (f"({parent[0]})" if parent else "") + ":")
            self.indent += 1
            fields = list(parent[1]) if parent else []
            own = []
            for i in range(r.randint(0, 3)):
                fname = r.choice(["hp", "name", "items", "speed", "mana", "имя"]) + str(i)
                if parent and any(fname == m[0] for m in parent[2]):
                    continue
                prev = (fields + own)
                if prev and r.random() < 0.4:
                    default = f"{r.choice(prev)} {r.choice(['+', '*'])} {r.randint(1, 3)}" if r.random() < 0.9 else f"{fname}x + 1"
                else:
                    default = r.choice(["0", "10", '"x"', "[]", "{}", "[1, 2]", self.kw("nothing"), "0.5"])
                self.emit(f"{fname} = {default}")
                own.append(fname)
            fields = fields + [f for f in own if f not in fields]
            methods = list(parent[2]) if parent else []
            saved = dict(self.vars)
            for mi in range(r.randint(0, 3)):
                is_init = mi == 0 and r.random() < 0.4
                mname = self.kw("init") if is_init else r.choice(["hit", "heal", "show", "grow", "сила"]) + str(mi)
                n = r.randint(0, 2)
                params = [f"a{j}" for j in range(n)]
                self.emit(f"{self.kw('func')} {mname}({', '.join(params)}):")
                self.indent += 1
                self.in_func = 1
                for p_ in params:
                    self.vars[p_] = r.choice(TYPES)
                for _ in range(r.randint(1, 3)):
                    c = r.randrange(6)
                    if c == 0 and fields:
                        self.emit(f"{self.kw('self')}.{r.choice(fields)} = {self.expr(r.choice(TYPES), 3)}")
                    elif c == 1:
                        newf = r.choice(["extra", "level", "tag"])
                        self.emit(f"{self.kw('self')}.{newf} = {self.expr(r.choice(TYPES), 3)}")
                    elif c == 2 and fields:
                        self.emit(f"{self.kw('say')} {self.kw('self')}.{r.choice(fields)}, {self.kw('self')}")
                    elif c == 3 and parent and parent[2] and r.random() < 0.6:
                        pm, pn = r.choice(parent[2])
                        self.emit(f"{self.kw('say')} {self.kw('super')}.{pm}({', '.join(self.expr('num', 3) for _ in range(pn))})")
                    elif c == 4 and fields:
                        self.emit(f"{self.kw('self')}.{r.choice(fields)} += {self.expr('num', 3)}")
                    else:
                        self.stmt()
                self.emit(f"{self.kw('return')} {self.kw('self') if r.random() < 0.3 else self.expr(r.choice(TYPES), 2)}")
                self.in_func = 0
                self.indent -= 1
                methods = [m for m in methods if m[0] != mname] + [(mname, n)]
            self.vars = saved
            if not own and len(methods) == len(parent[2] if parent else []):
                self.emit(f"pad{len(self.classes)} = 1")
                fields.append(f"pad{len(self.classes)}")
            self.indent -= 1
            self.classes.append((cname, fields, methods))

    def program(self):
        if self.r.random() < 0.3:
            self.files = True
            self.emit(f"{self.kw('use')} {'файлы' if self.lang == 'ru' else 'files'}")
            if self.safe:
                self.emit(f"{self.bi('write')}(\"a.txt\", \"start\\n\")")
                self.emit(f"{self.bi('save')}(\"b.json\", [])")
        self.classes_()
        self.functions()
        for cname, fields, methods in list(self.classes):     # a few objects to work with
            name = self.new_name()
            ctor = next((m for m in methods if m[0] == self.kw("init")), None)
            n = ctor[1] if ctor else self.r.randint(0, len(fields))
            self.emit(f"{self.kw('let')} {name} = {cname}({', '.join(self.leaf(self.r.choice(TYPES)) for _ in range(n))})")
            self.objects.append((name, cname))
            self.vars[name] = "obj"
        for _ in range(self.r.randint(3, 14)):
            self.stmt(top=True)
        return "\n".join(self.lines) + "\n", "\n".join(self.inputs) + "\n"


# ---------------------------------------------------------------------------- mutants of real programs

SWAPS = [["+", "-", "*", "/", "%", "**"], ["<", ">", "<=", ">=", "==", "!="], ["and", "or"], ["и", "или"],
         ["0", "1", "2", "-1", "0.5", "10", "400", "1000000000000000000000"], ["true", "false", "nothing"],
         ["правда", "ложь", "ничего"], ["break", "continue"], ["[0]", "[1]", "[-1]", "[99]"]]


def semantic_mutant(text, rng):
    """Small changes that usually still parse: another operator, number, word; a line dropped or doubled."""
    lines = text.split("\n")
    for _ in range(rng.randint(1, 3)):
        k = rng.randrange(5)
        i = rng.randrange(len(lines))
        if k == 0 and len(lines) > 1:
            del lines[i]
        elif k == 1:
            lines.insert(i, lines[i])
        else:
            group = rng.choice(SWAPS)
            line = lines[i]
            spots = [(m.start(), w) for w in group for m in re.finditer(r"(?<![\w.])" + re.escape(w) + r"(?![\w.])", line)]
            if spots:
                pos, w = rng.choice(spots)
                lines[i] = line[:pos] + rng.choice(group) + line[pos + len(w):]
    return "\n".join(lines)


# ---------------------------------------------------------------------------- running

def fresh_copy(tmp, src_folder, program, src_text=None):
    """A new folder with the program (and, for real programs, the files next to it):
    each engine gets its own, so what one writes the other never sees."""
    box = os.path.join(tempfile.mkdtemp(dir=tmp), "p")     # one level deeper: "../x" stays ours too
    os.mkdir(box)
    if src_folder:
        for f in os.listdir(src_folder):
            if os.path.isfile(os.path.join(src_folder, f)):
                shutil.copy(os.path.join(src_folder, f), box)
    if src_text is not None:
        with open(os.path.join(box, program), "w", encoding="utf-8") as f:
            f.write(src_text)
    return os.path.join(box, program)


def folder_state(path):
    box = os.path.dirname(os.path.dirname(path))
    out = {}
    for dirpath, _, files in os.walk(box):
        for f in files:
            full = os.path.join(dirpath, f)
            out[os.path.relpath(full, box)] = open(full, "rb").read()
    return out


def compare(binary, copies, stdin, lang, label, stats):
    """copies() gives a fresh copy of the program; both engines run in their own and must print
    the same things AND leave the same files behind."""
    ref_path = copies()
    ref = reference(ref_path, stdin, lang)
    if ref is None:                               # an endless loop (a mutant): nothing to compare
        stats["timeout"] += 1
        return True
    king_path = copies()
    got = king(binary, king_path, stdin, lang)
    if got is None:                               # the reference finished, king didn't: that's a bug
        print(f"✗ {label} (lang={lang}): king never finished")
        return False
    stats["compared"] += 1
    ref_files, king_files = folder_state(ref_path), folder_state(king_path)
    if ref == got and ref_files == king_files:
        return True
    print(f"✗ {label} (lang={lang})")
    for what, a, b in (("stdout", ref[0], got[0]), ("stderr", ref[1], got[1]), ("exit", ref[2], got[2])):
        if a != b:
            print(f"  {what}:\n    reference: {a!r:.600}\n    king:      {b!r:.600}")
    for name in sorted(set(ref_files) | set(king_files)):
        if ref_files.get(name) != king_files.get(name):
            print(f"  file {name}:\n    reference: {ref_files.get(name)!r:.300}\n    king:      {king_files.get(name)!r:.300}")
    return False


def main():
    global GC_STRESS
    argv = [a for a in sys.argv[1:] if a != "--gc-stress"]
    GC_STRESS = len(argv) != len(sys.argv) - 1
    binary = os.path.abspath(argv[0])
    count = int(argv[1]) if len(argv) > 1 else 2000
    seed = int(argv[2]) if len(argv) > 2 else 2026
    rng = random.Random(seed)
    stats = {"compared": 0, "timeout": 0}
    failures = 0
    corpus = []
    for folder in ("tests", "examples", os.path.join("king", "tests", "programs")):
        for dirpath, _, files in os.walk(os.path.join(ROOT, folder)):
            if os.path.exists(os.path.join(dirpath, ".since")):
                continue                      # newer than 1.0: the prototype doesn't know it
            corpus += [os.path.join(dirpath, f) for f in sorted(files) if f.endswith(".qn")]
    with tempfile.TemporaryDirectory(prefix="king-diff-run-") as tmp:
        for path in sorted(corpus):
            stdin = open(path[:-3] + ".in", encoding="utf-8").read() if os.path.exists(path[:-3] + ".in") else ""
            if os.path.exists(path[:-3] + ".args"):
                continue                          # CLI tests: other commands
            for lang in (None, "ru"):
                # fresh copies of the program's folder: programs that write files never touch the repo
                copies = lambda path=path: fresh_copy(tmp, os.path.dirname(path), os.path.basename(path))
                if not compare(binary, copies, stdin, lang, os.path.relpath(path, ROOT), stats):
                    failures += 1
        runnable = [p for p in sorted(corpus) if not os.path.exists(p[:-3] + ".args")]
        for i in range(count // 2):                # mutants of the real programs
            path = rng.choice(runnable)
            stdin = open(path[:-3] + ".in", encoding="utf-8").read() if os.path.exists(path[:-3] + ".in") else ""
            src = semantic_mutant(open(path, encoding="utf-8").read(), rng)
            copies = lambda src=src, i=i: fresh_copy(tmp, None, f"mut{i}.qn", src)   # alone: no fixtures, fine
            if not compare(binary, copies, stdin, rng.choice([None, "ru"]), f"mutant #{i} of {os.path.basename(path)}", stats):
                failures += 1
                keep = os.path.join(os.path.dirname(binary), f"failing_mut_{i}.qn")
                with open(keep, "w", encoding="utf-8") as f:
                    f.write(src)
                print(f"  saved as {keep}")
                if failures > 20:
                    break
        for i in range(count):
            src, stdin = Gen(rng).program()
            copies = lambda src=src, i=i: fresh_copy(tmp, None, f"gen{i}.qn", src)
            lang = rng.choice([None, None, "ru", "en", "nomentor", "ru-nomentor"])
            if not compare(binary, copies, stdin, lang, f"generated #{i}", stats):
                failures += 1
                keep = os.path.join(os.path.dirname(binary), f"failing_run_{i}.qn")
                with open(keep, "w", encoding="utf-8") as f:
                    f.write(src)
                print(f"  saved as {keep}")
                if failures > 20:
                    break
    mode = ", Episode X at every statement" if GC_STRESS else ""
    print(f"ok {stats['compared'] - failures}/{stats['compared']} programs: king run == queen run "
          f"(seed {seed}{mode}; {stats['timeout']} timed out)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
