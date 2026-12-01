/* Test driver for difflib.c: reads blocks of lines — cutoff, word, candidate count, candidates — and prints
 * the index get_close_matches would pick (-1 for none). Texts are hex-encoded UTF-8 to survive any bytes. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vm.h"

static size_t unhex(const char *h, char *out)
{
    size_t n = 0;
    for (; h[0] && h[1] && h[0] != '\n'; h += 2) {
        unsigned v;
        sscanf(h, "%2x", &v);
        out[n++] = (char)v;
    }
    return n;
}

int main(void)
{
    static char line[1 << 16];
    while (fgets(line, sizeof line, stdin)) {
        double cutoff = strtod(line, NULL);
        static char word[1 << 15];
        if (!fgets(line, sizeof line, stdin)) return 1;
        size_t wn = unhex(line, word);
        if (!fgets(line, sizeof line, stdin)) return 1;
        size_t n = (size_t)strtoul(line, NULL, 10);
        Str *c = calloc(n ? n : 1, sizeof(Str));
        char **bufs = calloc(n ? n : 1, sizeof(char *));
        for (size_t i = 0; i < n; i++) {
            if (!fgets(line, sizeof line, stdin)) return 1;
            bufs[i] = malloc(strlen(line) / 2 + 1);
            c[i].n = unhex(line, bufs[i]);
            c[i].s = bufs[i];
        }
        printf("%ld\n", close_match(word, wn, c, n, cutoff));
        for (size_t i = 0; i < n; i++) free(bufs[i]);
        free(bufs);
        free(c);
    }
    return 0;
}
