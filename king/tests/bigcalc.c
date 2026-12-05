/* A tiny calculator over the base layer, driven by tests/diff_test.py: it reads one operation per line
 * and prints one result per line, so thousands of random cases can be compared with the reference. */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/bigint.h"
#include "../src/numfmt.h"

static void print_big(const BigInt *x)
{
    StrBuf sb;
    sb_init(&sb);
    bi_to_dec(x, &sb);
    fputs(sb_cstr(&sb), stdout);
    sb_free(&sb);
}

static void print_double(double d, bool overflow)
{
    if (overflow) { fputs("OVERFLOW", stdout); return; }
    StrBuf sb;
    sb_init(&sb);
    fmt_double_repr(d, &sb);
    fputs(sb_cstr(&sb), stdout);
    sb_free(&sb);
}

static void parse(BigInt *x, const char *s)
{
    bool bad;
    if (!bi_from_dec(x, s, strlen(s), &bad)) { printf("PARSE_ERROR %s\n", s); exit(2); }
}

int main(void)
{
    static char line[1 << 20];
    BigInt a, b, r, m;
    bi_init(&a); bi_init(&b); bi_init(&r); bi_init(&m);
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\n")] = '\0';
        char *op = strtok(line, " ");
        char *x = strtok(NULL, " ");
        char *y = strtok(NULL, " ");
        if (!op) continue;
        if (strcmp(op, "repr") == 0) {               /* repr <hex bits of a double> */
            uint64_t bits = strtoull(x, NULL, 16);
            double d;
            memcpy(&d, &bits, sizeof d);
            print_double(d, false);
        } else if (strcmp(op, "todouble") == 0) {
            bool o;
            parse(&a, x);
            double d = bi_to_double(&a, &o);
            print_double(d, o);
        } else if (strcmp(op, "pow") == 0) {
            parse(&a, x);
            bi_pow(&r, &a, strtoull(y, NULL, 10));
            print_big(&r);
        } else if (strcmp(op, "shl") == 0 || strcmp(op, "shr") == 0) {   /* shl <a> <bits> (1.4) */
            parse(&a, x);
            uint64_t n = strtoull(y, NULL, 10);
            if (op[2] == 'l') bi_shl(&r, &a, n); else bi_shr(&r, &a, n);
            print_big(&r);
        } else if (strcmp(op, "tobase") == 0) {      /* tobase <a> <base> */
            parse(&a, x);
            StrBuf sb;
            sb_init(&sb);
            bi_to_base(&a, &sb, atoi(y));
            fputs(sb_cstr(&sb), stdout);
            sb_free(&sb);
        } else if (strcmp(op, "frombase") == 0) {    /* frombase <digits> <base> */
            bi_from_base(&a, x, strlen(x), atoi(y));
            print_big(&a);
        } else {
            parse(&a, x);
            parse(&b, y);
            if (strcmp(op, "add") == 0) { bi_add(&r, &a, &b); print_big(&r); }
            else if (strcmp(op, "sub") == 0) { bi_sub(&r, &a, &b); print_big(&r); }
            else if (strcmp(op, "mul") == 0) { bi_mul(&r, &a, &b); print_big(&r); }
            else if (strcmp(op, "and") == 0) { bi_bitop(&r, &a, &b, '&'); print_big(&r); }
            else if (strcmp(op, "or") == 0) { bi_bitop(&r, &a, &b, '|'); print_big(&r); }
            else if (strcmp(op, "xor") == 0) { bi_bitop(&r, &a, &b, '~'); print_big(&r); }
            else if (strcmp(op, "cmp") == 0) { printf("%d", bi_cmp(&a, &b)); }
            else if (strcmp(op, "divmod") == 0) {
                bi_divmod(&r, &m, &a, &b);
                print_big(&r); putchar(' '); print_big(&m);
            } else if (strcmp(op, "truediv") == 0) {
                double d;
                bool o;
                bi_truediv(&a, &b, &d, &o);
                print_double(d, o);
            } else { printf("UNKNOWN %s", op); }
        }
        putchar('\n');
    }
    bi_free(&a); bi_free(&b); bi_free(&r); bi_free(&m);
    return 0;
}
