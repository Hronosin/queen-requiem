/* KING v1 — unlimited whole numbers (spec §5, decision D-030).
 * VMOON keeps small numbers as plain int64 and switches to BigInt only on overflow; the switch never
 * changes a result. Sign + magnitude, little-endian 32-bit limbs. No dependencies, no C UB.
 *
 * All functions that produce a BigInt return false on out-of-memory. Result arguments may alias inputs. */
#ifndef KING_BIGINT_H
#define KING_BIGINT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "base.h"

typedef struct {
    int sign;       /* -1, 0, +1; zero has sign 0 and len 0 */
    size_t len;     /* used limbs, most significant limb is non-zero */
    size_t cap;
    uint32_t *d;
} BigInt;

void bi_init(BigInt *x);
void bi_free(BigInt *x);
bool bi_copy(BigInt *dst, const BigInt *src);
bool bi_set_i64(BigInt *x, int64_t v);
bool bi_fits_i64(const BigInt *x, int64_t *out);
size_t bi_bitlen(const BigInt *x);          /* bits of the magnitude; 0 for zero */

int bi_cmp(const BigInt *a, const BigInt *b);  /* -1, 0, 1 */

bool bi_add(BigInt *r, const BigInt *a, const BigInt *b);
bool bi_sub(BigInt *r, const BigInt *a, const BigInt *b);
bool bi_mul(BigInt *r, const BigInt *a, const BigInt *b);
/* Floor division like QUEEN's (and Python's): q = floor(a / b), m = a - q*b has the sign of b.
 * b must not be zero (the caller reports division by zero). q or m may be NULL. */
bool bi_divmod(BigInt *q, BigInt *m, const BigInt *a, const BigInt *b);
bool bi_pow(BigInt *r, const BigInt *base, uint64_t exp);
bool bi_neg(BigInt *r, const BigInt *a);

/* Decimal text: optional sign, digits only. Returns false on bad syntax or OOM (*bad_syntax tells which). */
bool bi_from_dec(BigInt *r, const char *s, size_t n, bool *bad_syntax);
bool bi_to_dec(const BigInt *x, StrBuf *out);
/* Digits in a base from 2 to 36 (since 1.4): no sign, no prefix, digits 0-9 and letters of either case; the text is
 * checked by the caller. Out: lowercase letters, a '-' for negatives. */
bool bi_from_base(BigInt *r, const char *s, size_t n, int base);
bool bi_to_base(const BigInt *x, StrBuf *out, int base);

/* Bits (since 1.4), as if every number had infinitely many bits in two's complement: -1 is ...1111.
 * op is '&', '|' or '~' (xor). Shifts: a << n multiplies by 2^n, a >> n is floor(a / 2^n). */
bool bi_bitop(BigInt *r, const BigInt *a, const BigInt *b, char op);
bool bi_shl(BigInt *r, const BigInt *a, uint64_t bits);
bool bi_shr(BigInt *r, const BigInt *a, uint64_t bits);

/* Correctly rounded (round-half-to-even) conversion; *overflow is set if the value is beyond double range. */
double bi_to_double(const BigInt *x, bool *overflow);
/* Correctly rounded a / b as a double (b != 0). */
bool bi_truediv(const BigInt *a, const BigInt *b, double *out, bool *overflow);

#endif
