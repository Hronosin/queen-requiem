/* The canonical text form of a parse tree — byte-for-byte the same as queen_requiem/astdump.py. */
#include <stdio.h>
#include <stdlib.h>

#include "bigint.h"
#include "front.h"
#include "numfmt.h"

static const char *const KIND_NAMES[N_KIND_COUNT] = {
    "Let", "Assign", "ExprStmt", "If", "While", "For", "Repeat", "Func", "Return", "Break", "Continue",
    "Say", "Inspect", "Use", "Plan", "Move", "Resign", "Need", "When", "Tactic", "Switch", "Class", "Field",
    "Num", "Str", "Interp", "Name", "Const", "List", "Dict", "Bin", "Logic", "Not", "Neg", "In", "Is",
    "Index", "Attr", "Call", "Ask", "Self", "Super", "Deg", "Pointer", "Deref", "CDecl", "CParam", "Redo", "CStruct",
    "CConst", "CValue", "CVersion", "CMark", "BNot", "Choose", "Arm", "Unpack", "Range", "Between",
};

static void text(StrBuf *o, Str s)
{
    sb_append_char(o, '"');
    for (size_t i = 0; i < s.n; i++) {
        char c = s.s[i];
        if (c == '\\') sb_append_cstr(o, "\\\\");
        else if (c == '"') sb_append_cstr(o, "\\\"");
        else if (c == '\n') sb_append_cstr(o, "\\n");
        else if (c == '\t') sb_append_cstr(o, "\\t");
        else sb_append_char(o, c);
    }
    sb_append_char(o, '"');
}

static void dump_node(StrBuf *o, const Node *n);

static void field(StrBuf *o, const char *name) { sb_append_char(o, ' '); sb_append_cstr(o, name); sb_append_char(o, '='); }

static void opt_node(StrBuf *o, const Node *n) { if (n) dump_node(o, n); else sb_append_cstr(o, "nil"); }

static void list(StrBuf *o, const NodeList *l)
{
    if (!l->present) { sb_append_cstr(o, "nil"); return; }
    sb_append_char(o, '[');
    for (size_t i = 0; i < l->len; i++) {
        if (i) sb_append_char(o, ' ');
        dump_node(o, l->data[i]);
    }
    sb_append_char(o, ']');
}

static void number(StrBuf *o, const Node *n)
{
    if (n->is_float) {                                   /* Python: repr(float(txt)) */
        double d = strtod(n->s1.s, NULL);
        fmt_double_repr(d, o);
        return;
    }
    BigInt b;                                            /* Python: str(int(txt)) */
    bi_init(&b);
    bool bad;
    if (bi_from_dec(&b, n->s1.s, n->s1.n, &bad)) bi_to_dec(&b, o);
    else sb_append(o, n->s1.s, n->s1.n);
    bi_free(&b);
}

static void dump_node(StrBuf *o, const Node *n)
{
    char head[96];
    snprintf(head, sizeof head, "(%s @%d:%d+%d", KIND_NAMES[n->kind], n->line, n->col, n->length);
    sb_append_cstr(o, head);
    switch (n->kind) {
    case N_LET:
        field(o, "name"); text(o, n->s1); field(o, "value"); dump_node(o, n->n1);
        if (n->flag) { field(o, "const"); sb_append_cstr(o, "true"); }       /* 1.4 */
        break;
    case N_ASSIGN: field(o, "target"); dump_node(o, n->n1); field(o, "op"); text(o, n->s1);
        field(o, "value"); dump_node(o, n->n2); break;
    case N_EXPRSTMT: field(o, "expr"); dump_node(o, n->n1); break;
    case N_IF: field(o, "cond"); dump_node(o, n->n1); field(o, "body"); list(o, &n->l1);
        field(o, "orelse"); list(o, &n->l2); break;
    case N_WHILE: field(o, "cond"); dump_node(o, n->n1); field(o, "body"); list(o, &n->l1); break;
    case N_FOR: field(o, "var"); text(o, n->s1); field(o, "var2");
        if (n->has_s2) text(o, n->s2); else sb_append_cstr(o, "nil");
        field(o, "iterable"); dump_node(o, n->n1); field(o, "body"); list(o, &n->l1); break;
    case N_REPEAT: field(o, "count"); dump_node(o, n->n1); field(o, "body"); list(o, &n->l1); break;
    case N_FUNC:
        field(o, "name"); text(o, n->s1); field(o, "params"); sb_append_char(o, '[');
        for (size_t i = 0; i < n->params.len; i++) { if (i) sb_append_char(o, ' '); text(o, n->params.data[i]); }
        sb_append_char(o, ']'); field(o, "body"); list(o, &n->l1); break;
    case N_RETURN: field(o, "value"); opt_node(o, n->n1); break;
    case N_BREAK: case N_CONTINUE: case N_SELF: break;
    case N_SAY: field(o, "args"); list(o, &n->l1); break;
    case N_INSPECT: field(o, "expr"); dump_node(o, n->n1); break;
    case N_USE:
        if (n->cval != USE_PLAIN) {                  /* 1.2: as KIND use "NAME" [named X] */
            static const char *const KINDS[] = {"", "file", "module", "library"};
            field(o, "kind"); sb_append_cstr(o, KINDS[n->cval]);
        }
        field(o, "name"); text(o, n->s1);
        if (n->has_s2) { field(o, "named"); text(o, n->s2); }
        if (n->n1) { field(o, "version"); text(o, n->n1->s1); }
        if (n->cval == USE_LIBRARY) { field(o, "functions"); list(o, &n->l1); }
        break;
    case N_CDECL:                                    /* 1.2: double cos(double x) */
        field(o, "name"); text(o, n->s1);
        field(o, "result"); text(o, n->s2);
        field(o, "params"); list(o, &n->l1);
        if (n->l2.len) { field(o, "marks"); list(o, &n->l2); }
        break;
    case N_CPARAM: field(o, "type"); text(o, n->s2); field(o, "name"); text(o, n->s1); break;
    case N_REDO: field(o, "libraries"); list(o, &n->l2); field(o, "declarations"); list(o, &n->l1); break;
    case N_CSTRUCT: field(o, "name"); text(o, n->s1); field(o, "fields"); list(o, &n->l1); break;
    case N_CCONST: field(o, "name"); text(o, n->s1); field(o, "value"); dump_node(o, n->n1);
        if (n->l2.len) { field(o, "marks"); list(o, &n->l2); }
        break;
    case N_CVERSION: field(o, "name"); text(o, n->s1); if (n->has_s2) { field(o, "after"); text(o, n->s2); } break;
    case N_CMARK: field(o, n->flag ? "gone" : "since"); text(o, n->s1); break;
    case N_CVALUE: field(o, "struct"); text(o, n->s2); field(o, "values"); list(o, &n->l1); break;
    case N_PLAN: field(o, "name"); text(o, n->s1); field(o, "moves"); list(o, &n->l1);
        field(o, "fallback"); list(o, &n->l2); break;
    case N_MOVE: field(o, "body"); list(o, &n->l1); break;
    case N_RESIGN: field(o, "reason"); opt_node(o, n->n1); break;
    case N_NEED: field(o, "cond"); dump_node(o, n->n1); field(o, "cond_text"); text(o, n->s2); break;
    case N_WHEN: field(o, "cond"); dump_node(o, n->n1); field(o, "cond_text"); text(o, n->s2);
        field(o, "body"); list(o, &n->l1); break;
    case N_TACTIC: field(o, "name"); text(o, n->s1); field(o, "rules"); list(o, &n->l1); break;
    case N_SWITCH: field(o, "name"); text(o, n->s1); field(o, "on"); sb_append_cstr(o, n->flag ? "true" : "false");
        field(o, "name_tok_node"); dump_node(o, n->n1); break;
    case N_CLASS: field(o, "name"); text(o, n->s1); field(o, "parent");
        if (n->has_s2) text(o, n->s2); else sb_append_cstr(o, "nil");
        field(o, "parent_node"); opt_node(o, n->n1); field(o, "fields"); list(o, &n->l1);
        field(o, "methods"); list(o, &n->l2); break;
    case N_FIELD: field(o, "name"); text(o, n->s1); field(o, "value"); dump_node(o, n->n1); break;
    case N_NUM: field(o, "value"); number(o, n); break;
    case N_STR: field(o, "value"); text(o, n->s1); if (n->n1) { field(o, "version"); text(o, n->n1->s1); } break;
    case N_INTERP:
        field(o, "parts"); sb_append_char(o, '[');
        for (size_t i = 0; i < n->l1.len; i++) {
            if (i) sb_append_char(o, ' ');
            if (n->l1.data[i]) dump_node(o, n->l1.data[i]);
            else text(o, n->texts[i]);
        }
        sb_append_char(o, ']'); break;
    case N_NAME: field(o, "name"); text(o, n->s1); break;
    case N_CONST: field(o, "value"); sb_append_cstr(o, n->cval == 1 ? "true" : n->cval == 2 ? "false" : "nil"); break;
    case N_LIST: field(o, "items"); list(o, &n->l1); break;
    case N_DICT:
        field(o, "pairs"); sb_append_char(o, '[');
        for (size_t i = 0; i < n->l1.len; i++) {
            if (i) sb_append_char(o, ' ');
            sb_append_char(o, '(');
            dump_node(o, n->l2.data[i]);
            sb_append_char(o, ' ');
            dump_node(o, n->l1.data[i]);
            sb_append_char(o, ')');
        }
        sb_append_char(o, ']'); break;
    case N_BIN: case N_LOGIC: field(o, "op"); text(o, n->s1); field(o, "left"); dump_node(o, n->n1);
        field(o, "right"); dump_node(o, n->n2); break;
    case N_UNPACK: {                                    /* let a, b = … / a, b = … (1.4) */
        static const char *const KINDS[] = {"let", "const", "assign"};
        field(o, "kind"); sb_append_char(o, '"'); sb_append_cstr(o, KINDS[n->cval]); sb_append_char(o, '"');
        field(o, "targets"); list(o, &n->l1); field(o, "value"); dump_node(o, n->n1);
        break;
    }
    case N_RANGE:                                       /* from … to … (1.4, D-071); flag: clamp */
        if (n->n1) { field(o, "from"); dump_node(o, n->n1); }
        if (n->n2) { field(o, "to"); dump_node(o, n->n2); }
        if (n->flag) { field(o, "clamp"); sb_append_cstr(o, "true"); }
        break;
    case N_BETWEEN: field(o, "value"); dump_node(o, n->n1); field(o, "range"); dump_node(o, n->n2); break;
    case N_GOAL:
        field(o, "first"); sb_append_cstr(o, n->flag ? "true" : "false");
        field(o, "pick"); dump_node(o, n->n1); field(o, "sources"); list(o, &n->l1);
        field(o, "where"); dump_node(o, n->n2); field(o, "by"); dump_node(o, n->n3); field(o, "limit"); list(o, &n->l2);
        break;
    case N_CHOOSE: field(o, "subject"); dump_node(o, n->n1); field(o, "arms"); list(o, &n->l1); break;
    case N_ARM: {
        static const char *const KINDS[] = {"values", "is", "if", "else"};
        field(o, "kind"); sb_append_char(o, '"'); sb_append_cstr(o, KINDS[n->cval]); sb_append_char(o, '"');
        if (n->cval == 0) { field(o, "values"); list(o, &n->l2); }
        if (n->cval == 1 || n->cval == 2) { field(o, "test"); dump_node(o, n->n1); }
        field(o, "body"); list(o, &n->l1);
        break;
    }
    case N_NOT: case N_NEG: case N_BNOT: case N_DEG: case N_DEREF: field(o, "expr"); dump_node(o, n->n1); break;
    case N_POINTER: field(o, "place"); dump_node(o, n->n1); break;
    case N_IN: field(o, "negate"); sb_append_cstr(o, n->flag ? "true" : "false"); field(o, "left");
        dump_node(o, n->n1); field(o, "right"); dump_node(o, n->n2); break;
    case N_IS: field(o, "left"); dump_node(o, n->n1); field(o, "right"); dump_node(o, n->n2); break;
    case N_INDEX: field(o, "obj"); dump_node(o, n->n1); field(o, "index"); dump_node(o, n->n2); break;
    case N_ATTR: field(o, "obj"); dump_node(o, n->n1); field(o, "name"); text(o, n->s1); break;
    case N_CALL: field(o, "callee"); dump_node(o, n->n1); field(o, "args"); list(o, &n->l1); break;
    case N_ASK: field(o, "prompt"); opt_node(o, n->n1); break;
    case N_SUPER: field(o, "name"); text(o, n->s1); break;
    case N_KIND_COUNT: break;
    }
    sb_append_char(o, ')');
}

void dump_program(StrBuf *out, const NodeList *body)
{
    for (size_t i = 0; i < body->len; i++) {
        if (i) sb_append_char(out, '\n');
        dump_node(out, body->data[i]);
    }
}
