"""The `queen` command."""

import os
import sys

from . import errors
from .errors import QueenError
from .king import Ctx, check_source, make_global_scope, run_source, system_lang
from .translate import translate

VERSION = "1.0.0"

def _read(path):
    try:
        with open(path, encoding="utf-8") as f:
            return f.read().lstrip("\ufeff")
    except FileNotFoundError:
        msg = errors.t(errors.UI, "cli_file_missing").format(path=path)
        print(msg, file=sys.stderr)
    except UnicodeDecodeError:
        msg = errors.t(errors.UI, "cli_file_not_utf8").format(path=path)
        print(msg, file=sys.stderr)
    return None


def _take_flag(args, name):
    if name in args:
        i = args.index(name)
        if i + 1 < len(args):
            value = args[i + 1]
            del args[i:i + 2]
            return value
        del args[i]
    return None


def repl(lang):
    errors.DISPLAY = lang or errors.LANG          # code in hints follows the person until they type something
    try:
        import readline  # noqa: F401  (arrow keys and history)
    except ImportError:
        pass
    saved, errors.LANG = errors.LANG, ("en" if lang == "en" else "ru")
    print(errors.t(errors.UI, "repl_hello"))
    print(errors.t(errors.UI, "repl_block"))
    errors.LANG = saved
    scope, ctx = make_global_scope(), Ctx(repl=True)
    while True:
        try:
            line = input("> ")
        except (EOFError, KeyboardInterrupt):
            print()
            return 0
        if line.strip() in ("выход", "exit", "quit"):
            return 0
        if not line.strip():
            continue
        chunk = [line]
        if line.rstrip().endswith(":"):
            while True:
                try:
                    more = input(".. ")
                except (EOFError, KeyboardInterrupt):
                    print()
                    break
                if not more.strip():
                    break
                chunk.append(more)
        run_source("\n".join(chunk), "<repl>", lang=lang, scope=scope, ctx=ctx)


def main(argv):
    args = list(argv)
    lang = _take_flag(args, "--lang")
    if "--quiet" in args:
        args.remove("--quiet")
        errors.QUIET = True
    if os.environ.get("QUEEN_QUIET"):
        errors.QUIET = True
    for flag in ("--no-mentor", "--i-dont-need-a-mentor", "--без-наставника"):
        while flag in args:
            args.remove(flag)
            errors.NO_MENTOR = True
    if os.environ.get("QUEEN_NO_MENTOR"):
        errors.NO_MENTOR = True
    to = _take_flag(args, "--to")
    errors.LANG = lang or system_lang() or "en"     # until a program tells us more

    if not args:
        return repl(lang)

    cmd = args[0]
    if cmd in ("help", "-h", "--help", "помощь"):
        saved, errors.LANG = errors.LANG, ("en" if lang == "en" else "ru")
        print(errors.t(errors.UI, "usage").format(v=VERSION))
        errors.LANG = saved
        return 0
    if cmd == "test":
        from .tester import main as test_main
        return test_main(args[1:])
    if cmd in ("version", "--version", "-v"):
        print(f"Queen Requiem {VERSION} — QR Prototype (KING v0: the Python tree-walker, retired with honours)")
        return 0
    if cmd == "show":
        if len(args) < 2:
            print("queen show файл.qn --to en|ru", file=sys.stderr)
            return 2
        source = _read(args[1])
        if source is None:
            return 1
        try:
            print(translate(source, to or "en"), end="")
        except QueenError as e:
            print(errors.render(e, source, args[1]), file=sys.stderr)
            return 1
        return 0
    if cmd == "check":                       # lex + parse only; --ast prints the parse tree
        ast = "--ast" in args
        rest = [a for a in args[1:] if a != "--ast"]
        if not rest:
            print("queen check файл.qn [--ast]", file=sys.stderr)
            return 2
        source = _read(rest[0])
        if source is None:
            return 1
        return 0 if check_source(source, os.path.basename(rest[0]), lang=lang, ast=ast) else 1
    if cmd == "run":
        args = args[1:]
        if not args:
            print("queen run файл.qn", file=sys.stderr)
            return 2

    path = args[0]
    source = _read(path)
    if source is None:
        return 1
    return 0 if run_source(source, os.path.basename(path), lang=lang,
                           base_dir=os.path.dirname(os.path.abspath(path))) else 1
