#include "bigint.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------- magnitude helpers (little-endian uint32 limbs) ---------- */

static bool reserve(BigInt *x, size_t n)
{
    if (n <= x->cap) return true;
    if (n > SIZE_MAX / sizeof(uint32_t)) return false;
    uint32_t *p = realloc(x->d, n * sizeof(uint32_t));
    if (!p) return false;
    x->d = p;
    x->cap = n;
    return true;
}

static void trim(BigInt *x)
{
    while (x->len && x->d[x->len - 1] == 0) x->len--;
    if (!x->len) x->sign = 0;
}

/* Moves src's storage into dst (dst's old storage is freed). */
static void take(BigInt *dst, BigInt *src)
{
    if (dst == src) return;
    free(dst->d);
    *dst = *src;
    bi_init(src);
}

static int mag_cmp(const uint32_t *a, size_t an, const uint32_t *b, size_t bn)
{
    if (an != bn) return an < bn ? -1 : 1;
    for (size_t i = an; i-- > 0;)
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}

/* r = |a| + |b| (r has room for max(an,bn)+1 limbs); returns length */
static size_t mag_add(uint32_t *r, const uint32_t *a, size_t an, const uint32_t *b, size_t bn)
{
    if (an < bn) { const uint32_t *t = a; a = b; b = t; size_t tn = an; an = bn; bn = tn; }
    uint64_t carry = 0;
    size_t i = 0;
    for (; i < bn; i++) { carry += (uint64_t)a[i] + b[i]; r[i] = (uint32_t)carry; carry >>= 32; }
    for (; i < an; i++) { carry += a[i]; r[i] = (uint32_t)carry; carry >>= 32; }
    r[i] = (uint32_t)carry;
    return an + 1;
}

/* r = |a| - |b|, requires |a| >= |b|; returns length (untrimmed) */
static size_t mag_sub(uint32_t *r, const uint32_t *a, size_t an, const uint32_t *b, size_t bn)
{
    uint32_t borrow = 0;
    for (size_t i = 0; i < an; i++) {
        uint64_t bi = (i < bn ? b[i] : 0) + (uint64_t)borrow;
        uint64_t ai = a[i];
        borrow = ai < bi;
        r[i] = (uint32_t)(ai - bi);  /* wraps modulo 2^32 on purpose (unsigned arithmetic) */
    }
    return an;
}

/* ---------- basics ---------- */

void bi_init(BigInt *x) { x->sign = 0; x->len = 0; x->cap = 0; x->d = NULL; }

void bi_free(BigInt *x) { free(x->d); bi_init(x); }

bool bi_copy(BigInt *dst, const BigInt *src)
{
    if (dst == src) return true;
    if (!reserve(dst, src->len)) return false;
    if (src->len) memcpy(dst->d, src->d, src->len * sizeof(uint32_t));
    dst->len = src->len;
    dst->sign = src->sign;
    return true;
}

bool bi_set_i64(BigInt *x, int64_t v)
{
    if (!reserve(x, 2)) return false;
    uint64_t m = v < 0 ? (uint64_t)0 - (uint64_t)v : (uint64_t)v;   /* well-defined even for INT64_MIN */
    x->d[0] = (uint32_t)m;
    x->d[1] = (uint32_t)(m >> 32);
    x->len = 2;
    x->sign = v < 0 ? -1 : 1;
    trim(x);
    return true;
}

bool bi_fits_i64(const BigInt *x, int64_t *out)
{
    if (x->len > 2) return false;
    uint64_t m = 0;
    if (x->len > 0) m = x->d[0];
    if (x->len > 1) m |= (uint64_t)x->d[1] << 32;
    if (x->sign >= 0) {
        if (m > (uint64_t)INT64_MAX) return false;
        if (out) *out = (int64_t)m;
    } else {
        if (m > (uint64_t)INT64_MAX + 1) return false;
        if (out) *out = m == (uint64_t)INT64_MAX + 1 ? INT64_MIN : -(int64_t)m;
    }
    return true;
}

static int clz32(uint32_t v)
{
    int n = 0;
    if (!v) return 32;
    while (!(v & 0x80000000u)) { v <<= 1; n++; }
    return n;
}

size_t bi_bitlen(const BigInt *x)
{
    if (!x->len) return 0;
    return x->len * 32 - (size_t)clz32(x->d[x->len - 1]);
}

int bi_cmp(const BigInt *a, const BigInt *b)
{
    if (a->sign != b->sign) return a->sign < b->sign ? -1 : 1;
    int c = mag_cmp(a->d, a->len, b->d, b->len);
    return a->sign < 0 ? -c : c;
}

bool bi_neg(BigInt *r, const BigInt *a)
{
    if (!bi_copy(r, a)) return false;
    r->sign = -r->sign;
    return true;
}

/* ---------- + - * ---------- */

static bool add_signed(BigInt *r, const BigInt *a, const BigInt *b, int bsign)
{
    BigInt t;
    bi_init(&t);
    size_t n = (a->len > b->len ? a->len : b->len) + 1;
    if (!reserve(&t, n)) return false;
    if (b->sign == 0) { bi_free(&t); return bi_copy(r, a); }
    if (a->sign == 0) { bi_free(&t); if (!bi_copy(r, b)) return false; r->sign = bsign; return true; }
    if (a->sign == bsign) {
        t.len = mag_add(t.d, a->d, a->len, b->d, b->len);
        t.sign = a->sign;
    } else {
        int c = mag_cmp(a->d, a->len, b->d, b->len);
        if (c == 0) { bi_free(&t); bi_free(r); return true; }  /* zero */
        if (c > 0) { t.len = mag_sub(t.d, a->d, a->len, b->d, b->len); t.sign = a->sign; }
        else       { t.len = mag_sub(t.d, b->d, b->len, a->d, a->len); t.sign = bsign; }
    }
    trim(&t);
    take(r, &t);
    return true;
}

bool bi_add(BigInt *r, const BigInt *a, const BigInt *b) { return add_signed(r, a, b, b->sign); }
bool bi_sub(BigInt *r, const BigInt *a, const BigInt *b) { return add_signed(r, a, b, -b->sign); }

bool bi_mul(BigInt *r, const BigInt *a, const BigInt *b)
{
    if (!a->sign || !b->sign) { bi_free(r); return true; }
    BigInt t;
    bi_init(&t);
    if (a->len > SIZE_MAX - b->len || !reserve(&t, a->len + b->len)) return false;
    memset(t.d, 0, (a->len + b->len) * sizeof(uint32_t));
    for (size_t i = 0; i < a->len; i++) {
        uint64_t carry = 0;
        for (size_t j = 0; j < b->len; j++) {
            carry += (uint64_t)a->d[i] * b->d[j] + t.d[i + j];
            t.d[i + j] = (uint32_t)carry;
            carry >>= 32;
        }
        t.d[i + b->len] = (uint32_t)carry;
    }
    t.len = a->len + b->len;
    t.sign = a->sign * b->sign;
    trim(&t);
    take(r, &t);
    return true;
}

/* ---------- division (Knuth, TAOCP vol. 2, algorithm D; after Hacker's Delight "divmnu") ---------- */

/* floor(t / 2^32) for any int64 t, without relying on implementation-defined right shifts */
static int64_t floor_shr32(int64_t t)
{
    if (t >= 0) return t >> 32;
    return -(int64_t)((((uint64_t)0 - (uint64_t)t) + 0xFFFFFFFFu) >> 32);
}

/* Magnitude division: q = u / v, r = u % v. u has m limbs, v has n limbs (v[n-1] != 0), m >= n.
 * q needs m-n+1 limbs, r needs n limbs. Returns false on OOM. */
static bool mag_divmod(uint32_t *q, uint32_t *r, const uint32_t *u, size_t m, const uint32_t *v, size_t n)
{
    if (n == 1) {
        uint64_t rem = 0;
        for (size_t j = m; j-- > 0;) {
            uint64_t cur = (rem << 32) | u[j];
            q[j] = (uint32_t)(cur / v[0]);
            rem = cur % v[0];
        }
        r[0] = (uint32_t)rem;
        return true;
    }
    int s = clz32(v[n - 1]);
    uint32_t *vn = malloc(n * sizeof(uint32_t));
    uint32_t *un = malloc((m + 1) * sizeof(uint32_t));
    if (!vn || !un) { free(vn); free(un); return false; }
    for (size_t i = n - 1; i > 0; i--)
        vn[i] = (uint32_t)((((uint64_t)v[i] << 32) | v[i - 1]) >> (32 - s));
    vn[0] = (uint32_t)((uint64_t)v[0] << s);
    un[m] = (uint32_t)((uint64_t)u[m - 1] >> (32 - s));
    if (s == 0) un[m] = 0;
    for (size_t i = m - 1; i > 0; i--)
        un[i] = (uint32_t)((((uint64_t)u[i] << 32) | u[i - 1]) >> (32 - s));
    un[0] = (uint32_t)((uint64_t)u[0] << s);
    if (s == 0) { for (size_t i = 0; i < n; i++) vn[i] = v[i]; for (size_t i = 0; i < m; i++) un[i] = u[i]; }

    const uint64_t B = (uint64_t)1 << 32;
    for (size_t jj = m - n + 1; jj-- > 0;) {
        size_t j = jj;
        uint64_t num = ((uint64_t)un[j + n] << 32) | un[j + n - 1];
        uint64_t qhat = num / vn[n - 1];
        uint64_t rhat = num - qhat * vn[n - 1];
        while (qhat >= B || qhat * vn[n - 2] > ((rhat << 32) | un[j + n - 2])) {
            qhat--;
            rhat += vn[n - 1];
            if (rhat >= B) break;
        }
        int64_t k = 0, t;
        for (size_t i = 0; i < n; i++) {                  /* multiply and subtract */
            uint64_t p = qhat * vn[i];
            t = (int64_t)un[i + j] - k - (int64_t)(p & 0xFFFFFFFFu);
            un[i + j] = (uint32_t)((uint64_t)t & 0xFFFFFFFFu);
            k = (int64_t)(p >> 32) - floor_shr32(t);
        }
        t = (int64_t)un[j + n] - k;
        un[j + n] = (uint32_t)((uint64_t)t & 0xFFFFFFFFu);
        q[j] = (uint32_t)qhat;
        if (t < 0) {                                      /* subtracted too much: add back */
            q[j]--;
            uint64_t c = 0;
            for (size_t i = 0; i < n; i++) {
                c += (uint64_t)un[i + j] + vn[i];
                un[i + j] = (uint32_t)c;
                c >>= 32;
            }
            un[j + n] = (uint32_t)((uint64_t)un[j + n] + c);
        }
    }
    for (size_t i = 0; i < n; i++)                        /* unnormalize the remainder */
        r[i] = (uint32_t)(((((uint64_t)un[i + 1]) << 32) | un[i]) >> s);
    free(vn);
    free(un);
    return true;
}

bool bi_divmod(BigInt *q, BigInt *mo, const BigInt *a, const BigInt *b)
{
    BigInt Q, R;
    bi_init(&Q);
    bi_init(&R);
    if (mag_cmp(a->d, a->len, b->d, b->len) < 0) {        /* |a| < |b|: quotient 0, remainder a */
        if (!bi_copy(&R, a)) return false;
    } else {
        if (!reserve(&Q, a->len - b->len + 1) || !reserve(&R, b->len)) { bi_free(&Q); bi_free(&R); return false; }
        if (!mag_divmod(Q.d, R.d, a->d, a->len, b->d, b->len)) { bi_free(&Q); bi_free(&R); return false; }
        Q.len = a->len - b->len + 1;
        Q.sign = 1;
        R.len = b->len;
        R.sign = a->sign;
        trim(&Q);
        trim(&R);
        if (Q.len) Q.sign = a->sign * b->sign;
    }
    /* turn truncated division into floor division: remainder takes the sign of b */
    if (R.sign != 0 && R.sign != b->sign) {
        BigInt one;
        bi_init(&one);
        if (!bi_set_i64(&one, 1) || !bi_sub(&Q, &Q, &one) || !bi_add(&R, &R, b)) {
            bi_free(&one); bi_free(&Q); bi_free(&R);
            return false;
        }
        bi_free(&one);
    }
    if (q) take(q, &Q); else bi_free(&Q);
    if (mo) take(mo, &R); else bi_free(&R);
    return true;
}

bool bi_pow(BigInt *r, const BigInt *base, uint64_t exp)
{
    BigInt result, b;
    bi_init(&result);
    bi_init(&b);
    if (!bi_set_i64(&result, 1) || !bi_copy(&b, base)) goto oom;
    while (exp) {
        if (exp & 1) { if (!bi_mul(&result, &result, &b)) goto oom; }
        exp >>= 1;
        if (exp) { if (!bi_mul(&b, &b, &b)) goto oom; }
    }
    bi_free(&b);
    take(r, &result);
    return true;
oom:
    bi_free(&result);
    bi_free(&b);
    return false;
}

/* ---------- decimal text ---------- */

static bool mul_small_add(BigInt *x, uint32_t mul, uint32_t add)
{
    if (!reserve(x, x->len + 1)) return false;
    uint64_t carry = add;
    for (size_t i = 0; i < x->len; i++) {
        carry += (uint64_t)x->d[i] * mul;
        x->d[i] = (uint32_t)carry;
        carry >>= 32;
    }
    if (carry) x->d[x->len++] = (uint32_t)carry;
    if (x->len) x->sign = 1;
    return true;
}

bool bi_from_dec(BigInt *r, const char *s, size_t n, bool *bad_syntax)
{
    if (bad_syntax) *bad_syntax = false;
    size_t i = 0;
    int sign = 1;
    if (i < n && (s[i] == '+' || s[i] == '-')) { if (s[i] == '-') sign = -1; i++; }
    if (i == n) { if (bad_syntax) *bad_syntax = true; return false; }
    for (size_t k = i; k < n; k++)
        if (s[k] < '0' || s[k] > '9') { if (bad_syntax) *bad_syntax = true; return false; }
    BigInt t;
    bi_init(&t);
    while (i < n) {
        size_t chunk = n - i < 9 ? n - i : 9;
        uint32_t val = 0, mul = 1;
        for (size_t k = 0; k < chunk; k++) { val = val * 10 + (uint32_t)(s[i + k] - '0'); mul *= 10; }
        if (!mul_small_add(&t, mul, val)) { bi_free(&t); return false; }
        i += chunk;
    }
    trim(&t);
    if (t.len) t.sign = sign;
    take(r, &t);
    return true;
}

bool bi_to_dec(const BigInt *x, StrBuf *out)
{
    if (!x->sign) return sb_append_char(out, '0');
    size_t n = x->len;
    uint32_t *m = malloc(n * sizeof(uint32_t));
    /* at most 10 decimal digits per 32-bit limb, produced as 9-digit chunks */
    size_t max_chunks = n * 10 / 9 + 2;
    uint32_t *chunks = malloc(max_chunks * sizeof(uint32_t));
    if (!m || !chunks) { free(m); free(chunks); return false; }
    memcpy(m, x->d, n * sizeof(uint32_t));
    size_t nc = 0;
    while (n) {
        uint64_t rem = 0;
        for (size_t j = n; j-- > 0;) {
            uint64_t cur = (rem << 32) | m[j];
            m[j] = (uint32_t)(cur / 1000000000u);
            rem = cur % 1000000000u;
        }
        chunks[nc++] = (uint32_t)rem;
        while (n && m[n - 1] == 0) n--;
    }
    bool ok = true;
    if (x->sign < 0) ok = sb_append_char(out, '-');
    char buf[16];
    for (size_t i = nc; ok && i-- > 0;) {
        int k = 0;
        uint32_t c = chunks[i];
        char tmp[10];
        do { tmp[k++] = (char)('0' + c % 10); c /= 10; } while (c);
        if (i != nc - 1) while (k < 9) tmp[k++] = '0';     /* inner chunks keep leading zeros */
        for (int j = 0; j < k; j++) buf[j] = tmp[k - 1 - j];
        ok = sb_append(out, buf, (size_t)k);
    }
    free(m);
    free(chunks);
    return ok;
}

/* ---------- to double, correctly rounded ---------- */

/* Top `want` bits of the magnitude as an integer, and whether any lower bit is set. */
static uint64_t top_bits(const BigInt *x, size_t bitlen, size_t want, bool *sticky)
{
    size_t shift = bitlen > want ? bitlen - want : 0;
    uint64_t v = 0;
    for (size_t bit = bitlen; bit-- > shift;)
        v = (v << 1) | ((x->d[bit / 32] >> (bit % 32)) & 1u);
    bool st = false;
    for (size_t i = 0; i < shift / 32 && !st; i++) if (x->d[i]) st = true;
    if (!st && shift % 32) {
        uint32_t mask = (uint32_t)((1ull << (shift % 32)) - 1);
        if (x->d[shift / 32] & mask) st = true;
    }
    *sticky = st;
    return v;
}

/* mant has `bits` significant bits (bits > 53); round it to 53 bits, half to even, considering sticky */
static double round_to_double(uint64_t mant, size_t bits, bool sticky, long exp2, bool *overflow)
{
    size_t extra = bits - 53;
    uint64_t discarded = mant & ((1ull << extra) - 1);
    uint64_t half = 1ull << (extra - 1);
    mant >>= extra;
    if (discarded > half || (discarded == half && (sticky || (mant & 1)))) mant++;
    double d = ldexp((double)mant, (int)(exp2 + (long)extra));
    if (isinf(d)) { if (overflow) *overflow = true; }
    return d;
}

double bi_to_double(const BigInt *x, bool *overflow)
{
    if (overflow) *overflow = false;
    size_t bl = bi_bitlen(x);
    if (bl == 0) return 0.0;
    if (bl > 1100) { if (overflow) *overflow = true; return x->sign < 0 ? -HUGE_VAL : HUGE_VAL; }
    double d;
    if (bl <= 53) {
        bool st;
        d = (double)top_bits(x, bl, bl, &st);
    } else {
        bool st;
        size_t keep = bl < 55 ? bl : 55;           /* 54-bit numbers have only one extra bit */
        uint64_t top = top_bits(x, bl, keep, &st);
        d = round_to_double(top, keep, st, (long)(bl - keep), overflow);
    }
    return x->sign < 0 ? -d : d;
}

static bool shl(BigInt *r, const BigInt *a, size_t bits)
{
    size_t limbs = bits / 32, sh = bits % 32;
    BigInt t;
    bi_init(&t);
    if (!reserve(&t, a->len + limbs + 1)) return false;
    memset(t.d, 0, (a->len + limbs + 1) * sizeof(uint32_t));
    for (size_t i = 0; i < a->len; i++) {
        uint64_t v = (uint64_t)a->d[i] << sh;
        t.d[i + limbs] |= (uint32_t)v;
        t.d[i + limbs + 1] |= (uint32_t)(v >> 32);
    }
    t.len = a->len + limbs + 1;
    t.sign = a->sign;
    trim(&t);
    take(r, &t);
    return true;
}

bool bi_truediv(const BigInt *a, const BigInt *b, double *out, bool *overflow)
{
    if (overflow) *overflow = false;
    int sign = a->sign * b->sign;
    size_t la = bi_bitlen(a), lb = bi_bitlen(b);
    if (la == 0) { *out = b->sign < 0 ? -0.0 : 0.0; return true; }   /* like the reference: 0 / -5 is -0.0 */
    if (la <= 53 && lb <= 53) {                     /* both exact as doubles: IEEE division rounds correctly */
        bool o;
        *out = bi_to_double(a, &o) / bi_to_double(b, &o);
        return true;
    }
    /* scale so that the integer quotient has 55..56 bits, then round with a sticky remainder bit */
    long shift = (long)la - (long)lb - 55;
    BigInt A, Bv, Q, R;
    bi_init(&A); bi_init(&Bv); bi_init(&Q); bi_init(&R);
    bool ok = bi_copy(&A, a) && bi_copy(&Bv, b);
    if (ok) { A.sign = A.len ? 1 : 0; Bv.sign = 1; }
    if (ok && shift < 0) ok = shl(&A, &A, (size_t)(-shift));
    if (ok && shift > 0) ok = shl(&Bv, &Bv, (size_t)shift);
    if (ok) ok = bi_divmod(&Q, &R, &A, &Bv);
    if (ok) {
        size_t ql = bi_bitlen(&Q);
        bool st;
        uint64_t qv = top_bits(&Q, ql, ql, &st);   /* Q has at most 56 bits */
        double d = round_to_double(qv, ql, R.sign != 0, shift, overflow);
        *out = sign < 0 ? -d : d;
    }
    bi_free(&A); bi_free(&Bv); bi_free(&Q); bi_free(&R);
    return ok;
}

/* ---------- bits (since 1.4) ---------- */

/* n limbs of x in two's complement (n > x->len, so the top limb holds the sign) */
static void to_twos(uint32_t *t, const BigInt *x, size_t n)
{
    for (size_t i = 0; i < n; i++) t[i] = i < x->len ? x->d[i] : 0;
    if (x->sign >= 0) return;
    uint64_t carry = 1;                      /* -m = ~m + 1 */
    for (size_t i = 0; i < n; i++) {
        carry += (uint32_t)~t[i];
        t[i] = (uint32_t)carry;
        carry >>= 32;
    }
}

/* t (n limbs, two's complement) into r */
static void from_twos(BigInt *r, uint32_t *t, size_t n)
{
    bool neg = n && (t[n - 1] >> 31);
    if (neg) {
        uint64_t carry = 1;
        for (size_t i = 0; i < n; i++) {
            carry += (uint32_t)~t[i];
            t[i] = (uint32_t)carry;
            carry >>= 32;
        }
    }
    free(r->d);
    r->d = t;
    r->cap = n;
    r->len = n;
    r->sign = neg ? -1 : 1;
    trim(r);
}

bool bi_bitop(BigInt *r, const BigInt *a, const BigInt *b, char op)
{
    size_t n = (a->len > b->len ? a->len : b->len) + 1;
    uint32_t *x = malloc(n * sizeof(uint32_t)), *y = malloc(n * sizeof(uint32_t));
    if (!x || !y) { free(x); free(y); return false; }
    to_twos(x, a, n);
    to_twos(y, b, n);
    for (size_t i = 0; i < n; i++)
        x[i] = op == '&' ? (x[i] & y[i]) : op == '|' ? (x[i] | y[i]) : (x[i] ^ y[i]);
    free(y);
    from_twos(r, x, n);
    return true;
}

bool bi_shl(BigInt *r, const BigInt *a, uint64_t bits)
{
    if (!a->sign) { free(r->d); bi_init(r); return true; }
    if (bits / 32 > SIZE_MAX / sizeof(uint32_t) - a->len - 2) return false;
    return shl(r, a, (size_t)bits);
}

bool bi_shr(BigInt *r, const BigInt *a, uint64_t bits)
{
    /* floor(a / 2^bits): |a| >> bits for a >= 0; -(((|a| - 1) >> bits) + 1) for a < 0 */
    BigInt m;
    bi_init(&m);
    if (!bi_copy(&m, a)) return false;
    m.sign = m.len ? 1 : 0;
    if (a->sign < 0) {
        BigInt one;
        bi_init(&one);
        bool ok = bi_set_i64(&one, 1) && bi_sub(&m, &m, &one);
        bi_free(&one);
        if (!ok) { bi_free(&m); return false; }
    }
    uint64_t limbs = bits / 32;
    unsigned sh = (unsigned)(bits % 32);
    if (limbs >= m.len) { m.len = 0; }
    else {
        size_t nl = m.len - (size_t)limbs;
        for (size_t i = 0; i < nl; i++) {
            uint64_t lo = m.d[i + limbs], hi = i + 1 < nl ? m.d[i + limbs + 1] : 0;
            m.d[i] = (uint32_t)(((hi << 32) | lo) >> sh);
        }
        m.len = nl;
    }
    trim(&m);
    if (m.len) m.sign = 1;
    if (a->sign < 0) {
        BigInt one;
        bi_init(&one);
        bool ok = bi_set_i64(&one, 1) && bi_add(&m, &m, &one);
        bi_free(&one);
        if (!ok) { bi_free(&m); return false; }
        m.sign = -1;
    }
    take(r, &m);
    return true;
}

static int digit_of(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'z') return c - 'a' + 10;
    if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
    return 99;
}

bool bi_from_base(BigInt *r, const char *s, size_t n, int base)
{
    uint32_t big = (uint32_t)base;
    int per = 1;                              /* digits per chunk: base^per fits in 32 bits */
    while ((uint64_t)big * (uint32_t)base <= UINT32_MAX) { big *= (uint32_t)base; per++; }
    BigInt t;
    bi_init(&t);
    for (size_t i = 0; i < n;) {
        uint32_t val = 0, mul = 1;
        for (int k = 0; k < per && i < n; k++, i++) {
            val = val * (uint32_t)base + (uint32_t)digit_of(s[i]);
            mul *= (uint32_t)base;
        }
        if (!mul_small_add(&t, mul, val)) { bi_free(&t); return false; }
    }
    trim(&t);
    take(r, &t);
    return true;
}

bool bi_to_base(const BigInt *x, StrBuf *out, int base)
{
    if (base == 10) return bi_to_dec(x, out);
    if (!x->sign) return sb_append_char(out, '0');
    uint32_t big = (uint32_t)base;
    int per = 1;
    while ((uint64_t)big * (uint32_t)base <= UINT32_MAX) { big *= (uint32_t)base; per++; }
    size_t n = x->len;
    uint32_t *m = malloc(n * sizeof(uint32_t));
    size_t max_chunks = n * 32 + 2;           /* at least one bit per digit */
    uint32_t *chunks = malloc(max_chunks / (size_t)per * sizeof(uint32_t) + 2 * sizeof(uint32_t));
    if (!m || !chunks) { free(m); free(chunks); return false; }
    memcpy(m, x->d, n * sizeof(uint32_t));
    size_t nc = 0;
    while (n) {
        uint64_t rem = 0;
        for (size_t j = n; j-- > 0;) {
            uint64_t cur = (rem << 32) | m[j];
            m[j] = (uint32_t)(cur / big);
            rem = cur % big;
        }
        chunks[nc++] = (uint32_t)rem;
        while (n && m[n - 1] == 0) n--;
    }
    static const char DIG[] = "0123456789abcdefghijklmnopqrstuvwxyz";
    bool ok = true;
    if (x->sign < 0) ok = sb_append_char(out, '-');
    for (size_t i = nc; ok && i-- > 0;) {
        char tmp[40];
        int k = 0;
        uint32_t c = chunks[i];
        do { tmp[k++] = DIG[c % (uint32_t)base]; c /= (uint32_t)base; } while (c);
        if (i != nc - 1) while (k < per) tmp[k++] = '0';
        for (int j = k; ok && j-- > 0;) ok = sb_append_char(out, tmp[j]);
    }
    free(m);
    free(chunks);
    return ok;
}
