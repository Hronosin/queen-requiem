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
    case O_GAME: return "game";
    case O_TACTIC: return "tactic";
    case O_CLASS: return "class";
    case O_INSTANCE: return "object";
    case O_POINTER: return "pointer";
    case O_MODULE: return ((const Module *)v.as.o)->lib ? "library" : "file";
    default: return "func";
    }
}

const char *type_name_in(Value v, int lang)
{
    if (is_obj(v, O_INSTANCE)) return ((Instance *)v.as.o)->cls->cname;   /* an object's type is its class */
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
    if (is_list(v) || is_dict(v) || is_obj(v, O_INSTANCE)) {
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
    case O_INSTANCE: {
        Instance *o = (Instance *)v.as.o;
        sb_append(out, o->cls->name.s, o->cls->name.n);
        sb_append_char(out, '{');
        for (size_t i = 0; i < o->fields->n; i++) {
            if (i) sb_append_cstr(out, ", ");
            sb_append_cstr(out, sym_name(vm, o->fields->vars[i].sym));
            sb_append_cstr(out, ": ");
            fmt_rec(vm, out, o->fields->vars[i].val, true, depth + 1, seen);
        }
        sb_append_char(out, '}');
        return;
    }
    case O_CLASS:
        sb_append_char(out, '<');
        sb_append_cstr(out, catalog_get("type", "class", g_display));
        sb_append_char(out, ' ');
        sb_append(out, ((ClassV *)v.as.o)->name.s, ((ClassV *)v.as.o)->name.n);
        sb_append_char(out, '>');
        return;
    case O_POINTER:
        ptr_fmt(vm, out, (Pointer *)v.as.o);
        return;
    case O_MODULE: {
        const Module *m = (const Module *)v.as.o;
        sb_append_char(out, '<');
        sb_append_cstr(out, catalog_get("type", m->lib ? "library" : "file", g_display));
        sb_append_char(out, ' ');
        sb_append_cstr(out, m->lib ? sym_name(vm, m->lib_sym) : vm->files.data[m->file].name);
        if (m->redo && m->ver >= 0) {                /* <library raylib.redo, 5.5> */
            sb_append_cstr(out, ", ");
            sb_append(out, m->redo->l1.data[m->ver]->s1.s, m->redo->l1.data[m->ver]->s1.n);
        }
        sb_append_char(out, '>');
        return;
    }
    case O_CSTRUCT: {                                /* <struct Vector2 — C, raylib.redo> */
        const CMaker *mk = (const CMaker *)v.as.o;
        const Node *d = vm->cstructs.data[mk->sidx].decl;
        sb_append_char(out, '<');
        sb_append_cstr(out, catalog_get("type", "struct", g_display));
        sb_append_char(out, ' ');
        sb_append(out, d->s1.s, d->s1.n);
        sb_append_cstr(out, " — C, ");
        sb_append_cstr(out, sym_name(vm, mk->lib_sym));
        sb_append_char(out, '>');
        return;
    }
    case O_CFUNC: {                                  /* <func double cos(double x) — C, libm.so.6> */
        const CFunc *f = (const CFunc *)v.as.o;
        const Node *d = f->decl;
        sb_append_char(out, '<');
        sb_append_cstr(out, catalog_get("type", "func", g_display));
        sb_append_char(out, ' ');
        sb_append(out, d->s2.s, d->s2.n);
        if (d->s2.n && d->s2.s[d->s2.n - 1] != '*') sb_append_char(out, ' ');
        sb_append(out, d->s1.s, d->s1.n);
        sb_append_char(out, '(');
        for (size_t i = 0; i < d->l1.len; i++) {
            const Node *pn = d->l1.data[i];
            if (i) sb_append_cstr(out, ", ");
            sb_append(out, pn->s2.s, pn->s2.n);
            if (pn->s1.n) {
                if (pn->s2.s[pn->s2.n - 1] != '*') sb_append_char(out, ' ');
                sb_append(out, pn->s1.s, pn->s1.n);
            }
        }
        sb_append_cstr(out, ") — C, ");
        sb_append_cstr(out, sym_name(vm, f->lib_sym));
        sb_append_char(out, '>');
        return;
    }
    case O_BOUND: {
        Bound *b = (Bound *)v.as.o;
        sb_append_char(out, '<');
        sb_append_cstr(out, catalog_get("type", "func", g_display));
        sb_append_char(out, ' ');
        sb_append(out, b->owner->name.s, b->owner->name.n);
        sb_append_char(out, '.');
        sb_append_cstr(out, sym_name(vm, b->fn->p->name_sym));
        sb_append_char(out, '(');
        for (int i = 0; i < b->fn->p->nparams; i++) {
            if (i) sb_append_cstr(out, ", ");
            sb_append_cstr(out, sym_name(vm, b->fn->p->params[i]));
        }
        sb_append_cstr(out, ")>");
        return;
    }
    case O_GAME: {
        Game *g = (Game *)v.as.o;
        sb_append_char(out, '<');
        sb_append_cstr(out, catalog_get("type", "game", g_display));
        sb_append_char(out, ' ');
        sb_append(out, g->name.s, g->name.n);
        sb_append_cstr(out, ": ");
        int win = 0;
        for (int i = 0; i < g->nmoves && !win; i++) if (g->moves[i].status == MOVE_OK) win = g->moves[i].n;
        if (g->won) {
            sb_append_cstr(out, "✓ ");
            sb_append_cstr(out, maps_word_for("move", g_display));
            char num[16];
            snprintf(num, sizeof num, " %d", win);
            sb_append_cstr(out, num);
        } else {
            sb_append_cstr(out, "✗ ");
            sb_append_cstr(out, catalog_get("ui", "game_lost", g_display));
        }
        sb_append_char(out, '>');
        return;
    }
    case O_TACTIC: {
        Tactic *t = (Tactic *)v.as.o;
        sb_append_char(out, '<');
        sb_append_cstr(out, catalog_get("type", "tactic", g_display));
        sb_append_char(out, ' ');
        sb_append(out, t->name.s, t->name.n);
        sb_append_cstr(out, ": ");
        sb_append_cstr(out, catalog_get("ui", t->active ? "on_short" : "off_short", g_display));
        char num[32];
        snprintf(num, sizeof num, ", %d × ", t->nrules);
        sb_append_cstr(out, num);
        sb_append_cstr(out, maps_word_for("when", g_display));
        sb_append_char(out, '>');
        return;
    }
    default:
        sb_append_cstr(out, "<?>");
        return;
    }
}

/* identity.review_lines: one line per move (+ the way out), each starting with "\n" + indent */
void review_lines(VM *vm, Game *g, StrBuf *out, const char *indent)
{
    (void)vm;
    for (int i = 0; i < g->nmoves; i++) {
        MoveRec *m = &g->moves[i];
        sb_append_char(out, '\n');
        sb_append_cstr(out, indent);
        fill(out, catalog_get("ui", "move_word", g_lang), NULL, 0);
        char buf[64];
        snprintf(buf, sizeof buf, " %d (", m->n);
        sb_append_cstr(out, buf);
        fill(out, catalog_get("ui", "line_word", g_lang), NULL, 0);
        snprintf(buf, sizeof buf, " %d): ", m->line);
        sb_append_cstr(out, buf);
        const char *st = m->status == MOVE_OK ? "move_ok" : m->status == MOVE_LOST ? "move_lost" : "move_unplayed";
        fill(out, catalog_get("ui", st, g_lang), NULL, 0);
        if (is_text(m->reason) && AS_TEXT(m->reason)->len) {
            sb_append_cstr(out, " — ");
            sb_append(out, AS_TEXT(m->reason)->s, AS_TEXT(m->reason)->len);
        }
    }
    if (g->fallback) {
        sb_append_char(out, '\n');
        sb_append_cstr(out, indent);
        fill(out, catalog_get("ui", "fallback_played", g_lang), NULL, 0);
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
    case O_POINTER: return ptr_same(vm, (Pointer *)a.as.o, (Pointer *)b.as.o);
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

/* "Mage ← Unit" */
static void chain(StrBuf *out, ClassV *c)
{
    for (ClassV *k = c; k; k = k->parent) {
        if (k != c) sb_append_cstr(out, " ← ");
        sb_append(out, k->name.s, k->name.n);
    }
}

/* identity._methods: visible methods, most derived first; overridden ones hidden; "← Owner" when inherited */
static void visible_methods(VM *vm, StrBuf *out, ClassV *cls)
{
    int seen[512], nseen = 0;
    bool first = true;
    for (ClassV *c = cls; c; c = c->parent)
        for (int i = 0; i < c->nmethods; i++) {
            int s = c->methods[i].sym;
            bool dup = false;
            for (int k = 0; k < nseen && !dup; k++) dup = seen[k] == s;
            if (dup) continue;
            if (nseen < 512) seen[nseen++] = s;
            if (!first) sb_append_cstr(out, ", ");
            first = false;
            sb_append_cstr(out, sym_name(vm, s));
            sb_append_char(out, '(');
            Proto *p = c->methods[i].fn->p;
            for (int k = 0; k < p->nparams; k++) {
                if (k) sb_append_cstr(out, ", ");
                sb_append_cstr(out, sym_name(vm, p->params[k]));
            }
            sb_append_char(out, ')');
            if (c != cls) { sb_append_cstr(out, " ← "); sb_append(out, c->name.s, c->name.n); }
        }
}

/* One line of the magnifying glass: "\n   " + the [inspect] text of the message language, filled in.
 * Parameters are pairs of name and C text. */
#define INS_MAX 4
static void ins(StrBuf *out, const char *key, int np, const char *const *names, StrBuf *vals)
{
    Param p[INS_MAX];
    for (int i = 0; i < np; i++) p[i] = (Param){names[i], sb_cstr(&vals[i]), vals[i].len};
    sb_append_cstr(out, "\n   ");
    const char *t = catalog_get("inspect", key, g_lang);
    fill(out, t ? t : key, p, np);
}

void inspect_value(VM *vm, StrBuf *out, Value v)
{
    StrBuf val[INS_MAX];
    for (int i = 0; i < INS_MAX; i++) sb_init(&val[i]);
#define RESET() do { for (int i_ = 0; i_ < INS_MAX; i_++) sb_clear(&val[i_]); } while (0)
#define LINE(key, ...) do { const char *const nm_[] = {__VA_ARGS__}; \
        ins(out, key, (int)(sizeof nm_ / sizeof nm_[0]), nm_, val); RESET(); } while (0)
#define LINE0(key) do { ins(out, key, 0, NULL, val); } while (0)

    fmt_value(vm, &val[0], v, true);
    {
        Param p = {"v", sb_cstr(&val[0]), val[0].len};
        const char *t = catalog_get("inspect", "title", g_lang);
        fill(out, t ? t : "{v}", &p, 1);
        RESET();
    }
    if (v.tag == V_NOTHING) {
        LINE0("nothing");
    } else if (v.tag == V_BOOL) {
        sb_append_cstr(&val[0], type_name(v));
        sb_append_char(&val[1], v.as.b ? '1' : '0');
        LINE("bool", "type", "bit");
    } else if (is_int(v)) {
        sb_append_cstr(&val[0], type_name(v));
        LINE("int_type", "type");
        int_binary(vm, v, &val[0]);
        LINE("int_binary", "bits");
        if (v.tag == V_INT) {
            uint64_t u = (uint64_t)v.as.i;
            for (int i = 0; i < 8; i++) appendf(&val[0], i ? " %02x" : "%02x", (unsigned)((u >> (8 * i)) & 0xff));
            LINE("int_memory", "bytes");
        } else {
            LINE0("int_big");
        }
    } else if (v.tag == V_FLOAT) {
        double d = v.as.f;
        uint64_t bits;
        memcpy(&bits, &d, sizeof bits);
        sb_append_cstr(&val[0], type_name(v));
        LINE("float_type", "type");
        for (int k = 63; k >= 0; k--)
            sb_append_char(&val[k == 63 ? 0 : k >= 52 ? 1 : 2], (char)('0' + ((bits >> k) & 1)));
        LINE("float_bits", "sign", "exp", "mant");
        StrBuf exact, rep;
        sb_init(&exact);
        sb_init(&rep);
        bool sci;
        exact_decimal(vm, d, &exact, &sci);
        fmt_double_repr(d, &rep);
        bool differ = exact.len != rep.len || memcmp(sb_cstr(&exact), sb_cstr(&rep), exact.len) != 0;
        if (differ && !sci) {
            sb_append(&val[0], exact.data, exact.len > 30 ? 30 : exact.len);
            if (exact.len > 30) sb_append_cstr(&val[0], "…");
            LINE("float_exact", "exact");
            LINE0("float_note");
        }
        sb_free(&exact);
        sb_free(&rep);
    } else if (is_text(v)) {
        Text *t = AS_TEXT(v);
        sb_append_cstr(&val[0], type_name(v));
        appendf(&val[1], "%zu", t->nchars);
        appendf(&val[2], "%zu", t->len);
        LINE("text_type", "type", "chars", "bytes");
        size_t off = 0;
        for (size_t i = 0; i < 12 && off < t->len; i++) {
            uint32_t cp;
            int k = utf8_decode(t->s + off, t->len - off, &cp);
            if (k <= 0) break;
            const char *name = cp == ' ' ? "char_space" : cp == '\n' ? "char_newline" : cp == '\t' ? "char_tab" : NULL;
            if (name) sb_append_cstr(&val[0], catalog_get("inspect", name, g_lang));
            else { sb_append_char(&val[0], '\''); sb_append(&val[0], t->s + off, (size_t)k); sb_append_char(&val[0], '\''); }
            appendf(&val[1], "%u", (unsigned)cp);
            append_bits(&val[2], (const unsigned char *)t->s + off, (size_t)k);
            LINE("char", "ch", "code", "bits");
            off += (size_t)k;
        }
        if (t->nchars > 12) { appendf(&val[0], "%zu", t->nchars - 12); LINE("text_more", "n"); }
        if (!t->nchars) LINE0("text_empty");
    } else if (is_list(v)) {
        List *l = AS_LIST(v);
        sb_append_cstr(&val[0], type_name(v));
        appendf(&val[1], "%zu", l->len);
        LINE("list_type", "type", "n");
        for (size_t i = 0; i < l->len && i < 20; i++) {
            appendf(&val[0], "%zu", i);
            fmt_value(vm, &val[1], l->items[i], true);
            sb_append_cstr(&val[2], type_name(l->items[i]));
            LINE("item", "i", "v", "type");
        }
        if (l->len > 20) { appendf(&val[0], "%zu", l->len - 20); LINE("more", "n"); }
    } else if (is_dict(v)) {
        Dict *d = AS_DICT(v);
        sb_append_cstr(&val[0], type_name(v));
        appendf(&val[1], "%zu", d->live);
        LINE("dict_type", "type", "n");
        size_t shown = 0;
        for (size_t i = 0; i < d->n; i++) {
            if (!d->e[i].live) continue;
            if (shown == 20) { appendf(&val[0], "%zu", d->live - 20); LINE("more", "n"); break; }
            fmt_value(vm, &val[0], d->e[i].key, true);
            fmt_value(vm, &val[1], d->e[i].val, true);
            sb_append_cstr(&val[2], type_name(d->e[i].val));
            LINE("pair", "k", "v", "type");
            shown++;
        }
    } else if (is_obj(v, O_FUNC)) {
        Func *f = (Func *)v.as.o;
        sb_append_cstr(&val[0], sym_name(vm, f->p->name_sym));
        for (int i = 0; i < f->p->nparams; i++) {
            if (i) sb_append_cstr(&val[1], ", ");
            sb_append_cstr(&val[1], sym_name(vm, f->p->params[i]));
        }
        if (!f->p->nparams) sb_append_cstr(&val[1], catalog_get("inspect", "no_params", g_lang));
        appendf(&val[2], "%zu", f->p->nstmts);
        LINE("func", "name", "params", "n");
    } else if (is_obj(v, O_BUILTIN)) {
        LINE0("builtin");
    } else if (is_obj(v, O_INSTANCE)) {
        Instance *o = (Instance *)v.as.o;
        chain(&val[0], o->cls);
        LINE("object", "chain");
        for (size_t i = 0; i < o->fields->n; i++) {
            sb_append_cstr(&val[0], sym_name(vm, o->fields->vars[i].sym));
            fmt_value(vm, &val[1], o->fields->vars[i].val, true);
            sb_append_cstr(&val[2], type_name(o->fields->vars[i].val));
            LINE("field", "name", "v", "type");
        }
        visible_methods(vm, &val[0], o->cls);
        if (val[0].len) LINE("methods", "list");
        else RESET();
    } else if (is_obj(v, O_CLASS)) {
        ClassV *c = (ClassV *)v.as.o;
        chain(&val[0], c);
        LINE("class", "chain");
        for (int i = 0; i < c->nfields; i++) {
            if (i) sb_append_cstr(&val[0], ", ");
            sb_append_cstr(&val[0], sym_name(vm, c->fields[i].sym));
        }
        if (!c->nfields) sb_append_cstr(&val[0], "—");
        LINE("fields", "list");
        visible_methods(vm, &val[0], c);
        if (!val[0].len) sb_append_cstr(&val[0], "—");
        LINE("methods", "list");
    } else if (is_obj(v, O_POINTER)) {
        Pointer *ptr = (Pointer *)v.as.o;
        Value there;
        if (ptr->kind == P_C) LINE0("pointer_c");
        else if (ptr_peek(vm, ptr, &there)) {
            fmt_value(vm, &val[0], there, true);
            LINE("pointer_there", "value");
        } else LINE0("pointer_gone");
    } else if (is_obj(v, O_MODULE)) {
        Module *m = (Module *)v.as.o;
        sb_append_cstr(&val[0], m->lib ? sym_name(vm, m->lib_sym) : vm->files.data[m->file].name);
        for (size_t i = 0; i < m->scope->n; i++) {
            if (i) sb_append_cstr(&val[1], ", ");
            sb_append_cstr(&val[1], sym_name(vm, m->scope->vars[i].sym));
        }
        if (!m->scope->n) sb_append_cstr(&val[1], "—");
        if (m->lib) LINE("library", "name", "list");
        else LINE("module", "name", "list");
    } else if (is_obj(v, O_BOUND)) {
        Bound *b = (Bound *)v.as.o;
        sb_append(&val[0], b->owner->name.s, b->owner->name.n);
        sb_append_cstr(&val[1], sym_name(vm, b->fn->p->name_sym));
        fmt_value(vm, &val[2], v_obj(b->obj), true);
        LINE("bound", "owner", "name", "obj");
    } else if (is_obj(v, O_GAME)) {
        Game *g = (Game *)v.as.o;
        Param p = {"name", g->name.s, g->name.n};
        sb_append_cstr(out, "\n   ");
        fill(out, catalog_get("ui", "game_title", g_lang), &p, 1);
        review_lines(vm, g, out, "   ");
    } else if (is_obj(v, O_TACTIC)) {
        Tactic *t = (Tactic *)v.as.o;
        const char *state = catalog_get("ui", t->active ? "on" : "off", g_lang);
        Param p[2] = {{"name", t->name.s, t->name.n}, {"state", state, strlen(state)}};
        sb_append_cstr(out, "\n   ");
        fill(out, catalog_get("ui", "tactic_title", g_lang), p, 2);
        for (int i = 0; i < t->nrules; i++) {
            const Node *w = t->rules[i]->rule->node;
            char n[24], line[24], fired[32];
            snprintf(n, sizeof n, "%d", i + 1);
            snprintf(line, sizeof line, "%d", w->line);
            snprintf(fired, sizeof fired, "%ld", t->rules[i]->fired);
            Param q[4] = {{"n", n, strlen(n)}, {"line", line, strlen(line)}, {"cond", w->s2.s, w->s2.n},
                          {"fired", fired, strlen(fired)}};
            sb_append_cstr(out, "\n   ");
            fill(out, catalog_get("ui", "rule_line", g_lang), q, 4);
        }
    }
#undef LINE0
#undef LINE
#undef RESET
    for (int i = 0; i < INS_MAX; i++) sb_free(&val[i]);
}

/* inspect find …: how the answer was found (1.5, D-072) — the goal, how many tries and fits, the order, the cut */
void goal_review(VM *vm, StrBuf *out, const Node *g, int64_t tried, size_t fit, bool early)
{
    (void)vm;
    char t[32], f[32];
    snprintf(t, sizeof t, "%lld", (long long)tried);
    snprintf(f, sizeof f, "%zu", fit);
    Param p1 = {"goal", g->s1.s, g->s1.n};
    sb_append_cstr(out, "\n   ");
    fill(out, catalog_get("ui", "goal_title", g_lang), &p1, 1);
    Param p2[2] = {{"tried", t, strlen(t)}, {"fit", f, strlen(f)}};
    sb_append_cstr(out, "\n   ");
    fill(out, catalog_get("ui", "goal_tried", g_lang), p2, 2);
    if (early) {
        sb_append_cstr(out, "\n   ");
        fill(out, catalog_get("ui", "goal_early", g_lang), NULL, 0);
    }
    if (g->n3) {
        Param p3 = {"by", g->s2.s, g->s2.n};
        sb_append_cstr(out, "\n   ");
        fill(out, catalog_get("ui", "goal_sorted", g_lang), &p3, 1);
    }
}
