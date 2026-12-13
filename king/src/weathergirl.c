/* Weathergirl — the standard library's core functions (weathergirl.py), and Python's random module
 * (MT19937 + the exact algorithms of random(), choice() and randint()), so that a seeded program gives
 * the same numbers in both engines. */
#define _POSIX_C_SOURCE 200809L
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "numfmt.h"
#include "unicode.h"
#include "vm.h"

/* ====================================================================== modules */

static const struct { const char *name, *canon; } MODULES[] = {
    {"text", "text"}, {"текст", "text"}, {"math", "math"}, {"математика", "math"},
    {"random", "random"}, {"случайное", "random"}, {"files", "files"}, {"файлы", "files"},
    {"window", "window"}, {"окно", "window"}, {"sound", "sound"}, {"звук", "sound"},
};
#define NMODULES (sizeof MODULES / sizeof MODULES[0])

const char *module_canonical(const char *name, size_t n)
{
    for (size_t i = 0; i < NMODULES; i++)
        if (strlen(MODULES[i].name) == n && memcmp(MODULES[i].name, name, n) == 0) return MODULES[i].canon;
    return NULL;
}

bool module_ready(const char *canon)
{
    return !strcmp(canon, "text") || !strcmp(canon, "math") || !strcmp(canon, "random") || !strcmp(canon, "files");
}

static bool has_cyrillic_az(const char *s)
{
    /* the reference: any("а" <= c <= "я" for c in k) */
    for (size_t i = 0; s[i];) {
        uint32_t cp;
        int k = utf8_decode(s + i, strlen(s + i), &cp);
        if (k <= 0) return false;
        if (cp >= 0x430 && cp <= 0x44F) return true;
        i += (size_t)k;
    }
    return false;
}

void module_list(int lang, StrBuf *out)
{
    const char *names[NMODULES];
    size_t n = 0;
    for (size_t i = 0; i < NMODULES; i++)
        if ((lang == LANG_RU) == has_cyrillic_az(MODULES[i].name)) names[n++] = MODULES[i].name;
    for (size_t i = 1; i < n; i++)                      /* sorted by code point = by UTF-8 bytes */
        for (size_t j = i; j > 0 && strcmp(names[j - 1], names[j]) > 0; j--) {
            const char *t = names[j]; names[j] = names[j - 1]; names[j - 1] = t;
        }
    for (size_t i = 0; i < n; i++) {
        if (i) sb_append_cstr(out, ", ");
        sb_append_cstr(out, names[i]);
    }
}

const char *module_word(const char *canon, int lang)
{
    if (!strcmp(canon, "files")) return lang == LANG_RU ? "файлы" : "files";
    if (!strcmp(canon, "window")) return lang == LANG_RU ? "окно" : "window";
    if (!strcmp(canon, "sound")) return lang == LANG_RU ? "звук" : "sound";
    return canon;
}

/* ====================================================================== helpers */

/* want(): a bad argument is reported with what was expected, in the message language */
static void want3(VM *vm, const Node *at, const char *fname, int n, Value v, bool ok,
                  const char *k1, const char *k2, const char *k3)
{
    if (ok) return;
    StrBuf w;
    sb_init(&w);
    const char *kinds[3] = {k1, k2, k3};
    for (int i = 0; i < 3 && kinds[i]; i++) {
        if (i) sb_append_cstr(&w, " / ");
        sb_append_cstr(&w, catalog_get("type", kinds[i], g_lang));
    }
    rt_begin(vm, "bad_arg", at);
    rt_param_cstr(vm, "fn", fname);
    rt_param_long(vm, "n", n);
    rt_param(vm, "want", sb_cstr(&w), w.len);
    rt_param_cstr(vm, "got", type_name(v));
    rt_param_val(vm, "val", v, true);
    sb_free(&w);
    rt_throw(vm);
}

static void want(VM *vm, const Node *at, const char *fname, int n, Value v, bool ok, const char *k1, const char *k2)
{
    want3(vm, at, fname, n, v, ok, k1, k2, NULL);
}

static _Noreturn void fail(VM *vm, const char *key, const Node *at)
{
    rt_begin(vm, key, at);
    rt_throw(vm);
}

static bool is_space_cp(uint32_t cp) { return u_is_space(cp); }

/* ====================================================================== the functions */

static Value f_length(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want3(vm, at, fn, 1, a[0], is_text(a[0]) || is_list(a[0]) || is_dict(a[0]), "text", "list", "dict");
    if (is_text(a[0])) return v_int((int64_t)AS_TEXT(a[0])->nchars);
    if (is_list(a[0])) return v_int((int64_t)AS_LIST(a[0])->len);
    return v_int((int64_t)AS_DICT(a[0])->live);
}

static Value f_split(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    want(vm, at, fn, 1, a[0], is_text(a[0]), "text", NULL);
    Text *t = AS_TEXT(a[0]);
    Value r = list_new(vm, 0);
    List *l = AS_LIST(r);
    if (argc == 1 || a[1].tag == V_NOTHING) {          /* str.split(): runs of whitespace */
        size_t i = 0;
        while (i < t->len) {
            uint32_t cp;
            int k;
            while (i < t->len && (k = utf8_decode(t->s + i, t->len - i, &cp)) > 0 && is_space_cp(cp)) i += (size_t)k;
            if (i >= t->len) break;
            size_t start = i;
            while (i < t->len && (k = utf8_decode(t->s + i, t->len - i, &cp)) > 0 && !is_space_cp(cp)) i += (size_t)k;
            list_push(vm, l, text_new(vm, t->s + start, i - start));
        }
        return r;
    }
    want(vm, at, fn, 2, a[1], is_text(a[1]), "text", NULL);
    Text *sep = AS_TEXT(a[1]);
    if (sep->len == 0) {                              /* list(text): one item per character */
        for (size_t i = 0; i < t->len;) {
            uint32_t cp;
            int k = utf8_decode(t->s + i, t->len - i, &cp);
            if (k <= 0) k = 1;
            list_push(vm, l, text_new(vm, t->s + i, (size_t)k));
            i += (size_t)k;
        }
        return r;
    }
    size_t start = 0, i = 0;
    while (i + sep->len <= t->len) {
        if (memcmp(t->s + i, sep->s, sep->len) == 0) {
            list_push(vm, l, text_new(vm, t->s + start, i - start));
            i += sep->len;
            start = i;
        } else {
            i++;
        }
    }
    list_push(vm, l, text_new(vm, t->s + start, t->len - start));
    return r;
}

static Value f_join(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    want(vm, at, fn, 1, a[0], is_list(a[0]), "list", NULL);
    Text *sep = NULL;
    if (argc == 2) {
        want(vm, at, fn, 2, a[1], is_text(a[1]), "text", NULL);
        sep = AS_TEXT(a[1]);
    }
    StrBuf *b = &vm->scratch[2];
    sb_clear(b);
    List *l = AS_LIST(a[0]);
    for (size_t i = 0; i < l->len; i++) {
        if (i && sep) sb_append(b, sep->s, sep->len);
        fmt_value(vm, b, l->items[i], false);
    }
    return text_new(vm, b->data ? b->data : "", b->len);
}

/* number(): exactly the numbers QUEEN can write, plus a sign and a decimal comma */
/* number(t, base), text(n, base): a base from 2 to 36 (1.4, D-066) */
static int base_of(VM *vm, Value v, const Node *at, const char *fn)
{
    want(vm, at, fn, 2, v, is_int(v), "number", NULL);
    int64_t b;
    if (!int_to_i64(v, &b) || b < 2 || b > 36) {
        rt_begin(vm, "base_range", at);
        rt_param_val(vm, "val", v, true);
        rt_throw(vm);
    }
    return (int)b;
}

static Value number_in_base(VM *vm, Value v, int base, const Node *at, const char *fn)
{
    want(vm, at, fn, 1, v, is_text(v), "text", NULL);
    Text *t = AS_TEXT(v);
    StrBuf *b = &vm->scratch[2];
    sb_clear(b);
    bool neg = false, ok = true;
    size_t i = 0;
    while (i < t->len && (t->s[i] == ' ' || t->s[i] == '\t' || t->s[i] == '\n' || t->s[i] == '\r')) i++;
    if (i < t->len && (t->s[i] == '+' || t->s[i] == '-')) neg = t->s[i++] == '-';
    if (i + 1 < t->len && t->s[i] == '0') {                   /* 0x… only where it means this base */
        char pc = (char)(t->s[i + 1] | 0x20);
        if ((pc == 'x' && base == 16) || (pc == 'b' && base == 2) || (pc == 'o' && base == 8)) i += 2;
    }
    for (; i < t->len && ok; i++) {
        unsigned char c = (unsigned char)t->s[i];
        if (c == '_' || c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
        int d = c >= '0' && c <= '9' ? c - '0' : (c | 0x20) >= 'a' && (c | 0x20) <= 'z' ? (c | 0x20) - 'a' + 10 : 99;
        if (d >= base) ok = false;
        else sb_append_char(b, (char)c);
    }
    if (!ok || !b->len) {
        rt_begin(vm, "not_a_number_base", at);
        rt_param(vm, "text", t->s, t->len);
        rt_param_long(vm, "base", base);
        rt_throw(vm);
    }
    BigInt big;
    bi_init(&big);
    if (!bi_from_base(&big, b->data, b->len, base)) { bi_free(&big); vm_oom(vm); }
    if (neg && big.sign) big.sign = -1;
    return big_value(vm, &big);
}

static Value f_number(VM *vm, Value *a, int argc, const Node *at, const char *fn);
static Value f_text(VM *vm, Value *a, int argc, const Node *at, const char *fn);
static Value f_range(VM *vm, Value *a, int argc, const Node *at, const char *fn);

/* a number written as it is (5, -5): its value can't surprise anyone */
static bool written_number(const Node *n)
{
    return n && (n->kind == N_NUM || (n->kind == N_NEG && n->n1 && n->n1->kind == N_NUM));
}

/* range(1, n) with n = 0 gives [1, 0], and for each i from 1 to n runs twice: QUEEN's ranges count down when the
 * start is bigger (1.0). Where a worked-out edge lands exactly one below the start — the place where other languages
 * give an empty list — QUEEN says so, once per line (1.5, D-073). Written numbers (from 10 to 9) are meant. */
void wg_range_note(VM *vm, Value a, Value b, const Node *ea, const Node *eb, int line)
{
    if (g_level_1_0 || a.tag != V_INT || b.tag != V_INT || b.as.i == INT64_MAX || a.as.i != b.as.i + 1) return;
    if (written_number(ea) && written_number(eb)) return;
    char sa[32], sb[32];
    snprintf(sa, sizeof sa, "%lld", (long long)a.as.i);
    snprintf(sb, sizeof sb, "%lld", (long long)b.as.i);
    Param np[2] = {{"a", sa, strlen(sa)}, {"b", sb, strlen(sb)}};
    vm_note(vm, "range_counts_down", line, np, 2);
}

Value wg_range(VM *vm, Value a, Value b, const Node *at)
{
    Value args[2] = {a, b};
    return f_range(vm, args, 2, at, maps_word_for("range", g_display));
}

int wg_max_args(const BuiltinDef *b)
{
    if (g_level_1_0 && (b->fn == f_number || b->fn == f_text)) return 1;   /* the base came in 1.4 */
    return b->max_args;
}

static Value f_number(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    if (argc == 2) return number_in_base(vm, a[0], base_of(vm, a[1], at, fn), at, fn);
    Value v = a[0];
    if (is_num(v)) return v;
    want(vm, at, fn, 1, v, is_text(v), "text", "number");
    Text *t = AS_TEXT(v);
    /* strip() Unicode whitespace, then drop ' ' and '_' */
    size_t s = 0, e = t->len;
    while (s < e) {
        uint32_t cp;
        int k = utf8_decode(t->s + s, e - s, &cp);
        if (k <= 0 || !u_is_space(cp)) break;
        s += (size_t)k;
    }
    while (e > s) {
        size_t p = e - 1;
        while (p > s && ((unsigned char)t->s[p] & 0xC0) == 0x80) p--;
        uint32_t cp;
        int k = utf8_decode(t->s + p, e - p, &cp);
        if (k <= 0 || !u_is_space(cp)) break;
        e = p;
    }
    /* [+-]?\d+([.,]\d+)?  with \d any Unicode decimal digit; build the ASCII form as we go */
    StrBuf *b = &vm->scratch[2];
    sb_clear(b);
    size_t i = s, intd = 0, fracd = 0;
    bool frac = false, ok = true, sign_ok = true;
    while (i < e && ok) {
        uint32_t cp;
        int k = utf8_decode(t->s + i, e - i, &cp);
        if (k <= 0) { ok = false; break; }
        i += (size_t)k;
        if (cp == ' ' || cp == '_') continue;
        int dv = u_decimal_value(cp);
        if ((cp == '+' || cp == '-') && sign_ok && b->len == 0) { sb_append_char(b, (char)cp); sign_ok = false; continue; }
        sign_ok = false;
        if (dv >= 0) { sb_append_char(b, (char)('0' + dv)); if (frac) fracd++; else intd++; continue; }
        if ((cp == '.' || cp == ',') && !frac && intd > 0) { sb_append_char(b, '.'); frac = true; continue; }
        ok = false;
    }
    if (!ok || intd == 0 || (frac && fracd == 0)) {
        rt_begin(vm, "not_a_number", at);
        rt_param(vm, "text", t->s, t->len);
        rt_throw(vm);
    }
    if (!frac) {
        BigInt big;
        bi_init(&big);
        bool bad = false;
        const char *digits = sb_cstr(b);
        size_t dn = b->len;
        if (digits[0] == '+') { digits++; dn--; }
        if (!bi_from_dec(&big, digits, dn, &bad)) { bi_free(&big); vm_oom(vm); }
        return big_value(vm, &big);
    }
    double d = strtod(sb_cstr(b), NULL);
    if (isinf(d)) fail(vm, "number_too_big", at);    /* 400 digits don't fit a fraction: no silent ∞ (D-034) */
    return v_float(d);
}

static Value f_text(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    StrBuf *b = &vm->scratch[2];
    sb_clear(b);
    if (argc == 2) {                                           /* text(255, 16) is "ff" (1.4) */
        int base = base_of(vm, a[1], at, fn);
        if (!is_int(a[0])) {
            rt_begin(vm, "base_whole", at);
            rt_param_long(vm, "base", base);
            rt_param_cstr(vm, "type", type_name(a[0]));
            rt_param_val(vm, "val", a[0], true);
            rt_throw(vm);
        }
        BigInt tmp;
        BigInt *x = int_as_big(a[0], &tmp);
        bool ok = x && bi_to_base(x, b, base);
        if (a[0].tag == V_INT) bi_free(&tmp);
        if (!ok) vm_oom(vm);
        return text_new(vm, b->data ? b->data : "", b->len);
    }
    fmt_value(vm, b, a[0], false);
    return text_new(vm, b->data ? b->data : "", b->len);
}

/* ---------- random: CPython's MT19937 ---------- */

#define MT_N 624
#define MT_M 397

static void init_genrand(VM *vm, uint32_t s)
{
    uint32_t *mt = vm->mt;
    mt[0] = s;
    for (int i = 1; i < MT_N; i++) mt[i] = 1812433253u * (mt[i - 1] ^ (mt[i - 1] >> 30)) + (uint32_t)i;
    vm->mti = MT_N;
}

static void init_by_array(VM *vm, const uint32_t *key, size_t len)
{
    uint32_t *mt = vm->mt;
    init_genrand(vm, 19650218u);
    size_t i = 1, j = 0, k = MT_N > len ? MT_N : len;
    for (; k; k--) {
        mt[i] = (mt[i] ^ ((mt[i - 1] ^ (mt[i - 1] >> 30)) * 1664525u)) + key[j] + (uint32_t)j;
        i++; j++;
        if (i >= MT_N) { mt[0] = mt[MT_N - 1]; i = 1; }
        if (j >= len) j = 0;
    }
    for (k = MT_N - 1; k; k--) {
        mt[i] = (mt[i] ^ ((mt[i - 1] ^ (mt[i - 1] >> 30)) * 1566083941u)) - (uint32_t)i;
        i++;
        if (i >= MT_N) { mt[0] = mt[MT_N - 1]; i = 1; }
    }
    mt[0] = 0x80000000u;
}

static uint32_t genrand(VM *vm)
{
    static const uint32_t mag01[2] = {0x0u, 0x9908b0dfu};
    uint32_t *mt = vm->mt, y;
    if (vm->mti >= MT_N) {
        int kk;
        for (kk = 0; kk < MT_N - MT_M; kk++) {
            y = (mt[kk] & 0x80000000u) | (mt[kk + 1] & 0x7fffffffu);
            mt[kk] = mt[kk + MT_M] ^ (y >> 1) ^ mag01[y & 1u];
        }
        for (; kk < MT_N - 1; kk++) {
            y = (mt[kk] & 0x80000000u) | (mt[kk + 1] & 0x7fffffffu);
            mt[kk] = mt[kk + (MT_M - MT_N)] ^ (y >> 1) ^ mag01[y & 1u];
        }
        y = (mt[MT_N - 1] & 0x80000000u) | (mt[0] & 0x7fffffffu);
        mt[MT_N - 1] = mt[MT_M - 1] ^ (y >> 1) ^ mag01[y & 1u];
        vm->mti = 0;
    }
    y = mt[vm->mti++];
    y ^= (y >> 11);
    y ^= (y << 7) & 0x9d2c5680u;
    y ^= (y << 15) & 0xefc60000u;
    y ^= (y >> 18);
    return y;
}

void weathergirl_seed(VM *vm)
{
    const char *s = getenv("QUEEN_SEED");
    if (s && *s) {                                    /* random.seed(int(QUEEN_SEED)) */
        char *end;
        long long v = strtoll(s, &end, 10);
        unsigned long long n = v < 0 ? (unsigned long long)0 - (unsigned long long)v : (unsigned long long)v;
        uint32_t key[2] = {(uint32_t)n, (uint32_t)(n >> 32)};
        init_by_array(vm, key, key[1] ? 2 : 1);
        return;
    }
    uint32_t key[4] = {0};
    FILE *f = fopen("/dev/urandom", "rb");
    size_t got = f ? fread(key, sizeof key[0], 4, f) : 0;
    if (f) fclose(f);
    if (got < 4) { key[0] = (uint32_t)time(NULL); key[1] = (uint32_t)clock(); }
    init_by_array(vm, key, 4);
}

static double random_double(VM *vm)
{
    uint32_t a = genrand(vm) >> 5, b = genrand(vm) >> 6;
    return (a * 67108864.0 + b) * (1.0 / 9007199254740992.0);
}

/* getrandbits(k) as an integer value */
static Value getrandbits(VM *vm, size_t k)
{
    if (k <= 32) return v_int((int64_t)(genrand(vm) >> (32 - k)));
    size_t words = (k - 1) / 32 + 1;
    BigInt r;
    bi_init(&r);
    if (!bi_set_i64(&r, 0)) vm_oom(vm);
    /* little-endian words, the last one truncated */
    BigInt w, sh, two32;
    bi_init(&w); bi_init(&sh); bi_init(&two32);
    bool ok = bi_set_i64(&two32, (int64_t)1 << 32) && bi_set_i64(&sh, 1);
    for (size_t i = 0; i < words && ok; i++, k -= 32) {
        uint32_t x = genrand(vm);
        if (k < 32) x >>= (32 - k);
        ok = bi_set_i64(&w, x) && bi_mul(&w, &w, &sh) && bi_add(&r, &r, &w) && bi_mul(&sh, &sh, &two32);
        if (k < 32) break;
    }
    bi_free(&w); bi_free(&sh); bi_free(&two32);
    if (!ok) { bi_free(&r); vm_oom(vm); }
    return big_value(vm, &r);
}

/* _randbelow(n), n >= 1 */
static Value randbelow(VM *vm, Value n)
{
    size_t k = int_bitlen(n);
    Value r = getrandbits(vm, k);
    while (num_cmp(r, n) >= 0) r = getrandbits(vm, k);
    return r;
}

static Value f_random(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    if (argc == 0) return v_float(random_double(vm));
    if (argc == 1) {
        want(vm, at, fn, 1, a[0], is_list(a[0]), "list", NULL);
        List *l = AS_LIST(a[0]);
        if (!l->len) fail(vm, "empty_choice", at);
        Value i = randbelow(vm, v_int((int64_t)l->len));
        return l->items[i.as.i];
    }
    want(vm, at, fn, 1, a[0], is_int(a[0]), "number", NULL);
    want(vm, at, fn, 2, a[1], is_int(a[1]), "number", NULL);
    Value lo = a[0], hi = a[1];
    if (num_cmp(lo, hi) > 0) { Value t = lo; lo = hi; hi = t; }
    Value width = int_add(vm, int_sub(vm, hi, lo), v_int(1));
    return int_add(vm, lo, randbelow(vm, width));
}

static Value f_push(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want(vm, at, fn, 1, a[0], is_list(a[0]), "list", NULL);
    if (a[0].as.o->frozen) frozen_change(vm, a[0], at);
    list_push(vm, AS_LIST(a[0]), a[1]);
    return v_nothing();
}

static Value f_remove(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    if ((is_dict(a[0]) || is_list(a[0])) && a[0].as.o->frozen) frozen_change(vm, a[0], at);
    if (is_dict(a[0])) {
        if (is_key(a[1]) && dict_remove(vm, AS_DICT(a[0]), a[1])) return v_nothing();
        rt_begin(vm, "key_missing", at);
        rt_param_val(vm, "k", a[1], true);
        rt_hints(vm);
        rt_throw(vm);
    }
    want(vm, at, fn, 1, a[0], is_list(a[0]), "list", "dict");
    List *l = AS_LIST(a[0]);
    for (size_t i = 0; i < l->len; i++)
        if (deep_eq(vm, l->items[i], a[1])) { list_remove_at(l, i); return v_nothing(); }
    rt_begin(vm, "remove_missing", at);
    rt_param_val(vm, "val", a[1], true);
    rt_throw(vm);
}

static Value f_range(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    for (int i = 0; i < argc; i++) want(vm, at, fn, i + 1, a[i], is_int(a[i]), "number", NULL);
    Value start = argc == 1 ? v_int(0) : a[0], count;
    int step = 1;
    if (argc == 1) {
        count = int_sign(a[0]) > 0 ? a[0] : v_int(0);
    } else {
        if (at && at->kind == N_CALL && at->l1.len == 2)
            wg_range_note(vm, a[0], a[1], at->l1.data[0], at->l1.data[1], at->line);
        step = num_cmp(a[1], a[0]) >= 0 ? 1 : -1;
        count = step > 0 ? int_sub(vm, a[1], a[0]) : int_sub(vm, a[0], a[1]);
        count = int_add(vm, count, v_int(1));
    }
    int64_t n;
    if (!int_to_i64(count, &n) || n > ((int64_t)1 << 60)) vm_oom(vm);   /* can never fit (D-034) */
    if ((uint64_t)n > SIZE_MAX / sizeof(Value)) vm_oom(vm);
    Value r = list_new(vm, (size_t)n);
    List *l = AS_LIST(r);
    int64_t s0;
    if (int_to_i64(start, &s0) && (step > 0 ? s0 <= INT64_MAX - n : s0 >= INT64_MIN + n)) {
        for (int64_t i = 0; i < n; i++) l->items[i] = v_int(s0 + (step > 0 ? i : -i));
        l->len = (size_t)n;
        return r;
    }
    Value x = start;
    for (int64_t i = 0; i < n; i++) {
        l->items[l->len++] = x;
        x = step > 0 ? int_add(vm, x, v_int(1)) : int_sub(vm, x, v_int(1));
    }
    return r;
}

/* round(): school rounding (half away from zero) of the number AS SHOWN (D-034) */
static Value f_round(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    want(vm, at, fn, 1, a[0], is_num(a[0]), "number", NULL);
    int64_t digits = 0;
    bool huge = false;
    if (argc == 2) {
        want(vm, at, fn, 2, a[1], is_int(a[1]) && int_sign(a[1]) >= 0, "number", NULL);
        if (!int_to_i64(a[1], &digits)) huge = true;
    }
    Value x = a[0];
    if (is_int(x)) {
        if (argc == 1 || (!huge && digits == 0)) return x;
        double d;
        if (!num_to_double(x, &d)) fail(vm, "number_too_big", at);
        return v_float(d);
    }
    /* repr -> sign, digit string D, exponent E (value = D * 10^E) */
    StrBuf *rep = &vm->scratch[2];
    sb_clear(rep);
    if (!fmt_double_repr(x.as.f, rep)) vm_oom(vm);
    const char *s = sb_cstr(rep);
    bool neg = s[0] == '-';
    if (neg) s++;
    StrBuf dig;
    sb_init(&dig);
    long exp10 = 0;
    bool in_frac = false;
    for (; *s && *s != 'e'; s++) {
        if (*s == '.') { in_frac = true; continue; }
        sb_append_char(&dig, *s);
        if (in_frac) exp10--;
    }
    if (*s == 'e') exp10 += strtol(s + 1, NULL, 10);
    if (huge || exp10 >= -digits) {                  /* nothing to drop */
        if (argc == 2 && !(digits == 0 && !huge)) { sb_free(&dig); return x; }
        /* digits == 0 and exp10 >= 0: an integer D * 10^E */
        for (long i = 0; i < exp10; i++) sb_append_char(&dig, '0');
        BigInt b;
        bi_init(&b);
        bool bad = false;
        bool ok = bi_from_dec(&b, sb_cstr(&dig), dig.len, &bad);
        sb_free(&dig);
        if (!ok) { bi_free(&b); vm_oom(vm); }
        if (neg && !bi_neg(&b, &b)) { bi_free(&b); vm_oom(vm); }
        return big_value(vm, &b);
    }
    /* drop -(exp10 + digits) digits, rounding half up */
    size_t drop = (size_t)(-(exp10 + digits));
    size_t keep = dig.len > drop ? dig.len - drop : 0;
    bool up = drop <= dig.len ? dig.data[keep] >= '5' : false;
    StrBuf kept;
    sb_init(&kept);
    sb_append_char(&kept, '0');                       /* room for a carry */
    sb_append(&kept, dig.data, keep);
    sb_free(&dig);
    if (up) {
        size_t i = kept.len;
        while (i-- > 0) {
            if (kept.data[i] == '9') { kept.data[i] = '0'; continue; }
            kept.data[i]++;
            break;
        }
    }
    Value r;
    if (digits == 0) {
        BigInt b;
        bi_init(&b);
        bool bad = false;
        bool ok = bi_from_dec(&b, sb_cstr(&kept), kept.len, &bad);
        sb_free(&kept);
        if (!ok) { bi_free(&b); vm_oom(vm); }
        if (neg && b.sign && !bi_neg(&b, &b)) { bi_free(&b); vm_oom(vm); }
        r = big_value(vm, &b);
    } else {
        StrBuf num;
        sb_init(&num);
        if (neg) sb_append_char(&num, '-');
        sb_append(&num, kept.data, kept.len);
        char tail[32];
        snprintf(tail, sizeof tail, "e-%lld", (long long)digits);
        sb_append_cstr(&num, tail);
        r = v_float(strtod(sb_cstr(&num), NULL));
        sb_free(&num);
        sb_free(&kept);
    }
    return r;
}

static Value f_type(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc; (void)at; (void)fn;
    return text_cstr(vm, type_name_in(a[0], g_display));   /* part of the program's output */
}

static Value f_wait(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want(vm, at, fn, 1, a[0], is_num(a[0]) && num_cmp(a[0], v_int(0)) >= 0, "number", NULL);
    double left;
    if (!num_to_double(a[0], &left)) left = INFINITY;
    out_flush(vm);
    while (left > 0) {                                /* the OS can't sleep 10 ** 30 seconds in one go */
        double chunk = left > 86400 ? 86400 : left;
        struct timespec ts;
        ts.tv_sec = (time_t)chunk;
        ts.tv_nsec = (long)((chunk - (double)ts.tv_sec) * 1e9);
        while (nanosleep(&ts, &ts) != 0) vm_check_interrupt(vm);
        if (!isinf(left)) left -= chunk;
    }
    return v_nothing();
}

static int text_order(Text *x, Text *y)
{
    size_t n = x->len < y->len ? x->len : y->len;
    int c = memcmp(x->s, y->s, n);
    if (c) return c;
    return x->len < y->len ? -1 : x->len > y->len;
}

static Value minmax(VM *vm, Value *a, int argc, const Node *at, const char *fn, bool is_max)
{
    Value *items = a;
    size_t n = (size_t)argc;
    Value as_list = v_nothing();
    if (argc == 1 && is_list(a[0])) { as_list = a[0]; items = AS_LIST(a[0])->items; n = AS_LIST(a[0])->len; }
    if (!n) fail(vm, "empty_choice", at);
    bool nums = true, texts = true;
    for (size_t i = 0; i < n; i++) { nums = nums && is_num(items[i]); texts = texts && is_text(items[i]); }
    if (!(nums || texts)) {
        if (as_list.tag == V_NOTHING) {               /* the reference reports list(a) */
            as_list = list_new(vm, n);
            memcpy(AS_LIST(as_list)->items, items, n * sizeof(Value));
            AS_LIST(as_list)->len = n;
        }
        want(vm, at, fn, 1, as_list, false, "number", "text");
    }
    Value best = items[0];
    for (size_t i = 1; i < n; i++) {
        int c = nums ? num_cmp(items[i], best) : text_order(AS_TEXT(items[i]), AS_TEXT(best));
        if (is_max ? c > 0 : c < 0) best = items[i];
    }
    return best;
}

static Value f_min(VM *vm, Value *a, int argc, const Node *at, const char *fn) { return minmax(vm, a, argc, at, fn, false); }
static Value f_max(VM *vm, Value *a, int argc, const Node *at, const char *fn) { return minmax(vm, a, argc, at, fn, true); }

static Value f_sum(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    bool ok = is_list(a[0]);
    for (size_t i = 0; ok && i < AS_LIST(a[0])->len; i++) ok = is_num(AS_LIST(a[0])->items[i]);
    want(vm, at, fn, 1, a[0], ok, "list", NULL);
    Value total = v_int(0);                           /* plain left-to-right `+` (D-034) */
    List *l = AS_LIST(a[0]);
    for (size_t i = 0; i < l->len; i++) total = num_binop(vm, B_ADD, total, l->items[i], at);
    return total;
}

static Value f_keys(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want(vm, at, fn, 1, a[0], is_dict(a[0]), "dict", NULL);
    Dict *d = AS_DICT(a[0]);
    Value r = list_new(vm, d->live);
    for (size_t i = 0; i < d->n; i++) if (d->e[i].live) AS_LIST(r)->items[AS_LIST(r)->len++] = d->e[i].key;
    return r;
}

static Value f_values(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want(vm, at, fn, 1, a[0], is_dict(a[0]), "dict", NULL);
    Dict *d = AS_DICT(a[0]);
    Value r = list_new(vm, d->live);
    for (size_t i = 0; i < d->n; i++) if (d->e[i].live) AS_LIST(r)->items[AS_LIST(r)->len++] = d->e[i].val;
    return r;
}

static Value f_get(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    want(vm, at, fn, 1, a[0], is_dict(a[0]), "dict", NULL);
    Value fallback = argc == 3 ? a[2] : v_nothing();
    if (!is_key(a[1])) return fallback;
    DictEntry *e = dict_find(vm, AS_DICT(a[0]), a[1]);
    return e ? e->val : fallback;
}


/* ====================================================================== Weathergirl 1.1: text
 * Universal where it makes sense: a text and a list are both sequences, so replace / starts / ends /
 * find / count take either (a text looks for a piece of text, a list for an item equal to it). Nothing
 * here changes its argument: each returns a new value. */

static size_t chars_before(const Text *t, size_t byte)      /* character index of a byte offset */
{
    size_t n = 0;
    for (size_t i = 0; i < byte; i++) n += ((unsigned char)t->s[i] & 0xC0) != 0x80;
    return n;
}

static Value change_case(VM *vm, Value *a, const Node *at, const char *fn, bool upper)
{
    want(vm, at, fn, 1, a[0], is_text(a[0]), "text", NULL);
    Text *t = AS_TEXT(a[0]);
    StrBuf *b = &vm->scratch[2];
    sb_clear(b);
    for (size_t i = 0; i < t->len;) {
        uint32_t cp;
        int k = utf8_decode(t->s + i, t->len - i, &cp);
        if (k <= 0) k = 1;
        size_t n;
        const char *m = upper ? u_upper_full(cp, &n) : u_lower_full(cp, &n);
        if (m) sb_append(b, m, n);
        else sb_append(b, t->s + i, (size_t)k);
        i += (size_t)k;
    }
    return text_new(vm, b->data ? b->data : "", b->len);
}

static Value f_upper(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    return change_case(vm, a, at, fn, true);
}

static Value f_lower(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    return change_case(vm, a, at, fn, false);
}

static Value f_trim(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want(vm, at, fn, 1, a[0], is_text(a[0]), "text", NULL);
    Text *t = AS_TEXT(a[0]);
    size_t start = 0, end = t->len;
    uint32_t cp;
    int k;
    while (start < end && (k = utf8_decode(t->s + start, end - start, &cp)) > 0 && u_is_space(cp)) start += (size_t)k;
    while (end > start) {
        size_t j = end - 1;
        while (j > start && ((unsigned char)t->s[j] & 0xC0) == 0x80) j--;
        if (utf8_decode(t->s + j, end - j, &cp) <= 0 || !u_is_space(cp)) break;
        end = j;
    }
    return text_new(vm, t->s + start, end - start);
}

/* the piece to look for in a text: a text, not empty when `nonempty` */
static Text *needle(VM *vm, Value *a, int n, const Node *at, const char *fn, bool nonempty)
{
    want(vm, at, fn, n, a[n - 1], is_text(a[n - 1]), "text", NULL);
    Text *x = AS_TEXT(a[n - 1]);
    if (nonempty && !x->len) {
        rt_begin(vm, "empty_needle", at);
        rt_param_cstr(vm, "fn", fn);
        rt_throw(vm);
    }
    return x;
}

static Value f_replace(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want(vm, at, fn, 1, a[0], is_text(a[0]) || is_list(a[0]), "text", "list");
    if (is_list(a[0])) {
        List *l = AS_LIST(a[0]);
        Value r = list_new(vm, l->len);
        for (size_t i = 0; i < l->len; i++)
            list_push(vm, AS_LIST(r), deep_eq(vm, l->items[i], a[1]) ? a[2] : l->items[i]);
        return r;
    }
    Text *t = AS_TEXT(a[0]), *old = needle(vm, a, 2, at, fn, true);
    want(vm, at, fn, 3, a[2], is_text(a[2]), "text", NULL);
    Text *new = AS_TEXT(a[2]);
    StrBuf *b = &vm->scratch[2];
    sb_clear(b);
    size_t i = 0;
    while (i < t->len) {
        if (i + old->len <= t->len && memcmp(t->s + i, old->s, old->len) == 0) {
            sb_append(b, new->s, new->len);
            i += old->len;
        } else sb_append(b, t->s + i++, 1);
    }
    return text_new(vm, b->data ? b->data : "", b->len);
}

static Value starts_ends(VM *vm, Value *a, const Node *at, const char *fn, bool at_end)
{
    want(vm, at, fn, 1, a[0], is_text(a[0]) || is_list(a[0]), "text", "list");
    if (is_text(a[0])) {
        Text *t = AS_TEXT(a[0]), *x = needle(vm, a, 2, at, fn, false);
        if (x->len > t->len) return v_bool(false);
        return v_bool(memcmp(t->s + (at_end ? t->len - x->len : 0), x->s, x->len) == 0);
    }
    want(vm, at, fn, 2, a[1], is_list(a[1]), "list", NULL);
    List *l = AS_LIST(a[0]), *x = AS_LIST(a[1]);
    if (x->len > l->len) return v_bool(false);
    size_t off = at_end ? l->len - x->len : 0;
    for (size_t i = 0; i < x->len; i++)
        if (!deep_eq(vm, l->items[off + i], x->items[i])) return v_bool(false);
    return v_bool(true);
}

static Value f_starts(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    return starts_ends(vm, a, at, fn, false);
}

static Value f_ends(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    return starts_ends(vm, a, at, fn, true);
}

static Value f_find(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want(vm, at, fn, 1, a[0], is_text(a[0]) || is_list(a[0]), "text", "list");
    if (is_list(a[0])) {
        List *l = AS_LIST(a[0]);
        for (size_t i = 0; i < l->len; i++)
            if (deep_eq(vm, l->items[i], a[1])) return v_int((int64_t)i);
        return v_nothing();
    }
    Text *t = AS_TEXT(a[0]), *x = needle(vm, a, 2, at, fn, false);
    for (size_t i = 0; i + x->len <= t->len; i++)
        if (memcmp(t->s + i, x->s, x->len) == 0 && ((unsigned char)t->s[i] & 0xC0) != 0x80)
            return v_int((int64_t)chars_before(t, i));
    return v_nothing();
}

static Value f_count(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want(vm, at, fn, 1, a[0], is_text(a[0]) || is_list(a[0]), "text", "list");
    int64_t n = 0;
    if (is_list(a[0])) {
        List *l = AS_LIST(a[0]);
        for (size_t i = 0; i < l->len; i++) n += deep_eq(vm, l->items[i], a[1]);
        return v_int(n);
    }
    Text *t = AS_TEXT(a[0]), *x = needle(vm, a, 2, at, fn, true);
    for (size_t i = 0; i + x->len <= t->len;) {
        if (memcmp(t->s + i, x->s, x->len) == 0) { n++; i += x->len; }
        else i++;
    }
    return v_int(n);
}

/* pad(x, width) / pad_left(x, width): x shown as text (§10), spaces added up to `width` characters */
static Value pad(VM *vm, Value *a, const Node *at, const char *fn, bool left)
{
    want(vm, at, fn, 2, a[1], is_int(a[1]), "number", NULL);
    StrBuf buf, rbuf, *b = &buf, *r = &rbuf;
    sb_init(b);
    sb_init(r);
    if (is_text(a[0])) sb_append(b, AS_TEXT(a[0])->s, AS_TEXT(a[0])->len);
    else fmt_value(vm, b, a[0], false);
    size_t have = 0;
    for (size_t i = 0; i < b->len; i++) have += ((unsigned char)b->data[i] & 0xC0) != 0x80;
    int64_t w = a[1].tag == V_INT ? a[1].as.i : 0;
    if (a[1].tag != V_INT || w > 1000000) {
        sb_free(b);
        sb_free(r);
        rt_begin(vm, "pad_too_wide", at);
        rt_param_cstr(vm, "fn", fn);
        rt_param_val(vm, "n", a[1], false);
        rt_throw(vm);
    }
    size_t add = w > 0 && (size_t)w > have ? (size_t)w - have : 0;
    if (!left) sb_append(r, b->data ? b->data : "", b->len);
    for (size_t i = 0; i < add; i++) sb_append_char(r, ' ');
    if (left) sb_append(r, b->data ? b->data : "", b->len);
    Value v = text_new(vm, r->data ? r->data : "", r->len);
    sb_free(b);
    sb_free(r);
    return v;
}

static Value f_pad(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    return pad(vm, a, at, fn, false);
}

static Value f_pad_left(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    return pad(vm, a, at, fn, true);
}


/* ====================================================================== Weathergirl 1.1: sequences
 * A list or a text in, a NEW list or text out: only insert (like push and remove) changes its list. */

/* the items of a list (copied) or the characters of a text, as a fresh list */
static Value items_of(VM *vm, Value x)
{
    if (is_list(x)) {
        List *l = AS_LIST(x);
        Value r = list_new(vm, l->len);
        for (size_t i = 0; i < l->len; i++) list_push(vm, AS_LIST(r), l->items[i]);
        return r;
    }
    Text *t = AS_TEXT(x);
    Value r = list_new(vm, t->len);
    for (size_t i = 0; i < t->len;) {
        size_t k = 1;
        while (i + k < t->len && ((unsigned char)t->s[i + k] & 0xC0) == 0x80) k++;
        list_push(vm, AS_LIST(r), text_new(vm, t->s + i, k));
        i += k;
    }
    return r;
}

/* back to the kind it came from: a list stays a list, characters become a text again */
static Value same_kind(VM *vm, Value like, Value items)
{
    if (is_list(like)) return items;
    List *l = AS_LIST(items);
    StrBuf b;
    sb_init(&b);
    for (size_t i = 0; i < l->len; i++) sb_append(&b, AS_TEXT(l->items[i])->s, AS_TEXT(l->items[i])->len);
    Value r = text_new(vm, b.data ? b.data : "", b.len);
    sb_free(&b);
    return r;
}

static Value f_sort(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    Value x = a[0], key = argc > 1 ? a[1] : v_nothing();
    want(vm, at, fn, 1, x, is_list(x) || is_text(x), "list", "text");
    Value items = items_of(vm, x);
    vm_root(vm, items);
    size_t n = AS_LIST(items)->len, rooted = 1;
    Value keys = items;
    if (argc > 1) {                               /* sort by what the function says about each item */
        keys = list_new(vm, n);
        vm_root(vm, keys);
        rooted++;
        for (size_t i = 0; i < n; i++) {
            Value it = AS_LIST(items)->items[i];
            Value k = vm_call(vm, key, &it, 1, at);
            list_push(vm, AS_LIST(keys), k);
        }
    }
    /* a stable merge sort of positions: equal keys keep their order */
    Value idx = list_new(vm, n), tmp = list_new(vm, n);
    vm_root(vm, idx);
    vm_root(vm, tmp);
    rooted += 2;
    for (size_t i = 0; i < n; i++) { list_push(vm, AS_LIST(idx), v_int((int64_t)i)); list_push(vm, AS_LIST(tmp), v_int(0)); }
    Value *I = AS_LIST(idx)->items, *T = AS_LIST(tmp)->items, *K = AS_LIST(keys)->items;
    for (size_t width = 1; width < n; width *= 2) {
        for (size_t lo = 0; lo < n; lo += 2 * width) {
            size_t mid = lo + width < n ? lo + width : n, hi = lo + 2 * width < n ? lo + 2 * width : n;
            size_t i = lo, j = mid, k = lo;
            while (i < mid && j < hi) {
                bool ok;
                Value kj = K[I[j].as.i], ki = K[I[i].as.i];
                int c = vm_order(kj, ki, &ok);
                if (!ok) {
                    rt_begin(vm, "sort_mixed", at);
                    rt_param_cstr(vm, "fn", fn);
                    rt_param_cstr(vm, "a", type_name(ki));
                    rt_param_cstr(vm, "b", type_name(kj));
                    rt_throw(vm);
                }
                if (c < 0) T[k++] = I[j++];
                else T[k++] = I[i++];
            }
            while (i < mid) T[k++] = I[i++];
            while (j < hi) T[k++] = I[j++];
        }
        memcpy(I, T, n * sizeof(Value));
    }
    Value r = list_new(vm, n);
    for (size_t i = 0; i < n; i++) list_push(vm, AS_LIST(r), AS_LIST(items)->items[I[i].as.i]);
    r = same_kind(vm, x, r);
    vm_unroot(vm, rooted);
    return r;
}

static Value f_reverse(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want(vm, at, fn, 1, a[0], is_list(a[0]) || is_text(a[0]), "list", "text");
    Value items = items_of(vm, a[0]);
    List *l = AS_LIST(items);
    for (size_t i = 0, j = l->len; i + 1 < j; i++, j--) {
        Value t = l->items[i];
        l->items[i] = l->items[j - 1];
        l->items[j - 1] = t;
    }
    return same_kind(vm, a[0], items);
}

static Value f_shuffle(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want(vm, at, fn, 1, a[0], is_list(a[0]) || is_text(a[0]), "list", "text");
    Value items = items_of(vm, a[0]);
    List *l = AS_LIST(items);
    for (size_t i = l->len; i-- > 1;) {           /* Fisher–Yates, from the end */
        size_t j = (size_t)randbelow(vm, v_int((int64_t)i + 1)).as.i;
        Value t = l->items[i];
        l->items[i] = l->items[j];
        l->items[j] = t;
    }
    return same_kind(vm, a[0], items);
}

static Value f_unique(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want(vm, at, fn, 1, a[0], is_list(a[0]) || is_text(a[0]), "list", "text");
    Value items = items_of(vm, a[0]);
    List *l = AS_LIST(items);
    Value seen = dict_new(vm);                    /* numbers and texts: by key (1 and 1.0 are one) */
    Value r = list_new(vm, l->len);
    for (size_t i = 0; i < l->len; i++) {
        Value v = l->items[i];
        bool dup = false;
        if (is_num(v) || is_text(v)) {
            if (v.tag == V_FLOAT && isnan(v.as.f)) dup = false;          /* nan is never equal to anything */
            else if (dict_find(vm, AS_DICT(seen), v)) dup = true;
            else dict_set(vm, AS_DICT(seen), v, v_bool(true));
        } else {
            List *rl = AS_LIST(r);
            for (size_t k = 0; k < rl->len && !dup; k++) dup = deep_eq(vm, rl->items[k], v);
        }
        if (!dup) list_push(vm, AS_LIST(r), v);
    }
    return same_kind(vm, a[0], r);
}

static _Noreturn void position_error(VM *vm, const char *key, const Node *at, const char *fn, Value pos, size_t n)
{
    rt_begin(vm, key, at);
    rt_param_cstr(vm, "fn", fn);
    rt_param_val(vm, "pos", pos, false);
    rt_param_long(vm, "n", (long)n);
    rt_param_long(vm, "last", (long)n - 1);
    rt_throw(vm);
}

/* insert(list, position, item): afterwards list[position] is the item; negative counts from the end */
static Value f_insert(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want(vm, at, fn, 1, a[0], is_list(a[0]), "list", NULL);
    want(vm, at, fn, 2, a[1], is_int(a[1]), "number", NULL);
    if (a[0].as.o->frozen) frozen_change(vm, a[0], at);
    List *l = AS_LIST(a[0]);
    size_t n = l->len;
    int64_t p = a[1].tag == V_INT ? a[1].as.i : INT64_MAX;
    if (p < 0) p += (int64_t)n + 1;
    if (a[1].tag != V_INT || p < 0 || p > (int64_t)n) position_error(vm, "insert_range", at, fn, a[1], n);
    Value v = a[2];
    list_push(vm, l, v);                          /* make room, then shift */
    memmove(l->items + p + 1, l->items + p, (n - (size_t)p) * sizeof(Value));
    l->items[p] = v;
    return v_nothing();
}

/* part(x, from, to): from..to, both included, like range; negative counts from the end */
static Value f_part(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want(vm, at, fn, 1, a[0], is_list(a[0]) || is_text(a[0]), "list", "text");
    want(vm, at, fn, 2, a[1], is_int(a[1]), "number", NULL);
    want(vm, at, fn, 3, a[2], is_int(a[2]), "number", NULL);
    Value items = items_of(vm, a[0]);
    List *l = AS_LIST(items);
    int64_t n = (int64_t)l->len;
    int64_t from = a[1].tag == V_INT ? a[1].as.i : INT64_MAX, to = a[2].tag == V_INT ? a[2].as.i : INT64_MAX;
    if (from < 0 && from != INT64_MIN) from += n;
    if (to < 0 && to != INT64_MIN) to += n;
    /* from may be n (an empty part at the end), to may be -1 after counting from the end (empty at the start) */
    if (a[1].tag != V_INT || from < 0 || from > n) position_error(vm, "part_range", at, fn, a[1], (size_t)n);
    if (a[2].tag != V_INT || to < -1 || to >= n) position_error(vm, "part_range", at, fn, a[2], (size_t)n);
    Value r = list_new(vm, 0);
    for (int64_t i = from; i <= to; i++) list_push(vm, AS_LIST(r), l->items[i]);
    return same_kind(vm, a[0], r);
}

/* copy(x): a deep copy — lists, dictionaries and objects all new, shared and self-containing parts too */
typedef struct { Obj *from; Value to; } Copied;
typedef struct { Copied *data; size_t len, cap; } CopyMap;

static Value deep_copy(VM *vm, Value v, CopyMap *seen)
{
    if (!(is_list(v) || is_dict(v) || is_obj(v, O_INSTANCE))) return v;   /* texts and numbers never change */
    for (size_t i = 0; i < seen->len; i++)
        if (seen->data[i].from == v.as.o) return seen->data[i].to;
    Value r;
    if (is_list(v)) r = list_new(vm, AS_LIST(v)->len);
    else if (is_dict(v)) r = dict_new(vm);
    else r = v_obj(instance_new(vm, ((Instance *)v.as.o)->cls));
    VEC_PUSH(*seen, ((Copied){v.as.o, r}));
    if (is_list(v)) {
        List *l = AS_LIST(v);
        for (size_t i = 0; i < l->len; i++) list_push(vm, AS_LIST(r), deep_copy(vm, l->items[i], seen));
    } else if (is_dict(v)) {
        Dict *d = AS_DICT(v);
        for (size_t i = 0; i < d->n; i++)
            if (d->e[i].live) dict_set(vm, AS_DICT(r), d->e[i].key, deep_copy(vm, d->e[i].val, seen));
    } else {
        Scope *f = ((Instance *)v.as.o)->fields;
        Scope *to = ((Instance *)r.as.o)->fields;
        for (size_t i = 0; i < f->n; i++) scope_set(vm, to, f->vars[i].sym, deep_copy(vm, f->vars[i].val, seen));
    }
    return r;
}

/* const NAME = v (1.4, D-067): the value at this moment, forever — a deep copy that nothing can change, so the
 * list it was made from stays free, and the constant can't change behind its back */
static void freeze(Value v)
{
    if (!(is_list(v) || is_dict(v) || is_obj(v, O_INSTANCE)) || v.as.o->frozen) return;
    v.as.o->frozen = true;
    if (is_list(v)) {
        List *l = AS_LIST(v);
        for (size_t i = 0; i < l->len; i++) freeze(l->items[i]);
    } else if (is_dict(v)) {
        Dict *d = AS_DICT(v);
        for (size_t i = 0; i < d->n; i++) if (d->e[i].live) freeze(d->e[i].val);
    } else {
        Scope *f = ((Instance *)v.as.o)->fields;
        for (size_t i = 0; i < f->n; i++) freeze(f->vars[i].val);
    }
}

Value frozen_copy(VM *vm, Value v)
{
    if (!(is_list(v) || is_dict(v) || is_obj(v, O_INSTANCE))) return v;
    CopyMap seen = {0};
    Value r = deep_copy(vm, v, &seen);
    free(seen.data);
    freeze(r);
    return r;
}

static Value f_copy(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc; (void)at; (void)fn;
    CopyMap seen = {0};
    Value r = deep_copy(vm, a[0], &seen);
    free(seen.data);
    return r;
}


/* ====================================================================== Weathergirl 1.1: math
 * Angles are radians — the functions' own language. 90° (a number written with °) is turned into radians
 * once, before the program runs; anything turned while running costs a couple of CPU cycles, and an old
 * sysadmin from the 70s says so (a note, once per line). An exact multiple of a right angle (k·pi/2, as
 * QUEEN writes it, 90° included) gives the exact answer: cos(90°) is 0, not 6e-17; so do the textbook
 * angles of a whole number of degrees: sin(30°) is 0.5, tan(45°) is 1. */

static double num_arg(VM *vm, Value *a, int n, const Node *at, const char *fn)
{
    want(vm, at, fn, n, a[n - 1], is_num(a[n - 1]), "number", NULL);
    double d;
    if (!num_to_double(a[n - 1], &d)) fail(vm, "number_too_big", at);
    return d;
}

static Value checked_float(VM *vm, double d, const Node *at)
{
    if (isinf(d)) fail(vm, "number_too_big", at);
    return v_float(d);
}

Value wg_radians(VM *vm, Value deg, const Node *at)
{
    if (!is_num(deg)) {
        rt_begin(vm, "degrees_need_number", at);
        rt_param_cstr(vm, "type", type_name(deg));
        rt_param_val(vm, "val", deg, true);
        rt_throw(vm);
    }
    double d;
    if (!num_to_double(deg, &d)) fail(vm, "number_too_big", at);
    vm_note(vm, "degrees_cost", at->line, NULL, 0);
    return v_float(d / 180.0 * QUEEN_PI);
}

static Value f_degrees(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc; (void)fn;
    return wg_radians(vm, a[0], at);
}

static Value f_in_degrees(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    return checked_float(vm, num_arg(vm, a, 1, at, fn) / QUEEN_PI * 180.0, at);
}

/* x is a whole number of degrees, the way QUEEN turns them (deg / 180 · pi): then the degrees, 0..359 */
static bool whole_degrees(double x, long *deg)
{
    if (!isfinite(x) || fabs(x) > 1e5) return false;
    double d = nearbyint(x / QUEEN_PI * 180.0);
    if (d / 180.0 * QUEEN_PI != x) return false;
    *deg = (((long)d % 360) + 360) % 360;
    return true;
}

/* sin of a whole number of degrees, 0..359: the textbook values exactly, the rest from the angle folded
 * into 0..90 (smaller angles, smaller rounding) */
static double sin_degrees(long deg)
{
    double sign = deg >= 180 ? -1.0 : 1.0;
    long r = deg % 180;
    if (r > 90) r = 180 - r;
    switch (r) {
    case 0: return 0.0;
    case 30: return sign * 0.5;
    case 45: return sign * 0.70710678118654752440;
    case 60: return sign * 0.86602540378443864676;
    case 90: return sign;
    default: return sign * sin((double)r / 180.0 * QUEEN_PI);
    }
}

static Value trig(VM *vm, Value *a, const Node *at, const char *fn, int which)
{
    double x = num_arg(vm, a, 1, at, fn);
    long deg;
    if (whole_degrees(x, &deg)) {
        if (which == 0) return v_float(sin_degrees(deg));
        if (which == 1) return v_float(sin_degrees((deg + 90) % 360));
        if (deg % 180 == 90) {
            rt_begin(vm, "tan_infinite", at);
            rt_param_cstr(vm, "fn", fn);
            rt_throw(vm);
        }
        long r = deg % 180;                       /* tan repeats every 180° */
        static const struct { long d; double v; } TAN[] = {
            {0, 0.0}, {30, 0.57735026918962576451}, {45, 1.0}, {60, 1.7320508075688772935},
            {120, -1.7320508075688772935}, {135, -1.0}, {150, -0.57735026918962576451}};
        for (size_t i = 0; i < sizeof TAN / sizeof *TAN; i++)
            if (TAN[i].d == r) return v_float(TAN[i].v);
        return v_float(sin_degrees(deg) / sin_degrees((deg + 90) % 360));
    }
    return v_float(which == 0 ? sin(x) : which == 1 ? cos(x) : tan(x));
}

static Value f_sin(VM *vm, Value *a, int argc, const Node *at, const char *fn) { (void)argc; return trig(vm, a, at, fn, 0); }
static Value f_cos(VM *vm, Value *a, int argc, const Node *at, const char *fn) { (void)argc; return trig(vm, a, at, fn, 1); }
static Value f_tan(VM *vm, Value *a, int argc, const Node *at, const char *fn) { (void)argc; return trig(vm, a, at, fn, 2); }

/* angle(dx, dy): which way an arrow from (0, 0) to (dx, dy) points, in radians (atan2); (0, 0) gives 0 */
static Value f_angle(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    double dx = num_arg(vm, a, 1, at, fn), dy = num_arg(vm, a, 2, at, fn);
    return v_float(atan2(dy, dx));
}

static Value f_abs(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want(vm, at, fn, 1, a[0], is_num(a[0]), "number", NULL);
    if (a[0].tag == V_FLOAT) return v_float(fabs(a[0].as.f));
    return int_sign(a[0]) < 0 ? num_binop(vm, B_SUB, v_int(0), a[0], at) : a[0];
}

static Value f_sign(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want(vm, at, fn, 1, a[0], is_num(a[0]), "number", NULL);
    if (a[0].tag == V_FLOAT) {
        double d = a[0].as.f;
        if (isnan(d)) return a[0];
        return v_int(d > 0 ? 1 : d < 0 ? -1 : 0);
    }
    return v_int(int_sign(a[0]));
}

/* an integral double as a QUEEN whole number (any size) */
static Value whole(VM *vm, double d, const Node *at)
{
    if (!isfinite(d)) fail(vm, "number_too_big", at);
    if (fabs(d) < 9.2e18) return v_int((int64_t)d);
    char buf[400];
    snprintf(buf, sizeof buf, "%.0f", d);
    BigInt b;
    bi_init(&b);
    bool bad = false;
    const char *s = buf[0] == '-' ? buf + 1 : buf;
    if (!bi_from_dec(&b, s, strlen(s), &bad)) { bi_free(&b); vm_oom(vm); }
    if (buf[0] == '-' && !bi_neg(&b, &b)) { bi_free(&b); vm_oom(vm); }
    return big_value(vm, &b);
}

static Value f_floor(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want(vm, at, fn, 1, a[0], is_num(a[0]), "number", NULL);
    return is_int(a[0]) ? a[0] : whole(vm, floor(a[0].as.f), at);
}

static Value f_ceil(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want(vm, at, fn, 1, a[0], is_num(a[0]), "number", NULL);
    return is_int(a[0]) ? a[0] : whole(vm, ceil(a[0].as.f), at);
}

/* sqrt: a whole number that is a perfect square gives a whole number (sqrt(16) is 4) */
static double big_log(Value x);

static Value f_sqrt(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    want(vm, at, fn, 1, a[0], is_num(a[0]), "number", NULL);
    Value x = a[0];
    bool negative = x.tag == V_FLOAT ? x.as.f < 0 : int_sign(x) < 0;
    if (negative) {
        rt_begin(vm, "sqrt_negative", at);
        rt_param_cstr(vm, "fn", fn);
        rt_param_val(vm, "x", x, false);
        rt_throw(vm);
    }
    if (x.tag == V_INT) {
        int64_t n = x.as.i;
        int64_t r = (int64_t)sqrtl((long double)n);
        while (r > 0 && r > n / r) r--;
        while ((r + 1) <= n / (r + 1)) r++;
        if (r * r == n) return v_int(r);
    }
    if (is_obj(x, O_BIG)) {                        /* Newton on whole numbers: exact when it's a square */
        const BigInt *n = AS_BIG(x);
        StrBuf dec;
        sb_init(&dec);
        bi_to_dec(n, &dec);
        size_t digits = (dec.len + 1) / 2 + 1;     /* a guess above the root: 10^ceil(len/2) */
        sb_free(&dec);
        BigInt r, q, m, two, next;
        bi_init(&r); bi_init(&q); bi_init(&m); bi_init(&two); bi_init(&next);
        char *ten = malloc(digits + 2);
        ten[0] = '1';
        memset(ten + 1, '0', digits);
        bool bad = false, ok = bi_from_dec(&r, ten, digits + 1, &bad) && bi_set_i64(&two, 2);
        free(ten);
        while (ok) {
            ok = bi_divmod(&q, &m, n, &r) && bi_add(&next, &r, &q) && bi_divmod(&next, &m, &next, &two);
            if (!ok || bi_cmp(&next, &r) >= 0) break;
            ok = bi_copy(&r, &next);
        }
        bool exact = false;
        if (ok) { ok = bi_mul(&q, &r, &r); exact = ok && bi_cmp(&q, n) == 0; }
        Value res = v_nothing();
        if (exact) { res = big_value(vm, &r); bi_init(&r); }
        bi_free(&r); bi_free(&q); bi_free(&m); bi_free(&two); bi_free(&next);
        if (!ok) vm_oom(vm);
        if (exact) return res;
        double f;
        if (!num_to_double(x, &f)) return checked_float(vm, exp(0.5 * big_log(x)), at);   /* beyond a fraction */
    }
    double d;
    if (!num_to_double(x, &d)) fail(vm, "number_too_big", at);
    return v_float(sqrt(d));
}

static Value f_clamp(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    for (int i = 0; i < 3; i++) want(vm, at, fn, i + 1, a[i], is_num(a[i]), "number", NULL);
    bool ok;
    if (vm_order(a[1], a[2], &ok) > 0) {
        rt_begin(vm, "clamp_order", at);
        rt_param_cstr(vm, "fn", fn);
        rt_param_val(vm, "lo", a[1], false);
        rt_param_val(vm, "hi", a[2], false);
        rt_throw(vm);
    }
    if (vm_order(a[0], a[1], &ok) < 0) return a[1];
    if (vm_order(a[0], a[2], &ok) > 0) return a[2];
    return a[0];
}

/* log(x) — natural; log(x, base). Whole powers of a whole base are exact: log(8, 2) is 3, not 2.9999… */
static double big_log(Value x)
{
    double d;
    if (num_to_double(x, &d)) return log(d);
    StrBuf dec;                                     /* beyond a fraction: first digits and how many there are */
    sb_init(&dec);
    bi_to_dec(AS_BIG(x), &dec);
    char m[24] = {0};
    m[0] = dec.data[0];
    m[1] = '.';
    for (size_t i = 1; i < 17 && i < dec.len; i++) m[i + 1] = dec.data[i];
    double r = log(strtod(m, NULL)) + (double)(dec.len - 1) * QUEEN_LN10;
    sb_free(&dec);
    return r;
}

static Value f_log(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    want(vm, at, fn, 1, a[0], is_num(a[0]), "number", NULL);
    bool positive = a[0].tag == V_FLOAT ? a[0].as.f > 0 : int_sign(a[0]) > 0;
    if (!positive) {
        rt_begin(vm, "log_domain", at);
        rt_param_cstr(vm, "fn", fn);
        rt_param_val(vm, "x", a[0], false);
        rt_throw(vm);
    }
    double lx = a[0].tag == V_FLOAT ? log(a[0].as.f) : big_log(a[0]);
    if (argc == 1) return v_float(lx);
    want(vm, at, fn, 2, a[1], is_num(a[1]), "number", NULL);
    double b = a[1].tag == V_FLOAT ? a[1].as.f : 0;
    bool bad_base = a[1].tag == V_FLOAT ? !(b > 0) || b == 1.0 : int_sign(a[1]) <= 0 || (a[1].tag == V_INT && a[1].as.i == 1);
    if (bad_base) {
        rt_begin(vm, "log_base", at);
        rt_param_cstr(vm, "fn", fn);
        rt_param_val(vm, "base", a[1], false);
        rt_throw(vm);
    }
    if (a[0].tag == V_INT && a[1].tag == V_INT && a[1].as.i >= 2) {   /* exact powers stay exact */
        int64_t x = a[0].as.i, base = a[1].as.i, p = 1, k = 0;
        while (p < x && p <= INT64_MAX / base) { p *= base; k++; }
        if (p == x) return v_int(k);
    }
    double lb = a[1].tag == V_FLOAT ? log(b) : big_log(a[1]);
    return v_float(lx / lb);
}


/* ====================================================================== Weathergirl 1.1: time
 * now()  — seconds since the program started (a steady clock: for games and timing);
 * time() — seconds since 1970 (to keep in files, to compare days); time(y, m, d[, h, min, s]) — that moment;
 * date() / date(seconds) — the parts of a moment, local time, keys in the program language;
 * format_time(seconds) — "1:02:05" for timers. */

static struct timespec g_started;

static Value f_now(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)vm; (void)a; (void)argc; (void)at; (void)fn;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return v_float((double)(t.tv_sec - g_started.tv_sec) + (double)(t.tv_nsec - g_started.tv_nsec) / 1e9);
}

static _Noreturn void bad_date(VM *vm, const Node *at, const char *fn, const int64_t *p, int n)
{
    char when[96];
    if (n <= 3) snprintf(when, sizeof when, "%04lld-%02lld-%02lld", (long long)p[0], (long long)p[1], (long long)p[2]);
    else snprintf(when, sizeof when, "%04lld-%02lld-%02lld %02lld:%02lld:%02lld", (long long)p[0], (long long)p[1],
                  (long long)p[2], (long long)p[3], (long long)p[4], (long long)p[5]);
    rt_begin(vm, "bad_date", at);
    rt_param_cstr(vm, "fn", fn);
    rt_param_cstr(vm, "when", when);
    rt_throw(vm);
}

static Value f_time(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    if (argc == 0) {
        struct timespec t;
        clock_gettime(CLOCK_REALTIME, &t);
        return v_float((double)t.tv_sec + (double)t.tv_nsec / 1e9);
    }
    if (argc < 3) {
        rt_begin(vm, "time_args", at);
        rt_param_cstr(vm, "fn", fn);
        rt_throw(vm);
    }
    int64_t p[6] = {0, 1, 1, 0, 0, 0};
    for (int i = 0; i < argc; i++) {
        want(vm, at, fn, i + 1, a[i], a[i].tag == V_INT, "number", NULL);
        p[i] = a[i].as.i;
    }
    static const int64_t LIMIT[6][2] = {{1, 9999}, {1, 12}, {1, 31}, {0, 23}, {0, 59}, {0, 59}};
    for (int i = 0; i < 6; i++)
        if (p[i] < LIMIT[i][0] || p[i] > LIMIT[i][1]) bad_date(vm, at, fn, p, argc);
    struct tm tm = {0};
    tm.tm_year = (int)p[0] - 1900;
    tm.tm_mon = (int)p[1] - 1;
    tm.tm_mday = (int)p[2];
    tm.tm_hour = (int)p[3];
    tm.tm_min = (int)p[4];
    tm.tm_sec = (int)p[5];
    tm.tm_isdst = -1;
    time_t t = mktime(&tm);
    /* mktime quietly moves 31 February to March: a date that moved didn't exist */
    if (tm.tm_year != (int)p[0] - 1900 || tm.tm_mon != (int)p[1] - 1 || tm.tm_mday != (int)p[2])
        bad_date(vm, at, fn, p, argc);
    return v_int((int64_t)t);
}

static Value f_date(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    time_t t;
    if (argc == 0) t = time(NULL);
    else {
        want(vm, at, fn, 1, a[0], is_num(a[0]), "number", NULL);
        double d;
        if (!num_to_double(a[0], &d) || !isfinite(d) || fabs(d) > 2.5e11) {     /* about ±8000 years */
            rt_begin(vm, "date_range", at);
            rt_param_cstr(vm, "fn", fn);
            rt_param_val(vm, "x", a[0], false);
            rt_throw(vm);
        }
        t = (time_t)floor(d);
    }
    struct tm tm;
    if (!localtime_r(&t, &tm)) fail(vm, "number_too_big", at);
    Value r = dict_new(vm);
    struct { const char *key; int v; } parts[] = {
        {"date_year", tm.tm_year + 1900}, {"date_month", tm.tm_mon + 1}, {"date_day", tm.tm_mday},
        {"date_hour", tm.tm_hour}, {"date_minute", tm.tm_min}, {"date_second", tm.tm_sec},
        {"date_weekday", tm.tm_wday == 0 ? 7 : tm.tm_wday}};                    /* Monday 1 … Sunday 7 */
    for (size_t i = 0; i < sizeof parts / sizeof *parts; i++) {
        const char *k = catalog_get("ui", parts[i].key, g_display);
        dict_set(vm, AS_DICT(r), text_new(vm, k, strlen(k)), v_int(parts[i].v));
    }
    return r;
}

/* format_time(seconds): "m:ss", or "h:mm:ss" from an hour on; whole seconds, rounded down */
/* message_language(): the language QUEEN speaks to the human now ("en", "ru") — so a library can too (1.3) */
static Value f_message_language(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)a; (void)argc; (void)at; (void)fn;
    return text_new(vm, LANG_CODES[g_lang], strlen(LANG_CODES[g_lang]));
}

static Value f_format_time(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    double d = num_arg(vm, a, 1, at, fn);
    bool neg = d < 0;
    double s = floor(fabs(d));
    if (s > 9e15) fail(vm, "number_too_big", at);
    long long total = (long long)s, h = total / 3600, m = total / 60 % 60, sec = total % 60;
    char buf[64];
    if (h) snprintf(buf, sizeof buf, "%s%lld:%02lld:%02lld", neg ? "-" : "", h, m, sec);
    else snprintf(buf, sizeof buf, "%s%lld:%02lld", neg && total ? "-" : "", m, sec);
    return text_new(vm, buf, strlen(buf));
}

/* module `files`: files.c */
Value f_read(VM *vm, Value *a, int argc, const Node *at, const char *fn);
Value f_lines(VM *vm, Value *a, int argc, const Node *at, const char *fn);
Value f_write(VM *vm, Value *a, int argc, const Node *at, const char *fn);
Value f_append(VM *vm, Value *a, int argc, const Node *at, const char *fn);
Value f_exists(VM *vm, Value *a, int argc, const Node *at, const char *fn);
Value f_full_path(VM *vm, Value *a, int argc, const Node *at, const char *fn);
Value f_delete(VM *vm, Value *a, int argc, const Node *at, const char *fn);
Value f_save(VM *vm, Value *a, int argc, const Node *at, const char *fn);
Value f_load(VM *vm, Value *a, int argc, const Node *at, const char *fn);

const BuiltinDef WEATHERGIRL[] = {
    {"length", f_length, 1, 1, NULL}, {"split", f_split, 1, 2, NULL}, {"join", f_join, 1, 2, NULL},
    {"number", f_number, 1, 2, NULL}, {"text", f_text, 1, 2, NULL}, {"random", f_random, 0, 2, NULL},
    {"push", f_push, 2, 2, NULL}, {"remove", f_remove, 2, 2, NULL}, {"range", f_range, 1, 2, NULL},
    {"round", f_round, 1, 2, NULL}, {"type", f_type, 1, 1, NULL}, {"wait", f_wait, 1, 1, NULL},
    {"min", f_min, 1, 99, NULL}, {"max", f_max, 1, 99, NULL}, {"sum", f_sum, 1, 1, NULL},
    {"keys", f_keys, 1, 1, NULL}, {"values", f_values, 1, 1, NULL}, {"get", f_get, 2, 3, NULL},
    {"read", f_read, 1, 1, "files"}, {"lines", f_lines, 1, 1, "files"},
    {"write", f_write, 2, 2, "files"}, {"append", f_append, 2, 2, "files"},
    {"exists", f_exists, 1, 1, "files"}, {"delete", f_delete, 1, 1, "files"},
    {"save", f_save, 2, 2, "files"}, {"load", f_load, 1, 2, "files"},
    /* ---- Weathergirl 1.1: hidden when QUEEN_LEVEL=1.0 (the differential tests against the prototype) */
    {"upper", f_upper, 1, 1, NULL}, {"lower", f_lower, 1, 1, NULL}, {"trim", f_trim, 1, 1, NULL},
    {"replace", f_replace, 3, 3, NULL}, {"starts", f_starts, 2, 2, NULL}, {"ends", f_ends, 2, 2, NULL},
    {"find", f_find, 2, 2, NULL}, {"count", f_count, 2, 2, NULL},
    {"pad", f_pad, 2, 2, NULL}, {"pad_left", f_pad_left, 2, 2, NULL},
    {"sort", f_sort, 1, 2, NULL}, {"reverse", f_reverse, 1, 1, NULL}, {"shuffle", f_shuffle, 1, 1, NULL},
    {"unique", f_unique, 1, 1, NULL}, {"insert", f_insert, 3, 3, NULL}, {"part", f_part, 3, 3, NULL},
    {"copy", f_copy, 1, 1, NULL},
    {"abs", f_abs, 1, 1, NULL}, {"sign", f_sign, 1, 1, NULL}, {"sqrt", f_sqrt, 1, 1, NULL},
    {"floor", f_floor, 1, 1, NULL}, {"ceil", f_ceil, 1, 1, NULL}, {"clamp", f_clamp, 3, 3, NULL},
    {"log", f_log, 1, 2, NULL}, {"sin", f_sin, 1, 1, NULL}, {"cos", f_cos, 1, 1, NULL},
    {"tan", f_tan, 1, 1, NULL}, {"angle", f_angle, 2, 2, NULL}, {"degrees", f_degrees, 1, 1, NULL},
    {"in_degrees", f_in_degrees, 1, 1, NULL},
    {"now", f_now, 0, 0, NULL}, {"time", f_time, 0, 6, NULL}, {"date", f_date, 0, 1, NULL},
    {"format_time", f_format_time, 1, 1, NULL},
    /* ---- 1.3 */
    {"full_path", f_full_path, 1, 1, "files"},
    {"message_language", f_message_language, 0, 0, NULL},
};
#define FIRST_1_1 "upper"     /* the first function of Weathergirl 1.1 in the table above */
const int WEATHERGIRL_COUNT = (int)(sizeof WEATHERGIRL / sizeof WEATHERGIRL[0]);

static bool same_module(const char *a, const char *b) { return a == b || (a && b && !strcmp(a, b)); }

/* QUEEN_LEVEL=1.0: only what Weathergirl had in 1.0 */
static int level_count(void)
{
    const char *lv = getenv("QUEEN_LEVEL");
    if (!lv || strcmp(lv, "1.0")) return WEATHERGIRL_COUNT;
    for (int i = 0; i < WEATHERGIRL_COUNT; i++)
        if (!strcmp(WEATHERGIRL[i].name, FIRST_1_1)) return i;
    return WEATHERGIRL_COUNT;
}

void weathergirl_install(VM *vm, Scope *s, const char *module)
{
    int count = level_count();
    if (!module) clock_gettime(CLOCK_MONOTONIC, &g_started);   /* now() counts from here */
    if (!module && count == WEATHERGIRL_COUNT) {              /* constants (1.1): pi */
        scope_set(vm, s, sym_intern(vm, "pi", 2), v_float(QUEEN_PI));
        for (size_t k = 0; k < maps_alias_count(); k++) {
            const char *alias, *canon;
            maps_alias_at(k, &alias, &canon);
            if (!strcmp(canon, "pi")) scope_set(vm, s, sym_intern(vm, alias, strlen(alias)), v_float(QUEEN_PI));
        }
    }
    for (int i = 0; i < count; i++) {
        if (!same_module(WEATHERGIRL[i].module, module)) continue;
        Builtin *b = (Builtin *)vm_new_obj(vm, O_BUILTIN, sizeof(Builtin));
        b->id = i;
        scope_set(vm, s, sym_intern(vm, WEATHERGIRL[i].name, strlen(WEATHERGIRL[i].name)), v_obj(b));
        for (size_t k = 0; k < maps_alias_count(); k++) {
            const char *alias, *canon;
            maps_alias_at(k, &alias, &canon);
            if (!strcmp(canon, WEATHERGIRL[i].name)) scope_set(vm, s, sym_intern(vm, alias, strlen(alias)), v_obj(b));
        }
    }
}

const char *module_of_name(const char *name, size_t n)
{
    const char *canon = maps_alias_canon(name, n);
    char buf[64];
    if (!canon) {
        if (n >= sizeof buf) return NULL;
        memcpy(buf, name, n);
        buf[n] = '\0';
        canon = buf;
    }
    for (int i = 0; i < WEATHERGIRL_COUNT; i++)
        if (!strcmp(WEATHERGIRL[i].name, canon)) return WEATHERGIRL[i].module;
    return NULL;
}
