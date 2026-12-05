/* Numbers: 64-bit fast paths, unlimited integers on overflow (D-030), IEEE fractions.
 * Ports king.binop / _binop for numeric operands, plus Python's exact int-vs-float comparisons. */
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "vm.h"

#define TWO63 9223372036854775808.0

/* ====================================================================== integers */

BigInt *int_as_big(Value v, BigInt *tmp)
{
    if (v.tag == V_OBJ) return AS_BIG(v);
    bi_init(tmp);
    if (!bi_set_i64(tmp, v.as.i)) return NULL;
    return tmp;
}

bool int_to_i64(Value v, int64_t *out)
{
    if (v.tag == V_INT) { *out = v.as.i; return true; }
    return false;
}

int int_sign(Value v)
{
    if (v.tag == V_INT) return v.as.i > 0 ? 1 : v.as.i < 0 ? -1 : 0;
    return AS_BIG(v)->sign;
}

void int_to_dec(VM *vm, Value v, StrBuf *out)
{
    if (v.tag == V_INT) {
        char buf[32];
        int n = snprintf(buf, sizeof buf, "%lld", (long long)v.as.i);
        sb_append(out, buf, (size_t)n);
        return;
    }
    if (!bi_to_dec(AS_BIG(v), out)) vm_oom(vm);
}

size_t int_bitlen(Value v)
{
    if (v.tag == V_INT) {
        uint64_t m = v.as.i < 0 ? (uint64_t)0 - (uint64_t)v.as.i : (uint64_t)v.as.i;
        return m ? (size_t)(64 - __builtin_clzll(m)) : 0;
    }
    return bi_bitlen(AS_BIG(v));
}

typedef bool (*BigOp)(BigInt *, const BigInt *, const BigInt *);

static Value big_op(VM *vm, BigOp op, Value a, Value b)
{
    BigInt ta, tb, r;
    bi_init(&r);
    BigInt *x = int_as_big(a, &ta), *y = int_as_big(b, &tb);
    bool ok = x && y && op(&r, x, y);
    if (a.tag == V_INT) bi_free(&ta);
    if (b.tag == V_INT) bi_free(&tb);
    if (!ok) { bi_free(&r); vm_oom(vm); }
    return big_value(vm, &r);
}

Value int_add(VM *vm, Value a, Value b)
{
    int64_t r;
    if (a.tag == V_INT && b.tag == V_INT && !__builtin_add_overflow(a.as.i, b.as.i, &r)) return v_int(r);
    return big_op(vm, bi_add, a, b);
}

Value int_sub(VM *vm, Value a, Value b)
{
    int64_t r;
    if (a.tag == V_INT && b.tag == V_INT && !__builtin_sub_overflow(a.as.i, b.as.i, &r)) return v_int(r);
    return big_op(vm, bi_sub, a, b);
}

static Value int_mul(VM *vm, Value a, Value b)
{
    int64_t r;
    if (a.tag == V_INT && b.tag == V_INT && !__builtin_mul_overflow(a.as.i, b.as.i, &r)) return v_int(r);
    return big_op(vm, bi_mul, a, b);
}

/* floor division and remainder (Python semantics); b != 0 */
static void int_divmod(VM *vm, Value a, Value b, Value *q, Value *m)
{
    if (a.tag == V_INT && b.tag == V_INT && !(a.as.i == INT64_MIN && b.as.i == -1)) {
        int64_t x = a.as.i, y = b.as.i, qq = x / y, rr = x % y;
        if (rr != 0 && ((rr < 0) != (y < 0))) { qq -= 1; rr += y; }
        if (q) *q = v_int(qq);
        if (m) *m = v_int(rr);
        return;
    }
    BigInt ta, tb, bq, bm;
    bi_init(&bq);
    bi_init(&bm);
    BigInt *x = int_as_big(a, &ta), *y = int_as_big(b, &tb);
    bool ok = x && y && bi_divmod(&bq, &bm, x, y);
    if (a.tag == V_INT) bi_free(&ta);
    if (b.tag == V_INT) bi_free(&tb);
    if (!ok) { bi_free(&bq); bi_free(&bm); vm_oom(vm); }
    if (q) *q = big_value(vm, &bq); else bi_free(&bq);
    if (m) *m = big_value(vm, &bm); else bi_free(&bm);
}

static bool int_is_zero(Value v) { return v.tag == V_INT && v.as.i == 0; }

/* ====================================================================== conversions and comparisons */

bool num_to_double(Value v, double *out)
{
    if (v.tag == V_FLOAT) { *out = v.as.f; return true; }
    if (v.tag == V_INT) { *out = (double)v.as.i; return true; }
    bool overflow = false;
    *out = bi_to_double(AS_BIG(v), &overflow);
    return !overflow;
}

bool num_is_integral_float(double d) { return isfinite(d) && floor(d) == d; }

/* exact double -> BigInt for |d| >= 2^63 (such doubles are integral) */
static bool big_from_double(BigInt *r, double d)
{
    int e;
    double m = frexp(fabs(d), &e);            /* |d| = m * 2^e, 0.5 <= m < 1 */
    int64_t mant = (int64_t)ldexp(m, 53);     /* exact */
    BigInt bm, two, p;
    bi_init(&bm); bi_init(&two); bi_init(&p);
    bool ok = bi_set_i64(&bm, mant) && bi_set_i64(&two, 2) && bi_pow(&p, &two, (uint64_t)(e - 53)) && bi_mul(r, &bm, &p);
    if (ok && d < 0) ok = bi_neg(r, r);
    bi_free(&bm); bi_free(&two); bi_free(&p);
    return ok;
}

Value int_from_double(VM *vm, double d)
{
    if (d >= -TWO63 && d < TWO63) return v_int((int64_t)d);
    BigInt b;
    bi_init(&b);
    if (!big_from_double(&b, d)) { bi_free(&b); vm_oom(vm); }
    return big_value(vm, &b);
}

static int cmp_int_float(Value x, double d)
{
    if (x.tag == V_INT) {
        if (d >= TWO63) return -1;
        if (d < -TWO63) return 1;
        double t = trunc(d);
        int64_t ti = (int64_t)t;
        if (x.as.i != ti) return x.as.i < ti ? -1 : 1;
        double frac = d - t;
        return frac > 0 ? -1 : frac < 0 ? 1 : 0;
    }
    const BigInt *b = AS_BIG(x);              /* |b| >= 2^63 */
    if (fabs(d) < TWO63) return b->sign;
    BigInt bd;
    bi_init(&bd);
    if (!big_from_double(&bd, d)) { bi_free(&bd); return b->sign; }   /* out of memory: best effort */
    int c = bi_cmp(b, &bd);
    bi_free(&bd);
    return c;
}

int num_cmp(Value a, Value b)
{
    if (a.tag == V_INT && b.tag == V_INT) return a.as.i < b.as.i ? -1 : a.as.i > b.as.i;
    if (a.tag == V_FLOAT && b.tag == V_FLOAT) return a.as.f < b.as.f ? -1 : a.as.f > b.as.f;
    if (a.tag == V_FLOAT) return -cmp_int_float(b, a.as.f);
    if (b.tag == V_FLOAT) return cmp_int_float(a, b.as.f);
    BigInt ta, tb;
    BigInt *x = int_as_big(a, &ta), *y = int_as_big(b, &tb);
    int c = (x && y) ? bi_cmp(x, y) : 0;
    if (a.tag == V_INT) bi_free(&ta);
    if (b.tag == V_INT) bi_free(&tb);
    return c;
}

bool num_eq(Value a, Value b) { return num_cmp(a, b) == 0; }

static uint32_t mix64(uint64_t x)
{
    x ^= x >> 33; x *= 0xff51afd7ed558ccdULL; x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ULL; x ^= x >> 33;
    return (uint32_t)x;
}

/* equal numbers hash equally whatever their shape (1, 1.0, a big integer and its exact fraction) */
uint32_t num_hash(Value v)
{
    double d;
    if (v.tag == V_INT) return mix64((uint64_t)v.as.i);
    if (v.tag == V_FLOAT) {
        d = v.as.f;
        if (num_is_integral_float(d) && d >= -TWO63 && d < TWO63) return mix64((uint64_t)(int64_t)d);
    } else {
        bool overflow = false;
        d = bi_to_double(AS_BIG(v), &overflow);
        if (overflow) return 0x9e3779b9u;
    }
    if (d == 0) d = 0;                         /* -0.0 */
    uint64_t bits;
    memcpy(&bits, &d, sizeof bits);
    return mix64(bits ^ 0x5bd1e995ULL);
}

/* ====================================================================== operators */

static _Noreturn void too_big(VM *vm, const Node *at)
{
    rt_begin(vm, "number_too_big", at);
    rt_throw(vm);
}

static double to_double(VM *vm, Value v, const Node *at)
{
    double d;
    if (!num_to_double(v, &d)) too_big(vm, at);
    return d;
}

static Value checked(VM *vm, double r, const Node *at)
{
    if (!isfinite(r)) too_big(vm, at);        /* no silent ∞ / NaN */
    return v_float(r);
}

static bool is_odd_integer(double x) { return fmod(fabs(x), 2.0) == 1.0; }

/* CPython's float_pow for finite operands (the caller handles 0 ** negative and complex results) */
static Value float_pow(VM *vm, double iv, double iw, const Node *at)
{
    if (iw == 0) return v_float(1.0);
    if (iv == 1.0) return v_float(1.0);
    if (iv == 0.0) return v_float(is_odd_integer(iw) ? iv : 0.0);
    bool negate = false;
    if (iv < 0.0) { iv = -iv; negate = is_odd_integer(iw); }
    if (iv == 1.0) return v_float(negate ? -1.0 : 1.0);
    double r = pow(iv, iw);
    if (negate) r = -r;
    return checked(vm, r, at);
}

static Value int_pow(VM *vm, Value a, Value b, const Node *at)
{
    /* b >= 0 */
    int64_t e;
    if (!int_to_i64(b, &e)) {                 /* an exponent beyond 64 bits */
        if (int_is_zero(a)) return v_int(0);
        if (a.tag == V_INT && a.as.i == 1) return v_int(1);
        if (a.tag == V_INT && a.as.i == -1) {
            BigInt *bb = AS_BIG(b);
            return v_int((bb->d[0] & 1) ? -1 : 1);
        }
        vm->oom_node = at;
        vm_oom(vm);
    }
    /* a result of more than 2^40 bits (128 GB) can't exist: out of memory, like the reference */
    if (e > 0 && int_bitlen(a) > 1 && (uint64_t)e > ((uint64_t)1 << 40) / (uint64_t)(int_bitlen(a) - 1)) {
        vm->oom_node = at;
        vm_oom(vm);
    }
    if (a.tag == V_INT) {                     /* fast path: square-and-multiply in 64 bits */
        int64_t base = a.as.i, r = 1;
        uint64_t k = (uint64_t)e;
        bool ok = true;
        while (k && ok) {
            if (k & 1) ok = !__builtin_mul_overflow(r, base, &r);
            k >>= 1;
            if (k && ok) ok = !__builtin_mul_overflow(base, base, &base);
        }
        if (ok) return v_int(r);
    }
    BigInt ta, r;
    bi_init(&r);
    BigInt *x = int_as_big(a, &ta);
    vm->oom_node = at;
    bool ok = x && bi_pow(&r, x, (uint64_t)e);
    if (a.tag == V_INT) bi_free(&ta);
    if (!ok) { bi_free(&r); vm_oom(vm); }
    return big_value(vm, &r);
}

static bool num_is_zero(Value v) { return v.tag == V_FLOAT ? v.as.f == 0 : int_is_zero(v); }
static bool num_is_neg(Value v) { return v.tag == V_FLOAT ? v.as.f < 0 : int_sign(v) < 0; }

Value num_binop(VM *vm, BinOp op, Value a, Value b, const Node *at)
{
    const Node *saved = vm->oom_node;
    vm->oom_node = at;
    bool ints = is_int(a) && is_int(b);
    Value r;
    switch (op) {
    case B_ADD:
        r = ints ? int_add(vm, a, b) : checked(vm, to_double(vm, a, at) + to_double(vm, b, at), at);
        break;
    case B_SUB:
        r = ints ? int_sub(vm, a, b) : checked(vm, to_double(vm, a, at) - to_double(vm, b, at), at);
        break;
    case B_MUL:
        r = ints ? int_mul(vm, a, b) : checked(vm, to_double(vm, a, at) * to_double(vm, b, at), at);
        break;
    case B_DIV:
        if (num_is_zero(b)) { rt_begin(vm, "div_zero", at); rt_throw(vm); }
        if (ints) {
            Value q, m;
            int_divmod(vm, a, b, &q, &m);
            if (int_is_zero(m)) { r = q; break; }
            int64_t x, y;
            if (int_to_i64(a, &x) && int_to_i64(b, &y) && x >= -(1LL << 53) && x <= (1LL << 53)
                && y >= -(1LL << 53) && y <= (1LL << 53)) {
                r = v_float((double)x / (double)y);
                break;
            }
            BigInt ta, tb;
            BigInt *bx = int_as_big(a, &ta), *by = int_as_big(b, &tb);
            double d = 0;
            bool overflow = false;
            bool ok = bx && by && bi_truediv(bx, by, &d, &overflow);
            if (a.tag == V_INT) bi_free(&ta);
            if (b.tag == V_INT) bi_free(&tb);
            if (!ok) vm_oom(vm);
            if (overflow) too_big(vm, at);
            r = checked(vm, d, at);
            break;
        }
        r = checked(vm, to_double(vm, a, at) / to_double(vm, b, at), at);
        break;
    case B_MOD:
        if (num_is_zero(b)) { rt_begin(vm, "div_zero", at); rt_throw(vm); }
        if (ints) { int_divmod(vm, a, b, NULL, &r); break; }
        {
            double vx = to_double(vm, a, at), wx = to_double(vm, b, at);
            double mod = fmod(vx, wx);
            if (mod != 0) { if ((wx < 0) != (mod < 0)) mod += wx; }
            else mod = copysign(0.0, wx);
            r = checked(vm, mod, at);
        }
        break;
    case B_POW:
        if (num_is_zero(a) && num_is_neg(b)) { rt_begin(vm, "div_zero", at); rt_throw(vm); }
        if (num_is_neg(a) && b.tag == V_FLOAT && !num_is_integral_float(b.as.f)) {
            rt_begin(vm, "pow_fraction", at);   /* no complex numbers in QUEEN (D-034) */
            rt_param_val(vm, "a", a, true);
            rt_param_val(vm, "b", b, true);
            rt_throw(vm);
        }
        if (ints && !num_is_neg(b)) { r = int_pow(vm, a, b, at); break; }
        {
            double x = to_double(vm, a, at), y = to_double(vm, b, at);
            r = float_pow(vm, x, y, at);
        }
        break;
    case B_IDIV:                              /* a div b = floor(a / b), always a whole number (1.4) */
        if (num_is_zero(b)) { rt_begin(vm, "div_zero", at); rt_throw(vm); }
        if (ints) { int_divmod(vm, a, b, &r, NULL); break; }
        {
            double vx = to_double(vm, a, at), wx = to_double(vm, b, at);   /* CPython's float_floor_div */
            double mod = fmod(vx, wx), div = (vx - mod) / wx, fl;
            if (mod != 0 && ((wx < 0) != (mod < 0))) div -= 1.0;
            if (div != 0) { fl = floor(div); if (div - fl > 0.5) fl += 1.0; }
            else fl = 0.0;
            checked(vm, fl, at);
            r = int_from_double(vm, fl);
        }
        break;
    default:
        r = v_nothing();
        break;
    }
    vm->oom_node = saved;
    return r;
}

/* ====================================================================== bits (1.4) */

Value int_bitop(VM *vm, BinOp op, Value a, Value b, const Node *at)
{
    if (op == B_SHL || op == B_SHR) {
        int64_t n;
        bool huge = !int_to_i64(b, &n);       /* b >= 0, checked by the caller */
        if (op == B_SHR) {
            if (huge || n >= 64) {
                if (a.tag == V_INT || huge) return v_int(int_sign(a) < 0 ? -1 : 0);
            } else if (a.tag == V_INT) {
                int64_t x = a.as.i;
                return v_int(x < 0 ? ~((~x) >> n) : x >> n);
            }
        } else {
            if (int_is_zero(a)) return v_int(0);
            /* more than 2^40 bits (128 GB) can't exist: out of memory, like ** */
            if (huge || (uint64_t)n > ((uint64_t)1 << 40) - int_bitlen(a)) { vm->oom_node = at; vm_oom(vm); }
            if (a.tag == V_INT && int_bitlen(a) + (size_t)n <= 62) return v_int(a.as.i * ((int64_t)1 << n));
        }
        BigInt ta, r;
        bi_init(&r);
        BigInt *x = int_as_big(a, &ta);
        vm->oom_node = at;
        bool ok = x && (op == B_SHL ? bi_shl(&r, x, (uint64_t)n) : bi_shr(&r, x, (uint64_t)n));
        if (a.tag == V_INT) bi_free(&ta);
        if (!ok) { bi_free(&r); vm_oom(vm); }
        return big_value(vm, &r);
    }
    if (a.tag == V_INT && b.tag == V_INT)
        return v_int(op == B_BAND ? (a.as.i & b.as.i) : op == B_BOR ? (a.as.i | b.as.i) : (a.as.i ^ b.as.i));
    BigInt ta, tb, r;
    bi_init(&r);
    BigInt *x = int_as_big(a, &ta), *y = int_as_big(b, &tb);
    vm->oom_node = at;
    bool ok = x && y && bi_bitop(&r, x, y, op == B_BAND ? '&' : op == B_BOR ? '|' : '~');
    if (a.tag == V_INT) bi_free(&ta);
    if (b.tag == V_INT) bi_free(&tb);
    if (!ok) { bi_free(&r); vm_oom(vm); }
    return big_value(vm, &r);
}

Value int_bnot(VM *vm, Value v)
{
    if (v.tag == V_INT) return v_int(~v.as.i);
    Value one = v_int(1);
    return int_sub(vm, num_neg(vm, v), one);
}

Value num_neg(VM *vm, Value v)
{
    if (v.tag == V_FLOAT) return v_float(-v.as.f);
    if (v.tag == V_INT && v.as.i != INT64_MIN) return v_int(-v.as.i);
    BigInt t, r;
    bi_init(&r);
    BigInt *x = int_as_big(v, &t);
    bool ok = x && bi_neg(&r, x);
    if (v.tag == V_INT) bi_free(&t);
    if (!ok) { bi_free(&r); vm_oom(vm); }
    return big_value(vm, &r);
}
