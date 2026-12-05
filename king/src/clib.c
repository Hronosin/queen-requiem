/* KING v1 — C libraries (spec §15, decisions D-055, D-056).
 *
 *   as library use "libm.so.6" named m:          as library use "redo/raylib.redo" named rl
 *       double cos(double x);
 *       double frexp(double x, int *exp);
 *
 * The block holds C prototypes; a .redo file describes a whole library in QUEEN's shape, structs included.
 *
 * No libffi and no assembler. On x86-64 and AArch64 (System V: Linux, the BSDs) whole numbers and pointers
 * travel in their own registers and fractions in theirs, each counted on its own, and what doesn't fit goes
 * to the stack in order, in 8-byte words. So every C function is called through one shape,
 *     f(a0…a7 whole, d0…d7 fractions, s0…s15 whole)
 * and the arguments are laid out the way the ABI wants them: the registers it uses get the values, the
 * stack words get the rest (on x86-64 a6 and a7 are already stack words). What a function doesn't take, it
 * never reads. Structs by value follow each ABI's rules (eightbyte classes on x86-64; HFAs, composites and
 * copies on AArch64), and so do struct results (rax/rdx/xmm0/xmm1 and a hidden pointer; x0/x1, v0…v3, x8).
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

#if defined(__x86_64__) && !defined(_WIN32)
#define C_CALLS 1
#define C_X86 1
#define R_INT 6                     /* rdi rsi rdx rcx r8 r9 */
#elif defined(__aarch64__) && !defined(_WIN32) && !defined(__APPLE__)
#define C_CALLS 1
#define C_ARM 1
#define R_INT 8                     /* x0…x7 */
#else
#define R_INT 8
#endif
#define R_FLT 8                     /* xmm0…7 / v0…7 */
#define N_STACK (8 - R_INT + 16)    /* the stack words the call shape can fill */
#define BIG_RESULT 1024             /* the largest struct a function may give back */

/* ---------------------------------------------------------------- memory lent to C for one call */

static void *lend(VM *vm, size_t size)
{
    void *p = calloc(1, size ? size : 1);
    if (!p || !VEC_PUSH(vm->ctemps, p)) { free(p); vm_oom(vm); }
    return p;
}

static void give_back(VM *vm)                    /* also at the next call: an error may have jumped past */
{
    for (size_t i = 0; i < vm->ctemps.len; i++) free(vm->ctemps.data[i]);
    vm->ctemps.len = 0;
}

void clib_free(VM *vm)
{
    give_back(vm);
    VEC_FREE(vm->ctemps);
    for (size_t i = 0; i < vm->cstructs.len; i++) free(vm->cstructs.data[i].off);
    VEC_FREE(vm->cstructs);
}

/* ---------------------------------------------------------------- C types: size, alignment, layout */

static bool is_charlike(int base) { return base == CT_CHAR || base == CT_SCHAR || base == CT_UCHAR; }
static bool is_float_type(int base) { return base == CT_FLOAT || base == CT_DOUBLE; }
static bool is_struct(int t) { return CT_STARS(t) == 0 && CT_BASE(t) == CT_STRUCT; }

static CStructInfo *info_of(VM *vm, int sbase, int t) { return &vm->cstructs.data[sbase + CT_STRUCT_NO(t)]; }

static size_t size_of(VM *vm, int sbase, int t, size_t *align)
{
    size_t s;
    if (CT_STARS(t)) s = sizeof(void *);
    else switch (CT_BASE(t)) {
        case CT_BOOL: case CT_CHAR: case CT_SCHAR: case CT_UCHAR: s = 1; break;
        case CT_SHORT: case CT_USHORT: s = sizeof(short); break;
        case CT_INT: case CT_UINT: s = sizeof(int); break;
        case CT_LONG: case CT_ULONG: s = sizeof(long); break;
        case CT_LLONG: case CT_ULLONG: s = sizeof(long long); break;
        case CT_FLOAT: s = sizeof(float); break;
        case CT_DOUBLE: s = sizeof(double); break;
        case CT_STRUCT: {
            CStructInfo *si = info_of(vm, sbase, t);
            if (align) *align = si->align;
            return si->size;
        }
        default: s = 1; break;                       /* void: never by value */
    }
    if (align) *align = s;
    return s;
}

/* C's layout: each field at the next multiple of its alignment, the whole padded to the largest */
static void lay_out(VM *vm, CStructInfo *si)
{
    const Node *d = si->decl;
    size_t cur = 0, maxa = 1;
    si->off = malloc((d->l1.len ? d->l1.len : 1) * sizeof(size_t));
    if (!si->off) vm_oom(vm);
    for (size_t i = 0; i < d->l1.len; i++) {
        size_t a = 1, s = size_of(vm, si->base, d->l1.data[i]->cval, &a);
        cur = (cur + a - 1) / a * a;
        si->off[i] = cur;
        cur += s;
        if (a > maxa) maxa = a;
    }
    si->align = maxa;
    si->size = (cur + maxa - 1) / maxa * maxa;
}

/* the scalars of a struct, flattened: where each one is, how big, whether it's a fraction */
typedef struct { size_t off, size; bool flt; } Leaf;

static int leaves(VM *vm, int sbase, int t, size_t at_off, Leaf *out, int n, int cap)
{
    if (is_struct(t)) {
        CStructInfo *si = info_of(vm, sbase, t);
        for (size_t i = 0; i < si->decl->l1.len && n >= 0; i++)
            n = leaves(vm, sbase, si->decl->l1.data[i]->cval, at_off + si->off[i], out, n, cap);
        return n;
    }
    if (n < 0 || n >= cap) return -1;
    out[n].off = at_off;
    out[n].size = size_of(vm, sbase, t, NULL);
    out[n].flt = CT_STARS(t) == 0 && is_float_type(CT_BASE(t));
    return n + 1;
}

/* ---------------------------------------------------------------- one call: who, which value, errors */

typedef struct {
    VM *vm;
    const Node *at;             /* the line that calls */
    Str fn;                     /* whose values these are: the C function, or the struct being made */
    int pos;                    /* which value, from 1 */
    char where[200];            /* "Vector2 center", then ", field x" … */
    size_t wlen;
    int sbase;
} Call;

static void where_set(Call *c, int pos, const Node *pn)
{
    c->pos = pos;
    c->wlen = 0;
    int k = snprintf(c->where, sizeof c->where, "%.*s%s%.*s", (int)pn->s2.n, pn->s2.s,
                     pn->s1.n && pn->s2.n && pn->s2.s[pn->s2.n - 1] != '*' ? " " : "", (int)pn->s1.n, pn->s1.s);
    c->wlen = k < 0 ? 0 : (size_t)k < sizeof c->where ? (size_t)k : sizeof c->where - 1;
}

static size_t where_field(Call *c, Str name)
{
    size_t old = c->wlen;
    int k = snprintf(c->where + c->wlen, sizeof c->where - c->wlen, ", %s %.*s",
                     catalog_get("ui", "c_field", g_lang), (int)name.n, name.s);
    if (k > 0) c->wlen += (size_t)k < sizeof c->where - c->wlen ? (size_t)k : sizeof c->where - c->wlen - 1;
    return old;
}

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

static _Noreturn void bad_value(Call *c, const char *key, Value got, int base)
{
    VM *vm = c->vm;
    rt_begin(vm, key, c->at);
    rt_param(vm, "fn", c->fn.s, c->fn.n);
    rt_param_long(vm, "pos", c->pos);
    rt_param(vm, "param", c->where, c->wlen);
    if (is_num(got)) rt_param_val(vm, "got", got, false);      /* "not 2.5" says more than "not number" */
    else rt_param_cstr(vm, "got", type_name(got));
    if (!strcmp(key, "c_arg_range")) {
        int64_t lo;
        uint64_t hi;
        int_range(base, &lo, &hi);
        char t[32];
        snprintf(t, sizeof t, "%lld", (long long)lo);
        rt_param_cstr(vm, "min", t);
        snprintf(t, sizeof t, "%llu", (unsigned long long)hi);
        rt_param_cstr(vm, "max", t);
        rt_param_val(vm, "v", got, false);
    }
    rt_throw(vm);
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

/* a value for a C scalar, as the bits C keeps it in (a float's own 32 bits for float) */
static uint64_t scalar_bits(Call *c, int base, Value v)
{
    if (base == CT_BOOL) {
        if (v.tag != V_BOOL) bad_value(c, "c_arg_bool", v, base);
        return v.as.b ? 1 : 0;
    }
    if (is_float_type(base)) {
        double d;
        if (!is_num(v)) bad_value(c, "c_arg_number", v, base);
        if (!num_to_double(v, &d)) bad_value(c, "c_arg_float_range", v, base);
        uint64_t bits = 0;
        if (base == CT_FLOAT) {
            if (fabs(d) > 3.4028234663852886e38) bad_value(c, "c_arg_float_range", v, base);
            float fl = (float)d;
            uint32_t fb;
            memcpy(&fb, &fl, sizeof fb);
            bits = fb;
        } else memcpy(&bits, &d, sizeof bits);
        return bits;
    }
    if (!is_int(v)) bad_value(c, "c_arg_whole", v, base);
    bool neg;
    uint64_t mag;
    int64_t lo;
    uint64_t hi;
    int_range(base, &lo, &hi);
    if (!int_bits(v, &neg, &mag)) bad_value(c, "c_arg_range", v, base);
    if (neg ? lo == 0 || mag > (uint64_t)0 - (uint64_t)lo : mag > hi) bad_value(c, "c_arg_range", v, base);
    return neg ? (uint64_t)0 - mag : mag;
}

static Value finite(Call *c, double d)
{
    if (!isfinite(d)) {
        rt_begin(c->vm, "c_not_finite", c->at);
        rt_param(c->vm, "fn", c->fn.s, c->fn.n);
        rt_param_cstr(c->vm, "v", isnan(d) ? "NaN" : d > 0 ? "∞" : "-∞");
        rt_throw(c->vm);
    }
    return v_float(d);
}

/* C's bits back into a number: the low bits, read as the declared type */
static Value scalar_value(Call *c, int base, uint64_t r)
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
    case CT_ULONG: case CT_ULLONG: return from_u64(c->vm, r);
    case CT_FLOAT: {
        uint32_t fb = (uint32_t)r;
        float f;
        memcpy(&f, &fb, sizeof f);
        return finite(c, (double)f);
    }
    default: {
        double d;
        memcpy(&d, &r, sizeof d);
        return finite(c, d);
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

static Value field_name(VM *vm, const Node *f) { return text_new(vm, f->s1.s, f->s1.n); }

/* a QUEEN value into C's bytes, the way type t keeps it */
static void put(Call *c, int t, Value v, uint8_t *dst)
{
    VM *vm = c->vm;
    if (is_struct(t)) {                                  /* a struct travels as a dictionary */
        CStructInfo *si = info_of(vm, c->sbase, t);
        const Node *d = si->decl;
        if (!is_dict(v)) bad_value(c, "c_struct_not_dict", v, 0);
        Dict *dict = AS_DICT(v);
        for (size_t e = 0; e < dict->n; e++) {           /* every key must be a field */
            if (!dict->e[e].live) continue;
            Value k = dict->e[e].key;
            bool known = false;
            for (size_t i = 0; is_text(k) && i < d->l1.len && !known; i++)
                known = AS_TEXT(k)->len == d->l1.data[i]->s1.n && !memcmp(AS_TEXT(k)->s, d->l1.data[i]->s1.s, AS_TEXT(k)->len);
            if (!known) {
                rt_begin(vm, "c_struct_extra", c->at);
                rt_param(vm, "fn", c->fn.s, c->fn.n);
                rt_param_long(vm, "pos", c->pos);
                rt_param(vm, "param", c->where, c->wlen);
                rt_param_val(vm, "key", k, false);
                rt_param(vm, "struct", d->s1.s, d->s1.n);
                rt_throw(vm);
            }
        }
        for (size_t i = 0; i < d->l1.len; i++) {
            const Node *f = d->l1.data[i];
            DictEntry *de = dict_find(vm, dict, field_name(vm, f));
            if (!de) {
                rt_begin(vm, "c_struct_missing", c->at);
                rt_param(vm, "fn", c->fn.s, c->fn.n);
                rt_param_long(vm, "pos", c->pos);
                rt_param(vm, "param", c->where, c->wlen);
                rt_param(vm, "field", f->s1.s, f->s1.n);
                rt_param(vm, "struct", d->s1.s, d->s1.n);
                rt_throw(vm);
            }
            size_t old = where_field(c, f->s1);
            put(c, f->cval, de->val, dst + si->off[i]);
            c->wlen = old;
            c->where[old] = '\0';
        }
        return;
    }
    if (CT_STARS(t) == 0) {
        uint64_t bits = scalar_bits(c, CT_BASE(t), v);
        memcpy(dst, &bits, size_of(vm, c->sbase, t, NULL));   /* little-endian: the low bytes come first */
        return;
    }
    uintptr_t addr = 0;
    if (v.tag == V_NOTHING) addr = 0;
    else if (is_obj(v, O_POINTER) && ((Pointer *)v.as.o)->kind == P_C) addr = (uintptr_t)((Pointer *)v.as.o)->addr;
    else if (CT_STARS(t) == 1 && is_charlike(CT_BASE(t)) && is_text(v)) {
        Text *tx = AS_TEXT(v);
        if (memchr(tx->s, '\0', tx->len)) bad_value(c, "c_text_nul", v, 0);
        char *copy = lend(vm, tx->len + 1);
        memcpy(copy, tx->s, tx->len);
        addr = (uintptr_t)copy;
    } else
        bad_value(c, CT_STARS(t) == 1 && is_charlike(CT_BASE(t)) ? "c_arg_text" : "c_arg_pointer", v, 0);
    memcpy(dst, &addr, sizeof addr);
}

/* C's bytes back into a QUEEN value */
static Value get(Call *c, int t, const uint8_t *src)
{
    VM *vm = c->vm;
    if (is_struct(t)) {
        CStructInfo *si = info_of(vm, c->sbase, t);
        Value dv = dict_new(vm);
        for (size_t i = 0; i < si->decl->l1.len; i++) {
            const Node *f = si->decl->l1.data[i];
            dict_set(vm, AS_DICT(dv), field_name(vm, f), get(c, f->cval, src + si->off[i]));
        }
        return dv;
    }
    if (CT_STARS(t)) {
        void *addr;
        memcpy(&addr, src, sizeof addr);
        if (CT_STARS(t) == 1 && is_charlike(CT_BASE(t))) return c_text(vm, addr);
        return c_pointer(vm, addr);
    }
    uint64_t bits = 0;
    memcpy(&bits, src, size_of(vm, c->sbase, t, NULL));
    return scalar_value(c, CT_BASE(t), bits);
}

/* ---------------------------------------------------------------- where each argument goes (the ABI) */

typedef struct {
    uint64_t i[R_INT];
    int ni;
    uint64_t f[R_FLT];
    int nf;
    uint64_t s[N_STACK];
    int ns;                     /* may go past N_STACK: then the call doesn't fit */
} Regs;

static void stack_word(Regs *r, uint64_t w) { if (r->ns < N_STACK) r->s[r->ns] = w; r->ns++; }
static void add_int(Regs *r, uint64_t w) { if (r->ni < R_INT) r->i[r->ni++] = w; else stack_word(r, w); }
static void add_flt(Regs *r, uint64_t w) { if (r->nf < R_FLT) r->f[r->nf++] = w; else stack_word(r, w); }

static void add_memory(Regs *r, const uint8_t *b, size_t size)
{
    for (size_t k = 0; k < size; k += 8) {
        uint64_t w = 0;
        memcpy(&w, b + k, size - k < 8 ? size - k : 8);
        stack_word(r, w);
    }
}

/* AArch64: a homogeneous floating-point aggregate — 1 to 4 fractions of one kind — goes in v-registers */
static int hfa(const Leaf *L, int n, size_t *msize)
{
    if (n < 1 || n > 4) return 0;
    for (int k = 0; k < n; k++)
        if (!L[k].flt || L[k].size != L[0].size) return 0;
    *msize = L[0].size;
    return n;
}

static void add_struct(Call *c, Regs *r, int t, const uint8_t *b)
{
    CStructInfo *si = info_of(c->vm, c->sbase, t);
    size_t size = si->size;
    Leaf L[64];
    int n = leaves(c->vm, c->sbase, t, 0, L, 0, 64);
#if defined(C_ARM)
    size_t msize;
    int members = hfa(L, n, &msize);
    if (members) {
        if (r->nf + members <= R_FLT) {
            for (int m = 0; m < members; m++) {
                uint64_t w = 0;
                memcpy(&w, b + (size_t)m * msize, msize);
                r->f[r->nf++] = w;
            }
        } else {
            r->nf = R_FLT;                               /* no more fractions in registers after this */
            add_memory(r, b, size);
        }
        return;
    }
    if (size > 16) {                                     /* a copy, and its address */
        uint8_t *copy = lend(c->vm, size);
        memcpy(copy, b, size);
        add_int(r, (uint64_t)(uintptr_t)copy);
        return;
    }
    int words = (int)((size + 7) / 8);
    if (r->ni + words <= R_INT) {
        for (int k = 0; k < words; k++) {
            uint64_t w = 0;
            memcpy(&w, b + (size_t)k * 8, size - (size_t)k * 8 < 8 ? size - (size_t)k * 8 : 8);
            r->i[r->ni++] = w;
        }
    } else {
        r->ni = R_INT;
        add_memory(r, b, size);
    }
#else
    if (size > 16 || n < 0) { add_memory(r, b, size); return; }
    bool sse[2] = {true, true};                           /* x86-64: each eightbyte is SSE unless it holds */
    for (int k = 0; k < n; k++)                           /* something whole (or a pointer) */
        if (!L[k].flt) sse[L[k].off / 8] = false;
    int words = (int)((size + 7) / 8), need_i = 0, need_f = 0;
    for (int k = 0; k < words; k++) { if (sse[k]) need_f++; else need_i++; }
    if (r->ni + need_i > R_INT || r->nf + need_f > R_FLT) { add_memory(r, b, size); return; }
    for (int k = 0; k < words; k++) {
        uint64_t w = 0;
        memcpy(&w, b + (size_t)k * 8, size - (size_t)k * 8 < 8 ? size - (size_t)k * 8 : 8);
        if (sse[k]) r->f[r->nf++] = w;
        else r->i[r->ni++] = w;
    }
#endif
}

/* how a function's result comes back */
enum { RK_INT, RK_DBL, RK_FLT, RK_II, RK_DD, RK_ID, RK_DI, RK_HFA, RK_BIG, RK_SRET };

static int result_kind(Call *c, int t, int *sret_size)
{
    *sret_size = 0;
    if (!is_struct(t)) {
        if (CT_STARS(t)) return RK_INT;
        return CT_BASE(t) == CT_DOUBLE ? RK_DBL : CT_BASE(t) == CT_FLOAT ? RK_FLT : RK_INT;
    }
    CStructInfo *si = info_of(c->vm, c->sbase, t);
    Leaf L[64];
    int n = leaves(c->vm, c->sbase, t, 0, L, 0, 64);
#if defined(C_ARM)
    size_t msize;
    if (hfa(L, n, &msize)) return RK_HFA;
    if (si->size <= 16) return RK_II;
    *sret_size = (int)si->size;
    return RK_BIG;
#else
    if (si->size > 16 || n < 0) { *sret_size = (int)si->size; return RK_SRET; }
    bool sse[2] = {true, true};
    for (int k = 0; k < n; k++)
        if (!L[k].flt) sse[L[k].off / 8] = false;
    if (si->size <= 8) return sse[0] ? RK_DD : RK_II;
    return sse[0] ? (sse[1] ? RK_DD : RK_DI) : (sse[1] ? RK_ID : RK_II);
#endif
}

/* ---------------------------------------------------------------- the call itself */

#ifdef C_CALLS
#define SHAPE int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, \
              double, double, double, double, double, double, double, double, \
              int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, \
              int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t
#define ARGS A[0], A[1], A[2], A[3], A[4], A[5], A[6], A[7], F[0], F[1], F[2], F[3], F[4], F[5], F[6], F[7], \
             S[0], S[1], S[2], S[3], S[4], S[5], S[6], S[7], S[8], S[9], S[10], S[11], S[12], S[13], S[14], S[15]
typedef struct { int64_t a, b; } RetII;
typedef struct { double a, b; } RetDD;
typedef struct { int64_t a; double b; } RetID;
typedef struct { double a; int64_t b; } RetDI;
typedef struct { double a, b, c, d; } RetHFA;
typedef struct { uint64_t w[BIG_RESULT / 8]; } RetBig;
typedef int64_t (*FnI)(SHAPE);
typedef double (*FnD)(SHAPE);
typedef float (*FnF)(SHAPE);
typedef RetII (*FnII)(SHAPE);
typedef RetDD (*FnDD)(SHAPE);
typedef RetID (*FnID)(SHAPE);
typedef RetDI (*FnDI)(SHAPE);
typedef RetHFA (*FnHFA)(SHAPE);
typedef RetBig (*FnBig)(SHAPE);

static sigjmp_buf g_crash;
static volatile sig_atomic_t g_crash_sig;
static void on_crash(int sig) { g_crash_sig = sig; siglongjmp(g_crash, 1); }

static const int CRASH_SIGNALS[] = {SIGSEGV, SIGBUS, SIGFPE, SIGILL};
#define N_CRASH (sizeof CRASH_SIGNALS / sizeof CRASH_SIGNALS[0])

#define CALL_AS(FT, RT, f, out) do { FT fp_; memcpy(&fp_, &(f), sizeof fp_); RT r_ = fp_(ARGS); \
                                    memcpy((out), &r_, sizeof r_); } while (0)

/* the one call that leaves C's rules to C: clang's -fsanitize=function would see the types we promise */
#if defined(__clang__) && __clang_major__ >= 17
__attribute__((no_sanitize("function")))
#endif
static bool guarded_call(void *fn, int kind, const int64_t A[8], const double F[8], const int64_t S[16],
                         uint8_t *out)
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
    switch (kind) {
    case RK_DBL: CALL_AS(FnD, double, fn, out); break;
    case RK_FLT: CALL_AS(FnF, float, fn, out); break;
    case RK_II: CALL_AS(FnII, RetII, fn, out); break;
    case RK_DD: CALL_AS(FnDD, RetDD, fn, out); break;
    case RK_ID: CALL_AS(FnID, RetID, fn, out); break;
    case RK_DI: CALL_AS(FnDI, RetDI, fn, out); break;
    case RK_HFA: CALL_AS(FnHFA, RetHFA, fn, out); break;
    case RK_BIG: CALL_AS(FnBig, RetBig, fn, out); break;
    default: CALL_AS(FnI, int64_t, fn, out); break;  /* RK_INT, RK_SRET (rax = the buffer) */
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

/* lays the arguments out. With values = NULL it only checks that they fit (when the library is brought in). */
/* what C may write into, to go back to QUEEN after the call: a variable (pointer to x) or a list's items */
typedef struct { uint8_t *buf; Pointer *ptr; List *list; size_t len; } Back;

static size_t where_item(Call *c, size_t k)
{
    size_t old = c->wlen;
    int n = snprintf(c->where + c->wlen, sizeof c->where - c->wlen, ", %s %zu", catalog_get("ui", "c_item", g_lang), k);
    if (n > 0) c->wlen += (size_t)n < sizeof c->where - c->wlen ? (size_t)n : sizeof c->where - c->wlen - 1;
    return old;
}

/* a pointer that says what it points at — not void *, not FILE * — can take a list */
static bool typed_pointee(int pointee)
{
    return CT_STARS(pointee) > 0 || (CT_BASE(pointee) != CT_VOID && CT_BASE(pointee) != CT_OTHER);
}

/* lays the arguments out. With values = NULL it only checks that they fit (when the library is brought in). */
static int lay_args(Call *c, const Node *d, const Value *args, Regs *r, Back *backs, uint8_t **sret)
{
    VM *vm = c->vm;
    memset(r, 0, sizeof *r);
    int sret_size, kind = result_kind(c, d->cval, &sret_size);
    if (kind == RK_SRET) {                               /* x86-64: the result's place is the first value */
        *sret = args ? lend(vm, (size_t)sret_size) : NULL;
        add_int(r, (uint64_t)(uintptr_t)*sret);
    }
    for (size_t i = 0; i < d->l1.len; i++) {
        const Node *pn = d->l1.data[i];
        int t = pn->cval;
        where_set(c, (int)i + 1, pn);
        if (backs) memset(&backs[i], 0, sizeof backs[i]);
        if (is_struct(t)) {
            size_t size = size_of(vm, c->sbase, t, NULL);
            uint8_t *b = lend(vm, size);
            if (args) put(c, t, args[i], b);
            add_struct(c, r, t, b);
        } else if (CT_STARS(t) == 0) {
            uint64_t bits = args ? scalar_bits(c, CT_BASE(t), args[i]) : 0;
            if (is_float_type(CT_BASE(t))) add_flt(r, bits);
            else add_int(r, bits);
        } else {
            Value v = args ? args[i] : v_nothing();
            int pointee = CT_POINTEE(t);                  /* int * -> int, Vector2 * -> Vector2 */
            bool charp = CT_STARS(t) == 1 && is_charlike(CT_BASE(t));
            bool into = CT_STARS(t) == 1 && typed_pointee(pointee) && !charp;
            if (args && into && is_obj(v, O_POINTER) && ((Pointer *)v.as.o)->kind != P_C) {
                Pointer *p = (Pointer *)v.as.o;          /* int *exp <- pointer to e: C writes, e changes */
                size_t size = size_of(vm, c->sbase, pointee, NULL);
                uint8_t *b = lend(vm, size);
                Value now = ptr_read(vm, p, c->at);
                if (now.tag != V_NOTHING) put(c, pointee, now, b);     /* nothing there yet: zeros */
                backs[i].buf = b;
                backs[i].ptr = p;
                add_int(r, (uint64_t)(uintptr_t)b);
                continue;
            }
            if (args && is_list(v)) {                    /* float *xs <- [1, 2, 3]: a C array, one zero after */
                if (!typed_pointee(pointee)) bad_value(c, "c_array_void", v, 0);
                List *list = AS_LIST(v);
                size_t es = size_of(vm, c->sbase, pointee, NULL);
                uint8_t *b = lend(vm, (list->len + 1) * es);
                for (size_t k = 0; k < list->len; k++) {
                    size_t old = where_item(c, k + 1);
                    put(c, pointee, list->items[k], b + k * es);
                    c->wlen = old;
                    c->where[old] = '\0';
                }
                if (!(t & CT_CONST) && !list->h.frozen) {   /* not const: what C writes comes back into the list —
                                                             * unless the list belongs to a QUEEN constant (1.4) */
                    backs[i].buf = b;
                    backs[i].list = list;
                    backs[i].len = list->len;
                }
                add_int(r, (uint64_t)(uintptr_t)b);
                continue;
            }
            if (args && !(v.tag == V_NOTHING || is_obj(v, O_POINTER) || (charp && is_text(v))))
                bad_value(c, charp ? "c_arg_text" : into && !(t & CT_CONST) ? "c_arg_out" : typed_pointee(pointee) ? "c_arg_array"
                                                                                               : "c_arg_pointer", v, 0);
            uint8_t word[8] = {0};
            if (args) put(c, t, v, word);
            uint64_t w;
            memcpy(&w, word, 8);
            add_int(r, w);
        }
    }
    return kind;
}

Value clib_call(VM *vm, CFunc *f, const Value *args, int argc, const Node *at)
{
    const Node *d = f->decl;
    int n = (int)d->l1.len;
    give_back(vm);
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
    Call c = {vm, at, d->s1, 0, "", 0, f->sbase};
    Regs r;
    Back backs[64];
    uint8_t *sret = NULL;
    int kind = lay_args(&c, d, args, &r, backs, &sret);
    int64_t A[8], S[16];
    double F[8];
    for (int k = 0; k < 8; k++) A[k] = (int64_t)(k < R_INT ? r.i[k] : r.s[k - R_INT]);
    for (int k = 0; k < 16; k++) S[k] = (int64_t)r.s[8 - R_INT + k];
    for (int k = 0; k < 8; k++) memcpy(&F[k], &r.f[k], sizeof(double));
    uint8_t *out = lend(vm, BIG_RESULT);
    out_flush(vm);                                   /* what QUEEN said comes before what C says */
    fflush(stdout);
    g_crash_sig = 0;
    bool fine = guarded_call(f->fn, kind, A, F, S, out);
    fflush(stdout);
    if (!fine) {
        give_back(vm);
        rt_begin(vm, "c_crashed", at);
        rt_param(vm, "fn", d->s1.s, d->s1.n);
        rt_param_cstr(vm, "lib", sym_name(vm, f->lib_sym));
        rt_param_cstr(vm, "signal", catalog_get("ui", signal_key(g_crash_sig), g_lang));
        vm->err_fatal = true;                        /* nothing C touched can be trusted to go on with */
        rt_throw(vm);
    }
    /* what C wrote through the pointers goes back to the variables */
    for (int i = 0; i < n; i++) {
        if (!backs[i].buf) continue;
        int pointee = CT_POINTEE(d->l1.data[i]->cval);
        where_set(&c, i + 1, d->l1.data[i]);
        if (backs[i].ptr) ptr_write(vm, backs[i].ptr, get(&c, pointee, backs[i].buf), at);
        else {
            size_t es = size_of(vm, f->sbase, pointee, NULL);
            for (size_t k = 0; k < backs[i].len && k < backs[i].list->len; k++)
                backs[i].list->items[k] = get(&c, pointee, backs[i].buf + k * es);
        }
    }
    int t = d->cval;
    Value result;
    if (!is_struct(t)) {
        uint64_t bits = 0;
        memcpy(&bits, out, kind == RK_FLT ? sizeof(float) : 8);
        if (CT_STARS(t) == 1 && is_charlike(CT_BASE(t))) result = c_text(vm, (const char *)(uintptr_t)bits);
        else if (CT_STARS(t)) result = c_pointer(vm, (void *)(uintptr_t)bits);
        else result = scalar_value(&c, CT_BASE(t), bits);
    } else {
        CStructInfo *si = info_of(vm, f->sbase, t);
        uint8_t *bytes = lend(vm, si->size + 16);
        if (kind == RK_SRET) memcpy(bytes, sret, si->size);
        else if (kind == RK_HFA) {                       /* member m is in v<m>: a float in its low bits */
            Leaf L[64];
            size_t msize;
            int members = hfa(L, leaves(vm, f->sbase, t, 0, L, 0, 64), &msize);
            for (int m = 0; m < members; m++) memcpy(bytes + (size_t)m * msize, out + (size_t)m * 8, msize);
        } else memcpy(bytes, out, si->size);             /* RK_II/DD/ID/DI: the eightbytes in order */
        result = get(&c, t, bytes);
    }
    give_back(vm);
    return result;
#endif
}

/* rl.Vector2(10, 20): the values fill the fields in order, the rest are zero; each is checked on the way */
static Value make_struct(Call *c, int t, const Value *args, int argc)
{
    VM *vm = c->vm;
    CStructInfo *si = info_of(vm, c->sbase, t);
    const Node *d = si->decl;
    if ((size_t)argc > d->l1.len) {
        rt_begin(vm, "c_struct_values", c->at);
        rt_param(vm, "name", d->s1.s, d->s1.n);
        rt_param_long(vm, "want", (long long)d->l1.len);
        rt_param_long(vm, "got", argc);
        rt_throw(vm);
    }
    uint8_t *zero = lend(vm, si->size);
    Value dv = dict_new(vm);
    for (size_t i = 0; i < d->l1.len; i++) {
        const Node *f = d->l1.data[i];
        Value v;
        if ((int)i < argc) {
            where_set(c, (int)i + 1, f);
            uint8_t *scratch = lend(vm, size_of(vm, c->sbase, f->cval, NULL) + 8);
            put(c, f->cval, args[i], scratch);           /* only to check it */
            v = args[i];
        } else v = get(c, f->cval, zero + si->off[i]);
        dict_set(vm, AS_DICT(dv), field_name(vm, f), v);
    }
    return dv;
}

Value clib_make(VM *vm, CMaker *m, const Value *args, int argc, const Node *at)
{
    give_back(vm);
    CStructInfo *si = &vm->cstructs.data[m->sidx];
    Call c = {vm, at, si->decl->s1, 0, "", 0, si->base};
    Value r = make_struct(&c, CT_MAKE_STRUCT((int)(m->sidx - si->base), 0), args, argc);
    give_back(vm);
    return r;
}

/* ---------------------------------------------------------------- bringing a library in */

/* "libm.so.6" -> "m", "./build/libgame.so" -> "game", "raylib.dll" -> "raylib", "redo/raylib.redo" -> "raylib" */
static Str default_name(Str w)
{
    size_t b = w.n;
    while (b && w.s[b - 1] != '/') b--;
    Str st = {w.s + b, w.n - b};
    if (st.n > 3 && !memcmp(st.s, "lib", 3) && !(st.n > 5 && !memcmp(st.s + st.n - 5, ".redo", 5))) {
        st.s += 3;
        st.n -= 3;
    }
    for (size_t i = 1; i < st.n; i++)
        if (st.s[i] == '.') { st.n = i; break; }
    return st;
}

/* which library files are for this system: .so here, .dylib on macOS, .dll on Windows; a name with none
 * of these is for every system */
#if defined(__APPLE__)
#define THIS_SYSTEM "macOS"
static const char *const OUR_EXT = ".dylib";
#elif defined(_WIN32)
#define THIS_SYSTEM "Windows"
static const char *const OUR_EXT = ".dll";
#else
#define THIS_SYSTEM "Linux/BSD"
static const char *const OUR_EXT = ".so";
#endif

static bool has_ext(Str name, const char *ext)
{
    size_t n = strlen(ext);
    for (size_t i = 0; i + n <= name.n; i++)          /* libm.so.6 has .so inside, not at the end */
        if (!memcmp(name.s + i, ext, n) && (i + n == name.n || name.s[i + n] == '.')) return true;
    return false;
}

static bool for_this_system(Str name)
{
    if (has_ext(name, OUR_EXT)) return true;
    return !has_ext(name, ".so") && !has_ext(name, ".dylib") && !has_ext(name, ".dll");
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

/* dlopen one name: a path (has a /) from `dir`, or a library of the system. NULL + *why on failure. */
static void *open_library(VM *vm, Str name, const char *dir, const Node *at, bool *exists, const char **why)
{
    char *written = cstr_of(vm, name);
    char *target = written;
    *exists = true;
    *why = NULL;
    if (strchr(written, '/')) {                          /* your own library: a path from this file's folder */
        target = files_join(dir, written);
        if (!target) { free(written); vm_oom(vm); }
        const char *base = strrchr(written, '/') + 1;
        if (system_library(base)) {
            Param np = {"name", base, strlen(base)};
            vm_note(vm, "system_library_path", at->line, &np, 1);
        }
        if (access(target, F_OK) != 0) {                 /* don't show the full path: it is this machine's */
            *exists = false;
            free(target);
            free(written);
            return NULL;
        }
    }
    dlerror();
    void *h = dlopen(target, RTLD_NOW | RTLD_LOCAL);
    if (!h) *why = dlerror();
    if (target != written) free(target);
    free(written);
    return h;
}

/* the namespace of a library: the scope its names live in */
static Scope *library_scope(VM *vm, int lib_sym)
{
    Scope *root = vm->frames[vm->nframes - 1].scope;
    while (root->parent) root = root->parent;
    return scope_new(vm, root, lib_sym);             /* not parentless: that is Weathergirl's mark */
}

static void add_function(VM *vm, Scope *scope, void *h, const Node *d, Str lib, int lib_sym, int sbase)
{
    char *name = cstr_of(vm, d->s1);
    dlerror();
    void *sym = dlsym(h, name);
    free(name);
    if (!sym && d->l2.len) return;          /* it has versions: missing here, its name explains it (module_var) */
    if (!sym) {
        rt_begin(vm, "c_no_function", d);
        rt_param(vm, "name", d->s1.s, d->s1.n);
        rt_param(vm, "lib", lib.s, lib.n);
        rt_throw(vm);
    }
    Call c = {vm, d, d->s1, 0, "", 0, sbase};
    Regs r;
    uint8_t *sret = NULL;
    lay_args(&c, d, NULL, &r, NULL, &sret);             /* does it fit the call shape? */
    give_back(vm);
    if (r.ns > N_STACK) {
        rt_begin(vm, "c_too_many_args", d);
        rt_param(vm, "name", d->s1.s, d->s1.n);
        rt_throw(vm);
    }
    if (is_struct(d->cval) && info_of(vm, sbase, d->cval)->size > BIG_RESULT) {
        rt_begin(vm, "c_struct_too_big", d);
        rt_param(vm, "name", d->s1.s, d->s1.n);
        rt_param_long(vm, "max", BIG_RESULT);
        rt_throw(vm);
    }
    CFunc *f = (CFunc *)vm_new_obj(vm, O_CFUNC, sizeof(CFunc));
    f->fn = sym;
    f->decl = d;
    f->lib_sym = lib_sym;
    f->sbase = sbase;
    scope_set(vm, scope, sym_intern(vm, d->s1.s, d->s1.n), v_obj(f));
}

static Module *library_module(VM *vm, Scope *scope, int file, int lib_sym)
{
    Module *m = (Module *)vm_new_obj(vm, O_MODULE, sizeof(Module));
    m->scope = scope;
    m->file = file;
    m->lib = true;
    m->lib_sym = lib_sym;
    m->ver = m->found = -1;
    return m;
}

/* ---------- versions (D-059): a tree in the Redo file, `since` and `gone` on its funcs and consts ---------- */

static int ver_no(const Node *redo, Str name)
{
    for (size_t i = 0; i < redo->l1.len; i++) {
        const Node *d = redo->l1.data[i];
        if (d->kind == N_CVERSION && d->s1.n == name.n && !memcmp(d->s1.s, name.s, name.n)) return (int)i;
    }
    return -1;
}

static bool has_versions(const Node *redo)
{
    for (size_t i = 0; i < redo->l1.len; i++) if (redo->l1.data[i]->kind == N_CVERSION) return true;
    return false;
}

/* anc is v, or comes before it in the tree */
static bool ver_within(const Node *redo, int anc, int v)
{
    for (int hops = 0; v >= 0 && hops <= (int)redo->l1.len; hops++, v = redo->l1.data[v]->cval)
        if (v == anc) return true;
    return false;
}

/* There in version ver: no `since`, or one that ver grew from — and no `gone` that ver grew from.
 * An unknown version (-1) has it all: the library file then says what is there. */
bool redo_has(const Node *redo, const Node *d, int ver, const Node **gone)
{
    *gone = NULL;
    if (ver < 0) return true;
    bool since = false, since_ok = false;
    for (size_t i = 0; i < d->l2.len; i++) {
        const Node *m = d->l2.data[i];
        bool within = ver_within(redo, ver_no(redo, m->s1), ver);
        if (m->flag && within) { *gone = m; return false; }
        if (!m->flag) { since = true; since_ok |= within; }
    }
    return !since || since_ok;
}

static void ver_list(const Node *redo, StrBuf *b)
{
    for (size_t i = 0; i < redo->l1.len; i++)
        if (redo->l1.data[i]->kind == N_CVERSION) {
            if (b->len) sb_append_cstr(b, ", ");
            sb_append_char(b, '"');
            sb_append(b, redo->l1.data[i]->s1.s, redo->l1.data[i]->s1.n);
            sb_append_char(b, '"');
        }
}

/* `version "5.5"` on the use line: one this Redo file knows; -1 when none was asked for */
static int asked_version(VM *vm, const Node *at, const Node *redo)
{
    if (!at->n1) return -1;
    if (!has_versions(redo)) {
        rt_begin(vm, "redo_no_versions", at->n1);
        rt_param(vm, "name", at->s1.s, at->s1.n);
        rt_param(vm, "version", at->n1->s1.s, at->n1->s1.n);
        rt_throw(vm);
    }
    int v = ver_no(redo, at->n1->s1);
    if (v < 0) {
        StrBuf all;
        sb_init(&all);
        ver_list(redo, &all);
        rt_begin(vm, "redo_version_not_known", at->n1);
        rt_param(vm, "name", at->s1.s, at->s1.n);
        rt_param(vm, "version", at->n1->s1.s, at->n1->s1.n);
        rt_param(vm, "versions", all.data ? all.data : "", all.len);
        sb_free(&all);
        rt_throw(vm);
    }
    return v;
}

/* a constant of a .redo file: a number, a text, true/false/nothing, or Struct(values…) */
static Value const_value(Call *c, const Node *n)
{
    VM *vm = c->vm;
    if (n->kind == N_NUM) {
        if (n->is_float) {
            char *tmp = cstr_of(vm, n->s1);
            double d = strtod(tmp, NULL);
            free(tmp);
            return v_float(n->flag ? -d : d);
        }
        BigInt b;
        bi_init(&b);
        bool bad = false;
        if (!bi_from_dec(&b, n->s1.s, n->s1.n, &bad)) { bi_free(&b); vm_oom(vm); }
        if (n->flag && b.len) b.sign = -b.sign;
        return big_value(vm, &b);
    }
    if (n->kind == N_STR) return text_new(vm, n->s1.s, n->s1.n);
    if (n->kind == N_CONST) return n->cval == 0 ? v_nothing() : v_bool(n->cval == 1);
    Value vals[64];                                       /* N_CVALUE: a struct */
    int argc = (int)n->l1.len;
    for (int i = 0; i < argc && i < 64; i++) vals[i] = const_value(c, n->l1.data[i]);
    Call inner = *c;
    inner.fn = n->s2;
    inner.at = n;
    return make_struct(&inner, CT_MAKE_STRUCT(n->cval, 0), vals, argc);
}

static void use_redo(VM *vm, const Node *at, int bind, const char *package)
{
    bool fresh;
    int idx = package ? vm_bring_embedded(vm, at, package, &fresh) : vm_bring_file(vm, at, &fresh);
    if (!fresh) {
        Value mv = vm->files.data[idx].module;
        if (mv.tag == V_NOTHING || !((Module *)mv.as.o)->lib) {
            rt_begin(vm, "use_not_a_redo", at);
            rt_param_cstr(vm, "path", vm->files.data[idx].name);
            rt_throw(vm);
        }
        Module *had = (Module *)mv.as.o;
        int want = asked_version(vm, at, had->redo);
        if (want >= 0 && want != had->ver) {             /* one program, one version of a library */
            rt_begin(vm, "redo_version_conflict", at->n1);
            rt_param(vm, "name", at->s1.s, at->s1.n);
            rt_param(vm, "version", at->n1->s1.s, at->n1->s1.n);
            if (had->ver >= 0) rt_param(vm, "had", had->redo->l1.data[had->ver]->s1.s, had->redo->l1.data[had->ver]->s1.n);
            else rt_param_cstr(vm, "had", "?");
            rt_throw(vm);
        }
        const_guard(vm, vm->frames[vm->nframes - 1].scope, bind, at);
        scope_set(vm, vm->frames[vm->nframes - 1].scope, bind, mv);
        return;
    }
    vm->files.data[idx].state = FILE_FAILED;             /* until it is all in place */
    const Node *redo = vm_parse_redo(vm, idx);
    const char *shown = vm->files.data[idx].name;
    int lib_sym = sym_intern(vm, shown, strlen(shown));

    int want = asked_version(vm, at, redo);

    /* the library it said it needs — before anything runs, and it stands its ground (D-047).
     * Only this system's files are tried and named: a Linux user hears nothing about .dylib.
     * With a version asked for (D-059): first the files of exactly that version, then of a newer one of its line,
     * then the other versions' — only to say which one is here instead —, then the files that name no version. */
    void *h = NULL;
    const char *why = NULL;
    Str lib = {"", 0};
    StrBuf names;
    sb_init(&names);
    size_t ours = 0;
    for (size_t i = 0; i < redo->l2.len; i++) {
        if (!for_this_system(redo->l2.data[i]->s1)) continue;
        if (ours++) sb_append_cstr(&names, ", ");
        sb_append(&names, redo->l2.data[i]->s1.s, redo->l2.data[i]->s1.n);
    }
    int found = -1, hit = -1;
    char why_buf[512];
    for (int pass = 0; pass < 4 && !h; pass++)
        for (size_t i = 0; i < redo->l2.len && !h; i++) {
            const Node *e = redo->l2.data[i];
            if (!for_this_system(e->s1)) continue;
            int ev = e->n1 ? ver_no(redo, e->n1->s1) : -1;
            int kind = want < 0 || ev == want ? 0 : !e->n1 ? 3 : ver_within(redo, want, ev) ? 1 : 2;
            if (kind != pass) continue;
            bool exists;
            const char *w;
            h = open_library(vm, e->s1, vm_file_dir(vm, idx), e, &exists, &w);
            if (w && !why) {                          /* the first refusal says the most — copied: */
                snprintf(why_buf, sizeof why_buf, "%s", w);   /* the next dlopen reuses dlerror's text */
                why = why_buf;
            }
            if (h) { lib = e->s1; found = ev; hit = pass; }   /* the one that loaded: errors name it */
        }
    if (hit == 2) {                                  /* only another version is here */
        sb_free(&names);
        rt_begin(vm, "redo_version_mismatch", at->n1);
        rt_param(vm, "name", at->s1.s, at->s1.n);
        rt_param(vm, "version", at->n1->s1.s, at->n1->s1.n);
        rt_param(vm, "found", redo->l1.data[found]->s1.s, redo->l1.data[found]->s1.n);
        rt_param(vm, "lib", lib.s, lib.n);
        rt_hints(vm);
        rt_hint(vm, "redo_version_mismatch");
        rt_throw(vm);
    }
    if (!h) {
        rt_begin(vm, ours ? "redo_library_missing" : "redo_no_library_here", redo->l2.data[0]);
        rt_param_cstr(vm, "redo", shown);
        rt_param(vm, "names", names.data ? names.data : "", names.len);
        rt_param_cstr(vm, "why", why ? why : "");
        rt_param_cstr(vm, "system", THIS_SYSTEM);
        sb_free(&names);
        rt_throw(vm);
    }
    sb_free(&names);

    /* its structs: laid out as this machine's C lays them out */
    int sbase = (int)vm->cstructs.len;
    for (size_t i = 0; i < redo->l1.len; i++) {
        const Node *d = redo->l1.data[i];
        if (d->kind != N_CSTRUCT) continue;
        CStructInfo si;
        memset(&si, 0, sizeof si);
        si.decl = d;
        si.base = sbase;
        if (!VEC_PUSH(vm->cstructs, si)) vm_oom(vm);
        lay_out(vm, &vm->cstructs.data[vm->cstructs.len - 1]);
    }
    Scope *scope = library_scope(vm, lib_sym);
    int ver = want >= 0 ? want : found;                  /* the program sees the version it asked for */
    const Node *gone;
    for (size_t i = 0, no = 0; i < redo->l1.len; i++) {
        const Node *d = redo->l1.data[i];
        if (d->kind == N_CSTRUCT) {
            CMaker *mk = (CMaker *)vm_new_obj(vm, O_CSTRUCT, sizeof(CMaker));
            mk->sidx = sbase + (int)no++;
            mk->lib_sym = lib_sym;
            scope_set(vm, scope, sym_intern(vm, d->s1.s, d->s1.n), v_obj(mk));
        } else if (d->kind == N_CVERSION) {
            continue;
        } else if (!redo_has(redo, d, ver, &gone)) {
            continue;                                    /* not in this version: its name explains (module_var) */
        } else if (d->kind == N_CDECL) {
            add_function(vm, scope, h, d, lib, lib_sym, sbase);
        } else {                                         /* a constant */
            Call c = {vm, d, d->s1, 1, "", 0, sbase};
            Value v = const_value(&c, d->n1);
            give_back(vm);
            scope_set(vm, scope, sym_intern(vm, d->s1.s, d->s1.n), v);
        }
    }
    Module *m = library_module(vm, scope, idx, lib_sym);
    m->redo = redo;
    m->ver = ver;
    m->libfile = lib;
    m->found = found;
    vm->files.data[idx].module = v_obj(m);
    vm->files.data[idx].state = FILE_DONE;
    const_guard(vm, vm->frames[vm->nframes - 1].scope, bind, at);
    scope_set(vm, vm->frames[vm->nframes - 1].scope, bind, v_obj(m));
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
    const char *package = package_file(at->s1);
    if (!package && at->flag) { use_redo(vm, at, bind, NULL); return; }
    if (package) {                                   /* "raylib", "window", "окно": they come with QUEEN */
        size_t pl = strlen(package);
        if (pl > 5 && !strcmp(package + pl - 5, ".redo")) { use_redo(vm, at, bind, package); return; }
        bool fresh;
        int idx = vm_bring_embedded(vm, at, package, &fresh);
        if (fresh) vm_run_module(vm, idx, at);
        const_guard(vm, vm->frames[vm->nframes - 1].scope, bind, at);
        scope_set(vm, vm->frames[vm->nframes - 1].scope, bind, vm->files.data[idx].module);
        return;
    }
    if (memchr(at->s1.s, '\0', at->s1.n)) {
        rt_begin(vm, "library_not_there", at);
        rt_param(vm, "name", at->s1.s, at->s1.n);
        rt_throw(vm);
    }
    bool exists;
    const char *why;
    void *h = open_library(vm, at->s1, vm_file_dir(vm, at->file), at, &exists, &why);
    if (!h) {
        rt_begin(vm, exists ? "library_missing" : "library_not_there", at);
        rt_param(vm, "name", at->s1.s, at->s1.n);
        rt_param_cstr(vm, "why", why ? why : "");
        if (exists) {
            rt_hints(vm);
            rt_hint(vm, memchr(at->s1.s, '/', at->s1.n) ? "library_broken" : "library_missing_name");
        }
        rt_throw(vm);
    }
    int lib_sym = sym_intern(vm, at->s1.s, at->s1.n);
    Scope *scope = library_scope(vm, lib_sym);
    for (size_t i = 0; i < at->l1.len; i++) add_function(vm, scope, h, at->l1.data[i], at->s1, lib_sym, -1);
    const_guard(vm, vm->frames[vm->nframes - 1].scope, bind, at);
    scope_set(vm, vm->frames[vm->nframes - 1].scope, bind, v_obj(library_module(vm, scope, at->file, lib_sym)));
#endif
}
