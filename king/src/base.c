#include "base.h"

#include <stdlib.h>
#include <string.h>

/* ---------- StrBuf ---------- */

void sb_init(StrBuf *sb) { sb->data = NULL; sb->len = 0; sb->cap = 0; }

void sb_free(StrBuf *sb) { free(sb->data); sb_init(sb); }

void sb_clear(StrBuf *sb) { sb->len = 0; if (sb->data) sb->data[0] = '\0'; }

bool sb_reserve(StrBuf *sb, size_t extra)
{
    if (extra > SIZE_MAX - sb->len - 1) return false;
    size_t need = sb->len + extra + 1;
    if (need <= sb->cap) return true;
    size_t cap = sb->cap ? sb->cap : 16;
    while (cap < need) {
        if (cap > SIZE_MAX / 2) { cap = need; break; }
        cap *= 2;
    }
    char *p = realloc(sb->data, cap);
    if (!p) return false;
    sb->data = p;
    sb->cap = cap;
    return true;
}

bool sb_append(StrBuf *sb, const char *s, size_t n)
{
    if (!sb_reserve(sb, n)) return false;
    if (n) memcpy(sb->data + sb->len, s, n);
    sb->len += n;
    sb->data[sb->len] = '\0';
    return true;
}

bool sb_append_cstr(StrBuf *sb, const char *s) { return sb_append(sb, s, strlen(s)); }

bool sb_append_char(StrBuf *sb, char c) { return sb_append(sb, &c, 1); }

const char *sb_cstr(StrBuf *sb) { return sb->data ? sb->data : ""; }

/* ---------- vectors ---------- */

bool vec_grow(void **data, size_t *cap, size_t elem_size, size_t needed)
{
    if (needed <= *cap) return true;
    size_t c = *cap ? *cap : 8;
    while (c < needed) {
        if (c > SIZE_MAX / 2) return false;
        c *= 2;
    }
    if (c > SIZE_MAX / elem_size) return false;
    void *p = realloc(*data, c * elem_size);
    if (!p) return false;
    *data = p;
    *cap = c;
    return true;
}

/* ---------- UTF-8 ---------- */

int utf8_decode(const char *str, size_t n, uint32_t *cp)
{
    const unsigned char *s = (const unsigned char *)str;
    if (n == 0) return 0;
    unsigned char c = s[0];
    if (c < 0x80) { *cp = c; return 1; }
    int len;
    uint32_t v, min;
    if ((c & 0xE0) == 0xC0)      { len = 2; v = c & 0x1F; min = 0x80; }
    else if ((c & 0xF0) == 0xE0) { len = 3; v = c & 0x0F; min = 0x800; }
    else if ((c & 0xF8) == 0xF0) { len = 4; v = c & 0x07; min = 0x10000; }
    else return 0;
    if ((size_t)len > n) return 0;
    for (int i = 1; i < len; i++) {
        if ((s[i] & 0xC0) != 0x80) return 0;
        v = (v << 6) | (s[i] & 0x3F);
    }
    if (v < min || v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF)) return 0; /* overlong / range / surrogate */
    *cp = v;
    return len;
}

int utf8_encode(uint32_t cp, char out[4])
{
    if (cp < 0x80) { out[0] = (char)cp; return 1; }
    if (cp < 0x800) {
        out[0] = (char)(0xC0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp >= 0xD800 && cp <= 0xDFFF) return 0;
    if (cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }
    if (cp <= 0x10FFFF) {
        out[0] = (char)(0xF0 | (cp >> 18));
        out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[3] = (char)(0x80 | (cp & 0x3F));
        return 4;
    }
    return 0;
}

bool utf8_valid(const char *s, size_t n)
{
    size_t i = 0;
    while (i < n) {
        uint32_t cp;
        int k = utf8_decode(s + i, n - i, &cp);
        if (!k) return false;
        i += (size_t)k;
    }
    return true;
}

size_t utf8_length(const char *s, size_t n)
{
    size_t count = 0;
    for (size_t i = 0; i < n; i++)
        if (((unsigned char)s[i] & 0xC0) != 0x80) count++;
    return count;
}

size_t utf8_offset(const char *s, size_t n, size_t index)
{
    size_t count = 0;
    for (size_t i = 0; i < n; i++) {
        if (((unsigned char)s[i] & 0xC0) != 0x80) {
            if (count == index) return i;
            count++;
        }
    }
    return (size_t)-1;
}

/* ---------- StrMap ---------- */

uint32_t hash_bytes(const char *s, size_t n)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= (unsigned char)s[i];
        h *= 16777619u;
    }
    return h;
}

void strmap_init(StrMap *m) { memset(m, 0, sizeof *m); }

void strmap_free(StrMap *m)
{
    for (size_t i = 0; i < m->cap; i++)
        if (m->slots[i].used) free(m->slots[i].key);
    free(m->slots);
    free(m->order);
    strmap_init(m);
}

static StrMapSlot *find_slot(StrMapSlot *slots, size_t cap, const char *key, size_t len, uint32_t h)
{
    size_t i = h & (cap - 1);
    for (;;) {
        StrMapSlot *s = &slots[i];
        if (!s->used) return s;
        if (s->hash == h && s->key_len == len && memcmp(s->key, key, len) == 0) return s;
        i = (i + 1) & (cap - 1);
    }
}

static bool rehash(StrMap *m, size_t new_cap)
{
    StrMapSlot *slots = calloc(new_cap, sizeof *slots);
    if (!slots) return false;
    for (size_t i = 0; i < m->cap; i++) {
        StrMapSlot *old = &m->slots[i];
        if (old->used) *find_slot(slots, new_cap, old->key, old->key_len, old->hash) = *old;
    }
    free(m->slots);
    m->slots = slots;
    m->cap = new_cap;
    return true;
}

bool strmap_set(StrMap *m, const char *key, size_t key_len, void *value)
{
    if ((m->count + 1) * 4 > m->cap * 3) {              /* keep load factor under 3/4 */
        if (!rehash(m, m->cap ? m->cap * 2 : 16)) return false;
    }
    uint32_t h = hash_bytes(key, key_len);
    StrMapSlot *s = find_slot(m->slots, m->cap, key, key_len, h);
    if (s->used) { s->value = value; return true; }
    char *copy = malloc(key_len + 1);
    if (!copy) return false;
    memcpy(copy, key, key_len);
    copy[key_len] = '\0';
    if (!vec_grow((void **)&m->order, &m->order_cap, sizeof(char *), m->order_len + 1)) {
        free(copy);
        return false;
    }
    s->key = copy;
    s->key_len = key_len;
    s->value = value;
    s->hash = h;
    s->used = true;
    m->order[m->order_len++] = copy;
    m->count++;
    return true;
}

bool strmap_get(const StrMap *m, const char *key, size_t key_len, void **value_out)
{
    if (!m->cap) return false;
    StrMapSlot *s = find_slot(m->slots, m->cap, key, key_len, hash_bytes(key, key_len));
    if (!s->used) return false;
    if (value_out) *value_out = s->value;
    return true;
}
