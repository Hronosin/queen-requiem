/* VMOON's main loop, runtime errors and the error report with its autopsy.
 * Ports king.py (statements and expressions) and errors.render (the autopsy part). */
#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700          /* realpath */
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "unicode.h"
#include "vm.h"

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
#define MAX_DEPTH 400           /* function calls in a row (king.MAX_DEPTH) */

/* ====================================================================== output */

/* Ctrl+C: the reference catches KeyboardInterrupt and says so; a closed pipe (`king x.qn | head`) ends
 * the run quietly. Both stop the program at once, through the same longjmp as an error. */
static volatile sig_atomic_t g_interrupted;
static void on_sigint(int sig) { (void)sig; g_interrupted = 1; }

#define STOP_INTERRUPTED "\x01interrupted"
#define STOP_PIPE "\x01pipe"

static _Noreturn void stop(VM *vm, const char *why)
{
    rt_begin_at(vm, why, 0, 0, 1);
    rt_throw(vm);
}

void vm_check_interrupt(VM *vm)
{
    if (g_interrupted) stop(vm, STOP_INTERRUPTED);
}

void out_write(VM *vm, const char *s, size_t n)
{
    if (fwrite(s, 1, n, stdout) != n && errno == EPIPE) stop(vm, STOP_PIPE);
}

void out_flush(VM *vm)
{
    if (fflush(stdout) != 0 && errno == EPIPE) stop(vm, STOP_PIPE);
}

/* ====================================================================== errors */

static const char *arena_copy(VM *vm, const char *s, size_t n)
{
    char *p = arena_alloc(&vm->err_arena, n + 1);
    memcpy(p, s, n);
    p[n] = '\0';
    return p;
}

void rt_begin_at(VM *vm, const char *key, int line, int col, int length)
{
    memset(&vm->err, 0, sizeof vm->err);
    vm->err.key = key;
    vm->err.line = line;
    vm->err.col = col;
    vm->err.length = length < 1 ? 1 : length;
    vm->err_has_scope = false;
    vm->err_fatal = true;       /* not raised by a statement: not a QUEEN error a plan could catch */
    vm->blamed = 0;
}

void rt_begin(VM *vm, const char *key, const Node *where)
{
    if (where) rt_begin_at(vm, key, where->line, where->col, where->length);
    else rt_begin_at(vm, key, 0, 0, 1);
    vm->err.file = where ? where->file : 0;
    vm->err_has_scope = true;   /* raised while a statement runs: the autopsy shows its scope */
    vm->err_fatal = false;
}

void rt_param(VM *vm, const char *name, const char *s, size_t n)
{
    QError *e = &vm->err;
    if (e->nparams < MAX_PARAMS) e->params[e->nparams++] = (Param){name, arena_copy(vm, s, n), n};
}

void rt_param_cstr(VM *vm, const char *name, const char *s) { rt_param(vm, name, s, strlen(s)); }

void rt_param_long(VM *vm, const char *name, long long v)
{
    char buf[32];
    int n = snprintf(buf, sizeof buf, "%lld", v);
    rt_param(vm, name, buf, (size_t)n);
}

void rt_param_val(VM *vm, const char *name, Value v, bool nested)
{
    StrBuf b;
    sb_init(&b);
    fmt_value(vm, &b, v, nested);
    rt_param(vm, name, sb_cstr(&b), b.len);
    sb_free(&b);
}

void rt_param_int(VM *vm, const char *name, Value v)
{
    StrBuf b;
    sb_init(&b);
    int_to_dec(vm, v, &b);
    rt_param(vm, name, sb_cstr(&b), b.len);
    sb_free(&b);
}

void rt_hints(VM *vm) { vm->err.hints_set = true; }

void rt_hint(VM *vm, const char *key)
{
    QError *e = &vm->err;
    e->hints_set = true;
    if (e->nhints < MAX_HINTS) { e->hints[e->nhints].key = key; e->hints[e->nhints].nparams = 0; e->nhints++; }
}

void rt_hint_param(VM *vm, const char *name, const char *s, size_t n)
{
    QError *e = &vm->err;
    if (!e->nhints) return;
    Hint *h = &e->hints[e->nhints - 1];
    if (h->nparams < MAX_PARAMS) h->params[h->nparams++] = (Param){name, arena_copy(vm, s, n), n};
}

_Noreturn void rt_throw(VM *vm) { longjmp(*vm->jmp, 1); }

/* Python's RecursionError, caught by run_source: too_deep at the line of the last call, no autopsy */
_Noreturn void rt_recursion(VM *vm)
{
    int line = vm->nframes > 1 ? vm->frames[vm->nframes - 1].call_line : 0;
    rt_begin_at(vm, "too_deep", line, line ? 1 : 0, 1);
    vm->err.file = vm->nframes > 1 ? vm->frames[vm->nframes - 1].call_file : 0;
    rt_throw(vm);
}

/* ====================================================================== the autopsy (errors.render) */

static const char *ui(const char *key);

/* " (KEY N)", with the file when it isn't the main program: " (KEY N, parts/enemies.qn)" */
static void where_tail(VM *vm, StrBuf *b, const char *key, int line, int file)
{
    char t[64];
    snprintf(t, sizeof t, " (%s %d", ui(key), line);
    sb_append_cstr(b, t);
    if (file > 0 && (size_t)file < vm->files.len) {
        sb_append_cstr(b, ", ");
        sb_append_cstr(b, vm->files.data[file].name);
    }
    sb_append_char(b, ')');
}

static void colored(StrBuf *out, const char *code, const char *s, size_t n, bool on)
{
    if (on) { sb_append_cstr(out, "\033["); sb_append_cstr(out, code); sb_append_char(out, 'm'); }
    sb_append(out, s, n);
    if (on) sb_append_cstr(out, "\033[0m");
}

static const char *ui(const char *key) { const char *s = catalog_get("ui", key, g_lang); return s ? s : key; }

/* first `limit` characters of a UTF-8 string, in bytes */
static size_t chars_prefix(const char *s, size_t n, size_t limit)
{
    size_t off = utf8_offset(s, n, limit);
    return off == (size_t)-1 ? n : off;
}

/* a library that comes with QUEEN ("<queen>/window.qn") */
static bool shipped(VM *vm, int file)
{
    return file > 0 && (size_t)file < vm->files.len && !strncmp(vm->files.data[file].name, "<queen>/", 8);
}

/* An error inside a library that comes with QUEEN is shown where the program called it: that is the line to
 * look at (D-064). Where inside the library it happened is one more line, for whoever wonders. */
static void blame_caller(VM *vm)
{
    if (vm->blamed || !shipped(vm, vm->err.file)) return;
    size_t t = vm->nframes;
    while (t-- > 1) {
        const Frame *f = &vm->frames[t];
        if (f->call_at && !shipped(vm, f->call_file)) break;
    }
    if (t == 0 || t >= vm->nframes) return;      /* no call from the program: nothing better to show */
    const Frame *f = &vm->frames[t];
    StrBuf line;
    sb_init(&line);
    char num[16];
    snprintf(num, sizeof num, "%d", vm->err.line);
    const char *fn = vm->frames[vm->nframes - 1].label_sym >= 0 ? sym_name(vm, vm->frames[vm->nframes - 1].label_sym)
                                                                 : "";
    Param p[3] = {{"file", vm->files.data[vm->err.file].name, strlen(vm->files.data[vm->err.file].name)},
                  {"line", num, strlen(num)}, {"fn", fn, strlen(fn)}};
    if (vm->err.details) sb_append_cstr(&line, vm->err.details);
    sb_append_cstr(&line, "\n  ");
    fill(&line, ui(vm->frames[vm->nframes - 1].is_file ? "inside_library_file" : "inside_library"), p, 3);
    vm->err.details = arena_copy(vm, line.data, line.len);
    sb_free(&line);
    const Node *at = f->call_at, *left = at;     /* a call: underline what was called, «окно.тон» */
    while ((left->kind == N_CALL || left->kind == N_ATTR || left->kind == N_INDEX) && left->n1) left = left->n1;
    vm->err.line = at->line;
    vm->err.col = at->col;
    vm->err.length = at->length < 1 ? 1 : at->length;
    if (at->kind == N_CALL && left != at && left->line == at->line && left->col < at->col) {
        vm->err.col = left->col;
        vm->err.length = at->col - left->col;
    }
    vm->err.file = f->call_file;
    vm->blamed = t;
}

static void render_autopsy(VM *vm, StrBuf *out, bool color)
{
    size_t t = vm->blamed ? vm->blamed - 1 : vm->nframes - 1;   /* blamed: the caller's scope, not the library's */
    while (t > 0 && vm->frames[t].hidden == HIDDEN_FIELD) t--;   /* a field default: the caller's scope */
    Frame *top = &vm->frames[t];
    /* shown: names from the innermost scope outwards, each name once, the Weathergirl scope excluded */
    struct { int sym; Value val; bool fixed; } *shown = NULL;
    size_t nshown = 0, cap = 0;
    for (Scope *s = top->scope; s && s->parent; s = s->parent) {
        for (size_t i = 0; i < s->n; i++) {
            bool dup = false;
            for (size_t k = 0; k < nshown && !dup; k++) dup = shown[k].sym == s->vars[i].sym;
            if (dup) continue;
            if (nshown == cap) {
                cap = cap ? cap * 2 : 16;
                void *p = realloc(shown, cap * sizeof *shown);
                if (!p) { free(shown); return; }
                shown = p;
            }
            shown[nshown].sym = s->vars[i].sym;
            shown[nshown].val = s->vars[i].val;
            shown[nshown].fixed = s->vars[i].fixed != NULL;
            nshown++;
        }
    }
    size_t depth = (size_t)vm->depth;    /* ctx.stack: calls and rules, not the main program */
    if (nshown || depth) {
        sb_append_char(out, '\n');
        sb_append_cstr(out, "\n");
        StrBuf h;
        sb_init(&h);
        sb_append_cstr(&h, "  ");
        sb_append_cstr(&h, ui("autopsy"));
        colored(out, "36", h.data, h.len, color);
        sb_free(&h);
    }
    if (!nshown && depth) { sb_append_cstr(out, "\n     "); sb_append_cstr(out, ui("autopsy_empty")); }
    StrBuf v;
    sb_init(&v);
    for (size_t k = 0; k < nshown && k < 12; k++) {
        sb_clear(&v);
        fmt_value(vm, &v, shown[k].val, true);
        sb_append_cstr(out, "\n     ");
        sb_append_cstr(out, sym_name(vm, shown[k].sym));
        sb_append_cstr(out, " = ");
        if (utf8_length(v.data ? v.data : "", v.len) > 60) {
            sb_append(out, v.data, chars_prefix(v.data, v.len, 57));
            sb_append_cstr(out, "...");
        } else {
            sb_append(out, v.data ? v.data : "", v.len);
        }
        if (shown[k].fixed) { sb_append_char(out, ' '); sb_append_cstr(out, ui("const_mark")); }   /* 1.4 */
    }
    if (nshown > 12) {
        char num[32];
        int nn = snprintf(num, sizeof num, "%zu", nshown - 12);
        Param p = {"n", num, (size_t)nn};
        sb_append_cstr(out, "\n     ");
        fill(out, ui("more_vars"), &p, 1);
    }
    free(shown);
    if (depth) {
        /* collapse repeats: f → f → f → f  becomes  f ×4; long paths keep 3 + … + 4 parts */
        typedef struct { StrBuf label; size_t count; } Step;
        Step *steps = calloc(depth + 1, sizeof *steps);
        size_t nsteps = 0;
        if (!steps) { sb_free(&v); return; }
        size_t upto = vm->blamed ? vm->blamed + 1 : vm->nframes;   /* blamed: up to the library's door */
        for (size_t i = 1; i < upto; i++) {
            if (vm->frames[i].hidden) continue;
            sb_clear(&v);
            sb_append_cstr(&v, sym_name(vm, vm->frames[i].label_sym));
            if (vm->frames[i].call_line)
                where_tail(vm, &v, vm->frames[i].is_file ? "used_on_line" : "from_line", vm->frames[i].call_line,
                           vm->frames[i].call_file);
            if (nsteps && steps[nsteps - 1].label.len == v.len && memcmp(steps[nsteps - 1].label.data, v.data, v.len) == 0) {
                steps[nsteps - 1].count++;
            } else {
                sb_init(&steps[nsteps].label);
                sb_append(&steps[nsteps].label, v.data, v.len);
                steps[nsteps].count = 1;
                nsteps++;
            }
        }
        size_t nparts = nsteps + 1;
        StrBuf line;
        sb_init(&line);
        sb_append_cstr(&line, "  ");
        sb_append_cstr(&line, ui("path"));
        sb_append_char(&line, ' ');
        for (size_t i = 0; i < nparts; i++) {
            bool keep = nparts <= 8 || i < 3 || i >= nparts - 4;
            if (!keep) {
                if (i == 3) sb_append_cstr(&line, " → …");
                continue;
            }
            if (i) sb_append_cstr(&line, " → ");
            if (i == 0) { sb_append_cstr(&line, ui("main")); continue; }
            Step *s = &steps[i - 1];
            sb_append(&line, s->label.data, s->label.len);
            if (s->count > 1) {
                char k[32];
                snprintf(k, sizeof k, " ×%zu", s->count);
                sb_append_cstr(&line, k);
            }
        }
        sb_append_char(out, '\n');
        colored(out, "36", line.data, line.len, color);
        sb_free(&line);
        for (size_t i = 0; i < nsteps; i++) sb_free(&steps[i].label);
        free(steps);
    }
    sb_free(&v);
}

static void report(VM *vm)
{
    if (!strcmp(vm->err.key, STOP_PIPE)) return;
    fflush(stdout);
    if (!strcmp(vm->err.key, STOP_INTERRUPTED)) {
        fprintf(stderr, "\n%s\n", ui("interrupted"));
        return;
    }
    bool color = isatty(2) && !(getenv("NO_COLOR") && *getenv("NO_COLOR"));
    if (vm->err_has_scope && vm->nframes) blame_caller(vm);
    StrBuf tail;
    sb_init(&tail);
    if (vm->err_has_scope && vm->nframes) render_autopsy(vm, &tail, color);
    vm->err.tail = tail.len ? sb_cstr(&tail) : NULL;
    StrBuf out;
    sb_init(&out);
    const SrcFile *sf = (size_t)vm->err.file < vm->files.len ? &vm->files.data[vm->err.file] : NULL;
    render_error(&out, &vm->err, sf ? sf->src : "", sf ? sf->len : 0, sf ? sf->name : "?", color);
    fwrite(out.data, 1, out.len, stderr);
    fputc('\n', stderr);
    fflush(stderr);
    sb_free(&out);
    sb_free(&tail);
}

/* ====================================================================== the stack */

static inline void push(VM *vm, Value v)
{
    if (vm->sp == vm->scap) {
        size_t nc = vm->scap ? vm->scap * 2 : 256;
        Value *p = realloc(vm->stack, nc * sizeof(Value));
        if (!p) vm_oom(vm);
        vm->stack = p;
        vm->scap = nc;
    }
    vm->stack[vm->sp++] = v;
}

#define POP() (vm->stack[--vm->sp])
#define PEEK(k) (vm->stack[vm->sp - 1 - (k)])

/* ====================================================================== helpers shared by several ops */

static Scope *frame_scope(VM *vm) { return vm->frames[vm->nframes - 1].scope; }

static _Noreturn void need_bool_fail(VM *vm, Value v, const Node *at)
{
    rt_begin(vm, "need_bool", at);
    rt_param_cstr(vm, "type", type_name(v));
    rt_param_val(vm, "val", v, true);
    rt_hint(vm, is_list(v) ? "list_bool" : "need_bool");
    rt_throw(vm);
}

static inline bool need_bool(VM *vm, Value v, const Node *at)
{
    if (v.tag != V_BOOL) need_bool_fail(vm, v, at);
    return v.as.b;
}

/* the name a call is shown with: callee.name for Name / Attr / Super, else "?" */
static void call_name(const Node *call, const char **s, size_t *n)
{
    const Node *c = call->kind == N_CALL ? call->n1 : NULL;          /* an edge of a promise runs without a call */
    if (!c) { *s = "?"; *n = 1; return; }
    if (c->kind == N_NAME || c->kind == N_ATTR || c->kind == N_SUPER) { *s = c->s1.s; *n = c->s1.n; }
    else { *s = "?"; *n = 1; }
}

/* name_hints (king.py), without the did-you-mean part (milestone 4: difflib) */
static void name_hints(VM *vm, Str name, bool for_assign)
{
    const char *mod = module_of_name(name.s, name.n);
    if (mod) {
        rt_hint(vm, "needs_use");
        const char *use = maps_word_for("use", g_display);
        rt_hint_param(vm, "use", use, strlen(use));
        const char *mw = module_word(mod, g_display);
        rt_hint_param(vm, "mod", mw, strlen(mw));
        rt_hint_param(vm, "name", name.s, name.n);
        return;
    }
    /* ё and е are the same letter for this hint */
    StrBuf flat, other;
    sb_init(&flat);
    sb_init(&other);
    for (size_t i = 0; i < name.n; i++) {
        if (i + 1 < name.n && (unsigned char)name.s[i] == 0xD1 && (unsigned char)name.s[i + 1] == 0x91) { sb_append(&flat, "е", 2); i++; }
        else if (i + 1 < name.n && (unsigned char)name.s[i] == 0xD0 && (unsigned char)name.s[i + 1] == 0x81) { sb_append(&flat, "Е", 2); i++; }
        else sb_append_char(&flat, name.s[i]);
    }
    for (Scope *s = frame_scope(vm); s; s = s->parent) {
        for (size_t k = 0; k < s->n; k++) {
            const char *nm = sym_name(vm, s->vars[k].sym);
            size_t nl = strlen(nm);
            if (nl == name.n && memcmp(nm, name.s, nl) == 0) continue;
            sb_clear(&other);
            for (size_t i = 0; i < nl; i++) {
                if (i + 1 < nl && (unsigned char)nm[i] == 0xD1 && (unsigned char)nm[i + 1] == 0x91) { sb_append(&other, "е", 2); i++; }
                else if (i + 1 < nl && (unsigned char)nm[i] == 0xD0 && (unsigned char)nm[i + 1] == 0x81) { sb_append(&other, "Е", 2); i++; }
                else sb_append_char(&other, nm[i]);
            }
            if (other.len == flat.len && memcmp(other.data, flat.data, flat.len) == 0) {
                rt_hint(vm, "yo_hint");
                rt_hint_param(vm, "s", nm, nl);
                sb_free(&flat);
                sb_free(&other);
                return;
            }
        }
    }
    sb_free(&flat);
    sb_free(&other);
    rt_hints(vm);
    /* difflib.get_close_matches(name, all names in sight, n=1, cutoff=0.7) */
    size_t count = 0;
    for (Scope *s = frame_scope(vm); s; s = s->parent) count += s->n;
    Str *cands = malloc((count ? count : 1) * sizeof(Str));
    if (cands) {
        size_t k = 0;
        for (Scope *s = frame_scope(vm); s; s = s->parent)
            for (size_t i = 0; i < s->n; i++) {
                const char *nm = sym_name(vm, s->vars[i].sym);
                cands[k++] = (Str){nm, strlen(nm)};
            }
        long best = close_match(name.s, name.n, cands, k, 0.7);
        if (best >= 0) {
            rt_hint(vm, "did_you_mean");
            rt_hint_param(vm, "s", cands[best].s, cands[best].n);
        }
        free(cands);
    }
    if (!for_assign) rt_hint(vm, "maybe_new");
}

/* key_hints: a text key that looks like one of the dictionary's text keys */
static void key_hints(VM *vm, Value key, Dict *d)
{
    rt_hints(vm);
    if (!is_text(key)) return;
    Str *cands = malloc((d->live ? d->live : 1) * sizeof(Str));
    if (!cands) return;
    size_t k = 0;
    for (size_t i = 0; i < d->n; i++)
        if (d->e[i].live && is_text(d->e[i].key)) cands[k++] = (Str){AS_TEXT(d->e[i].key)->s, AS_TEXT(d->e[i].key)->len};
    long best = close_match(AS_TEXT(key)->s, AS_TEXT(key)->len, cands, k, 0.6);
    if (best >= 0) {
        rt_hint(vm, "did_you_mean");
        rt_hint_param(vm, "s", cands[best].s, cands[best].n);
    }
    free(cands);
}

static bool digit_at(const char *s, size_t n, size_t p, size_t *w)
{
    uint32_t cp;
    int k = utf8_decode(s + p, n - p, &cp);
    *w = k > 0 ? (size_t)k : 1;
    return k > 0 && u_decimal_value(cp) >= 0;
}

/* Python's float() syntax, for the "looks like a number" hint */
static bool looks_like_float(const char *s, size_t n)
{
    size_t i = 0;
    if (i < n && (s[i] == '+' || s[i] == '-')) i++;
    size_t rest = n - i;
    const char *r = s + i;
    static const char *const words[] = {"inf", "infinity", "nan"};
    for (int w = 0; w < 3; w++) {
        size_t wl = strlen(words[w]);
        if (rest == wl) {
            bool same = true;
            for (size_t k = 0; k < wl && same; k++) same = (r[k] | 0x20) == words[w][k];
            if (same) return true;
        }
    }
    /* digits may be any Unicode decimal digits; '_' only between digits */
    size_t digits = 0, w;
    bool last_digit = false;
    while (i < n) {
        if (digit_at(s, n, i, &w)) { digits++; last_digit = true; i += w; continue; }
        if (s[i] == '_' && last_digit && i + 1 < n && digit_at(s, n, i + 1, &w)) { i++; last_digit = false; continue; }
        break;
    }
    if (i < n && s[i] == '.') {
        i++;
        last_digit = false;
        bool any = false;
        while (i < n) {
            if (digit_at(s, n, i, &w)) { digits++; any = true; last_digit = true; i += w; continue; }
            if (s[i] == '_' && last_digit && any && i + 1 < n && digit_at(s, n, i + 1, &w)) { i++; last_digit = false; continue; }
            break;
        }
    }
    if (!digits) return false;
    if (i < n && (s[i] == 'e' || s[i] == 'E')) {
        i++;
        if (i < n && (s[i] == '+' || s[i] == '-')) i++;
        size_t ed = 0;
        last_digit = false;
        while (i < n) {
            if (digit_at(s, n, i, &w)) { ed++; last_digit = true; i += w; continue; }
            if (s[i] == '_' && last_digit && i + 1 < n && digit_at(s, n, i + 1, &w)) { i++; last_digit = false; continue; }
            break;
        }
        if (!ed) return false;
    }
    return i == n;
}

/* str.strip() + replace(",", ".") then float() */
static bool looks_numeric(Value v)
{
    if (!is_text(v)) return false;
    Text *t = AS_TEXT(v);
    size_t a = 0, b = t->len;
    while (a < b) {
        uint32_t cp;
        int k = utf8_decode(t->s + a, b - a, &cp);
        if (k <= 0 || !u_is_space(cp)) break;
        a += (size_t)k;
    }
    while (b > a) {
        size_t p = b - 1;
        while (p > a && ((unsigned char)t->s[p] & 0xC0) == 0x80) p--;
        uint32_t cp;
        int k = utf8_decode(t->s + p, b - p, &cp);
        if (k <= 0 || !u_is_space(cp)) break;
        b = p;
    }
    char *tmp = malloc(b - a + 1);
    if (!tmp) return false;
    for (size_t i = a; i < b; i++) tmp[i - a] = t->s[i] == ',' ? '.' : t->s[i];
    /* float() also strips whitespace itself: already done */
    bool ok = looks_like_float(tmp, b - a);
    free(tmp);
    return ok;
}

static _Noreturn void type_mix(VM *vm, BinOp op, Value a, Value b, const Node *at, const char *opname)
{
    rt_begin(vm, "type_mix", at);
    rt_param_cstr(vm, "op", opname);
    rt_param_cstr(vm, "a_type", type_name(a));
    rt_param_cstr(vm, "b_type", type_name(b));
    rt_param_val(vm, "a", a, true);
    rt_param_val(vm, "b", b, true);
    rt_hints(vm);
    if (is_text(a) || is_text(b)) {
        if (looks_numeric(a) || looks_numeric(b)) rt_hint(vm, "numeric_text");
        if (op == B_ADD && (is_num(a) || is_num(b))) rt_hint(vm, "text_join");
    }
    rt_throw(vm);
}

static const char *const OP_NAMES[] = {"+", "-", "*", "/", "%", "**", "==", "!=", "<", ">", "<=", ">=",
                                       "div", "&", "|", "~", "<<", ">>"};

/* & | ~ << >>: the bits of whole numbers (1.4) */
static _Noreturn void bits_whole(VM *vm, const char *opname, Value v, const Node *at)
{
    rt_begin(vm, "bits_whole", at);
    rt_param_cstr(vm, "op", opname);
    rt_param_cstr(vm, "type", type_name(v));
    rt_param_val(vm, "val", v, true);
    rt_hints(vm);
    if (v.tag == V_BOOL) rt_hint(vm, "bits_bool");
    else if (v.tag == V_FLOAT) rt_hint(vm, "bits_fraction");
    else if (is_text(v) && looks_numeric(v)) rt_hint(vm, "numeric_text");
    rt_throw(vm);
}

static Value bits(VM *vm, BinOp op, Value a, Value b, const Node *at, const char *opname)
{
    for (int side = 0; side < 2; side++) {
        Value v = side ? b : a;
        if (is_int(v)) continue;
        bits_whole(vm, opname, v, at);
    }
    if ((op == B_SHL || op == B_SHR) && int_sign(b) < 0) {
        rt_begin(vm, "shift_negative", at);
        rt_param_cstr(vm, "op", opname);
        rt_param_cstr(vm, "other", op == B_SHL ? ">>" : "<<");
        rt_param_val(vm, "n", b, true);
        rt_throw(vm);
    }
    const Node *saved = vm->oom_node;
    Value r = int_bitop(vm, op, a, b, at);
    vm->oom_node = saved;
    return r;
}

/* ---------------------------------------------------------------- constants (1.4, D-067) */

_Noreturn void const_error(VM *vm, const char *key, int sym, const Var *var, const Node *at)
{
    rt_begin(vm, key, at);
    rt_param_cstr(vm, "name", sym_name(vm, sym));
    StrBuf w;                                     /* " (line 1)", or " (line 1, parts/settings.qn)" from another file */
    sb_init(&w);
    where_tail(vm, &w, "line_word", var->fixed->line, var->fixed->file);
    rt_param(vm, "where", w.data, w.len);
    sb_free(&w);
    rt_throw(vm);
}

/* a name that is a constant in this scope can't be bound again — except by its own `const` line run once more
 * (in a loop, each round has its constant) */
void const_guard(VM *vm, Scope *s, int sym, const Node *at)
{
    Var *v = scope_get_local(s, sym);
    if (v && v->fixed && v->fixed != at) const_error(vm, "const_again", sym, v, at);
}

_Noreturn void frozen_change(VM *vm, Value box, const Node *at)
{
    rt_begin(vm, "frozen_change", at);
    rt_param_cstr(vm, "type", type_name(box));
    rt_param_val(vm, "val", box, true);
    rt_throw(vm);
}


/* ---------------------------------------------------------------- promises (1.4, D-071) */

void vm_push(VM *vm, Value v) { push(vm, v); }

Promise *promise_new(VM *vm, const Node *range, Proto *lo, Proto *hi, Scope *where)
{
    Promise *pr = (Promise *)vm_new_obj(vm, O_PROMISE, sizeof(Promise));
    pr->at = range;
    pr->lo = v_nothing();
    pr->hi = v_nothing();
    push(vm, v_obj(pr));                             /* alive while its edges are made */
    if (lo) pr->lo = func_new(vm, lo, where);
    if (hi) pr->hi = func_new(vm, hi, where);
    vm->sp--;
    return pr;
}

/* "from 0 to max_hp (now 150)": the promise in words, with the edges as they are now */
static void promise_words(VM *vm, StrBuf *b, const Promise *pr, Value lo, Value hi)
{
    for (int k = 0; k < 2; k++) {
        const Node *e = k ? pr->at->n2 : pr->at->n1;
        if (!e) continue;
        if (b->len) sb_append_char(b, ' ');
        sb_append_cstr(b, maps_word_for(k ? "to" : "from", g_display));
        sb_append_char(b, ' ');
        Str text = k ? pr->at->s2 : pr->at->s1;
        sb_append(b, text.s, text.n);
        StrBuf d;
        sb_init(&d);
        fmt_value(vm, &d, k ? hi : lo, false);
        if (d.len != text.n || memcmp(d.data, text.s, text.n)) {     /* a live edge: say what it is now */
            sb_append_cstr(b, " (");
            sb_append_cstr(b, ui("now"));
            sb_append_char(b, ' ');
            sb_append(b, d.data, d.len);
            sb_append_char(b, ')');
        }
        sb_free(&d);
    }
}

/* under the message: where the promise was made, with its line — unless that is the line already shown */
static void promise_detail(VM *vm, const Promise *pr)
{
    const Node *r = pr->at;
    if (r->line == vm->err.line && r->file == vm->err.file) return;
    StrBuf b, w;
    sb_init(&b);
    sb_init(&w);
    if (vm->err.details) sb_append_cstr(&b, vm->err.details);
    where_tail(vm, &w, "line_word", r->line, r->file);
    /* where_tail gives " (line 3)": the text inside the brackets is what the line names */
    Str inner = {w.data, w.len};
    if (inner.n >= 3 && inner.s[0] == ' ' && inner.s[1] == '(') { inner.s += 2; inner.n -= 3; }
    Param ps[1] = {{"where", inner.s, inner.n}};
    sb_append_cstr(&b, "\n  ");
    fill(&b, ui("promise_here"), ps, 1);
    const SrcFile *sf = &vm->files.data[r->file];
    int ln = 1;
    size_t start = 0;
    for (size_t i = 0; i < sf->len && ln < r->line; i++) if (sf->src[i] == '\n') { ln++; start = i + 1; }
    if (ln == r->line) {
        size_t end = start;
        while (end < sf->len && sf->src[end] != '\n') end++;
        while (end > start && sf->src[end - 1] == '\r') end--;
        char num[16];
        snprintf(num, sizeof num, "%d", r->line);
        sb_append_cstr(&b, "\n   ");
        sb_append_cstr(&b, num);
        sb_append_cstr(&b, " │ ");
        for (size_t i = start; i < end; i++) {
            if (sf->src[i] == '\t') sb_append_cstr(&b, "    ");
            else sb_append_char(&b, sf->src[i]);
        }
    }
    vm->err.details = arena_copy(vm, b.data, b.len);
    sb_free(&b);
    sb_free(&w);
}

static _Noreturn void promise_error(VM *vm, const char *key, const Promise *pr, int sym, Value v, Value lo, Value hi,
                                    const Node *at)
{
    StrBuf words;
    sb_init(&words);
    promise_words(vm, &words, pr, lo, hi);
    rt_begin(vm, key, at);
    rt_param_cstr(vm, "name", sym_name(vm, sym));
    rt_param_val(vm, "val", v, true);
    rt_param_cstr(vm, "type", type_name(v));
    rt_param(vm, "range", words.data, words.len);
    sb_free(&words);
    if (!strcmp(key, "promise_broken")) {
        rt_hints(vm);
        rt_hint(vm, pr->at->flag ? "promise_broken" : "promise_widen");
    }
    promise_detail(vm, pr);
    rt_throw(vm);
}

/* v is about to be kept under the promise: the value to keep (pulled to the edge for `clamp`), or an error.
 * param: a call gave it — the error then speaks of what the parameter got */
/* find … by KEY (1.5, D-072): `found` holds [key value] pairs; a stable merge sort by key (equal keys keep the order
 * they were found in), then only the values stay */
static void goal_sort(VM *vm, List *found, const Node *at)
{
    size_t n = found->len;
    Value *a = found->items, *t = malloc((n ? n : 1) * sizeof *t);
    if (!t) vm_oom(vm);
    for (size_t width = 1; width < n; width *= 2) {
        for (size_t lo = 0; lo < n; lo += 2 * width) {
            size_t mid = lo + width < n ? lo + width : n, hi = lo + 2 * width < n ? lo + 2 * width : n;
            size_t i = lo, j = mid, k = lo;
            while (i < mid && j < hi) {
                bool ok;
                Value ki = AS_LIST(a[i])->items[0], kj = AS_LIST(a[j])->items[0];
                int c = vm_order(kj, ki, &ok);
                if (!ok) {
                    free(t);
                    rt_begin(vm, "goal_by_mixed", at->n3);
                    rt_param(vm, "by", at->s2.s, at->s2.n);
                    rt_param_cstr(vm, "a", type_name(ki));
                    rt_param_cstr(vm, "b", type_name(kj));
                    rt_throw(vm);
                }
                t[k++] = c < 0 ? a[j++] : a[i++];
            }
            while (i < mid) t[k++] = a[i++];
            while (j < hi) t[k++] = a[j++];
        }
        memcpy(a, t, n * sizeof *a);
    }
    free(t);
    for (size_t i = 0; i < n; i++) a[i] = AS_LIST(a[i])->items[1];
}

Value promise_keep(VM *vm, Promise *pr, int sym, Value v, const Node *at, bool param)
{
    size_t sp = vm->sp;
    push(vm, v_obj(pr));                             /* the edges run QUEEN code: keep everything alive */
    push(vm, v);
    Value edges[2] = {v_nothing(), v_nothing()};
    for (int k = 0; k < 2; k++) {
        Value e = k ? pr->hi : pr->lo;
        if (!is_obj(e, O_FUNC)) continue;
        Value now = vm_call(vm, e, NULL, 0, at);
        push(vm, now);
        if (!is_num(now)) {
            rt_begin(vm, "promise_edge_bad", at);
            rt_param_cstr(vm, "name", sym_name(vm, sym));
            Str text = k ? pr->at->s2 : pr->at->s1;
            rt_param(vm, "text", text.s, text.n);
            rt_param_val(vm, "val", now, true);
            rt_param_cstr(vm, "type", type_name(now));
            promise_detail(vm, pr);
            rt_throw(vm);
        }
        edges[k] = now;
    }
    Value lo = edges[0], hi = edges[1];
    bool has_lo = pr->at->n1 != NULL, has_hi = pr->at->n2 != NULL;
    if (!is_num(v)) promise_error(vm, "promise_not_number", pr, sym, v, lo, hi, at);
    if (has_lo && has_hi && num_cmp(lo, hi) > 0) promise_error(vm, "promise_crossed", pr, sym, v, lo, hi, at);
    bool below = has_lo && num_cmp(v, lo) < 0, above = has_hi && num_cmp(v, hi) > 0;
    if (below || above) {
        if (pr->at->flag) v = below ? lo : hi;       /* clamp: stop at the edge */
        else promise_error(vm, param ? "param_promise_broken" : "promise_broken", pr, sym, v, lo, hi, at);
    }
    vm->sp = sp;
    return v;
}

/* a name gets a new value; a promise on it is kept first */
static void store_var(VM *vm, Scope *s, int sym, Value v, const Node *at)
{
    Var *var = scope_get_local(s, sym);
    if (var && var->promise) {
        push(vm, v_obj(s));
        v = promise_keep(vm, var->promise, sym, v, at, false);
        vm->sp--;
    }
    scope_set(vm, s, sym, v);
}

/* sequence * n (Python's repeat, with its overflow checks) */
static Value repeat_seq(VM *vm, Value seq, Value n, const Node *at)
{
    int64_t k;
    if (!int_to_i64(n, &k)) { rt_begin(vm, "number_too_big", at); rt_throw(vm); }
    vm->oom_node = at;
    if (is_text(seq)) {
        Text *t = AS_TEXT(seq);
        if (k == 0 || t->len == 0) { vm->oom_node = NULL; return text_new(vm, "", 0); }
        if ((int64_t)t->nchars > INT64_MAX / k) { vm->oom_node = NULL; rt_begin(vm, "number_too_big", at); rt_throw(vm); }
        if ((uint64_t)t->len > (uint64_t)SIZE_MAX / (uint64_t)k) vm_oom(vm);
        size_t total = t->len * (size_t)k;
        char *buf = vm_alloc_raw(vm, total + 1);
        for (int64_t i = 0; i < k; i++) memcpy(buf + (size_t)i * t->len, t->s, t->len);
        Value r = text_new(vm, buf, total);
        vm_free_raw(vm, buf, total + 1);
        vm->oom_node = NULL;
        return r;
    }
    List *l = AS_LIST(seq);
    if (k == 0 || l->len == 0) { vm->oom_node = NULL; return list_new(vm, 0); }
    if ((int64_t)l->len > INT64_MAX / k || (uint64_t)l->len * (uint64_t)k > SIZE_MAX / sizeof(Value)) vm_oom(vm);
    size_t total = l->len * (size_t)k, len = l->len;
    Value r = list_new(vm, total);
    List *rl = AS_LIST(r);
    for (size_t i = 0; i < total; i++) rl->items[i] = l->items[i % len];
    rl->len = total;
    vm->oom_node = NULL;
    return r;
}

static _Noreturn void pointer_attr(VM *vm, const Node *at)
{
    rt_begin(vm, "pointer_attr", at);
    rt_param(vm, "name", at->s1.s, at->s1.n);
    rt_param_cstr(vm, "value", catalog_get("ui", "pointer_value", g_display));
    rt_throw(vm);
}

/* p + n, p - n: a pointer at a list item moves along it (it may stand one past the end, like in C, to compare
 * with); p - q: how far apart two pointers into the same list are */
static Value ptr_arith(VM *vm, BinOp op, Value a, Value b, const Node *at)
{
    if (op == B_SUB && is_obj(a, O_POINTER) && is_obj(b, O_POINTER)) {
        Pointer *x = (Pointer *)a.as.o, *y = (Pointer *)b.as.o;
        if (x->kind != P_ITEM || y->kind != P_ITEM || x->box != y->box) {
            rt_begin(vm, "pointer_other_list", at);
            rt_throw(vm);
        }
        return v_int(x->index - y->index);
    }
    Value pv = is_obj(a, O_POINTER) ? a : b, n = is_obj(a, O_POINTER) ? b : a;
    Pointer *p = (Pointer *)pv.as.o;
    if (op == B_SUB && !is_obj(a, O_POINTER)) {        /* 3 - p means nothing */
        rt_begin(vm, "type_mix", at);
        rt_param_cstr(vm, "a_type", type_name(a));
        rt_param_cstr(vm, "op", "-");
        rt_param_cstr(vm, "b_type", type_name(b));
        rt_param_val(vm, "a", a, true);
        rt_param_val(vm, "b", b, true);
        rt_throw(vm);
    }
    if (p->kind != P_ITEM) {
        rt_begin(vm, "pointer_move", at);
        rt_throw(vm);
    }
    int64_t k;
    if (n.tag != V_INT || !int_to_i64(n, &k)) {
        rt_begin(vm, "pointer_step", at);
        rt_param_cstr(vm, "type", type_name(n));
        rt_param_val(vm, "val", n, true);
        rt_throw(vm);
    }
    int64_t len = (int64_t)((List *)p->box)->len;
    int64_t to = op == B_ADD ? p->index + k : p->index - k;
    if (to < 0 || to > len) {
        rt_begin(vm, "pointer_move_range", at);
        rt_param_long(vm, "i", (long long)to);
        rt_param_long(vm, "n", (long long)len);
        rt_param_long(vm, "last", (long long)len - 1);
        rt_throw(vm);
    }
    Pointer *r = ptr_new(vm, P_ITEM);
    r->box = p->box;
    r->index = to;
    return v_obj(r);
}

static Value binop(VM *vm, BinOp op, Value a, Value b, const Node *at)
{
    const char *opname = op == B_IDIV ? maps_word_for("div", g_display) : OP_NAMES[op];
    if (op >= B_BAND) return bits(vm, op, a, b, at, opname);
    if ((op == B_ADD || op == B_SUB) && (is_obj(a, O_POINTER) || is_obj(b, O_POINTER)))
        return ptr_arith(vm, op, a, b, at);
    if (op == B_ADD) {
        if (is_num(a) && is_num(b)) return num_binop(vm, op, a, b, at);
        if (is_text(a) && is_text(b)) {
            Text *x = AS_TEXT(a), *y = AS_TEXT(b);
            vm->oom_node = at;
            if (x->len > SIZE_MAX / 2 - y->len) vm_oom(vm);
            char *buf = vm_alloc_raw(vm, x->len + y->len + 1);
            memcpy(buf, x->s, x->len);
            memcpy(buf + x->len, y->s, y->len);
            Value r = text_new(vm, buf, x->len + y->len);
            vm_free_raw(vm, buf, x->len + y->len + 1);
            vm->oom_node = NULL;
            return r;
        }
        if (is_list(a) && is_list(b)) {
            List *x = AS_LIST(a), *y = AS_LIST(b);
            size_t nx = x->len, ny = y->len;
            vm->oom_node = at;
            Value r = list_new(vm, nx + ny);
            List *rl = AS_LIST(r);
            if (nx) memcpy(rl->items, x->items, nx * sizeof(Value));
            if (ny) memcpy(rl->items + nx, y->items, ny * sizeof(Value));
            rl->len = nx + ny;
            vm->oom_node = NULL;
            return r;
        }
        type_mix(vm, op, a, b, at, opname);
    }
    if (op == B_MUL) {
        if ((is_text(a) || is_list(a)) && is_int(b) && int_sign(b) >= 0) return repeat_seq(vm, a, b, at);
        if ((is_text(b) || is_list(b)) && is_int(a) && int_sign(a) >= 0) return repeat_seq(vm, b, a, at);
    }
    if (!(is_num(a) && is_num(b))) type_mix(vm, op, a, b, at, opname);
    return num_binop(vm, op, a, b, at);
}

static int text_cmp(Text *x, Text *y)
{
    size_t n = x->len < y->len ? x->len : y->len;
    int c = memcmp(x->s, y->s, n);
    if (c) return c < 0 ? -1 : 1;
    return x->len < y->len ? -1 : x->len > y->len;
}

static bool is_comparison(Str op)
{
    return str_eq(op, "<") || str_eq(op, ">") || str_eq(op, "<=") || str_eq(op, ">=");
}

static Value e_bin(VM *vm, BinOp op, Value a, Value b, const Node *at)
{
    switch (op) {
    case B_EQ: return v_bool(deep_eq(vm, a, b));
    case B_NE: return v_bool(!deep_eq(vm, a, b));
    case B_LT: case B_GT: case B_LE: case B_GE: {
        int c;
        if (is_num(a) && is_num(b)) c = num_cmp(a, b);
        else if (is_text(a) && is_text(b)) c = text_cmp(AS_TEXT(a), AS_TEXT(b));
        else {
            bool chained = a.tag == V_BOOL && at->n1->kind == N_BIN && is_comparison(at->n1->s1);
            rt_begin(vm, "cant_compare", at);
            rt_param_cstr(vm, "a_type", type_name(a));
            rt_param_cstr(vm, "b_type", type_name(b));
            rt_param(vm, "op", at->s1.s, at->s1.n);
            if (chained) rt_hint(vm, "no_chain");
            rt_throw(vm);
        }
        bool r = op == B_LT ? c < 0 : op == B_GT ? c > 0 : op == B_LE ? c <= 0 : c >= 0;
        return v_bool(r);
    }
    default:
        return binop(vm, op, a, b, at);
    }
}

/* check_index: a valid (possibly negative) index into a list or text, as an int64 */
static int64_t check_index(VM *vm, Value obj, Value idx, const Node *at)
{
    if (!is_list(obj) && !is_text(obj)) {
        rt_begin(vm, "not_indexable", at);
        rt_param_cstr(vm, "type", type_name(obj));
        rt_throw(vm);
    }
    if (idx.tag == V_FLOAT && num_is_integral_float(idx.as.f)) idx = int_from_double(vm, idx.as.f);
    if (!is_int(idx)) {
        rt_begin(vm, "index_type", at);
        rt_param_cstr(vm, "type", type_name(idx));
        rt_param_val(vm, "val", idx, true);
        rt_throw(vm);
    }
    int64_t n = (int64_t)(is_list(obj) ? AS_LIST(obj)->len : AS_TEXT(obj)->nchars), i;
    if (!int_to_i64(idx, &i) || i < -n || i >= n) {
        rt_begin(vm, "index_range", at);
        rt_param_int(vm, "idx", idx);
        rt_param_long(vm, "n", n);
        rt_param_long(vm, "last", n - 1);
        if (n == 0) rt_hint(vm, "index_empty");
        rt_throw(vm);
    }
    return i;
}

static Value item_at(VM *vm, Value obj, int64_t i)
{
    if (is_list(obj)) {
        List *l = AS_LIST(obj);
        return l->items[i < 0 ? (size_t)(i + (int64_t)l->len) : (size_t)i];
    }
    Text *t = AS_TEXT(obj);
    return text_char_at(vm, t, i < 0 ? (size_t)(i + (int64_t)t->nchars) : (size_t)i);
}

/* key_missing: key_hints + the "check first" hint */
static _Noreturn void key_missing(VM *vm, Value key, Dict *d, const Node *at)
{
    rt_begin(vm, "key_missing", at);
    rt_param_val(vm, "k", key, true);
    key_hints(vm, key, d);
    rt_hint(vm, "key_missing");
    rt_throw(vm);
}

static Value need_dict(VM *vm, Value obj, const Node *at)
{
    if (!is_dict(obj)) {
        rt_begin(vm, "dot_not_dict", at);
        rt_param_cstr(vm, "type", type_name(obj));
        rt_param(vm, "name", at->s1.s, at->s1.n);
        rt_throw(vm);
    }
    return obj;
}

/* ====================================================================== statements that do I/O */

static void read_line(VM *vm, StrBuf *out)
{
    out_flush(vm);
    int ch;
    while ((ch = getchar()) != EOF) {
        if (ch == '\n') break;
        sb_append_char(out, (char)ch);
    }
    vm_check_interrupt(vm);
}

static void use_file(VM *vm, const Node *at);

/* use files / as module use files: the module's functions join the names of the file the line is in
 * (every file has its own Weathergirl scope: a file uses what it says it uses, D-054) */
static void do_use(VM *vm, const Node *at)
{
    if (at->cval == USE_FILE) { use_file(vm, at); return; }
    if (at->cval == USE_LIBRARY) { clib_use(vm, at); return; }
    /* node.name.lower(), then the module table */
    StrBuf low;
    sb_init(&low);
    bool multi = false;
    for (size_t i = 0; i < at->s1.n;) {
        uint32_t cp;
        int k = utf8_decode(at->s1.s + i, at->s1.n - i, &cp);
        if (k <= 0) break;
        uint32_t lc = u_lower(cp);
        if (lc == U_LOWER_MULTI) multi = true;
        else { char b[4]; int m = utf8_encode(lc, b); sb_append(&low, b, (size_t)m); }
        i += (size_t)k;
    }
    const char *mod = multi ? NULL : module_canonical(sb_cstr(&low), low.len);
    sb_free(&low);
    if (!mod) {
        StrBuf list;
        sb_init(&list);
        module_list(g_lang, &list);
        rt_begin(vm, "module_unknown", at);
        rt_param(vm, "name", at->s1.s, at->s1.n);
        rt_param(vm, "list", sb_cstr(&list), list.len);
        sb_free(&list);
        rt_throw(vm);
    }
    if (!module_ready(mod)) {
        rt_begin(vm, "module_not_ready", at);
        rt_param(vm, "name", at->s1.s, at->s1.n);
        rt_throw(vm);
    }
    Scope *root = frame_scope(vm);
    while (root->parent) root = root->parent;
    weathergirl_install(vm, root, mod);
}

/* ====================================================================== the loop */

static const Node *NODE(const Proto *p, int32_t i) { return p->nodes.data[i]; }

static void call_value(VM *vm, int argc, const Node *at);
static void member_hints(VM *vm, Str name, Instance *o);

/* a name a file made (enemies.spawn), or the error that it has no such name */
/* A Redo file declares it, and still it isn't there (D-059): not in this version, or not in the file found */
static void version_missing(VM *vm, const Module *m, const Node *at)
{
    const Node *d = NULL;
    for (size_t i = 0; i < m->redo->l1.len && !d; i++) {
        const Node *x = m->redo->l1.data[i];
        if ((x->kind == N_CDECL || x->kind == N_CCONST) && x->s1.n == at->s1.n && !memcmp(x->s1.s, at->s1.s, at->s1.n))
            d = x;
    }
    if (!d) return;
    const Node *gone;
    bool there = redo_has(m->redo, d, m->ver, &gone);
    const char *key = there ? (m->ver >= 0 ? "c_not_in_found_library" : "c_not_in_unknown_version")
                            : gone ? "c_gone_version" : "c_since_version";
    if (there && m->found >= 0 && m->found != m->ver && !redo_has(m->redo, d, m->found, &gone) && gone)
        key = "c_gone_in_found_library";        /* asked for 5.0, 5.5 is here, and 5.5 took it away */
    Str ver = m->ver >= 0 ? m->redo->l1.data[m->ver]->s1 : (Str){"", 0};
    rt_begin(vm, key, at);
    rt_param(vm, "name", at->s1.s, at->s1.n);
    rt_param(vm, "lib", m->libfile.s, m->libfile.n);
    rt_param(vm, "version", ver.s, ver.n);
    StrBuf since;
    sb_init(&since);
    for (size_t i = 0; i < d->l2.len; i++)
        if (!d->l2.data[i]->flag) {
            if (since.len) sb_append_cstr(&since, ", ");
            else rt_param(vm, "first", d->l2.data[i]->s1.s, d->l2.data[i]->s1.n);   /* for the hint */
            sb_append(&since, d->l2.data[i]->s1.s, d->l2.data[i]->s1.n);
        }
    rt_param(vm, "since", since.data ? since.data : "", since.len);
    sb_free(&since);
    if (gone) rt_param(vm, "gone", gone->s1.s, gone->s1.n);
    if (m->found >= 0) rt_param(vm, "found", m->redo->l1.data[m->found]->s1.s, m->redo->l1.data[m->found]->s1.n);
    rt_hints(vm);
    rt_hint(vm, key);
    rt_throw(vm);
}

static Var *module_var(VM *vm, Module *m, const Node *at)
{
    Var *v = scope_get_local(m->scope, sym_intern(vm, at->s1.s, at->s1.n));
    if (v) return v;
    if (m->redo) version_missing(vm, m, at);
    const char *key = m->redo ? "library_no_name_redo" : m->lib ? "library_no_name" : "file_no_name";
    rt_begin(vm, key, at);
    rt_param(vm, "name", at->s1.s, at->s1.n);
    rt_param_cstr(vm, "path", m->lib ? sym_name(vm, m->lib_sym) : vm->files.data[m->file].name);
    rt_hints(vm);
    Str *cands = malloc((m->scope->n ? m->scope->n : 1) * sizeof(Str));
    if (cands) {
        for (size_t i = 0; i < m->scope->n; i++) {
            const char *nm = sym_name(vm, m->scope->vars[i].sym);
            cands[i] = (Str){nm, strlen(nm)};
        }
        long best = close_match(at->s1.s, at->s1.n, cands, m->scope->n, 0.6);
        if (best >= 0) {
            rt_hint(vm, "did_you_mean");
            rt_hint_param(vm, "s", cands[best].s, cands[best].n);
        }
        free(cands);
    }
    rt_hint(vm, key);
    rt_throw(vm);
}

static void push_frame(VM *vm, Frame fr)
{
    if (vm->nframes == vm->fcap) {
        size_t nc = vm->fcap * 2;
        Frame *nf = realloc(vm->frames, nc * sizeof(Frame));
        if (!nf) vm_oom(vm);
        vm->frames = nf;
        vm->fcap = nc;
    }
    vm->frames[vm->nframes++] = fr;
    if (!fr.hidden) vm->depth++;
}

static void pop_frame(VM *vm)
{
    if (!vm->frames[vm->nframes - 1].hidden) vm->depth--;
    vm->nframes--;
}

/* ====================================================================== advice (errors.note) */

bool g_quiet;

void vm_note(VM *vm, const char *key, int line, const Param *params, int nparams)
{
    if (g_quiet || g_no_mentor) return;
    char id[128];
    snprintf(id, sizeof id, "%s\x1f%d", key, line);
    for (size_t i = 0; i < vm->noted.len; i++) if (!strcmp(vm->noted.data[i], id)) return;
    char *copy = malloc(strlen(id) + 1);
    if (!copy) return;
    strcpy(copy, id);
    if (!VEC_PUSH(vm->noted, copy)) { free(copy); return; }
    out_flush(vm);
    StrBuf b;
    sb_init(&b);
    sb_append_cstr(&b, ui("advice"));
    if (line) {
        char where[64];
        snprintf(where, sizeof where, " (%s %d)", ui("line"), line);
        sb_append_cstr(&b, where);
    }
    sb_append_cstr(&b, ": ");
    const char *t = catalog_get("note", key, g_lang);
    fill(&b, t ? t : key, params, nparams);
    bool color = isatty(2) && !(getenv("NO_COLOR") && *getenv("NO_COLOR"));
    StrBuf out;
    sb_init(&out);
    colored(&out, "35", b.data ? b.data : "", b.len, color);
    sb_append_char(&out, '\n');
    fwrite(out.data, 1, out.len, stderr);
    fflush(stderr);
    sb_free(&out);
    sb_free(&b);
}

/* ====================================================================== rules (king.check_rules & co.) */

#define MAX_CASCADE 100
enum { R_HALT, R_MOVE_END, R_COND_END, R_RULE_END, R_EXIT, R_FIELD_END, R_CALL_END };
enum { EXIT_JUMP, EXIT_RETURN };
static int run(VM *vm);

static struct { int kind, levels; size_t target; Value value; } g_exit;

static Known *known_find(VM *vm, const Node *node, Scope *scope)
{
    for (size_t i = 0; i < vm->known.len; i++)
        if (vm->known.data[i].node == node && vm->known.data[i].scope == scope) return &vm->known.data[i];
    return NULL;
}

static void known_add(VM *vm, const Node *node, Scope *scope, Obj *obj)
{
    if (!VEC_PUSH(vm->known, ((Known){node, scope, obj}))) vm_oom(vm);
}

static bool watching(VM *vm, Watcher *w)
{
    for (size_t i = 0; i < vm->watchers.len; i++) if (vm->watchers.data[i] == w) return true;
    return false;
}

static void arm(VM *vm, Watcher *w)
{
    w->last = false;                     /* already true right now? then it fires on the next check */
    if (!watching(vm, w) && !VEC_PUSH(vm->watchers, w)) vm_oom(vm);
}

/* a function call ended: its local rules and tactics die with it */
static void forget_rules(VM *vm, Scope *scope)
{
    size_t w = 0;
    bool any = false;
    for (size_t i = 0; i < vm->watchers.len; i++) any = any || vm->watchers.data[i]->scope == scope;
    if (any) {
        for (size_t i = 0; i < vm->watchers.len; i++)
            if (vm->watchers.data[i]->scope == scope && vm->watchers.data[i]->tactic) vm->watchers.data[i]->tactic->active = false;
        for (size_t i = 0; i < vm->watchers.len; i++)
            if (vm->watchers.data[i]->scope != scope) vm->watchers.data[w++] = vm->watchers.data[i];
        vm->watchers.len = w;
    }
    w = 0;
    for (size_t i = 0; i < vm->known.len; i++)
        if (vm->known.data[i].scope != scope) vm->known.data[w++] = vm->known.data[i];
    vm->known.len = w;
}

static int rule_label(VM *vm, Watcher *w)
{
    StrBuf b;
    sb_init(&b);
    if (w->tactic) { sb_append(&b, w->tactic->name.s, w->tactic->name.n); sb_append_cstr(&b, ": "); }
    sb_append_cstr(&b, maps_word_for("when", g_lang));
    where_tail(vm, &b, "line", w->rule->node->line, w->rule->node->file);
    int s = sym_intern(vm, b.data, b.len);
    sb_free(&b);
    return s;
}

static void check_rules(VM *vm)
{
    vm->in_rule = true;
    for (int round = 0; round < MAX_CASCADE; round++) {
        bool fired = false;
        size_t n = vm->watchers.len;
        Value snap = list_new(vm, n);             /* list(ctx.watchers): kept on the stack, so it stays alive */
        for (size_t i = 0; i < n; i++) AS_LIST(snap)->items[i] = v_obj(vm->watchers.data[i]);
        AS_LIST(snap)->len = n;
        push(vm, snap);
        for (size_t i = 0; i < n; i++) {
            Watcher *w = (Watcher *)AS_LIST(vm->stack[vm->sp - 1])->items[i].as.o;
            if (!watching(vm, w)) continue;       /* switched off by another rule meanwhile */
            const RuleInfo *r = w->rule;
            push_frame(vm, (Frame){r->p, r->p->code.data + r->cond, w->scope, NULL, vm->sp, -1, 0, HIDDEN_COND, NULL, 0, false, NULL});
            run(vm);                              /* -> R_COND_END */
            Value v = POP();
            bool now = need_bool(vm, v, r->node->n1);
            pop_frame(vm);
            if (now && !w->last) {
                w->last = true;
                w->fired++;
                fired = true;
                push_frame(vm, (Frame){r->p, r->p->code.data + r->body, w->scope, NULL, vm->sp, rule_label(vm, w), 0, VISIBLE, NULL, 0, false, NULL});
                run(vm);                          /* -> R_RULE_END */
                pop_frame(vm);
            } else {
                w->last = now;
            }
        }
        vm->sp--;
        if (!fired) { vm->in_rule = false; return; }
    }
    vm->in_rule = false;
    const Node *first = vm->watchers.len ? vm->watchers.data[0]->rule->node : NULL;
    rt_begin_at(vm, "rule_storm", first ? first->line : 0, first ? first->col : 0, 1);
    vm->err_has_scope = true;
    vm->err_fatal = false;
    rt_param_long(vm, "n", MAX_CASCADE);
    rt_throw(vm);
}

static void s_switch(VM *vm, const Node *at)
{
    int sym = sym_intern(vm, at->s1.s, at->s1.n);
    Scope *owner = scope_find(frame_scope(vm), sym);
    if (!owner) {
        rt_begin(vm, "not_found", at->n1);
        rt_param(vm, "name", at->s1.s, at->s1.n);
        name_hints(vm, at->s1, false);
        rt_throw(vm);
    }
    Value v = scope_get_local(owner, sym)->val;
    if (!is_obj(v, O_TACTIC)) {
        rt_begin(vm, "not_a_tactic", at);
        rt_param(vm, "name", at->s1.s, at->s1.n);
        rt_param_cstr(vm, "type", type_name(v));
        rt_throw(vm);
    }
    Tactic *t = (Tactic *)v.as.o;
    if (at->flag) {
        t->active = true;
        for (int i = 0; i < t->nrules; i++) arm(vm, t->rules[i]);
    } else {
        t->active = false;
        size_t w = 0;
        for (size_t i = 0; i < vm->watchers.len; i++)
            if (vm->watchers.data[i]->tactic != t) vm->watchers.data[w++] = vm->watchers.data[i];
        vm->watchers.len = w;
    }
}

/* ====================================================================== classes (king.s_class) */

/* member_hints: did-you-mean over the object's fields and every method in its family */
static void member_hints(VM *vm, Str name, Instance *o)
{
    rt_hints(vm);
    size_t total = o->fields->n;
    for (ClassV *c = o->cls; c; c = c->parent) total += (size_t)c->nmethods;
    Str *cands = malloc((total ? total : 1) * sizeof(Str));
    if (!cands) return;
    size_t k = 0;
    for (size_t i = 0; i < o->fields->n; i++) {
        const char *s = sym_name(vm, o->fields->vars[i].sym);
        cands[k++] = (Str){s, strlen(s)};
    }
    for (ClassV *c = o->cls; c; c = c->parent)
        for (int i = 0; i < c->nmethods; i++) {
            const char *s = sym_name(vm, c->methods[i].sym);
            cands[k++] = (Str){s, strlen(s)};
        }
    long best = close_match(name.s, name.n, cands, k, 0.6);
    if (best >= 0) {
        rt_hint(vm, "did_you_mean");
        rt_hint_param(vm, "s", cands[best].s, cands[best].n);
    }
    free(cands);
}

static int field_index(ClassV *c, int sym)
{
    for (int i = 0; i < c->nfields; i++) if (c->fields[i].sym == sym) return i;
    return -1;
}

static void s_class(VM *vm, const ClassInfo *info)
{
    const Node *node = info->node;
    Scope *scope = frame_scope(vm);
    ClassV *parent = NULL;
    if (node->has_s2) {
        int ps = sym_intern(vm, node->s2.s, node->s2.n);
        Scope *owner = scope_find(scope, ps);
        if (!owner) {
            rt_begin(vm, "not_found", node->n1);
            rt_param(vm, "name", node->s2.s, node->s2.n);
            name_hints(vm, node->s2, false);
            rt_throw(vm);
        }
        Value pv = scope_get_local(owner, ps)->val;
        if (!is_obj(pv, O_CLASS)) {
            rt_begin(vm, "not_a_class", node->n1);
            rt_param(vm, "name", node->s2.s, node->s2.n);
            rt_param_cstr(vm, "type", type_name(pv));
            rt_throw(vm);
        }
        parent = (ClassV *)pv.as.o;
    }
    ClassV *cls = (ClassV *)vm_new_obj(vm, O_CLASS, sizeof(ClassV));
    cls->name = node->s1;
    cls->name_sym = sym_intern(vm, node->s1.s, node->s1.n);
    cls->cname = sym_name(vm, cls->name_sym);
    cls->parent = parent;
    cls->line = node->line;
    int pf = parent ? parent->nfields : 0;
    cls->fields = vm_alloc_raw(vm, (size_t)(pf + info->nfields + 1) * sizeof(ClassField));
    for (int i = 0; i < pf; i++) cls->fields[cls->nfields++] = parent->fields[i];
    cls->methods = vm_alloc_raw(vm, (size_t)(info->nmethods + 1) * sizeof(ClassMethod));
    push(vm, v_obj(cls));
    for (int i = 0; i < info->nfields; i++) {
        const Node *fn = info->fields[i]->node;
        int s = sym_intern(vm, fn->s1.s, fn->s1.n);
        if (parent && find_method(parent, s, NULL)) {
            rt_begin(vm, "class_clash_parent", fn);
            rt_param(vm, "name", fn->s1.s, fn->s1.n);
            rt_param(vm, "cls", node->s1.s, node->s1.n);
            rt_param_cstr(vm, "parent", parent->cname);
            rt_throw(vm);
        }
        ClassField entry = {s, info->fields[i], scope};
        int at = field_index(cls, s);
        if (at >= 0) cls->fields[at] = entry;     /* a child may change a parent's default */
        else cls->fields[cls->nfields++] = entry;
    }
    for (int i = 0; i < info->nmethods; i++) {
        Proto *mp = vm->protos.data[info->methods[i]];
        const Node *mn = node->l2.data[i];
        if (field_index(cls, mp->name_sym) >= 0) {
            rt_begin(vm, "class_clash_parent", mn);
            rt_param(vm, "name", mn->s1.s, mn->s1.n);
            rt_param(vm, "cls", node->s1.s, node->s1.n);
            rt_param_cstr(vm, "parent", parent ? parent->cname : "?");
            rt_throw(vm);
        }
        cls->methods[cls->nmethods].sym = mp->name_sym;
        cls->methods[cls->nmethods].fn = (Func *)func_new(vm, mp, scope).as.o;
        cls->nmethods++;
    }
    int depth = 0;
    for (ClassV *c = cls; c; c = c->parent) depth++;
    if (depth > 3) {
        StrBuf ch;
        sb_init(&ch);
        for (ClassV *c = cls; c; c = c->parent) {
            if (c != cls) sb_append_cstr(&ch, " ← ");
            sb_append(&ch, c->name.s, c->name.n);
        }
        char d[16];
        snprintf(d, sizeof d, "%d", depth);
        Param np[3] = {{"cls", node->s1.s, node->s1.n}, {"depth", d, strlen(d)}, {"chain", sb_cstr(&ch), ch.len}};
        vm_note(vm, "deep_inheritance", node->line, np, 3);
        sb_free(&ch);
    }
    vm->sp--;
    const_guard(vm, scope, cls->name_sym, node);
    scope_set(vm, scope, cls->name_sym, v_obj(cls));
}

/* ====================================================================== plans (king.s_plan) */

#define SIGNAL_NEED "\x01need"
#define SIGNAL_RESIGN "\x01resign"

static _Noreturn void signal_throw(VM *vm, const char *key, Value v)
{
    vm->signal = v;
    rt_begin_at(vm, key, 0, 0, 1);
    vm->err_fatal = false;
    rt_throw(vm);
}

/* errors.short_message: one line for the game review */
static Value short_message(VM *vm, int same_line)
{
    const char *key = strcmp(vm->err.key, "plan_lost") == 0 ? "plan_lost_short" : vm->err.key;
    StrBuf b;
    sb_init(&b);
    const char *t = catalog_get("msg", key, g_lang);
    if (t) fill(&b, t, vm->err.params, vm->err.nparams);
    else sb_append_cstr(&b, key);
    if (vm->err.line && (vm->err.line != same_line || vm->err.file != 0))
        where_tail(vm, &b, "line", vm->err.line, vm->err.file);
    Value r = text_new(vm, b.data ? b.data : "", b.len);
    sb_free(&b);
    return r;
}

enum { PLAN_DONE, PLAN_EXIT };

static int s_plan(VM *vm, const PlanInfo *info, size_t *next)
{
    size_t fi = vm->nframes - 1;
    Proto *p = vm->frames[fi].p;
    const Node *node = info->node;
    const_guard(vm, vm->frames[fi].scope, sym_intern(vm, node->s1.s, node->s1.n), node);   /* 1.4 */
    Game *g = game_new(vm, node);
    size_t base_sp = vm->sp;
    push(vm, v_obj(g));                           /* keeps the game alive while moves run */
    size_t move_sp = vm->sp, saved_frames = vm->nframes;
    int saved_depth = vm->depth;
    int saved_moves = vm->moves;
    bool saved_in_rule = vm->in_rule;
    size_t saved_stop = vm->stop_frames;          /* an error inside a sort key etc. skips vm_call's restore */
    jmp_buf jb, *outer = vm->jmp;
    volatile int i;
    volatile int result = PLAN_DONE;
    for (i = 0; i < info->nmoves; i++) {
        vm->jmp = &jb;
        if (setjmp(jb) == 0) {
            vm->frames[fi].ip = p->code.data + info->moves[i];
            vm->moves = saved_moves + 1;
            int r = run(vm);
            vm->moves = saved_moves;
            vm->jmp = outer;
            g->moves[i].status = MOVE_OK;
            g->won = true;
            if (r == R_EXIT) result = PLAN_EXIT; /* return / break / continue out of the move: it worked */
            break;
        }
        vm->jmp = outer;
        vm->stop_frames = saved_stop;
        vm->moves = saved_moves;
        if (vm->err_has_scope && !vm->err_fatal) blame_caller(vm);   /* the review names the program's line */
        if (vm->err_fatal) {                       /* not a QUEEN error: plans don't catch it */
            QError keep = vm->err;                 /* (the reference's `finally` still names the game) */
            bool keep_scope = vm->err_has_scope;
            vm->sp = base_sp;
            scope_set(vm, vm->frames[fi].scope, sym_intern(vm, node->s1.s, node->s1.n), v_obj(g));
            vm->err = keep;
            vm->err_has_scope = keep_scope;
            vm->err_fatal = true;
            rt_throw(vm);
        }
        while (vm->nframes > saved_frames) {       /* unwind: the functions' rules die with them */
            Frame *top = &vm->frames[vm->nframes - 1];
            if (top->fn) forget_rules(vm, top->scope);
            pop_frame(vm);
        }
        vm->depth = saved_depth;
        vm->sp = move_sp;
        vm->in_rule = saved_in_rule;
        vm->oom_node = NULL;
        Value reason;
        if (!strcmp(vm->err.key, SIGNAL_NEED)) {
            Param pr = {"cond", AS_TEXT(vm->signal)->s, AS_TEXT(vm->signal)->len};
            StrBuf b;
            sb_init(&b);
            fill(&b, ui("need_failed"), &pr, 1);
            reason = text_new(vm, b.data ? b.data : "", b.len);
            sb_free(&b);
        } else if (!strcmp(vm->err.key, SIGNAL_RESIGN)) {
            StrBuf b;
            sb_init(&b);
            sb_append_cstr(&b, ui("resigned"));
            if (vm->signal.tag != V_NOTHING) { sb_append_cstr(&b, ": "); fmt_value(vm, &b, vm->signal, false); }
            reason = text_new(vm, b.data ? b.data : "", b.len);
            sb_free(&b);
        } else {
            reason = short_message(vm, g->moves[i].line);
            if (!strcmp(vm->err.key, "not_found")) {  /* most likely a typo, not a lost move (D-039) */
                const char *nm = "";
                size_t nl = 0;
                for (int k = 0; k < vm->err.nparams; k++)
                    if (!strcmp(vm->err.params[k].name, "name")) { nm = vm->err.params[k].value; nl = vm->err.params[k].len; }
                char num[16];
                snprintf(num, sizeof num, "%d", g->moves[i].n);
                Param np[3] = {{"n", num, strlen(num)}, {"plan", node->s1.s, node->s1.n}, {"name", nm, nl}};
                vm_note(vm, "move_unknown_name", vm->err.line, np, 3);
            }
        }
        vm->signal = v_nothing();
        vm->blamed = 0;                            /* its frames are gone */
        g->moves[i].status = MOVE_LOST;
        g->moves[i].reason = reason;
    }
    vm->sp = base_sp;
    scope_set(vm, vm->frames[fi].scope, sym_intern(vm, node->s1.s, node->s1.n), v_obj(g));
    if (result == PLAN_EXIT) { g_exit.levels--; return PLAN_EXIT; }
    if (!g->won) {
        if (info->fallback < 0) {
            rt_begin(vm, "plan_lost", node);
            rt_param(vm, "name", node->s1.s, node->s1.n);
            StrBuf d;
            sb_init(&d);
            review_lines(vm, g, &d, "     ");
            vm->err.details = arena_copy(vm, d.data ? d.data : "", d.len);
            sb_free(&d);
            rt_throw(vm);
        }
        g->fallback = true;
        *next = (size_t)info->fallback;
    } else {
        *next = info->end;
    }
    return PLAN_DONE;
}

/* return from the function in the top frame (OP_RETURN, or a return that left plans) */
static void do_return(VM *vm, Value v)
{
    Frame *f = &vm->frames[vm->nframes - 1];
    vm->sp = f->base;
    if (f->ctor) v = v_obj(f->ctor);                /* init's own value is ignored: the call gives the object */
    if (vm->watchers.len || vm->known.len) forget_rules(vm, f->scope);
    pop_frame(vm);
    push(vm, v);
}

static int run(VM *vm)
{
    Frame *f = &vm->frames[vm->nframes - 1];
    Proto *p = f->p;
    const int32_t *ip = f->ip;
#define RELOAD() do { f = &vm->frames[vm->nframes - 1]; p = f->p; ip = f->ip; } while (0)
    for (;;) {
        OpCode op = (OpCode)*ip++;
        switch (op) {
        case OP_STMT:
            ip++;
            vm->oom_node = NULL;     /* a statement starts: no operator is running */
            if (vm->gc_wanted || vm->gc_stress) gc_collect(vm);
            if (g_interrupted) vm_check_interrupt(vm);
            break;
        case OP_POP: vm->sp--; break;
        case OP_DUP: { Value v = PEEK(0); push(vm, v); break; }
        case OP_SWAP: { Value t = PEEK(0); PEEK(0) = PEEK(1); PEEK(1) = t; break; }
        case OP_ROT: { Value a = PEEK(2); PEEK(2) = PEEK(1); PEEK(1) = PEEK(0); PEEK(0) = a; break; }
        case OP_UNPACK: {                                /* let a, b = [1, 2] (1.4, D-070) */
            int n = ip[0];
            const Node *at = NODE(p, ip[1]);
            ip += 2;
            Value v = PEEK(0);
            if (!is_list(v) || AS_LIST(v)->len != (size_t)n) {
                rt_begin(vm, is_list(v) ? "unpack_count" : "unpack_not_list", at);
                rt_param_long(vm, "n", n);
                if (is_list(v)) rt_param_long(vm, "got", (long)AS_LIST(v)->len);
                rt_param_cstr(vm, "type", type_name(v));
                rt_param_val(vm, "val", v, true);
                rt_throw(vm);
            }
            List *l = AS_LIST(v);
            vm->sp--;
            for (int i = n; i-- > 0;) push(vm, l->items[i]);
            break;
        }
        case OP_CHOOSE_FAIL: {                           /* choose x: nothing fit, and there's no else (1.4) */
            const Node *at = NODE(p, *ip++);
            f->ip = ip;
            rt_begin(vm, "choose_no_match", at->n1);       /* under the thing being chosen by */
            rt_param(vm, "expr", at->s2.s, at->s2.n);
            rt_param_val(vm, "val", PEEK(0), true);
            rt_throw(vm);
        }
        case OP_CONST: push(vm, p->consts.data[*ip++]); break;
        case OP_NOTHING: push(vm, v_nothing()); break;
        case OP_TRUE: push(vm, v_bool(true)); break;
        case OP_FALSE: push(vm, v_bool(false)); break;
        case OP_LOAD: {
            int sym = ip[0];
            const Node *at = NODE(p, ip[1]);
            ip += 2;
            Var *found = NULL;
            for (Scope *s = f->scope; s && !found; s = s->parent) found = scope_get_local(s, sym);
            if (!found) {
                rt_begin(vm, "not_found", at);
                rt_param(vm, "name", at->s1.s, at->s1.n);
                name_hints(vm, at->s1, false);
                rt_throw(vm);
            }
            push(vm, found->val);
            break;
        }
        case OP_LET: {
            int sym = ip[0];
            const Node *at = NODE(p, ip[1]);
            ip += 2;
            const_guard(vm, f->scope, sym, at);
            scope_set(vm, f->scope, sym, POP());
            scope_get_local(f->scope, sym)->promise = NULL;      /* let makes it anew: no promise (1.4) */
            break;
        }
        case OP_LET_PROMISE: {                           /* let x: from … to … = v (1.4, D-071) */
            int sym = ip[0];
            const Node *at = NODE(p, ip[1]);
            int lo = ip[2], hi = ip[3];
            ip += 4;
            const_guard(vm, f->scope, sym, at);
            Promise *pr = promise_new(vm, at->n2, lo >= 0 ? vm->protos.data[lo] : NULL,
                                      hi >= 0 ? vm->protos.data[hi] : NULL, f->scope);
            push(vm, v_obj(pr));
            Value v = promise_keep(vm, pr, sym, PEEK(1), at->n1, false);
            scope_set(vm, f->scope, sym, v);
            Var *var = scope_get_local(f->scope, sym);
            var->promise = pr;
            var->fixed = NULL;
            vm->sp -= 2;
            break;
        }
        case OP_BETWEEN: {                               /* x from A to B (1.4) */
            const Node *at = NODE(p, ip[0]);
            bool has_lo = ip[1] != 0, has_hi = ip[2] != 0;
            ip += 3;
            Value hi = has_hi ? POP() : v_nothing();
            Value lo = has_lo ? POP() : v_nothing();
            Value x = PEEK(0);
            bool in = true;
            for (int k = 0; k < 2 && in; k++) {
                if (!(k ? has_hi : has_lo)) continue;
                Value e = k ? hi : lo;
                int c;
                if (is_num(x) && is_num(e)) c = num_cmp(x, e);
                else if (is_text(x) && is_text(e)) c = text_cmp(AS_TEXT(x), AS_TEXT(e));
                else {
                    const char *word = maps_word_for(k ? "to" : "from", g_display);
                    rt_begin(vm, "cant_compare", at);
                    rt_param_cstr(vm, "a_type", type_name(x));
                    rt_param_cstr(vm, "b_type", type_name(e));
                    rt_param_cstr(vm, "op", word);
                    rt_throw(vm);
                }
                if (k ? c > 0 : c < 0) in = false;
            }
            PEEK(0) = v_bool(in);
            break;
        }
        case OP_RANGE_INCL: {                            /* for each i from a to b: a, a±1, …, b (1.4) */
            const Node *at = NODE(p, *ip++);
            for (int k = 1; k >= 0; k--) {
                Value e = PEEK(k);
                if (!is_int(e)) {
                    rt_begin(vm, "for_range_whole", at);
                    rt_param_cstr(vm, "type", type_name(e));
                    rt_param_val(vm, "val", e, true);
                    rt_throw(vm);
                }
            }
            wg_range_note(vm, PEEK(1), PEEK(0), at->n1, at->n2, at->line);
            Value r = wg_range(vm, PEEK(1), PEEK(0), at);
            vm->sp -= 2;
            push(vm, r);
            break;
        }
        case OP_GOAL_BEGIN: {                            /* find … (1.5, D-072): [limit] -> [found tried limit] */
            const Node *at = NODE(p, *ip++);
            Value lim = PEEK(0);
            if (lim.tag != V_NOTHING && (!is_int(lim) || num_cmp(lim, v_int(0)) < 0)) {
                rt_begin(vm, "goal_limit_bad", at->l2.data[0]);
                rt_param_cstr(vm, "type", type_name(lim));
                rt_param_val(vm, "val", lim, true);
                rt_throw(vm);
            }
            if (lim.tag != V_INT) lim = v_nothing();     /* more than any list can hold: no limit */
            if (lim.tag == V_NOTHING && at->flag && !at->n3) lim = v_int(1);   /* `find first`: one is enough */
            PEEK(0) = lim;
            Value found = list_new(vm, 0);
            PEEK(0) = found;
            push(vm, v_int(0));
            push(vm, lim);
            break;
        }
        case OP_GOAL_TRY: {
            int32_t k = *ip++;
            PEEK(k + 1).as.i++;
            break;
        }
        case OP_GOAL_ADD: {
            int32_t k = ip[0], keyed = ip[1], full = ip[2];
            ip += 3;
            if (keyed) {                                 /* by: [key value] pairs, sorted at the end */
                Value pair = list_new(vm, 2);
                push(vm, pair);
                list_push(vm, AS_LIST(pair), PEEK(2));
                list_push(vm, AS_LIST(pair), PEEK(1));
                PEEK(2) = pair;
                vm->sp -= 2;
            }
            List *found = AS_LIST(PEEK(k + 3));
            list_push(vm, found, PEEK(0));
            vm->sp--;
            Value lim = PEEK(k);
            if (!keyed && lim.tag == V_INT && (int64_t)found->len >= lim.as.i) ip = p->code.data + full;
            break;
        }
        case OP_GOAL_END: {
            const Node *at = NODE(p, ip[0]);
            bool early = ip[1] != 0;
            ip += 2;
            Value lim = PEEK(0), fv = PEEK(2);
            int64_t tried = PEEK(1).as.i;
            List *found = AS_LIST(fv);
            size_t fit = found->len;
            if (at->n3) goal_sort(vm, found, at);
            if (lim.tag == V_INT && (int64_t)found->len > lim.as.i) found->len = (size_t)lim.as.i;
            Value r = fv;
            if (at->flag) r = found->len ? found->items[0] : v_nothing();
            vm->last_goal.at = at;
            vm->last_goal.tried = tried;
            vm->last_goal.fit = fit;
            vm->last_goal.early = early;
            vm->sp -= 2;
            PEEK(0) = r;
            break;
        }
        case OP_LET_CONST: {                             /* const NAME = v (1.4) */
            int sym = ip[0];
            const Node *at = NODE(p, ip[1]);
            ip += 2;
            const_guard(vm, f->scope, sym, at);
            Value v = frozen_copy(vm, PEEK(0));
            vm->sp--;
            scope_set(vm, f->scope, sym, v);
            scope_get_local(f->scope, sym)->fixed = at;
            scope_get_local(f->scope, sym)->promise = NULL;
            break;
        }
        case OP_FIND: {
            int sym = ip[0];
            const Node *at = NODE(p, ip[1]);
            ip += 2;
            Scope *owner = scope_find(f->scope, sym);
            if (!owner) {
                rt_begin(vm, "not_remembered", at);
                rt_param(vm, "name", at->s1.s, at->s1.n);
                name_hints(vm, at->s1, true);
                rt_hint(vm, "not_remembered");
                rt_throw(vm);
            }
            if (!owner->parent) {
                rt_begin(vm, "assign_builtin", at);
                rt_param(vm, "name", at->s1.s, at->s1.n);
                rt_throw(vm);
            }
            Var *var = scope_get_local(owner, sym);
            if (var->fixed) const_error(vm, "const_assign", sym, var, at);
            push(vm, v_obj(owner));
            break;
        }
        case OP_LOAD_OWNER: {
            Scope *owner = (Scope *)PEEK(0).as.o;
            push(vm, scope_get_local(owner, *ip++)->val);
            break;
        }
        case OP_STORE_OWNER: {
            Value v = PEEK(0);
            Scope *owner = (Scope *)PEEK(1).as.o;
            int sym = ip[0];
            const Node *at = NODE(p, ip[1]);
            ip += 2;
            store_var(vm, owner, sym, v, at);        /* both stay on the stack while a promise is checked */
            vm->sp -= 2;
            break;
        }
        case OP_BIN: {
            BinOp bop = (BinOp)ip[0];
            const Node *at = NODE(p, ip[1]);
            ip += 2;
            Value b = PEEK(0), a = PEEK(1);
            Value r = e_bin(vm, bop, a, b, at);
            vm->sp -= 2;
            push(vm, r);
            break;
        }
        case OP_NOT: {
            const Node *at = NODE(p, *ip++);
            Value v = POP();
            push(vm, v_bool(!need_bool(vm, v, at)));
            break;
        }
        case OP_NEG: {
            const Node *at = NODE(p, *ip++);
            Value v = PEEK(0);
            if (!is_num(v)) {
                rt_begin(vm, "neg_bad", at);
                rt_param_cstr(vm, "type", type_name(v));
                rt_param_val(vm, "val", v, true);
                rt_throw(vm);
            }
            Value r = num_neg(vm, v);
            vm->sp--;
            push(vm, r);
            break;
        }
        case OP_BNOT: {                                  /* ~x (1.4) */
            const Node *at = NODE(p, *ip++);
            Value v = PEEK(0);
            if (!is_int(v)) bits_whole(vm, "~", v, at);
            Value r = int_bnot(vm, v);
            vm->sp--;
            push(vm, r);
            break;
        }
        case OP_IN: {
            const Node *at = NODE(p, *ip++);
            Value box = PEEK(0), item = PEEK(1);
            bool found;
            if (is_dict(box)) found = is_key(item) && dict_find(vm, AS_DICT(box), item) != NULL;
            else if (is_list(box)) {
                found = false;
                List *l = AS_LIST(box);
                for (size_t i = 0; i < l->len && !found; i++) found = deep_eq(vm, item, l->items[i]);
            } else if (is_text(box) && is_text(item)) {
                Text *h = AS_TEXT(box), *nd = AS_TEXT(item);
                found = nd->len == 0;
                for (size_t i = 0; !found && nd->len <= h->len && i <= h->len - nd->len; i++)
                    found = memcmp(h->s + i, nd->s, nd->len) == 0;
            } else {
                rt_begin(vm, "not_iterable", at->n2);
                rt_param_cstr(vm, "type", type_name(box));
                rt_throw(vm);
            }
            vm->sp -= 2;
            push(vm, v_bool(found != at->flag));
            break;
        }
        case OP_BOOL: need_bool(vm, PEEK(0), NODE(p, *ip++)); break;
        case OP_JUMP: ip = p->code.data + *ip; break;
        case OP_AND:
            if (!PEEK(0).as.b) ip = p->code.data + *ip;
            else { ip++; vm->sp--; }
            break;
        case OP_OR:
            if (PEEK(0).as.b) ip = p->code.data + *ip;
            else { ip++; vm->sp--; }
            break;
        case OP_COND: {
            const Node *at = NODE(p, ip[0]);
            Value v = POP();
            if (!need_bool(vm, v, at)) ip = p->code.data + ip[1];
            else ip += 2;
            break;
        }
        case OP_LIST: {
            size_t n = (size_t)*ip++;
            Value r = list_new(vm, n);
            List *l = AS_LIST(r);
            if (n) memcpy(l->items, &vm->stack[vm->sp - n], n * sizeof(Value));
            l->len = n;
            vm->sp -= n;
            push(vm, r);
            break;
        }
        case OP_DICT_NEW: push(vm, dict_new(vm)); break;
        case OP_DICT_KEY: {
            const Node *at = NODE(p, *ip++);
            Value k = PEEK(0);
            if (!is_key(k)) {
                rt_begin(vm, "bad_key", at);
                rt_param_cstr(vm, "type", type_name(k));
                rt_throw(vm);
            }
            if (dict_find(vm, AS_DICT(PEEK(1)), k)) {
                rt_begin(vm, "dup_key", at);
                rt_param_val(vm, "k", k, true);
                rt_throw(vm);
            }
            break;
        }
        case OP_DICT_PUT: {
            Value v = PEEK(0), k = PEEK(1);
            dict_set(vm, AS_DICT(PEEK(2)), k, v);
            vm->sp -= 2;
            break;
        }
        case OP_SHOW: {
            if (is_text(PEEK(0))) break;
            StrBuf *b = &vm->scratch[0];
            sb_clear(b);
            fmt_value(vm, b, PEEK(0), false);
            Value t = text_new(vm, b->data ? b->data : "", b->len);
            PEEK(0) = t;
            break;
        }
        case OP_CONCAT: {
            size_t n = (size_t)*ip++;
            StrBuf *b = &vm->scratch[0];
            sb_clear(b);
            for (size_t i = vm->sp - n; i < vm->sp; i++) sb_append(b, AS_TEXT(vm->stack[i])->s, AS_TEXT(vm->stack[i])->len);
            Value t = text_new(vm, b->data ? b->data : "", b->len);
            vm->sp -= n;
            push(vm, t);
            break;
        }
        case OP_INDEX: {
            const Node *at = NODE(p, *ip++);
            Value idx = PEEK(0), obj = PEEK(1), r;
            if (is_dict(obj)) {
                if (!is_key(idx)) {
                    rt_begin(vm, "bad_key", at);
                    rt_param_cstr(vm, "type", type_name(idx));
                    rt_throw(vm);
                }
                DictEntry *e = dict_find(vm, AS_DICT(obj), idx);
                if (!e) key_missing(vm, idx, AS_DICT(obj), at);
                r = e->val;
            } else {
                r = item_at(vm, obj, check_index(vm, obj, idx, at));
            }
            vm->sp -= 2;
            push(vm, r);
            break;
        }
        case OP_ATTR: {
            const Node *at = NODE(p, *ip++);
            if (is_obj(PEEK(0), O_POINTER)) {                /* p.value */
                if (!ptr_value_word(at)) pointer_attr(vm, at);
                PEEK(0) = ptr_read(vm, (Pointer *)PEEK(0).as.o, at);
                break;
            }
            if (is_obj(PEEK(0), O_MODULE)) {                 /* enemies.spawn */
                PEEK(0) = module_var(vm, (Module *)PEEK(0).as.o, at)->val;
                break;
            }
            if (is_obj(PEEK(0), O_INSTANCE)) {
                Instance *o = (Instance *)PEEK(0).as.o;
                int sym = sym_intern(vm, at->s1.s, at->s1.n);
                Var *fv = scope_get_local(o->fields, sym);
                Value r;
                if (fv) r = fv->val;
                else {
                    ClassV *owner;
                    Func *fn = find_method(o->cls, sym, &owner);
                    if (!fn) {
                        rt_begin(vm, "no_member", at);
                        rt_param(vm, "name", at->s1.s, at->s1.n);
                        rt_param_cstr(vm, "cls", o->cls->cname);
                        member_hints(vm, at->s1, o);
                        rt_throw(vm);
                    }
                    r = bound_new(vm, fn, o, owner);
                }
                PEEK(0) = r;
                break;
            }
            Value obj = need_dict(vm, PEEK(0), at);
            Value key = text_new(vm, at->s1.s, at->s1.n);
            DictEntry *e = dict_find(vm, AS_DICT(obj), key);
            if (!e) key_missing(vm, key, AS_DICT(obj), at);
            vm->sp--;
            push(vm, e->val);
            break;
        }
        case OP_SETITEM_CHECK: {
            const Node *at = NODE(p, ip[0]);
            bool compound = ip[1] != 0;
            ip += 2;
            Value key = PEEK(0), obj = PEEK(1);
            if (is_text(obj)) { rt_begin(vm, "text_immutable", at); rt_throw(vm); }
            if ((is_dict(obj) || is_list(obj)) && obj.as.o->frozen) frozen_change(vm, obj, at);
            if (is_dict(obj)) {
                if (!is_key(key)) {
                    rt_begin(vm, "bad_key", at->n2);
                    rt_param_cstr(vm, "type", type_name(key));
                    rt_throw(vm);
                }
                if (compound && !dict_find(vm, AS_DICT(obj), key)) key_missing(vm, key, AS_DICT(obj), at->n2);
            } else {
                PEEK(0) = v_int(check_index(vm, obj, key, at));
            }
            break;
        }
        case OP_SETATTR_CHECK: {
            const Node *at = NODE(p, ip[0]);
            bool may_create = ip[1] != 0;
            ip += 2;
            if (is_obj(PEEK(0), O_POINTER)) {            /* p.value = ... */
                if (!ptr_value_word(at)) pointer_attr(vm, at);
                vm->ptr_at = at;
                push(vm, v_nothing());
                break;
            }
            if (is_obj(PEEK(0), O_MODULE)) {             /* enemies.count = ...: only a name the file made */
                vm->set_at = at;
                Var *mv = module_var(vm, (Module *)PEEK(0).as.o, at);
                if (mv->fixed) const_error(vm, "const_assign", mv->sym, mv, at);
                push(vm, text_new(vm, at->s1.s, at->s1.n));
                break;
            }
            if (is_obj(PEEK(0), O_INSTANCE)) {           /* object.field = ... */
                Instance *o = (Instance *)PEEK(0).as.o;
                if (o->h.frozen) frozen_change(vm, PEEK(0), at);
                vm->set_at = at;                         /* a promise on the field speaks here (1.4) */
                int sym = sym_intern(vm, at->s1.s, at->s1.n);
                if (!scope_get_local(o->fields, sym)) {
                    if (find_method(o->cls, sym, NULL)) {
                        rt_begin(vm, "assign_method", at);
                        rt_param(vm, "name", at->s1.s, at->s1.n);
                        rt_param_cstr(vm, "cls", o->cls->cname);
                        rt_throw(vm);
                    }
                    if (!may_create) {                   /* inside its class, self.new = ... makes it (D-041) */
                        rt_begin(vm, "obj_new_field", at);
                        rt_param(vm, "name", at->s1.s, at->s1.n);
                        rt_param_cstr(vm, "cls", o->cls->cname);
                        member_hints(vm, at->s1, o);
                        rt_hint(vm, "obj_new_field");
                        rt_throw(vm);
                    }
                }
                push(vm, text_new(vm, at->s1.s, at->s1.n));
                break;
            }
            Value obj = need_dict(vm, PEEK(0), at);
            if (obj.as.o->frozen) frozen_change(vm, obj, at);
            Value key = text_new(vm, at->s1.s, at->s1.n);
            if (!dict_find(vm, AS_DICT(obj), key)) {
                rt_begin(vm, "dot_new_key", at);
                rt_param(vm, "name", at->s1.s, at->s1.n);
                if (at->n1->kind == N_NAME) rt_param(vm, "obj", at->n1->s1.s, at->n1->s1.n);
                else rt_param_cstr(vm, "obj", "…");
                key_hints(vm, key, AS_DICT(obj));
                rt_hint(vm, "dot_new_key");
                rt_throw(vm);
            }
            push(vm, key);
            break;
        }
        case OP_GETITEM_RAW: {
            Value key = PEEK(0), obj = PEEK(1);
            if (is_obj(obj, O_POINTER)) { push(vm, ptr_read(vm, (Pointer *)obj.as.o, vm->ptr_at)); break; }
            if (is_obj(obj, O_INSTANCE) || is_obj(obj, O_MODULE)) {
                Scope *sc = is_obj(obj, O_MODULE) ? ((Module *)obj.as.o)->scope : ((Instance *)obj.as.o)->fields;
                push(vm, scope_get_local(sc, sym_intern(vm, AS_TEXT(key)->s, AS_TEXT(key)->len))->val);
                break;
            }
            push(vm, is_dict(obj) ? dict_find(vm, AS_DICT(obj), key)->val : item_at(vm, obj, key.as.i));
            break;
        }
        case OP_SETITEM: {
            Value v = PEEK(0), key = PEEK(1), obj = PEEK(2);
            if (is_obj(obj, O_POINTER)) ptr_write(vm, (Pointer *)obj.as.o, v, vm->ptr_at);
            else if (is_obj(obj, O_INSTANCE))
                store_var(vm, ((Instance *)obj.as.o)->fields, sym_intern(vm, AS_TEXT(key)->s, AS_TEXT(key)->len), v,
                          vm->set_at);
            else if (is_obj(obj, O_MODULE))
                store_var(vm, ((Module *)obj.as.o)->scope, sym_intern(vm, AS_TEXT(key)->s, AS_TEXT(key)->len), v,
                          vm->set_at);
            else if (is_dict(obj)) dict_set(vm, AS_DICT(obj), key, v);
            else {
                List *l = AS_LIST(obj);
                int64_t i = key.as.i < 0 ? key.as.i + (int64_t)l->len : key.as.i;
                if (i < 0 || i >= (int64_t)l->len) {        /* the list shrank while the value was computed */
                    rt_begin_at(vm, "internal", 0, 0, 1);
                    rt_param_cstr(vm, "msg", "IndexError: list assignment index out of range");
                    rt_throw(vm);
                }
                l->items[i] = v;
            }
            vm->sp -= 3;
            break;
        }
        case OP_CALL: {
            int argc = ip[0];
            const Node *at = NODE(p, ip[1]);
            ip += 2;
            f->ip = ip;
            call_value(vm, argc, at);
            RELOAD();
            break;
        }
        case OP_RETURN: case OP_RETURN_NOTHING: {
            Value v = op == OP_RETURN ? POP() : v_nothing();
            do_return(vm, v);
            if (vm->stop_frames && vm->nframes == vm->stop_frames) return R_CALL_END;   /* back to vm_call */
            RELOAD();
            break;
        }
        case OP_ASK: {
            bool has = *ip++ != 0;
            StrBuf *b = &vm->scratch[1];
            sb_clear(b);
            if (has) {
                fmt_value(vm, b, PEEK(0), false);
                vm->sp--;
                if (b->len && b->data[b->len - 1] != ' ') sb_append_char(b, ' ');
                out_write(vm, b->data, b->len);
            }
            sb_clear(b);
            read_line(vm, b);
            if (!utf8_valid(b->data ? b->data : "", b->len)) {
                rt_begin_at(vm, "internal", 0, 0, 1);
                rt_param_cstr(vm, "msg", "UnicodeDecodeError: the input is not UTF-8");
                rt_throw(vm);
            }
            push(vm, text_new(vm, b->data ? b->data : "", b->len));
            break;
        }
        case OP_SAY: {
            size_t n = (size_t)*ip++;
            StrBuf *b = &vm->scratch[0];
            sb_clear(b);
            for (size_t i = vm->sp - n; i < vm->sp; i++) {
                if (i > vm->sp - n) sb_append_char(b, ' ');
                sb_append(b, AS_TEXT(vm->stack[i])->s, AS_TEXT(vm->stack[i])->len);
            }
            sb_append_char(b, '\n');
            out_write(vm, b->data, b->len);
            if (vm->out_tty) out_flush(vm);
            vm->sp -= n;
            break;
        }
        case OP_INSPECT_GOAL: {                          /* inspect find …: the value, then how it was found */
            const Node *g = NODE(p, *ip++);
            StrBuf *b = &vm->scratch[0];
            sb_clear(b);
            inspect_value(vm, b, PEEK(0));
            if (vm->last_goal.at == g)
                goal_review(vm, b, g, vm->last_goal.tried, vm->last_goal.fit, vm->last_goal.early);
            sb_append_char(b, '\n');
            out_write(vm, b->data, b->len);
            if (vm->out_tty) out_flush(vm);
            vm->sp--;
            break;
        }
        case OP_INSPECT: {
            StrBuf *b = &vm->scratch[0];
            sb_clear(b);
            inspect_value(vm, b, PEEK(0));
            sb_append_char(b, '\n');
            out_write(vm, b->data, b->len);
            if (vm->out_tty) out_flush(vm);
            vm->sp--;
            break;
        }
        case OP_USE: {
            const Node *at = NODE(p, *ip++);
            f->ip = ip;
            do_use(vm, at);                          /* a file may run its commands here */
            RELOAD();
            break;
        }
        case OP_FUNC: push(vm, func_new(vm, vm->protos.data[*ip++], f->scope)); break;
        case OP_FOR_PREP: {
            const Node *at = NODE(p, *ip++);
            Value it = PEEK(0), r;
            if (is_dict(it)) {
                Dict *d = AS_DICT(it);
                r = list_new(vm, d->live * 2);
                List *l = AS_LIST(r);
                for (size_t i = 0; i < d->n; i++)
                    if (d->e[i].live) { l->items[l->len++] = d->e[i].key; l->items[l->len++] = d->e[i].val; }
                r = iter_new(vm, r, IT_DICT);
            } else if (is_list(it)) {
                List *src = AS_LIST(it);
                r = list_new(vm, src->len);
                if (src->len) memcpy(AS_LIST(r)->items, src->items, src->len * sizeof(Value));
                AS_LIST(r)->len = src->len;
                r = iter_new(vm, r, IT_LIST);
            } else if (is_text(it)) {
                r = iter_new(vm, it, IT_TEXT);
            } else {
                rt_begin(vm, "not_iterable", at);
                rt_param_cstr(vm, "type", type_name(it));
                rt_hint(vm, "not_iterable");
                rt_throw(vm);
            }
            PEEK(0) = r;
            break;
        }
        case OP_FOR_NEXT: {
            int s1 = ip[0], s2 = ip[1];
            const Node *for_at = NODE(p, ip[3]);
            Iter *it = (Iter *)PEEK(0).as.o;
            Value a, b;
            bool done;
            if (it->mode == IT_TEXT) {
                Text *t = AS_TEXT(it->src);
                done = it->byte >= t->len;
                if (!done) {
                    uint32_t cp;
                    int k = utf8_decode(t->s + it->byte, t->len - it->byte, &cp);
                    if (k <= 0) k = 1;
                    a = v_int((int64_t)it->i);
                    b = text_new(vm, t->s + it->byte, (size_t)k);
                    it->byte += (size_t)k;
                }
            } else {
                List *l = AS_LIST(it->src);
                size_t step = it->mode == IT_DICT ? 2 : 1;
                done = it->i * step >= l->len;
                if (!done) {
                    if (it->mode == IT_DICT) { a = l->items[it->i * 2]; b = l->items[it->i * 2 + 1]; }
                    else { a = v_int((int64_t)it->i); b = l->items[it->i]; }
                }
            }
            if (done) { ip = p->code.data + ip[2]; break; }
            it->i++;
            ip += 4;
            const_guard(vm, f->scope, s1, for_at);
            if (s2 >= 0) const_guard(vm, f->scope, s2, for_at);
            if (s2 < 0) store_var(vm, f->scope, s1, it->mode == IT_DICT ? a : b, for_at);   /* promises (1.4) */
            else {
                push(vm, b);                             /* alive while a's promise is checked */
                store_var(vm, f->scope, s1, a, for_at);
                store_var(vm, f->scope, s2, PEEK(0), for_at);
                vm->sp--;
            }
            break;
        }
        case OP_REPEAT_PREP: {
            const Node *at = NODE(p, *ip++);
            Value n = PEEK(0);
            if (n.tag == V_FLOAT && num_is_integral_float(n.as.f)) n = int_from_double(vm, n.as.f);
            if (!is_int(n) || int_sign(n) < 0) {
                rt_begin(vm, "repeat_bad", at);
                rt_param_val(vm, "val", n, true);
                rt_throw(vm);
            }
            int64_t k;
            PEEK(0) = v_int(int_to_i64(n, &k) ? k : INT64_MAX);   /* 2^63 rounds never end anyway */
            break;
        }
        case OP_REPEAT_NEXT: {
            if (PEEK(0).as.i == 0) { ip = p->code.data + *ip; break; }
            PEEK(0).as.i--;
            ip++;
            break;
        }
        case OP_PTR_VAR: {
            int sym = ip[0];
            const Node *at = NODE(p, ip[1]);
            ip += 2;
            Scope *owner = NULL;
            for (Scope *s = f->scope; s && !owner; s = s->parent) if (scope_get_local(s, sym)) owner = s;
            if (!owner) {
                rt_begin(vm, "not_found", at);
                rt_param(vm, "name", at->s1.s, at->s1.n);
                name_hints(vm, at->s1, false);
                rt_throw(vm);
            }
            Pointer *ptr = ptr_new(vm, P_VAR);
            ptr->scope = owner;
            ptr->sym = sym;
            push(vm, v_obj(ptr));
            break;
        }
        case OP_PTR_ITEM: {
            const Node *at = NODE(p, *ip++);
            Value key = PEEK(0), obj = PEEK(1);
            Pointer *ptr;
            if (is_dict(obj)) {
                if (!is_key(key)) {
                    rt_begin(vm, "bad_key", at);
                    rt_param_cstr(vm, "type", type_name(key));
                    rt_param_val(vm, "val", key, true);
                    rt_throw(vm);
                }
                ptr = ptr_new(vm, P_KEY);
                ptr->box = obj.as.o;
                ptr->key = key;
            } else if (is_text(obj)) {
                rt_begin(vm, "pointer_into_text", at);
                rt_throw(vm);
            } else {
                int64_t i = check_index(vm, obj, key, at);
                ptr = ptr_new(vm, P_ITEM);
                ptr->box = obj.as.o;
                ptr->index = i < 0 ? i + (int64_t)AS_LIST(obj)->len : i;
            }
            vm->sp -= 2;
            push(vm, v_obj(ptr));
            break;
        }
        case OP_PTR_FIELD: {
            const Node *at = NODE(p, *ip++);
            Value obj = PEEK(0);
            if (is_obj(obj, O_POINTER) && ptr_value_word(at)) break;     /* pointer to p.value is p */
            Pointer *ptr;
            if (is_obj(obj, O_MODULE)) {                     /* pointer to enemies.spawn: its variable */
                Module *m = (Module *)obj.as.o;
                ptr = ptr_new(vm, P_VAR);
                ptr->scope = m->scope;
                ptr->sym = module_var(vm, m, at)->sym;
            } else if (is_obj(obj, O_INSTANCE)) {
                Instance *o = (Instance *)obj.as.o;
                int sym = sym_intern(vm, at->s1.s, at->s1.n);
                if (!scope_get_local(o->fields, sym) && !find_method(o->cls, sym, NULL)) {
                    rt_begin(vm, "no_member", at);
                    rt_param(vm, "name", at->s1.s, at->s1.n);
                    rt_param_cstr(vm, "cls", o->cls->cname);
                    member_hints(vm, at->s1, o);
                    rt_throw(vm);
                }
                ptr = ptr_new(vm, P_FIELD);
                ptr->scope = o->fields;
                ptr->sym = sym;
                ptr->box = obj.as.o;
            } else {
                Value d = need_dict(vm, obj, at);
                Value key = text_new(vm, at->s1.s, at->s1.n);
                if (!dict_find(vm, AS_DICT(d), key)) key_missing(vm, key, AS_DICT(d), at);
                ptr = ptr_new(vm, P_KEY);
                ptr->box = d.as.o;
                ptr->key = key;
            }
            vm->sp--;
            push(vm, v_obj(ptr));
            break;
        }
        case OP_DEREF: case OP_DEREF_CHECK: {
            const Node *at = NODE(p, *ip++);
            Value v = PEEK(0);
            if (!is_obj(v, O_POINTER)) {
                rt_begin(vm, "not_a_pointer", at);
                rt_param_cstr(vm, "type", type_name(v));
                rt_param_val(vm, "val", v, true);
                rt_throw(vm);
            }
            if (op == OP_DEREF) PEEK(0) = ptr_read(vm, (Pointer *)v.as.o, at);
            else { vm->ptr_at = at; push(vm, v_nothing()); }
            break;
        }
        case OP_DEGREES: {
            const Node *at = NODE(p, *ip++);
            f->ip = ip;
            Value d = POP();
            push(vm, wg_radians(vm, d, at));
            break;
        }
        case OP_HALT:
            return R_HALT;
        case OP_EXPR_POP:
            vm->last_value = POP();
            if (vm->repl && vm->last_value.tag != V_NOTHING) {   /* in the REPL, show the result */
                StrBuf *b = &vm->scratch[0];
                b->len = 0;
                fmt_value(vm, b, vm->last_value, true);
                sb_append_char(b, '\n');
                out_write(vm, b->data, b->len);
            }
            break;
        case OP_LAST_RESET: vm->last_value = v_nothing(); break;
        case OP_MOVE_NOTE: {
            const Node *at = NODE(p, *ip++);
            if (vm->last_value.tag == V_BOOL && !vm->last_value.as.b) vm_note(vm, "move_false_ignored", at->line, NULL, 0);
            break;
        }
        case OP_RULES:
            if (vm->watchers.len && !vm->in_rule) {
                f->ip = ip;
                check_rules(vm);
                RELOAD();
            }
            break;
        case OP_PLAN: {
            const PlanInfo *info = &p->plans.data[*ip++];
            f->ip = ip;
            size_t next = 0;
            int r = s_plan(vm, info, &next);
            RELOAD();
            if (r == PLAN_DONE) { ip = p->code.data + next; break; }
            if (g_exit.levels > 0) { f->ip = ip; return R_EXIT; }   /* more plans to leave: this run plays a move */
            if (g_exit.kind == EXIT_JUMP) { ip = p->code.data + g_exit.target; break; }
            do_return(vm, g_exit.value);
            g_exit.value = v_nothing();
            RELOAD();
            break;
        }
        case OP_MOVE_END: f->ip = ip; return R_MOVE_END;
        case OP_MOVE_EXIT:
            g_exit.kind = EXIT_JUMP;
            g_exit.levels = ip[0];
            g_exit.target = (size_t)ip[1];
            f->ip = ip + 2;
            return R_EXIT;
        case OP_MOVE_RETURN:
            g_exit.kind = EXIT_RETURN;
            g_exit.levels = *ip++;
            g_exit.value = POP();
            f->ip = ip;
            return R_EXIT;
        case OP_NEED: {
            const Node *at = NODE(p, *ip++);
            Value v = POP();
            if (need_bool(vm, v, at->n1)) break;
            if (vm->moves) signal_throw(vm, SIGNAL_NEED, text_new(vm, at->s2.s, at->s2.n));
            f->ip = ip;                              /* outside a plan: an error (D-064) */
            rt_begin(vm, "need_unmet", at);
            rt_param(vm, "cond", at->s2.s, at->s2.n);
            rt_throw(vm);
        }
        case OP_RESIGN: {
            bool has = *ip++;
            const Node *at = NODE(p, *ip++);
            Value reason = has ? POP() : v_nothing();
            if (vm->moves) signal_throw(vm, SIGNAL_RESIGN, reason);
            f->ip = ip;                              /* outside a plan: an error (D-064) */
            rt_begin(vm, has ? "resigned_here" : "resigned_here_plain", at);
            if (has) {
                if (is_text(reason)) rt_param(vm, "reason", AS_TEXT(reason)->s, AS_TEXT(reason)->len);
                else rt_param_val(vm, "reason", reason, false);
            }
            rt_throw(vm);
        }
        case OP_WHEN: {
            const RuleInfo *r = p->rules.data[*ip++];
            if (!known_find(vm, r->node, f->scope)) {
                Watcher *w = watcher_new(vm, r, f->scope, NULL);
                known_add(vm, r->node, f->scope, &w->h);
                arm(vm, w);                  /* running the same `when` again (in a loop) keeps the rule as is */
            }
            break;
        }
        case OP_TACTIC: {
            const TacticInfo *ti = &p->tactics.data[*ip++];
            Known *k = known_find(vm, ti->node, f->scope);
            Tactic *t;
            if (k) t = (Tactic *)k->obj;
            else {
                t = tactic_new(vm, ti->node, f->scope);
                push(vm, v_obj(t));
                for (int i = 0; i < ti->nrules; i++) t->rules[i] = watcher_new(vm, ti->rules[i], f->scope, t);
                vm->sp--;
                known_add(vm, ti->node, f->scope, &t->h);
            }
            const_guard(vm, f->scope, sym_intern(vm, ti->node->s1.s, ti->node->s1.n), ti->node);
            scope_set(vm, f->scope, sym_intern(vm, ti->node->s1.s, ti->node->s1.n), v_obj(t));   /* starts disabled */
            break;
        }
        case OP_SWITCH: f->ip = ip + 1; s_switch(vm, NODE(p, *ip++)); break;
        case OP_COND_END: f->ip = ip; return R_COND_END;
        case OP_FIELD_END: f->ip = ip; return R_FIELD_END;
        case OP_CLASS: f->ip = ip + 1; s_class(vm, &p->classes.data[*ip++]); break;
        case OP_SELF: {
            Scope *s = f->scope;
            while (s && !s->self_obj) s = s->parent;
            push(vm, s ? v_obj(s->self_obj) : v_nothing());
            break;
        }
        case OP_SUPER: {
            const Node *at = NODE(p, *ip++);
            Scope *ms = f->scope;
            while (ms && !ms->self_obj) ms = ms->parent;
            ClassV *parent = ms->owner->parent;
            if (!parent) {
                rt_begin(vm, "no_parent", at);
                rt_param_cstr(vm, "cls", ms->owner->cname);
                rt_throw(vm);
            }
            ClassV *owner;
            Func *fn = find_method(parent, sym_intern(vm, at->s1.s, at->s1.n), &owner);
            if (!fn) {
                rt_begin(vm, "no_method", at);
                rt_param(vm, "name", at->s1.s, at->s1.n);
                rt_param_cstr(vm, "cls", parent->cname);
                rt_throw(vm);
            }
            push(vm, bound_new(vm, fn, ms->self_obj, owner));
            break;
        }
        case OP_IS: {
            const Node *at = NODE(p, *ip++);
            Value c = PEEK(0), v = PEEK(1);
            if (!is_obj(c, O_CLASS)) {
                rt_begin(vm, "is_needs_class", at->n2);
                rt_param_cstr(vm, "type", type_name(c));
                rt_throw(vm);
            }
            bool yes = false;
            if (is_obj(v, O_INSTANCE))
                for (ClassV *k = ((Instance *)v.as.o)->cls; k && !yes; k = k->parent) yes = k == (ClassV *)c.as.o;
            vm->sp -= 2;
            push(vm, v_bool(yes));
            break;
        }
        case OP_RULE_END: f->ip = ip; return R_RULE_END;
        default:
            rt_begin_at(vm, "internal", 0, 0, 1);
            rt_param_cstr(vm, "msg", "VMOON: unknown instruction");
            rt_throw(vm);
        }
    }
#undef RELOAD
}

/* "Owner.method" — how a method call is named in errors and on the path to death */
static int method_label(VM *vm, ClassV *owner, Func *fn)
{
    StrBuf b;
    sb_init(&b);
    sb_append(&b, owner->name.s, owner->name.n);
    sb_append_char(&b, '.');
    sb_append_cstr(&b, sym_name(vm, fn->p->name_sym));
    int s = sym_intern(vm, b.data, b.len);
    sb_free(&b);
    return s;
}

/* king.call_value for a user function or method: arity, depth, a new scope, a new frame */
static void enter_function(VM *vm, Func *fn, size_t base, int argc, const Node *at, int label,
                           Instance *self, ClassV *owner, Instance *ctor)
{
    Proto *p = fn->p;
    if (argc != p->nparams) {
        StrBuf ps;
        sb_init(&ps);
        for (int i = 0; i < p->nparams; i++) {
            if (i) sb_append_cstr(&ps, ", ");
            sb_append_cstr(&ps, sym_name(vm, p->params[i]));
        }
        rt_begin(vm, "func_arity", at);
        rt_param_cstr(vm, "name", sym_name(vm, label));
        rt_param_long(vm, "want", p->nparams);
        rt_param_cstr(vm, "params", ps.len ? sb_cstr(&ps) : "—");
        rt_param_long(vm, "got", argc);
        sb_free(&ps);
        rt_throw(vm);
    }
    if (vm->depth >= MAX_DEPTH) { rt_begin(vm, "too_deep", at); rt_throw(vm); }
    Scope *local = scope_new(vm, fn->closure, p->name_sym);
    local->self_obj = self;
    local->owner = owner;
    for (int i = 0; i < argc; i++) scope_set(vm, local, p->params[i], vm->stack[base + 1 + (size_t)i]);
    if (p->pp) {                                     /* heal(amount: from 0 to 50): the call must keep it (1.4) */
        push(vm, v_obj(local));
        for (int i = 0; i < argc; i++) {
            if (!p->pp[i]) continue;
            Promise *pr = promise_new(vm, p->pp[i], p->pp_lo[i], p->pp_hi[i], local);
            Var *var = scope_get_local(local, p->params[i]);
            var->promise = pr;                       /* kept for the rest of the call too */
            const Node *arg = at->kind == N_CALL && at->l1.len == (size_t)argc ? at->l1.data[i] : at;
            var->val = promise_keep(vm, pr, p->params[i], var->val, arg, true);   /* the caret on what was passed */
        }
        vm->sp--;
    }
    push_frame(vm, (Frame){p, p->code.data, local, fn, base, label, at->line, VISIBLE, ctor, at->file, false, at});
    vm->sp = base + 1;                               /* keep the callee on the stack while it runs */
}

static bool is_constructor(VM *vm, int sym)
{
    const char *name = sym_name(vm, sym);
    const char *canon = maps_alias_canon(name, strlen(name));
    return !strcmp(name, "init") || (canon && !strcmp(canon, "init"));
}

/* one field's default, run in a hidden frame over the fields above it (a function of its own, so that
 * the longjmp below can't clobber the caller's variables) */
static Value field_default(VM *vm, ClassV *cls, const ClassField *f, Scope *above)
{
    size_t saved_frames = vm->nframes;
    push_frame(vm, (Frame){f->info->p, f->info->p->code.data + f->info->code, above, NULL, vm->sp, -1, 0,
                           HIDDEN_FIELD, NULL, 0, false, NULL});
    jmp_buf jb, *outer = vm->jmp;
    vm->jmp = &jb;
    if (setjmp(jb) != 0) {
        vm->jmp = outer;
        /* a default naming a field below it: say how fields see each other (D-041) */
        if (!vm->err_fatal && !strcmp(vm->err.key, "not_found")) {
            for (int k = 0; k < vm->err.nparams; k++) {
                if (strcmp(vm->err.params[k].name, "name")) continue;
                int s = sym_intern(vm, vm->err.params[k].value, vm->err.params[k].len);
                for (int j = 0; j < cls->nfields; j++)
                    if (cls->fields[j].sym == s) {
                        vm->err.hints_set = true;
                        vm->err.nhints = 1;
                        vm->err.hints[0].key = "field_sees_no_fields";
                        vm->err.hints[0].nparams = 0;
                    }
            }
        }
        rt_throw(vm);
    }
    run(vm);                                     /* -> R_FIELD_END */
    vm->jmp = outer;
    Value v = POP();
    while (vm->nframes > saved_frames) pop_frame(vm);
    return v;
}

/* ---------------------------------------------------------------- files brought in (as file use, D-054) */

static char *dup_or_die(const char *s)
{
    if (!s) return NULL;
    size_t n = strlen(s);
    char *r = malloc(n + 1);
    if (!r) { fputs("queen: out of memory\n", stderr); exit(1); }
    memcpy(r, s, n + 1);
    return r;
}

void vm_main_file(VM *vm, const char *name, const char *src, size_t len, const char *dir, const char *real)
{
    if (!vm->files.len) {
        SrcFile f;
        memset(&f, 0, sizeof f);
        f.state = FILE_LOADING;                      /* the main program runs as long as the program does */
        if (!VEC_PUSH(vm->files, f) || !VEC_PUSH(vm->loading, 0)) { fputs("queen: out of memory\n", stderr); exit(1); }
    }
    SrcFile *f = &vm->files.data[0];
    if (f->name != name) { free(f->name); f->name = dup_or_die(name); }
    if (f->dir != dir) { free(f->dir); f->dir = dup_or_die(dir); }
    if (f->real != real) { free(f->real); f->real = dup_or_die(real); }
    f->src = src;
    f->len = len;
}

const char *vm_file_dir(VM *vm, int file)
{
    if (file >= 0 && (size_t)file < vm->files.len && vm->files.data[file].dir) return vm->files.data[file].dir;
    return ".";
}

/* runs a file's commands once, in a frame of its own (a function of its own: the longjmp below can't clobber
 * the caller's variables). A file that breaks stays broken: files run once. */
static void run_file(VM *vm, int idx, Proto *pr, Scope *scope, const Node *at)
{
    size_t saved_frames = vm->nframes, saved_sp = vm->sp, saved_stop = vm->stop_frames;
    push_frame(vm, (Frame){pr, pr->code.data, scope, NULL, vm->sp, sym_intern(vm, vm->files.data[idx].name,
               strlen(vm->files.data[idx].name)), at->line, VISIBLE, NULL, at->file, true, at});
    jmp_buf jb, *outer = vm->jmp;
    vm->jmp = &jb;
    if (setjmp(jb) != 0) {
        vm->jmp = outer;
        vm->files.data[idx].state = FILE_FAILED;
        vm->loading.len--;
        vm->stop_frames = saved_stop;
        rt_throw(vm);
    }
    vm->stop_frames = 0;                             /* a return in here never ends a vm_call outside */
    run(vm);                                         /* -> R_HALT */
    vm->jmp = outer;
    vm->stop_frames = saved_stop;
    while (vm->nframes > saved_frames) pop_frame(vm);
    vm->sp = saved_sp;
    vm->files.data[idx].state = FILE_DONE;
    vm->loading.len--;
}

/* the name a file gets when `named` doesn't give one: its name without the folder and the extension */
static Str file_stem(Str path)
{
    size_t b = path.n;
    while (b && path.s[b - 1] != '/') b--;
    Str st = {path.s + b, path.n - b};
    for (size_t i = st.n; i-- > 1;)
        if (st.s[i] == '.') { st.n = i; break; }
    return st;
}

/* the files that are running their commands right now, from `from` on, then `to`: "a.qn → b.qn → a.qn" */
static void circle_text(VM *vm, StrBuf *out, int to)
{
    size_t k = 0;
    while (k < vm->loading.len && vm->loading.data[k] != to) k++;
    for (; k < vm->loading.len; k++) {
        sb_append_cstr(out, vm->files.data[vm->loading.data[k]].name);
        sb_append_cstr(out, " → ");
    }
    sb_append_cstr(out, vm->files.data[to].name);
}

/* reads a file brought in: a mistake in it is reported like one in the main program, at its own line */
static NodeList parse_file(VM *vm, int idx);

/* a file brought in for the first time: read it, run its commands once, in a scope of its own */
void vm_run_module(VM *vm, int idx, const Node *at)
{
    NodeList body = parse_file(vm, idx);
    Proto *pr = compile_program(vm, &body);
    Scope *wg = scope_new(vm, NULL, vm->sym_builtins);
    weathergirl_install(vm, wg, NULL);
    Scope *scope = scope_new(vm, wg, sym_intern(vm, vm->files.data[idx].name, strlen(vm->files.data[idx].name)));
    Module *m = (Module *)vm_new_obj(vm, O_MODULE, sizeof(Module));
    m->scope = scope;
    m->file = idx;
    vm->files.data[idx].module = v_obj(m);
    if (!VEC_PUSH(vm->loading, idx)) vm_oom(vm);
    run_file(vm, idx, pr, scope, at);
}

/* a file that comes with QUEEN (lib/: raylib.redo, window.qn): found again, or taken from the binary anew */
int vm_bring_embedded(VM *vm, const Node *at, const char *file, bool *fresh)
{
    char real[256], shown[256];
    snprintf(real, sizeof real, "queen:%s", file);
    snprintf(shown, sizeof shown, "<queen>/%s", file);
    *fresh = false;
    for (size_t i = 0; i < vm->files.len; i++)
        if (vm->files.data[i].real && !strcmp(vm->files.data[i].real, real)) {
            int st = vm->files.data[i].state;
            if (st == FILE_LOADING || st == FILE_FAILED) {
                StrBuf circle;
                sb_init(&circle);
                if (st == FILE_LOADING) circle_text(vm, &circle, (int)i);
                rt_begin(vm, st == FILE_LOADING ? "use_circular" : "use_file_failed", at);
                rt_param_cstr(vm, "path", vm->files.data[i].name);
                rt_param(vm, "circle", sb_cstr(&circle), circle.len);
                sb_free(&circle);
                rt_throw(vm);
            }
            return (int)i;
        }
    const EmbeddedFile *e = NULL;
    for (const EmbeddedFile *q = EMBEDDED_LANG; q->name && !e; q++)
        if (!strcmp(q->name, file)) e = q;
    if (!e) vm_oom(vm);                              /* the build forgot it: can't happen */
    SrcFile nf;
    memset(&nf, 0, sizeof nf);
    nf.name = dup_or_die(shown);
    nf.real = dup_or_die(real);
    nf.dir = dup_or_die(vm_file_dir(vm, 0));
    char *src = malloc(e->len + 1);
    if (!src) vm_oom(vm);
    memcpy(src, e->data, e->len);
    src[e->len] = '\0';
    nf.src = src;
    nf.len = e->len;
    nf.owned = true;
    nf.state = FILE_LOADING;
    if (!VEC_PUSH(vm->files, nf)) vm_oom(vm);
    *fresh = true;
    return (int)vm->files.len - 1;
}

/* a mistake in the text of a file brought in: reported like one in the main program, with how it was reached */
static _Noreturn void file_text_failed(VM *vm, int idx, const QError *e)
{
    vm->files.data[idx].state = FILE_FAILED;
    vm->err = *e;
    StrBuf chain, line;                              /* how the program got to this file */
    sb_init(&chain);
    sb_init(&line);
    for (size_t k = 0; k < vm->loading.len; k++) {
        sb_append_cstr(&chain, vm->files.data[vm->loading.data[k]].name);
        sb_append_cstr(&chain, " → ");
    }
    sb_append_cstr(&chain, vm->files.data[idx].name);
    Param pc = {"chain", chain.data, chain.len};
    sb_append_cstr(&line, "\n  ");
    fill(&line, ui("brought_in"), &pc, 1);
    vm->err.details = arena_copy(vm, line.data, line.len);
    sb_free(&chain);
    sb_free(&line);
    vm->err_has_scope = false;
    vm->err_fatal = true;                            /* a broken file isn't something a plan can try again */
    rt_throw(vm);
}

static NodeList parse_file(VM *vm, int idx)
{
    FrontCtx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.arena = &vm->files.data[idx].arena;
    ctx.file = idx;
    TokenList toks;
    if (setjmp(ctx.jmp) == 0) {
        lex(&ctx, vm->files.data[idx].src, vm->files.data[idx].len, &toks);
        return parse_program(&ctx, &toks);
    }
    file_text_failed(vm, idx, &ctx.err);
}

Node *vm_parse_redo(VM *vm, int idx)
{
    FrontCtx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.arena = &vm->files.data[idx].arena;
    ctx.file = idx;
    ctx.redo = true;
    TokenList toks;
    if (setjmp(ctx.jmp) == 0) {
        lex(&ctx, vm->files.data[idx].src, vm->files.data[idx].len, &toks);
        return parse_redo(&ctx, &toks);
    }
    file_text_failed(vm, idx, &ctx.err);
}

int vm_bring_file(VM *vm, const Node *at, bool *fresh)
{
    const SrcFile *from = &vm->files.data[at->file];
    *fresh = false;
    if (memchr(at->s1.s, '\0', at->s1.n)) {          /* a path can't hold NUL: no such file */
        rt_begin(vm, "use_file_missing", at);
        rt_param(vm, "path", at->s1.s, at->s1.n);
        rt_throw(vm);
    }
    char *written = malloc(at->s1.n + 1);
    if (!written) vm_oom(vm);
    memcpy(written, at->s1.s, at->s1.n);
    written[at->s1.n] = '\0';
    char *full = files_join(from->dir ? from->dir : ".", written);
    char *from_folder = files_dirname(from->name);
    char *shown = files_join(from_folder, written);
    free(from_folder);
    free(written);
    if (!full || !shown) { free(full); free(shown); vm_oom(vm); }
    char real[PATH_MAX];
    bool found = realpath(full, real) != NULL;
    int idx = -1;
    for (size_t i = 0; found && i < vm->files.len; i++)
        if (vm->files.data[i].real && !strcmp(vm->files.data[i].real, real)) { idx = (int)i; break; }
    if (idx >= 0) {
        free(full);
        free(shown);
        const char *problem = vm->files.data[idx].state == FILE_LOADING ? "use_circular"
                            : vm->files.data[idx].state == FILE_FAILED ? "use_file_failed" : NULL;
        if (problem) {
            StrBuf circle;
            sb_init(&circle);
            if (!strcmp(problem, "use_circular")) circle_text(vm, &circle, idx);
            rt_begin(vm, problem, at);
            rt_param_cstr(vm, "path", vm->files.data[idx].name);
            rt_param(vm, "circle", sb_cstr(&circle), circle.len);
            sb_free(&circle);
            rt_throw(vm);
        }
        return idx;
    }
    int why = SRC_MISSING;
    size_t n = 0;
    char *src = found ? source_load(real, &n, &why) : NULL;
    if (!src) {
        rt_begin(vm, why == SRC_FOLDER ? "use_file_folder" : why == SRC_NOT_UTF8 ? "use_file_not_utf8" : "use_file_missing", at);
        rt_param_cstr(vm, "path", shown);
        free(full);
        free(shown);
        rt_hint(vm, why == SRC_MISSING ? "use_file_missing" : why == SRC_FOLDER ? "use_file_folder" : "use_file_not_utf8");
        rt_throw(vm);
    }
    SrcFile nf;
    memset(&nf, 0, sizeof nf);
    nf.name = shown;
    nf.real = dup_or_die(real);
    nf.dir = files_base_dir(full);
    free(full);
    nf.src = src;
    nf.len = n;
    nf.owned = true;
    nf.state = FILE_LOADING;
    if (!VEC_PUSH(vm->files, nf)) { free(nf.name); free(nf.real); free(nf.dir); free(src); vm_oom(vm); }
    *fresh = true;
    return (int)vm->files.len - 1;
}

static void use_file(VM *vm, const Node *at)
{
    int bind = -1;
    if (at->has_s2) bind = sym_intern(vm, at->s2.s, at->s2.n);
    else {
        Str stem = file_stem(at->s1);
        if (!is_name_text(stem.s, stem.n)) {
            rt_begin(vm, "use_bad_name", at);
            rt_param(vm, "path", at->s1.s, at->s1.n);
            rt_param(vm, "stem", stem.s, stem.n);
            rt_throw(vm);
        }
        bind = sym_intern(vm, stem.s, stem.n);
    }
    if (at->s1.n > 5 && !memcmp(at->s1.s + at->s1.n - 5, ".redo", 5)) {
        rt_begin(vm, "use_not_a_program", at);       /* a .redo file describes a library: as library use */
        rt_param(vm, "path", at->s1.s, at->s1.n);
        rt_throw(vm);
    }
    bool fresh;
    int idx = vm_bring_file(vm, at, &fresh);
    if (fresh) vm_run_module(vm, idx, at);
    else if (vm->files.data[idx].module.tag == V_NOTHING || ((Module *)vm->files.data[idx].module.as.o)->lib) {
        rt_begin(vm, "use_not_a_program", at);      /* a .redo file isn't a program to run */
        rt_param_cstr(vm, "path", vm->files.data[idx].name);
        rt_throw(vm);
    }
    const_guard(vm, frame_scope(vm), bind, at);
    scope_set(vm, frame_scope(vm), bind, vm->files.data[idx].module);
}

/* king.instantiate: defaults for every field (seeing the fields above), then init or the arguments in order */
/* ---------------------------------------------------------------- calling QUEEN from C */

static void call_value(VM *vm, int argc, const Node *at);
static Value through_pointers(VM *vm, Value fv, const Node *at);
Value vm_call(VM *vm, Value fn, const Value *args, int argc, const Node *at)
{
    size_t frames = vm->nframes;
    fn = through_pointers(vm, fn, at);
    if (is_obj(fn, O_BUILTIN)) {                /* a Weathergirl function speaks under its own name */
        const BuiltinDef *b = &WEATHERGIRL[((Builtin *)fn.as.o)->id];
        const char *name = maps_word_for(b->name, g_display);
        if (argc < b->min_args || argc > wg_max_args(b)) {
            char want[48];
            if (b->min_args == wg_max_args(b)) snprintf(want, sizeof want, "%d", b->min_args);
            else snprintf(want, sizeof want, "%d–%d", b->min_args, wg_max_args(b));
            rt_begin(vm, "builtin_arity", at);
            rt_param_cstr(vm, "name", name);
            rt_param_cstr(vm, "want", want);
            rt_param_long(vm, "got", argc);
            rt_throw(vm);
        }
        Value copy[8];
        for (int i = 0; i < argc && i < 8; i++) copy[i] = args[i];
        return b->fn(vm, copy, argc, at, name);
    }
    if (is_obj(fn, O_CFUNC)) return clib_call(vm, (CFunc *)fn.as.o, args, argc, at);
    if (is_obj(fn, O_CSTRUCT)) return clib_make(vm, (CMaker *)fn.as.o, args, argc, at);
    push(vm, fn);
    for (int i = 0; i < argc; i++) push(vm, args[i]);
    call_value(vm, argc, at);
    if (vm->nframes > frames) {                 /* a QUEEN function: run it until it returns here */
        size_t saved = vm->stop_frames;
        vm->stop_frames = frames;
        run(vm);                                /* -> R_CALL_END */
        vm->stop_frames = saved;
    }
    return vm->stack[--vm->sp];
}

void vm_root(VM *vm, Value v) { push(vm, v); }
void vm_unroot(VM *vm, size_t n) { vm->sp -= n; }

static int text_cmp(Text *x, Text *y);

int vm_order(Value a, Value b, bool *ok)
{
    *ok = true;
    if (is_num(a) && is_num(b)) return num_cmp(a, b);
    if (is_text(a) && is_text(b)) return text_cmp(AS_TEXT(a), AS_TEXT(b));
    *ok = false;
    return 0;
}

static void instantiate(VM *vm, ClassV *cls, size_t base, int argc, const Node *at)
{
    Instance *obj = instance_new(vm, cls);
    push(vm, v_obj(obj));                            /* alive while defaults run */
    for (int i = 0; i < cls->nfields; i++) {
        const ClassField *f = &cls->fields[i];
        Scope *above = scope_new(vm, f->scope, cls->name_sym);
        for (size_t k = 0; k < obj->fields->n; k++) scope_set(vm, above, obj->fields->vars[k].sym, obj->fields->vars[k].val);
        scope_set(vm, obj->fields, f->sym, field_default(vm, cls, f, above));
    }
    for (int i = 0; i < cls->nfields; i++) {         /* hp: from 0 to max_hp — once every field is there (1.4) */
        const ClassField *f = &cls->fields[i];
        if (!f->info->lo && !f->info->hi) continue;
        if (!obj->fields->parent) obj->fields->parent = f->scope;    /* edges see the fields, then the class's world */
        Promise *pr = promise_new(vm, f->info->node->n2, f->info->lo, f->info->hi, obj->fields);
        Var *var = scope_get_local(obj->fields, f->sym);
        var->promise = pr;
        var->val = promise_keep(vm, pr, f->sym, var->val, f->info->node->n1, false);
    }
    for (ClassV *c = cls; c; c = c->parent)
        for (int i = 0; i < c->nmethods; i++)
            if (is_constructor(vm, c->methods[i].sym)) {
                enter_function(vm, c->methods[i].fn, base, argc, at, method_label(vm, c, c->methods[i].fn), obj, c, obj);
                return;
            }
    if (argc > cls->nfields) {                       /* no init: the values fill the fields in order */
        StrBuf names;
        sb_init(&names);
        for (int i = 0; i < cls->nfields; i++) {
            if (i) sb_append_cstr(&names, ", ");
            sb_append_cstr(&names, sym_name(vm, cls->fields[i].sym));
        }
        rt_begin(vm, "ctor_too_many", at);
        rt_param_cstr(vm, "cls", cls->cname);
        rt_param_long(vm, "want", cls->nfields);
        rt_param_cstr(vm, "fields", names.len ? sb_cstr(&names) : "—");
        rt_param_long(vm, "got", argc);
        sb_free(&names);
        rt_throw(vm);
    }
    for (int i = 0; i < argc; i++) store_var(vm, obj->fields, cls->fields[i].sym, vm->stack[base + 1 + (size_t)i], at);
    vm->sp = base;
    push(vm, v_obj(obj));
}

/* calling a pointer calls what it points at: no new level appears, the program just repeats that (D-054) */
static Value through_pointers(VM *vm, Value fv, const Node *at)
{
    for (int hops = 0; is_obj(fv, O_POINTER); hops++) {
        if (hops == 100) { rt_begin(vm, "pointer_loop", at); rt_throw(vm); }
        fv = ptr_read(vm, (Pointer *)fv.as.o, at);
    }
    return fv;
}

static void call_value(VM *vm, int argc, const Node *at)
{
    size_t base = vm->sp - (size_t)argc - 1;
    Value fv = vm->stack[base] = through_pointers(vm, vm->stack[base], at);
    const char *fname;
    size_t fname_n;
    call_name(at, &fname, &fname_n);
    if (is_obj(fv, O_BUILTIN)) {
        const BuiltinDef *b = &WEATHERGIRL[((Builtin *)fv.as.o)->id];
        if (argc < b->min_args || argc > wg_max_args(b)) {
            char want[48];
            if (b->min_args == wg_max_args(b)) snprintf(want, sizeof want, "%d", b->min_args);
            else snprintf(want, sizeof want, "%d–%d", b->min_args, wg_max_args(b));
            rt_begin(vm, "builtin_arity", at);
            rt_param(vm, "name", fname, fname_n);
            rt_param_cstr(vm, "want", want);
            rt_param_long(vm, "got", argc);
            rt_throw(vm);
        }
        char *fn = (char *)arena_copy(vm, fname, fname_n);
        const Node *saved = vm->oom_node;
        vm->oom_node = at;                           /* MemoryError in a builtin: reported at the call (D-034) */
        Value r = b->fn(vm, &vm->stack[base + 1], argc, at, fn);
        vm->oom_node = saved;
        vm->sp = base;
        push(vm, r);
        return;
    }
    if (is_obj(fv, O_CFUNC) || is_obj(fv, O_CSTRUCT)) {    /* a function of a C library (D-055), a struct maker */
        Value r = is_obj(fv, O_CFUNC) ? clib_call(vm, (CFunc *)fv.as.o, &vm->stack[base + 1], argc, at)
                                      : clib_make(vm, (CMaker *)fv.as.o, &vm->stack[base + 1], argc, at);
        vm->sp = base;
        push(vm, r);
        return;
    }
    if (is_obj(fv, O_FUNC)) {
        Func *fn = (Func *)fv.as.o;
        enter_function(vm, fn, base, argc, at, fn->p->name_sym, NULL, NULL, NULL);
        return;
    }
    if (is_obj(fv, O_BOUND)) {
        Bound *b = (Bound *)fv.as.o;
        enter_function(vm, b->fn, base, argc, at, method_label(vm, b->owner, b->fn), b->obj, b->owner, NULL);
        return;
    }
    if (is_obj(fv, O_CLASS)) {
        instantiate(vm, (ClassV *)fv.as.o, base, argc, at);
        return;
    }
    rt_begin(vm, "not_callable", at);
    rt_param(vm, "name", fname, fname_n);
    rt_param_cstr(vm, "type", type_name(fv));
    rt_throw(vm);
}

/* ====================================================================== running a program */

bool vm_begin(VM *vm)
{
    jmp_buf jb;
    vm->jmp = &jb;
    vm->out_tty = isatty(1);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_sigint;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);              /* no SA_RESTART: a waiting `ask` returns at once */
    signal(SIGPIPE, SIG_IGN);
    bool ok = false;
    if (setjmp(jb) == 0) {
        vm->builtins = scope_new(vm, NULL, vm->sym_builtins);
        weathergirl_install(vm, vm->builtins, NULL);
        vm->main = scope_new(vm, vm->builtins, vm->sym_main);
        weathergirl_seed(vm);
        vm->fcap = 64;
        vm->frames = malloc(vm->fcap * sizeof(Frame));
        if (!vm->frames) vm_oom(vm);
        ok = vm->started = true;
    } else {
        report(vm);
    }
    vm->jmp = NULL;
    return ok;
}

/* What the reference's `finally` blocks do while an error flies out (it matters only when something runs
 * next, i.e. in the REPL): every function that ends takes its rules with it, the rule flag drops. */
static void unwind_all(VM *vm)
{
    while (vm->nframes > 1) {
        Frame *top = &vm->frames[vm->nframes - 1];
        if (top->fn && (vm->watchers.len || vm->known.len)) forget_rules(vm, top->scope);
        pop_frame(vm);
    }
    vm->nframes = 0;
    vm->sp = 0;
    vm->depth = 0;
    vm->in_rule = false;
    vm->signal = v_nothing();
    vm->oom_node = NULL;
    vm->stop_frames = 0;
    g_exit.levels = 0;
    g_exit.value = v_nothing();
    g_interrupted = 0;
}

int vm_exec(VM *vm, const NodeList *body)
{
    jmp_buf jb;
    vm->jmp = &jb;
    volatile int status = 0;
    if (setjmp(jb) == 0) {
        Proto *main_p = compile_program(vm, body);
        vm->nframes = 1;
        vm->frames[0] = (Frame){main_p, main_p->code.data, vm->main, NULL, 0, vm->sym_main, 0, VISIBLE, NULL, 0, false, NULL};
        vm->depth = 0;
        run(vm);
        out_flush(vm);
        vm->nframes = 0;
    } else {
        /* the reference reports after its `finally` blocks ran: the functions the error flew out of have
         * already taken their rules with them (a local tactic shows as "off" in the autopsy) */
        for (size_t i = vm->nframes; i-- > 1;)
            if (vm->frames[i].fn && (vm->watchers.len || vm->known.len)) forget_rules(vm, vm->frames[i].scope);
        report(vm);
        status = 1;
        unwind_all(vm);
    }
    fflush(stdout);
    vm->jmp = NULL;
    return status;
}

int vm_run(VM *vm, const NodeList *body)
{
    if (!vm->started && !vm_begin(vm)) return 1;
    return vm_exec(vm, body);
}
