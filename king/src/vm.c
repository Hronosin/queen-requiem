/* VMOON's main loop, runtime errors and the error report with its autopsy.
 * Ports king.py (statements and expressions) and errors.render (the autopsy part). */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "unicode.h"
#include "vm.h"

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
}

void rt_begin(VM *vm, const char *key, const Node *where)
{
    if (where) rt_begin_at(vm, key, where->line, where->col, where->length);
    else rt_begin_at(vm, key, 0, 0, 1);
    vm->err_has_scope = true;   /* raised while a statement runs: the autopsy shows its scope */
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
    rt_throw(vm);
}

/* ====================================================================== the autopsy (errors.render) */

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

static void render_autopsy(VM *vm, StrBuf *out, bool color)
{
    Frame *top = &vm->frames[vm->nframes - 1];
    /* shown: names from the innermost scope outwards, each name once, the Weathergirl scope excluded */
    struct { int sym; Value val; } *shown = NULL;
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
            nshown++;
        }
    }
    size_t depth = vm->nframes - 1;      /* ctx.stack: the calls, not the main program */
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
        for (size_t i = 1; i < vm->nframes; i++) {
            sb_clear(&v);
            sb_append_cstr(&v, sym_name(vm, vm->frames[i].label_sym));
            if (vm->frames[i].call_line) {
                char tail[64];
                snprintf(tail, sizeof tail, " (%s %d)", ui("from_line"), vm->frames[i].call_line);
                sb_append_cstr(&v, tail);
            }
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
    StrBuf tail;
    sb_init(&tail);
    if (vm->err_has_scope && vm->nframes) render_autopsy(vm, &tail, color);
    vm->err.tail = tail.len ? sb_cstr(&tail) : NULL;
    StrBuf out;
    sb_init(&out);
    render_error(&out, &vm->err, vm->src, vm->src_len, vm->filename, color);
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
    const Node *c = call->n1;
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

static const char *const OP_NAMES[] = {"+", "-", "*", "/", "%", "**", "==", "!=", "<", ">", "<=", ">="};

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

static Value binop(VM *vm, BinOp op, Value a, Value b, const Node *at)
{
    const char *opname = OP_NAMES[op];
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

static void do_use(VM *vm, const Node *at)
{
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
    weathergirl_install(vm, vm->builtins, mod);
}

/* ====================================================================== the loop */

static const Node *NODE(const Proto *p, int32_t i) { return p->nodes.data[i]; }

static void call_value(VM *vm, int argc, const Node *at);

static void run(VM *vm)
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
        case OP_LET: scope_set(vm, f->scope, *ip++, POP()); break;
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
            push(vm, v_obj(owner));
            break;
        }
        case OP_LOAD_OWNER: {
            Scope *owner = (Scope *)PEEK(0).as.o;
            push(vm, scope_get_local(owner, *ip++)->val);
            break;
        }
        case OP_STORE_OWNER: {
            Value v = POP();
            Scope *owner = (Scope *)POP().as.o;
            scope_set(vm, owner, *ip++, v);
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
            const Node *at = NODE(p, *ip++);
            Value obj = need_dict(vm, PEEK(0), at);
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
            push(vm, is_dict(obj) ? dict_find(vm, AS_DICT(obj), key)->val : item_at(vm, obj, key.as.i));
            break;
        }
        case OP_SETITEM: {
            Value v = PEEK(0), key = PEEK(1), obj = PEEK(2);
            if (is_dict(obj)) dict_set(vm, AS_DICT(obj), key, v);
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
            vm->sp = f->base;
            vm->nframes--;
            push(vm, v);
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
        case OP_USE: do_use(vm, NODE(p, *ip++)); break;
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
            ip += 3;
            if (s2 < 0) scope_set(vm, f->scope, s1, it->mode == IT_DICT ? a : b);
            else { scope_set(vm, f->scope, s1, a); scope_set(vm, f->scope, s2, b); }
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
        case OP_HALT:
            return;
        default:
            rt_begin_at(vm, "internal", 0, 0, 1);
            rt_param_cstr(vm, "msg", "VMOON: unknown instruction");
            rt_throw(vm);
        }
    }
#undef RELOAD
}

static void call_value(VM *vm, int argc, const Node *at)
{
    size_t base = vm->sp - (size_t)argc - 1;
    Value fv = vm->stack[base];
    const char *fname;
    size_t fname_n;
    call_name(at, &fname, &fname_n);
    if (is_obj(fv, O_BUILTIN)) {
        const BuiltinDef *b = &WEATHERGIRL[((Builtin *)fv.as.o)->id];
        if (argc < b->min_args || argc > b->max_args) {
            char want[48];
            if (b->min_args == b->max_args) snprintf(want, sizeof want, "%d", b->min_args);
            else snprintf(want, sizeof want, "%d–%d", b->min_args, b->max_args);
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
    if (is_obj(fv, O_FUNC)) {
        Func *fn = (Func *)fv.as.o;
        Proto *p = fn->p;
        if (argc != p->nparams) {
            StrBuf ps;
            sb_init(&ps);
            for (int i = 0; i < p->nparams; i++) {
                if (i) sb_append_cstr(&ps, ", ");
                sb_append_cstr(&ps, sym_name(vm, p->params[i]));
            }
            rt_begin(vm, "func_arity", at);
            rt_param_cstr(vm, "name", sym_name(vm, p->name_sym));
            rt_param_long(vm, "want", p->nparams);
            rt_param_cstr(vm, "params", ps.len ? sb_cstr(&ps) : "—");
            rt_param_long(vm, "got", argc);
            sb_free(&ps);
            rt_throw(vm);
        }
        if (vm->nframes - 1 >= MAX_DEPTH) { rt_begin(vm, "too_deep", at); rt_throw(vm); }
        Scope *local = scope_new(vm, fn->closure, p->name_sym);
        for (int i = 0; i < argc; i++) scope_set(vm, local, p->params[i], vm->stack[base + 1 + (size_t)i]);
        if (vm->nframes == vm->fcap) {
            size_t nc = vm->fcap * 2;
            Frame *fr = realloc(vm->frames, nc * sizeof(Frame));
            if (!fr) vm_oom(vm);
            vm->frames = fr;
            vm->fcap = nc;
        }
        Frame *nf = &vm->frames[vm->nframes++];
        nf->p = p;
        nf->ip = p->code.data;
        nf->scope = local;
        nf->fn = fn;
        nf->base = base;
        nf->label_sym = p->name_sym;
        nf->call_line = at->line;
        vm->sp = base + 1;                           /* keep the function itself on the stack while it runs */
        return;
    }
    rt_begin(vm, "not_callable", at);
    rt_param(vm, "name", fname, fname_n);
    rt_param_cstr(vm, "type", type_name(fv));
    rt_throw(vm);
}

/* ====================================================================== running a program */

int vm_run(VM *vm, const NodeList *body)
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
    volatile int status = 0;
    if (setjmp(jb) == 0) {
        vm->builtins = scope_new(vm, NULL, vm->sym_builtins);
        weathergirl_install(vm, vm->builtins, NULL);
        vm->main = scope_new(vm, vm->builtins, vm->sym_main);
        weathergirl_seed(vm);
        Proto *main_p = compile_program(vm, body);
        vm->fcap = 64;
        vm->frames = malloc(vm->fcap * sizeof(Frame));
        if (!vm->frames) vm_oom(vm);
        vm->nframes = 1;
        vm->frames[0] = (Frame){main_p, main_p->code.data, vm->main, NULL, 0, vm->sym_main, 0};
        run(vm);
        out_flush(vm);
    } else {
        report(vm);
        status = 1;
    }
    fflush(stdout);
    vm->jmp = NULL;
    return status;
}
