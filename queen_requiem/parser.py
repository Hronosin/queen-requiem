"""Parser: turns tokens into a tree (AST) that the KING engine walks."""

from .errors import QueenError
from .lexer import lex

ASSIGN_OPS = ("=", "+=", "-=", "*=", "/=")
COMPARE_OPS = ("==", "=", "!=", "<", ">", "<=", ">=")
END_KINDS = ("NEWLINE", "EOF", "DEDENT")


class Node:
    def __init__(self, kind, tok, **fields):
        self.kind = kind
        self.line = tok.line
        self.col = tok.col
        self.length = max(1, len(tok.raw or ""))
        self.__dict__.update(fields)

    def __repr__(self):
        return f"<{self.kind} @{self.line}>"


class Parser:
    def __init__(self, tokens):
        self.toks = tokens
        self.pos = 0
        self.func_depth = 0
        self.loop_depth = 0
        self.move_depth = 0
        self.in_method = False
        self.in_rule = False

    # --- helpers ---
    def peek(self, k=0):
        return self.toks[min(self.pos + k, len(self.toks) - 1)]

    def next(self):
        tok = self.peek()
        self.pos += 1
        return tok

    def is_kw(self, value, k=0):
        tok = self.peek(k)
        return tok.kind == "KW" and tok.value == value

    def source_text(self, start):
        """The code of tokens start..pos as written: the spaces between tokens on a line are kept
        (`length(xs) > 0`, not `length ( xs ) > 0`); a line break becomes one space."""
        out, prev = [], None
        for t in self.toks[start:self.pos]:
            if prev is not None:
                if t.line == prev.line:
                    out.append(" " * max(0, t.col - (prev.col + len(prev.raw))))
                else:
                    out.append(" ")
            out.append(t.raw)
            prev = t
        return "".join(out)

    def is_op(self, value, k=0):
        tok = self.peek(k)
        return tok.kind == "OP" and tok.value == value

    def at_end(self):
        return self.peek().kind in END_KINDS

    def fail(self, key, tok, **params):
        raise QueenError(key, tok.line, tok.col, length=len(tok.raw or "") or 1, **params)

    def expect_name(self, key, **params):
        tok = self.peek()
        if tok.kind == "KW":
            self.fail("kw_not_value", tok, word=tok.raw)
        if tok.kind != "NAME":
            self.fail(key, tok, **params)
        return self.next()

    def expect_close(self, ch):
        if not self.is_op(ch):
            self.fail("expected_close", self.peek(), ch=ch)
        return self.next()

    # --- program and blocks ---
    def program(self):
        body = []
        while self.peek().kind != "EOF":
            tok = self.peek()
            if tok.kind == "NEWLINE":
                self.next()
                continue
            if tok.kind == "INDENT":
                self.fail("unexpected_indent", tok)
            body.append(self.statement())
        return body

    def block(self, loop=False):
        if not self.is_op(":"):
            self.fail("missing_colon", self.peek())
        self.next()
        if loop:
            self.loop_depth += 1
        try:
            if self.peek().kind != "NEWLINE":           # inline: if x: say 1
                return [self.statement()]
            self.next()
            if self.peek().kind != "INDENT":
                self.fail("expected_block", self.peek())
            self.next()
            body = []
            while self.peek().kind not in ("DEDENT", "EOF"):
                if self.peek().kind == "NEWLINE":
                    self.next()
                    continue
                if self.peek().kind == "INDENT":
                    self.fail("unexpected_indent", self.peek())
                body.append(self.statement())
            if self.peek().kind == "DEDENT":
                self.next()
            return body
        finally:
            if loop:
                self.loop_depth -= 1

    def end_statement(self):
        tok = self.peek()
        if tok.kind == "NEWLINE":
            self.next()
        elif tok.kind not in ("EOF", "DEDENT"):
            self.fail("extra_stuff", tok, got=tok.raw)

    # --- statements ---
    def statement(self):
        tok = self.peek()
        if tok.kind == "KW":
            v = tok.value
            if v == "if":
                return self.if_statement()
            if v == "while":
                self.next()
                cond = self.expression()
                return Node("While", tok, cond=cond, body=self.block(loop=True))
            if v == "for":
                self.next()
                var = self.expect_name("for_needs_name", kw=tok.raw)
                var2 = None
                if self.is_op(","):                  # for each key, value in dict / index, item in list
                    self.next()
                    var2 = self.expect_name("for_needs_name", kw=tok.raw).value
                if not self.is_kw("in"):
                    self.fail("for_needs_in", self.peek())
                self.next()
                it = self.expression()
                return Node("For", tok, var=var.value, var2=var2, iterable=it, body=self.block(loop=True))
            if v == "repeat":
                self.next()
                count = self.expression()
                if self.is_kw("times"):
                    self.next()
                return Node("Repeat", tok, count=count, body=self.block(loop=True))
            if v == "func":
                return self.func_statement()
            if v == "plan":
                return self.plan_statement()
            if v == "when":
                return self.when_statement()
            if v == "class":
                return self.class_statement()
            if v == "tactic":
                return self.tactic_statement()
            if v == "else":
                self.fail("else_without_if", tok, kw=tok.raw)
            if v == "move":
                self.fail("move_outside_plan", tok, kw=tok.raw)

            if v == "let":
                self.next()
                name = self.expect_name("let_needs_name", kw=tok.raw)
                if not self.is_op("="):
                    self.fail("let_needs_eq", self.peek(), name=name.value)
                self.next()
                node = Node("Let", tok, name=name.value, value=self.expression())
            elif v == "return":
                if self.func_depth == 0:
                    self.fail("flow_in_rule" if self.in_rule else "return_outside", tok, kw=tok.raw)
                self.next()
                node = Node("Return", tok, value=None if self.at_end() else self.expression())
            elif v in ("break", "continue"):
                if self.loop_depth == 0:
                    self.fail("flow_in_rule" if self.in_rule else v + "_outside", tok, kw=tok.raw)
                self.next()
                node = Node(v.capitalize(), tok)
            elif v == "resign":
                if self.move_depth == 0:
                    self.fail("flow_in_rule" if self.in_rule else "resign_outside", tok, kw=tok.raw)
                self.next()
                node = Node("Resign", tok, reason=None if self.at_end() else self.expression())
            elif v == "need":
                if self.move_depth == 0:
                    self.fail("flow_in_rule" if self.in_rule else "need_outside", tok, kw=tok.raw)
                self.next()
                start = self.pos
                cond = self.expression()
                node = Node("Need", tok, cond=cond, cond_text=self.source_text(start))
            elif v in ("enable", "disable"):
                self.next()
                name = self.expect_name("switch_needs_name", kw=tok.raw)
                node = Node("Switch", tok, name=name.value, on=(v == "enable"),
                            name_tok_node=Node("Name", name, name=name.value))
            elif v == "say":
                self.next()
                node = Node("Say", tok, args=[] if self.at_end() else self.expr_list())
            elif v == "inspect":
                self.next()
                node = Node("Inspect", tok, expr=self.expression())
            elif v == "use":
                self.next()
                name = self.expect_name("use_needs_name", kw=tok.raw)
                node = Node("Use", tok, name=name.value)
            else:
                node = self.simple_statement()
        else:
            node = self.simple_statement()
        self.end_statement()
        return node

    def if_statement(self):
        tok = self.next()
        cond = self.expression()
        body = self.block()
        orelse = None
        if self.is_kw("else"):
            self.next()
            if self.is_kw("if"):
                orelse = [self.if_statement()]
            else:
                orelse = self.block()
        return Node("If", tok, cond=cond, body=body, orelse=orelse)

    def func_statement(self):
        tok = self.next()
        name = self.expect_name("func_needs_name", kw=tok.raw)
        if not self.is_op("("):
            self.fail("func_needs_paren", self.peek(), name=name.value)
        self.next()
        params = []
        if not self.is_op(")"):
            while True:
                params.append(self.expect_name("param_needs_name").value)
                if self.is_op(","):
                    self.next()
                    continue
                break
        self.expect_close(")")
        self.func_depth += 1
        saved_loop, self.loop_depth = self.loop_depth, 0
        saved_move, self.move_depth = self.move_depth, 0
        saved_rule, self.in_rule = self.in_rule, False
        try:
            body = self.block()
        finally:
            self.func_depth -= 1
            self.loop_depth = saved_loop
            self.move_depth = saved_move
            self.in_rule = saved_rule
        return Node("Func", tok, name=name.value, params=params, body=body)

    def class_statement(self):
        """class Name [(Parent)]:  fields (name = default) and methods (func ...)."""
        tok = self.next()
        name = self.expect_name("class_needs_name", kw=tok.raw)
        parent = parent_tok = None
        if self.is_op("("):
            self.next()
            parent_tok = self.expect_name("class_parent_needs_name")
            parent = parent_tok.value
            self.expect_close(")")
        if not self.is_op(":"):
            self.fail("missing_colon", self.peek())
        self.next()
        if self.peek().kind != "NEWLINE" or self.peek(1).kind != "INDENT":
            self.fail("class_needs_block", self.peek())
        self.next()
        self.next()
        fields, methods, seen = [], [], {}
        while self.peek().kind not in ("DEDENT", "EOF"):
            t = self.peek()
            if t.kind == "NEWLINE":
                self.next()
                continue
            if self.is_kw("func"):
                saved, self.in_method = self.in_method, True
                try:
                    m = self.func_statement()
                finally:
                    self.in_method = saved
                member, mtok = m.name, t
                methods.append(m)
            elif self.is_kw("let") or (t.kind == "NAME" and self.is_op("=", 1)):
                if self.is_kw("let"):
                    self.next()
                mtok = self.expect_name("field_needs_name")
                if not self.is_op("="):
                    self.fail("let_needs_eq", self.peek(), name=mtok.value)
                self.next()
                value = self.expression()
                self.end_statement()
                member = mtok.value
                fields.append(Node("Field", mtok, name=member, value=value))
            else:
                self.fail("class_bad_line", t, got=t.raw or "?")
            if member in seen:
                self.fail("class_clash", mtok, name=member, cls=name.value)
            seen[member] = True
        if self.peek().kind == "DEDENT":
            self.next()
        return Node("Class", tok, name=name.value, parent=parent,
                    parent_node=Node("Name", parent_tok, name=parent) if parent_tok else None,
                    fields=fields, methods=methods)

    def when_statement(self):
        """when condition: block — a rule that fires each time the condition BECOMES true."""
        tok = self.next()
        start = self.pos
        cond = self.expression()
        text = self.source_text(start)
        # a rule is not part of the program's flow: no return/break/continue/resign inside
        saved = (self.func_depth, self.loop_depth, self.move_depth, self.in_rule)
        self.func_depth = self.loop_depth = self.move_depth = 0
        self.in_rule = True
        try:
            body = self.block()
        finally:
            self.func_depth, self.loop_depth, self.move_depth, self.in_rule = saved
        return Node("When", tok, cond=cond, cond_text=text, body=body)

    def tactic_statement(self):
        """tactic name: a switchable group of when-rules (starts disabled)."""
        tok = self.next()
        name = self.expect_name("tactic_needs_name", kw=tok.raw)
        if not self.is_op(":"):
            self.fail("missing_colon", self.peek())
        self.next()
        if self.peek().kind != "NEWLINE":
            self.fail("tactic_needs_block", self.peek())
        self.next()
        if self.peek().kind != "INDENT":
            self.fail("tactic_needs_block", self.peek())
        self.next()
        rules = []
        while self.peek().kind not in ("DEDENT", "EOF"):
            t = self.peek()
            if t.kind == "NEWLINE":
                self.next()
                continue
            if not self.is_kw("when"):
                self.fail("tactic_bad_line", t, got=t.raw or "?")
            rules.append(self.when_statement())
        if self.peek().kind == "DEDENT":
            self.next()
        if not rules:
            self.fail("tactic_needs_rule", tok, name=name.value)
        return Node("Tactic", tok, name=name.value, rules=rules)

    def plan_statement(self):
        """plan name:
               move: ...
               move: ...
               else: ...      (optional, last: what to do if no move worked)"""
        tok = self.next()
        name = self.expect_name("plan_needs_name", kw=tok.raw)
        if not self.is_op(":"):
            self.fail("missing_colon", self.peek())
        self.next()
        if self.peek().kind != "NEWLINE":
            self.fail("plan_needs_block", self.peek())
        self.next()
        if self.peek().kind != "INDENT":
            self.fail("plan_needs_block", self.peek())
        self.next()
        moves, fallback = [], None
        while self.peek().kind not in ("DEDENT", "EOF"):
            t = self.peek()
            if t.kind == "NEWLINE":
                self.next()
                continue
            if fallback is not None:
                self.fail("else_not_last", t)
            if self.is_kw("move"):
                self.next()
                self.move_depth += 1
                try:
                    body = self.block()
                finally:
                    self.move_depth -= 1
                moves.append(Node("Move", t, body=body))
            elif self.is_kw("else"):
                self.next()
                fallback = self.block()
            elif t.kind == "NAME" and t.value.lower() in ("fail", "провал") and self.is_op(":", 1):
                self.fail("plan_fail_renamed", t, got=t.raw)      # the 0.7 spelling (D-039)
            else:
                self.fail("plan_bad_line", t, got=t.raw or "?")
        if self.peek().kind == "DEDENT":
            self.next()
        if not moves:
            self.fail("plan_needs_move", tok, name=name.value)
        return Node("Plan", tok, name=name.value, moves=moves, fallback=fallback)

    def simple_statement(self):
        start = self.pos
        tok = self.peek()
        if tok.kind == "NAME" or self.is_kw("self"):       # possible assignment target
            target = self.postfix()
            op = self.peek()
            if op.kind == "OP" and op.value in ASSIGN_OPS:
                self.next()
                if target.kind not in ("Name", "Index", "Attr"):
                    self.fail("bad_target", tok)
                return Node("Assign", tok, target=target, op=op.value, value=self.expression())
            self.pos = start
        return Node("ExprStmt", tok, expr=self.expression())

    # --- expressions ---
    def expr_list(self):
        items = [self.expression()]
        while self.is_op(","):
            self.next()
            items.append(self.expression())
        return items

    def expression(self):
        return self.or_expr()

    def or_expr(self):
        left = self.and_expr()
        while self.is_kw("or"):
            tok = self.next()
            left = Node("Logic", tok, op="or", left=left, right=self.and_expr())
        return left

    def and_expr(self):
        left = self.not_expr()
        while self.is_kw("and"):
            tok = self.next()
            left = Node("Logic", tok, op="and", left=left, right=self.not_expr())
        return left

    def not_expr(self):
        if self.is_kw("not"):
            tok = self.next()
            return Node("Not", tok, expr=self.not_expr())
        return self.comparison()

    def comparison(self):
        left = self.additive()
        while True:
            tok = self.peek()
            if tok.kind == "OP" and tok.value in COMPARE_OPS:
                self.next()
                op = "==" if tok.value == "=" else tok.value   # '=' inside a condition means "equals"
                left = Node("Bin", tok, op=op, left=left, right=self.additive())
            elif self.is_kw("in"):
                self.next()
                left = Node("In", tok, negate=False, left=left, right=self.additive())
            elif self.is_kw("is"):
                self.next()
                left = Node("Is", tok, left=left, right=self.additive())
            elif self.is_kw("not") and self.is_kw("in", 1):
                self.next()
                self.next()
                left = Node("In", tok, negate=True, left=left, right=self.additive())
            else:
                return left

    def additive(self):
        left = self.term()
        while self.is_op("+") or self.is_op("-"):
            tok = self.next()
            left = Node("Bin", tok, op=tok.value, left=left, right=self.term())
        return left

    def term(self):
        left = self.unary()
        while self.is_op("*") or self.is_op("/") or self.is_op("%"):
            tok = self.next()
            left = Node("Bin", tok, op=tok.value, left=left, right=self.unary())
        return left

    def unary(self):
        if self.is_op("-"):
            tok = self.next()
            return Node("Neg", tok, expr=self.unary())
        return self.power()

    def power(self):
        base = self.postfix()
        if self.is_op("**"):
            tok = self.next()
            return Node("Bin", tok, op="**", left=base, right=self.unary())
        return base

    def postfix(self):
        node = self.primary()
        while True:
            if self.is_op("("):
                tok = self.next()
                args = [] if self.is_op(")") else self.expr_list()
                self.expect_close(")")
                node = Node("Call", tok, callee=node, args=args)
            elif self.is_op("["):
                tok = self.next()
                index = self.expression()
                self.expect_close("]")
                node = Node("Index", tok, obj=node, index=index)
            elif self.is_op("."):
                tok = self.next()
                name = self.peek()
                if name.kind == "KW":
                    self.fail("dot_keyword", name, word=name.raw)
                if name.kind != "NAME":
                    self.fail("dot_needs_name", name)
                self.next()
                node = Node("Attr", name, obj=node, name=name.value)
            else:
                return node

    def primary(self):
        tok = self.peek()
        if tok.kind == "NUM":
            self.next()
            return Node("Num", tok, value=tok.value)
        if tok.kind == "STR":
            self.next()
            return self.string(tok)
        if tok.kind == "NAME":
            self.next()
            return Node("Name", tok, name=tok.value)
        if tok.kind == "KW":
            if tok.value in ("true", "false", "nothing"):
                self.next()
                return Node("Const", tok, value={"true": True, "false": False, "nothing": None}[tok.value])
            if tok.value == "self":
                if not self.in_method:
                    self.fail("self_outside", tok, kw=tok.raw)
                self.next()
                return Node("Self", tok)
            if tok.value == "super":
                if not self.in_method:
                    self.fail("self_outside", tok, kw=tok.raw)
                self.next()
                if not self.is_op("."):
                    self.fail("super_needs_dot", self.peek(), kw=tok.raw)
                self.next()
                name = self.expect_name("dot_needs_name")
                return Node("Super", name, name=name.value)
            if tok.value == "ask":
                self.next()
                prompt = None
                nxt = self.peek()
                starts = nxt.kind in ("NUM", "STR", "NAME") or any(self.is_op(o) for o in ("(", "[", "{", "-")) \
                    or (nxt.kind == "KW" and nxt.value in ("true", "false", "nothing", "self", "super", "ask"))
                if starts:                     # `ask -1` asks "-1"; it is not `(ask) - 1`
                    prompt = self.unary()
                return Node("Ask", tok, prompt=prompt)
            self.fail("kw_not_value", tok, word=tok.raw)
        if self.is_op("("):
            self.next()
            node = self.expression()
            self.expect_close(")")
            return node
        if self.is_op("["):
            self.next()
            items = []
            while not self.is_op("]"):
                items.append(self.expression())
                if self.is_op(","):
                    self.next()
                else:
                    break
            self.expect_close("]")
            return Node("List", tok, items=items)
        if self.is_op("{"):
            return self.dict_literal()
        if tok.kind in END_KINDS:
            self.fail("expr_cut", tok)
        if self.is_op(".") and self.peek(1).kind == "NUM":
            raise QueenError("expected_value", tok.line, tok.col, length=1,
                             hints=[("leading_dot", {})], got=tok.raw)
        self.fail("expected_value", tok, got=tok.raw)

    def dict_literal(self):
        """{name: "Hronos", "gold": 10, (some_var): 1} — a bare name before ':' is a text key."""
        tok = self.next()
        pairs = []
        while not self.is_op("}"):
            kt = self.peek()
            if kt.kind == "NAME" and self.is_op(":", 1):
                self.next()
                key = Node("Str", kt, value=kt.value)
            else:
                key = self.expression()
            if not self.is_op(":"):
                self.fail("dict_needs_colon", self.peek())
            self.next()
            pairs.append((key, self.expression()))
            if self.is_op(","):
                self.next()
            else:
                break
        self.expect_close("}")
        return Node("Dict", tok, pairs=pairs)

    def string(self, tok):
        """Text with {expressions} inside: "у тебя {очки} очков"."""
        s = tok.value
        parts, buf = [], []
        i = 0
        while i < len(s):
            c = s[i]
            if c == "{":
                if s.startswith("{{", i):
                    buf.append("{")
                    i += 2
                    continue
                j = s.find("}", i)
                if j < 0:
                    self.fail("interp_unclosed", tok)
                code = s[i + 1:j]
                if buf:
                    parts.append("".join(buf))
                    buf = []
                parts.append(self.sub_expression(code, tok))
                i = j + 1
            elif c == "}" and s.startswith("}}", i):
                buf.append("}")
                i += 2
            else:
                buf.append(c)
                i += 1
        if buf:
            parts.append("".join(buf))
        if all(isinstance(p, str) for p in parts):
            return Node("Str", tok, value="".join(parts))
        return Node("Interp", tok, parts=parts)

    def sub_expression(self, code, tok):
        try:
            sub = lex(code).tokens
            for t in sub:
                t.line, t.col, t.raw = tok.line, tok.col, tok.raw
            p = Parser(sub)
            p.in_method = self.in_method       # {self.name} inside a method's text
            node = p.expression()
            if p.peek().kind not in ("NEWLINE", "EOF"):
                raise QueenError("interp_bad")
            return node
        except QueenError:
            raise QueenError("interp_bad", tok.line, tok.col, length=len(tok.raw), code=code)


def parse_tokens(tokens):
    return Parser(tokens).program()
