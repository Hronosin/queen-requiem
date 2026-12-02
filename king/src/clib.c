/* KING v1 — C libraries (spec §15, decision D-055).
 *
 *   as library use "libm.so.6" named m:
 *       double cos(double x);
 *       double frexp(double x, int *exp);
 *
 * No libffi and no assembler. On x86-64 and AArch64 (System V: Linux, the BSDs, macOS for non-variadic
 * functions) whole numbers and pointers travel in their own registers and fractions in theirs, each counted
 * on its own. So calling every C function as f(i0, …, i5, d0, …, d7) puts each argument exactly where the
 * function looks for it, whatever the order of its parameters — and what it doesn't take, it never reads.
 * The limits follow: at most 6 whole/pointer and 8 fraction arguments, no structs by value, no `...`,
 * no callbacks. The prototypes come from the program (the C header's line): the library can't tell.
 *
 * C can't be checked from here. If it crashes, the program says so honestly — which function, from which
 * library, at which line — and stops: memory C has touched can't be trusted to go on with. */
#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700
#include <dlfcn.h>
#include <limits.h>
#include <math.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "vm.h"

#if (defined(__x86_64__) || defined(__aarch64__)) && !defined(_WIN32)
#define C_CALLS 1
#endif

/* ---------------------------------------------------------------- bringing a library in */

/* "libm.so.6" -> "m", "./build/libgame.so" -> "game", "raylib.dll" -> "raylib" */
static Str default_name(Str w)
{
    size_t b = w.n;
    while (b && w.s[b - 1] != '/') b--;
    Str st = {w.s + b, w.n - b};
    if (st.n > 3 && !memcmp(st.s, "lib", 3)) { st.s += 3; st.n -= 3; }
    for (size_t i = 1; i < st.n; i++)
        if (st.s[i] == '.') { st.n = i; break; }
    return st;
}

/* libraries that live next to the system: they are found by name, never by a path (D-037's reminder) */
static bool system_library(const char *base)
{
    static const char *const SYSTEM[] = {"libc.so", "libm.so", "libdl.so", "libpthread.so", "librt.so", "ld-linux",
                                         "libSystem", "kernel32.dll", "user32.dll", "gdi32.dll", "ntdll.dll",
                                         "msvcrt.dll", "ucrtbase.dll"};
    for (size_t i = 0; i < sizeof SYSTEM / sizeof SYSTEM[0]; i++)
        if (!strncmp(base, SYSTEM[i], strlen(SYSTEM[i]))) return true;
    return false;
}

static char *cstr_of(VM *vm, Str s)
{
    char *r = malloc(s.n + 1);
    if (!r) vm_oom(vm);
    memcpy(r, s.s, s.n);
    r[s.n] = '\0';
    return r;
}

void clib_use(VM *vm, const Node *at)
{
#ifndef C_CALLS
    rt_begin(vm, "library_platform", at);
    rt_param(vm, "name", at->s1.s, at->s1.n);
    rt_throw(vm);
#else
    int bind;
    if (at->has_s2) bind = sym_intern(vm, at->s2.s, at->s2.n);
    else {
        Str st = default_name(at->s1);
        if (!is_name_text(st.s, st.n)) {
            rt_begin(vm, "use_bad_name", at);
            rt_param(vm, "path", at->s1.s, at->s1.n);
            rt_param(vm, "stem", st.s, st.n);
            rt_hints(vm);
            rt_hint(vm, "library_bad_name");
            rt_throw(vm);
        }
        bind = sym_intern(vm, st.s, st.n);
    }
    if (memchr(at->s1.s, '\0', at->s1.n)) {
        rt_begin(vm, "library_not_there", at);
        rt_param(vm, "name", at->s1.s, at->s1.n);
        rt_throw(vm);
    }
    char *written = cstr_of(vm, at->s1);
    char *target;
    bool by_path = strchr(written, '/') != NULL;
    if (by_path) {                                   /* your own library: a path from this file's folder */
        target = files_join(vm_file_dir(vm, at->file), written);
        if (!target) { free(written); vm_oom(vm); }
        const char *base = strrchr(written, '/') + 1;
        if (system_library(base)) {
            Param np = {"name", base, strlen(base)};
            vm_note(vm, "system_library_path", at->line, &np, 1);
        }
        if (access(target, F_OK) != 0) {             /* don't show the full path: it is this machine's */
            free(target);
            rt_begin(vm, "library_not_there", at);
            rt_param_cstr(vm, "name", written);
            free(written);
            rt_throw(vm);
        }
    } else {                                         /* a library of the system: found by name */
        target = written;
        written = NULL;
    }
    dlerror();
    void *h = dlopen(target, RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        const char *why = dlerror();
        rt_begin(vm, "library_missing", at);
        rt_param(vm, "name", at->s1.s, at->s1.n);
        rt_param_cstr(vm, "why", why ? why : "");
        free(target);
        free(written);
        rt_hints(vm);
        rt_hint(vm, by_path ? "library_broken" : "library_missing_name");
        rt_throw(vm);
    }
    free(target);
    free(written);

    int lib_sym = sym_intern(vm, at->s1.s, at->s1.n);
    Scope *root = vm->frames[vm->nframes - 1].scope;
    while (root->parent) root = root->parent;
    Scope *scope = scope_new(vm, root, lib_sym);     /* not parentless: that is Weathergirl's mark */
    for (size_t i = 0; i < at->l1.len; i++) {
        const Node *d = at->l1.data[i];
        char *name = cstr_of(vm, d->s1);
        dlerror();
        void *sym = dlsym(h, name);
        free(name);
        if (!sym) {
            rt_begin(vm, "c_no_function", d);
            rt_param(vm, "name", d->s1.s, d->s1.n);
            rt_param(vm, "lib", at->s1.s, at->s1.n);
            rt_throw(vm);
        }
        CFunc *f = (CFunc *)vm_new_obj(vm, O_CFUNC, sizeof(CFunc));
        f->fn = sym;
        f->decl = d;
        f->lib_sym = lib_sym;
        scope_set(vm, scope, sym_intern(vm, d->s1.s, d->s1.n), v_obj(f));
    }
    Module *m = (Module *)vm_new_obj(vm, O_MODULE, sizeof(Module));
    m->scope = scope;
    m->file = at->file;
    m->lib = true;
    m->lib_sym = lib_sym;
    scope_set(vm, vm->frames[vm->nframes - 1].scope, bind, v_obj(m));
#endif
}

/* ---------------------------------------------------------------- values both ways */

static bool is_charlike(int base) { return base == CT_CHAR || base == CT_SCHAR || base == CT_UCHAR; }
static bool is_float_type(int base) { return base == CT_FLOAT || base == CT_DOUBLE; }

/* the whole numbers a C type holds */
static void int_range(int base, int64_t *lo, uint64_t *hi)
{
    switch (base) {
    case CT_CHAR: *lo = CHAR_MIN; *hi = CHAR_MAX; return;
    case CT_SCHAR: *lo = SCHAR_MIN; *hi = SCHAR_MAX; return;
    case CT_UCHAR: *lo = 0; *hi = UCHAR_MAX; return;
    case CT_SHORT: *lo = SHRT_MIN; *hi = SHRT_MAX; return;
    case CT_USHORT: *lo = 0; *hi = USHRT_MAX; return;
    case CT_INT: *lo = INT_MIN; *hi = INT_MAX; return;
    case CT_UINT: *lo = 0; *hi = UINT_MAX; return;
    case CT_LONG: *lo = LONG_MIN; *hi = (uint64_t)LONG_MAX; return;
    case CT_ULONG: *lo = 0; *hi = ULONG_MAX; return;
    case CT_LLONG: *lo = LLONG_MIN; *hi = (uint64_t)LLONG_MAX; return;
    default: *lo = 0; *hi = ULLONG_MAX; return;     /* CT_ULLONG */
    }
}

/* a whole number in 64 bits, if it has one: int64, or a BigInt from 2^63 up to 2^64-1 */
static bool int_bits(Value v, bool *neg, uint64_t *mag)
{
    if (v.tag == V_INT) {
        *neg = v.as.i < 0;
        *mag = *neg ? (uint64_t)0 - (uint64_t)v.as.i : (uint64_t)v.as.i;
        return true;
    }
    const BigInt *b = &((BigObj *)v.as.o)->b;
    if (b->len > 2) return false;
    *neg = b->sign < 0;
    *mag = (uint64_t)b->d[0] | (b->len > 1 ? (uint64_t)b->d[1] << 32 : 0);
    return true;
}

static Value from_u64(VM *vm, uint64_t u)
{
    if (u <= (uint64_t)INT64_MAX) return v_int((int64_t)u);
    char dec[32];
    snprintf(dec, sizeof dec, "%llu", (unsigned long long)u);
    BigInt b;
    bi_init(&b);
    bool bad;
    if (!bi_from_dec(&b, dec, strlen(dec), &bad)) vm_oom(vm);
    return big_value(vm, &b);
}

/* the error about one argument: "value 2 of frexp (int *exp) must be …" */
static _Noreturn void bad_arg(VM *vm, const char *key, const CFunc *f, int i, Value got, const Node *at)
{
    const Node *pn = f->decl->l1.data[i];
    rt_begin(vm, key, at);
    rt_param(vm, "fn", f->decl->s1.s, f->decl->s1.n);
    rt_param_long(vm, "pos", i + 1);
    StrBuf b;
    sb_init(&b);
    sb_append(&b, pn->s2.s, pn->s2.n);
    if (pn->s1.n) {
        if (pn->s2.s[pn->s2.n - 1] != '*') sb_append_char(&b, ' ');
        sb_append(&b, pn->s1.s, pn->s1.n);
    }
    rt_param(vm, "param", b.data, b.len);
    sb_free(&b);
    if (is_num(got)) rt_param_val(vm, "got", got, false);      /* "not 2.5" says more than "not number" */
    else rt_param_cstr(vm, "got", type_name(got));
    if (!strcmp(key, "c_arg_range")) {
        int64_t lo;
        uint64_t hi;
        int_range(CT_BASE(pn->cval), &lo, &hi);
        char t[32];
        snprintf(t, sizeof t, "%lld", (long long)lo);
        rt_param_cstr(vm, "min", t);
        snprintf(t, sizeof t, "%llu", (unsigned long long)hi);
        rt_param_cstr(vm, "max", t);
        rt_param_val(vm, "v", got, false);
    }
    rt_throw(vm);
}

/* a number for a C number: whole types get their bits, fraction types a double (a float's bits for float) */
static uint64_t c_number(VM *vm, const CFunc *f, int i, int base, Value v, const Node *at, bool *ok)
{
    *ok = true;
    if (base == CT_BOOL) {
        if (v.tag != V_BOOL) bad_arg(vm, "c_arg_bool", f, i, v, at);
        return v.as.b ? 1 : 0;
    }
    if (is_float_type(base)) {
        double d;
        if (!is_num(v)) bad_arg(vm, "c_arg_number", f, i, v, at);
        if (!num_to_double(v, &d)) bad_arg(vm, "c_arg_float_range", f, i, v, at);
        uint64_t bits = 0;
        if (base == CT_FLOAT) {
            if (fabs(d) > 3.4028234663852886e38) bad_arg(vm, "c_arg_float_range", f, i, v, at);
            float fl = (float)d;
            uint32_t fb;
            memcpy(&fb, &fl, sizeof fb);
            bits = fb;
        } else memcpy(&bits, &d, sizeof bits);
        return bits;
    }
    if (!is_int(v)) bad_arg(vm, "c_arg_whole", f, i, v, at);
    bool neg;
    uint64_t mag;
    int64_t lo;
    uint64_t hi;
    int_range(base, &lo, &hi);
    if (!int_bits(v, &neg, &mag)) bad_arg(vm, "c_arg_range", f, i, v, at);
    if (neg ? mag > (uint64_t)0 - (uint64_t)lo || lo == 0 : mag > hi) bad_arg(vm, "c_arg_range", f, i, v, at);
    return neg ? (uint64_t)0 - mag : mag;
}

/* C's bits back into a number: the low bits of a register, read as the declared type */
static Value c_value(VM *vm, int base, uint64_t r, double dret, float fret, const CFunc *f, const Node *at)
{
    switch (base) {
    case CT_VOID: return v_nothing();
    case CT_BOOL: return v_bool((r & 0xFF) != 0);
    case CT_CHAR: return v_int((char)r);
    case CT_SCHAR: return v_int((signed char)r);
    case CT_UCHAR: return v_int((unsigned char)r);
    case CT_SHORT: return v_int((short)r);
    case CT_USHORT: return v_int((unsigned short)r);
    case CT_INT: return v_int((int)r);
    case CT_UINT: return v_int((unsigned int)r);
    case CT_LONG: case CT_LLONG: return v_int((int64_t)r);
    case CT_ULONG: case CT_ULLONG: return from_u64(vm, r);
    default: {
        double d = base == CT_FLOAT ? (double)fret : dret;
        if (!isfinite(d)) {
            rt_begin(vm, "c_not_finite", at);
            rt_param(vm, "fn", f->decl->s1.s, f->decl->s1.n);
            rt_param_cstr(vm, "v", isnan(d) ? "NaN" : d > 0 ? "∞" : "-∞");
            rt_throw(vm);
        }
        return v_float(d);
    }
    }
}

/* text from C: NULL is nothing; bytes that aren't UTF-8 become � */
static Value c_text(VM *vm, const char *s)
{
    if (!s) return v_nothing();
    size_t n = strlen(s);
    if (utf8_valid(s, n)) return text_new(vm, s, n);
    StrBuf b;
    sb_init(&b);
    for (size_t i = 0; i < n;) {
        uint32_t cp;
        int k = utf8_decode(s + i, n - i, &cp);
        if (k <= 0) { sb_append_cstr(&b, "\xEF\xBF\xBD"); i++; }
        else { sb_append(&b, s + i, (size_t)k); i += (size_t)k; }
    }
    Value r = text_new(vm, b.data ? b.data : "", b.len);
    sb_free(&b);
    return r;
}

static Value c_pointer(VM *vm, void *addr)
{
    if (!addr) return v_nothing();
    Pointer *p = ptr_new(vm, P_C);
    p->addr = addr;
    return v_obj(p);
}

/* ---------------------------------------------------------------- the call itself */

#ifdef C_CALLS
typedef int64_t (*FnI)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t,
                       double, double, double, double, double, double, double, double);
typedef double (*FnD)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t,
                      double, double, double, double, double, double, double, double);
typedef float (*FnF)(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t,
                     double, double, double, double, double, double, double, double);

static sigjmp_buf g_crash;
static volatile sig_atomic_t g_crash_sig;
static void on_crash(int sig) { g_crash_sig = sig; siglongjmp(g_crash, 1); }

static const int CRASH_SIGNALS[] = {SIGSEGV, SIGBUS, SIGFPE, SIGILL};
#define N_CRASH (sizeof CRASH_SIGNALS / sizeof CRASH_SIGNALS[0])

/* the one call that leaves C's rules to C: clang's -fsanitize=function would see the types we promise */
#if defined(__clang__) && __clang_major__ >= 17
__attribute__((no_sanitize("function")))
#endif
static bool guarded_call(void *fn, int ret_base, const int64_t iv[C_MAX_INTS], const double fv[C_MAX_FLOATS],
                         uint64_t *r, double *dret, float *fret)
{
    static char altstack[1 << 16];                   /* a C stack overflow still gets reported */
    static bool alt_ready;
    if (!alt_ready) {
        stack_t ss;
        memset(&ss, 0, sizeof ss);
        ss.ss_sp = altstack;
        ss.ss_size = sizeof altstack;
        alt_ready = sigaltstack(&ss, NULL) == 0;
    }
    struct sigaction sa, old[N_CRASH];
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_crash;
    sa.sa_flags = SA_ONSTACK | SA_NODEFER;
    sigemptyset(&sa.sa_mask);
    for (size_t k = 0; k < N_CRASH; k++) sigaction(CRASH_SIGNALS[k], &sa, &old[k]);
    if (sigsetjmp(g_crash, 1)) {
        for (size_t k = 0; k < N_CRASH; k++) sigaction(CRASH_SIGNALS[k], &old[k], NULL);
        return false;
    }
    if (ret_base == CT_DOUBLE) {
        FnD f;
        memcpy(&f, &fn, sizeof f);
        *dret = f(iv[0], iv[1], iv[2], iv[3], iv[4], iv[5], fv[0], fv[1], fv[2], fv[3], fv[4], fv[5], fv[6], fv[7]);
    } else if (ret_base == CT_FLOAT) {
        FnF f;
        memcpy(&f, &fn, sizeof f);
        *fret = f(iv[0], iv[1], iv[2], iv[3], iv[4], iv[5], fv[0], fv[1], fv[2], fv[3], fv[4], fv[5], fv[6], fv[7]);
    } else {
        FnI f;
        memcpy(&f, &fn, sizeof f);
        *r = (uint64_t)f(iv[0], iv[1], iv[2], iv[3], iv[4], iv[5], fv[0], fv[1], fv[2], fv[3], fv[4], fv[5], fv[6],
                         fv[7]);
    }
    for (size_t k = 0; k < N_CRASH; k++) sigaction(CRASH_SIGNALS[k], &old[k], NULL);
    return true;
}
#endif

static const char *signal_key(int sig)
{
    switch (sig) {
    case SIGSEGV: return "sig_segv";
    case SIGBUS: return "sig_bus";
    case SIGFPE: return "sig_fpe";
    default: return "sig_ill";
    }
}

Value clib_call(VM *vm, CFunc *f, const Value *args, int argc, const Node *at)
{
    const Node *d = f->decl;
    int n = (int)d->l1.len;
    if (argc != n) {
        StrBuf ps;
        sb_init(&ps);
        for (int i = 0; i < n; i++) {
            const Node *pn = d->l1.data[i];
            if (i) sb_append_cstr(&ps, ", ");
            sb_append(&ps, pn->s2.s, pn->s2.n);
            if (pn->s1.n) {
                if (pn->s2.s[pn->s2.n - 1] != '*') sb_append_char(&ps, ' ');
                sb_append(&ps, pn->s1.s, pn->s1.n);
            }
        }
        rt_begin(vm, "func_arity", at);
        rt_param(vm, "name", d->s1.s, d->s1.n);
        rt_param_long(vm, "want", n);
        rt_param(vm, "params", ps.data ? ps.data : "", ps.len);
        rt_param_long(vm, "got", argc);
        sb_free(&ps);
        rt_throw(vm);
    }
#ifndef C_CALLS
    (void)args;
    rt_begin(vm, "library_platform", at);
    rt_param_cstr(vm, "name", sym_name(vm, f->lib_sym));
    rt_throw(vm);
#else
    int64_t iv[C_MAX_INTS] = {0};
    double fv[C_MAX_FLOATS] = {0};
    int ni = 0, nf = 0;
    char *texts[C_MAX_INTS] = {0};                   /* copies of texts, NUL at the end */
    uint64_t slots[C_MAX_INTS] = {0};                /* what C writes through `int *` and friends */
    Pointer *backs[C_MAX_INTS] = {0};                /* ...and where it goes back to */
    int back_base[C_MAX_INTS] = {0}, back_slot[C_MAX_INTS] = {0};
    int nbacks = 0;
    /* first check every argument (an error must leave nothing allocated behind), then make the copies */
    for (int pass = 0; pass < 2; pass++) {
        ni = nf = nbacks = 0;
        for (int i = 0; i < n; i++) {
            int t = d->l1.data[i]->cval, base = CT_BASE(t);
            Value v = args[i];
            bool ok;
            if (CT_STARS(t) == 0) {
                uint64_t bits = c_number(vm, f, i, base, v, at, &ok);
                if (is_float_type(base)) memcpy(&fv[nf++], &bits, sizeof(double));
                else iv[ni++] = (int64_t)bits;
                continue;
            }
            int slot = ni++;
            if (v.tag == V_NOTHING) { iv[slot] = 0; continue; }
            if (is_obj(v, O_POINTER) && ((Pointer *)v.as.o)->kind == P_C) {
                iv[slot] = (int64_t)(intptr_t)((Pointer *)v.as.o)->addr;
                continue;
            }
            if (CT_STARS(t) == 1 && is_charlike(base) && is_text(v)) {
                Text *tx = AS_TEXT(v);
                if (memchr(tx->s, '\0', tx->len)) bad_arg(vm, "c_text_nul", f, i, v, at);
                if (pass == 1) {
                    texts[slot] = malloc(tx->len + 1);
                    if (!texts[slot]) goto oom;
                    memcpy(texts[slot], tx->s, tx->len);
                    texts[slot][tx->len] = '\0';
                    iv[slot] = (int64_t)(intptr_t)texts[slot];
                }
                continue;
            }
            if (CT_STARS(t) == 1 && base != CT_VOID && base != CT_OTHER && !is_charlike(base) && is_obj(v, O_POINTER)) {
                Pointer *p = (Pointer *)v.as.o;          /* int *exp <- pointer to e: C writes, e changes */
                Value now = ptr_read(vm, p, at);
                uint64_t bits = 0;
                if (is_num(now) || now.tag == V_BOOL) bits = c_number(vm, f, i, base, now, at, &ok);
                slots[slot] = bits;                       /* little-endian: the low bytes come first */
                iv[slot] = (int64_t)(intptr_t)&slots[slot];
                backs[nbacks] = p;
                back_slot[nbacks] = slot;
                back_base[nbacks++] = base;
                continue;
            }
            const char *key = is_charlike(base) && CT_STARS(t) == 1 ? "c_arg_text"
                            : base != CT_VOID && base != CT_OTHER && CT_STARS(t) == 1 ? "c_arg_out"
                            : "c_arg_pointer";
            bad_arg(vm, key, f, i, v, at);
        }
    }
    uint64_t r = 0;
    double dret = 0;
    float fret = 0;
    int ret = d->cval, rbase = CT_STARS(ret) ? -1 : CT_BASE(ret);
    out_flush(vm);                                   /* what QUEEN said comes before what C says */
    fflush(stdout);
    g_crash_sig = 0;
    bool fine = guarded_call(f->fn, rbase, iv, fv, &r, &dret, &fret);
    fflush(stdout);
    for (int k = 0; k < C_MAX_INTS; k++) free(texts[k]);
    if (!fine) {
        rt_begin(vm, "c_crashed", at);
        rt_param(vm, "fn", d->s1.s, d->s1.n);
        rt_param_cstr(vm, "lib", sym_name(vm, f->lib_sym));
        rt_param_cstr(vm, "signal", catalog_get("ui", signal_key(g_crash_sig), g_lang));
        vm->err_fatal = true;                        /* nothing C touched can be trusted to go on with */
        rt_throw(vm);
    }
    /* what C wrote through the pointers goes back to the variables */
    for (int k = 0; k < nbacks; k++) {
        int base = back_base[k];
        uint64_t bits = slots[back_slot[k]];
        double dv = 0;
        float fl = 0;
        if (base == CT_DOUBLE) memcpy(&dv, &bits, sizeof dv);
        if (base == CT_FLOAT) { uint32_t fb = (uint32_t)bits; memcpy(&fl, &fb, sizeof fl); }
        ptr_write(vm, backs[k], c_value(vm, base, bits, dv, fl, f, at), at);
    }
    if (CT_STARS(ret) == 1 && is_charlike(CT_BASE(ret))) return c_text(vm, (const char *)(intptr_t)r);
    if (CT_STARS(ret)) return c_pointer(vm, (void *)(intptr_t)r);
    return c_value(vm, rbase, r, dret, fret, f, at);
oom:
    for (int k = 0; k < C_MAX_INTS; k++) free(texts[k]);
    vm_oom(vm);
#endif
}
