/* KING v1 — base layer: memory, growable buffers, UTF-8, a string-keyed hash map.
 * C11, no dependencies. Procedural on purpose: plain structs + functions.
 *
 * Out-of-memory policy: functions that allocate return false / NULL on failure instead of
 * aborting, because QUEEN reports "out of memory" as an ordinary teacher error (spec §6.3). */
#ifndef KING_BASE_H
#define KING_BASE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* ---------- growable byte buffer (always NUL-terminated when non-empty) ---------- */
typedef struct {
    char *data;
    size_t len;
    size_t cap;
} StrBuf;

void sb_init(StrBuf *sb);
void sb_free(StrBuf *sb);
void sb_clear(StrBuf *sb);
bool sb_reserve(StrBuf *sb, size_t extra);
bool sb_append(StrBuf *sb, const char *s, size_t n);
bool sb_append_cstr(StrBuf *sb, const char *s);
bool sb_append_char(StrBuf *sb, char c);
const char *sb_cstr(StrBuf *sb); /* "" for an empty buffer */

/* ---------- generic dynamic array helper ----------
 * Usage:  struct { int *data; size_t len, cap; } v = {0};
 *         if (!VEC_PUSH(v, 42)) handle_oom();                                           */
bool vec_grow(void **data, size_t *cap, size_t elem_size, size_t needed);
#define VEC_PUSH(v, value) \
    (vec_grow((void **)&(v).data, &(v).cap, sizeof(*(v).data), (v).len + 1) \
         ? ((v).data[(v).len++] = (value), true) : false)
#define VEC_FREE(v) do { free((v).data); (v).data = NULL; (v).len = (v).cap = 0; } while (0)

/* ---------- UTF-8 ---------- */
/* Decodes one code point at s[0..n). Returns its byte length (1..4) and stores the code point,
 * or 0 for an invalid / truncated / overlong / surrogate sequence. */
int utf8_decode(const char *s, size_t n, uint32_t *cp);
/* Encodes a code point into out[0..4). Returns the byte length, or 0 if cp is not encodable. */
int utf8_encode(uint32_t cp, char out[4]);
bool utf8_valid(const char *s, size_t n);
/* Number of code points (QUEEN's "characters") in valid UTF-8. */
size_t utf8_length(const char *s, size_t n);
/* Byte offset of the code point with the given index (0-based), or (size_t)-1 if out of range. */
size_t utf8_offset(const char *s, size_t n, size_t index);

/* ---------- string-keyed hash map (open addressing, FNV-1a, keeps insertion order) ---------- */
typedef struct {
    char *key;      /* owned copy, NUL-terminated */
    size_t key_len;
    void *value;
    uint32_t hash;
    bool used;
} StrMapSlot;

typedef struct {
    StrMapSlot *slots;    /* hash table: indices into order[] are not needed, slots hold entries */
    size_t cap;           /* power of two */
    size_t count;
    char **order;         /* keys in insertion order (pointers into slots' keys) */
    size_t order_len, order_cap;
} StrMap;

uint32_t hash_bytes(const char *s, size_t n);
void strmap_init(StrMap *m);
void strmap_free(StrMap *m); /* frees keys, not values */
bool strmap_set(StrMap *m, const char *key, size_t key_len, void *value);
bool strmap_get(const StrMap *m, const char *key, size_t key_len, void **value_out);

#endif
