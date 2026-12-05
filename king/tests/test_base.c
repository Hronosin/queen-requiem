/* Unit tests for the KING v1 base layer. Built with AddressSanitizer + UndefinedBehaviorSanitizer. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/base.h"
#include "../src/bigint.h"
#include "../src/numfmt.h"

static int failures = 0, checks = 0;

#define CHECK(cond) do { checks++; if (!(cond)) { failures++; \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void check_str(const char *got, const char *want, int line)
{
    checks++;
    if (strcmp(got, want) != 0) {
        failures++;
        fprintf(stderr, "FAIL line %d: got \"%s\", want \"%s\"\n", line, got, want);
    }
}
#define CHECK_STR(got, want) check_str((got), (want), __LINE__)

static void test_strbuf(void)
{
    StrBuf sb;
    sb_init(&sb);
    CHECK_STR(sb_cstr(&sb), "");
    for (int i = 0; i < 1000; i++) CHECK(sb_append_cstr(&sb, "ab"));
    CHECK(sb.len == 2000);
    CHECK(sb.data[2000] == '\0');
    sb_clear(&sb);
    CHECK(sb.len == 0);
    CHECK(sb_append(&sb, "x\0y", 3));
    CHECK(sb.len == 3 && sb.data[1] == '\0' && sb.data[2] == 'y');
    sb_free(&sb);
}

static void test_vec(void)
{
    struct { int *data; size_t len, cap; } v = {0};
    for (int i = 0; i < 10000; i++) CHECK(VEC_PUSH(v, i * 3));
    CHECK(v.len == 10000);
    CHECK(v.data[0] == 0 && v.data[9999] == 29997);
    VEC_FREE(v);
    CHECK(v.data == NULL && v.len == 0);
}

static void test_utf8(void)
{
    const char *s = "aб€😀";                 /* 1, 2, 3, 4 bytes */
    size_t n = strlen(s);
    CHECK(n == 10);
    CHECK(utf8_valid(s, n));
    CHECK(utf8_length(s, n) == 4);
    CHECK(utf8_offset(s, n, 0) == 0);
    CHECK(utf8_offset(s, n, 1) == 1);
    CHECK(utf8_offset(s, n, 2) == 3);
    CHECK(utf8_offset(s, n, 3) == 6);
    CHECK(utf8_offset(s, n, 4) == (size_t)-1);
    uint32_t cp;
    CHECK(utf8_decode(s + 6, n - 6, &cp) == 4 && cp == 0x1F600);
    CHECK(utf8_decode(s + 1, n - 1, &cp) == 2 && cp == 0x0431);
    /* invalid: lone continuation, overlong "/", surrogate, truncated, beyond U+10FFFF */
    CHECK(!utf8_valid("\x80", 1));
    CHECK(!utf8_valid("\xC0\xAF", 2));
    CHECK(!utf8_valid("\xED\xA0\x80", 3));
    CHECK(!utf8_valid("\xE2\x82", 2));
    CHECK(!utf8_valid("\xF4\x90\x80\x80", 4));
    CHECK(!utf8_valid("\xFF", 1));
    char out[4];
    for (uint32_t c = 0; c <= 0x10FFFF; c += (c < 0x3000 ? 1 : 97)) {
        int k = utf8_encode(c, out);
        if (c >= 0xD800 && c <= 0xDFFF) { CHECK(k == 0); continue; }
        uint32_t back;
        CHECK(k > 0 && utf8_decode(out, (size_t)k, &back) == k && back == c);
    }
    CHECK(utf8_encode(0x110000, out) == 0);
}

static void test_strmap(void)
{
    StrMap m;
    strmap_init(&m);
    char key[32];
    for (int i = 0; i < 5000; i++) {
        snprintf(key, sizeof key, "key-%d", i);
        CHECK(strmap_set(&m, key, strlen(key), (void *)(intptr_t)(i + 1)));
    }
    CHECK(m.count == 5000);
    CHECK(strmap_set(&m, "key-7", 5, (void *)(intptr_t)777));    /* overwrite keeps count */
    CHECK(m.count == 5000);
    void *v;
    CHECK(strmap_get(&m, "key-7", 5, &v) && (intptr_t)v == 777);
    CHECK(strmap_get(&m, "key-4999", 8, &v) && (intptr_t)v == 5000);
    CHECK(!strmap_get(&m, "nope", 4, &v));
    CHECK(strcmp(m.order[0], "key-0") == 0 && strcmp(m.order[4999], "key-4999") == 0);
    CHECK(strmap_set(&m, "ключ", strlen("ключ"), NULL));
    CHECK(strmap_get(&m, "ключ", strlen("ключ"), &v) && v == NULL);
    strmap_free(&m);
}

static const char *dec(const BigInt *x, StrBuf *sb)
{
    sb_clear(sb);
    bi_to_dec(x, sb);
    return sb_cstr(sb);
}

static void parse(BigInt *x, const char *s)
{
    bool bad;
    if (!bi_from_dec(x, s, strlen(s), &bad)) { fprintf(stderr, "parse failed: %s\n", s); exit(2); }
}

static void test_bigint(void)
{
    StrBuf sb;
    sb_init(&sb);
    BigInt a, b, r, q;
    bi_init(&a); bi_init(&b); bi_init(&r); bi_init(&q);

    CHECK(bi_set_i64(&a, INT64_MIN));
    CHECK_STR(dec(&a, &sb), "-9223372036854775808");
    int64_t v;
    CHECK(bi_fits_i64(&a, &v) && v == INT64_MIN);
    CHECK(bi_set_i64(&b, 1));
    CHECK(bi_sub(&r, &a, &b));
    CHECK_STR(dec(&r, &sb), "-9223372036854775809");
    CHECK(!bi_fits_i64(&r, NULL));
    CHECK(bi_set_i64(&a, 0));
    CHECK_STR(dec(&a, &sb), "0");
    CHECK(a.sign == 0);

    parse(&a, "123456789012345678901234567890");
    parse(&b, "-987654321098765432109876543210");
    CHECK(bi_mul(&r, &a, &b));
    CHECK_STR(dec(&r, &sb), "-121932631137021795226185032733622923332237463801111263526900");
    CHECK(bi_add(&r, &a, &b));
    CHECK_STR(dec(&r, &sb), "-864197532086419753208641975320");
    CHECK(bi_add(&a, &a, &a));                                  /* aliasing */
    CHECK_STR(dec(&a, &sb), "246913578024691357802469135780");

    /* floor division: -7 // 2 = -4, -7 % 2 = 1;  7 // -2 = -4, 7 % -2 = -1 */
    CHECK(bi_set_i64(&a, -7) && bi_set_i64(&b, 2) && bi_divmod(&q, &r, &a, &b));
    CHECK_STR(dec(&q, &sb), "-4");
    CHECK_STR(dec(&r, &sb), "1");
    CHECK(bi_set_i64(&a, 7) && bi_set_i64(&b, -2) && bi_divmod(&q, &r, &a, &b));
    CHECK_STR(dec(&q, &sb), "-4");
    CHECK_STR(dec(&r, &sb), "-1");

    CHECK(bi_set_i64(&a, 2) && bi_pow(&r, &a, 20000));
    sb_clear(&sb);
    CHECK(bi_to_dec(&r, &sb) && sb.len == 6021);                /* the spec's own example */
    CHECK(bi_set_i64(&a, 10) && bi_pow(&r, &a, 30) && bi_set_i64(&b, 1) && bi_add(&r, &r, &b));
    CHECK_STR(dec(&r, &sb), "1000000000000000000000000000001");

    bool bad;
    CHECK(!bi_from_dec(&a, "12x", 3, &bad) && bad);
    CHECK(!bi_from_dec(&a, "-", 1, &bad) && bad);
    CHECK(bi_from_dec(&a, "-000", 4, &bad) && a.sign == 0);

    /* conversions to double */
    bool ovf;
    parse(&a, "9007199254740993");                              /* 2^53 + 1: ties to even -> 2^53 */
    CHECK(bi_to_double(&a, &ovf) == 9007199254740992.0 && !ovf);
    parse(&a, "9007199254740995");                              /* 2^53 + 3: ties to even -> 2^53 + 4 */
    CHECK(bi_to_double(&a, &ovf) == 9007199254740996.0);
    CHECK(bi_set_i64(&a, 10) && bi_pow(&a, &a, 400));
    bi_to_double(&a, &ovf);
    CHECK(ovf);
    double d;
    CHECK(bi_set_i64(&b, 3) && bi_truediv(&a, &b, &d, &ovf) && ovf);    /* (10**400) / 3 overflows */
    CHECK(bi_set_i64(&a, 10) && bi_pow(&a, &a, 30) && bi_set_i64(&b, 7) && bi_truediv(&a, &b, &d, &ovf));
    CHECK(d == 1.4285714285714286e+29 && !ovf);

    bi_free(&a); bi_free(&b); bi_free(&r); bi_free(&q);
    sb_free(&sb);
}

static void test_numfmt(void)
{
    struct { double d; const char *want; } cases[] = {
        {0.1 + 0.2, "0.30000000000000004"}, {1.5, "1.5"}, {2.0, "2.0"}, {-0.0, "-0.0"}, {0.0, "0.0"},
        {1e16, "1e+16"}, {1e15, "1000000000000000.0"}, {123456789.125, "123456789.125"},
        {0.0001, "0.0001"}, {0.00001, "1e-05"}, {1.5e-7, "1.5e-07"}, {1e22, "1e+22"},
        {1.2345e100, "1.2345e+100"}, {5e-324, "5e-324"}, {1.7976931348623157e308, "1.7976931348623157e+308"},
        {1.0 / 3.0, "0.3333333333333333"}, {-2.5, "-2.5"}, {100.0, "100.0"}, {1e-4 * 3, "0.00030000000000000003"},
    };
    StrBuf sb;
    sb_init(&sb);
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        sb_clear(&sb);
        CHECK(fmt_double_repr(cases[i].d, &sb));
        CHECK_STR(sb_cstr(&sb), cases[i].want);
    }
    sb_free(&sb);
}

int main(void)
{
    test_strbuf();
    test_vec();
    test_utf8();
    test_strmap();
    test_bigint();
    test_numfmt();
    printf("%s %d/%d checks passed\n", failures ? "FAIL" : "ok", checks - failures, checks);
    return failures ? 1 : 0;
}
