/* How values look to humans (values.fmt), equality (values.deep_eq), type names, and identity's
 * magnifying glass (identity.inspect). Ports of the reference, line by line. */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "numfmt.h"
#include "vm.h"

/* ====================================================================== type names */

const char *type_key(Value v)
{
    switch (v.tag) {
    case V_NOTHING: return "nothing";
    case V_BOOL: return "bool";
    case V_INT: case V_FLOAT: return "number";
    default: break;
    }
    switch ((ObjType)v.as.o->type) {
    case O_BIG: return "number";
    case O_TEXT: return "text";
    case O_LIST: return "list";
    case O_DICT: return "dict";
    default: return "func";
    }
}

const char *type_name_in(Value v, int lang)
{
    const char *s = catalog_get("type", type_key(v), lang);
    return s ? s : type_key(v);
}

const char *type_name(Value v) { return type_name_in(v, g_lang); }

/* ====================================================================== numbers */

void fmt_number(VM *vm, StrBuf *out, Value v)
{
    if (v.tag != V_FLOAT) { int_to_dec(vm, v, out); return; }
    double d = v.as.f;
    if (isnan(d)) { sb_append_cstr(out, "NaN"); return; }
    if (isinf(d)) { sb_append_cstr(out, d > 0 ? "∞" : "-∞"); return; }
    if (floor(d) == d && fabs(d) < 1e16) {          /* str(int(v)) */
        char buf[32];
        int n = snprintf(buf, sizeof buf, "%lld", (long long)d);
        sb_append(out, buf, (size_t)n);
        return;
    }
    if (!fmt_double_repr(d, out)) vm_oom(vm);
}

/* ====================================================================== fmt */

typedef struct Seen { const Obj *o; const struct Seen *up; } Seen;

static bool seen_has(const Seen *s, const Obj *o)
{
    for (; s; s = s->up) if (s->o == o) return true;
    return false;
}

static void fmt_rec(VM *vm, StrBuf *out, Value v, bool nested, int depth, const Seen *seen)
{
    Seen here;
    if (is_list(v) || is_dict(v)) {
        if (seen_has(seen, v.as.o)) { sb_append_cstr(out, is_list(v) ? "[...]" : "{...}"); return; }
        here.o = v.as.o;
        here.up = seen;
        seen = &here;
    }
    if (depth > 100) { sb_append_cstr(out, "[...]"); return; }
    switch (v.tag) {
    case V_NOTHING: sb_append_cstr(out, maps_word_for("nothing", g_display)); return;
    case V_BOOL: sb_append_cstr(out, maps_word_for(v.as.b ? "true" : "false", g_display)); return;
    case V_INT: case V_FLOAT: fmt_number(vm, out, v); return;
    default: break;
    }
    switch ((ObjType)v.as.o->type) {
    case O_BIG: fmt_number(vm, out, v); return;
    case O_TEXT:
        if (nested) sb_append_char(out, '"');
        sb_append(out, AS_TEXT(v)->s, AS_TEXT(v)->len);
        if (nested) sb_append_char(out, '"');
        return;
    case O_LIST: {
        List *l = AS_LIST(v);
        sb_append_char(out, '[');
        for (size_t i = 0; i < l->len; i++) {
            if (i) sb_append_cstr(out, ", ");
            fmt_rec(vm, out, l->items[i], true, depth + 1, seen);
        }
        sb_append_char(out, ']');
        return;
    }
    case O_DICT: {
        Dict *d = AS_DICT(v);
        sb_append_char(out, '{');
        bool first = true;
        for (size_t i = 0; i < d->n; i++) {
            if (!d->e[i].live) continue;
            if (!first) sb_append_cstr(out, ", ");
            first = false;
            fmt_rec(vm, out, d->e[i].key, true, 0, NULL);
            sb_append_cstr(out, ": ");
            fmt_rec(vm, out, d->e[i].val, true, depth + 1, seen);
        }
        sb_append_char(out, '}');
        return;
    }
    case O_FUNC: {
        Func *f = (Func *)v.as.o;
        sb_append_char(out, '<');
        sb_append_cstr(out, catalog_get("type", "func", g_display));
        sb_append_char(out, ' ');
        sb_append_cstr(out, sym_name(vm, f->p->name_sym));
        sb_append_char(out, '(');
        for (int i = 0; i < f->p->nparams; i++) {
            if (i) sb_append_cstr(out, ", ");
            sb_append_cstr(out, sym_name(vm, f->p->params[i]));
        }
        sb_append_cstr(out, ")>");
        return;
    }
    case O_BUILTIN: {
        const BuiltinDef *b = &WEATHERGIRL[((Builtin *)v.as.o)->id];
        sb_append_char(out, '<');
        sb_append_cstr(out, catalog_get("type", "func", g_display));
        sb_append_char(out, ' ');
        sb_append_cstr(out, maps_word_for(b->name, g_display));
        sb_append_cstr(out, " — Weathergirl>");
        return;
    }
    default:
        sb_append_cstr(out, "<?>");
        return;
    }
}

void fmt_value(VM *vm, StrBuf *out, Value v, bool nested) { fmt_rec(vm, out, v, nested, 0, NULL); }

/* ====================================================================== equality */

typedef struct Pair { const Obj *a, *b; const struct Pair *up; } Pair;

#define EQ_MAX_DEPTH 20000

/* the reference hits Python's recursion limit here (deep-recursion parity is a known limitation) */
static _Noreturn void eq_too_deep(VM *vm) { rt_recursion(vm); }

static bool eq_rec(VM *vm, Value a, Value b, const Pair *seen, int depth)
{
    if (a.tag == V_OBJ && b.tag == V_OBJ && a.as.o == b.as.o) return true;     /* a is b */
    const char *ka = type_key(a), *kb = type_key(b);
    if (strcmp(ka, kb) != 0) return false;
    if (depth > EQ_MAX_DEPTH) eq_too_deep(vm);
    Pair here;
    if (is_list(a) || is_dict(a)) {
        for (const Pair *p = seen; p; p = p->up)
            if (p->a == a.as.o && p->b == b.as.o) return true;   /* cycles are equal so far */
        here = (Pair){a.as.o, b.as.o, seen};
        seen = &here;
    }
    switch (a.tag) {
    case V_NOTHING: return true;
    case V_BOOL: return a.as.b == b.as.b;
    case V_INT: case V_FLOAT: return num_eq(a, b);
    default: break;
    }
    switch ((ObjType)a.as.o->type) {
    case O_BIG: return num_eq(a, b);
    case O_TEXT:
        if (b.tag != V_OBJ) return false;
        return AS_TEXT(a)->len == AS_TEXT(b)->len && memcmp(AS_TEXT(a)->s, AS_TEXT(b)->s, AS_TEXT(a)->len) == 0;
    case O_LIST: {
        List *x = AS_LIST(a), *y = AS_LIST(b);
        if (x->len != y->len) return false;
        for (size_t i = 0; i < x->len && i < y->len; i++)
            if (!eq_rec(vm, x->items[i], y->items[i], seen, depth + 1)) return false;
        return true;
    }
    case O_DICT: {
        Dict *x = AS_DICT(a), *y = AS_DICT(b);
        if (x->live != y->live) return false;
        for (size_t i = 0; i < x->n; i++)                 /* a.keys() == b.keys() */
            if (x->e[i].live && !dict_find(vm, y, x->e[i].key)) return false;
        for (size_t i = 0; i < x->n; i++) {
            if (!x->e[i].live) continue;
            DictEntry *o = dict_find(vm, y, x->e[i].key);
            if (!o) return false;                         /* changed under our feet: can't happen */
            if (!eq_rec(vm, x->e[i].val, o->val, seen, depth + 1)) return false;
        }
        return true;
    }
    default:
        return a.as.o == b.as.o;                          /* functions: only themselves */
    }
}

bool deep_eq(VM *vm, Value a, Value b) { return eq_rec(vm, a, b, NULL, 0); }

/* ====================================================================== inspect (identity.py) */

static void line(StrBuf *out) { sb_append_cstr(out, "\n   "); }

static void append_bits(StrBuf *out, const unsigned char *b, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (i) sb_append_char(out, ' ');
        for (int k = 7; k >= 0; k--) sb_append_char(out, (char)('0' + ((b[i] >> k) & 1)));
    }
}

static void appendf(StrBuf *out, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void appendf(StrBuf *out, const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n > 0) sb_append(out, buf, (size_t)n < sizeof buf ? (size_t)n : sizeof buf - 1);
}

/* format(v, "b") */
static void int_binary(VM *vm, Value v, StrBuf *out)
{
    if (int_sign(v) < 0) sb_append_char(out, '-');
    if (v.tag == V_INT) {
        uint64_t m = v.as.i < 0 ? (uint64_t)0 - (uint64_t)v.as.i : (uint64_t)v.as.i;
        if (!m) { sb_append_char(out, '0'); return; }
        int top = 63 - __builtin_clzll(m);
        for (int k = top; k >= 0; k--) sb_append_char(out, (char)('0' + ((m >> k) & 1)));
        return;
    }
    const BigInt *b = AS_BIG(v);
    size_t bits = bi_bitlen(b);
    (void)vm;
    for (size_t k = bits; k-- > 0;) sb_append_char(out, (char)('0' + ((b->d[k / 32] >> (k % 32)) & 1)));
}

/* str(Decimal(d)) — the exact value of a double. Sets *sci when Decimal would use exponent form. */
static void exact_decimal(VM *vm, double d, StrBuf *out, bool *sci)
{
    *sci = false;
    if (signbit(d)) sb_append_char(out, '-');
    double a = fabs(d);
    if (a == 0) { sb_append_char(out, '0'); return; }
    int e;
    double m = frexp(a, &e);
    int64_t mant = (int64_t)ldexp(m, 53);
    int ex = e - 53;
    while (ex < 0 && !(mant & 1)) { mant >>= 1; ex++; }
    BigInt coeff, t, p;
    bi_init(&coeff); bi_init(&t); bi_init(&p);
    bool ok = bi_set_i64(&coeff, mant);
    if (ok && ex > 0) ok = bi_set_i64(&t, 2) && bi_pow(&p, &t, (uint64_t)ex) && bi_mul(&coeff, &coeff, &p);
    if (ok && ex < 0) ok = bi_set_i64(&t, 5) && bi_pow(&p, &t, (uint64_t)-ex) && bi_mul(&coeff, &coeff, &p);
    StrBuf digits;
    sb_init(&digits);
    if (ok) ok = bi_to_dec(&coeff, &digits);
    bi_free(&coeff); bi_free(&t); bi_free(&p);
    if (!ok) { sb_free(&digits); vm_oom(vm); }
    long k = ex < 0 ? -ex : 0;                 /* exponent of the Decimal is -k */
    long lead = (long)digits.len - k;          /* leftdigits */
    if (lead <= -6) { *sci = true; sb_free(&digits); return; }
    if (k == 0) sb_append(out, digits.data, digits.len);
    else if (lead <= 0) {
        sb_append_cstr(out, "0.");
        for (long i = 0; i < -lead; i++) sb_append_char(out, '0');
        sb_append(out, digits.data, digits.len);
    } else {
        sb_append(out, digits.data, (size_t)lead);
        sb_append_char(out, '.');
        sb_append(out, digits.data + lead, digits.len - (size_t)lead);
    }
    sb_free(&digits);
}

void inspect_value(VM *vm, StrBuf *out, Value v)
{
    bool ru = g_lang == LANG_RU;
    sb_append_cstr(out, ru ? "🔍 лупа: " : "🔍 inspect: ");
    fmt_value(vm, out, v, true);

    if (v.tag == V_NOTHING) {
        line(out);
        sb_append_cstr(out, ru ? "ничего — это пустота. Не ноль и не пустой текст, а отсутствие значения."
                               : "nothing — emptiness. Not zero, not empty text: the absence of a value.");
    } else if (v.tag == V_BOOL) {
        line(out);
        if (ru) appendf(out, "тип: %s. Внутри это просто %d — один бит смысла, хотя занимает целый байт.", type_name(v), v.as.b);
        else appendf(out, "type: %s. Inside it's just %d — one bit of meaning in a whole byte.", type_name(v), v.as.b);
    } else if (is_int(v)) {
        line(out);
        appendf(out, ru ? "тип: %s (целое)" : "type: %s (whole)", type_name(v));
        line(out);
        sb_append_cstr(out, ru ? "в двоичной записи: " : "in binary: ");
        int_binary(vm, v, out);
        line(out);
        if (v.tag == V_INT) {
            sb_append_cstr(out, ru ? "в памяти (8 байт, младший байт первым): " : "in memory (8 bytes, little-endian): ");
            uint64_t u = (uint64_t)v.as.i;
            for (int i = 0; i < 8; i++) appendf(out, i ? " %02x" : "%02x", (unsigned)((u >> (8 * i)) & 0xff));
        } else {
            sb_append_cstr(out, ru ? "число больше 64 бит — хранится как длинное, без ограничений"
                                   : "bigger than 64 bits — stored as an unlimited big number");
        }
    } else if (v.tag == V_FLOAT) {
        double d = v.as.f;
        uint64_t bits;
        memcpy(&bits, &d, sizeof bits);
        line(out);
        appendf(out, ru ? "тип: %s (дробное, IEEE 754, 8 байт)" : "type: %s (fractional, IEEE 754, 8 bytes)", type_name(v));
        line(out);
        sb_append_cstr(out, ru ? "знак | порядок | мантисса: " : "sign | exponent | mantissa: ");
        for (int k = 63; k >= 0; k--) {
            sb_append_char(out, (char)('0' + ((bits >> k) & 1)));
            if (k == 63 || k == 52) sb_append_cstr(out, " | ");
        }
        StrBuf exact, rep;
        sb_init(&exact);
        sb_init(&rep);
        bool sci;
        exact_decimal(vm, d, &exact, &sci);
        fmt_double_repr(d, &rep);
        bool differ = exact.len != rep.len || memcmp(sb_cstr(&exact), sb_cstr(&rep), exact.len) != 0;
        if (differ && !sci) {
            line(out);
            sb_append_cstr(out, ru ? "на самом деле в памяти лежит: " : "what's really stored: ");
            sb_append(out, exact.data, exact.len > 30 ? 30 : exact.len);
            if (exact.len > 30) sb_append_cstr(out, "…");
            line(out);
            sb_append_cstr(out, ru ? "(дробные числа хранятся в двоичном виде, поэтому почти всегда чуть-чуть неточны)"
                                   : "(fractions are stored in binary, so they're almost always slightly off)");
        }
        sb_free(&exact);
        sb_free(&rep);
    } else if (is_text(v)) {
        Text *t = AS_TEXT(v);
        line(out);
        if (ru) appendf(out, "тип: %s, символов: %zu, байт в UTF-8: %zu", type_name(v), t->nchars, t->len);
        else appendf(out, "type: %s, characters: %zu, UTF-8 bytes: %zu", type_name(v), t->nchars, t->len);
        size_t off = 0;
        for (size_t i = 0; i < 12 && off < t->len; i++) {
            uint32_t cp;
            int k = utf8_decode(t->s + off, t->len - off, &cp);
            if (k <= 0) break;
            line(out);
            if (cp == ' ') sb_append_cstr(out, ru ? "пробел" : "space");
            else if (cp == '\n') sb_append_cstr(out, ru ? "перенос строки" : "newline");
            else if (cp == '\t') sb_append_cstr(out, ru ? "таб" : "tab");
            else { sb_append_char(out, '\''); sb_append(out, t->s + off, (size_t)k); sb_append_char(out, '\''); }
            appendf(out, " → %s %u → %s ", ru ? "код" : "code", (unsigned)cp, ru ? "байты" : "bytes");
            append_bits(out, (const unsigned char *)t->s + off, (size_t)k);
            off += (size_t)k;
        }
        if (t->nchars > 12) {
            line(out);
            if (ru) appendf(out, "... и ещё %zu символов", t->nchars - 12);
            else appendf(out, "... and %zu more characters", t->nchars - 12);
        }
        if (!t->nchars) { line(out); sb_append_cstr(out, ru ? "пустой текст — ноль символов" : "empty text — zero characters"); }
    } else if (is_list(v)) {
        List *l = AS_LIST(v);
        line(out);
        if (ru) appendf(out, "тип: %s, элементов: %zu", type_name(v), l->len);
        else appendf(out, "type: %s, items: %zu", type_name(v), l->len);
        for (size_t i = 0; i < l->len && i < 20; i++) {
            line(out);
            appendf(out, "[%zu] = ", i);
            fmt_value(vm, out, l->items[i], true);
            appendf(out, "  (%s)", type_name(l->items[i]));
        }
        if (l->len > 20) {
            line(out);
            if (ru) appendf(out, "... и ещё %zu", l->len - 20);
            else appendf(out, "... and %zu more", l->len - 20);
        }
    } else if (is_dict(v)) {
        Dict *d = AS_DICT(v);
        line(out);
        if (ru) appendf(out, "тип: %s, ключей: %zu", type_name(v), d->live);
        else appendf(out, "type: %s, keys: %zu", type_name(v), d->live);
        size_t shown = 0;
        for (size_t i = 0; i < d->n; i++) {
            if (!d->e[i].live) continue;
            if (shown == 20) {
                line(out);
                if (ru) appendf(out, "... и ещё %zu", d->live - 20);
                else appendf(out, "... and %zu more", d->live - 20);
                break;
            }
            line(out);
            fmt_value(vm, out, d->e[i].key, true);
            sb_append_cstr(out, " → ");
            fmt_value(vm, out, d->e[i].val, true);
            appendf(out, "  (%s)", type_name(d->e[i].val));
            shown++;
        }
    } else if (is_obj(v, O_FUNC)) {
        Func *f = (Func *)v.as.o;
        StrBuf ps;
        sb_init(&ps);
        for (int i = 0; i < f->p->nparams; i++) {
            if (i) sb_append_cstr(&ps, ", ");
            sb_append_cstr(&ps, sym_name(vm, f->p->params[i]));
        }
        line(out);                              /* names can be long: no fixed-size formatting here */
        sb_append_cstr(out, ru ? "твоя функция «" : "your function '");
        sb_append_cstr(out, sym_name(vm, f->p->name_sym));
        sb_append_cstr(out, ru ? "», параметры: " : "', parameters: ");
        if (ps.len) sb_append(out, ps.data, ps.len);
        else sb_append_cstr(out, ru ? "нет" : "none");
        appendf(out, ru ? ", команд внутри: %zu" : ", commands inside: %zu", f->p->nstmts);
        sb_free(&ps);
    } else if (is_obj(v, O_BUILTIN)) {
        line(out);
        sb_append_cstr(out, ru ? "встроенная функция из Weathergirl" : "built-in function from Weathergirl");
    }
}
