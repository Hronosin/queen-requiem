#include "numfmt.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* p decimal digits (as text, exactly p of them, first non-zero) times 10^exp10 -> double */
static double read_back(const char *digits, int exp10)
{
    char buf[64];
    snprintf(buf, sizeof buf, "%se%d", digits, exp10);
    return strtod(buf, NULL);
}

/* digits += delta (+1 or -1) in the last place; keeps exactly p digits by adjusting exp10.
 * Returns false if the candidate isn't a valid p-digit number. */
static bool step_digits(char *digits, int p, int *exp10, int delta)
{
    int i = p - 1;
    if (delta > 0) {
        while (i >= 0 && digits[i] == '9') digits[i--] = '0';
        if (i < 0) {                       /* 999 + 1 = 1000: becomes 100 with exponent + 1 */
            digits[0] = '1';
            for (int k = 1; k < p; k++) digits[k] = '0';
            (*exp10)++;
            return true;
        }
        digits[i]++;
        return true;
    }
    while (i >= 0 && digits[i] == '0') digits[i--] = '9';
    if (i < 0) return false;
    digits[i]--;
    if (digits[0] == '0') {                /* 100 - 1 = 099: becomes 999 with exponent - 1 */
        if (p == 1) return false;
        memmove(digits, digits + 1, (size_t)(p - 1));
        digits[p - 1] = '9';
        (*exp10)--;
    }
    return true;
}

/* Shortest decimal digits that round-trip, and among those the closest to the true value — the same
 * digits the reference engine prints. For each length p = 1..17 the correctly rounded p digits are
 * tried first; if they don't read back, their neighbours one unit away are tried too, because near a
 * power of two the rounding interval is lopsided and the neighbour can round-trip when the closest
 * string doesn't (2^-24 prints as 5.960464477539063e-08, not 5.9604644775390625e-08). */
static void shortest_digits(double d, char *digits, int *ndigits, int *decpt)
{
    char buf[64];
    for (int p = 1; p <= 17; p++) {
        snprintf(buf, sizeof buf, "%.*e", p - 1, d);
        char m[32];
        int n = 0;
        for (char *c = buf; *c && *c != 'e'; c++)
            if (*c >= '0' && *c <= '9') m[n++] = *c;
        m[n] = '\0';
        int exp10 = atoi(strchr(buf, 'e') + 1) - (p - 1);   /* value = M * 10^exp10, M has p digits */
        bool found = read_back(m, exp10) == d;
        if (!found && p < 17) {
            double back = read_back(m, exp10);
            int first = back < d ? +1 : -1;             /* try the neighbour on d's side first */
            for (int attempt = 0; attempt < 2 && !found; attempt++) {
                int delta = attempt == 0 ? first : -first;
                char cand[32];
                memcpy(cand, m, (size_t)p + 1);
                int ce = exp10;
                if (step_digits(cand, p, &ce, delta) && read_back(cand, ce) == d) {
                    memcpy(m, cand, (size_t)p + 1);
                    exp10 = ce;
                    found = true;
                }
            }
        }
        if (found || p == 17) {
            while (n > 1 && m[n - 1] == '0') { n--; exp10++; }
            m[n] = '\0';
            memcpy(digits, m, (size_t)n + 1);
            *ndigits = n;
            *decpt = exp10 + n;                          /* value = 0.DIGITS * 10^decpt */
            return;
        }
    }
}

bool fmt_double_repr(double d, StrBuf *out)
{
    if (isnan(d)) return sb_append_cstr(out, "nan");
    if (isinf(d)) return sb_append_cstr(out, d < 0 ? "-inf" : "inf");
    bool ok = true;
    if (signbit(d)) { ok = sb_append_char(out, '-'); d = -d; }
    if (d == 0.0) return ok && sb_append_cstr(out, "0.0");

    char digits[32];
    int n, decpt;
    shortest_digits(d, digits, &n, &decpt);

    if (decpt <= -4 || decpt > 16) {                      /* exponent form: 1e+16, 1.5e-05 */
        ok = ok && sb_append_char(out, digits[0]);
        if (n > 1) ok = ok && sb_append_char(out, '.') && sb_append(out, digits + 1, (size_t)(n - 1));
        int e = decpt - 1;
        char eb[16];
        snprintf(eb, sizeof eb, "e%c%02d", e < 0 ? '-' : '+', e < 0 ? -e : e);
        return ok && sb_append_cstr(out, eb);
    }
    if (decpt <= 0) {                                     /* 0.000ddd */
        ok = ok && sb_append_cstr(out, "0.");
        for (int i = 0; i < -decpt && ok; i++) ok = sb_append_char(out, '0');
        return ok && sb_append(out, digits, (size_t)n);
    }
    if (decpt < n) {                                      /* ddd.ddd */
        return ok && sb_append(out, digits, (size_t)decpt) && sb_append_char(out, '.')
                  && sb_append(out, digits + decpt, (size_t)(n - decpt));
    }
    ok = ok && sb_append(out, digits, (size_t)n);         /* ddd000.0 */
    for (int i = n; i < decpt && ok; i++) ok = sb_append_char(out, '0');
    return ok && sb_append_cstr(out, ".0");
}
