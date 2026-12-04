/* qrtest — a tiny C library for the Redo tests (tests/redo): one function per way C passes things.
 * `make` builds it into parts/libqrtest.so; parts/qrtest.redo describes it to QUEEN. */
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct { float x, y; } Vec2;                   /* x86-64: one SSE eightbyte · AArch64: HFA of 2 */
typedef struct { float x, y, z; } Vec3;                /* SSE, SSE · HFA of 3 */
typedef struct { unsigned char r, g, b, a; } Color;    /* INTEGER · x0 */
typedef struct { float x, y, w, h; } Rect;             /* SSE, SSE · HFA of 4 */
typedef struct { double a, b; } D2;                    /* SSE, SSE · HFA of 2 doubles */
typedef struct { int id; float weight; } Mixed;        /* INTEGER (an int shares the eightbyte) · x0 */
typedef struct { long n; double d; } ID;               /* INTEGER, SSE · x0, x1 */
typedef struct { double d; long n; } DI;               /* SSE, INTEGER · x0, x1 */
typedef struct { Vec2 offset, target; float rotation, zoom; } Cam2D;   /* 24 bytes: memory · a copy */
typedef struct { unsigned int id; int width, height, mipmaps, format; } Texture;   /* 20 bytes: memory */
typedef struct { const char *name; int level; } Named; /* a text inside: INTEGER, INTEGER */

float vec2_len2(Vec2 v) { return v.x * v.x + v.y * v.y; }
Vec2 vec2_add(Vec2 a, Vec2 b) { Vec2 r = {a.x + b.x, a.y + b.y}; return r; }
Vec2 vec2_scale(Vec2 v, float k) { Vec2 r = {v.x * k, v.y * k}; return r; }
Vec3 vec3_cross(Vec3 a, Vec3 b)
{
    Vec3 r = {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    return r;
}
Color color_mix(Color a, Color b)
{
    Color r = {(unsigned char)((a.r + b.r) / 2), (unsigned char)((a.g + b.g) / 2), (unsigned char)((a.b + b.b) / 2),
               (unsigned char)((a.a + b.a) / 2)};
    return r;
}
Rect rect_grow(Rect r, float by) { Rect o = {r.x - by, r.y - by, r.w + 2 * by, r.h + 2 * by}; return o; }
bool rect_contains(Rect r, Vec2 p) { return p.x >= r.x && p.y >= r.y && p.x < r.x + r.w && p.y < r.y + r.h; }
D2 d2_swap(D2 v) { D2 r = {v.b, v.a}; return r; }
Mixed mixed_heavier(Mixed m, float extra) { Mixed r = {m.id + 1, m.weight + extra}; return r; }
ID id_make(long n, double d) { ID r = {n, d}; return r; }
DI id_flip(ID v) { DI r = {v.d * 2, v.n * 2}; return r; }
Cam2D cam_zoom(Cam2D c, float by) { c.zoom *= by; c.rotation += 90; return c; }
Texture texture_fake(int w, int h) { Texture t = {7, w, h, 1, 4}; return t; }
int texture_area(Texture t) { return t.width * t.height; }
const char *named_name(Named n) { return n.name; }
Named named_up(Named n, int by) { n.level += by; return n; }
void vec2_double(Vec2 *v) { v->x *= 2; v->y *= 2; }
void color_invert(Color *c) { c->r = (unsigned char)(255 - c->r); c->g = (unsigned char)(255 - c->g); c->b = (unsigned char)(255 - c->b); }
long sum10(long a, long b, long c, long d, long e, long f, long g, long h, long i, long j)
{
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h + 9 * i + 10 * j;
}
double dsum10(double a, double b, double c, double d, double e, double f, double g, double h, double i, double j)
{
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h + 9 * i + 10 * j;
}
/* everything at once: registers run out, structs go to memory, the order must survive */
double medley(int a, double b, Color c, Rect r, long d, Texture t, float e, Vec2 v, int f, int g, int h, D2 w)
{
    return a + b * 10 + c.r + r.w * 100 + (double)d * 1000 + t.width * 10000 + e + v.y * 100000 + f + g + h
           + w.a + w.b;
}
bool both(bool a, bool b) { return a && b; }
uint64_t biggest(void) { return UINT64_MAX; }
int poke(int *p) { return *p; }

/* arrays (D-058): a list goes in as a C array; what C writes into a non-const one comes back */
float sum_floats(const float *xs, int n) { float s = 0; for (int i = 0; i < n; i++) s += xs[i]; return s; }
void double_ints(int *xs, int n) { for (int i = 0; i < n; i++) xs[i] *= 2; }
Vec2 centroid(const Vec2 *pts, int n)
{
    Vec2 c = {0, 0};
    for (int i = 0; i < n; i++) { c.x += pts[i].x; c.y += pts[i].y; }
    if (n) { c.x /= (float)n; c.y /= (float)n; }
    return c;
}
void shift_points(Vec2 *pts, int n, Vec2 by) { for (int i = 0; i < n; i++) { pts[i].x += by.x; pts[i].y += by.y; } }
int count_words(const char *const *words) { int n = 0; while (words[n]) n++; return n; }   /* NULL-terminated */
size_t total_length(const char **words, int n) { size_t s = 0; for (int i = 0; i < n; i++) s += strlen(words[i]); return s; }
void fill_squares(double *out, int n) { for (int i = 0; i < n; i++) out[i] = (double)i * i; }
long dot(const long *a, const long *b, int n) { long s = 0; for (int i = 0; i < n; i++) s += a[i] * b[i]; return s; }
