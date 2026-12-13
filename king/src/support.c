/* Arena, text helpers, language maps, message catalog, fill(), errors and their rendering.
 * Mirrors queen_requiem/{langs,catalog,errors}.py. */
#define _POSIX_C_SOURCE 200809L
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "front.h"
#include "unicode.h"

/* ====================================================================== arena */

struct ArenaChunk {
    ArenaChunk *next;
    size_t used, cap;
    _Alignas(16) unsigned char data[];
};

void *arena_alloc(Arena *a, size_t n)
{
    n = (n + 15) & ~(size_t)15;
    if (!a->head || a->head->used + n > a->head->cap) {
        size_t cap = n > 65536 ? n : 65536;
        ArenaChunk *c = malloc(sizeof(ArenaChunk) + cap);
        if (!c) { fputs("queen: out of memory\n", stderr); exit(1); }
        c->next = a->head;
        c->used = 0;
        c->cap = cap;
        a->head = c;
    }
    void *p = a->head->data + a->head->used;
    a->head->used += n;
    memset(p, 0, n);
    return p;
}

void arena_free(Arena *a)
{
    ArenaChunk *c = a->head;
    while (c) { ArenaChunk *next = c->next; free(c); c = next; }
    a->head = NULL;
}

/* ====================================================================== text */

Str str_dup(Arena *a, const char *s, size_t n)
{
    char *p = arena_alloc(a, n + 1);
    if (n) memcpy(p, s, n);
    p[n] = '\0';
    return (Str){p, n};
}

Str str_cstr(const char *s) { return (Str){s, strlen(s)}; }

bool str_eq(Str a, const char *lit) { size_t n = strlen(lit); return a.n == n && memcmp(a.s, lit, n) == 0; }

bool str_same(Str a, Str b) { return a.n == b.n && (a.n == 0 || memcmp(a.s, b.s, a.n) == 0); }

static char *xstrndup(const char *s, size_t n)
{
    char *p = malloc(n + 1);
    if (!p) { fputs("queen: out of memory\n", stderr); exit(1); }
    memcpy(p, s, n);
    p[n] = '\0';
    return p;
}

static bool read_file(const char *path, char **data, size_t *len);

/* a file of lang/: from `dir` if given (QUEEN_LANG_DIR, for editing translations live), else the copy
 * built into the binary */
static bool read_lang(const char *dir, const char *name, char *path, size_t pathn, char **data, size_t *len)
{
    if (dir) {
        snprintf(path, pathn, "%s/%s", dir, name);
        return read_file(path, data, len);
    }
    snprintf(path, pathn, "(built in) %s", name);
    for (const EmbeddedFile *e = EMBEDDED_LANG; e->name; e++)
        if (!strcmp(e->name, name)) {
            *data = xstrndup(e->data, e->len);
            *len = e->len;
            return true;
        }
    return false;
}

static bool read_file(const char *path, char **data, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    StrBuf sb;
    sb_init(&sb);
    char buf[8192];
    size_t k;
    while ((k = fread(buf, 1, sizeof buf, f)) > 0) sb_append(&sb, buf, k);
    fclose(f);
    *data = sb.data ? sb.data : xstrndup("", 0);
    *len = sb.len;
    return true;
}

/* Python's str.strip() / str.split() whitespace */
static bool is_space_at(const char *s, size_t n, size_t i, size_t *width)
{
    uint32_t cp;
    int k = utf8_decode(s + i, n - i, &cp);
    if (k <= 0) return false;
    if (u_is_space(cp)) { *width = (size_t)k; return true; }
    return false;
}

static void strip(const char **s, size_t *n)
{
    size_t w;
    while (*n && is_space_at(*s, *n, 0, &w)) { *s += w; *n -= w; }
    for (;;) {                                   /* trailing: find the last character's start */
        if (!*n) break;
        size_t i = *n - 1;
        while (i > 0 && (((unsigned char)(*s)[i]) & 0xC0) == 0x80) i--;
        if (is_space_at(*s, *n, i, &w) && i + w == *n) *n = i;
        else break;
    }
}

/* lowercases UTF-8 text with str.lower() semantics for single characters */
static void lower_into(StrBuf *out, const char *s, size_t n)
{
    size_t i = 0;
    while (i < n) {
        uint32_t cp;
        int k = utf8_decode(s + i, n - i, &cp);
        if (k <= 0) { sb_append_char(out, s[i]); i++; continue; }
        uint32_t low = u_lower(cp);
        if (low == U_LOWER_MULTI) low = 0xFFFD;  /* can never match a keyword, like the reference */
        char enc[4];
        int m = utf8_encode(low, enc);
        sb_append(out, enc, (size_t)m);
        i += (size_t)k;
    }
}

/* ====================================================================== language maps */

const char *const LANG_CODES[LANG_COUNT] = {"en", "ru"};

static const char *const KEYWORDS[] = {
    "let", "if", "else", "while", "for", "in", "not", "and", "or",
    "true", "false", "nothing", "func", "return", "break", "continue",
    "say", "ask", "repeat", "times", "inspect", "use",
    "plan", "move", "resign", "need",
    "when", "tactic", "enable", "disable",
    "class", "self", "super", "is",
    "pointer", "use_file", "use_module", "use_library", "named", "version", "div", "const", "choose", "from", "to", "clamped",
};

/* keywords that came after 1.0: QUEEN_LEVEL=1.0 doesn't know them (the prototype's language) */
typedef struct {
    char **canon;            /* canonical words */
    int ncanon;
    char **alts;             /* each alternative: lowercased words joined by single spaces */
    int nalts;
} MapEntry;

typedef struct { MapEntry *data; size_t len, cap; } MapEntries;
static MapEntries g_maps[LANG_COUNT];

typedef struct { char *canon[2]; int ncanon; unsigned langs; } Phrase;
static StrMap g_phrases;          /* key -> Phrase* */
static int g_max_phrase = 1;

static bool is_keyword(const char *w)
{
    for (size_t i = 0; i < sizeof KEYWORDS / sizeof KEYWORDS[0]; i++)
        if (strcmp(KEYWORDS[i], w) == 0) return true;
    return false;
}

/* splits on whitespace runs (str.split()) into malloc'd words */
static int split_words(const char *s, size_t n, char ***out)
{
    int count = 0;
    char **words = NULL;
    size_t i = 0, w;
    while (i < n) {
        while (i < n && is_space_at(s, n, i, &w)) i += w;
        if (i >= n) break;
        size_t start = i;
        while (i < n && !is_space_at(s, n, i, &w)) i++;
        words = realloc(words, sizeof(char *) * (size_t)(count + 1));
        if (!words) { fputs("queen: out of memory\n", stderr); exit(1); }
        words[count++] = xstrndup(s + start, i - start);
    }
    *out = words;
    return count;
}

static StrMap g_forms;            /* a word or one of its forms -> the word (D-061) */
static bool g_forms_init;

/* the word and its forms all lead to the word */
static void form_line(const char *line, size_t n)
{
    if (!g_forms_init) { strmap_init(&g_forms); g_forms_init = true; }
    const char *colon = memchr(line, ':', n);
    if (!colon) return;
    StrBuf low;
    sb_init(&low);
    lower_into(&low, line, n);
    size_t tn = low.len;
    char *text = xstrndup(sb_cstr(&low), tn);
    sb_free(&low);
    size_t head = (size_t)(colon - line);
    for (size_t i = 0; i < tn; i++) if (text[i] == ',' || text[i] == ':') text[i] = ' ';
    char **words;
    int nw = split_words(text, tn, &words);
    free(text);
    if (nw < 2 || !head) { for (int i = 0; i < nw; i++) free(words[i]); free(words); return; }
    for (int i = 0; i < nw; i++) strmap_set(&g_forms, words[i], strlen(words[i]), words[0]);
    for (int i = 1; i < nw; i++) free(words[i]);      /* the map keeps its own keys; words[0] is the value */
    free(words);
}

static bool load_map(const char *dir, int lang)
{
    char path[4096], name[64];
    snprintf(name, sizeof name, "%s.map", LANG_CODES[lang]);
    char *data;
    size_t len;
    if (!read_lang(dir, name, path, sizeof path, &data, &len)) { fprintf(stderr, "queen: can't read %s\n", path); return false; }
    size_t pos = 0;
    bool in_forms = false;
    while (pos < len) {
        size_t eol = pos;
        while (eol < len && data[eol] != '\n') eol++;
        const char *line = data + pos;
        size_t n = eol - pos;
        pos = eol + 1;
        const char *hash = memchr(line, '#', n);
        if (hash) n = (size_t)(hash - line);
        bool indented = n && (line[0] == ' ' || line[0] == '\t');
        strip(&line, &n);
        if (!n) continue;
        if (n == 6 && !memcmp(line, "forms:", 6) && !indented) { in_forms = true; continue; }
        if (in_forms && indented) {              /* "    библиотека: библиотеку, библиотеке, …" */
            if (!g_level_1_0) form_line(line, n);
            continue;
        }
        in_forms = false;
        if (n && line[0] == '[') {               /* "[1.2] pointer = …": a word newer than 1.0 (D-060) */
            const char *close = memchr(line, ']', n);
            if (!close || g_level_1_0) continue; /* QUEEN_LEVEL=1.0 speaks only the language of 1.0 */
            n -= (size_t)(close + 1 - line);
            line = close + 1;
            strip(&line, &n);
        }
        const char *eq = memchr(line, '=', n);
        if (!n || !eq) continue;
        MapEntry e = {0};
        e.ncanon = split_words(line, (size_t)(eq - line), &e.canon);
        const char *right = eq + 1;
        size_t rn = n - (size_t)(right - line);
        size_t i = 0;
        while (i <= rn) {
            size_t j = i;
            while (j < rn && right[j] != '|') j++;
            const char *alt = right + i;
            size_t an = j - i;
            const char *t = alt;
            size_t tn = an;
            strip(&t, &tn);
            if (tn) {
                StrBuf low;
                sb_init(&low);
                lower_into(&low, alt, an);
                char **words;
                int nw = split_words(sb_cstr(&low), low.len, &words);
                StrBuf joined;
                sb_init(&joined);
                for (int k = 0; k < nw; k++) {
                    if (k) sb_append_char(&joined, ' ');
                    sb_append_cstr(&joined, words[k]);
                    free(words[k]);
                }
                free(words);
                sb_free(&low);
                e.alts = realloc(e.alts, sizeof(char *) * (size_t)(e.nalts + 1));
                if (!e.alts) { fputs("queen: out of memory\n", stderr); exit(1); }
                e.alts[e.nalts++] = xstrndup(sb_cstr(&joined), joined.len);
                sb_free(&joined);
            }
            i = j + 1;
        }
        if (!VEC_PUSH(g_maps[lang], e)) { fputs("queen: out of memory\n", stderr); exit(1); }
    }
    free(data);
    return true;
}

static StrMap g_aliases;          /* Weathergirl alias -> canonical name (langs.BUILTIN_ALIASES) */

bool maps_load(const char *dir)
{
    strmap_init(&g_phrases);
    strmap_init(&g_aliases);
    for (int lang = 0; lang < LANG_COUNT; lang++)
        if (!load_map(dir, lang)) return false;
    for (int lang = 0; lang < LANG_COUNT; lang++) {
        for (size_t i = 0; i < g_maps[lang].len; i++) {
            MapEntry *e = &g_maps[lang].data[i];
            bool kw = e->ncanon > 0;
            for (int c = 0; c < e->ncanon; c++) if (!is_keyword(e->canon[c])) kw = false;
            if (!kw) {                           /* Weathergirl names aren't phrases: they are aliases */
                for (int a = 0; a < e->nalts; a++)
                    if (e->ncanon > 0 && !strchr(e->alts[a], ' '))
                        strmap_set(&g_aliases, e->alts[a], strlen(e->alts[a]), e->canon[0]);
                continue;
            }
            for (int a = 0; a < e->nalts; a++) {
                const char *key = e->alts[a];
                void *found;
                if (strmap_get(&g_phrases, key, strlen(key), &found)) {
                    ((Phrase *)found)->langs |= 1u << lang;
                    continue;
                }
                Phrase *p = calloc(1, sizeof *p);
                if (!p) { fputs("queen: out of memory\n", stderr); exit(1); }
                p->ncanon = e->ncanon > 2 ? 2 : e->ncanon;
                for (int c = 0; c < p->ncanon; c++) p->canon[c] = e->canon[c];
                p->langs = 1u << lang;
                strmap_set(&g_phrases, key, strlen(key), p);
                int words = 1;
                for (const char *c = key; *c; c++) if (*c == ' ') words++;
                if (words > g_max_phrase) g_max_phrase = words;
            }
        }
    }
    return true;
}

bool maps_phrase(const char *key, size_t key_len, const char **canon, int *ncanon, unsigned *langs)
{
    void *v;
    if (!strmap_get(&g_phrases, key, key_len, &v)) return false;
    Phrase *p = v;
    for (int i = 0; i < p->ncanon; i++) canon[i] = p->canon[i];
    *ncanon = p->ncanon;
    *langs = p->langs;
    return true;
}

int maps_max_phrase(void) { return g_max_phrase; }

bool maps_have_forms(void) { return g_forms_init && g_forms.order_len; }

static const char *lemma_of(const char *w, size_t n)
{
    void *v;
    return g_forms_init && strmap_get(&g_forms, w, n, &v) ? v : NULL;
}

bool maps_form_lemma(const char *word, size_t n) { return lemma_of(word, n) != NULL; }

const char *maps_form_match(char *const *words, int nwords, int *off, const char **canon, int *ncanon)
{
    for (size_t k = 0; k < g_phrases.order_len; k++) {        /* in the maps' order: the first spelling first */
        const char *key = g_phrases.order[k];
        int exact = 0, other = 0, first_off = -1, w = 0;
        const char *c = key;
        bool fits = true;
        while (*c && fits) {
            const char *e = strchr(c, ' ');
            size_t len = e ? (size_t)(e - c) : strlen(c);
            if (w >= nwords) { fits = false; break; }
            if (strlen(words[w]) == len && !memcmp(words[w], c, len)) exact++;
            else {
                const char *a = lemma_of(words[w], strlen(words[w])), *b = lemma_of(c, len);
                if (!a || a != b) fits = false;
                else { other++; if (first_off < 0) first_off = w; }
            }
            w++;
            c = e ? e + 1 : c + len;
        }
        if (!fits || w != nwords || !exact || !other) continue;
        void *v;
        strmap_get(&g_phrases, key, strlen(key), &v);
        Phrase *p = v;
        for (int i = 0; i < p->ncanon; i++) canon[i] = p->canon[i];
        *ncanon = p->ncanon;
        *off = first_off;
        return key;
    }
    return NULL;
}

size_t maps_alias_count(void) { return g_aliases.order_len; }

void maps_alias_at(size_t i, const char **alias, const char **canon)
{
    void *v = NULL;
    *alias = g_aliases.order[i];
    strmap_get(&g_aliases, *alias, strlen(*alias), &v);
    *canon = v;
}

const char *maps_alias_canon(const char *s, size_t n)
{
    void *v;
    return strmap_get(&g_aliases, s, n, &v) ? v : NULL;
}

/* langs.word_for with a canonical tuple; lang < 0 (a language QUEEN doesn't know): the canonical words */
void maps_word_for_seq(StrBuf *out, const char *const *canon, int ncanon, int lang)
{
    if (lang >= 0)
        for (size_t i = 0; i < g_maps[lang].len; i++) {
            MapEntry *e = &g_maps[lang].data[i];
            if (e->ncanon != ncanon || !e->nalts) continue;
            bool same = true;
            for (int c = 0; c < ncanon && same; c++) same = strcmp(e->canon[c], canon[c]) == 0;
            if (same) { sb_append_cstr(out, e->alts[0]); return; }
        }
    for (int c = 0; c < ncanon; c++) {
        if (c) sb_append_char(out, ' ');
        sb_append_cstr(out, lang >= 0 ? maps_word_for(canon[c], lang) : canon[c]);
    }
}

const char *maps_word_for(const char *canon, int lang)
{
    for (size_t i = 0; i < g_maps[lang].len; i++) {
        MapEntry *e = &g_maps[lang].data[i];
        if (e->ncanon == 1 && strcmp(e->canon[0], canon) == 0 && e->nalts) return e->alts[0];
    }
    return canon;
}

/* ====================================================================== message catalog */

static StrMap g_catalog[LANG_COUNT];     /* "section\x1fkey" -> text */

static char *decode_text(const char *s, size_t n)
{
    StrBuf sb;
    sb_init(&sb);
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '\\' && i + 1 < n && (s[i + 1] == 'n' || s[i + 1] == '\\')) {
            sb_append_char(&sb, s[i + 1] == 'n' ? '\n' : '\\');
            i++;
        } else {
            sb_append_char(&sb, s[i]);
        }
    }
    char *r = xstrndup(sb_cstr(&sb), sb.len);
    sb_free(&sb);
    return r;
}

bool catalog_load(const char *dir)
{
    for (int lang = 0; lang < LANG_COUNT; lang++) {
        strmap_init(&g_catalog[lang]);
        char path[4096], name[64];
        snprintf(name, sizeof name, "messages.%s", LANG_CODES[lang]);
        char *data;
        size_t len;
        if (!read_lang(dir, name, path, sizeof path, &data, &len)) { fprintf(stderr, "queen: can't read %s\n", path); return false; }
        char section[64] = "";
        size_t pos = 0;
        while (pos < len) {
            size_t eol = pos;
            while (eol < len && data[eol] != '\n') eol++;
            const char *line = data + pos;
            size_t n = eol - pos;
            pos = eol + 1;
            const char *t = line;
            size_t tn = n;
            strip(&t, &tn);
            if (!tn || t[0] == '#') continue;
            if (line[0] == '[' && n >= 2 && line[n - 1] == ']') {
                size_t sl = n - 2 < sizeof section - 1 ? n - 2 : sizeof section - 1;
                memcpy(section, line + 1, sl);
                section[sl] = '\0';
                continue;
            }
            const char *sep = NULL;
            for (size_t i = 0; i + 3 <= n; i++)
                if (line[i] == ' ' && line[i + 1] == '=' && line[i + 2] == ' ') { sep = line + i; break; }
            if (!sep) { fprintf(stderr, "queen: %s: expected `key = text`\n", path); free(data); return false; }
            char key[256];
            snprintf(key, sizeof key, "%s\x1f%.*s", section, (int)(sep - line), line);
            char *text = decode_text(sep + 3, n - (size_t)(sep + 3 - line));
            strmap_set(&g_catalog[lang], key, strlen(key), text);
        }
        free(data);
    }
    return true;
}

const char *catalog_get(const char *section, const char *key, int lang)
{
    char k[256];
    snprintf(k, sizeof k, "%s\x1f%s", section, key);
    void *v;
    if (strmap_get(&g_catalog[lang], k, strlen(k), &v)) return v;
    return NULL;
}

/* ====================================================================== languages of a run */

int g_lang = LANG_EN;
int g_display = LANG_EN;
bool g_no_mentor;
bool g_level_1_0;

static int lang_index(const char *code2)
{
    for (int i = 0; i < LANG_COUNT; i++) if (strcmp(LANG_CODES[i], code2) == 0) return i;
    return -1;
}

int system_lang(void)
{
    const char *q = getenv("QUEEN_LANG");
    if (q && *q) {
        char low[8] = {0};
        for (int i = 0; i < 7 && q[i]; i++) low[i] = (char)((q[i] >= 'A' && q[i] <= 'Z') ? q[i] + 32 : q[i]);
        int k = lang_index(low);
        if (k >= 0) return k;
    }
    const char *vars[] = {"LC_ALL", "LC_MESSAGES", "LANG"};
    for (int i = 0; i < 3; i++) {
        const char *v = getenv(vars[i]);
        if (v && *v) {                         /* the first non-empty one decides */
            char code[3] = {0};
            for (int j = 0; j < 2 && v[j]; j++) code[j] = (char)((v[j] >= 'A' && v[j] <= 'Z') ? v[j] + 32 : v[j]);
            return lang_index(code);
        }
    }
    return -1;
}

/* ====================================================================== fill() */

static const char *const KEYWORD_PARAMS[][2] = {
    {"LET", "let"}, {"FOR", "for"}, {"IN", "in"}, {"IF", "if"}, {"RETURN", "return"}, {"ASK", "ask"},
    {"T", "true"}, {"F", "false"}, {"RANGE", "range"}, {"NUM", "number"}, {"TXT", "text"},
    {"LEN", "length"}, {"PLAN", "plan"}, {"MOVE", "move"}, {"ELSE", "else"}, {"NEED", "need"}, {"BREAK", "break"},
    {"WHEN", "when"}, {"GET", "get"}, {"FUNC", "func"}, {"AND", "and"}, {"EXISTS", "exists"},
    {"SAVE", "save"}, {"INIT", "init"}, {"SELF", "self"}, {"IS", "is"},
    {"USE_FILE", "use_file"}, {"USE_LIBRARY", "use_library"}, {"NAMED", "named"}, {"POINTER", "pointer"},
    {"VERSION", "version"}, {"USE_MODULE", "use_module"}, {"RESIGN", "resign"},
    {"OR", "or"}, {"NOT", "not"}, {"DIV", "div"}, {"ROUND", "round"}, {"FLOOR", "floor"},
    {"CONST", "const"}, {"COPY", "copy"}, {"SORT", "sort"},
    {"CHOOSE", "choose"}, {"NOTHING", "nothing"},
    {"FROM", "from"}, {"TO", "to"}, {"CLAMP", "clamped"},
    {"FIND", "find"}, {"WHERE", "where"}, {"BY", "by"}, {"FIRST", "first"},
};

static const char *lookup_param(const char *name, size_t n, const Param *params, int nparams, size_t *len)
{
    for (int i = nparams - 1; i >= 0; i--)          /* later params win, like dict.update */
        if (strlen(params[i].name) == n && memcmp(params[i].name, name, n) == 0) {
            *len = params[i].len;
            return params[i].value;
        }
    for (size_t i = 0; i < sizeof KEYWORD_PARAMS / sizeof KEYWORD_PARAMS[0]; i++)
        if (strlen(KEYWORD_PARAMS[i][0]) == n && memcmp(KEYWORD_PARAMS[i][0], name, n) == 0) {
            const char *w = maps_word_for(KEYWORD_PARAMS[i][1], g_display);
            *len = strlen(w);
            return w;
        }
    return NULL;
}

void fill(StrBuf *out, const char *t, const Param *params, int nparams)
{
    size_t n = strlen(t);
    for (size_t i = 0; i < n; i++) {
        if (t[i] == '{' && i + 1 < n && t[i + 1] == '{') { sb_append_char(out, '{'); i++; continue; }
        if (t[i] == '}' && i + 1 < n && t[i + 1] == '}') { sb_append_char(out, '}'); i++; continue; }
        if (t[i] == '{') {
            const char *close = strchr(t + i + 1, '}');
            if (close) {
                size_t len = (size_t)(close - (t + i + 1));
                size_t vlen;
                const char *v = lookup_param(t + i + 1, len, params, nparams, &vlen);
                if (v) sb_append(out, v, vlen);
                else sb_append(out, t + i, len + 2);              /* unknown: left as {name} */
                i = (size_t)(close - t);
                continue;
            }
        }
        sb_append_char(out, t[i]);
    }
}

/* ====================================================================== errors */

void err_reset(FrontCtx *ctx) { memset(&ctx->err, 0, sizeof ctx->err); }

void err_param_str(FrontCtx *ctx, const char *name, Str value)
{
    if (ctx->err.nparams < MAX_PARAMS) {
        Str v = str_dup(ctx->arena, value.s, value.n);
        ctx->err.params[ctx->err.nparams++] = (Param){name, v.s, v.n};
    }
}

void err_param(FrontCtx *ctx, const char *name, const char *value)
{
    err_param_str(ctx, name, (Str){value, strlen(value)});
}

void err_param_int(FrontCtx *ctx, const char *name, long value)
{
    char buf[32];
    snprintf(buf, sizeof buf, "%ld", value);
    err_param(ctx, name, buf);
}

_Noreturn void raise_error(FrontCtx *ctx, const char *key, int line, int col, int length)
{
    for (int i = 0; i < ctx->nforms; i++) {      /* a word in the wrong form on this line broke it (D-061) */
        FormNote *f = &ctx->forms[i];
        if (f->line != line || !strcmp(key, "word_form")) continue;
        ctx->err.nparams = 0;
        ctx->err.hint = NULL;
        err_param_str(ctx, "got", f->got);
        err_param_str(ctx, "want", f->want);
        err_param(ctx, "phrase", f->phrase);
        key = "word_form";
        col = f->col;
        length = f->length;
        break;
    }
    ctx->err.key = key;
    ctx->err.file = ctx->file;
    ctx->err.line = line;
    ctx->err.col = col;
    ctx->err.length = length < 1 ? 1 : length;
    longjmp(ctx->jmp, 1);
}

static const char *ui(const char *key) { const char *s = catalog_get("ui", key, g_lang); return s ? s : key; }

static void colored(StrBuf *out, const char *code, const char *s, size_t n, bool on)
{
    if (on) { sb_append_cstr(out, "\033["); sb_append_cstr(out, code); sb_append_char(out, 'm'); }
    sb_append(out, s, n);
    if (on) sb_append_cstr(out, "\033[0m");
}

void render_error(StrBuf *out, const QError *e, const char *src, size_t n, const char *filename, bool color)
{
    StrBuf line;
    sb_init(&line);
    sb_append_cstr(&line, ui("error"));
    if (e->line) {
        char tail[64];
        sb_append_cstr(&line, " — ");
        sb_append_cstr(&line, filename);
        snprintf(tail, sizeof tail, ", %s %d", ui("line"), e->line);
        sb_append_cstr(&line, tail);
    }
    colored(out, "1;31", line.data, line.len, color);

    /* the source line: lines = source.split("\n"), shown with tabs as 4 spaces */
    if (e->line && n > 0) {
        int ln = 1;
        size_t start = 0;
        for (size_t i = 0; i < n && ln < e->line; i++) if (src[i] == '\n') { ln++; start = i + 1; }
        if (ln == e->line) {
            size_t end = start;
            while (end < n && src[end] != '\n') end++;
            while (end > start && src[end - 1] == '\r') end--;          /* rstrip("\r") */
            char num[16];
            int numlen = snprintf(num, sizeof num, "%d", e->line);
            sb_append_cstr(out, "\n  ");
            sb_append_cstr(out, num);
            sb_append_cstr(out, " │ ");
            for (size_t i = start; i < end; i++) {
                if (src[i] == '\t') sb_append_cstr(out, "    ");
                else sb_append_char(out, src[i]);
            }
            if (e->col) {
                sb_clear(&line);
                sb_append_cstr(&line, "  ");
                for (int i = 0; i < numlen + 3 + e->col - 1; i++) sb_append_char(&line, ' ');
                for (int i = 0; i < e->length; i++) sb_append_char(&line, '^');
                sb_append_char(out, '\n');
                colored(out, "31", line.data, line.len, color);
            }
        }
    }

    sb_append_cstr(out, "\n  ");
    const char *tmpl = catalog_get("msg", e->key, g_lang);
    if (tmpl) fill(out, tmpl, e->params, e->nparams);
    else sb_append_cstr(out, e->key);

    if (e->details) sb_append_cstr(out, e->details);

    if (g_no_mentor) {
        /* the error stays, the teacher goes quiet (D-036) */
    } else if (e->hints_set) {
        for (int h = 0; h < e->nhints; h++) {          /* params = dict(err.params); params.update(hint params) */
            Param merged[2 * MAX_PARAMS];
            int nm = 0;
            for (int i = 0; i < e->nparams; i++) merged[nm++] = e->params[i];
            for (int i = 0; i < e->hints[h].nparams; i++) merged[nm++] = e->hints[h].params[i];
            const char *htmpl = catalog_get("hint", e->hints[h].key, g_lang);
            sb_clear(&line);
            sb_append_cstr(&line, "  "); sb_append_cstr(&line, catalog_get("ui", "hint_mark", g_lang)); sb_append_char(&line, ' ');
            if (htmpl) fill(&line, htmpl, merged, nm);
            else sb_append_cstr(&line, e->hints[h].key);
            sb_append_char(out, '\n');
            colored(out, "33", line.data, line.len, color);
        }
    } else {
        const char *hint_key = e->hint ? e->hint : e->key;
        const char *htmpl = catalog_get("hint", hint_key, g_lang);
        if (htmpl) {
            sb_clear(&line);
            sb_append_cstr(&line, "  "); sb_append_cstr(&line, catalog_get("ui", "hint_mark", g_lang)); sb_append_char(&line, ' ');
            fill(&line, htmpl, e->params, e->nparams);
            sb_append_char(out, '\n');
            colored(out, "33", line.data, line.len, color);
        }
    }
    if (e->tail) sb_append_cstr(out, e->tail);
    sb_free(&line);
}

/* ====================================================================== reading a source file */

char *source_load(const char *path, size_t *len_out, int *why)
{
    struct stat st;
    if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) { *why = SRC_FOLDER; return NULL; }
    FILE *f = fopen(path, "rb");
    if (!f) { *why = SRC_MISSING; return NULL; }
    StrBuf raw;
    sb_init(&raw);
    char buf[8192];
    size_t k;
    while ((k = fread(buf, 1, sizeof buf, f)) > 0) sb_append(&raw, buf, k);
    fclose(f);
    if (!utf8_valid(raw.data ? raw.data : "", raw.len)) {
        sb_free(&raw);
        *why = SRC_NOT_UTF8;
        return NULL;
    }
    StrBuf out;                                              /* universal newlines */
    sb_init(&out);
    sb_reserve(&out, raw.len);
    for (size_t i = 0; i < raw.len; i++) {
        char c = raw.data[i];
        if (c == '\r') { sb_append_char(&out, '\n'); if (i + 1 < raw.len && raw.data[i + 1] == '\n') i++; }
        else sb_append_char(&out, c);
    }
    sb_free(&raw);
    size_t skip = 0;                                         /* BOMs */
    while (out.len - skip >= 3 && memcmp(out.data + skip, "\xEF\xBB\xBF", 3) == 0) skip += 3;
    char *src = malloc(out.len - skip + 1);
    if (!src) { fputs("queen: out of memory\n", stderr); exit(1); }
    memcpy(src, sb_cstr(&out) + skip, out.len - skip);
    src[out.len - skip] = '\0';
    *len_out = out.len - skip;
    sb_free(&out);
    *why = SRC_OK;
    return src;
}

/* ====================================================================== libraries that come with QUEEN (D-057) */

static const struct { const char *name, *file; } PACKAGES[] = {
    {"raylib", "raylib.redo"}, {"window", "window.qn"}, {"окно", "window.qn"},
};

/* What may stand in `as WHAT use` (D-059): one table, read by the lexer, the parser and their messages.
 * A new kind (api, abi, standard…) is a line here, a word in the maps and a handler in vm.c. */
const char *const USE_KINDS[USE_KIND_COUNT] = {"use_file", "use_module", "use_library"};

int use_kind_of(Str canon)
{
    for (int i = 0; i < USE_KIND_COUNT; i++) if (str_eq(canon, USE_KINDS[i])) return i + 1;
    return USE_PLAIN;
}

const char *package_file(Str name)
{
    for (size_t i = 0; i < sizeof PACKAGES / sizeof PACKAGES[0]; i++)
        if (str_eq(name, PACKAGES[i].name)) return PACKAGES[i].file;
    return NULL;
}
