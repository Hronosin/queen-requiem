/* The compiler: parse tree -> VMOON bytecode, one Proto per function (plus one for the main program).
 *
 * The bytecode keeps the reference's evaluation order exactly (king.py): what is evaluated first,
 * what is checked before the value is computed, which node an error points at. Each instruction
 * that can fail carries the index of its parse-tree node, so errors have the same positions and
 * the same parameters as in the reference. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vm.h"

typedef struct {
    size_t cont;                                   /* where `continue` jumps */
    struct { size_t *data; size_t len, cap; } breaks;   /* jumps to patch to the loop's exit */
} Loop;

typedef struct {
    VM *vm;
    Proto *p;
    struct { Loop *data; size_t len, cap; } loops;
} Comp;

static void stmt(Comp *c, const Node *n);
static void expr(Comp *c, const Node *n);

/* ---------- emitting ---------- */

static void emit(Comp *c, int32_t w)
{
    if (!VEC_PUSH(c->p->code, w)) vm_oom(c->vm);
}

static int32_t node_ref(Comp *c, const Node *n)
{
    if (!VEC_PUSH(c->p->nodes, n)) vm_oom(c->vm);
    return (int32_t)c->p->nodes.len - 1;
}

static int32_t const_ref(Comp *c, Value v)
{
    if (!VEC_PUSH(c->p->consts, v)) vm_oom(c->vm);
    return (int32_t)c->p->consts.len - 1;
}

static int32_t sym(Comp *c, Str s) { return sym_intern(c->vm, s.s, s.n); }

static size_t here(Comp *c) { return c->p->code.len; }

/* emits a jump-like instruction whose LAST operand is a target; returns where to patch it */
static size_t emit_jump(Comp *c, OpCode op)
{
    emit(c, op);
    emit(c, -1);
    return here(c) - 1;
}

static void patch(Comp *c, size_t at, size_t target) { c->p->code.data[at] = (int32_t)target; }

static Proto *proto_new(VM *vm, int name_sym)
{
    Proto *p = calloc(1, sizeof *p);
    if (!p) vm_oom(vm);
    p->name_sym = name_sym;
    if (!VEC_PUSH(vm->protos, p)) { free(p); vm_oom(vm); }
    return p;
}

/* ---------- constants ---------- */

static Value number_const(Comp *c, const Node *n)
{
    char buf[64];
    if (n->is_float) {
        /* the lexer gives ASCII digits and a dot: strtod is correctly rounded, like float() */
        char *tmp = n->s1.n < sizeof buf ? buf : malloc(n->s1.n + 1);
        if (!tmp) vm_oom(c->vm);
        memcpy(tmp, n->s1.s, n->s1.n);
        tmp[n->s1.n] = '\0';
        double d = strtod(tmp, NULL);
        if (tmp != buf) free(tmp);
        return v_float(d);
    }
    BigInt b;
    bi_init(&b);
    bool bad = false;
    if (!bi_from_dec(&b, n->s1.s, n->s1.n, &bad)) { bi_free(&b); vm_oom(c->vm); }
    return big_value(c->vm, &b);
}

/* ---------- loops ---------- */

static void loop_begin(Comp *c, size_t cont)
{
    Loop l;
    memset(&l, 0, sizeof l);
    l.cont = cont;
    if (!VEC_PUSH(c->loops, l)) vm_oom(c->vm);
}

static void loop_end(Comp *c, size_t exit)
{
    Loop *l = &c->loops.data[c->loops.len - 1];
    for (size_t i = 0; i < l->breaks.len; i++) patch(c, l->breaks.data[i], exit);
    VEC_FREE(l->breaks);
    c->loops.len--;
}

static void block(Comp *c, const NodeList *body)
{
    for (size_t i = 0; i < body->len; i++) stmt(c, body->data[i]);
}

/* ---------- statements ---------- */

static BinOp bin_op(Str op)
{
    static const struct { const char *s; BinOp op; } T[] = {
        {"+", B_ADD}, {"-", B_SUB}, {"*", B_MUL}, {"/", B_DIV}, {"%", B_MOD}, {"**", B_POW},
        {"==", B_EQ}, {"=", B_EQ}, {"!=", B_NE}, {"<", B_LT}, {">", B_GT}, {"<=", B_LE}, {">=", B_GE},
    };
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) if (str_eq(op, T[i].s)) return T[i].op;
    return B_ADD;
}

static void assign(Comp *c, const Node *n)
{
    const Node *tgt = n->n1;
    bool plain = str_eq(n->s1, "=");
    BinOp op = plain ? B_ADD : bin_op((Str){n->s1.s, 1});     /* "+=" -> "+" (node.op[0]) */
    if (tgt->kind == N_NAME) {
        int32_t s = sym(c, tgt->s1);
        emit(c, OP_FIND); emit(c, s); emit(c, node_ref(c, tgt));
        if (!plain) { emit(c, OP_LOAD_OWNER); emit(c, s); }
        expr(c, n->n2);
        if (!plain) { emit(c, OP_BIN); emit(c, op); emit(c, node_ref(c, n)); }
        emit(c, OP_STORE_OWNER); emit(c, s);
        return;
    }
    expr(c, tgt->n1);                                          /* the object */
    if (tgt->kind == N_ATTR) {
        emit(c, OP_SETATTR_CHECK); emit(c, node_ref(c, tgt));
    } else {
        expr(c, tgt->n2);                                      /* the index / key */
        emit(c, OP_SETITEM_CHECK); emit(c, node_ref(c, tgt)); emit(c, !plain);
    }
    if (!plain) emit(c, OP_GETITEM_RAW);
    expr(c, n->n2);
    if (!plain) { emit(c, OP_BIN); emit(c, op); emit(c, node_ref(c, n)); }
    emit(c, OP_SETITEM);
}

static Proto *function(Comp *c, const Node *n);

static void stmt(Comp *c, const Node *n)
{
    emit(c, OP_STMT); emit(c, node_ref(c, n));
    switch (n->kind) {
    case N_LET:
        expr(c, n->n1);
        emit(c, OP_LET); emit(c, sym(c, n->s1));
        break;
    case N_ASSIGN:
        assign(c, n);
        break;
    case N_EXPRSTMT:
        expr(c, n->n1);
        emit(c, OP_POP);
        break;
    case N_IF: {
        expr(c, n->n1);
        emit(c, OP_COND); emit(c, node_ref(c, n->n1)); emit(c, -1);
        size_t to_else = here(c) - 1;
        block(c, &n->l1);
        if (n->l2.present) {
            size_t to_end = emit_jump(c, OP_JUMP);
            patch(c, to_else, here(c));
            block(c, &n->l2);
            patch(c, to_end, here(c));
        } else {
            patch(c, to_else, here(c));
        }
        break;
    }
    case N_WHILE: {
        size_t top = here(c);
        expr(c, n->n1);
        emit(c, OP_COND); emit(c, node_ref(c, n->n1)); emit(c, -1);
        size_t to_end = here(c) - 1;
        loop_begin(c, top);
        block(c, &n->l1);
        emit(c, OP_JUMP); emit(c, (int32_t)top);
        patch(c, to_end, here(c));
        loop_end(c, here(c));
        break;
    }
    case N_FOR: {
        expr(c, n->n1);
        emit(c, OP_FOR_PREP); emit(c, node_ref(c, n->n1));
        size_t next = here(c);
        emit(c, OP_FOR_NEXT); emit(c, sym(c, n->s1)); emit(c, n->has_s2 ? sym(c, n->s2) : -1); emit(c, -1);
        size_t to_done = here(c) - 1;
        loop_begin(c, next);
        block(c, &n->l1);
        emit(c, OP_JUMP); emit(c, (int32_t)next);
        patch(c, to_done, here(c));
        loop_end(c, here(c));
        emit(c, OP_POP);                                       /* the iterator */
        break;
    }
    case N_REPEAT: {
        expr(c, n->n1);
        emit(c, OP_REPEAT_PREP); emit(c, node_ref(c, n->n1));
        size_t next = here(c);
        emit(c, OP_REPEAT_NEXT); emit(c, -1);
        size_t to_done = here(c) - 1;
        loop_begin(c, next);
        block(c, &n->l1);
        emit(c, OP_JUMP); emit(c, (int32_t)next);
        patch(c, to_done, here(c));
        loop_end(c, here(c));
        emit(c, OP_POP);                                       /* the counter */
        break;
    }
    case N_FUNC: {
        Proto *p = function(c, n);
        size_t idx = 0;
        while (c->vm->protos.data[idx] != p) idx++;
        emit(c, OP_FUNC); emit(c, (int32_t)idx);
        emit(c, OP_LET); emit(c, sym(c, n->s1));
        break;
    }
    case N_RETURN:
        if (n->n1) { expr(c, n->n1); emit(c, OP_RETURN); }
        else emit(c, OP_RETURN_NOTHING);
        break;
    case N_BREAK: {
        size_t at = emit_jump(c, OP_JUMP);
        Loop *l = &c->loops.data[c->loops.len - 1];
        if (!VEC_PUSH(l->breaks, at)) vm_oom(c->vm);
        break;
    }
    case N_CONTINUE:
        emit(c, OP_JUMP); emit(c, (int32_t)c->loops.data[c->loops.len - 1].cont);
        break;
    case N_SAY:
        for (size_t i = 0; i < n->l1.len; i++) { expr(c, n->l1.data[i]); emit(c, OP_SHOW); }
        emit(c, OP_SAY); emit(c, (int32_t)n->l1.len);
        break;
    case N_INSPECT:
        expr(c, n->n1);
        emit(c, OP_INSPECT);
        break;
    case N_USE:
        emit(c, OP_USE); emit(c, node_ref(c, n));
        break;
    default:
        /* plans, rules and classes arrive in milestone 5; vm_run refuses such programs before compiling */
        break;
    }
}

static Proto *function(Comp *c, const Node *n)
{
    Proto *p = proto_new(c->vm, sym(c, n->s1));
    p->nparams = (int)n->params.len;
    p->params = calloc(n->params.len ? n->params.len : 1, sizeof(int));
    if (!p->params) vm_oom(c->vm);
    for (size_t i = 0; i < n->params.len; i++) p->params[i] = sym(c, n->params.data[i]);
    p->nstmts = n->l1.len;
    Comp inner;
    memset(&inner, 0, sizeof inner);
    inner.vm = c->vm;
    inner.p = p;
    block(&inner, &n->l1);
    emit(&inner, OP_RETURN_NOTHING);
    VEC_FREE(inner.loops);
    return p;
}

/* ---------- expressions ---------- */

static void expr(Comp *c, const Node *n)
{
    switch (n->kind) {
    case N_NUM:
        emit(c, OP_CONST); emit(c, const_ref(c, number_const(c, n)));
        break;
    case N_STR:
        emit(c, OP_CONST); emit(c, const_ref(c, text_new(c->vm, n->s1.s, n->s1.n)));
        break;
    case N_INTERP:
        for (size_t i = 0; i < n->l1.len; i++) {
            if (n->l1.data[i]) { expr(c, n->l1.data[i]); emit(c, OP_SHOW); }
            else { emit(c, OP_CONST); emit(c, const_ref(c, text_new(c->vm, n->texts[i].s, n->texts[i].n))); }
        }
        emit(c, OP_CONCAT); emit(c, (int32_t)n->l1.len);
        break;
    case N_NAME:
        emit(c, OP_LOAD); emit(c, sym(c, n->s1)); emit(c, node_ref(c, n));
        break;
    case N_CONST:
        emit(c, n->cval == 1 ? OP_TRUE : n->cval == 2 ? OP_FALSE : OP_NOTHING);
        break;
    case N_LIST:
        for (size_t i = 0; i < n->l1.len; i++) expr(c, n->l1.data[i]);
        emit(c, OP_LIST); emit(c, (int32_t)n->l1.len);
        break;
    case N_DICT:
        emit(c, OP_DICT_NEW);
        for (size_t i = 0; i < n->l1.len; i++) {
            expr(c, n->l2.data[i]);                       /* Dict: keys in l2, values in l1 */
            emit(c, OP_DICT_KEY); emit(c, node_ref(c, n->l2.data[i]));
            expr(c, n->l1.data[i]);
            emit(c, OP_DICT_PUT);
        }
        break;
    case N_BIN:
        expr(c, n->n1);
        expr(c, n->n2);
        emit(c, OP_BIN); emit(c, bin_op(n->s1)); emit(c, node_ref(c, n));
        break;
    case N_LOGIC: {
        bool is_and = str_eq(n->s1, "and");
        expr(c, n->n1);
        emit(c, OP_BOOL); emit(c, node_ref(c, n->n1));
        size_t short_cut = emit_jump(c, is_and ? OP_AND : OP_OR);
        expr(c, n->n2);
        emit(c, OP_BOOL); emit(c, node_ref(c, n->n2));
        patch(c, short_cut, here(c));
        break;
    }
    case N_NOT:
        expr(c, n->n1);
        emit(c, OP_NOT); emit(c, node_ref(c, n->n1));
        break;
    case N_NEG:
        expr(c, n->n1);
        emit(c, OP_NEG); emit(c, node_ref(c, n));
        break;
    case N_IN:
        expr(c, n->n1);
        expr(c, n->n2);
        emit(c, OP_IN); emit(c, node_ref(c, n));
        break;
    case N_INDEX:
        expr(c, n->n1);
        expr(c, n->n2);
        emit(c, OP_INDEX); emit(c, node_ref(c, n));
        break;
    case N_ATTR:
        expr(c, n->n1);
        emit(c, OP_ATTR); emit(c, node_ref(c, n));
        break;
    case N_CALL:
        expr(c, n->n1);
        for (size_t i = 0; i < n->l1.len; i++) expr(c, n->l1.data[i]);
        emit(c, OP_CALL); emit(c, (int32_t)n->l1.len); emit(c, node_ref(c, n));
        break;
    case N_ASK:
        if (n->n1) expr(c, n->n1);
        emit(c, OP_ASK); emit(c, n->n1 != NULL);
        break;
    default:
        emit(c, OP_NOTHING);   /* self / super: milestone 5 */
        break;
    }
}

Proto *compile_program(VM *vm, const NodeList *body)
{
    Comp c;
    memset(&c, 0, sizeof c);
    c.vm = vm;
    c.p = proto_new(vm, -1);
    c.p->nstmts = body->len;
    block(&c, body);
    emit(&c, OP_HALT);
    VEC_FREE(c.loops);
    return c.p;
}
