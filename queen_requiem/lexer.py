"""Lexer: turns source text into tokens. This is where every human language
is remapped onto the canonical English core — once, per word, via a dict."""

import re

from .errors import QueenError
from .langs import PHRASES, MAX_PHRASE

WORD_RE = re.compile(r"[^\W\d]\w*")
NUM_RE = re.compile(r"\d[\d_]*(\.\d+)?")
SPACE_RE = re.compile(r"[ \t]+")
OPS = ["**", "==", "!=", "<=", ">=", "+=", "-=", "*=", "/=",
       "+", "-", "*", "/", "%", "<", ">", "=", "(", ")", "[", "]", "{", "}", ",", ":", "."]
QUOTES = {'"': '"', "'": "'", "«": "»", "“": "”", "„": "“"}
ESCAPES = {"n": "\n", "t": "\t", "\\": "\\", '"': '"', "'": "'"}
PAIRS = {"(": ")", "[": "]", "{": "}"}


class Token:
    __slots__ = ("kind", "value", "line", "col", "start", "end", "raw")

    def __init__(self, kind, value, line, col, start=0, end=0, raw=""):
        self.kind = kind      # NUM STR NAME KW OP NEWLINE INDENT DEDENT EOF
        self.value = value
        self.line = line
        self.col = col
        self.start = start    # absolute offsets in the source (for translation)
        self.end = end
        self.raw = raw

    def __repr__(self):
        return f"{self.kind}:{self.value!r}@{self.line}:{self.col}"


class LexResult:
    def __init__(self, tokens, groups, counts):
        self.tokens = tokens
        self.groups = groups    # (start, end, canonical tuple) for every keyword phrase
        self.counts = counts    # how many keywords of each language were seen


def _skip_block(line, i, depth):
    """Inside a /* … */ comment nested `depth` deep, from i: (where it ends, 0),
    or (len(line), depth still open) if it goes on to the next line."""
    n = len(line)
    while i < n:
        if line.startswith("/*", i):
            depth += 1
            i += 2
        elif line.startswith("*/", i):
            depth -= 1
            i += 2
            if depth == 0:
                return i, 0
        else:
            i += 1
    return n, depth


def _code_start(line, i, ln):
    """Skip whitespace and comments (#, //, /* … */) from i.
    (where the code starts or len(line), the /* … */ left open at the end of the line or None)."""
    n = len(line)
    while i < n:
        if line[i].isspace():
            i += 1
        elif line[i] == "#" or line.startswith("//", i):
            return n, None
        elif line.startswith("/*", i):
            k, depth = _skip_block(line, i + 2, 1)
            if depth:
                return n, (depth, ln, i + 1)
            i = k
        else:
            return i, None
    return n, None


def lex(source):
    tokens, groups = [], []
    counts = {"en": 0, "ru": 0}
    indent = [0]
    brackets = []           # stack of (char, line, col)
    block = None            # a /* … */ still open from an earlier line: (depth, line, col)
    offset = 0

    for ln, full_line in enumerate(source.split("\n"), 1):
        line_start = offset
        offset += len(full_line) + 1
        line = full_line.rstrip("\r")
        n = len(line)
        i = 0

        if block:                                   # inside a comment that started earlier
            i, depth = _skip_block(line, 0, block[0])
            if depth:
                block = (depth, block[1], block[2])
                continue
            block = None
            if not brackets:                        # the rest of the line may only be comments:
                j, block = _code_start(line, i, ln)     # where would its indent be?
                if j < n:
                    raise QueenError("code_after_comment", ln, j + 1, length=n - j)
                continue
        elif not brackets:
            j, block = _code_start(line, 0, ln)
            if j == n:                              # blank, or nothing but comments
                continue
            ws = re.match(r"[ \t]*", line).group(0)
            if " " in ws and "\t" in ws:
                raise QueenError("mixed_indent", ln, 1, length=len(ws))
            width = sum(4 if c == "\t" else 1 for c in ws)
            if width > indent[-1]:
                indent.append(width)
                tokens.append(Token("INDENT", None, ln, 1))
            else:
                while width < indent[-1]:
                    indent.pop()
                    tokens.append(Token("DEDENT", None, ln, 1))
                if width != indent[-1]:
                    raise QueenError("bad_dedent", ln, 1, length=max(1, len(ws)))
            i = len(ws)

        while i < n:
            c = line[i]
            col = i + 1
            if c in " \t":
                i += 1
                continue
            if c == "#" or line.startswith("//", i):
                break
            if line.startswith("/*", i):
                k, depth = _skip_block(line, i + 2, 1)
                if depth:
                    block = (depth, ln, col)
                    break
                i = k
                continue
            if line.startswith("*/", i):
                raise QueenError("comment_stray_end", ln, col, length=2)

            # --- text ---
            if c in QUOTES:
                close = QUOTES[c]
                j = i + 1
                buf = []
                depth = 0                 # inside {…} quotes don't end the text: "a {"b"} c"
                while j < n and (line[j] != close or depth > 0):
                    if line.startswith("{{", j) and depth == 0 or line.startswith("}}", j) and depth == 0:
                        buf.append(line[j:j + 2])     # literal braces, decoded later by the parser
                        j += 2
                        continue
                    if line[j] == "{":
                        depth += 1
                    elif line[j] == "}" and depth > 0:
                        depth -= 1
                    if line[j] == "\\" and j + 1 < n and depth == 0:
                        e = line[j + 1]
                        buf.append(ESCAPES.get(e, "\\" + e))
                        j += 2
                    else:
                        buf.append(line[j])
                        j += 1
                if j >= n:
                    if depth > 0:      # the quote was there, but a { before it was never closed
                        raise QueenError("interp_unclosed", ln, col, length=n - i)
                    raise QueenError("unclosed_string", ln, col, length=n - i, q=close)
                tokens.append(Token("STR", "".join(buf), ln, col,
                                    line_start + i, line_start + j + 1, line[i:j + 1]))
                i = j + 1
                continue

            # --- numbers ---
            m = NUM_RE.match(line, i)
            if m:
                after = WORD_RE.match(line, m.end())
                if after:                                    # 1e5, 3abc
                    raise QueenError("bad_number", ln, col, length=after.end() - i,
                                     raw=line[i:after.end()])
                txt = m.group(0).replace("_", "")
                val = float(txt) if "." in txt else int(txt)
                tokens.append(Token("NUM", val, ln, col, line_start + i, line_start + m.end(), m.group(0)))
                i = m.end()
                continue

            # --- words: keywords (possibly multi-word) or names ---
            m = WORD_RE.match(line, i)
            if m:
                words = [(m.group(0), m.start(), m.end())]
                k = m.end()
                while len(words) < MAX_PHRASE:
                    sm = SPACE_RE.match(line, k)
                    if not sm:
                        break
                    wm = WORD_RE.match(line, sm.end())
                    if not wm:
                        break
                    words.append((wm.group(0), wm.start(), wm.end()))
                    k = wm.end()
                matched = False
                for size in range(len(words), 0, -1):
                    key = tuple(w.lower() for w, _, _ in words[:size])
                    if key in PHRASES:
                        canon, langs = PHRASES[key]
                        s, e = words[0][1], words[size - 1][2]
                        for cw in canon:
                            tokens.append(Token("KW", cw, ln, s + 1, line_start + s, line_start + e, line[s:e]))
                        groups.append((line_start + s, line_start + e, canon))
                        if len(langs) == 1:
                            counts[next(iter(langs))] += 1
                        i = e
                        matched = True
                        break
                if not matched:
                    w = m.group(0)
                    tokens.append(Token("NAME", w, ln, col, line_start + i, line_start + m.end(), w))
                    i = m.end()
                continue

            # --- operators and brackets ---
            for op in OPS:
                if line.startswith(op, i):
                    if op in PAIRS:
                        brackets.append((op, ln, col))
                    elif op in (")", "]", "}"):
                        if not brackets:
                            raise QueenError("unexpected_close", ln, col, ch=op)
                        o, oline, _ = brackets.pop()
                        if PAIRS[o] != op:
                            raise QueenError("bracket_mismatch", ln, col, open=o, close=op, oline=oline)
                    tokens.append(Token("OP", op, ln, col, line_start + i, line_start + i + len(op), op))
                    i += len(op)
                    break
            else:
                raise QueenError("unknown_char", ln, col, ch=repr(c))

        if not brackets:
            tokens.append(Token("NEWLINE", None, ln, n + 1))

    if block:
        raise QueenError("comment_unclosed", block[1], block[2], length=2)
    if brackets:
        o, oline, ocol = brackets[-1]
        raise QueenError("unclosed_bracket", oline, ocol, open=o, close=PAIRS[o])

    last = tokens[-1].line if tokens else 1
    while len(indent) > 1:
        indent.pop()
        tokens.append(Token("DEDENT", None, last, 1))
    tokens.append(Token("EOF", None, last, 1))
    return LexResult(tokens, groups, counts)
