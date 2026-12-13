/* `king` — the command-line entry of KING v1 (milestone 3):
 *     king file.qn | king run file.qn [--lang en|ru]     run a program (no plans, rules or classes yet)
 *     king check file.qn [--ast] [--lang en|ru]          parse only
 * Output and exit codes match `queen` byte for byte (queen_requiem/cli.py + king.run_source / check_source). */
#define _POSIX_C_SOURCE 200809L   /* readlink, access, isatty */
#define _XOPEN_SOURCE 700         /* realpath */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "front.h"
#include "unicode.h"
#include "vm.h"

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
#define QUEEN_VERSION "1.4.0"   /* the language version (the prototype stays at 1.0.0) */


/* Under AddressSanitizer a huge malloc must fail like it does in a normal build (QUEEN reports
 * "out of memory" as an ordinary error), instead of aborting the process. Unused otherwise. */
const char *__asan_default_options(void);
const char *__asan_default_options(void) { return "allocator_may_return_null=1"; }

int queen_test(int argc, char **argv, const char *self);   /* tester.c */

static int lang_from_flag(const char *v) { return v && strcmp(v, "ru") == 0 ? LANG_RU : LANG_EN; }

/* Reads a file like Python's open(path, encoding="utf-8"): UTF-8 only, universal newlines
 * (\r\n and \r become \n), then the leading BOMs are stripped. NULL + message on failure. */
static char *read_source(const char *path, size_t *len_out)
{
    int why;
    char *src = source_load(path, len_out, &why);
    if (src) return src;
    const char *tmpl = catalog_get("ui", why == SRC_NOT_UTF8 ? "cli_file_not_utf8" : "cli_file_missing", g_lang);
    StrBuf msg;
    sb_init(&msg);
    Param p = {"path", path, strlen(path)};
    fill(&msg, tmpl ? tmpl : "{path}", &p, 1);
    fprintf(stderr, "%s\n", sb_cstr(&msg));
    sb_free(&msg);
    return NULL;
}

static bool has_cyrillic(const char *s, size_t n)
{
    size_t i = 0;
    while (i < n) {
        uint32_t cp;
        int k = utf8_decode(s + i, n - i, &cp);
        if (k <= 0) { i++; continue; }
        if (u_is_cyrillic(cp)) return true;
        i += (size_t)k;
    }
    return false;
}

/* king.choose_langs: the program language follows the source, the message language the reader */
static void choose_langs(const char *src, size_t n, const TokenList *toks, int flag_lang, bool keep_display)
{
    int display = -1;
    if (toks) {
        if (toks->counts[LANG_EN] != toks->counts[LANG_RU])
            display = toks->counts[LANG_EN] > toks->counts[LANG_RU] ? LANG_EN : LANG_RU;
    } else if (has_cyrillic(src, n)) {
        display = LANG_RU;
    }
    if (display < 0) display = keep_display ? g_display : has_cyrillic(src, n) ? LANG_RU : LANG_EN;
    g_display = display;
    int sys = system_lang();
    g_lang = flag_lang >= 0 ? flag_lang : sys >= 0 ? sys : display;
}

static const char *basename_of(const char *path)
{
    const char *s = strrchr(path, '/');
    return s ? s + 1 : path;
}

static int check(const char *path, bool ast, int flag_lang)
{
    size_t n;
    char *src = read_source(path, &n);
    if (!src) return 1;
    Arena arena = {0};
    FrontCtx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.arena = &arena;
    TokenList toks;
    volatile bool lexed = false;   /* changed between setjmp and longjmp: must be volatile (C11 7.13.2.1) */
    int status = 0;
    size_t plen = strlen(path);
    ctx.redo = plen > 5 && !strcmp(path + plen - 5, ".redo");     /* a Redo file (D-056) checks as one */
    if (setjmp(ctx.jmp) == 0) {
        lex(&ctx, src, n, &toks);
        lexed = true;
        choose_langs(src, n, &toks, flag_lang, false);
        NodeList body = {0};
        if (ctx.redo) {
            Node *redo = parse_redo(&ctx, &toks);
            body.present = true;
            AVEC_PUSH(&arena, body, redo);
        } else body = parse_program(&ctx, &toks);
        if (ast && body.len) {
            StrBuf out;
            sb_init(&out);
            dump_program(&out, &body);
            fwrite(out.data, 1, out.len, stdout);
            fputc('\n', stdout);
            sb_free(&out);
        }
    } else {
        if (!lexed) choose_langs(src, n, NULL, flag_lang, false);
        bool color = isatty(2) && !(getenv("NO_COLOR") && *getenv("NO_COLOR"));
        StrBuf out;
        sb_init(&out);
        render_error(&out, &ctx.err, src, n, basename_of(path), color);
        fwrite(out.data, 1, out.len, stderr);
        fputc('\n', stderr);
        sb_free(&out);
        status = 1;
    }
    arena_free(&arena);
    free(src);
    return status;
}

static int run(const char *path, int flag_lang)
{
    size_t n;
    char *src = read_source(path, &n);
    if (!src) return 1;
    Arena arena = {0};
    FrontCtx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.arena = &arena;
    TokenList toks;
    volatile bool lexed = false;
    int status = 0;
    size_t plen = strlen(path);
    ctx.redo = plen > 5 && !strcmp(path + plen - 5, ".redo");     /* a Redo file (D-056) checks as one */
    if (setjmp(ctx.jmp) == 0) {
        lex(&ctx, src, n, &toks);
        lexed = true;
        choose_langs(src, n, &toks, flag_lang, false);
        NodeList body = {0};
        if (ctx.redo) {
            Node *redo = parse_redo(&ctx, &toks);
            body.present = true;
            AVEC_PUSH(&arena, body, redo);
        } else body = parse_program(&ctx, &toks);
        VM vm;
        vm_init(&vm);
        char *base = files_base_dir(path);
        char real[PATH_MAX];
        vm_main_file(&vm, basename_of(path), src, n, base, realpath(path, real) ? real : NULL);
        free(base);
        status = vm_run(&vm, &body);
        vm_free(&vm);
    } else {
        if (!lexed) choose_langs(src, n, NULL, flag_lang, false);
        bool color = isatty(2) && !(getenv("NO_COLOR") && *getenv("NO_COLOR"));
        StrBuf out;
        sb_init(&out);
        render_error(&out, &ctx.err, src, n, basename_of(path), color);
        fwrite(out.data, 1, out.len, stderr);
        fputc('\n', stderr);
        sb_free(&out);
        status = 1;
    }
    arena_free(&arena);
    free(src);
    return status;
}

/* ====================================================================== queen show (translate.py) */

/* names the program makes itself (let, parameters, loop variables, functions, methods, classes, fields,
 * plans, tactics): `show` leaves them alone even when a Weathergirl function has the same name */
typedef struct { Str *data; size_t len, cap; } Names;

static void own_names(const Node *n, Names *out)
{
    if (!n) return;
    switch (n->kind) {
    case N_FUNC: {                                  /* init / создать is QUEEN's word, not the program's */
        const char *c = maps_alias_canon(n->s1.s, n->s1.n);
        if (n->flag) break;                         /* a function with no name of its own (a goal's is `find`) */
        if (!c || strcmp(c, "init")) VEC_PUSH(*out, n->s1);
        break;
    }
    case N_LET: case N_CLASS: case N_FIELD: case N_PLAN: case N_TACTIC:
        VEC_PUSH(*out, n->s1);
        break;
    case N_FOR:
        VEC_PUSH(*out, n->s1);
        if (n->has_s2) VEC_PUSH(*out, n->s2);
        break;
    case N_USE:                                     /* as file use "x.qn" named NAME */
        if (n->has_s2) VEC_PUSH(*out, n->s2);
        break;
    case N_CDECL:                                   /* a C function's name: m.cos stays m.cos */
        VEC_PUSH(*out, n->s1);
        break;
    default: break;
    }
    for (size_t i = 0; i < n->params.len; i++) VEC_PUSH(*out, n->params.data[i]);
    own_names(n->n1, out);
    own_names(n->n2, out);
    own_names(n->n3, out);
    for (size_t i = 0; i < n->l1.len; i++) own_names(n->l1.data[i], out);
    for (size_t i = 0; i < n->l2.len; i++) own_names(n->l2.data[i], out);
}

static bool is_own(const Names *own, Str s)
{
    for (size_t i = 0; i < own->len; i++)
        if (own->data[i].n == s.n && !memcmp(own->data[i].s, s.s, s.n)) return true;
    return false;
}

static int show(const char *path, const char *to)
{
    size_t n;
    char *src = read_source(path, &n);
    if (!src) return 1;
    int lang = !to || !strcmp(to, "en") ? LANG_EN : !strcmp(to, "ru") ? LANG_RU : -1;
    Arena arena = {0};
    FrontCtx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.arena = &arena;
    TokenList toks;
    int status = 0;
    if (setjmp(ctx.jmp) == 0) {
        lex(&ctx, src, n, &toks);
        Names own = {0};
        {                                          /* a program that doesn't parse: every name is fair game */
            FrontCtx pctx;
            memcpy(&pctx, &ctx, sizeof pctx);
            TokenList copy = toks;
            if (setjmp(pctx.jmp) == 0) {
                NodeList body = parse_program(&pctx, &copy);
                for (size_t i = 0; i < body.len; i++) own_names(body.data[i], &own);
            } else own.len = 0;
        }
        /* where each line starts, to turn (line, column in characters) into a byte position */
        size_t nlines = 1;
        for (size_t i = 0; i < n; i++) nlines += src[i] == '\n';
        size_t *starts = malloc((nlines + 1) * sizeof *starts);
        size_t ln = 0;
        starts[ln++] = 0;
        for (size_t i = 0; i < n; i++) if (src[i] == '\n') starts[ln++] = i + 1;
        StrBuf out, word;
        sb_init(&out);
        sb_init(&word);
        size_t last = 0;
        for (size_t t = 0; t < toks.len; t++) {
            Token *tk = &toks.data[t];
            const char *canon[8];
            int nc = 0;
            if (tk->kind == T_KW) {                /* one phrase may give several keywords: same place */
                while (t + (size_t)nc < toks.len && nc < 8 && toks.data[t + (size_t)nc].kind == T_KW
                       && toks.data[t + (size_t)nc].line == tk->line && toks.data[t + (size_t)nc].col == tk->col)
                    canon[nc] = toks.data[t + (size_t)nc].value.s, nc++;
                t += (size_t)nc - 1;
            } else if (tk->kind == T_NAME) {
                const char *c = maps_alias_canon(tk->value.s, tk->value.n);
                if (!c || is_own(&own, tk->value) || tk->c_code) continue;
                canon[nc++] = c;
            } else continue;
            size_t pos = starts[tk->line - 1];
            for (int c = 1; c < tk->col && pos < n; c++) {
                uint32_t cp;
                int k = utf8_decode(src + pos, n - pos, &cp);
                pos += (size_t)(k > 0 ? k : 1);
            }
            word.len = 0;
            maps_word_for_seq(&word, canon, nc, lang);
            sb_append(&out, src + last, pos - last);
            sb_append(&out, word.data ? word.data : "", word.len);
            last = pos + tk->raw.n;
        }
        sb_append(&out, src + last, n - last);
        fwrite(out.data ? out.data : "", 1, out.len, stdout);
        sb_free(&out);
        sb_free(&word);
        free(starts);
        free(own.data);
    } else {
        bool color = isatty(2) && !(getenv("NO_COLOR") && *getenv("NO_COLOR"));
        StrBuf out;
        sb_init(&out);
        render_error(&out, &ctx.err, src, n, path, color);
        fwrite(out.data, 1, out.len, stderr);
        fputc('\n', stderr);
        sb_free(&out);
        status = 1;
    }
    arena_free(&arena);
    free(src);
    return status;
}

/* ====================================================================== interactive mode (cli.repl) */

/* str.isspace */
static bool py_space(uint32_t c)
{
    return c == ' ' || (c >= 0x09 && c <= 0x0d) || (c >= 0x1c && c <= 0x1f) || c == 0x85 || c == 0xa0
        || c == 0x1680 || (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 || c == 0x202f
        || c == 0x205f || c == 0x3000;
}

/* str.strip(): the part of s between leading and trailing whitespace */
static Str py_strip(const char *s, size_t n)
{
    size_t a = 0, b = 0, i = 0;
    bool seen = false;
    while (i < n) {
        uint32_t cp;
        int k = utf8_decode(s + i, n - i, &cp);
        if (k <= 0) { cp = 0xFFFD; k = 1; }
        if (!py_space(cp)) {
            if (!seen) { a = i; seen = true; }
            b = i + (size_t)k;
        }
        i += (size_t)k;
    }
    return seen ? (Str){s + a, b - a} : (Str){s, 0};
}

/* input(prompt): NULL on end of input or Ctrl+C. The line comes without its "\n". */
static char *read_line(const char *prompt, size_t *len)
{
    fputs(prompt, stdout);
    fflush(stdout);
    char *line = NULL;
    size_t cap = 0;
    ssize_t got = getline(&line, &cap, stdin);
    if (got < 0) { free(line); return NULL; }
    if (got && line[got - 1] == '\n') line[--got] = '\0';
    *len = (size_t)got;
    return line;
}

typedef struct { Arena **data; size_t len, cap; } Arenas;
typedef struct { char **data; size_t len, cap; } Texts;

static void repl_chunk(VM *vm, char *src, size_t n, int flag_lang, Arenas *arenas)
{
    Arena *arena = calloc(1, sizeof *arena);              /* the chunk's tree lives as long as the REPL: */
    VEC_PUSH(*arenas, arena);                             /* functions made here are called later */
    FrontCtx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.arena = arena;
    TokenList toks;
    volatile bool lexed = false;
    if (setjmp(ctx.jmp) == 0) {
        lex(&ctx, src, n, &toks);
        lexed = true;
        choose_langs(src, n, &toks, flag_lang, true);
        NodeList body = parse_program(&ctx, &toks);
        vm->files.data[0].src = src;                     /* the chunk is the REPL's file now */
        vm->files.data[0].len = n;
        vm_exec(vm, &body);
    } else {
        if (!lexed) choose_langs(src, n, NULL, flag_lang, true);
        fflush(stdout);
        bool color = isatty(2) && !(getenv("NO_COLOR") && *getenv("NO_COLOR"));
        StrBuf out;
        sb_init(&out);
        render_error(&out, &ctx.err, src, n, "<repl>", color);
        fwrite(out.data, 1, out.len, stderr);
        fputc('\n', stderr);
        fflush(stderr);
        sb_free(&out);
    }
}

static int repl(const char *lang_flag, int flag_lang)
{
    g_display = flag_lang >= 0 ? flag_lang : g_lang;      /* code in hints follows the person until they type */
    int hello = lang_flag && !strcmp(lang_flag, "en") ? LANG_EN : LANG_RU;
    puts(catalog_get("ui", "repl_hello", hello));
    puts(catalog_get("ui", "repl_block", hello));
    VM vm;
    vm_init(&vm);
    vm.repl = true;
    char cwd[4096];
    vm_main_file(&vm, "<repl>", "", 0, getcwd(cwd, sizeof cwd) ? cwd : ".", NULL);
    if (!vm_begin(&vm)) return 1;
    Arenas arenas = {0};
    Texts texts = {0};
    for (;;) {
        size_t n;
        char *line = read_line("> ", &n);
        if (!line) { puts(""); break; }
        Str st = py_strip(line, n);
        if (str_eq(st, "выход") || str_eq(st, "exit") || str_eq(st, "quit")) { free(line); break; }
        if (!st.n) { free(line); continue; }
        StrBuf chunk;
        sb_init(&chunk);
        sb_append(&chunk, line, n);
        bool block = st.s[st.n - 1] == ':';                /* line.rstrip().endswith(":") */
        free(line);
        while (block) {
            size_t m;
            char *more = read_line(".. ", &m);
            if (!more) { puts(""); break; }
            Str ms = py_strip(more, m);
            if (!ms.n) { free(more); break; }
            sb_append_char(&chunk, '\n');
            sb_append(&chunk, more, m);
            free(more);
        }
        size_t skip = 0;                                  /* source.lstrip("﻿") */
        while (chunk.len - skip >= 3 && memcmp(chunk.data + skip, "\xEF\xBB\xBF", 3) == 0) skip += 3;
        char *src = malloc(chunk.len - skip + 1);
        memcpy(src, sb_cstr(&chunk) + skip, chunk.len - skip);
        src[chunk.len - skip] = '\0';
        VEC_PUSH(texts, src);
        repl_chunk(&vm, src, chunk.len - skip, flag_lang, &arenas);
        sb_free(&chunk);
    }
    vm_free(&vm);
    for (size_t i = 0; i < arenas.len; i++) { arena_free(arenas.data[i]); free(arenas.data[i]); }
    for (size_t i = 0; i < texts.len; i++) free(texts.data[i]);
    free(arenas.data);
    free(texts.data);
    return 0;
}

int main(int argc, char **argv)
{
    g_level_1_0 = getenv("QUEEN_LEVEL") && !strcmp(getenv("QUEEN_LEVEL"), "1.0");
    const char *lang_dir = getenv("QUEEN_LANG_DIR");      /* else: the lang/ built into the binary */
    if (lang_dir && !*lang_dir) lang_dir = NULL;
    if (!maps_load(lang_dir) || !catalog_load(lang_dir)) return 1;
    /* flags, taken out the way the reference's _take_flag does */
    const char *args[256];
    int na = 0;
    const char *lang = NULL, *to = NULL;
    for (int i = 1; i < argc && na < 255; i++) {
        if (strcmp(argv[i], "--lang") == 0) { if (i + 1 < argc) lang = argv[++i]; continue; }
        if (strcmp(argv[i], "--to") == 0) { if (i + 1 < argc) to = argv[++i]; continue; }
        if (strcmp(argv[i], "--quiet") == 0) { g_quiet = true; continue; }
        if (!strcmp(argv[i], "--no-mentor") || !strcmp(argv[i], "--i-dont-need-a-mentor")
            || !strcmp(argv[i], "--без-наставника")) { g_no_mentor = true; continue; }
        args[na++] = argv[i];
    }
    if (getenv("QUEEN_NO_MENTOR") && *getenv("QUEEN_NO_MENTOR")) g_no_mentor = true;
    if (getenv("QUEEN_QUIET") && *getenv("QUEEN_QUIET")) g_quiet = true;
    int flag_lang = lang ? lang_from_flag(lang) : -1;
    int sys = system_lang();
    g_lang = flag_lang >= 0 ? flag_lang : sys >= 0 ? sys : LANG_EN;

    if (na == 0) return repl(lang, flag_lang);
    const char *cmd = args[0];
    if (!strcmp(cmd, "help") || !strcmp(cmd, "-h") || !strcmp(cmd, "--help") || !strcmp(cmd, "помощь")) {
        StrBuf u;
        sb_init(&u);
        Param v = {"v", QUEEN_VERSION, strlen(QUEEN_VERSION)};
        fill(&u, catalog_get("ui", "usage", lang && !strcmp(lang, "en") ? LANG_EN : LANG_RU), &v, 1);
        puts(sb_cstr(&u));
        sb_free(&u);
        return 0;
    }
    if (!strcmp(cmd, "version") || !strcmp(cmd, "--version") || !strcmp(cmd, "-v")) {
        puts("Queen Requiem " QUEEN_VERSION " (KING v1: VMOON + Episode X, Weathergirl core)");
        return 0;
    }
    if (!strcmp(cmd, "test")) {
        char self[4096];
        ssize_t k = readlink("/proc/self/exe", self, sizeof self - 1);
        if (k <= 0) { fputs("queen: can't find myself (/proc/self/exe)\n", stderr); return 2; }
        self[k] = '\0';
        return queen_test(na - 1, (char **)args + 1, self);
    }
    if (!strcmp(cmd, "show")) {
        if (na < 2) { fputs("queen show файл.qn --to en|ru\n", stderr); return 2; }
        return show(args[1], to);
    }
    if (strcmp(args[0], "check") == 0) {
        bool ast = false;
        const char *file = NULL;
        for (int i = 1; i < na; i++) {
            if (strcmp(args[i], "--ast") == 0) ast = true;
            else if (!file) file = args[i];
        }
        if (!file) { fputs("queen check файл.qn [--ast]\n", stderr); return 2; }
        return check(file, ast, flag_lang);
    }
    if (strcmp(args[0], "run") == 0) {
        if (na < 2) { fputs("queen run файл.qn\n", stderr); return 2; }
        return run(args[1], flag_lang);
    }
    return run(args[0], flag_lang);
}
