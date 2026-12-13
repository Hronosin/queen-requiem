/* The compiler: parse tree -> VMOON bytecode, one Proto per function (plus one for the main program).
 *
 * The bytecode keeps the reference's evaluation order exactly (king.py): what is evaluated first,
 * what is checked before the value is computed, which node an error points at. Each instruction
 * that can fail carries the index of its parse-tree node, so errors have the same positions and
 * the same parameters as in the reference. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <math.h>
#include "vm.h"

typedef struct {
    size_t cont;                                   /* where `continue` jumps */
    struct { size_t *data; size_t len, cap; } breaks;   /* jumps to patch to the loop's exit */
    int moves;                                     /* how many moves were open when the loop started */
} Loop;

typedef struct {
    VM *vm;
    Proto *p;
    struct { Loop *data; size_t len, cap; } loops;
    int moves;                                     /* plan moves we are inside of, in this function */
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
    l.moves = c->moves;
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
        {"div", B_IDIV}, {"&", B_BAND}, {"|", B_BOR}, {"~", B_BXOR}, {"<<", B_SHL}, {">>", B_SHR},
    };
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) if (str_eq(op, T[i].s)) return T[i].op;
    return B_ADD;
}

/* let a, b = … / const … / a, b = …: the value is a list; OP_UNPACK leaves its items with the first on top,
 * and each target takes the top one, left to right (1.4, D-070) */
static void unpack(Comp *c, const Node *n)
{
    expr(c, n->n1);
    emit(c, OP_UNPACK); emit(c, (int32_t)n->l1.len); emit(c, node_ref(c, n->n1));
    for (size_t i = 0; i < n->l1.len; i++) {
        const Node *tgt = n->l1.data[i];
        if (n->cval < 2) {
            emit(c, n->cval ? OP_LET_CONST : OP_LET); emit(c, sym(c, tgt->s1)); emit(c, node_ref(c, tgt));
        } else if (tgt->kind == N_NAME) {
            int32_t s = sym(c, tgt->s1);
            emit(c, OP_FIND); emit(c, s); emit(c, node_ref(c, tgt));
            emit(c, OP_SWAP);                                  /* [value owner] -> [owner value] */
            emit(c, OP_STORE_OWNER); emit(c, s); emit(c, node_ref(c, tgt));
        } else {
            expr(c, tgt->n1);
            if (tgt->kind == N_DEREF) { emit(c, OP_DEREF_CHECK); emit(c, node_ref(c, tgt)); }
            else if (tgt->kind == N_ATTR) {
                emit(c, OP_SETATTR_CHECK); emit(c, node_ref(c, tgt)); emit(c, tgt->n1->kind == N_SELF);
            } else {
                expr(c, tgt->n2);
                emit(c, OP_SETITEM_CHECK); emit(c, node_ref(c, tgt)); emit(c, 0);
            }
            emit(c, OP_ROT);                                   /* [value obj key] -> [obj key value] */
            emit(c, OP_SETITEM);
        }
    }
}

static Proto *function(Comp *c, const Node *n);

static int32_t proto_index(Comp *c, const Proto *p)
{
    size_t idx = 0;
    while (c->vm->protos.data[idx] != p) idx++;
    return (int32_t)idx;
}

/* an edge of a promise: the parser made it a function without a name (1.4, D-071) */
static int32_t edge(Comp *c, const Node *e) { return e ? proto_index(c, function(c, e)) : -1; }

static void assign(Comp *c, const Node *n)
{
    const Node *tgt = n->n1;
    bool plain = str_eq(n->s1, "=");
    BinOp op = plain ? B_ADD : bin_op((Str){n->s1.s, n->s1.n - 1});  /* "+=" -> "+", "<<=" -> "<<" */
    if (tgt->kind == N_NAME) {
        int32_t s = sym(c, tgt->s1);
        emit(c, OP_FIND); emit(c, s); emit(c, node_ref(c, tgt));
        if (!plain) { emit(c, OP_LOAD_OWNER); emit(c, s); }
        expr(c, n->n2);
        if (!plain) { emit(c, OP_BIN); emit(c, op); emit(c, node_ref(c, n)); }
        emit(c, OP_STORE_OWNER); emit(c, s); emit(c, node_ref(c, n));
        return;
    }
    expr(c, tgt->n1);                                          /* the object */
    if (tgt->kind == N_DEREF) {                                /* *p = v: the pointer is the "object" */
        emit(c, OP_DEREF_CHECK); emit(c, node_ref(c, tgt));
    } else if (tgt->kind == N_ATTR) {
        /* `self.new = v` inside a method creates the field (D-041) */
        emit(c, OP_SETATTR_CHECK); emit(c, node_ref(c, tgt)); emit(c, plain && tgt->n1->kind == N_SELF);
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
static void rule_code(Comp *c, RuleInfo *r);
static void rule(Comp *c, const Node *n);
static void tactic(Comp *c, const Node *n);
static void class_stmt(Comp *c, const Node *n);

/* a plan: OP_PLAN plays the moves (each ends with OP_MOVE_END), then continues at the way out or the end */
static void plan(Comp *c, const Node *n)
{
    PlanInfo info;
    memset(&info, 0, sizeof info);
    info.node = n;
    info.nmoves = (int)n->l1.len;
    info.moves = calloc(n->l1.len ? n->l1.len : 1, sizeof(size_t));
    if (!info.moves) vm_oom(c->vm);
    if (!VEC_PUSH(c->p->plans, info)) vm_oom(c->vm);
    size_t idx = c->p->plans.len - 1;
    emit(c, OP_PLAN); emit(c, (int32_t)idx);
    c->moves++;
    for (size_t i = 0; i < n->l1.len; i++) {
        c->p->plans.data[idx].moves[i] = here(c);
        const NodeList *body = &n->l1.data[i]->l1;
        for (size_t k = 0; k < body->len; k++) {      /* king.play_move */
            emit(c, OP_LAST_RESET);
            stmt(c, body->data[k]);
            if (body->data[k]->kind == N_EXPRSTMT) { emit(c, OP_MOVE_NOTE); emit(c, node_ref(c, body->data[k])); }
        }
        emit(c, OP_MOVE_END);
    }
    c->moves--;
    c->p->plans.data[idx].fallback = -1;
    if (n->l2.present) {
        c->p->plans.data[idx].fallback = (long)here(c);
        block(c, &n->l2);
    }
    c->p->plans.data[idx].end = here(c);
}

/* a `when`: OP_WHEN arms it; its condition and body are compiled right after, jumped over */
static void rule(Comp *c, const Node *n)
{
    RuleInfo *r = calloc(1, sizeof *r);
    if (!r) vm_oom(c->vm);
    r->node = n;
    r->p = c->p;
    if (!VEC_PUSH(c->p->rules, r)) { free(r); vm_oom(c->vm); }
    size_t idx = c->p->rules.len - 1;
    emit(c, OP_WHEN); emit(c, (int32_t)idx);
    size_t over = emit_jump(c, OP_JUMP);
    rule_code(c, r);
    patch(c, over, here(c));
}

static void stmt(Comp *c, const Node *n)
{
    emit(c, OP_STMT); emit(c, node_ref(c, n));
    switch (n->kind) {
    case N_LET:                                         /* flag: const NAME = ... (1.4) */
        expr(c, n->n1);
        if (n->n2) {                                    /* let x: from … to … = v (1.4, D-071) */
            int32_t lo = edge(c, n->n2->n1), hi = edge(c, n->n2->n2);
            emit(c, OP_LET_PROMISE); emit(c, sym(c, n->s1)); emit(c, node_ref(c, n)); emit(c, lo); emit(c, hi);
            break;
        }
        emit(c, n->flag ? OP_LET_CONST : OP_LET); emit(c, sym(c, n->s1)); emit(c, node_ref(c, n));
        break;
    case N_ASSIGN:
        assign(c, n);
        break;
    case N_EXPRSTMT:
        expr(c, n->n1);
        emit(c, OP_EXPR_POP);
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
        if (n->n1->kind == N_RANGE) {                   /* for each i from 1 to 10 (1.4, D-071) */
            expr(c, n->n1->n1);
            expr(c, n->n1->n2);
            emit(c, OP_RANGE_INCL); emit(c, node_ref(c, n->n1));
        } else expr(c, n->n1);
        emit(c, OP_FOR_PREP); emit(c, node_ref(c, n->n1));
        size_t next = here(c);
        emit(c, OP_FOR_NEXT); emit(c, sym(c, n->s1)); emit(c, n->has_s2 ? sym(c, n->s2) : -1); emit(c, -1);
        size_t to_done = here(c) - 1;
        emit(c, node_ref(c, n));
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
        emit(c, OP_LET); emit(c, sym(c, n->s1)); emit(c, node_ref(c, n));
        break;
    }
    case N_RETURN:
        if (c->moves) {                                /* leaves every plan around it in this function */
            if (n->n1) expr(c, n->n1);
            else emit(c, OP_NOTHING);
            emit(c, OP_MOVE_RETURN); emit(c, c->moves);
        } else if (n->n1) { expr(c, n->n1); emit(c, OP_RETURN); }
        else emit(c, OP_RETURN_NOTHING);
        break;
    case N_BREAK: case N_CONTINUE: {
        Loop *l = &c->loops.data[c->loops.len - 1];
        int crossing = c->moves - l->moves;            /* plans between us and the loop */
        if (crossing) { emit(c, OP_MOVE_EXIT); emit(c, crossing); }
        else emit(c, OP_JUMP);
        if (n->kind == N_BREAK) {
            emit(c, -1);
            l = &c->loops.data[c->loops.len - 1];
            if (!VEC_PUSH(l->breaks, here(c) - 1)) vm_oom(c->vm);
        } else {
            emit(c, (int32_t)l->cont);
        }
        break;
    }
    case N_PLAN: plan(c, n); break;
    case N_NEED:
        expr(c, n->n1);
        emit(c, OP_NEED); emit(c, node_ref(c, n));
        break;
    case N_RESIGN:
        if (n->n1) expr(c, n->n1);
        emit(c, OP_RESIGN); emit(c, n->n1 != NULL); emit(c, node_ref(c, n));
        break;
    case N_WHEN: rule(c, n); break;
    case N_UNPACK: unpack(c, n); break;
    case N_CHOOSE: {                                    /* choose x: the first arm that fits (1.4, D-069) */
        expr(c, n->n1);                                 /* the subject stays on the stack while arms test it, */
        struct { size_t *data; size_t len, cap; } ends = {0};   /* it goes before a body runs: break/return stay clean */
        bool has_else = false;
        for (size_t a = 0; a < n->l1.len; a++) {
            const Node *arm = n->l1.data[a];
            size_t to_next = 0;
            struct { size_t *data; size_t len, cap; } hits = {0};
            if (arm->cval == 3) has_else = true;
            else if (arm->cval == 2) {
                expr(c, arm->n1);
                emit(c, OP_COND); emit(c, node_ref(c, arm->n1)); emit(c, -1);
                to_next = here(c) - 1;
            } else if (arm->cval == 1) {
                emit(c, OP_DUP);
                expr(c, arm->n1);
                emit(c, OP_IS); emit(c, node_ref(c, arm));
                emit(c, OP_COND); emit(c, node_ref(c, arm)); emit(c, -1);
                to_next = here(c) - 1;
            } else {
                for (size_t i = 0; i < arm->l2.len; i++) {
                    const Node *v = arm->l2.data[i];
                    emit(c, OP_DUP);
                    expr(c, v);
                    emit(c, OP_BIN); emit(c, B_EQ); emit(c, node_ref(c, v));
                    emit(c, OP_COND); emit(c, node_ref(c, v)); emit(c, -1);
                    size_t miss = here(c) - 1;
                    if (i + 1 == arm->l2.len) { to_next = miss; break; }
                    if (!VEC_PUSH(hits, emit_jump(c, OP_JUMP))) vm_oom(c->vm);   /* this one fits */
                    patch(c, miss, here(c));
                }
            }
            for (size_t i = 0; i < hits.len; i++) patch(c, hits.data[i], here(c));
            VEC_FREE(hits);
            emit(c, OP_POP);
            block(c, &arm->l1);
            if (!VEC_PUSH(ends, emit_jump(c, OP_JUMP))) vm_oom(c->vm);
            if (arm->cval != 3) patch(c, to_next, here(c));
        }
        if (!has_else) { emit(c, OP_CHOOSE_FAIL); emit(c, node_ref(c, n)); }   /* nothing fit: say so */
        for (size_t i = 0; i < ends.len; i++) patch(c, ends.data[i], here(c));
        VEC_FREE(ends);
        break;
    }
    case N_TACTIC: tactic(c, n); break;
    case N_CLASS: class_stmt(c, n); break;
    case N_SWITCH:
        emit(c, OP_SWITCH); emit(c, node_ref(c, n));
        break;
    case N_SAY:
        for (size_t i = 0; i < n->l1.len; i++) { expr(c, n->l1.data[i]); emit(c, OP_SHOW); }
        emit(c, OP_SAY); emit(c, (int32_t)n->l1.len);
        break;
    case N_INSPECT: {
        const Node *g = n->n1;                          /* inspect find …: the value, then the goal's review */
        g = g->kind == N_CALL && g->n1->kind == N_FUNC && g->n1->l1.len == 1 && g->n1->l1.data[0]->kind == N_RETURN
            && g->n1->l1.data[0]->n1 && g->n1->l1.data[0]->n1->kind == N_GOAL ? g->n1->l1.data[0]->n1 : NULL;
        expr(c, n->n1);
        if (g) { emit(c, OP_INSPECT_GOAL); emit(c, node_ref(c, g)); }
        else emit(c, OP_INSPECT);
        break;
    }
    case N_USE:
        emit(c, OP_USE); emit(c, node_ref(c, n));
        break;
    default:
        /* classes arrive in milestone 5; vm_run refuses such programs before compiling */
        break;
    }
    emit(c, OP_RULES);                                 /* king.exec_stmt: rules are checked after every command */
}

/* the condition (ends with OP_COND_END) and the body (OP_RULE_END) of a rule; a rule body is outside the
 * program's flow: no loops or moves of the code around it count */
static void rule_code(Comp *c, RuleInfo *r)
{
    r->cond = here(c);
    expr(c, r->node->n1);
    emit(c, OP_COND_END);
    r->body = here(c);
    Comp inner = *c;
    memset(&inner.loops, 0, sizeof inner.loops);
    inner.moves = 0;
    block(&inner, &r->node->l1);
    VEC_FREE(inner.loops);
    emit(c, OP_RULE_END);
}

static void tactic(Comp *c, const Node *n)
{
    TacticInfo info;
    memset(&info, 0, sizeof info);
    info.node = n;
    info.nrules = (int)n->l1.len;
    info.rules = calloc(n->l1.len ? n->l1.len : 1, sizeof(RuleInfo *));
    if (!info.rules) vm_oom(c->vm);
    if (!VEC_PUSH(c->p->tactics, info)) { free(info.rules); vm_oom(c->vm); }
    size_t idx = c->p->tactics.len - 1;
    emit(c, OP_TACTIC); emit(c, (int32_t)idx);
    size_t over = emit_jump(c, OP_JUMP);
    for (size_t i = 0; i < n->l1.len; i++) {
        RuleInfo *r = calloc(1, sizeof *r);
        if (!r) vm_oom(c->vm);
        r->node = n->l1.data[i];
        r->p = c->p;
        if (!VEC_PUSH(c->p->rules, r)) { free(r); vm_oom(c->vm); }
        c->p->tactics.data[idx].rules[i] = r;
        rule_code(c, r);
    }
    patch(c, over, here(c));
}

/* a class: OP_CLASS builds it; the defaults of its fields are compiled right after, jumped over */
static void class_stmt(Comp *c, const Node *n)
{
    ClassInfo info;
    memset(&info, 0, sizeof info);
    info.node = n;
    info.nfields = (int)n->l1.len;
    info.fields = calloc(n->l1.len ? n->l1.len : 1, sizeof(FieldInfo *));
    info.nmethods = (int)n->l2.len;
    info.methods = calloc(n->l2.len ? n->l2.len : 1, sizeof(int));
    if (!info.fields || !info.methods) { free(info.fields); free(info.methods); vm_oom(c->vm); }
    for (size_t i = 0; i < n->l2.len; i++) {
        Proto *p = function(c, n->l2.data[i]);
        size_t idx = 0;
        while (c->vm->protos.data[idx] != p) idx++;
        info.methods[i] = (int)idx;
    }
    for (size_t i = 0; i < n->l1.len; i++) {
        info.fields[i] = calloc(1, sizeof(FieldInfo));
        if (!info.fields[i]) vm_oom(c->vm);
        info.fields[i]->node = n->l1.data[i];
        info.fields[i]->p = c->p;
        const Node *pr = n->l1.data[i]->n2;              /* hp: from 0 to max_hp = … (1.4) */
        if (pr) {
            if (pr->n1) info.fields[i]->lo = function(c, pr->n1);
            if (pr->n2) info.fields[i]->hi = function(c, pr->n2);
        }
    }
    if (!VEC_PUSH(c->p->classes, info)) vm_oom(c->vm);
    size_t idx = c->p->classes.len - 1;
    emit(c, OP_CLASS); emit(c, (int32_t)idx);
    size_t over = emit_jump(c, OP_JUMP);
    for (size_t i = 0; i < n->l1.len; i++) {
        c->p->classes.data[idx].fields[i]->code = here(c);
        expr(c, n->l1.data[i]->n1);
        emit(c, OP_FIELD_END);
    }
    patch(c, over, here(c));
}

static Proto *function(Comp *c, const Node *n)
{
    Proto *p = proto_new(c->vm, sym(c, n->s1));
    p->nparams = (int)n->params.len;
    p->params = calloc(n->params.len ? n->params.len : 1, sizeof(int));
    if (!p->params) vm_oom(c->vm);
    for (size_t i = 0; i < n->params.len; i++) p->params[i] = sym(c, n->params.data[i]);
    if (n->l2.len && n->kind == N_FUNC) {                /* func heal(amount: from 0 to 50) (1.4, D-071) */
        p->pp = calloc(n->params.len, sizeof *p->pp);
        p->pp_lo = calloc(n->params.len, sizeof *p->pp_lo);
        p->pp_hi = calloc(n->params.len, sizeof *p->pp_hi);
        if (!p->pp || !p->pp_lo || !p->pp_hi) vm_oom(c->vm);
        for (size_t i = 0; i < n->params.len && i < n->l2.len; i++) {
            const Node *pr = n->l2.data[i];
            if (!pr) continue;
            p->pp[i] = pr;
            if (pr->n1) p->pp_lo[i] = function(c, pr->n1);
            if (pr->n2) p->pp_hi[i] = function(c, pr->n2);
        }
    }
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
    case N_BETWEEN:                                     /* x from A to B: a test (1.4, D-071) */
        expr(c, n->n1);
        if (n->n2->n1) expr(c, n->n2->n1);
        if (n->n2->n2) expr(c, n->n2->n2);
        emit(c, OP_BETWEEN); emit(c, node_ref(c, n)); emit(c, n->n2->n1 != NULL); emit(c, n->n2->n2 != NULL);
        break;
    case N_GOAL: {                                      /* find … (1.5, D-072): runs inside its own function */
        size_t k = n->l1.len;
        if (n->l2.len) expr(c, n->l2.data[0]);
        else emit(c, OP_NOTHING);
        emit(c, OP_GOAL_BEGIN); emit(c, node_ref(c, n));    /* [limit] -> [found tried limit] */
        size_t *next = calloc(k, sizeof *next), *done = calloc(k, sizeof *done);
        if (!next || !done) vm_oom(c->vm);
        for (size_t i = 0; i < k; i++) {                /* one loop inside another, like nested for each */
            const Node *src = n->l1.data[i];
            if (src->n1->kind == N_RANGE) {
                expr(c, src->n1->n1);
                expr(c, src->n1->n2);
                emit(c, OP_RANGE_INCL); emit(c, node_ref(c, src->n1));
            } else expr(c, src->n1);
            emit(c, OP_FOR_PREP); emit(c, node_ref(c, src->n1));
            next[i] = here(c);
            emit(c, OP_FOR_NEXT); emit(c, sym(c, src->s1)); emit(c, src->has_s2 ? sym(c, src->s2) : -1); emit(c, -1);
            done[i] = here(c) - 1;
            emit(c, node_ref(c, src));
        }
        emit(c, OP_GOAL_TRY); emit(c, (int32_t)k);
        size_t skip = 0;
        if (n->n2) {
            expr(c, n->n2);
            emit(c, OP_COND); emit(c, node_ref(c, n->n2)); emit(c, -1);
            skip = here(c) - 1;
        }
        if (n->n3) expr(c, n->n3);
        expr(c, n->n1);
        emit(c, OP_GOAL_ADD); emit(c, (int32_t)k); emit(c, n->n3 != NULL); emit(c, -1);
        size_t full = here(c) - 1;
        emit(c, OP_JUMP); emit(c, (int32_t)next[k - 1]);
        if (n->n2) patch(c, skip, next[k - 1]);
        for (size_t i = k; i-- > 0;) {
            patch(c, done[i], here(c));
            emit(c, OP_POP);                            /* this loop's iterator */
            if (i) { emit(c, OP_JUMP); emit(c, (int32_t)next[i - 1]); }
        }
        emit(c, OP_GOAL_END); emit(c, node_ref(c, n)); emit(c, 0);
        size_t to_end = emit_jump(c, OP_JUMP);
        patch(c, full, here(c));                        /* enough found: leave every loop at once */
        for (size_t i = 0; i < k; i++) emit(c, OP_POP);
        emit(c, OP_GOAL_END); emit(c, node_ref(c, n)); emit(c, 1);
        patch(c, to_end, here(c));
        free(next);
        free(done);
        break;
    }
    case N_FUNC: {                                      /* func(x): x * 2 — a value, no name (1.4) */
        Proto *p = function(c, n);
        size_t idx = 0;
        while (c->vm->protos.data[idx] != p) idx++;
        emit(c, OP_FUNC); emit(c, (int32_t)idx);
        break;
    }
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
    case N_BNOT:                                        /* ~x (1.4) */
        expr(c, n->n1);
        emit(c, OP_BNOT); emit(c, node_ref(c, n));
        break;
    case N_DEG: {                                       /* 90°: a number written with ° costs nothing */
        if (n->n1->kind == N_NUM) {
            Value v = number_const(c, n->n1);
            double d;
            if ((v.tag == V_INT || v.tag == V_FLOAT) && num_to_double(v, &d) && isfinite(d)) {
                emit(c, OP_CONST); emit(c, const_ref(c, v_float(d / 180.0 * QUEEN_PI)));
                break;
            }
        }
        expr(c, n->n1);                                 /* anything else: converted while running */
        emit(c, OP_DEGREES); emit(c, node_ref(c, n));
        break;
    }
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
    case N_DEREF:
        expr(c, n->n1);
        emit(c, OP_DEREF); emit(c, node_ref(c, n));
        break;
    case N_POINTER: {
        const Node *pl = n->n1;
        if (pl->kind == N_NAME) {
            emit(c, OP_PTR_VAR); emit(c, sym(c, pl->s1)); emit(c, node_ref(c, pl));
        } else if (pl->kind == N_INDEX) {
            expr(c, pl->n1);
            expr(c, pl->n2);
            emit(c, OP_PTR_ITEM); emit(c, node_ref(c, pl));
        } else {
            expr(c, pl->n1);
            emit(c, OP_PTR_FIELD); emit(c, node_ref(c, pl));
        }
        break;
    }
    case N_CALL:
        expr(c, n->n1);
        for (size_t i = 0; i < n->l1.len; i++) expr(c, n->l1.data[i]);
        emit(c, OP_CALL); emit(c, (int32_t)n->l1.len); emit(c, node_ref(c, n));
        break;
    case N_ASK:
        if (n->n1) expr(c, n->n1);
        emit(c, OP_ASK); emit(c, n->n1 != NULL);
        break;
    case N_SELF:
        emit(c, OP_SELF);
        break;
    case N_SUPER:
        emit(c, OP_SUPER); emit(c, node_ref(c, n));
        break;
    case N_IS:
        expr(c, n->n1);
        expr(c, n->n2);
        emit(c, OP_IS); emit(c, node_ref(c, n));
        break;
    default:
        emit(c, OP_NOTHING);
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
