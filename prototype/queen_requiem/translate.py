"""Shows the same QUEEN file in another language. Possible because every
language is just a mapping onto the canonical core: we re-lex the file and swap
keyword/builtin words, leaving everything else (names, text, comments) as is."""

from .langs import BUILTIN_ALIASES, word_for
from .lexer import lex


def translate(source, to):
    res = lex(source)
    edits = [(s, e, word_for(canon, to)) for s, e, canon in res.groups]
    for tok in res.tokens:
        if tok.kind == "NAME" and tok.value in BUILTIN_ALIASES:
            edits.append((tok.start, tok.end, word_for(BUILTIN_ALIASES[tok.value], to)))
    edits.sort()
    out, last = [], 0
    for s, e, text in edits:
        out.append(source[last:s])
        out.append(text)
        last = e
    out.append(source[last:])
    return "".join(out)
