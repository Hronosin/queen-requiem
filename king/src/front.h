/* KING v1 front end: language maps, message catalog, lexer, parser, error rendering, tree dump.
 * Ports queen_requiem/{langs,catalog,lexer,parser,errors,astdump}.py ONE TO ONE: same algorithm, same
 * error keys, same positions. Positions count characters (code points), like the reference.
 *
 * Memory: everything the front end builds lives in an Arena, freed at once.
 * Errors: QUEEN's compile errors are raised with longjmp (the reference raises an exception). */
#ifndef KING_FRONT_H
#define KING_FRONT_H

#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "base.h"

/* ---------- arena ---------- */
typedef struct ArenaChunk ArenaChunk;
typedef struct { ArenaChunk *head; } Arena;
void *arena_alloc(Arena *a, size_t n);           /* zeroed; exits with a message on out-of-memory */
void arena_free(Arena *a);
/* A growable array living in an arena (nothing to free, nothing leaks when an error longjmps out). */
#define AVEC_PUSH(arena, v, value) do { \
        if ((v).len == (v).cap) { \
            size_t nc_ = (v).cap ? (v).cap * 2 : 16; \
            void *p_ = arena_alloc((arena), nc_ * sizeof(*(v).data)); \
            if ((v).len) memcpy(p_, (v).data, (v).len * sizeof(*(v).data)); \
            (v).data = p_; \
            (v).cap = nc_; \
        } \
        (v).data[(v).len++] = (value); \
    } while (0)

/* ---------- text (UTF-8, not necessarily NUL-terminated, but arena copies are) ---------- */
typedef struct { const char *s; size_t n; } Str;
Str str_dup(Arena *a, const char *s, size_t n);
Str str_cstr(const char *s);
bool str_eq(Str a, const char *lit);
bool str_same(Str a, Str b);

/* ---------- language maps (lang/<code>.map) ---------- */
enum { LANG_EN = 0, LANG_RU = 1, LANG_COUNT = 2 };
extern const char *const LANG_CODES[LANG_COUNT];
typedef struct { const char *name; const char *data; size_t len; } EmbeddedFile;
extern const EmbeddedFile EMBEDDED_LANG[];        /* lang/ inside the binary (build/…/lang_embed.c) */
bool maps_load(const char *lang_dir);            /* lang_dir NULL: the copy inside the binary;
                                                  * prints a reason and returns false on failure */
/* Looks up a keyword phrase (lowercased words joined by single spaces). On success fills the canonical
 * keywords (1..2) and the bitmask of languages that spell it this way. */
bool maps_phrase(const char *key, size_t key_len, const char **canon, int *ncanon, unsigned *langs);
int maps_max_phrase(void);
/* forms: (D-061) — a keyword phrase of nwords words that these words would be if one or more of them were in
 * the form its phrase uses; at least one word must be exactly right. Gives the phrase and the first word off. */
bool maps_have_forms(void);
bool maps_form_lemma(const char *word, size_t n);
const char *maps_form_match(char *const *words, int nwords, int *off, const char **canon, int *ncanon);
/* How a canonical keyword or Weathergirl name is written in a language (first spelling in its map). */
const char *maps_word_for(const char *canon, int lang);
void maps_word_for_seq(StrBuf *out, const char *const *canon, int ncanon, int lang);   /* lang -1: canonical */
/* Weathergirl aliases (every one-word spelling of a non-keyword entry, all languages), in the order the
 * reference's BUILTIN_ALIASES dict has them; maps_alias_canon returns NULL for a name that isn't one. */
size_t maps_alias_count(void);
void maps_alias_at(size_t i, const char **alias, const char **canon);
const char *maps_alias_canon(const char *s, size_t n);

/* ---------- message catalog (lang/messages.<code>) ---------- */
bool catalog_load(const char *lang_dir);
const char *catalog_get(const char *section, const char *key, int lang);  /* NULL if missing */

typedef struct { const char *name; const char *value; size_t len; } Param;  /* value may contain NUL */
#define MAX_PARAMS 8

/* ---------- the two languages of a run (spec §4.5) ---------- */
extern int g_lang;      /* message language: what the human reads */
extern int g_display;   /* program language: how the program speaks */
extern bool g_no_mentor; /* --no-mentor: errors without hints (D-036) */
extern bool g_level_1_0; /* QUEEN_LEVEL=1.0: only the language of 1.0 — for comparing with the prototype */
int system_lang(void);  /* QUEEN_LANG, then LC_ALL / LC_MESSAGES / LANG; -1 if none / unsupported */

/* fill(template, params) exactly like the reference: str.format_map with keyword words of the program
 * language added, `{{`/`}}` as braces, and unknown names left as `{name}`. */
void fill(StrBuf *out, const char *tmpl, const Param *params, int nparams);

/* ---------- errors (compile errors here; runtime errors fill the extra fields, see vm.h) ---------- */
#define MAX_HINTS 4
typedef struct {
    const char *key;
    Param params[MAX_PARAMS];
    int nparams;
} Hint;

typedef struct {
    const char *key;
    int line, col, length;            /* line 0 = no position */
    int file;                         /* which source file the line is in (0: the main program) */
    Param params[MAX_PARAMS];
    int nparams;
    const char *hint;                 /* explicit hint key (NULL = the default hint for `key`, if any) */
    /* runtime errors: an explicit list of hints (hints_set; may be empty), extra lines under the
     * message (details, already indented) and the autopsy (already rendered, coloured or not) */
    bool hints_set;
    Hint hints[MAX_HINTS];
    int nhints;
    const char *details;
    const char *tail;
} QError;

/* A phrase written with one word in another form ("как библиотекой используй", D-061): noted by the lexer, which
 * changes nothing; only if an error is raised on that line does it become the error — the one that explains. */
typedef struct { int line, col, length; Str got, want; const char *phrase; } FormNote;
#define MAX_FORM_NOTES 16

typedef struct {
    jmp_buf jmp;
    QError err;
    Arena *arena;
    int file;           /* the file being read: its nodes and errors carry this number */
    bool redo;          /* a .redo file (D-056): -> is a token */
    FormNote forms[MAX_FORM_NOTES];
    int nforms;
} FrontCtx;

_Noreturn void raise_error(FrontCtx *ctx, const char *key, int line, int col, int length);
void err_param(FrontCtx *ctx, const char *name, const char *value);   /* call before raise_error */
void err_param_str(FrontCtx *ctx, const char *name, Str value);       /* keeps NULs inside */
void err_param_int(FrontCtx *ctx, const char *name, long value);
void err_reset(FrontCtx *ctx);

/* Renders an error report exactly like errors.render. The autopsy (runtime errors only) comes ready in e->tail. */
void render_error(StrBuf *out, const QError *e, const char *source, size_t source_len,
                  const char *filename, bool color);

/* ---------- tokens ---------- */
typedef enum { T_NUM, T_STR, T_NAME, T_KW, T_OP, T_NEWLINE, T_INDENT, T_DEDENT, T_EOF } TokKind;

typedef struct {
    TokKind kind;
    Str value;          /* NAME / KW (canonical) / OP / STR (decoded text); NUM: ASCII digits, no '_' */
    bool is_float;      /* NUM only */
    int line, col;      /* col counts characters, 1-based */
    Str raw;            /* as written in the source */
    int raw_chars;      /* length of raw in characters */
    bool c_code;        /* a C prototype under `as library use …:` — C's words, never translated */
} Token;

typedef struct {
    Token *data;
    size_t len, cap;
    int counts[LANG_COUNT];   /* keywords seen that only one language spells this way */
} TokenList;

/* Reads a source file the way QUEEN reads programs: strict UTF-8, universal newlines, BOMs stripped.
 * Returns a malloc'd, NUL-terminated text, or NULL with *why = SRC_MISSING / SRC_NOT_UTF8 / SRC_FOLDER. */
enum { SRC_OK, SRC_MISSING, SRC_NOT_UTF8, SRC_FOLDER };
char *source_load(const char *path, size_t *len, int *why);

/* Could this text be a name in a program? (what the lexer reads as one word, and not a keyword) */
bool is_name_text(const char *s, size_t n);

/* `as library use "raylib"`: a library that comes with QUEEN (lib/ in the binary), or NULL */
const char *package_file(Str name);

/* Lexes a source (already decoded from the file: universal newlines, BOMs stripped). */
void lex(FrontCtx *ctx, const char *src, size_t n, TokenList *out);

/* ---------- parse tree ---------- */
typedef enum {
    N_LET, N_ASSIGN, N_EXPRSTMT, N_IF, N_WHILE, N_FOR, N_REPEAT, N_FUNC, N_RETURN, N_BREAK, N_CONTINUE,
    N_SAY, N_INSPECT, N_USE, N_PLAN, N_MOVE, N_RESIGN, N_NEED, N_WHEN, N_TACTIC, N_SWITCH, N_CLASS, N_FIELD,
    N_NUM, N_STR, N_INTERP, N_NAME, N_CONST, N_LIST, N_DICT, N_BIN, N_LOGIC, N_NOT, N_NEG, N_IN, N_IS,
    N_INDEX, N_ATTR, N_CALL, N_ASK, N_SELF, N_SUPER, N_DEG, N_POINTER, N_DEREF,
    N_CDECL, N_CPARAM, N_REDO, N_CSTRUCT, N_CCONST, N_CVALUE, N_CVERSION, N_CMARK, N_BNOT, N_CHOOSE, N_ARM, N_UNPACK, N_RANGE, N_BETWEEN, N_GOAL, N_KIND_COUNT
} NodeKind;

typedef struct Node Node;
typedef struct { Node **data; size_t len, cap; bool present; } NodeList;   /* present=false: nil */
typedef struct { Str *data; size_t len, cap; } StrList;

/* Generic slots; which slot means what is listed per kind in parser.c (and printed by astdump.c). */
struct Node {
    NodeKind kind;
    int line, col, length;
    int file;               /* which source file (0: the main program; `as file use` brings in others) */
    Str s1, s2;             /* names, operators, texts */
    bool has_s2;            /* s2 is nil when false (For.var2, Class.parent) */
    Node *n1, *n2, *n3;     /* child expressions / statements */
    NodeList l1, l2;        /* bodies, argument lists, ... */
    StrList params;         /* Func.params */
    bool flag;              /* Switch.on, In.negate */
    int cval;               /* Const: 0 nil, 1 true, 2 false */
    bool is_float;          /* Num */
    /* Interp: parts in l1; a NULL item means "text", whose text is in texts[i] */
    Str *texts;
};

/* Parses tokens into a program (list of statements). */
NodeList parse_program(FrontCtx *ctx, TokenList *toks);

/* N_USE: cval says which kind (`use files` is USE_PLAIN) */
enum { USE_PLAIN, USE_FILE, USE_MODULE, USE_LIBRARY };   /* library: flag = a .redo file, no block */
/* n1: the version asked for (`version "5.5"`, an N_STR) or NULL — only a library with a .redo file (D-059) */
#define USE_KIND_COUNT 3
extern const char *const USE_KINDS[USE_KIND_COUNT];      /* their canonical words, USE_FILE first */
int use_kind_of(Str canon);                              /* USE_FILE… or USE_PLAIN when it is no kind */

/* C types in the block of `as library use` (D-055). N_USE(library).l1 holds N_CDECL: s1 the function's name,
 * cval its result type, s2 that type as written, l1 the N_CPARAMs (cval type, s1 name or "", s2 as written). */
enum { CT_VOID, CT_BOOL, CT_CHAR, CT_SCHAR, CT_UCHAR, CT_SHORT, CT_USHORT, CT_INT, CT_UINT, CT_LONG, CT_ULONG,
       CT_LLONG, CT_ULLONG, CT_FLOAT, CT_DOUBLE, CT_OTHER,     /* CT_OTHER: FILE, struct x… — only behind a * */
       CT_STRUCT };                                            /* a struct of a .redo file: its number there */
#define CT_BASE(t) ((t) & 0xFF)
#define CT_STARS(t) (((t) >> 8) & 0xF)
#define CT_CONST (1 << 12)                       /* what the last * points at is const: C only reads it */
#define CT_STRUCT_NO(t) ((t) >> 16)
#define CT_POINTEE(t) (((t) & ~CT_CONST) - (1 << 8))     /* int * -> int, Vector2 ** -> Vector2 * */
#define CT_MAKE(base, stars) ((base) | ((stars) << 8))
#define CT_MAKE_STRUCT(no, stars) (CT_STRUCT | ((stars) << 8) | ((no) << 16))

/* A .redo file (D-056): N_REDO, l2 the library files to try (N_STR), l1 the declarations in order —
 * N_CSTRUCT (s1 name, l1 fields as N_CPARAM), N_CDECL (functions), N_CCONST for constants (s1 name, n1 value:
 * N_NUM — flag: negative —, N_STR, N_CONST, or N_CVALUE of a struct: s2 its name, cval its number, l1 values). */
/* Versions in a Redo file (D-059): the `versions:` block puts N_CVERSION into N_REDO.l1 (s1 its name, cval the
 * l1 index of the version it comes after, or -1 for a root); a library line's text may carry `version "5.5"` in
 * its n1 (an N_CMARK); N_CDECL.l2 and N_CCONST.l2 hold N_CMARKs: s1 a version, flag false `since`, true `gone`. */
Node *parse_redo(FrontCtx *ctx, TokenList *toks);


/* The canonical text form of a program (astdump.py). */
void dump_program(StrBuf *out, const NodeList *body);

#endif
