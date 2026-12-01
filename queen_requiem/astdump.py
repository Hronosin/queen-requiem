"""A canonical text form of the parse tree, used to compare engines: `queen check --ast file.qn`.
KING v1 (C) prints exactly the same format, so any difference in parsing shows up as a diff.

    (Kind @line:col+length field=value ...)

Fields appear in the fixed order below. Values: nested nodes, [lists], nil, true/false, numbers
(fractions in shortest round-trip form), "texts" with \\ \" \n \t escapes, and (key value) pairs."""

FIELDS = {
    "Let": ("name", "value"), "Assign": ("target", "op", "value"), "ExprStmt": ("expr",),
    "If": ("cond", "body", "orelse"), "While": ("cond", "body"), "For": ("var", "var2", "iterable", "body"),
    "Repeat": ("count", "body"), "Func": ("name", "params", "body"), "Return": ("value",),
    "Break": (), "Continue": (), "Say": ("args",), "Inspect": ("expr",), "Use": ("name",),
    "Plan": ("name", "moves", "fallback"), "Move": ("body",), "Resign": ("reason",), "Need": ("cond", "cond_text"),
    "When": ("cond", "cond_text", "body"), "Tactic": ("name", "rules"), "Switch": ("name", "on", "name_tok_node"),
    "Class": ("name", "parent", "parent_node", "fields", "methods"), "Field": ("name", "value"),
    "Num": ("value",), "Str": ("value",), "Interp": ("parts",), "Name": ("name",), "Const": ("value",),
    "List": ("items",), "Dict": ("pairs",), "Bin": ("op", "left", "right"), "Logic": ("op", "left", "right"),
    "Not": ("expr",), "Neg": ("expr",), "In": ("negate", "left", "right"), "Is": ("left", "right"), "Index": ("obj", "index"),
    "Attr": ("obj", "name"), "Call": ("callee", "args"), "Ask": ("prompt",), "Self": (), "Super": ("name",),
}


def _text(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n").replace("\t", "\\t") + '"'


def dump(v, out):
    from .parser import Node
    if isinstance(v, Node):
        out.append(f"({v.kind} @{v.line}:{v.col}+{v.length}")
        for f in FIELDS[v.kind]:
            out.append(f" {f}=")
            dump(getattr(v, f), out)
        out.append(")")
    elif isinstance(v, list):
        out.append("[")
        for i, x in enumerate(v):
            if i:
                out.append(" ")
            dump(x, out)
        out.append("]")
    elif isinstance(v, tuple):
        out.append("(")
        for i, x in enumerate(v):
            if i:
                out.append(" ")
            dump(x, out)
        out.append(")")
    elif v is None:
        out.append("nil")
    elif v is True or v is False:
        out.append("true" if v else "false")
    elif isinstance(v, int):
        out.append(str(v))
    elif isinstance(v, float):
        out.append(repr(v))
    elif isinstance(v, str):
        out.append(_text(v))
    else:
        raise TypeError(f"can't dump {type(v).__name__}")


def dump_program(body):
    lines = []
    for stmt in body:
        out = []
        dump(stmt, out)
        lines.append("".join(out))
    return "\n".join(lines)
