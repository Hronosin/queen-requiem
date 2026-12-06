/* Managed objects and Episode X (stage 1: mark-and-sweep at safe points). See vm.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vm.h"

#define GC_MIN_BYTES ((size_t)8 << 20)

/* ====================================================================== raw memory */

_Noreturn void vm_oom(VM *vm)
{
    if (vm->oom_node) rt_begin(vm, "out_of_memory", vm->oom_node);
    else rt_begin_at(vm, "out_of_memory", 0, 0, 1);
    vm->err_has_scope = vm->oom_node != NULL;
    rt_throw(vm);
}

/* Beyond any real address space: fail right away instead of asking malloc (same answer, no noise). */
#define ALLOC_LIMIT ((size_t)1 << 47)

void *vm_alloc_raw(VM *vm, size_t n)
{
    if (n > ALLOC_LIMIT) vm_oom(vm);
    void *p = malloc(n ? n : 1);
    if (!p) vm_oom(vm);
    vm->bytes += n;
    if (vm->bytes > vm->next_gc) vm->gc_wanted = true;
    return p;
}

void *vm_realloc_raw(VM *vm, void *p, size_t old, size_t n)
{
    if (n > ALLOC_LIMIT) vm_oom(vm);
    void *q = realloc(p, n ? n : 1);
    if (!q) vm_oom(vm);
    vm->bytes = vm->bytes - old + n;
    if (vm->bytes > vm->next_gc) vm->gc_wanted = true;
    return q;
}

void vm_free_raw(VM *vm, void *p, size_t n)
{
    free(p);
    vm->bytes -= n < vm->bytes ? n : vm->bytes;
}

Obj *vm_new_obj(VM *vm, ObjType t, size_t size)
{
    Obj *o = vm_alloc_raw(vm, size);
    memset(o, 0, size);
    o->type = (uint8_t)t;
    o->next = vm->objects;
    vm->objects = o;
    return o;
}

/* ====================================================================== names */

int sym_intern(VM *vm, const char *s, size_t n)
{
    void *found;
    if (strmap_get(&vm->symtab, s, n, &found)) return (int)(intptr_t)found - 1;
    char *copy = malloc(n + 1);
    if (!copy) vm_oom(vm);
    if (n) memcpy(copy, s, n);
    copy[n] = '\0';
    if (!VEC_PUSH(vm->names, copy)) { free(copy); vm_oom(vm); }
    int id = (int)vm->names.len - 1;
    if (!strmap_set(&vm->symtab, s, n, (void *)(intptr_t)(id + 1))) vm_oom(vm);
    return id;
}

const char *sym_name(VM *vm, int sym)
{
    if (sym < 0 || (size_t)sym >= vm->names.len) return "?";
    const char *s = vm->names.data[sym];
    return *s ? s : catalog_get("ui", "unnamed_func", g_display);   /* the name of func(x): ... (1.4) */
}

/* ====================================================================== texts */

Value text_new(VM *vm, const char *s, size_t n)
{
    Text *t = (Text *)vm_new_obj(vm, O_TEXT, sizeof(Text) + n + 1);
    if (n) memcpy(t->s, s, n);
    t->s[n] = '\0';
    t->len = n;
    t->nchars = utf8_length(s, n);
    t->ascii = t->nchars == n;
    return v_obj(t);
}

Value text_cstr(VM *vm, const char *s) { return text_new(vm, s, strlen(s)); }

Value text_char_at(VM *vm, Text *t, size_t index)
{
    size_t off = t->ascii ? index : utf8_offset(t->s, t->len, index);
    uint32_t cp;
    int k = t->ascii ? 1 : utf8_decode(t->s + off, t->len - off, &cp);
    return text_new(vm, t->s + off, (size_t)(k > 0 ? k : 1));
}

/* ====================================================================== lists */

Value list_new(VM *vm, size_t cap)
{
    List *l = (List *)vm_new_obj(vm, O_LIST, sizeof(List));
    if (cap) {
        l->items = vm_alloc_raw(vm, cap * sizeof(Value));
        l->cap = cap;
    }
    return v_obj(l);
}

void list_push(VM *vm, List *l, Value v)
{
    if (l->len == l->cap) {
        size_t nc = l->cap ? l->cap * 2 : 4;
        if (nc > SIZE_MAX / sizeof(Value)) vm_oom(vm);
        l->items = vm_realloc_raw(vm, l->items, l->cap * sizeof(Value), nc * sizeof(Value));
        l->cap = nc;
    }
    l->items[l->len++] = v;
}

void list_remove_at(List *l, size_t i)
{
    memmove(l->items + i, l->items + i + 1, (l->len - i - 1) * sizeof(Value));
    l->len--;
}

/* ====================================================================== keys */

bool is_key(Value v) { return is_text(v) || is_num(v); }

uint32_t key_hash(Value k)
{
    if (is_text(k)) return hash_bytes(AS_TEXT(k)->s, AS_TEXT(k)->len);
    return num_hash(k);
}

bool key_eq(Value a, Value b)
{
    if (is_text(a) || is_text(b)) {
        if (!(is_text(a) && is_text(b))) return false;
        Text *x = AS_TEXT(a), *y = AS_TEXT(b);
        return x->len == y->len && memcmp(x->s, y->s, x->len) == 0;
    }
    return num_eq(a, b);
}

/* ====================================================================== dictionaries */

Value dict_new(VM *vm)
{
    Dict *d = (Dict *)vm_new_obj(vm, O_DICT, sizeof(Dict));
    return v_obj(d);
}

static void dict_reindex(VM *vm, Dict *d, size_t icap)
{
    /* compact the entries (drop holes), then rebuild the index */
    size_t w = 0;
    for (size_t r = 0; r < d->n; r++)
        if (d->e[r].live) d->e[w++] = d->e[r];
    d->n = w;
    if (d->index) vm_free_raw(vm, d->index, d->icap * sizeof(int32_t));
    d->index = vm_alloc_raw(vm, icap * sizeof(int32_t));
    d->icap = icap;
    for (size_t i = 0; i < icap; i++) d->index[i] = -1;
    for (size_t k = 0; k < d->n; k++) {
        size_t i = d->e[k].hash & (icap - 1);
        while (d->index[i] != -1) i = (i + 1) & (icap - 1);
        d->index[i] = (int32_t)k;
    }
}

static size_t dict_slot(Dict *d, Value key, uint32_t h, bool *found)
{
    size_t mask = d->icap - 1, i = h & mask;
    size_t first_free = (size_t)-1;
    for (;;) {
        int32_t s = d->index[i];
        if (s == -1) { *found = false; return first_free != (size_t)-1 ? first_free : i; }
        if (s == -2) { if (first_free == (size_t)-1) first_free = i; }
        else if (d->e[s].hash == h && key_eq(d->e[s].key, key)) { *found = true; return i; }
        i = (i + 1) & mask;
    }
}

DictEntry *dict_find(VM *vm, Dict *d, Value key)
{
    (void)vm;
    if (!d->live) return NULL;
    bool found;
    size_t i = dict_slot(d, key, key_hash(key), &found);
    return found ? &d->e[d->index[i]] : NULL;
}

void dict_set(VM *vm, Dict *d, Value key, Value val)
{
    uint32_t h = key_hash(key);
    if (d->icap) {
        bool found;
        size_t i = dict_slot(d, key, h, &found);
        if (found) { d->e[d->index[i]].val = val; return; }
    }
    if (d->n == d->cap) {
        if (d->live < d->n / 2 && d->n >= 8) {
            dict_reindex(vm, d, d->icap);                 /* many holes: compact instead of growing */
        } else {
            size_t nc = d->cap ? d->cap * 2 : 4;
            d->e = vm_realloc_raw(vm, d->e, d->cap * sizeof(DictEntry), nc * sizeof(DictEntry));
            d->cap = nc;
        }
    }
    if ((d->n + 1) * 3 >= d->icap * 2) {
        size_t ic = d->icap ? d->icap : 8;
        while ((d->n + 1) * 3 >= ic * 2) ic *= 2;
        dict_reindex(vm, d, ic);
    }
    bool found;
    size_t i = dict_slot(d, key, h, &found);
    d->e[d->n] = (DictEntry){key, val, h, true};
    d->index[i] = (int32_t)d->n;
    d->n++;
    d->live++;
}

bool dict_remove(VM *vm, Dict *d, Value key)
{
    (void)vm;
    if (!d->live) return false;
    bool found;
    size_t i = dict_slot(d, key, key_hash(key), &found);
    if (!found) return false;
    d->e[d->index[i]].live = false;
    d->e[d->index[i]].key = v_nothing();
    d->e[d->index[i]].val = v_nothing();
    d->index[i] = -2;
    d->live--;
    return true;
}

/* ====================================================================== numbers, functions, iterators */

Value big_value(VM *vm, BigInt *b)
{
    int64_t small;
    if (bi_fits_i64(b, &small)) { bi_free(b); return v_int(small); }
    BigObj *o = (BigObj *)vm_new_obj(vm, O_BIG, sizeof(BigObj));
    o->b = *b;                       /* ownership moves into the object */
    vm->bytes += b->len * 4;
    bi_init(b);
    return v_obj(o);
}

Value func_new(VM *vm, Proto *p, Scope *closure)
{
    Func *f = (Func *)vm_new_obj(vm, O_FUNC, sizeof(Func));
    f->p = p;
    f->closure = closure;
    return v_obj(f);
}

Value iter_new(VM *vm, Value src, IterMode mode)
{
    Iter *it = (Iter *)vm_new_obj(vm, O_ITER, sizeof(Iter));
    it->src = src;
    it->mode = (uint8_t)mode;
    return v_obj(it);
}

Game *game_new(VM *vm, const Node *plan)
{
    Game *g = (Game *)vm_new_obj(vm, O_GAME, sizeof(Game));
    g->name = plan->s1;
    g->line = plan->line;
    g->nmoves = (int)plan->l1.len;
    g->moves = vm_alloc_raw(vm, (plan->l1.len ? plan->l1.len : 1) * sizeof(MoveRec));
    for (int i = 0; i < g->nmoves; i++)
        g->moves[i] = (MoveRec){i + 1, plan->l1.data[i]->line, MOVE_UNPLAYED, v_nothing()};
    return g;
}

Watcher *watcher_new(VM *vm, const RuleInfo *rule, Scope *scope, Tactic *tactic)
{
    Watcher *w = (Watcher *)vm_new_obj(vm, O_WATCHER, sizeof(Watcher));
    w->rule = rule;
    w->scope = scope;
    w->tactic = tactic;
    return w;
}

Tactic *tactic_new(VM *vm, const Node *node, Scope *scope)
{
    Tactic *t = (Tactic *)vm_new_obj(vm, O_TACTIC, sizeof(Tactic));
    t->name = node->s1;
    t->line = node->line;
    t->scope = scope;
    t->nrules = (int)node->l1.len;
    t->rules = vm_alloc_raw(vm, (node->l1.len ? node->l1.len : 1) * sizeof(Watcher *));
    for (int i = 0; i < t->nrules; i++) t->rules[i] = NULL;
    return t;
}

Instance *instance_new(VM *vm, ClassV *cls)
{
    Instance *o = (Instance *)vm_new_obj(vm, O_INSTANCE, sizeof(Instance));
    o->cls = cls;
    o->fields = scope_new(vm, NULL, cls->name_sym);
    return o;
}

Value bound_new(VM *vm, Func *fn, Instance *obj, ClassV *owner)
{
    Bound *b = (Bound *)vm_new_obj(vm, O_BOUND, sizeof(Bound));
    b->fn = fn;
    b->obj = obj;
    b->owner = owner;
    return v_obj(b);
}

Func *find_method(ClassV *cls, int sym, ClassV **owner)
{
    for (ClassV *c = cls; c; c = c->parent)
        for (int i = 0; i < c->nmethods; i++)
            if (c->methods[i].sym == sym) { if (owner) *owner = c; return c->methods[i].fn; }
    return NULL;
}

/* ====================================================================== scopes */

Scope *scope_new(VM *vm, Scope *parent, int name_sym)
{
    Scope *s = (Scope *)vm_new_obj(vm, O_SCOPE, sizeof(Scope));
    s->parent = parent;
    s->name_sym = name_sym;
    return s;
}

#define SCOPE_INDEX_FROM 8
static inline size_t sym_slot(int sym, size_t mask) { return ((uint32_t)sym * 2654435761u) & mask; }

static void scope_reindex(VM *vm, Scope *s, size_t icap)
{
    if (s->index) vm_free_raw(vm, s->index, s->icap * sizeof(int32_t));
    s->index = vm_alloc_raw(vm, icap * sizeof(int32_t));
    s->icap = icap;
    for (size_t i = 0; i < icap; i++) s->index[i] = -1;
    for (size_t k = 0; k < s->n; k++) {
        size_t i = sym_slot(s->vars[k].sym, icap - 1);
        while (s->index[i] != -1) i = (i + 1) & (icap - 1);
        s->index[i] = (int32_t)k;
    }
}

Var *scope_get_local(Scope *s, int sym)
{
    if (!s->index) {
        for (size_t k = 0; k < s->n; k++)
            if (s->vars[k].sym == sym) return &s->vars[k];
        return NULL;
    }
    size_t mask = s->icap - 1, i = sym_slot(sym, mask);
    for (;;) {
        int32_t k = s->index[i];
        if (k < 0) return NULL;
        if (s->vars[k].sym == sym) return &s->vars[k];
        i = (i + 1) & mask;
    }
}

void scope_set(VM *vm, Scope *s, int sym, Value v)
{
    Var *found = scope_get_local(s, sym);
    if (found) { found->val = v; return; }
    if (s->n == s->cap) {
        size_t nc = s->cap ? s->cap * 2 : 4;
        s->vars = vm_realloc_raw(vm, s->vars, s->cap * sizeof(Var), nc * sizeof(Var));
        s->cap = nc;
    }
    s->vars[s->n++] = (Var){sym, v, NULL, NULL};
    if (s->n > SCOPE_INDEX_FROM && s->n * 3 >= s->icap * 2) {
        size_t ic = s->icap ? s->icap * 2 : 32;
        while (s->n * 3 >= ic * 2) ic *= 2;
        scope_reindex(vm, s, ic);
    } else if (s->index) {
        size_t i = sym_slot(sym, s->icap - 1);
        while (s->index[i] != -1) i = (i + 1) & (s->icap - 1);
        s->index[i] = (int32_t)(s->n - 1);
    }
}

Scope *scope_find(Scope *s, int sym)
{
    for (; s; s = s->parent)
        if (scope_get_local(s, sym)) return s;
    return NULL;
}

/* ====================================================================== Episode X */

static void gray(VM *vm, Obj *o)
{
    if (!o || o->mark) return;
    o->mark = true;
    if (!VEC_PUSH(vm->gray, o)) {
        fputs("queen: Episode X: out of memory while marking\n", stderr);
        exit(70);
    }
}

void gc_mark_value(VM *vm, Value v) { if (v.tag == V_OBJ) gray(vm, v.as.o); }

static void blacken(VM *vm, Obj *o)
{
    switch ((ObjType)o->type) {
    case O_BIG: case O_TEXT: case O_BUILTIN: break;
    case O_LIST: {
        List *l = (List *)o;
        for (size_t i = 0; i < l->len; i++) gc_mark_value(vm, l->items[i]);
        break;
    }
    case O_DICT: {
        Dict *d = (Dict *)o;
        for (size_t i = 0; i < d->n; i++)
            if (d->e[i].live) { gc_mark_value(vm, d->e[i].key); gc_mark_value(vm, d->e[i].val); }
        break;
    }
    case O_SCOPE: {
        Scope *s = (Scope *)o;
        if (s->parent) gray(vm, &s->parent->h);
        if (s->self_obj) gray(vm, &s->self_obj->h);
        if (s->owner) gray(vm, &s->owner->h);
        for (size_t i = 0; i < s->n; i++) {
            gc_mark_value(vm, s->vars[i].val);
            if (s->vars[i].promise) gray(vm, &s->vars[i].promise->h);
        }
        break;
    }
    case O_PROMISE: gc_mark_value(vm, ((Promise *)o)->lo); gc_mark_value(vm, ((Promise *)o)->hi); break;
    case O_FUNC: gray(vm, &((Func *)o)->closure->h); break;
    case O_ITER: gc_mark_value(vm, ((Iter *)o)->src); break;
    case O_GAME: {
        Game *g = (Game *)o;
        for (int i = 0; i < g->nmoves; i++) gc_mark_value(vm, g->moves[i].reason);
        break;
    }
    case O_WATCHER: {
        Watcher *w = (Watcher *)o;
        gray(vm, &w->scope->h);
        if (w->tactic) gray(vm, &w->tactic->h);
        break;
    }
    case O_CLASS: {
        ClassV *c = (ClassV *)o;
        if (c->parent) gray(vm, &c->parent->h);
        for (int i = 0; i < c->nfields; i++) gray(vm, &c->fields[i].scope->h);
        for (int i = 0; i < c->nmethods; i++) gray(vm, &c->methods[i].fn->h);
        break;
    }
    case O_INSTANCE: gray(vm, &((Instance *)o)->cls->h); gray(vm, &((Instance *)o)->fields->h); break;
    case O_BOUND: {
        Bound *b = (Bound *)o;
        gray(vm, &b->fn->h); gray(vm, &b->obj->h); gray(vm, &b->owner->h);
        break;
    }
    case O_MODULE: gray(vm, &((Module *)o)->scope->h); break;
    case O_CFUNC: case O_CSTRUCT: break;         /* their declarations live with their file's tree */
    case O_POINTER: {
        Pointer *p = (Pointer *)o;
        if (p->scope) gray(vm, &p->scope->h);
        if (p->box) gray(vm, p->box);
        gc_mark_value(vm, p->key);
        break;
    }
    case O_TACTIC: {
        Tactic *t = (Tactic *)o;
        gray(vm, &t->scope->h);
        for (int i = 0; i < t->nrules; i++) if (t->rules[i]) gray(vm, &t->rules[i]->h);
        break;
    }
    }
}

static size_t obj_size(Obj *o)
{
    switch ((ObjType)o->type) {
    case O_BIG: return sizeof(BigObj) + ((BigObj *)o)->b.len * 4;
    case O_TEXT: return sizeof(Text) + ((Text *)o)->len + 1;
    case O_LIST: return sizeof(List) + ((List *)o)->cap * sizeof(Value);
    case O_DICT: return sizeof(Dict) + ((Dict *)o)->cap * sizeof(DictEntry) + ((Dict *)o)->icap * sizeof(int32_t);
    case O_SCOPE: return sizeof(Scope) + ((Scope *)o)->cap * sizeof(Var) + ((Scope *)o)->icap * sizeof(int32_t);
    case O_FUNC: return sizeof(Func);
    case O_BUILTIN: return sizeof(Builtin);
    case O_ITER: return sizeof(Iter);
    case O_GAME: return sizeof(Game) + (size_t)((Game *)o)->nmoves * sizeof(MoveRec);
    case O_WATCHER: return sizeof(Watcher);
    case O_TACTIC: return sizeof(Tactic) + (size_t)((Tactic *)o)->nrules * sizeof(Watcher *);
    case O_CLASS: return sizeof(ClassV) + (size_t)((ClassV *)o)->nfields * sizeof(ClassField)
                         + (size_t)((ClassV *)o)->nmethods * sizeof(ClassMethod);
    case O_INSTANCE: return sizeof(Instance);
    case O_BOUND: return sizeof(Bound);
    case O_POINTER: return sizeof(Pointer);
    case O_MODULE: return sizeof(Module);
    case O_CFUNC: return sizeof(CFunc);
    case O_CSTRUCT: return sizeof(CMaker);
    case O_PROMISE: return sizeof(Promise);
    }
    return 0;
}

static void free_obj(VM *vm, Obj *o)
{
    size_t size = obj_size(o);
    switch ((ObjType)o->type) {
    case O_BIG: bi_free(&((BigObj *)o)->b); break;
    case O_LIST: free(((List *)o)->items); break;
    case O_DICT: free(((Dict *)o)->e); free(((Dict *)o)->index); break;
    case O_SCOPE: free(((Scope *)o)->vars); free(((Scope *)o)->index); break;
    case O_GAME: free(((Game *)o)->moves); break;
    case O_TACTIC: free(((Tactic *)o)->rules); break;
    case O_CLASS: free(((ClassV *)o)->fields); free(((ClassV *)o)->methods); break;
    default: break;
    }
    free(o);
    vm->bytes -= size < vm->bytes ? size : vm->bytes;
}

void gc_collect(VM *vm)
{
    /* roots: the stack, the frames, the two top scopes, every constant */
    for (size_t i = 0; i < vm->sp; i++) gc_mark_value(vm, vm->stack[i]);
    for (size_t i = 0; i < vm->nframes; i++) {
        gray(vm, &vm->frames[i].scope->h);
        if (vm->frames[i].fn) gray(vm, &vm->frames[i].fn->h);
        if (vm->frames[i].ctor) gray(vm, &vm->frames[i].ctor->h);
    }
    if (vm->builtins) gray(vm, &vm->builtins->h);
    if (vm->main) gray(vm, &vm->main->h);
    for (size_t i = 0; i < vm->files.len; i++) gc_mark_value(vm, vm->files.data[i].module);
    for (size_t p = 0; p < vm->protos.len; p++)
        for (size_t k = 0; k < vm->protos.data[p]->consts.len; k++)
            gc_mark_value(vm, vm->protos.data[p]->consts.data[k]);
    for (size_t i = 0; i < vm->watchers.len; i++) gray(vm, &vm->watchers.data[i]->h);
    for (size_t i = 0; i < vm->known.len; i++) { gray(vm, vm->known.data[i].obj); gray(vm, &vm->known.data[i].scope->h); }
    gc_mark_value(vm, vm->last_value);
    gc_mark_value(vm, vm->signal);
    while (vm->gray.len) blacken(vm, vm->gray.data[--vm->gray.len]);

    size_t live = 0;
    Obj **link = &vm->objects;
    while (*link) {
        Obj *o = *link;
        if (o->mark) {
            o->mark = false;
            live += obj_size(o);
            link = &o->next;
        } else {
            *link = o->next;
            free_obj(vm, o);
        }
    }
    vm->bytes = live;
    vm->next_gc = live * 2 > GC_MIN_BYTES ? live * 2 : GC_MIN_BYTES;
    vm->gc_wanted = false;
    vm->collections++;
}

/* ====================================================================== the VM's own lifetime */

void vm_init(VM *vm)
{
    memset(vm, 0, sizeof *vm);
    strmap_init(&vm->symtab);
    vm->next_gc = GC_MIN_BYTES;
    const char *stress = getenv("KING_GC_STRESS");
    vm->gc_stress = stress && *stress && *stress != '0';
    vm->sym_main = sym_intern(vm, "main", 4);
    vm->sym_builtins = sym_intern(vm, "builtins", 8);
    for (int i = 0; i < 4; i++) sb_init(&vm->scratch[i]);
}

void vm_free(VM *vm)
{
    Obj *o = vm->objects;
    while (o) { Obj *next = o->next; free_obj(vm, o); o = next; }
    vm->objects = NULL;
    for (size_t p = 0; p < vm->protos.len; p++) {
        Proto *pr = vm->protos.data[p];
        free(pr->params);
        free(pr->pp); free(pr->pp_lo); free(pr->pp_hi);
        for (size_t k = 0; k < pr->plans.len; k++) free(pr->plans.data[k].moves);
        VEC_FREE(pr->plans);
        for (size_t k = 0; k < pr->rules.len; k++) free(pr->rules.data[k]);
        VEC_FREE(pr->rules);
        for (size_t k = 0; k < pr->tactics.len; k++) free(pr->tactics.data[k].rules);
        VEC_FREE(pr->tactics);
        for (size_t k = 0; k < pr->classes.len; k++) {
            for (int f = 0; f < pr->classes.data[k].nfields; f++) free(pr->classes.data[k].fields[f]);
            free(pr->classes.data[k].fields);
            free(pr->classes.data[k].methods);
        }
        VEC_FREE(pr->classes);
        VEC_FREE(pr->code);
        VEC_FREE(pr->consts);
        VEC_FREE(pr->nodes);
        free(pr);
    }
    VEC_FREE(vm->protos);
    for (size_t i = 0; i < vm->files.len; i++) {
        SrcFile *f = &vm->files.data[i];
        free(f->name);
        free(f->real);
        free(f->dir);
        if (f->owned) { free((char *)f->src); arena_free(&f->arena); }
    }
    VEC_FREE(vm->files);
    VEC_FREE(vm->loading);
    clib_free(vm);
    for (size_t i = 0; i < vm->names.len; i++) free(vm->names.data[i]);
    VEC_FREE(vm->names);
    strmap_free(&vm->symtab);
    VEC_FREE(vm->gray);
    VEC_FREE(vm->watchers);
    VEC_FREE(vm->known);
    for (size_t i = 0; i < vm->noted.len; i++) free(vm->noted.data[i]);
    VEC_FREE(vm->noted);
    free(vm->stack);
    free(vm->frames);
    arena_free(&vm->err_arena);
    for (int i = 0; i < 4; i++) sb_free(&vm->scratch[i]);
}
