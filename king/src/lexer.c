/* Lexer — a line-by-line port of queen_requiem/lexer.py. Works on code points so that every column
 * and length is counted in characters, exactly like the reference. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bigint.h"
#include "front.h"
#include "unicode.h"

static const char *const OPS[] = {"**", "==", "!=", "<=", ">=", "+=", "-=", "*=", "/=",
                                  "+", "-", "*", "/", "%", "<", ">", "=", "(", ")", "[", "]", "{", "}",
                                  ",", ":", "."};
/* bits (1.4, D-066): checked before OPS, so <<= wins over << and << over <= */
static const char *const BIT_OPS[] = {"<<=", ">>=", "<<", ">>", "|=", "&=", "|", "&", "~"};

typedef struct {
    uint32_t *cp;       /* code points of the line */
    size_t *off;        /* byte offset of each code point (off[n] = end) */
    size_t n;
    const char *bytes;
} Line;

typedef struct { uint32_t ch; int line, col; } Bracket;

static bool is_word_start(uint32_t c) { return u_is_word(c) && u_decimal_value(c) < 0; }

/* end of a \w-run starting at i if line[i] starts a word ([^\W\d]\w*), else 0 */
static size_t match_word(const Line *L, size_t i)
{
    if (i >= L->n || !is_word_start(L->cp[i])) return 0;
    size_t j = i + 1;
    while (j < L->n && u_is_word(L->cp[j])) j++;
    return j;
}

bool is_name_text(const char *s, size_t n)
{
    StrBuf low;
    sb_init(&low);
    bool ok = n > 0, first = true;
    for (size_t i = 0; i < n && ok;) {
        uint32_t cp;
        int k = utf8_decode(s + i, n - i, &cp);
        if (k <= 0) { ok = false; break; }
        ok = first ? is_word_start(cp) : u_is_word(cp);
        uint32_t lc = u_lower(cp);
        if (lc == U_LOWER_MULTI) lc = 0xFFFD;
        char e[4];
        sb_append(&low, e, (size_t)utf8_encode(lc, e));
        first = false;
        i += (size_t)k;
    }
    const char *canon[2];
    int nc;
    unsigned langs;
    if (ok && maps_phrase(sb_cstr(&low), low.len, canon, &nc, &langs) && strcmp(canon[0], "named"))
        ok = false;                                                                   /* a keyword */
    sb_free(&low);
    return ok;
}

/* end of \d[\d_]*(\.\d+)? at i, else 0 */
static size_t match_number(const Line *L, size_t i)
{
    if (i >= L->n || u_decimal_value(L->cp[i]) < 0) return 0;
    size_t j = i + 1;
    while (j < L->n && (u_decimal_value(L->cp[j]) >= 0 || L->cp[j] == '_')) j++;
    if (j + 1 < L->n && L->cp[j] == '.' && u_decimal_value(L->cp[j + 1]) >= 0) {
        j += 2;
        while (j < L->n && u_decimal_value(L->cp[j]) >= 0) j++;
    }
    return j;
}

static Str slice(FrontCtx *ctx, const Line *L, size_t a, size_t b)
{
    return str_dup(ctx->arena, L->bytes + L->off[a], L->off[b] - L->off[a]);
}

static Str encode_cps(FrontCtx *ctx, const uint32_t *cps, size_t n)
{
    StrBuf sb;
    sb_init(&sb);
    for (size_t i = 0; i < n; i++) {
        char e[4];
        int k = utf8_encode(cps[i], e);
        sb_append(&sb, e, (size_t)k);
    }
    Str s = str_dup(ctx->arena, sb_cstr(&sb), sb.len);
    sb_free(&sb);
    return s;
}

static void push(FrontCtx *ctx, TokenList *out, TokKind kind, Str value, int line, int col, Str raw, int raw_chars)
{
    Token t = {kind, value, false, line, col, raw, raw_chars, false};
    AVEC_PUSH(ctx->arena, *out, t);
}

/* Python's repr() of a one-character string, for "Unknown character ..." */
static void py_repr_char(char *buf, size_t size, uint32_t c)
{
    char quote = c == '\'' ? '"' : '\'';
    char body[16];
    if (c == '\\') strcpy(body, "\\\\");
    else if (c == '\t') strcpy(body, "\\t");
    else if (c == '\n') strcpy(body, "\\n");
    else if (c == '\r') strcpy(body, "\\r");
    else if (c < 0x20 || c == 0x7F) snprintf(body, sizeof body, "\\x%02x", c);
    else if (!u_is_printable(c)) {
        if (c < 0x100) snprintf(body, sizeof body, "\\x%02x", c);
        else if (c < 0x10000) snprintf(body, sizeof body, "\\u%04x", c);
        else snprintf(body, sizeof body, "\\U%08x", c);
    } else {
        char e[4];
        int k = utf8_encode(c, e);
        memcpy(body, e, (size_t)k);
        body[k] = '\0';
    }
    snprintf(buf, size, "%c%s%c", quote, body, quote);
}

static void cp_to_str(char out[8], uint32_t c)
{
    char e[4];
    int k = utf8_encode(c, e);
    memcpy(out, e, (size_t)k);
    out[k] = '\0';
}

static uint32_t closing_quote(uint32_t c)
{
    switch (c) {
    case '"': return '"';
    case '\'': return '\'';
    case 0xAB: return 0xBB;          /* « » */
    case 0x201C: return 0x201D;      /* “ ” */
    case 0x201E: return 0x201C;      /* „ “ */
    default: return 0;
    }
}

static bool starts_with(const Line *L, size_t i, const char *ascii)
{
    size_t k = strlen(ascii);
    if (i + k > L->n) return false;
    for (size_t j = 0; j < k; j++) if (L->cp[i + j] != (uint32_t)(unsigned char)ascii[j]) return false;
    return true;
}

static uint32_t pair_of(uint32_t open)
{
    return open == '(' ? ')' : open == '[' ? ']' : '}';
}

static bool at2(const Line *L, size_t i, char a, char b)
{
    return i + 1 < L->n && L->cp[i] == (uint32_t)a && L->cp[i + 1] == (uint32_t)b;
}

/* Inside a block comment nested `*depth` deep, from i: where it ends (depth becomes 0),
 * or L->n with the depth still open if it goes on to the next line. */
static size_t skip_block(const Line *L, size_t i, int *depth)
{
    while (i < L->n) {
        if (at2(L, i, '/', '*')) { ++*depth; i += 2; }
        else if (at2(L, i, '*', '/')) {
            --*depth;
            i += 2;
            if (*depth == 0) return i;
        } else i++;
    }
    return L->n;
}

typedef struct { int depth, line, col; } Block;     /* a block comment still open from an earlier line */

/* Skip whitespace and comments (#, //, block) from i: where the code starts, or L->n.
 * A block comment left open at the end of the line lands in *open (depth 0: none). */
static size_t code_start(const Line *L, size_t i, int ln, Block *open)
{
    open->depth = 0;
    while (i < L->n) {
        if (u_is_space(L->cp[i])) i++;
        else if (L->cp[i] == '#' || at2(L, i, '/', '/')) return L->n;
        else if (at2(L, i, '/', '*')) {
            int depth = 1;
            size_t k = skip_block(L, i + 2, &depth);
            if (depth) { *open = (Block){depth, ln, (int)i + 1}; return L->n; }
            i = k;
        } else return i;
    }
    return L->n;
}

/* Words ws_..we_ (nw of them) start here, and no phrase longer than msize words matched exactly. If they would
 * make a keyword phrase with a word or two in the phrase's own form, note it (D-061) — nothing else changes. */
static void note_form(FrontCtx *ctx, const Line *L, const TokenList *out, size_t line_tok, int ln,
                      const size_t *ws_, const size_t *we_, int nw, int msize)
{
    char *words[8];
    bool any = false;
    for (int w = 0; w < nw; w++) {
        StrBuf b;
        sb_init(&b);
        for (size_t q = ws_[w]; q < we_[w]; q++) {
            uint32_t low = u_lower(L->cp[q]);
            if (low == U_LOWER_MULTI) low = 0xFFFD;
            char e[4];
            sb_append(&b, e, (size_t)utf8_encode(low, e));
        }
        words[w] = (char *)str_dup(ctx->arena, sb_cstr(&b), b.len).s;
        any |= maps_form_lemma(words[w], b.len);
        sb_free(&b);
    }
    for (int size = nw; any && size >= 2 && size > msize; size--) {
        int off;
        const char *canon[2];
        int nc;
        const char *phrase = maps_form_match(words, size, &off, canon, &nc);
        if (!phrase) continue;
        if (nc == 1 && (!strcmp(canon[0], "named") || !strcmp(canon[0], "version"))
            && !((out->len == line_tok + 2 || out->len == line_tok + 4) && out->data[line_tok].kind == T_KW
                 && use_kind_of(out->data[line_tok].value)))
            continue;                                /* the same places as the lexer's own rule */
        if (ctx->nforms < MAX_FORM_NOTES) {
            const char *wp = phrase;                 /* the word the phrase has there */
            for (int k = 0; k < off; k++) wp = strchr(wp, ' ') + 1;
            const char *we = strchr(wp, ' ');
            FormNote *f = &ctx->forms[ctx->nforms++];
            f->line = ln;
            f->col = (int)ws_[off] + 1;
            f->length = (int)(we_[off] - ws_[off]);
            f->got = slice(ctx, L, ws_[off], we_[off]);
            f->want = (Str){wp, we ? (size_t)(we - wp) : strlen(wp)};
            f->phrase = phrase;
        }
        break;
    }
}

void lex(FrontCtx *ctx, const char *src, size_t srclen, TokenList *out)
{
    memset(out, 0, sizeof *out);
    ctx->nforms = 0;
    struct { int *data; size_t len, cap; } indent = {0};
    struct { Bracket *data; size_t len, cap; } brackets = {0};
    AVEC_PUSH(ctx->arena, indent, 0);
    Line L = {0};
    size_t pos = 0;
    int ln = 0;
    int max_phrase = maps_max_phrase();
    Block block = {0};
    int cblock = -1;              /* inside the C block of `as library use …:` — its line's indent, else -1 */
    size_t line_tok = 0;          /* the first token of the current line */
    int line_width = 0;

    while (pos <= srclen) {
        size_t eol = pos;
        while (eol < srclen && src[eol] != '\n') eol++;
        ln++;
        /* decode the line (rstrip "\r") */
        size_t end = eol;
        while (end > pos && src[end - 1] == '\r') end--;
        size_t cap = end - pos + 1;
        L.cp = arena_alloc(ctx->arena, cap * sizeof(uint32_t));
        L.off = arena_alloc(ctx->arena, (cap + 1) * sizeof(size_t));
        L.bytes = src + pos;
        L.n = 0;
        size_t b = pos;
        while (b < end) {
            uint32_t c;
            int k = utf8_decode(src + b, end - b, &c);
            if (k <= 0) { c = 0xFFFD; k = 1; }          /* can't happen: input is validated */
            L.off[L.n] = b - pos;
            L.cp[L.n++] = c;
            b += (size_t)k;
        }
        L.off[L.n] = end - pos;
        size_t n = L.n, i = 0;

        if (block.depth) {                                   /* inside a comment that started earlier */
            i = skip_block(&L, 0, &block.depth);
            if (block.depth) { pos = eol + 1; continue; }
            if (brackets.len == 0) {                         /* the rest may only be comments: */
                size_t j = code_start(&L, i, ln, &block);   /* where would its indent be? */
                if (j < n) raise_error(ctx, "code_after_comment", ln, (int)j + 1, (int)(n - j));
                pos = eol + 1;
                continue;
            }
        } else if (brackets.len == 0) {
            if (code_start(&L, 0, ln, &block) == n) { pos = eol + 1; continue; }   /* blank or only comments */
            size_t ws = 0;
            bool sp = false, tab = false;
            int width = 0;
            while (ws < n && (L.cp[ws] == ' ' || L.cp[ws] == '\t')) {
                if (L.cp[ws] == ' ') { sp = true; width += 1; } else { tab = true; width += 4; }
                ws++;
            }
            if (sp && tab) raise_error(ctx, "mixed_indent", ln, 1, (int)ws);
            if (width > indent.data[indent.len - 1]) {
                AVEC_PUSH(ctx->arena, indent, width);
                push(ctx, out, T_INDENT, (Str){"", 0}, ln, 1, (Str){"", 0}, 0);
            } else {
                while (width < indent.data[indent.len - 1]) {
                    indent.len--;
                    push(ctx, out, T_DEDENT, (Str){"", 0}, ln, 1, (Str){"", 0}, 0);
                }
                if (width != indent.data[indent.len - 1])
                    raise_error(ctx, "bad_dedent", ln, 1, ws > 1 ? (int)ws : 1);
            }
            i = ws;
            if (cblock >= 0 && width <= cblock) cblock = -1;
            line_tok = out->len;
            line_width = width;
        }

        while (i < n) {
            uint32_t c = L.cp[i];
            int col = (int)i + 1;
            if (c == ' ' || c == '\t') { i++; continue; }
            if (c == '#' || at2(&L, i, '/', '/')) break;
            if (at2(&L, i, '/', '*')) {
                int depth = 1;
                size_t k = skip_block(&L, i + 2, &depth);
                if (depth) { block = (Block){depth, ln, col}; break; }
                i = k;
                continue;
            }
            if (at2(&L, i, '*', '/')) raise_error(ctx, "comment_stray_end", ln, col, 2);

            /* --- text --- */
            uint32_t close = closing_quote(c);
            if (close) {
                size_t j = i + 1;
                struct { uint32_t *data; size_t len, cap; } buf = {0};
                int depth = 0;
                while (j < n && (L.cp[j] != close || depth > 0)) {
                    if (depth == 0 && ((L.cp[j] == '{' && j + 1 < n && L.cp[j + 1] == '{') ||
                                       (L.cp[j] == '}' && j + 1 < n && L.cp[j + 1] == '}'))) {
                        AVEC_PUSH(ctx->arena, buf, L.cp[j]);
                        AVEC_PUSH(ctx->arena, buf, L.cp[j + 1]);
                        j += 2;
                        continue;
                    }
                    if (L.cp[j] == '{') depth++;
                    else if (L.cp[j] == '}' && depth > 0) depth--;
                    if (L.cp[j] == '\\' && j + 1 < n && depth == 0) {
                        uint32_t e = L.cp[j + 1];
                        switch (e) {
                        case 'n': AVEC_PUSH(ctx->arena, buf, '\n'); break;
                        case 't': AVEC_PUSH(ctx->arena, buf, '\t'); break;
                        case '\\': AVEC_PUSH(ctx->arena, buf, '\\'); break;
                        case '"': AVEC_PUSH(ctx->arena, buf, '"'); break;
                        case '\'': AVEC_PUSH(ctx->arena, buf, '\''); break;
                        default: AVEC_PUSH(ctx->arena, buf, '\\'); AVEC_PUSH(ctx->arena, buf, e); break;
                        }
                        j += 2;
                    } else {
                        AVEC_PUSH(ctx->arena, buf, L.cp[j]);
                        j++;
                    }
                }
                if (j >= n) {
                    if (depth > 0) raise_error(ctx, "interp_unclosed", ln, col, (int)(n - i));
                    char q[8];
                    cp_to_str(q, close);
                    err_param(ctx, "q", q);
                    raise_error(ctx, "unclosed_string", ln, col, (int)(n - i));
                }
                Str value = encode_cps(ctx, buf.data, buf.len);
                push(ctx, out, T_STR, value, ln, col, slice(ctx, &L, i, j + 1), (int)(j + 1 - i));
                i = j + 1;
                continue;
            }

            /* --- 0x1F, 0b1010, 0o17: whole numbers in another base (1.4, D-066) --- */
            if (!g_level_1_0 && c == '0' && i + 1 < n && L.cp[i + 1] && L.cp[i + 1] < 128 && strchr("xXbBoO", (int)L.cp[i + 1])) {
                char pc = (char)(L.cp[i + 1] | 0x20);
                int base = pc == 'x' ? 16 : pc == 'b' ? 2 : 8;
                size_t j = i + 2;
                while (j < n && u_is_word(L.cp[j])) j++;
                StrBuf digits;
                sb_init(&digits);
                bool ok = true;
                for (size_t k = i + 2; k < j && ok; k++) {
                    uint32_t d = L.cp[k];
                    if (d == '_') continue;
                    int v = d >= '0' && d <= '9' ? (int)d - '0' : (d | 0x20) >= 'a' && (d | 0x20) <= 'z' ? (int)(d | 0x20) - 'a' + 10 : 99;
                    if (v >= base) ok = false;
                    else sb_append_char(&digits, (char)d);
                }
                if (!ok || !digits.len) {
                    sb_free(&digits);
                    char prefix[3] = {'0', (char)L.cp[i + 1], 0};
                    err_param_str(ctx, "raw", slice(ctx, &L, i, j));
                    err_param(ctx, "prefix", prefix);
                    err_param(ctx, "digits", base == 16 ? "0–9, a–f" : base == 8 ? "0–7" : "0, 1");
                    raise_error(ctx, "bad_based_number", ln, col, (int)(j - i));
                }
                BigInt big;
                bi_init(&big);
                StrBuf dec;
                sb_init(&dec);
                if (!bi_from_base(&big, digits.data, digits.len, base) || !bi_to_dec(&big, &dec)) {
                    fputs("queen: out of memory\n", stderr);
                    exit(1);
                }
                Str value = str_dup(ctx->arena, sb_cstr(&dec), dec.len);
                bi_free(&big);
                sb_free(&digits);
                sb_free(&dec);
                push(ctx, out, T_NUM, value, ln, col, slice(ctx, &L, i, j), (int)(j - i));
                out->data[out->len - 1].is_float = false;
                i = j;
                continue;
            }

            /* --- numbers --- */
            size_t m = match_number(&L, i);
            if (m) {
                size_t after = match_word(&L, m);
                if (after) {
                    Str raw = slice(ctx, &L, i, after);
                    err_param_str(ctx, "raw", raw);
                    raise_error(ctx, "bad_number", ln, col, (int)(after - i));
                }
                StrBuf digits;
                sb_init(&digits);
                bool is_float = false;
                for (size_t k = i; k < m; k++) {
                    uint32_t d = L.cp[k];
                    if (d == '_') continue;
                    if (d == '.') { sb_append_char(&digits, '.'); is_float = true; continue; }
                    sb_append_char(&digits, (char)('0' + u_decimal_value(d)));
                }
                Str value = str_dup(ctx->arena, sb_cstr(&digits), digits.len);
                sb_free(&digits);
                push(ctx, out, T_NUM, value, ln, col, slice(ctx, &L, i, m), (int)(m - i));
                out->data[out->len - 1].is_float = is_float;
                i = m;
                continue;
            }

            /* --- words: keywords (possibly several words) or names --- */
            size_t we = match_word(&L, i);
            if (we) {
                size_t ws_[8], we_[8];
                int nw = 0;
                ws_[nw] = i;
                we_[nw++] = we;
                size_t k = we;
                while (nw < max_phrase && nw < 8) {
                    size_t s = k;
                    while (s < n && (L.cp[s] == ' ' || L.cp[s] == '\t')) s++;
                    if (s == k) break;
                    size_t e = match_word(&L, s);
                    if (!e) break;
                    ws_[nw] = s;
                    we_[nw++] = e;
                    k = e;
                }
                bool matched = false;
                int msize = 0;
                for (int size = nw; size >= 1 && !matched; size--) {
                    StrBuf key;
                    sb_init(&key);
                    for (int w = 0; w < size; w++) {
                        if (w) sb_append_char(&key, ' ');
                        for (size_t q = ws_[w]; q < we_[w]; q++) {
                            uint32_t low = u_lower(L.cp[q]);
                            if (low == U_LOWER_MULTI) low = 0xFFFD;
                            char e[4];
                            int kk = utf8_encode(low, e);
                            sb_append(&key, e, (size_t)kk);
                        }
                    }
                    const char *canon[2];
                    int nc;
                    unsigned langs;
                    bool found = maps_phrase(sb_cstr(&key), key.len, canon, &nc, &langs);
                    if (found && nc == 1 && (!strcmp(canon[0], "named") || !strcmp(canon[0], "version"))
                        && !((out->len == line_tok + 2 || out->len == line_tok + 4)   /* keywords only right */
                             && out->data[line_tok].kind == T_KW                      /* after what as … use */
                             && use_kind_of(out->data[line_tok].value)))              /* brings in, or after */
                        found = false;              /* the other one; elsewhere they stay names, as in 1.0 */
                    if (found && nc == 1 && (!strcmp(canon[0], "const") || !strcmp(canon[0], "from") ||
                                             !strcmp(canon[0], "to") || !strcmp(canon[0], "clamped")) &&
                        (ctx->redo || cblock >= 0))
                        found = false;              /* C's const and a .redo file's own const stay words (1.4) */
                    if (found) {
                        size_t s = ws_[0], e = we_[size - 1];
                        Str raw = slice(ctx, &L, s, e);
                        for (int q = 0; q < nc; q++)
                            push(ctx, out, T_KW, str_cstr(canon[q]), ln, (int)s + 1, raw, (int)(e - s));
                        if (langs == 1u << LANG_EN) out->counts[LANG_EN]++;
                        else if (langs == 1u << LANG_RU) out->counts[LANG_RU]++;
                        i = e;
                        matched = true;
                        msize = size;
                    }
                    sb_free(&key);
                }
                if (nw > msize && nw >= 2 && maps_have_forms() && !ctx->redo)
                    note_form(ctx, &L, out, line_tok, ln, ws_, we_, nw, msize);
                if (!matched) {
                    Str w = slice(ctx, &L, i, we);
                    push(ctx, out, T_NAME, w, ln, col, w, (int)(we - i));
                    i = we;
                }
                continue;
            }

            /* --- ° after a value: degrees (Weathergirl 1.1) --- */
            if (c == 0xB0 && !g_level_1_0) {
                push(ctx, out, T_OP, str_cstr("°"), ln, col, slice(ctx, &L, i, i + 1), 1);
                i++;
                continue;
            }

            /* --- C prototypes under `as library use …:` may end with ; and mention ... (D-055) --- */
            if (cblock >= 0 && (c == ';' || starts_with(&L, i, "..."))) {
                size_t olen = c == ';' ? 1 : 3;
                Str s = str_cstr(c == ';' ? ";" : "...");
                push(ctx, out, T_OP, s, ln, col, s, (int)olen);
                i += olen;
                continue;
            }

            /* --- -> in a .redo file: what a function gives back (D-056) --- */
            if (ctx->redo && starts_with(&L, i, "->")) {
                Str s = str_cstr("->");
                push(ctx, out, T_OP, s, ln, col, s, 2);
                i += 2;
                continue;
            }

            /* --- bits (1.4, D-066): & | ~ << >>; ^ and ~= are traps from other languages --- */
            if (!g_level_1_0) {
                if (c == '^') raise_error(ctx, "caret_op", ln, col, 1);
                if (starts_with(&L, i, "~=")) raise_error(ctx, "tilde_equals", ln, col, 2);
                bool bit = false;
                for (size_t o = 0; o < sizeof BIT_OPS / sizeof BIT_OPS[0] && !bit; o++) {
                    if (!starts_with(&L, i, BIT_OPS[o])) continue;
                    Str s = str_cstr(BIT_OPS[o]);
                    push(ctx, out, T_OP, s, ln, col, s, (int)s.n);
                    i += s.n;
                    bit = true;
                }
                if (bit) continue;
            }

            /* --- operators and brackets --- */
            bool found = false;
            for (size_t o = 0; o < sizeof OPS / sizeof OPS[0]; o++) {
                if (!starts_with(&L, i, OPS[o])) continue;
                const char *op = OPS[o];
                size_t olen = strlen(op);
                if (olen == 1 && (op[0] == '(' || op[0] == '[' || op[0] == '{')) {
                    Bracket br = {(uint32_t)op[0], ln, col};
                    AVEC_PUSH(ctx->arena, brackets, br);
                } else if (olen == 1 && (op[0] == ')' || op[0] == ']' || op[0] == '}')) {
                    if (brackets.len == 0) {
                        err_param(ctx, "ch", op);
                        raise_error(ctx, "unexpected_close", ln, col, 1);
                    }
                    Bracket o2 = brackets.data[--brackets.len];
                    if (pair_of(o2.ch) != (uint32_t)op[0]) {
                        char openc[2] = {(char)o2.ch, 0};
                        err_param(ctx, "open", openc);
                        err_param(ctx, "close", op);
                        err_param_int(ctx, "oline", o2.line);
                        raise_error(ctx, "bracket_mismatch", ln, col, 1);
                    }
                }
                Str s = str_cstr(op);
                push(ctx, out, T_OP, s, ln, col, s, (int)olen);
                i += olen;
                found = true;
                break;
            }
            if (!found) {
                char rep[32];
                py_repr_char(rep, sizeof rep, c);
                err_param(ctx, "ch", rep);
                raise_error(ctx, "unknown_char", ln, col, 1);
            }
        }

        if (brackets.len == 0) {
            if (cblock >= 0)
                for (size_t k = line_tok; k < out->len; k++) out->data[k].c_code = true;
            if (out->len > line_tok + 1 && out->data[line_tok].kind == T_KW && str_eq(out->data[line_tok].value, "use_library")
                && out->data[out->len - 1].kind == T_OP && str_eq(out->data[out->len - 1].value, ":"))
                cblock = line_width;                         /* the lines under it are C */
            push(ctx, out, T_NEWLINE, (Str){"", 0}, ln, (int)n + 1, (Str){"", 0}, 0);
        }
        pos = eol + 1;
    }

    if (block.depth) raise_error(ctx, "comment_unclosed", block.line, block.col, 2);
    if (brackets.len) {
        Bracket o = brackets.data[brackets.len - 1];
        char openc[2] = {(char)o.ch, 0};
        char closec[2] = {(char)pair_of(o.ch), 0};
        err_param(ctx, "open", openc);
        err_param(ctx, "close", closec);
        raise_error(ctx, "unclosed_bracket", o.line, o.col, 1);
    }
    int last = out->len ? out->data[out->len - 1].line : 1;
    while (indent.len > 1) {
        indent.len--;
        push(ctx, out, T_DEDENT, (Str){"", 0}, last, 1, (Str){"", 0}, 0);
    }
    push(ctx, out, T_EOF, (Str){"", 0}, last, 1, (Str){"", 0}, 0);
}
