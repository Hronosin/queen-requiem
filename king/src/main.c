/* `king` — the command-line entry of KING v1 (milestone 3):
 *     king file.qn | king run file.qn [--lang en|ru]     run a program (no plans, rules or classes yet)
 *     king check file.qn [--ast] [--lang en|ru]          parse only
 * Output and exit codes match `queen` byte for byte (queen_requiem/cli.py + king.run_source / check_source). */
#define _POSIX_C_SOURCE 200809L   /* readlink, access, isatty */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "front.h"
#include "unicode.h"
#include "vm.h"

#define KING_VERSION "1.0.0-m3"

static char g_lang_dir[4096];

/* Under AddressSanitizer a huge malloc must fail like it does in a normal build (QUEEN reports
 * "out of memory" as an ordinary error), instead of aborting the process. Unused otherwise. */
const char *__asan_default_options(void);
const char *__asan_default_options(void) { return "allocator_may_return_null=1"; }

static bool dir_has_maps(const char *dir)
{
    char path[4200];
    snprintf(path, sizeof path, "%s/en.map", dir);
    return access(path, R_OK) == 0;
}

/* lang/ lives in the repository root; the binary is in king/build/ */
static bool find_lang_dir(const char *argv0)
{
    const char *env = getenv("QUEEN_LANG_DIR");
    if (env && dir_has_maps(env)) { snprintf(g_lang_dir, sizeof g_lang_dir, "%s", env); return true; }
    char exe[2048] = "";
    ssize_t k = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (k > 0) exe[k] = '\0';
    else snprintf(exe, sizeof exe, "%s", argv0);
    char *slash = strrchr(exe, '/');
    if (slash) *slash = '\0';
    else strcpy(exe, ".");
    const char *rel[] = {"/../../lang", "/../lang", "/lang"};
    for (int i = 0; i < 3; i++) {
        char cand[4096];
        snprintf(cand, sizeof cand, "%s%s", exe, rel[i]);
        if (dir_has_maps(cand)) { snprintf(g_lang_dir, sizeof g_lang_dir, "%s", cand); return true; }
    }
    fputs("💀 can't find the lang/ folder (set QUEEN_LANG_DIR)\n", stderr);
    return false;
}

static int lang_from_flag(const char *v) { return v && strcmp(v, "ru") == 0 ? LANG_RU : LANG_EN; }

/* Reads a file like Python's open(path, encoding="utf-8"): UTF-8 only, universal newlines
 * (\r\n and \r become \n), then the leading BOMs are stripped. NULL + message on failure. */
static char *read_source(const char *path, size_t *len_out)
{
    FILE *f = fopen(path, "rb");
    const char *tmpl;
    if (!f) {
        tmpl = catalog_get("ui", "cli_file_missing", g_lang);
        goto fail;
    }
    StrBuf raw;
    sb_init(&raw);
    char buf[8192];
    size_t k;
    while ((k = fread(buf, 1, sizeof buf, f)) > 0) sb_append(&raw, buf, k);
    fclose(f);
    if (!utf8_valid(raw.data ? raw.data : "", raw.len)) {
        sb_free(&raw);
        tmpl = catalog_get("ui", "cli_file_not_utf8", g_lang);
        goto fail;
    }
    StrBuf out;
    sb_init(&out);
    sb_reserve(&out, raw.len);
    for (size_t i = 0; i < raw.len; i++) {
        char c = raw.data[i];
        if (c == '\r') { sb_append_char(&out, '\n'); if (i + 1 < raw.len && raw.data[i + 1] == '\n') i++; }
        else sb_append_char(&out, c);
    }
    sb_free(&raw);
    size_t skip = 0;
    while (out.len - skip >= 3 && memcmp(out.data + skip, "\xEF\xBB\xBF", 3) == 0) skip += 3;
    char *src = malloc(out.len - skip + 1);
    if (!src) { fputs("💀 out of memory\n", stderr); exit(1); }
    memcpy(src, sb_cstr(&out) + skip, out.len - skip);
    src[out.len - skip] = '\0';
    *len_out = out.len - skip;
    sb_free(&out);
    return src;
fail:;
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
static void choose_langs(const char *src, size_t n, const TokenList *toks, int flag_lang)
{
    int display = -1;
    if (toks) {
        if (toks->counts[LANG_EN] != toks->counts[LANG_RU])
            display = toks->counts[LANG_EN] > toks->counts[LANG_RU] ? LANG_EN : LANG_RU;
    } else if (has_cyrillic(src, n)) {
        display = LANG_RU;
    }
    if (display < 0) display = has_cyrillic(src, n) ? LANG_RU : LANG_EN;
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
    if (setjmp(ctx.jmp) == 0) {
        lex(&ctx, src, n, &toks);
        lexed = true;
        choose_langs(src, n, &toks, flag_lang);
        NodeList body = parse_program(&ctx, &toks);
        if (ast && body.len) {
            StrBuf out;
            sb_init(&out);
            dump_program(&out, &body);
            fwrite(out.data, 1, out.len, stdout);
            fputc('\n', stdout);
            sb_free(&out);
        }
    } else {
        if (!lexed) choose_langs(src, n, NULL, flag_lang);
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

/* plans, rules and classes come in milestone 5: find the first one, if any */
static const Node *unsupported(const Node *n);

static const Node *unsupported_list(const NodeList *l)
{
    for (size_t i = 0; i < l->len; i++) {
        const Node *u = l->data[i] ? unsupported(l->data[i]) : NULL;
        if (u) return u;
    }
    return NULL;
}

/* `use files`: its functions arrive in milestone 5 too */
static bool is_files_module(Str name)
{
    StrBuf low;
    sb_init(&low);
    for (size_t i = 0; i < name.n;) {
        uint32_t cp;
        int k = utf8_decode(name.s + i, name.n - i, &cp);
        if (k <= 0) break;
        uint32_t lc = u_lower(cp);
        char b[4];
        int m = lc == U_LOWER_MULTI ? 0 : utf8_encode(lc, b);
        sb_append(&low, b, (size_t)m);
        i += (size_t)k;
    }
    const char *mod = module_canonical(sb_cstr(&low), low.len);
    sb_free(&low);
    return mod && !strcmp(mod, "files");
}

static const Node *unsupported(const Node *n)
{
    if (n->kind == N_USE && is_files_module(n->s1)) return n;
    switch (n->kind) {
    case N_PLAN: case N_MOVE: case N_RESIGN: case N_NEED: case N_WHEN: case N_TACTIC: case N_SWITCH: case N_CLASS:
    case N_FIELD: case N_SELF: case N_SUPER:
        return n;
    default: break;
    }
    const Node *u = NULL;
    if (!u && n->n1) u = unsupported(n->n1);
    if (!u && n->n2) u = unsupported(n->n2);
    if (!u && n->n3) u = unsupported(n->n3);
    if (!u) u = unsupported_list(&n->l1);
    if (!u) u = unsupported_list(&n->l2);
    return u;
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
    if (setjmp(ctx.jmp) == 0) {
        lex(&ctx, src, n, &toks);
        lexed = true;
        choose_langs(src, n, &toks, flag_lang);
        NodeList body = parse_program(&ctx, &toks);
        const Node *u = unsupported_list(&body);
        if (u) {
            fprintf(stderr, "💀 KING v1 can't run this program yet: plans, rules, classes and files arrive in "
                            "milestone 5 (line %d). Use `queen` for now.\n", u->line);
            status = 2;
        } else {
            VM vm;
            vm_init(&vm);
            vm.src = src;
            vm.src_len = n;
            vm.filename = basename_of(path);
            status = vm_run(&vm, &body);
            vm_free(&vm);
        }
    } else {
        if (!lexed) choose_langs(src, n, NULL, flag_lang);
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

int main(int argc, char **argv)
{
    if (!find_lang_dir(argv[0]) || !maps_load(g_lang_dir) || !catalog_load(g_lang_dir)) return 1;
    /* flags, taken out the way the reference's _take_flag does */
    const char *args[256];
    int na = 0;
    const char *lang = NULL;
    for (int i = 1; i < argc && na < 255; i++) {
        if (strcmp(argv[i], "--lang") == 0) { if (i + 1 < argc) lang = argv[++i]; continue; }
        if (strcmp(argv[i], "--quiet") == 0) continue;
        if (!strcmp(argv[i], "--no-mentor") || !strcmp(argv[i], "--i-dont-need-a-mentor")
            || !strcmp(argv[i], "--без-наставника")) { g_no_mentor = true; continue; }
        args[na++] = argv[i];
    }
    if (getenv("QUEEN_NO_MENTOR") && *getenv("QUEEN_NO_MENTOR")) g_no_mentor = true;
    int flag_lang = lang ? lang_from_flag(lang) : -1;
    int sys = system_lang();
    g_lang = flag_lang >= 0 ? flag_lang : sys >= 0 ? sys : LANG_EN;

    if (na == 0 || strcmp(args[0], "help") == 0 || strcmp(args[0], "--help") == 0) {
        puts("👑 KING v1 (milestone 3) — king file.qn | king run file.qn | king check file.qn [--ast]   [--lang en|ru]");
        return 0;
    }
    if (strcmp(args[0], "version") == 0) { puts("KING " KING_VERSION " (C11, VMOON + Episode X)"); return 0; }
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
