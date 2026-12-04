/* Weathergirl, module `files` (use files) — the reference's weathergirl.py, byte for byte.
 *
 * Relative paths start at the folder of the file the line is in (vm_file_dir), `~` is the home folder.
 * Text is read the way Python reads a text file: strict UTF-8, and "\r\n" / "\r" become "\n".
 * save/load speak JSON exactly like Python's json.dumps(indent=2, ensure_ascii=False) and json.loads,
 * including the line a broken file is reported at (D-043). */
#define _POSIX_C_SOURCE 200809L
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "numfmt.h"
#include "vm.h"

#define SAVE_DEPTH 1000     /* lists and dictionaries inside each other: a file keeps at most this many */

/* ====================================================================== paths (posixpath) */

/* os.path.expanduser */
static void expand_user(const char *p, size_t n, StrBuf *out)
{
    if (!n || p[0] != '~') { sb_append(out, p, n); return; }
    size_t i = 1;
    while (i < n && p[i] != '/') i++;
    const char *home = NULL;
    char name[256];
    if (i == 1) {
        home = getenv("HOME");
        if (!home) { struct passwd *pw = getpwuid(getuid()); home = pw ? pw->pw_dir : NULL; }
    } else if (i - 1 < sizeof name && !memchr(p + 1, '\0', i - 1)) {
        memcpy(name, p + 1, i - 1);
        name[i - 1] = '\0';
        struct passwd *pw = getpwnam(name);
        home = pw ? pw->pw_dir : NULL;
    }
    if (!home) { sb_append(out, p, n); return; }
    size_t h = strlen(home);
    while (h && home[h - 1] == '/') h--;                       /* userhome.rstrip("/") */
    if (!h && i == n) { sb_append_cstr(out, "/"); return; }   /* (userhome + path[i:]) or "/" */
    sb_append(out, home, h);
    sb_append(out, p + i, n - i);
}

/* os.path.normpath */
static void norm_path(const char *p, StrBuf *out)
{
    size_t n = strlen(p);
    if (!n) { sb_append_cstr(out, "."); return; }
    int lead = 0;
    if (p[0] == '/') lead = (n >= 2 && p[1] == '/' && (n == 2 || p[2] != '/')) ? 2 : 1;
    const char **comps = malloc((n + 1) * sizeof *comps);
    size_t *lens = malloc((n + 1) * sizeof *lens);
    size_t nc = 0;
    for (size_t i = 0; i < n;) {
        size_t j = i;
        while (j < n && p[j] != '/') j++;
        size_t len = j - i;
        if (len == 0 || (len == 1 && p[i] == '.')) { /* skip */ }
        else if (len == 2 && p[i] == '.' && p[i + 1] == '.') {
            if ((!lead && !nc) || (nc && lens[nc - 1] == 2 && comps[nc - 1][0] == '.' && comps[nc - 1][1] == '.'))
                comps[nc] = p + i, lens[nc++] = len;
            else if (nc) nc--;
        } else comps[nc] = p + i, lens[nc++] = len;
        i = j + 1;
    }
    for (int k = 0; k < lead; k++) sb_append_cstr(out, "/");
    for (size_t k = 0; k < nc; k++) {
        if (k) sb_append_cstr(out, "/");
        sb_append(out, comps[k], lens[k]);
    }
    if (!out->len) sb_append_cstr(out, ".");
    free(comps);
    free(lens);
}

/* os.path.dirname */
static size_t dir_len(const char *p, size_t n)
{
    size_t i = n;
    while (i && p[i - 1] != '/') i--;
    size_t head = i;
    size_t k = head;
    while (k && p[k - 1] == '/') k--;
    return k ? k : head;           /* head.rstrip("/") unless head is all slashes */
}

/* folder of the program: os.path.dirname(os.path.abspath(path)); malloc'd */
char *files_base_dir(const char *program)
{
    StrBuf full, norm;
    sb_init(&full);
    sb_init(&norm);
    if (program[0] != '/') {
        char cwd[4096];
        if (getcwd(cwd, sizeof cwd)) {
            sb_append_cstr(&full, cwd);
            if (!full.len || full.data[full.len - 1] != '/') sb_append_cstr(&full, "/");
        }
    }
    sb_append_cstr(&full, program);
    norm_path(sb_cstr(&full), &norm);
    size_t d = dir_len(norm.data, norm.len);
    char *r = malloc(d + 1);
    memcpy(r, norm.data, d);
    r[d] = '\0';
    sb_free(&full);
    sb_free(&norm);
    return r;
}

/* posixpath.normpath(posixpath.join(dir, rel)); dir "" = just rel. malloc'd */
char *files_join(const char *dir, const char *rel)
{
    StrBuf joined, norm;
    sb_init(&joined);
    sb_init(&norm);
    if (rel[0] != '/' && dir[0]) {
        sb_append_cstr(&joined, dir);
        if (joined.data[joined.len - 1] != '/') sb_append_char(&joined, '/');
    }
    sb_append_cstr(&joined, rel);
    norm_path(sb_cstr(&joined), &norm);
    char *r = malloc(norm.len + 1);
    if (r) { memcpy(r, norm.data, norm.len); r[norm.len] = '\0'; }
    sb_free(&joined);
    sb_free(&norm);
    return r;
}

/* posixpath.dirname, malloc'd */
char *files_dirname(const char *path)
{
    size_t d = dir_len(path, strlen(path));
    char *r = malloc(d + 1);
    if (r) { memcpy(r, path, d); r[d] = '\0'; }
    return r;
}

/* the path a program gave, made full: BASE_DIR joined with it unless it's absolute.
 * Kept in vm->scratch[2]; the result may contain NULs (then nothing can be found there). */
static const char *full_path(VM *vm, Text *t, size_t *len, const Node *at)
{
    StrBuf *out = &vm->scratch[2];
    out->len = 0;
    StrBuf ex;
    sb_init(&ex);
    expand_user(t->s, t->len, &ex);
    if (!ex.len || ex.data[0] != '/') {
        const char *b = vm_file_dir(vm, at ? at->file : 0);
        size_t bn = strlen(b);
        sb_append(out, b, bn);
        if (bn && b[bn - 1] != '/') sb_append_cstr(out, "/");
    }
    sb_append(out, ex.data, ex.len);
    sb_free(&ex);
    *len = out->len;
    return sb_cstr(out);
}

static bool has_nul(const char *p, size_t n) { return memchr(p, '\0', n) != NULL; }

static bool is_folder(const char *p, size_t n)
{
    struct stat st;
    return !has_nul(p, n) && stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool path_exists(const char *p, size_t n)
{
    struct stat st;
    return !has_nul(p, n) && stat(p, &st) == 0;
}

/* ====================================================================== file errors */

static bool valid_utf8(const char *s, size_t n)
{
    for (size_t i = 0; i < n;) {
        uint32_t cp;
        int k = utf8_decode(s + i, n - i, &cp);
        if (k <= 0) return false;
        i += (size_t)k;
    }
    return true;
}

/* _file_error: for a missing file, a file with a similar name in the same folder is suggested */
static _Noreturn void file_error(VM *vm, const char *key, const Node *at, Text *shown, const char *full,
                                 size_t full_n, const char *reason)
{
    char *nearby = NULL;
    size_t nearby_n = 0;
    if (!strcmp(key, "file_not_found")) {
        size_t d = dir_len(full, full_n);
        char *folder = malloc(d + 2);
        if (d) memcpy(folder, full, d);
        else folder[d++] = '.';
        folder[d] = '\0';
        size_t base = full_n;
        while (base && full[base - 1] != '/') base--;
        DIR *dir = has_nul(folder, d) ? NULL : opendir(folder);
        if (dir) {
            Str *cands = NULL;
            size_t nc = 0, cap = 0;
            struct dirent *e;
            while ((e = readdir(dir))) {
                if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
                size_t ln = strlen(e->d_name);
                if (!valid_utf8(e->d_name, ln)) continue;   /* the reference skips names that aren't UTF-8 */
                if (nc == cap) { cap = cap ? cap * 2 : 16; cands = realloc(cands, cap * sizeof *cands); }
                char *c = malloc(ln + 1);
                memcpy(c, e->d_name, ln + 1);
                cands[nc++] = (Str){c, ln};
            }
            closedir(dir);
            long best = close_match(full + base, full_n - base, cands, nc, 0.6);
            if (best >= 0) {
                /* os.path.join(os.path.dirname(shown), near) */
                size_t sd = dir_len(shown->s, shown->len);
                nearby = malloc(sd + 1 + cands[best].n + 1);
                memcpy(nearby, shown->s, sd);
                nearby_n = sd;
                if (sd && shown->s[sd - 1] != '/') nearby[nearby_n++] = '/';
                memcpy(nearby + nearby_n, cands[best].s, cands[best].n);
                nearby_n += cands[best].n;
            }
            for (size_t i = 0; i < nc; i++) free((char *)cands[i].s);
            free(cands);
        }
        free(folder);
    }
    rt_begin(vm, key, at);
    rt_param(vm, "path", shown->s, shown->len);
    if (reason) rt_param_cstr(vm, "reason", reason);
    if (!strcmp(key, "file_not_found")) {
        rt_hints(vm);
        if (nearby) {
            rt_hint(vm, "did_you_mean");
            rt_hint_param(vm, "s", nearby, nearby_n);
            free(nearby);
        }
        rt_hint(vm, "file_not_found");
    }
    rt_throw(vm);
}

/* _os_error: errno in QUEEN words */
static _Noreturn void os_error(VM *vm, int err, const char *missing, const Node *at, Text *shown,
                               const char *full, size_t full_n)
{
    if (err == ENOENT || err == ENOTDIR || has_nul(full, full_n)) file_error(vm, missing, at, shown, full, full_n, NULL);
    if (err == EACCES || err == EPERM) file_error(vm, "file_no_permission", at, shown, full, full_n, NULL);
    file_error(vm, "file_failed", at, shown, full, full_n, strerror(err));
}

/* the first argument: a path given as text */
static Text *path_arg(VM *vm, Value *a, const Node *at, const char *fn)
{
    if (!is_text(a[0])) {
        rt_begin(vm, "bad_arg", at);
        rt_param_cstr(vm, "fn", fn);
        rt_param_long(vm, "n", 1);
        rt_param_cstr(vm, "want", catalog_get("type", "text", g_lang));
        rt_param_cstr(vm, "got", type_name(a[0]));
        rt_param_val(vm, "val", a[0], true);
        rt_throw(vm);
    }
    return AS_TEXT(a[0]);
}

/* open(path, mode, encoding="utf-8") with the reference's checks; mode "rb", "wb" or "ab" */
static FILE *open_file(VM *vm, Text *shown, const char *full, size_t full_n, const char *mode, const Node *at)
{
    if (is_folder(full, full_n)) file_error(vm, "file_is_folder", at, shown, full, full_n, NULL);
    const char *missing = mode[0] == 'r' ? "file_not_found" : "folder_not_found";
    if (has_nul(full, full_n)) os_error(vm, ENOENT, missing, at, shown, full, full_n);
    FILE *f = fopen(full, mode);
    if (!f) os_error(vm, errno, missing, at, shown, full, full_n);
    return f;
}

/* the whole file as text: strict UTF-8, universal newlines. Lands in vm->scratch[3]. */
static StrBuf *read_text(VM *vm, Value *a, const Node *at, const char *fn)
{
    Text *shown = path_arg(vm, a, at, fn);
    size_t full_n;
    const char *full = full_path(vm, shown, &full_n, at);
    FILE *f = open_file(vm, shown, full, full_n, "rb", at);
    StrBuf *buf = &vm->scratch[3];
    buf->len = 0;
    char chunk[65536];
    size_t got;
    bool failed = false;
    while ((got = fread(chunk, 1, sizeof chunk, f)) > 0) sb_append(buf, chunk, got);
    if (ferror(f)) failed = true;
    int err = errno;
    fclose(f);
    if (failed) os_error(vm, err, "file_not_found", at, shown, full, full_n);
    if (!valid_utf8(buf->data, buf->len)) file_error(vm, "file_not_text", at, shown, full, full_n, NULL);
    size_t w = 0;                                       /* "\r\n" and "\r" -> "\n" */
    for (size_t r = 0; r < buf->len; r++) {
        char c = buf->data[r];
        if (c == '\r') {
            if (r + 1 < buf->len && buf->data[r + 1] == '\n') r++;
            c = '\n';
        }
        buf->data[w++] = c;
    }
    buf->len = w;
    sb_cstr(buf);
    return buf;
}

/* ====================================================================== read / lines / write / append / exists / delete */

Value f_read(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    StrBuf *t = read_text(vm, a, at, fn);
    return text_new(vm, t->data ? t->data : "", t->len);
}

/* the line ends of str.splitlines() (after universal newlines there is no "\r" left) */
static size_t line_end(const char *s, size_t n, size_t i)
{
    unsigned char c = (unsigned char)s[i];
    if (c == '\n' || c == '\v' || c == '\f' || c == 0x1c || c == 0x1d || c == 0x1e) return 1;
    if (c == 0xC2 && i + 1 < n && (unsigned char)s[i + 1] == 0x85) return 2;
    if (c == 0xE2 && i + 2 < n && (unsigned char)s[i + 1] == 0x80
        && ((unsigned char)s[i + 2] == 0xA8 || (unsigned char)s[i + 2] == 0xA9)) return 3;
    return 0;
}

Value f_lines(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    StrBuf *t = read_text(vm, a, at, fn);
    Value r = list_new(vm, 0);
    size_t start = 0, i = 0;
    while (i < t->len) {
        size_t k = line_end(t->data, t->len, i);
        if (k) {
            list_push(vm, AS_LIST(r), text_new(vm, t->data + start, i - start));
            i += k;
            start = i;
        } else i++;
    }
    if (start < t->len) list_push(vm, AS_LIST(r), text_new(vm, t->data + start, t->len - start));
    return r;
}

static Value write_text(VM *vm, Value *a, const Node *at, const char *fn, const char *mode)
{
    Text *shown = path_arg(vm, a, at, fn);
    size_t full_n;
    const char *full = full_path(vm, shown, &full_n, at);
    if (!is_text(a[1])) {
        rt_begin(vm, "write_needs_text", at);
        rt_param_cstr(vm, "fn", fn);
        rt_param_cstr(vm, "type", type_name(a[1]));
        rt_param_val(vm, "val", a[1], true);
        rt_throw(vm);
    }
    FILE *f = open_file(vm, shown, full, full_n, mode, at);
    Text *t = AS_TEXT(a[1]);
    bool ok = fwrite(t->s, 1, t->len, f) == t->len;
    int err = errno;
    ok = (fclose(f) == 0) && ok;
    if (!ok) os_error(vm, err ? err : EIO, "folder_not_found", at, shown, full, full_n);
    return v_nothing();
}

Value f_write(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    return write_text(vm, a, at, fn, "wb");
}

Value f_append(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    return write_text(vm, a, at, fn, "ab");
}

Value f_exists(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    Text *shown = path_arg(vm, a, at, fn);
    size_t full_n;
    const char *full = full_path(vm, shown, &full_n, at);
    return v_bool(path_exists(full, full_n));
}

/* full_path(path): where that path really leads — from the folder of the file the line is in (for a library
 * that comes with QUEEN: the program's folder), made absolute. The file needn't exist. (1.3) */
Value f_full_path(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    Text *shown = path_arg(vm, a, at, fn);
    size_t full_n;
    const char *full = full_path(vm, shown, &full_n, at);
    StrBuf b;
    sb_init(&b);
    if (full_n && full[0] != '/') {
        char cwd[4096];
        if (getcwd(cwd, sizeof cwd)) { sb_append_cstr(&b, cwd); sb_append_char(&b, '/'); }
    }
    size_t i = 0;
    while (i + 1 < full_n && full[i] == '.' && full[i + 1] == '/') i += 2;     /* no "./" in the middle */
    sb_append(&b, full + i, full_n - i);
    Value r = text_new(vm, b.data ? b.data : "", b.len);
    sb_free(&b);
    return r;
}

Value f_delete(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    Text *shown = path_arg(vm, a, at, fn);
    size_t full_n;
    const char *full = full_path(vm, shown, &full_n, at);
    if (is_folder(full, full_n)) file_error(vm, "file_is_folder", at, shown, full, full_n, NULL);
    if (has_nul(full, full_n) || unlink(full) != 0) os_error(vm, errno, "file_not_found", at, shown, full, full_n);
    return v_nothing();
}

/* ====================================================================== save: json.dumps(indent=2, ensure_ascii=False) */

typedef struct Inside { Obj *o; const struct Inside *up; } Inside;

static void json_text(StrBuf *out, const char *s, size_t n)
{
    sb_append_cstr(out, "\"");
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
        case '"': sb_append_cstr(out, "\\\""); break;
        case '\\': sb_append_cstr(out, "\\\\"); break;
        case '\n': sb_append_cstr(out, "\\n"); break;
        case '\r': sb_append_cstr(out, "\\r"); break;
        case '\t': sb_append_cstr(out, "\\t"); break;
        case '\b': sb_append_cstr(out, "\\b"); break;
        case '\f': sb_append_cstr(out, "\\f"); break;
        default:
            if (c < 0x20) {
                char e[8];
                snprintf(e, sizeof e, "\\u%04x", c);
                sb_append_cstr(out, e);
            } else sb_append(out, (const char *)&c, 1);
        }
    }
    sb_append_cstr(out, "\"");
}

static void indent(StrBuf *out, int level)
{
    sb_append_cstr(out, "\n");
    for (int i = 0; i < level; i++) sb_append_cstr(out, "  ");
}

/* `where` is built as we go down (bag["hero"][0]); where the first list or dictionary sits is the
 * start of it, `root_n` bytes long (NO_ROOT: not inside one yet) */
#define NO_ROOT ((size_t)-1)
static void to_json(VM *vm, StrBuf *out, Value v, StrBuf *where, size_t root_n,
                    const Inside *inside, int depth, const Node *at)
{
    if (v.tag == V_NOTHING) { sb_append_cstr(out, "null"); return; }
    if (v.tag == V_BOOL) { sb_append_cstr(out, v.as.b ? "true" : "false"); return; }
    if (is_text(v)) { json_text(out, AS_TEXT(v)->s, AS_TEXT(v)->len); return; }
    if (v.tag == V_FLOAT) {
        if (isnan(v.as.f) || isinf(v.as.f)) {
            rt_begin(vm, "save_bad", at);
            rt_param(vm, "where", where->data, where->len);
            rt_param_val(vm, "type", v, false);
            rt_hints(vm);
            rt_throw(vm);
        }
        fmt_double_repr(v.as.f, out);
        return;
    }
    if (is_int(v)) { int_to_dec(vm, v, out); return; }
    if (is_list(v) || is_dict(v)) {
        for (const Inside *p = inside; p; p = p->up)
            if (p->o == v.as.o) {
                rt_begin(vm, "save_cycle", at);
                rt_param(vm, "where", where->data, where->len);
                rt_throw(vm);
            }
        if (root_n == NO_ROOT) root_n = where->len;
        if (depth >= SAVE_DEPTH) {
            rt_begin(vm, "save_too_deep", at);
            rt_param(vm, "where", where->data, root_n);
            rt_param_long(vm, "max", SAVE_DEPTH);
            rt_throw(vm);
        }
        Inside here = {v.as.o, inside};
        size_t mark = where->len;
        if (is_list(v)) {
            List *l = AS_LIST(v);
            if (!l->len) { sb_append_cstr(out, "[]"); return; }
            sb_append_cstr(out, "[");
            for (size_t i = 0; i < l->len; i++) {
                if (i) sb_append_cstr(out, ",");
                indent(out, depth + 1);
                char ix[32];
                snprintf(ix, sizeof ix, "[%zu]", i);
                where->len = mark;
                sb_append_cstr(where, ix);
                to_json(vm, out, l->items[i], where, root_n, &here, depth + 1, at);
            }
            indent(out, depth);
            sb_append_cstr(out, "]");
        } else {
            Dict *d = AS_DICT(v);
            if (!d->live) { sb_append_cstr(out, "{}"); return; }
            sb_append_cstr(out, "{");
            bool first = true;
            for (size_t i = 0; i < d->n; i++) {
                if (!d->e[i].live) continue;
                Value k = d->e[i].key;
                where->len = mark;
                if (!is_text(k)) {
                    rt_begin(vm, "save_number_key", at);
                    rt_param(vm, "where", where->data, where->len);
                    rt_param_val(vm, "key", k, false);
                    rt_throw(vm);
                }
                if (!first) sb_append_cstr(out, ",");
                first = false;
                indent(out, depth + 1);
                json_text(out, AS_TEXT(k)->s, AS_TEXT(k)->len);
                sb_append_cstr(out, ": ");
                sb_append_cstr(where, "[\"");
                sb_append(where, AS_TEXT(k)->s, AS_TEXT(k)->len);
                sb_append_cstr(where, "\"]");
                to_json(vm, out, d->e[i].val, where, root_n, &here, depth + 1, at);
            }
            indent(out, depth);
            sb_append_cstr(out, "}");
        }
        where->len = mark;
        return;
    }
    rt_begin(vm, "save_bad", at);
    rt_param(vm, "where", where->data, where->len);
    rt_param_cstr(vm, "type", type_name(v));
    rt_hints(vm);
    if (is_obj(v, O_INSTANCE)) rt_hint(vm, "save_bad");
    rt_throw(vm);
}

Value f_save(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    (void)argc;
    Text *shown = path_arg(vm, a, at, fn);
    StrBuf *where = &vm->scratch[0], *out = &vm->scratch[1];
    where->len = 0;
    out->len = 0;
    const Node *arg = at && at->l1.len > 1 ? at->l1.data[1] : NULL;
    if (arg && arg->kind == N_NAME) sb_append(where, arg->s1.s, arg->s1.n);
    else sb_append_cstr(where, catalog_get("ui", "value_root", g_lang));
    to_json(vm, out, a[1], where, NO_ROOT, NULL, 0, at);
    sb_append_cstr(out, "\n");
    size_t full_n;
    const char *full = full_path(vm, shown, &full_n, at);
    FILE *f = open_file(vm, shown, full, full_n, "wb", at);
    bool ok = fwrite(out->data, 1, out->len, f) == out->len;
    int err = errno;
    ok = (fclose(f) == 0) && ok;
    if (!ok) os_error(vm, err ? err : EIO, "folder_not_found", at, shown, full, full_n);
    return v_nothing();
}

/* ====================================================================== load: json.loads, CPython's _json.c scanner */

typedef struct {
    VM *vm;
    const char *s;
    size_t n;
    size_t err;          /* where it broke (index into s) */
    int depth;
    StrBuf tmp;
} Json;

#define JSON_FAIL ((size_t)-1)

static bool ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
static size_t skip_ws(Json *j, size_t i) { while (i < j->n && ws(j->s[i])) i++; return i; }
static bool dig(char c) { return c >= '0' && c <= '9'; }

static int hexv(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool fail_at(Json *j, size_t pos) { j->err = pos; return false; }

static void put_cp(StrBuf *b, uint32_t cp)
{
    char e[4];
    if (cp >= 0xD800 && cp <= 0xDFFF) cp = 0xFFFD;     /* half a character can't be QUEEN text */
    sb_append(b, e, (size_t)utf8_encode(cp, e));
}

/* scanstring_unicode: `end` is just after the opening quote */
static bool scan_string(Json *j, size_t end, Value *out, size_t *next_end)
{
    size_t begin = end - 1;
    StrBuf *b = &j->tmp;
    b->len = 0;
    for (;;) {
        size_t next = end;
        char c = 0;
        for (; next < j->n; next++) {
            c = j->s[next];
            if (c == '"' || c == '\\') break;
            if ((unsigned char)c <= 0x1f) return fail_at(j, next);
        }
        if (next >= j->n) return fail_at(j, begin);
        sb_append(b, j->s + end, next - end);
        next++;
        if (c == '"') { end = next; break; }
        if (next == j->n) return fail_at(j, begin);
        c = j->s[next];
        if (c != 'u') {
            end = next + 1;
            char r;
            switch (c) {
            case '"': r = '"'; break;
            case '\\': r = '\\'; break;
            case '/': r = '/'; break;
            case 'b': r = '\b'; break;
            case 'f': r = '\f'; break;
            case 'n': r = '\n'; break;
            case 'r': r = '\r'; break;
            case 't': r = '\t'; break;
            default: return fail_at(j, end - 2);
            }
            sb_append(b, &r, 1);
        } else {
            uint32_t cp = 0;
            next++;
            end = next + 4;
            if (end >= j->n) return fail_at(j, next - 1);
            for (; next < end; next++) {
                int h = hexv(j->s[next]);
                if (h < 0) return fail_at(j, end - 5);
                cp = (cp << 4) | (uint32_t)h;
            }
            if (cp >= 0xD800 && cp <= 0xDBFF && end + 6 < j->n && j->s[next] == '\\' && j->s[next + 1] == 'u') {
                next += 2;
                uint32_t c2 = 0;
                end += 6;
                for (; next < end; next++) {
                    int h = hexv(j->s[next]);
                    if (h < 0) return fail_at(j, end - 5);
                    c2 = (c2 << 4) | (uint32_t)h;
                }
                if (c2 >= 0xDC00 && c2 <= 0xDFFF) cp = 0x10000 + (((cp - 0xD800) << 10) | (c2 - 0xDC00));
                else end -= 6;
            }
            put_cp(b, cp);
        }
    }
    *out = text_new(j->vm, b->data ? b->data : "", b->len);
    *next_end = end;
    return true;
}

static bool scan_once(Json *j, size_t idx, Value *out, size_t *next);

static bool deeper(Json *j, size_t at)
{
    if (++j->depth > SAVE_DEPTH) return fail_at(j, at);
    return true;
}

static bool parse_object(Json *j, size_t idx, Value *out, size_t *next_idx)
{
    Value d = dict_new(j->vm);
    idx = skip_ws(j, idx);
    if (idx >= j->n || j->s[idx] != '}') {
        for (;;) {
            if (idx >= j->n || j->s[idx] != '"') return fail_at(j, idx);
            Value key, val;
            size_t nx;
            if (!scan_string(j, idx + 1, &key, &nx)) return false;
            idx = skip_ws(j, nx);
            if (idx >= j->n || j->s[idx] != ':') return fail_at(j, idx);
            idx = skip_ws(j, idx + 1);
            if (!scan_once(j, idx, &val, &nx)) return false;
            dict_set(j->vm, AS_DICT(d), key, val);
            idx = skip_ws(j, nx);
            if (idx < j->n && j->s[idx] == '}') break;
            if (idx >= j->n || j->s[idx] != ',') return fail_at(j, idx);
            size_t comma = idx;
            idx = skip_ws(j, idx + 1);
            if (idx < j->n && j->s[idx] == '}') return fail_at(j, comma);
        }
    }
    *out = d;
    *next_idx = idx + 1;
    return true;
}

static bool parse_array(Json *j, size_t idx, Value *out, size_t *next_idx)
{
    Value l = list_new(j->vm, 0);
    idx = skip_ws(j, idx);
    if (idx >= j->n || j->s[idx] != ']') {
        for (;;) {
            Value val;
            size_t nx;
            if (!scan_once(j, idx, &val, &nx)) return false;
            list_push(j->vm, AS_LIST(l), val);
            idx = skip_ws(j, nx);
            if (idx < j->n && j->s[idx] == ']') break;
            if (idx >= j->n || j->s[idx] != ',') return fail_at(j, idx);
            size_t comma = idx;
            idx = skip_ws(j, idx + 1);
            if (idx < j->n && j->s[idx] == ']') return fail_at(j, comma);
        }
    }
    *out = l;
    *next_idx = idx + 1;
    return true;
}

static bool word_at(Json *j, size_t idx, const char *w)
{
    size_t n = strlen(w);
    return idx + n - 1 < j->n && memcmp(j->s + idx, w, n) == 0;
}

/* _match_number_unicode */
static bool match_number(Json *j, size_t start, Value *out, size_t *next)
{
    size_t idx = start, end_idx = j->n - 1;
    if (j->s[idx] == '-') {
        idx++;
        if (idx > end_idx) return fail_at(j, start);
    }
    if (j->s[idx] >= '1' && j->s[idx] <= '9') {
        idx++;
        while (idx <= end_idx && dig(j->s[idx])) idx++;
    } else if (j->s[idx] == '0') idx++;
    else return fail_at(j, start);
    bool is_float = false;
    if (idx < end_idx && j->s[idx] == '.' && dig(j->s[idx + 1])) {
        is_float = true;
        idx += 2;
        while (idx <= end_idx && dig(j->s[idx])) idx++;
    }
    if (idx < end_idx && (j->s[idx] == 'e' || j->s[idx] == 'E')) {
        size_t e_start = idx;
        idx++;
        if (idx < end_idx && (j->s[idx] == '-' || j->s[idx] == '+')) idx++;
        while (idx <= end_idx && dig(j->s[idx])) idx++;
        if (dig(j->s[idx - 1])) is_float = true;
        else idx = e_start;
    }
    size_t len = idx - start;
    char *num = malloc(len + 1);
    memcpy(num, j->s + start, len);
    num[len] = '\0';
    if (is_float) *out = v_float(strtod(num, NULL));
    else {
        BigInt b;
        bi_init(&b);
        bool bad = false;
        if (!bi_from_dec(&b, num, len, &bad)) { free(num); rt_begin(j->vm, "out_of_memory", NULL); rt_throw(j->vm); }
        *out = big_value(j->vm, &b);
    }
    free(num);
    *next = idx;
    return true;
}

static bool scan_once(Json *j, size_t idx, Value *out, size_t *next)
{
    if (idx >= j->n) return fail_at(j, idx);
    switch (j->s[idx]) {
    case '"': return scan_string(j, idx + 1, out, next);
    case '{': {
        if (!deeper(j, idx)) return false;
        bool ok = parse_object(j, idx + 1, out, next);
        j->depth--;
        return ok;
    }
    case '[': {
        if (!deeper(j, idx)) return false;
        bool ok = parse_array(j, idx + 1, out, next);
        j->depth--;
        return ok;
    }
    case 'n': if (word_at(j, idx, "null")) { *out = v_nothing(); *next = idx + 4; return true; } break;
    case 't': if (word_at(j, idx, "true")) { *out = v_bool(true); *next = idx + 4; return true; } break;
    case 'f': if (word_at(j, idx, "false")) { *out = v_bool(false); *next = idx + 5; return true; } break;
    case 'N': if (word_at(j, idx, "NaN")) { *out = v_float(NAN); *next = idx + 3; return true; } break;
    case 'I': if (word_at(j, idx, "Infinity")) { *out = v_float(INFINITY); *next = idx + 8; return true; } break;
    case '-': if (word_at(j, idx, "-Infinity")) { *out = v_float(-INFINITY); *next = idx + 9; return true; } break;
    }
    return match_number(j, idx, out, next);
}

Value f_load(VM *vm, Value *a, int argc, const Node *at, const char *fn)
{
    if (argc == 2) {
        Text *shown = path_arg(vm, a, at, fn);
        size_t full_n;
        const char *full = full_path(vm, shown, &full_n, at);
        if (!path_exists(full, full_n)) return a[1];
    }
    StrBuf *t = read_text(vm, a, at, fn);
    Json j = {vm, t->data ? t->data : "", t->len, 0, 0, {0}};
    sb_init(&j.tmp);
    Value v = v_nothing();
    bool ok;
    if (j.n >= 3 && memcmp(j.s, "\xEF\xBB\xBF", 3) == 0) ok = fail_at(&j, 0);   /* "Unexpected UTF-8 BOM" */
    else {
        size_t end;
        ok = scan_once(&j, skip_ws(&j, 0), &v, &end);
        if (ok) {
            end = skip_ws(&j, end);
            if (end != j.n) ok = fail_at(&j, end);                       /* "Extra data" */
        }
    }
    sb_free(&j.tmp);
    if (!ok) {
        long line = 1;
        for (size_t i = 0; i < j.err && i < j.n; i++) line += j.s[i] == '\n';
        rt_begin(vm, "load_bad", at);
        rt_param(vm, "path", AS_TEXT(a[0])->s, AS_TEXT(a[0])->len);
        rt_param_long(vm, "at", line);
        rt_throw(vm);
    }
    return v;
}
