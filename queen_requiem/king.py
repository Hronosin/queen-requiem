"""KING — the engine. v0 is a simple tree-walking interpreter: slow, dumb, reliable.
Later it becomes a bytecode VM, and BRAIN (JIT) sits on top of it."""

import difflib
import os
import sys
import traceback

from . import errors, identity, weathergirl
from .errors import QueenError
from .langs import LANG_CODES, is_constructor, word_for
from .lexer import lex
from .parser import parse_tokens
from .values import Builtin, BoundMethod, ClassV, Func, Game, Instance, Tactic, Watcher, deep_eq, fmt, is_int, is_key, is_num, type_key, type_name

MAX_DEPTH = 400
if hasattr(sys, "set_int_max_str_digits"):      # the spec promises unlimited integers, text included
    sys.set_int_max_str_digits(0)
MAX_CASCADE = 100     # rules that keep triggering each other
sys.setrecursionlimit(max(sys.getrecursionlimit(), 20000))


class ReturnSignal(Exception):
    def __init__(self, value):
        self.value = value


class BreakSignal(Exception):
    pass


class ContinueSignal(Exception):
    pass


class ResignSignal(Exception):
    def __init__(self, reason):
        self.reason = reason


class NeedSignal(Exception):
    """`need condition` found the condition false: the move fails (D-039)."""
    def __init__(self, text):
        self.text = text


class Scope:
    def __init__(self, parent=None, name="main"):
        self.vars = {}
        self.parent = parent
        self.name = name
        self.self_obj = None    # set in a method call: the object `self` refers to
        self.owner = None       # ...and the class the method belongs to (for `super`)

    def find(self, name):
        s = self
        while s is not None:
            if name in s.vars:
                return s
            s = s.parent
        return None

    def all_names(self):
        names, s = set(), self
        while s is not None:
            names.update(s.vars)
            s = s.parent
        return names


class Ctx:
    def __init__(self, repl=False):
        self.stack = []     # (function name, line it was called from)
        self.repl = repl
        self.watchers = []  # active `when` rules, in the order they were armed
        self.known = {}     # (node, scope) -> Watcher or Tactic, so loops don't duplicate rules.
                            # The objects themselves, not id(): in the REPL a finished chunk's tree is freed
                            # and a new node could get its id (D-044)
        self.in_rule = False
        self.last_value = None   # the value of the last expression statement (for the move advice)


def make_global_scope():
    builtins = Scope(name="builtins")
    weathergirl.install(builtins)
    return Scope(parent=builtins, name="main")


def err(*key_node, **params):
    """err(key, node, hints=..., **message_params)"""
    key, node = key_node
    return QueenError(key, node.line, node.col, length=node.length, **params)


# --- statements ----------------------------------------------------------------

def exec_block(stmts, scope, ctx):
    for s in stmts:
        exec_stmt(s, scope, ctx)


def exec_stmt(node, scope, ctx):
    try:
        STATEMENTS[node.kind](node, scope, ctx)
        if ctx.watchers and not ctx.in_rule:
            check_rules(ctx)
    except QueenError as e:
        if e.scope is None:          # the moment of death: remember what was in memory
            e.scope = scope
            e.stack = list(ctx.stack)
        raise


def s_let(node, scope, ctx):
    scope.vars[node.name] = ev(node.value, scope, ctx)


def s_assign(node, scope, ctx):
    tgt = node.target
    if tgt.kind == "Name":
        owner = scope.find(tgt.name)
        if owner is None:
            hints = [h for h in name_hints(tgt.name, scope) if h[0] != "maybe_new"]
            raise err("not_remembered", tgt, hints=hints + [("not_remembered", {})], name=tgt.name)
        if owner.parent is None:             # the Weathergirl scope (not a function that happens to be called "builtins", D-034)
            raise err("assign_builtin", tgt, name=tgt.name)
        if node.op == "=":
            val = ev(node.value, scope, ctx)
        else:
            val = binop(node.op[0], owner.vars[tgt.name], ev(node.value, scope, ctx), node)
        owner.vars[tgt.name] = val
        return
    obj = ev(tgt.obj, scope, ctx)
    if tgt.kind == "Attr" and isinstance(obj, Instance):   # object.field = ...
        if tgt.name not in obj.fields:
            if obj.cls.find_method(tgt.name)[0] is not None:
                raise err("assign_method", tgt, name=tgt.name, cls=obj.cls.name)
            if tgt.obj.kind == "Self" and node.op == "=":   # inside its class, `self.new = ...` makes a field (D-041)
                obj.fields[tgt.name] = ev(node.value, scope, ctx)
                return
            raise err("obj_new_field", tgt, hints=member_hints(tgt.name, obj) + [("obj_new_field", {})],
                      name=tgt.name, cls=obj.cls.name)
        if node.op == "=":
            obj.fields[tgt.name] = ev(node.value, scope, ctx)
        else:
            obj.fields[tgt.name] = binop(node.op[0], obj.fields[tgt.name], ev(node.value, scope, ctx), node)
        return
    if tgt.kind == "Attr":                       # record.field = ...  (only existing fields)
        d = need_dict(obj, tgt)
        key = tgt.name
        if key not in d:
            raise err("dot_new_key", tgt, hints=key_hints(key, d) + [("dot_new_key", {})], name=key,
                      obj=tgt.obj.name if tgt.obj.kind == "Name" else "…")
    else:
        key = ev(tgt.index, scope, ctx)
        if isinstance(obj, str):
            raise err("text_immutable", tgt)
        if isinstance(obj, dict):                # bag[key] = ...  (creates or updates)
            if not is_key(key):
                raise err("bad_key", tgt.index, type=type_name(key))
            if node.op != "=" and key not in obj:
                raise err("key_missing", tgt.index, hints=key_hints(key, obj) + [("key_missing", {})],
                          k=fmt(key, nested=True))
            d = obj
        else:
            key = check_index(obj, key, tgt)
            d = obj
    if node.op == "=":
        d[key] = ev(node.value, scope, ctx)
    else:
        d[key] = binop(node.op[0], d[key], ev(node.value, scope, ctx), node)


def s_if(node, scope, ctx):
    if need_bool(ev(node.cond, scope, ctx), node.cond):
        exec_block(node.body, scope, ctx)
    elif node.orelse:
        exec_block(node.orelse, scope, ctx)


def run_loop_body(body, scope, ctx):
    """Returns False if the loop must stop (break)."""
    try:
        exec_block(body, scope, ctx)
    except BreakSignal:
        return False
    except ContinueSignal:
        pass
    return True


def s_while(node, scope, ctx):
    while need_bool(ev(node.cond, scope, ctx), node.cond):
        if not run_loop_body(node.body, scope, ctx):
            break


def s_for(node, scope, ctx):
    it = ev(node.iterable, scope, ctx)
    if isinstance(it, dict):
        pairs = list(it.items())              # key, value
    elif isinstance(it, (str, list)):
        pairs = list(enumerate(it))           # index, item  (a copy: changing it inside the loop is safe)
    else:
        raise err("not_iterable", node.iterable, hints=[("not_iterable", {})], type=type_name(it))
    for a, b in pairs:
        if node.var2 is None:
            scope.vars[node.var] = a if isinstance(it, dict) else b   # one name: keys / items
        else:
            scope.vars[node.var] = a
            scope.vars[node.var2] = b
        if not run_loop_body(node.body, scope, ctx):
            break


def s_repeat(node, scope, ctx):
    n = ev(node.count, scope, ctx)
    if isinstance(n, float) and n.is_integer():
        n = int(n)
    if not is_int(n) or n < 0:
        raise err("repeat_bad", node.count, val=fmt(n, nested=True))
    for _ in range(n):
        if not run_loop_body(node.body, scope, ctx):
            break


def s_func(node, scope, ctx):
    scope.vars[node.name] = Func(node.name, node.params, node.body, scope)


# --- classes ----------------------------------------------------------------------

def s_class(node, scope, ctx):
    parent = None
    if node.parent:
        parent = e_name(node.parent_node, scope, ctx)
        if not isinstance(parent, ClassV):
            raise err("not_a_class", node.parent_node, name=node.parent, type=type_name(parent))
    cls = ClassV(node.name, parent, node.line, scope)
    cls.fields = list(parent.fields) if parent else []
    for f in node.fields:
        if parent and parent.find_method(f.name)[0] is not None:
            raise err("class_clash_parent", f, name=f.name, cls=node.name, parent=parent.name)
        entry = (f.name, f.value, scope)
        names = cls.field_names()
        if f.name in names:
            cls.fields[names.index(f.name)] = entry     # a child may change a parent's default
        else:
            cls.fields.append(entry)
    for m in node.methods:
        if m.name in cls.field_names():
            raise err("class_clash_parent", m, name=m.name, cls=node.name, parent=parent.name if parent else "?")
        cls.methods[m.name] = Func(m.name, m.params, m.body, scope)
    depth = sum(1 for _ in cls.chain())
    if depth > 3:
        errors.note("deep_inheritance", node.line, cls=node.name, depth=depth,
                    chain=" ← ".join(c.name for c in cls.chain()))
    scope.vars[node.name] = cls


def instantiate(cls, args, node, ctx):
    obj = Instance(cls)
    for fname, expr, fscope in cls.fields:           # defaults are evaluated for EVERY new object,
        above = Scope(parent=fscope, name=cls.name)  # and see the fields above them (D-041)
        above.vars.update(obj.fields)
        try:
            obj.fields[fname] = ev(expr, above, ctx)
        except QueenError as e:
            if e.key == "not_found" and e.params.get("name") in cls.field_names():
                e.hints = [("field_sees_no_fields", {})]
            raise
    ctor = None
    for c in cls.chain():
        for mname, f in c.methods.items():
            if is_constructor(mname):
                ctor = BoundMethod(f, obj, c)
                break
        if ctor:
            break
    if ctor:
        call_value(ctor, args, node, f"{cls.name}.{ctor.func.name}", ctx)
    else:                                             # no init: values fill the fields in order
        names = cls.field_names()
        if len(args) > len(names):
            raise err("ctor_too_many", node, cls=cls.name, want=len(names),
                      fields=", ".join(names) or "—", got=len(args))
        for fname, value in zip(names, args):
            obj.fields[fname] = value
    return obj


def method_scope(scope):
    s = scope
    while s is not None and s.self_obj is None:
        s = s.parent
    return s


def e_self(node, scope, ctx):
    return method_scope(scope).self_obj


def e_super(node, scope, ctx):
    ms = method_scope(scope)
    parent = ms.owner.parent
    if parent is None:
        raise err("no_parent", node, cls=ms.owner.name)
    f, owner = parent.find_method(node.name)
    if f is None:
        raise err("no_method", node, name=node.name, cls=parent.name)
    return BoundMethod(f, ms.self_obj, owner)


def member_hints(name, obj):
    names = list(obj.fields) + [m for c in obj.cls.chain() for m in c.methods]
    close = difflib.get_close_matches(name, names, n=1, cutoff=0.6)
    return [("did_you_mean", {"s": close[0]})] if close else []


def play_move(move, scope, ctx):
    """Plays one move: its commands in order. Only an error, `resign` or a false `need` fail it (D-039);
    a line that just gives false doesn't — and the Queen says so, because before 0.8 it did."""
    for s in move.body:
        ctx.last_value = None
        exec_stmt(s, scope, ctx)
        if s.kind == "ExprStmt" and ctx.last_value is False:
            errors.note("move_false_ignored", s.line)


def s_plan(node, scope, ctx):
    game = Game(node.name, node.line)
    for i, mv in enumerate(node.moves, 1):
        game.moves.append({"n": i, "line": mv.line, "status": "unplayed", "reason": None})
    try:
        for rec, mv in zip(game.moves, node.moves):
            try:
                play_move(mv, scope, ctx)
            except QueenError as e:               # the move failed: write it down, try the next one
                rec["status"], rec["reason"] = "lost", errors.short_message(e, same_line=rec["line"])
                if e.key == "not_found":          # most likely a typo, not a lost move (D-039)
                    errors.note("move_unknown_name", e.line, n=rec["n"], plan=node.name, name=e.params.get("name"))
                continue
            except NeedSignal as n:
                rec["status"], rec["reason"] = "lost", errors.fill(errors.t(errors.UI, "need_failed"), {"cond": n.text})
                continue
            except ResignSignal as r:
                reason = errors.t(errors.UI, "resigned")
                if r.reason is not None:
                    reason += ": " + fmt(r.reason)
                rec["status"], rec["reason"] = "lost", reason
                continue
            except (ReturnSignal, BreakSignal, ContinueSignal):
                rec["status"], game.won = "ok", True   # leaving the plan via return/break counts as a win
                raise
            rec["status"], game.won = "ok", True
            break
    finally:
        scope.vars[node.name] = game          # the game record is always available for `inspect`
    if not game.won:
        if node.fallback is None:
            e = err("plan_lost", node, name=node.name)
            e.details = identity.review_lines(game)
            raise e
        game.fallback = True
        exec_block(node.fallback, scope, ctx)


# --- watchers (`when`) and tactics -------------------------------------------------

def rule_label(w):
    from .langs import word_for
    when = word_for("when", errors.LANG)
    return f"{w.tactic.name}: {when}" if w.tactic else when


def check_rules(ctx):
    """Called after every statement. A rule fires when its condition goes from false to true."""
    ctx.in_rule = True
    try:
        for _ in range(MAX_CASCADE):
            fired = False
            for w in list(ctx.watchers):
                if w not in ctx.watchers:          # switched off by another rule meanwhile
                    continue
                try:
                    now = need_bool(ev(w.node.cond, w.scope, ctx), w.node.cond)
                except QueenError as e:
                    if e.scope is None:
                        e.scope, e.stack = w.scope, list(ctx.stack)
                    raise
                if now and not w.last:
                    w.last = True
                    w.fired += 1
                    fired = True
                    ctx.stack.append((f"{rule_label(w)} ({errors.t(errors.UI, 'line')} {w.node.line})", None))
                    try:
                        exec_block(w.node.body, w.scope, ctx)
                    finally:
                        ctx.stack.pop()
                else:
                    w.last = now
            if not fired:
                return
        w = ctx.watchers[0] if ctx.watchers else None
        raise QueenError("rule_storm", w.node.line if w else None, w.node.col if w else None, n=MAX_CASCADE)
    finally:
        ctx.in_rule = False


def arm(w, ctx):
    w.last = False                    # already true right now? then it fires on the next check
    if w not in ctx.watchers:
        ctx.watchers.append(w)


def s_when(node, scope, ctx):
    key = (node, scope)
    w = ctx.known.get(key)
    if w is None or w.scope is not scope:
        w = Watcher(node, scope)
        ctx.known[key] = w
        arm(w, ctx)                   # executing the same `when` again (in a loop) keeps the rule as is


def s_tactic(node, scope, ctx):
    key = (node, scope)
    t = ctx.known.get(key)
    if t is None or t.scope is not scope:
        t = Tactic(node.name, node.line, scope)
        t.rules = [Watcher(r, scope, t) for r in node.rules]
        ctx.known[key] = t
    scope.vars[node.name] = t         # starts disabled: `enable name` to switch it on


def s_switch(node, scope, ctx):
    owner = scope.find(node.name)
    if owner is None:
        raise err("not_found", node.name_tok_node, hints=name_hints(node.name, scope), name=node.name)
    t = owner.vars[node.name]
    if not isinstance(t, Tactic):
        raise err("not_a_tactic", node, name=node.name, type=type_name(t))
    if node.on:
        t.active = True
        for w in t.rules:
            arm(w, ctx)
    else:
        t.active = False
        ctx.watchers = [w for w in ctx.watchers if w.tactic is not t]


def forget_rules(scope, ctx):
    """A function call ended: its local rules and tactics die with it."""
    if any(w.scope is scope for w in ctx.watchers):
        for w in ctx.watchers:
            if w.scope is scope and w.tactic:
                w.tactic.active = False
        ctx.watchers = [w for w in ctx.watchers if w.scope is not scope]
    for key in [k for k in ctx.known if k[1] is scope]:
        del ctx.known[key]


def s_resign(node, scope, ctx):
    raise ResignSignal(None if node.reason is None else ev(node.reason, scope, ctx))


def s_need(node, scope, ctx):
    if not need_bool(ev(node.cond, scope, ctx), node.cond):
        raise NeedSignal(node.cond_text)


def s_return(node, scope, ctx):
    raise ReturnSignal(None if node.value is None else ev(node.value, scope, ctx))


def s_break(node, scope, ctx):
    raise BreakSignal()


def s_continue(node, scope, ctx):
    raise ContinueSignal()


def s_say(node, scope, ctx):
    print(" ".join(fmt(ev(a, scope, ctx)) for a in node.args), flush=True)


def s_inspect(node, scope, ctx):
    print(identity.inspect(ev(node.expr, scope, ctx)), flush=True)


def s_use(node, scope, ctx):
    mod = weathergirl.MODULES.get(node.name.lower())
    if mod is None:
        names = sorted({k for k, v in weathergirl.MODULES.items()
                        if (errors.LANG == "ru") == any("а" <= c <= "я" for c in k)})
        raise err("module_unknown", node, name=node.name, list=", ".join(names))
    if mod not in weathergirl.READY_MODULES:
        raise err("module_not_ready", node, name=node.name)
    root = scope
    while root.parent is not None:
        root = root.parent
    weathergirl.install(root, mod)          # e.g. `use files` brings read/write/save/... into scope


def s_expr(node, scope, ctx):
    v = ev(node.expr, scope, ctx)
    ctx.last_value = v
    if ctx.repl and v is not None:      # in the REPL, show the result of an expression
        print(fmt(v, nested=True))


STATEMENTS = {
    "Let": s_let, "Assign": s_assign, "If": s_if, "While": s_while, "For": s_for,
    "Repeat": s_repeat, "Func": s_func, "Return": s_return, "Break": s_break,
    "Continue": s_continue, "Say": s_say, "Inspect": s_inspect, "Use": s_use,
    "ExprStmt": s_expr, "Plan": s_plan, "Resign": s_resign, "Need": s_need,
    "When": s_when, "Tactic": s_tactic, "Switch": s_switch, "Class": s_class,
}


# --- expressions ---------------------------------------------------------------

def ev(node, scope, ctx):
    return EXPRESSIONS[node.kind](node, scope, ctx)


def e_name(node, scope, ctx):
    owner = scope.find(node.name)
    if owner is None:
        raise err("not_found", node, hints=name_hints(node.name, scope), name=node.name)
    return owner.vars[node.name]


def name_hints(name, scope):
    mod = weathergirl.module_of_name(name)
    if mod:                                  # a real function, just not switched on yet
        words = weathergirl.MODULE_WORDS.get(mod, {})
        return [("needs_use", {"use": word_for("use", errors.DISPLAY),
                               "mod": words.get(errors.DISPLAY, mod), "name": name})]
    names = scope.all_names()
    hints = []
    flat = name.replace("ё", "е").replace("Ё", "Е")
    for n in names:
        if n != name and n.replace("ё", "е").replace("Ё", "Е") == flat:
            return [("yo_hint", {"s": n})]
    close = difflib.get_close_matches(name, list(names), n=1, cutoff=0.7)
    if close:
        hints.append(("did_you_mean", {"s": close[0]}))
    hints.append(("maybe_new", {}))
    return hints


def e_interp(node, scope, ctx):
    return "".join(p if isinstance(p, str) else fmt(ev(p, scope, ctx)) for p in node.parts)


def e_bin(node, scope, ctx):
    a = ev(node.left, scope, ctx)
    b = ev(node.right, scope, ctx)
    op = node.op
    if op == "==":
        return deep_eq(a, b)
    if op == "!=":
        return not deep_eq(a, b)
    if op in ("<", ">", "<=", ">="):
        if not ((is_num(a) and is_num(b)) or (isinstance(a, str) and isinstance(b, str))):
            chained = isinstance(a, bool) and node.left.kind == "Bin" and node.left.op in ("<", ">", "<=", ">=")
            raise err("cant_compare", node, hints=[("no_chain", {})] if chained else None,
                      a_type=type_name(a), b_type=type_name(b), op=op)
        return {"<": a < b, ">": a > b, "<=": a <= b, ">=": a >= b}[op]
    return binop(op, a, b, node)


def looks_numeric(v):
    if not isinstance(v, str):
        return False
    try:
        float(v.strip().replace(",", "."))
        return True
    except ValueError:
        return False


def type_mix(op, a, b, node):
    hints = []
    if isinstance(a, str) or isinstance(b, str):
        if looks_numeric(a) or looks_numeric(b):
            hints.append(("numeric_text", {}))
        if op == "+" and (is_num(a) or is_num(b)):
            hints.append(("text_join", {}))
    return err("type_mix", node, hints=hints, op=op, a_type=type_name(a), b_type=type_name(b),
               a=fmt(a, nested=True), b=fmt(b, nested=True))


def binop(op, a, b, node):
    try:
        r = _binop(op, a, b, node)
    except OverflowError:
        raise err("number_too_big", node)
    except MemoryError:
        raise err("out_of_memory", node)
    if isinstance(r, float) and (r != r or r in (float("inf"), float("-inf"))):
        raise err("number_too_big", node)       # no silent ∞ / NaN
    return r


def _binop(op, a, b, node):
    if op == "+":
        if is_num(a) and is_num(b):
            return a + b
        if isinstance(a, str) and isinstance(b, str):
            return a + b
        if isinstance(a, list) and isinstance(b, list):
            return a + b
        raise type_mix(op, a, b, node)
    if op == "*":
        if isinstance(a, (str, list)) and is_int(b) and b >= 0:
            return a * b
        if isinstance(b, (str, list)) and is_int(a) and a >= 0:
            return b * a
    if not (is_num(a) and is_num(b)):
        raise type_mix(op, a, b, node)
    if op == "-":
        return a - b
    if op == "*":
        return a * b
    if op in ("/", "%") and b == 0:
        raise err("div_zero", node)
    if op == "/":
        if is_int(a) and is_int(b) and a % b == 0:
            return a // b
        return a / b
    if op == "%":
        return a % b
    if op == "**":
        if a == 0 and b < 0:
            raise err("div_zero", node)
        if a < 0 and isinstance(b, float) and b == b and abs(b) != float("inf") and not b.is_integer():
            # Python would quietly answer with a complex number; QUEEN has none (D-034)
            raise err("pow_fraction", node, a=fmt(a, nested=True), b=fmt(b, nested=True))
        return a ** b
    raise err("internal", node, msg=f"unknown operator {op}")


def need_bool(v, node):
    if isinstance(v, bool):
        return v
    hints = [("need_bool", {})]
    if isinstance(v, list):
        hints = [("list_bool", {})]
    raise err("need_bool", node, hints=hints, type=type_name(v), val=fmt(v, nested=True))


def e_logic(node, scope, ctx):
    a = need_bool(ev(node.left, scope, ctx), node.left)
    if node.op == "and" and not a:
        return False
    if node.op == "or" and a:
        return True
    return need_bool(ev(node.right, scope, ctx), node.right)


def e_not(node, scope, ctx):
    return not need_bool(ev(node.expr, scope, ctx), node.expr)


def e_neg(node, scope, ctx):
    v = ev(node.expr, scope, ctx)
    if not is_num(v):
        raise err("neg_bad", node, type=type_name(v), val=fmt(v, nested=True))
    return -v


def e_is(node, scope, ctx):
    """value is Class: an object of that class or of one of its children (D-041)."""
    v = ev(node.left, scope, ctx)
    c = ev(node.right, scope, ctx)
    if not isinstance(c, ClassV):
        raise err("is_needs_class", node.right, type=type_name(c))
    return isinstance(v, Instance) and any(k is c for k in v.cls.chain())


def e_in(node, scope, ctx):
    item = ev(node.left, scope, ctx)
    box = ev(node.right, scope, ctx)
    if isinstance(box, dict):
        found = is_key(item) and item in box
    elif isinstance(box, list):
        found = any(deep_eq(item, x) for x in box)
    elif isinstance(box, str) and isinstance(item, str):
        found = item in box
    else:
        raise err("not_iterable", node.right, type=type_name(box))
    return found != node.negate


def check_index(obj, idx, node):
    if not isinstance(obj, (list, str)):
        raise err("not_indexable", node, type=type_name(obj))
    if isinstance(idx, float) and idx.is_integer():
        idx = int(idx)
    if not is_int(idx):
        raise err("index_type", node, type=type_name(idx), val=fmt(idx, nested=True))
    n = len(obj)
    if not -n <= idx < n:
        hints = [("index_empty", {})] if n == 0 else None
        raise err("index_range", node, hints=hints, idx=idx, n=n, last=n - 1)
    return idx


def need_dict(obj, node):
    if not isinstance(obj, dict):
        raise err("dot_not_dict", node, type=type_name(obj), name=node.name)
    return obj


def key_hints(key, d):
    texts = [k for k in d if isinstance(k, str)]
    if isinstance(key, str):
        close = difflib.get_close_matches(key, texts, n=1, cutoff=0.6)
        if close:
            return [("did_you_mean", {"s": close[0]})]
    return []


def e_index(node, scope, ctx):
    obj = ev(node.obj, scope, ctx)
    idx = ev(node.index, scope, ctx)
    if isinstance(obj, dict):
        if not is_key(idx):
            raise err("bad_key", node, type=type_name(idx))
        if idx not in obj:
            raise err("key_missing", node, hints=key_hints(idx, obj) + [("key_missing", {})],
                      k=fmt(idx, nested=True))
        return obj[idx]
    return obj[check_index(obj, idx, node)]


def e_attr(node, scope, ctx):
    obj = ev(node.obj, scope, ctx)
    if isinstance(obj, Instance):
        if node.name in obj.fields:
            return obj.fields[node.name]
        f, owner = obj.cls.find_method(node.name)
        if f is not None:
            return BoundMethod(f, obj, owner)
        raise err("no_member", node, hints=member_hints(node.name, obj), name=node.name, cls=obj.cls.name)
    d = need_dict(obj, node)
    if node.name not in d:
        raise err("key_missing", node, hints=key_hints(node.name, d) + [("key_missing", {})],
                  k=fmt(node.name, nested=True))
    return d[node.name]


def e_dict(node, scope, ctx):
    d = {}
    for kn, vn in node.pairs:
        k = ev(kn, scope, ctx)
        if not is_key(k):
            raise err("bad_key", kn, type=type_name(k))
        if k in d:
            raise err("dup_key", kn, k=fmt(k, nested=True))
        d[k] = ev(vn, scope, ctx)
    return d


def e_call(node, scope, ctx):
    f = ev(node.callee, scope, ctx)
    args = [ev(a, scope, ctx) for a in node.args]
    fname = node.callee.name if node.callee.kind in ("Name", "Attr", "Super") else "?"
    return call_value(f, args, node, fname, ctx)


def call_value(f, args, node, fname, ctx):
    if isinstance(f, Builtin):
        if not f.min_args <= len(args) <= f.max_args:
            want = str(f.min_args) if f.min_args == f.max_args else f"{f.min_args}–{f.max_args}"
            raise err("builtin_arity", node, name=fname, want=want, got=len(args))
        try:
            return f.fn(args, node, fname)
        except MemoryError:                  # e.g. range(10 ** 12): reported at the call (D-034)
            raise err("out_of_memory", node)
    if isinstance(f, ClassV):
        return instantiate(f, args, node, ctx)
    bound = None
    if isinstance(f, BoundMethod):
        bound, f = f, f.func
    if isinstance(f, Func):
        label = f"{bound.owner.name}.{f.name}" if bound else f.name
        if len(args) != len(f.params):
            raise err("func_arity", node, name=label, want=len(f.params),
                      params=", ".join(f.params) or "—", got=len(args))
        if len(ctx.stack) >= MAX_DEPTH:
            raise err("too_deep", node)
        local = Scope(parent=f.closure, name=f.name)
        if bound:
            local.self_obj, local.owner = bound.obj, bound.owner
        for p, a in zip(f.params, args):
            local.vars[p] = a
        ctx.stack.append((label, node.line))
        try:
            exec_block(f.body, local, ctx)
        except ReturnSignal as r:
            return r.value
        finally:
            ctx.stack.pop()
            forget_rules(local, ctx)
        return None
    raise err("not_callable", node, name=fname, type=type_name(f))


def e_ask(node, scope, ctx):
    prompt = "" if node.prompt is None else fmt(ev(node.prompt, scope, ctx))
    if prompt and not prompt.endswith(" "):
        prompt += " "
    try:
        return input(prompt)
    except EOFError:
        return ""


EXPRESSIONS = {
    "Num": lambda n, s, c: n.value,
    "Str": lambda n, s, c: n.value,
    "Const": lambda n, s, c: n.value,
    "List": lambda n, s, c: [ev(x, s, c) for x in n.items],
    "Name": e_name, "Interp": e_interp, "Bin": e_bin, "Logic": e_logic, "Not": e_not,
    "Neg": e_neg, "In": e_in, "Is": e_is, "Index": e_index, "Call": e_call, "Ask": e_ask,
    "Attr": e_attr, "Dict": e_dict, "Self": e_self, "Super": e_super,
}


# --- running a program -----------------------------------------------------------

def code_lang(source, lexres=None):
    """The language the program is written in, by its keywords. None if it can't tell."""
    if lexres is not None:
        if lexres.counts["en"] != lexres.counts["ru"]:
            return "en" if lexres.counts["en"] > lexres.counts["ru"] else "ru"
        return None
    return "ru" if any("а" <= c.lower() <= "я" or c in "ёЁ" for c in source) else None


def system_lang():
    """The language of the person at the keyboard: QUEEN_LANG, then the system locale."""
    v = os.environ.get("QUEEN_LANG", "").lower()
    if v in LANG_CODES:
        return v
    for var in ("LC_ALL", "LC_MESSAGES", "LANG"):
        v = os.environ.get(var, "")
        if v:
            code = v[:2].lower()
            return code if code in LANG_CODES else None
    return None


def choose_langs(source, lexres, lang, keep_display):
    """DISPLAY follows the program (so its output never depends on who runs it);
    LANG (messages for the human) follows --lang, then the system, then the program."""
    display = code_lang(source, lexres)
    if display is None:
        display = errors.DISPLAY if keep_display else ("ru" if code_lang(source) else "en")
    errors.DISPLAY = display
    errors.LANG = lang or system_lang() or display


def report(e, source, filename):
    print(errors.render(e, source, filename), file=sys.stderr, flush=True)


def check_source(source, filename="<code>", lang=None, ast=False):
    """`queen check`: lex and parse only (no running). Reports compile errors exactly like a run does;
    with ast=True prints the parse tree in the canonical form both engines share (astdump.py)."""
    from .astdump import dump_program
    source = source.lstrip("\ufeff")
    try:
        lexres = lex(source)
    except QueenError as e:
        choose_langs(source, None, lang, False)
        report(e, source, filename)
        return False
    choose_langs(source, lexres, lang, False)
    try:
        body = parse_tokens(lexres.tokens)
    except QueenError as e:
        report(e, source, filename)
        return False
    if ast and body:
        print(dump_program(body))
    return True


def run_source(source, filename="<code>", lang=None, scope=None, ctx=None, base_dir=None):
    """Runs QUEEN code. Returns True if everything went fine."""
    weathergirl.BASE_DIR = base_dir or os.getcwd()
    source = source.lstrip("\ufeff")
    scope = scope or make_global_scope()
    ctx = ctx or Ctx()
    try:
        lexres = lex(source)
    except QueenError as e:
        choose_langs(source, None, lang, ctx.repl)
        report(e, source, filename)
        return False
    choose_langs(source, lexres, lang, ctx.repl)
    try:
        body = parse_tokens(lexres.tokens)
        exec_block(body, scope, ctx)
        return True
    except QueenError as e:
        report(e, source, filename)
    except MemoryError:
        report(QueenError("out_of_memory"), source, filename)
    except RecursionError:
        line = ctx.stack[-1][1] if ctx.stack and ctx.stack[-1][1] else None
        e = QueenError("too_deep", line, 1)
        report(e, source, filename)
    except KeyboardInterrupt:
        print("\n" + errors.t(errors.UI, "interrupted"), file=sys.stderr)
    except BrokenPipeError:   # output was cut off (e.g. `queen x.qn | head`) — not an error
        sys.stderr.close()
    except Exception as ex:   # a bug in QUEEN itself, not in the user's code
        if os.environ.get("QUEEN_DEBUG"):
            traceback.print_exc()
        report(QueenError("internal", msg=f"{type(ex).__name__}: {ex}"), source, filename)
    return False
