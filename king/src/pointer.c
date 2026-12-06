/* Pointers (D-050): one kind, no separate references.
 *
 * `pointer to x` points at a place: a variable (in the scope that owns it), a list item, a dictionary key or an
 * object's field. `p.value` / `*p` read and write what it points at. Nothing can dangle: a pointer keeps its
 * place alive (Episode X marks it). A pointer at a list item can move along the list (`p + 1`), checked. A
 * pointer that came from C (P_C) is an address QUEEN can't look into: it can be kept, compared and given back. */
#include <stdio.h>
#include <string.h>

#include "vm.h"

Pointer *ptr_new(VM *vm, PtrKind kind)
{
    Pointer *p = (Pointer *)vm_new_obj(vm, O_POINTER, sizeof(Pointer));
    p->kind = kind;
    p->scope = NULL;
    p->sym = -1;
    p->box = NULL;
    p->index = 0;
    p->key = v_nothing();
    p->addr = NULL;
    return p;
}

bool ptr_value_word(const Node *attr)
{
    for (int lang = 0; lang < LANG_COUNT; lang++) {
        const char *w = catalog_get("ui", "pointer_value", lang);
        if (w && strlen(w) == attr->s1.n && !memcmp(w, attr->s1.s, attr->s1.n)) return true;
    }
    return false;
}

static _Noreturn void item_gone(VM *vm, const Pointer *p, const Node *at)
{
    rt_begin(vm, "pointer_item_gone", at);
    rt_param_long(vm, "i", (long long)p->index);
    rt_param_long(vm, "n", (long long)((List *)p->box)->len);
    rt_throw(vm);
}

static _Noreturn void from_c(VM *vm, const Node *at)
{
    rt_begin(vm, "pointer_from_c", at);
    rt_throw(vm);
}

/* pointer to hero.hit: a method has no variable of its own — reading it gives the method, bound to hero */
static bool method_there(VM *vm, const Pointer *p, Value *out)
{
    if (p->kind != P_FIELD) return false;
    Instance *o = (Instance *)p->box;
    ClassV *owner;
    Func *fn = find_method(o->cls, p->sym, &owner);
    if (!fn) return false;
    *out = bound_new(vm, fn, o, owner);
    return true;
}

Value ptr_read(VM *vm, Pointer *p, const Node *at)
{
    switch (p->kind) {
    case P_VAR: case P_FIELD: {
        Var *v = scope_get_local(p->scope, p->sym);
        Value m;
        if (!v && method_there(vm, p, &m)) return m;
        return v ? v->val : v_nothing();
    }
    case P_ITEM: {
        List *l = (List *)p->box;
        if (p->index < 0 || (size_t)p->index >= l->len) item_gone(vm, p, at);
        return l->items[p->index];
    }
    case P_KEY: {
        DictEntry *e = dict_find(vm, (Dict *)p->box, p->key);
        if (!e) {
            rt_begin(vm, "pointer_key_gone", at);
            rt_param_val(vm, "key", p->key, true);
            rt_throw(vm);
        }
        return e->val;
    }
    case P_C: break;
    }
    from_c(vm, at);
}

void ptr_write(VM *vm, Pointer *p, Value v, const Node *at)
{
    switch (p->kind) {
    case P_VAR: case P_FIELD:
        if (p->kind == P_VAR && !p->scope->parent) {            /* a Weathergirl name, in any file */
            rt_begin(vm, "assign_builtin", at);
            rt_param_cstr(vm, "name", sym_name(vm, p->sym));
            rt_throw(vm);
        }
        if (p->kind == P_FIELD && !scope_get_local(p->scope, p->sym)) {   /* a method: code, not a value */
            rt_begin(vm, "assign_method", at);
            rt_param_cstr(vm, "name", sym_name(vm, p->sym));
            rt_param_cstr(vm, "cls", ((Instance *)p->box)->cls->cname);
            rt_throw(vm);
        }
        if (p->kind == P_FIELD && p->box->frozen) frozen_change(vm, v_obj(p->box), at);     /* 1.4 */
        {
            Var *var = scope_get_local(p->scope, p->sym);
            if (var && var->fixed) const_error(vm, "const_assign", p->sym, var, at);
            if (var && var->promise) {                   /* a promise is kept through a pointer too (1.4) */
                vm_push(vm, v_obj(p->scope));
                v = promise_keep(vm, var->promise, p->sym, v, at, false);
                vm->sp--;
            }
        }
        scope_set(vm, p->scope, p->sym, v);
        return;
    case P_ITEM: {
        List *l = (List *)p->box;
        if (l->h.frozen) frozen_change(vm, v_obj(p->box), at);
        if (p->index < 0 || (size_t)p->index >= l->len) item_gone(vm, p, at);
        l->items[p->index] = v;
        return;
    }
    case P_KEY:
        if (p->box->frozen) frozen_change(vm, v_obj(p->box), at);
        dict_set(vm, (Dict *)p->box, p->key, v);
        return;
    case P_C: break;
    }
    from_c(vm, at);
}

/* what's there now, without an error: false if the place is gone or the pointer came from C */
bool ptr_peek(VM *vm, const Pointer *p, Value *out)
{
    switch (p->kind) {
    case P_VAR: case P_FIELD: {
        Var *v = scope_get_local(p->scope, p->sym);
        if (!v && method_there(vm, p, out)) return true;
        *out = v ? v->val : v_nothing();
        return true;
    }
    case P_ITEM: {
        const List *l = (const List *)p->box;
        if (p->index < 0 || (size_t)p->index >= l->len) return false;
        *out = l->items[p->index];
        return true;
    }
    case P_KEY: {
        DictEntry *e = dict_find(vm, (Dict *)p->box, p->key);
        if (!e) return false;
        *out = e->val;
        return true;
    }
    case P_C: break;
    }
    return false;
}

bool ptr_same(VM *vm, const Pointer *a, const Pointer *b)
{
    if (a->kind != b->kind) return false;
    switch (a->kind) {
    case P_VAR: case P_FIELD: return a->scope == b->scope && a->sym == b->sym;
    case P_ITEM: return a->box == b->box && a->index == b->index;
    case P_KEY: return a->box == b->box && deep_eq(vm, a->key, b->key);
    case P_C: return a->addr == b->addr;
    }
    return false;
}

/* <pointer → score>, <pointer → [2]>, <pointer → ["hp"]>, <pointer → Hero.hp>, <pointer → 0x7f…> */
void ptr_fmt(VM *vm, StrBuf *out, const Pointer *p)
{
    sb_append_char(out, '<');
    sb_append_cstr(out, catalog_get("type", "pointer", g_display));
    sb_append_cstr(out, " → ");
    char buf[64];
    switch (p->kind) {
    case P_VAR: sb_append_cstr(out, sym_name(vm, p->sym)); break;
    case P_FIELD:
        sb_append_cstr(out, ((Instance *)p->box)->cls->cname);
        sb_append_char(out, '.');
        sb_append_cstr(out, sym_name(vm, p->sym));
        break;
    case P_ITEM:
        snprintf(buf, sizeof buf, "[%lld]", (long long)p->index);
        sb_append_cstr(out, buf);
        break;
    case P_KEY:
        sb_append_char(out, '[');
        fmt_value(vm, out, p->key, true);
        sb_append_char(out, ']');
        break;
    case P_C:
        snprintf(buf, sizeof buf, "%p", p->addr);
        sb_append_cstr(out, buf);
        break;
    }
    sb_append_char(out, '>');
}
