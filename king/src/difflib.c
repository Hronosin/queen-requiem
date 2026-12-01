/* "Did you mean ...?" — a port of Python's difflib.get_close_matches (SequenceMatcher with autojunk,
 * real_quick_ratio, quick_ratio, ratio), because the reference picks its suggestions with it and the hints
 * must be the same. Strings are compared as sequences of code points, like Python's str. */
#include <stdlib.h>
#include <string.h>

#include "vm.h"

typedef struct { uint32_t *cp; size_t n; } Seq;

static bool seq_from(Seq *s, const char *t, size_t n)
{
    s->cp = malloc((n ? n : 1) * sizeof(uint32_t));
    s->n = 0;
    if (!s->cp) return false;
    for (size_t i = 0; i < n;) {
        uint32_t c;
        int k = utf8_decode(t + i, n - i, &c);
        if (k <= 0) { c = (unsigned char)t[i]; k = 1; }
        s->cp[s->n++] = c;
        i += (size_t)k;
    }
    return true;
}

/* b2j: for every distinct element of b, its positions (ascending); popular elements removed (autojunk) */
typedef struct { uint32_t elt; size_t *pos; size_t npos; } B2J;

typedef struct {
    Seq b;
    B2J *b2j;
    size_t nb2j;
    uint32_t *distinct;      /* every distinct element of b, with its count (for quick_ratio) */
    size_t *count;
    size_t ndistinct;
} Matcher;

static int cmp_u32(const void *x, const void *y)
{
    uint32_t a = *(const uint32_t *)x, b = *(const uint32_t *)y;
    return a < b ? -1 : a > b;
}

static bool matcher_init(Matcher *m, const char *word, size_t n)
{
    memset(m, 0, sizeof *m);
    if (!seq_from(&m->b, word, n)) return false;
    size_t lb = m->b.n;
    uint32_t *sorted = malloc((lb ? lb : 1) * sizeof(uint32_t));
    m->distinct = malloc((lb ? lb : 1) * sizeof(uint32_t));
    m->count = calloc(lb ? lb : 1, sizeof(size_t));
    m->b2j = calloc(lb ? lb : 1, sizeof(B2J));
    if (!sorted || !m->distinct || !m->count || !m->b2j) { free(sorted); return false; }
    if (lb) memcpy(sorted, m->b.cp, lb * sizeof(uint32_t));
    qsort(sorted, lb, sizeof(uint32_t), cmp_u32);
    for (size_t i = 0; i < lb; i++) {
        if (i && sorted[i] == sorted[i - 1]) { m->count[m->ndistinct - 1]++; continue; }
        m->distinct[m->ndistinct] = sorted[i];
        m->count[m->ndistinct] = 1;
        m->ndistinct++;
    }
    free(sorted);
    size_t ntest = lb / 100 + 1;
    for (size_t d = 0; d < m->ndistinct; d++) {
        if (lb >= 200 && m->count[d] > ntest) continue;      /* autojunk: a "popular" element */
        B2J *e = &m->b2j[m->nb2j++];
        e->elt = m->distinct[d];
        e->pos = malloc(m->count[d] * sizeof(size_t));
        if (!e->pos) return false;
        for (size_t j = 0; j < lb; j++) if (m->b.cp[j] == e->elt) e->pos[e->npos++] = j;
    }
    return true;
}

static void matcher_free(Matcher *m)
{
    for (size_t i = 0; i < m->nb2j; i++) free(m->b2j[i].pos);
    free(m->b2j);
    free(m->distinct);
    free(m->count);
    free(m->b.cp);
}

static const B2J *b2j_get(const Matcher *m, uint32_t elt)
{
    size_t lo = 0, hi = m->nb2j;              /* b2j is sorted by element (built from sorted distinct) */
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (m->b2j[mid].elt < elt) lo = mid + 1;
        else hi = mid;
    }
    return lo < m->nb2j && m->b2j[lo].elt == elt ? &m->b2j[lo] : NULL;
}

/* find_longest_match: the longest block, earliest in a, then earliest in b; extended over popular elements */
static void longest(const Matcher *m, const Seq *a, size_t alo, size_t ahi, size_t blo, size_t bhi,
                    size_t *bi, size_t *bj, size_t *bk, size_t *j2len, size_t *stamp, size_t *nj2len,
                    size_t *nstamp, size_t *row)
{
    const uint32_t *b = m->b.cp;
    size_t besti = alo, bestj = blo, bestsize = 0;
    for (size_t i = alo; i < ahi; i++) {
        ++*row;                                /* rows are numbered, so "not set in the previous row" is cheap */
        const B2J *e = b2j_get(m, a->cp[i]);
        if (e) {
            for (size_t p = 0; p < e->npos; p++) {
                size_t j = e->pos[p];
                if (j < blo) continue;
                if (j >= bhi) break;
                size_t prev = (j > 0 && stamp[j - 1] == *row - 1) ? j2len[j - 1] : 0;
                size_t k = prev + 1;
                nj2len[j] = k;
                nstamp[j] = *row;
                if (k > bestsize) { besti = i - k + 1; bestj = j - k + 1; bestsize = k; }
            }
        }
        /* the new row becomes the old one (entries not rewritten are stale by their stamp) */
        for (size_t p = 0; e && p < e->npos; p++) {
            size_t j = e->pos[p];
            if (j < blo) continue;
            if (j >= bhi) break;
            j2len[j] = nj2len[j];
            stamp[j] = nstamp[j];
        }
    }
    while (besti > alo && bestj > blo && a->cp[besti - 1] == b[bestj - 1]) { besti--; bestj--; bestsize++; }
    while (besti + bestsize < ahi && bestj + bestsize < bhi && a->cp[besti + bestsize] == b[bestj + bestsize]) bestsize++;
    *bi = besti; *bj = bestj; *bk = bestsize;
}

/* the number of matching characters (sum of the matching blocks) */
static size_t matches(const Matcher *m, const Seq *a)
{
    size_t la = a->n, lb = m->b.n, total = 0;
    size_t *j2len = calloc(lb + 1, sizeof(size_t)), *stamp = calloc(lb + 1, sizeof(size_t));
    size_t *nj2len = calloc(lb + 1, sizeof(size_t)), *nstamp = calloc(lb + 1, sizeof(size_t));
    size_t (*queue)[4] = malloc((la + lb + 2) * sizeof *queue);
    size_t nq = 0, row = 1;
    if (!j2len || !stamp || !nj2len || !nstamp || !queue) goto done;
    queue[nq][0] = 0; queue[nq][1] = la; queue[nq][2] = 0; queue[nq][3] = lb; nq++;
    while (nq) {
        nq--;
        size_t alo = queue[nq][0], ahi = queue[nq][1], blo = queue[nq][2], bhi = queue[nq][3];
        size_t i, j, k;
        row++;                                 /* a fresh row: nothing from an earlier call counts */
        longest(m, a, alo, ahi, blo, bhi, &i, &j, &k, j2len, stamp, nj2len, nstamp, &row);
        if (!k) continue;
        total += k;
        if (alo < i && blo < j) { queue[nq][0] = alo; queue[nq][1] = i; queue[nq][2] = blo; queue[nq][3] = j; nq++; }
        if (i + k < ahi && j + k < bhi) { queue[nq][0] = i + k; queue[nq][1] = ahi; queue[nq][2] = j + k; queue[nq][3] = bhi; nq++; }
    }
done:
    free(j2len); free(stamp); free(nj2len); free(nstamp); free(queue);
    return total;
}

static double ratio_of(size_t m, size_t length) { return length ? 2.0 * (double)m / (double)length : 1.0; }

static size_t quick_matches(const Matcher *m, const Seq *a)
{
    size_t *avail = malloc((m->ndistinct ? m->ndistinct : 1) * sizeof(size_t)), hits = 0;
    if (!avail) return 0;
    memcpy(avail, m->count, m->ndistinct * sizeof(size_t));
    for (size_t i = 0; i < a->n; i++) {
        size_t lo = 0, hi = m->ndistinct;
        while (lo < hi) {
            size_t mid = (lo + hi) / 2;
            if (m->distinct[mid] < a->cp[i]) lo = mid + 1;
            else hi = mid;
        }
        if (lo < m->ndistinct && m->distinct[lo] == a->cp[i] && avail[lo] > 0) { avail[lo]--; hits++; }
    }
    free(avail);
    return hits;
}

/* get_close_matches(word, candidates, n=1, cutoff)[0], or -1 */
long close_match(const char *word, size_t wn, const Str *cands, size_t ncands, double cutoff)
{
    Matcher m;
    long best = -1;
    double best_score = -1;
    if (!matcher_init(&m, word, wn)) { matcher_free(&m); return -1; }
    for (size_t c = 0; c < ncands; c++) {
        Seq a;
        if (!seq_from(&a, cands[c].s, cands[c].n)) { free(a.cp); continue; }
        size_t la = a.n, lb = m.b.n;
        double score = -1;
        if (ratio_of(la < lb ? la : lb, la + lb) >= cutoff                   /* real_quick_ratio */
            && ratio_of(quick_matches(&m, &a), la + lb) >= cutoff) {         /* quick_ratio */
            double r = ratio_of(matches(&m, &a), la + lb);
            if (r >= cutoff) score = r;
        }
        free(a.cp);
        if (score < 0) continue;
        /* heapq.nlargest(1, (score, x)): the higher score, then the larger text */
        int cmp = 0;
        if (best >= 0 && score == best_score) {
            const Str *x = &cands[c], *y = &cands[best];
            size_t k = x->n < y->n ? x->n : y->n;
            cmp = memcmp(x->s, y->s, k);
            if (!cmp) cmp = x->n < y->n ? -1 : x->n > y->n;
        }
        if (best < 0 || score > best_score || (score == best_score && cmp > 0)) { best = (long)c; best_score = score; }
    }
    matcher_free(&m);
    return best;
}
