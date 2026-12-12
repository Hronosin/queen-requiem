/* `queen test` — golden-file tests (the prototype's tester.py, in C).
 *
 * Every `name.qn` under the folder is run as a separate process (exactly like a user would run it), and
 * everything it prints (output and errors, in order) plus its exit code is compared with `name.out`.
 * Optional companions:
 *     name.in     fed to the program as keyboard input (for `ask`)
 *     name.args   command-line arguments instead of the default `{file}` (e.g. `show {file} --to en`);
 *                 `{abspath}` gives the full path and runs the test from ANOTHER folder
 * The environment is pinned so results never depend on the machine: no colours, `C` locale, no QUEEN_*
 * variables, a fixed random seed. Each test runs in a fresh temporary copy of its folder.
 *
 *     queen test [folder|file] [--update] [--engine PATH]
 * --update rewrites the .out files from the current behaviour (read the diff first!);
 * --engine runs the tests with another engine (e.g. prototype/queen) instead of this binary. */
#define _XOPEN_SOURCE 700
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "base.h"

extern char **environ;

#define TEST_TIMEOUT 60

typedef struct { char **data; size_t len, cap; } Paths;

static void paths_push(Paths *p, const char *s)
{
    if (p->len == p->cap) {
        p->cap = p->cap ? p->cap * 2 : 64;
        p->data = realloc(p->data, p->cap * sizeof *p->data);
    }
    p->data[p->len++] = strdup(s);
}

static int cmp_path(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

static bool ends_with(const char *s, const char *suffix)
{
    size_t n = strlen(s), k = strlen(suffix);
    return n >= k && !strcmp(s + n - k, suffix);
}

#define PARTS "parts"     /* a test's helper files (brought in with `as file use`): copied with it, not run */

static void find_tests(const char *dir, Paths *out)
{
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char path[4096];
        snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        struct stat st;
        if (stat(path, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) { if (strcmp(e->d_name, PARTS)) find_tests(path, out); }   /* parts aren't tests */
        else if (ends_with(e->d_name, ".qn")) paths_push(out, path);
    }
    closedir(d);
}

static bool copy_file(const char *from, const char *to);

/* the files of a folder into another one; its parts/ folder too (with everything inside), never other folders */
static void copy_folder(const char *from_dir, const char *to_dir, bool all)
{
    DIR *d = opendir(from_dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char from[8400], to[8400];
        snprintf(from, sizeof from, "%s/%s", from_dir, e->d_name);
        snprintf(to, sizeof to, "%s/%s", to_dir, e->d_name);
        struct stat st;
        if (stat(from, &st) != 0) continue;
        if (S_ISREG(st.st_mode)) copy_file(from, to);
        else if (S_ISDIR(st.st_mode) && (all || !strcmp(e->d_name, PARTS)) && mkdir(to, 0700) == 0)
            copy_folder(from, to, true);
    }
    closedir(d);
}

static bool slurp(const char *path, StrBuf *out)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char buf[8192];
    size_t k;
    while ((k = fread(buf, 1, sizeof buf, f)) > 0) sb_append(out, buf, k);
    fclose(f);
    return true;
}

static bool copy_file(const char *from, const char *to)
{
    StrBuf b;
    sb_init(&b);
    bool ok = slurp(from, &b);
    FILE *f = ok ? fopen(to, "wb") : NULL;
    if (f) {
        ok = fwrite(b.data ? b.data : "", 1, b.len, f) == b.len;
        ok = fclose(f) == 0 && ok;
    } else ok = false;
    sb_free(&b);
    return ok;
}

static int remove_entry(const char *path, const struct stat *st, int flag, struct FTW *ftw)
{
    (void)st; (void)flag; (void)ftw;
    remove(path);
    return 0;
}

/* the environment of a test: no colours, C locale, no QUEEN_*, a fixed seed — and the language level its
 * NAME.level file asks for ("1.0": a test of 1.0 behaviour that a later version changed, D-064) */
static char **test_env(const char *level)
{
    size_t n = 0;
    while (environ[n]) n++;
    const char *pinned[] = {"LANG=C", "LC_ALL=C", "NO_COLOR=1", "QUEEN_SEED=42", "TZ=UTC", "PYTHONIOENCODING=utf-8",
                            "PYTHONDONTWRITEBYTECODE=1"};
    size_t npin = sizeof pinned / sizeof *pinned;
    char **env = calloc(n + npin + 2, sizeof *env);   /* + the level + NULL */
    size_t k = 0;
    for (size_t i = 0; i < n; i++) {
        const char *v = environ[i];
        if (!strncmp(v, "LC_", 3) || !strncmp(v, "QUEEN_", 6) || !strncmp(v, "LANG=", 5)
            || !strncmp(v, "NO_COLOR=", 9) || !strncmp(v, "PYTHONIOENCODING=", 17) || !strncmp(v, "TZ=", 3)
            || !strncmp(v, "PYTHONDONTWRITEBYTECODE=", 24)) continue;
        env[k++] = (char *)v;
    }
    for (size_t i = 0; i < npin; i++) env[k++] = (char *)pinned[i];
    if (level) env[k++] = (char *)level;
    env[k] = NULL;
    return env;
}

/* runs one test; what it printed followed by "[exit N]" lands in `out` */
static void run_one(const char *engine, const char *qn, StrBuf *out)
{
    char base[4096], folder[4096], name[1024];
    snprintf(base, sizeof base, "%.*s", (int)(strlen(qn) - 3), qn);
    const char *slash = strrchr(qn, '/');
    snprintf(folder, sizeof folder, "%.*s", slash ? (int)(slash - qn) : 1, slash ? qn : ".");
    snprintf(name, sizeof name, "%s", slash ? slash + 1 : qn);

    /* arguments */
    char *argv[64];
    int argc = 0;
    argv[argc++] = (char *)engine;
    StrBuf args;
    sb_init(&args);
    char path[4200];
    snprintf(path, sizeof path, "%s.args", base);
    bool has_args = slurp(path, &args);
    char sandbox[] = "/tmp/queen-test-XXXXXX";
    if (!mkdtemp(sandbox)) { sb_append_cstr(out, "can't make a temporary folder\n[exit -1]\n"); return; }
    char abspath[4200];
    snprintf(abspath, sizeof abspath, "%s/%s", sandbox, name);
    bool elsewhere = false;
    if (has_args) {
        char *s = (char *)sb_cstr(&args), *save = NULL;
        for (char *w = strtok_r(s, " \t\r\n\v\f", &save); w && argc < 62; w = strtok_r(NULL, " \t\r\n\v\f", &save)) {
            if (!strcmp(w, "{file}")) argv[argc++] = name;
            else if (!strcmp(w, "{abspath}")) { argv[argc++] = abspath; elsewhere = true; }
            else argv[argc++] = w;
        }
    } else argv[argc++] = name;
    argv[argc] = NULL;

    /* the fixtures live next to the test (and the files it brings in, in its parts/ folder) */
    copy_folder(folder, sandbox, false);
    snprintf(path, sizeof path, "%s.in", base);
    char cwd[4200];
    snprintf(cwd, sizeof cwd, "%s", sandbox);
    if (elsewhere) snprintf(cwd, sizeof cwd, "/tmp");           /* launched from elsewhere on purpose */

    int pipefd[2];
    if (pipe(pipefd) != 0) { sb_append_cstr(out, "can't make a pipe\n[exit -1]\n"); return; }
    StrBuf lv;
    sb_init(&lv);
    char level[64] = "";
    snprintf(path, sizeof path, "%s.level", base);
    if (slurp(path, &lv)) {
        const char *t = sb_cstr(&lv);
        size_t n = strcspn(t, " \t\r\n");
        snprintf(level, sizeof level, "QUEEN_LEVEL=%.*s", (int)n, t);
    }
    sb_free(&lv);
    snprintf(path, sizeof path, "%s.in", base);
    char **env = test_env(level[0] ? level : NULL);
    pid_t pid = fork();
    if (pid == 0) {
        int in = open(path, O_RDONLY);
        if (in < 0) in = open("/dev/null", O_RDONLY);
        dup2(in, 0);
        dup2(pipefd[1], 1);
        dup2(pipefd[1], 2);
        close(pipefd[0]);
        close(pipefd[1]);
        if (chdir(cwd) != 0) _exit(126);
        execve(engine, argv, env);
        fprintf(stderr, "can't start %s: %s\n", engine, strerror(errno));
        _exit(127);
    }
    close(pipefd[1]);
    free(env);
    StrBuf got;
    sb_init(&got);
    time_t deadline = time(NULL) + TEST_TIMEOUT;
    bool timed_out = false;
    for (;;) {
        struct pollfd p = {pipefd[0], POLLIN, 0};
        int left = (int)(deadline - time(NULL));
        if (left <= 0) { timed_out = true; kill(pid, SIGKILL); break; }
        int r = poll(&p, 1, left * 1000);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) continue;
        char buf[8192];
        ssize_t k = read(pipefd[0], buf, sizeof buf);
        if (k <= 0) break;
        sb_append(&got, buf, (size_t)k);
    }
    close(pipefd[0]);
    int status = 0;
    waitpid(pid, &status, 0);
    nftw(sandbox, remove_entry, 16, FTW_DEPTH | FTW_PHYS);
    sb_free(&args);

    sb_append(out, got.data ? got.data : "", got.len);
    if (got.len && got.data[got.len - 1] != '\n') sb_append_char(out, '\n');
    if (timed_out) sb_append_cstr(out, "[timed out]\n");
    char tail[64];
    int code = WIFEXITED(status) ? WEXITSTATUS(status) : WIFSIGNALED(status) ? -WTERMSIG(status) : -1;
    snprintf(tail, sizeof tail, "[exit %d]\n", code);
    sb_append_cstr(out, tail);
    sb_free(&got);
}

/* ---------------------------------------------------------------- a small unified diff */

typedef struct { const char *s; size_t n; } Ln;

static size_t split_lines(const char *s, size_t n, Ln **out)
{
    size_t cap = 16, k = 0;
    Ln *v = malloc(cap * sizeof *v);
    size_t start = 0;
    for (size_t i = 0; i <= n; i++) {
        if (i == n || s[i] == '\n') {
            if (i == n && start == n) break;
            if (k == cap) { cap *= 2; v = realloc(v, cap * sizeof *v); }
            v[k++] = (Ln){s + start, i - start};
            start = i + 1;
        }
    }
    *out = v;
    return k;
}

static bool ln_eq(Ln a, Ln b) { return a.n == b.n && !memcmp(a.s, b.s, a.n); }

/* longest common subsequence, then the lines around each change */
static void print_diff(const char *exp, size_t en, const char *act, size_t an)
{
    Ln *a, *b;
    size_t na = split_lines(exp, en, &a), nb = split_lines(act, an, &b);
    printf("      --- expected\n      +++ actual\n");
    if ((double)na * (double)nb > 4e6) {                 /* too big to align: show both */
        for (size_t i = 0; i < na; i++) printf("      -%.*s\n", (int)a[i].n, a[i].s);
        for (size_t i = 0; i < nb; i++) printf("      +%.*s\n", (int)b[i].n, b[i].s);
        free(a); free(b);
        return;
    }
    unsigned *L = calloc((na + 1) * (nb + 1), sizeof *L);
#define AT(i, j) L[(i) * (nb + 1) + (j)]
    for (size_t i = na; i-- > 0;)
        for (size_t j = nb; j-- > 0;)
            AT(i, j) = ln_eq(a[i], b[j]) ? AT(i + 1, j + 1) + 1 : (AT(i + 1, j) > AT(i, j + 1) ? AT(i + 1, j) : AT(i, j + 1));
    /* the edit script: ' ', '-', '+' per line */
    size_t cap = na + nb + 1, k = 0;
    char *op = malloc(cap);
    Ln *line = malloc(cap * sizeof *line);
    size_t i = 0, j = 0;
    while (i < na || j < nb) {
        if (i < na && j < nb && ln_eq(a[i], b[j])) { op[k] = ' '; line[k++] = a[i]; i++; j++; }
        else if (j < nb && (i == na || AT(i, j + 1) >= AT(i + 1, j))) { op[k] = '+'; line[k++] = b[j++]; }
        else { op[k] = '-'; line[k++] = a[i++]; }
    }
#undef AT
    size_t last_shown = 0;
    bool any = false;
    for (size_t x = 0; x < k; x++) {
        if (op[x] == ' ') continue;
        size_t from = x >= 3 ? x - 3 : 0;
        if (any && from < last_shown) from = last_shown;
        if (any && from > last_shown) printf("      …\n");
        size_t to = x;
        while (to < k && (op[to] != ' ' || (to + 1 < k && op[to + 1] != ' ') || (to + 2 < k && op[to + 2] != ' ')
                          || (to + 3 < k && op[to + 3] != ' ')))
            to++;
        to = to + 3 < k ? to + 3 : k;
        for (size_t y = from; y < to; y++) printf("      %c%.*s\n", op[y], (int)line[y].n, line[y].s);
        last_shown = to;
        any = true;
        x = to - 1;
    }
    free(L); free(op); free(line); free(a); free(b);
}

/* ---------------------------------------------------------------- queen test */

int queen_test(int argc, char **argv, const char *self)
{
    const char *engine = self, *where = NULL;
    bool update = false;
    char engine_abs[4096];
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--engine")) {
            if (i + 1 >= argc) { puts("queen test --engine PATH"); return 2; }
            if (!realpath(argv[++i], engine_abs)) { printf("queen test: no engine at %s\n", argv[i]); return 2; }
            engine = engine_abs;
        } else if (!strcmp(argv[i], "--update")) update = true;
        else if (strncmp(argv[i], "--", 2)) { if (!where) where = argv[i]; }
    }
    if (!where) where = "tests";
    Paths tests = {0};
    if (ends_with(where, ".qn")) paths_push(&tests, where);
    else find_tests(where, &tests);
    if (!tests.len) { printf("No tests found in %s\n", where); return 1; }
    qsort(tests.data, tests.len, sizeof *tests.data, cmp_path);

    size_t passed = 0, failed = 0, written = 0;
    for (size_t t = 0; t < tests.len; t++) {
        const char *qn = tests.data[t];
        char golden[4200];
        snprintf(golden, sizeof golden, "%.*s.out", (int)(strlen(qn) - 3), qn);
        StrBuf actual, expected;
        sb_init(&actual);
        sb_init(&expected);
        run_one(engine, qn, &actual);
        bool exists = slurp(golden, &expected);
        bool same = exists && expected.len == actual.len && !memcmp(expected.data, actual.data, actual.len);
        if (!exists || update) {
            if (!same) {
                FILE *f = fopen(golden, "wb");
                if (f) { fwrite(actual.data, 1, actual.len, f); fclose(f); }
                written++;
                printf("  ✎ %s  (%s)\n", qn, exists ? "updated" : "new");
            } else passed++;
        } else if (same) passed++;
        else {
            failed++;
            printf("  ✗ %s\n", qn);
            print_diff(expected.data ? expected.data : "", expected.len, actual.data, actual.len);
        }
        fflush(stdout);
        sb_free(&actual);
        sb_free(&expected);
        free(tests.data[t]);
    }
    printf("\n%zu/%zu passed", passed, tests.len);
    if (failed) printf(", %zu failed", failed);
    if (written) printf(", %zu written", written);
    printf("\n");
    free(tests.data);
    return failed ? 1 : 0;
}
