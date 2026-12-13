/* Parser — a function-by-function port of queen_requiem/parser.py.
 *
 * Node slots per kind (the order astdump prints them in is in astdump.c):
 *   Let: s1=name n1=value            Assign: n1=target s1=op n2=value     ExprStmt: n1=expr
 *   If: n1=cond l1=body l2=orelse    While: n1=cond l1=body               For: s1=var s2=var2 n1=iterable l1=body
 *   Repeat: n1=count l1=body         Func: s1=name params l1=body         Return: n1=value
 *   Say: l1=args                     Inspect: n1=expr                     Use: s1=name
 *   Plan: s1=name l1=moves l2=fallback   Move: l1=body                    Resign: n1=reason   Need: n1=cond s2=cond_text
 *   When: n1=cond s2=cond_text l1=body   Tactic: s1=name l1=rules         Switch: s1=name flag=on n1=name_tok_node
 *   Class: s1=name s2=parent n1=parent_node l1=fields l2=methods          Field: s1=name n1=value
 *   Num: s1=digits is_float          Str: s1=value                        Interp: l1=parts (NULL = texts[i])
 *   Name: s1=name                    Const: cval                          List: l1=items
 *   Dict: l2=keys l1=values          Bin/Logic: s1=op n1=left n2=right    Not/Neg: n1=expr
 *   In: flag=negate n1=left n2=right  Is: n1=left n2=right Index: n1=obj n2=index               Attr: n1=obj s1=name
 *   Call: n1=callee l1=args          Ask: n1=prompt                       Super: s1=name
 */
#include <stdio.h>
#include <string.h>

#include "front.h"
#include "unicode.h"

typedef struct {
    FrontCtx *ctx;
    TokenList *toks;
    size_t pos;
    int func_depth, loop_depth, move_depth;
    bool in_method, in_rule;
    NodeList *structs;              /* a .redo file's structs so far: C types can name them (D-056) */
    Str defining;                   /* the struct being described: by value it can't hold itself */
} Parser;

static Node *statement(Parser *p);
static Node *expression(Parser *p);
static Node *postfix(Parser *p);
static Node *unary(Parser *p);
static Node *bit_or(Parser *p);
static NodeList block(Parser *p, bool loop);
static Node *range_of(Parser *p, bool promise);

/* ---------- helpers ---------- */

static Token *peek(Parser *p, size_t k)
{
    size_t i = p->pos + k;
    if (i >= p->toks->len) i = p->toks->len - 1;
    return &p->toks->data[i];
}

static Token *next(Parser *p) { Token *t = peek(p, 0); p->pos++; return t; }

static bool is_kw(Parser *p, const char *v, size_t k) { Token *t = peek(p, k); return t->kind == T_KW && str_eq(t->value, v); }
static bool is_op(Parser *p, const char *v, size_t k) { Token *t = peek(p, k); return t->kind == T_OP && str_eq(t->value, v); }
static bool is_end_kind(TokKind k) { return k == T_NEWLINE || k == T_EOF || k == T_DEDENT; }
static bool at_end(Parser *p) { return is_end_kind(peek(p, 0)->kind); }

static _Noreturn void fail(Parser *p, const char *key, Token *t)
{
    raise_error(p->ctx, key, t->line, t->col, t->raw_chars ? t->raw_chars : 1);
}

static void param(Parser *p, const char *name, Str value) { err_param_str(p->ctx, name, value); }

/* the code of tokens start..pos as written: spaces between tokens on a line kept, a line break = one space */
static Str source_text(Parser *p, size_t start)
{
    StrBuf text;
    sb_init(&text);
    for (size_t i = start; i < p->pos; i++) {
        Token *t = &p->toks->data[i];
        if (i > start) {
            Token *prev = &p->toks->data[i - 1];
            if (t->line == prev->line) {
                int gap = t->col - (prev->col + prev->raw_chars);
                for (int k = 0; k < gap; k++) sb_append_char(&text, ' ');
            } else {
                sb_append_char(&text, ' ');
            }
        }
        sb_append(&text, t->raw.s, t->raw.n);
    }
    Str r = str_dup(p->ctx->arena, sb_cstr(&text), text.len);
    sb_free(&text);
    return r;
}

/* name.lower() == word (Python's full lowercasing; a character that lowercases into several never matches) */
static bool lower_is(Str name, const char *word)
{
    StrBuf low;
    sb_init(&low);
    bool ok = true;
    for (size_t i = 0; i < name.n && ok;) {
        uint32_t cp;
        int k = utf8_decode(name.s + i, name.n - i, &cp);
        if (k <= 0) { ok = false; break; }
        uint32_t lc = u_lower(cp);
        if (lc == U_LOWER_MULTI) { ok = false; break; }
        char b[4];
        sb_append(&low, b, (size_t)utf8_encode(lc, b));
        i += (size_t)k;
    }
    ok = ok && low.len == strlen(word) && memcmp(sb_cstr(&low), word, low.len) == 0;
    sb_free(&low);
    return ok;
}

static Node *node(Parser *p, NodeKind kind, Token *t)
{
    Node *n = arena_alloc(p->ctx->arena, sizeof *n);
    n->kind = kind;
    n->file = p->ctx->file;
    n->line = t->line;
    n->col = t->col;
    n->length = t->raw_chars > 1 ? t->raw_chars : 1;
    return n;
}

static void list_push(Parser *p, NodeList *l, Node *n) { l->present = true; AVEC_PUSH(p->ctx->arena, *l, n); }

static Token *expect_name(Parser *p, const char *key, const char *pname, Str pvalue)
{
    Token *t = peek(p, 0);
    if (t->kind == T_KW) {
        param(p, "word", t->raw);
        const char *const VALUES[] = {"true", "false", "nothing"};
        for (int i = 0; i < 3 && !g_level_1_0; i++)      /* да, нет, ничего are values already (D-060) */
            if (str_eq(t->value, VALUES[i])) {
                const char *shown = maps_word_for(VALUES[i], g_display);
                param(p, "shown", (Str){shown, strlen(shown)});
                bool same = t->raw.n == strlen(shown) && !memcmp(t->raw.s, shown, t->raw.n);
                fail(p, same ? "value_not_name_same" : "value_not_name", t);
            }
        fail(p, "kw_not_value", t);
    }
    if (t->kind != T_NAME) { if (pname) param(p, pname, pvalue); fail(p, key, t); }
    return next(p);
}

static Token *expect_close(Parser *p, const char *ch)
{
    if (!is_op(p, ch, 0)) { err_param(p->ctx, "ch", ch); fail(p, "expected_close", peek(p, 0)); }
    return next(p);
}

/* ---------- program and blocks ---------- */

NodeList parse_program(FrontCtx *ctx, TokenList *toks)
{
    Parser P = {ctx, toks, 0, 0, 0, 0, false, false, NULL, {"", 0}};
    Parser *p = &P;
    NodeList body = {0};
    body.present = true;
    while (peek(p, 0)->kind != T_EOF) {
        Token *t = peek(p, 0);
        if (t->kind == T_NEWLINE) { next(p); continue; }
        if (t->kind == T_INDENT) fail(p, "unexpected_indent", t);
        list_push(p, &body, statement(p));
    }
    return body;
}

static NodeList block(Parser *p, bool loop)
{
    if (!is_op(p, ":", 0)) fail(p, "missing_colon", peek(p, 0));
    next(p);
    if (loop) p->loop_depth++;
    NodeList body = {0};
    body.present = true;
    if (peek(p, 0)->kind != T_NEWLINE) {                 /* inline: if x: say 1 */
        list_push(p, &body, statement(p));
        if (loop) p->loop_depth--;
        return body;
    }
    next(p);
    if (peek(p, 0)->kind != T_INDENT) fail(p, "expected_block", peek(p, 0));
    next(p);
    while (peek(p, 0)->kind != T_DEDENT && peek(p, 0)->kind != T_EOF) {
        if (peek(p, 0)->kind == T_NEWLINE) { next(p); continue; }
        if (peek(p, 0)->kind == T_INDENT) fail(p, "unexpected_indent", peek(p, 0));
        list_push(p, &body, statement(p));
    }
    if (peek(p, 0)->kind == T_DEDENT) next(p);
    if (loop) p->loop_depth--;
    return body;
}

static void end_statement(Parser *p)
{
    Token *t = peek(p, 0);
    if (t->kind == T_NEWLINE) next(p);
    else if (t->kind != T_EOF && t->kind != T_DEDENT) { param(p, "got", t->raw); fail(p, "extra_stuff", t); }
}

/* ---------- statements ---------- */

/* `1,5` — a decimal comma, Russian style: QUEEN writes 1.5, and two numbers are `1, 5` (1.4) */
static void decimal_comma(Parser *p, const Node *a, const Token *comma)
{
    Token *b = peek(p, 0);
    if (a->kind != N_NUM || a->is_float || b->kind != T_NUM || b->is_float) return;
    if (comma->line != a->line || comma->col != a->col + a->length || b->line != comma->line || b->col != comma->col + 1)
        return;
    for (int k = 0; k < 2; k++) {                       /* "1,5" and "1.5" */
        StrBuf t;
        sb_init(&t);
        sb_append(&t, a->s1.s, a->s1.n);
        sb_append_char(&t, k ? '.' : ',');
        sb_append(&t, b->raw.s, b->raw.n);
        param(p, k ? "fixed" : "text", str_dup(p->ctx->arena, t.data, t.len));
        sb_free(&t);
    }
    param(p, "a", a->s1);
    param(p, "b", b->raw);
    fail(p, "decimal_comma", peek(p, 0));
}

/* the value(s) after `=` or `return`: one expression, or several made into a list (1.4: let a, b = 1, 2) */
static Node *values(Parser *p, bool many)
{
    Node *first = expression(p);
    if (!is_op(p, ",", 0) || g_level_1_0) return first;
    Token *comma = peek(p, 0);
    if (!many) {                                       /* let x = 1, 2: one name for several values */
        next(p);
        decimal_comma(p, first, comma);
        fail(p, "one_name_many_values", comma);
    }
    Node *n = node(p, N_LIST, comma);
    n->line = first->line;
    n->col = first->col;
    list_push(p, &n->l1, first);
    while (is_op(p, ",", 0)) {
        Token *c = next(p);
        decimal_comma(p, n->l1.data[n->l1.len - 1], c);
        list_push(p, &n->l1, expression(p));
    }
    return n;
}

static Node *if_statement(Parser *p);
static Node *func_statement(Parser *p);
static Node *class_statement(Parser *p);
static Node *when_statement(Parser *p);
static Node *tactic_statement(Parser *p);
static Node *plan_statement(Parser *p);
static Node *choose_statement(Parser *p);
static Node *simple_statement(Parser *p);
static Node *use_statement(Parser *p);
static void c_block(Parser *p, Node *n, Token *kw);
static Node *string_node(Parser *p, Token *tok);
static NodeList expr_list(Parser *p);

static Node *statement(Parser *p)
{
    Token *tok = peek(p, 0);
    Node *n;
    if (tok->kind == T_KW) {
        Str v = tok->value;
        if (str_eq(v, "if")) return if_statement(p);
        if (str_eq(v, "while")) {
            next(p);
            n = node(p, N_WHILE, tok);
            n->n1 = expression(p);
            n->l1 = block(p, true);
            return n;
        }
        if (str_eq(v, "for")) {
            next(p);
            n = node(p, N_FOR, tok);
            n->s1 = expect_name(p, "for_needs_name", "kw", tok->raw)->value;
            if (is_op(p, ",", 0)) {
                next(p);
                n->s2 = expect_name(p, "for_needs_name", "kw", tok->raw)->value;
                n->has_s2 = true;
            }
            if (is_kw(p, "from", 0) && !n->has_s2) {     /* for each i from 1 to 10 (1.4, D-071) */
                Token *from = peek(p, 0);
                n->n1 = range_of(p, false);
                if (!n->n1->n1 || !n->n1->n2) { param(p, "kw", tok->raw); fail(p, "for_range_edges", from); }
                n->l1 = block(p, true);
                return n;
            }
            if (!is_kw(p, "in", 0)) fail(p, "for_needs_in", peek(p, 0));
            next(p);
            n->n1 = expression(p);
            n->l1 = block(p, true);
            return n;
        }
        if (str_eq(v, "repeat")) {
            next(p);
            n = node(p, N_REPEAT, tok);
            n->n1 = expression(p);
            if (is_kw(p, "times", 0)) next(p);
            n->l1 = block(p, true);
            return n;
        }
        if (str_eq(v, "func")) return func_statement(p);
        if (str_eq(v, "plan")) return plan_statement(p);
        if (str_eq(v, "when")) return when_statement(p);
        if (str_eq(v, "class")) return class_statement(p);
        if (str_eq(v, "tactic")) return tactic_statement(p);
        if (str_eq(v, "choose")) return choose_statement(p);
        if (str_eq(v, "else")) { param(p, "kw", tok->raw); fail(p, "else_without_if", tok); }
        if (str_eq(v, "move")) { param(p, "kw", tok->raw); fail(p, "move_outside_plan", tok); }

        if (str_eq(v, "let") || str_eq(v, "const")) {        /* const NAME = ...: 1.4, D-067 (flag) */
            bool fixed = str_eq(v, "const");
            next(p);
            Token *name = expect_name(p, fixed ? "const_needs_name" : "let_needs_name", "kw", tok->raw);
            NodeList names = {0};
            Node *promise = NULL;
            if (!fixed && is_op(p, ":", 0) && !g_level_1_0) {   /* let hp: from 0 to 100 = … (1.4, D-071) */
                next(p);
                promise = range_of(p, true);
            }
            if (!promise && is_op(p, ",", 0) && !g_level_1_0) {    /* let x, y = …: several names at once (1.4) */
                Node *first = node(p, N_NAME, name);
                first->s1 = name->value;
                list_push(p, &names, first);
                while (is_op(p, ",", 0)) {
                    next(p);
                    Token *more = expect_name(p, fixed ? "const_needs_name" : "let_needs_name", "kw", tok->raw);
                    Node *m = node(p, N_NAME, more);
                    m->s1 = more->value;
                    list_push(p, &names, m);
                }
            }
            if (!is_op(p, "=", 0)) { param(p, "name", name->value); fail(p, fixed ? "const_needs_eq" : "let_needs_eq", peek(p, 0)); }
            next(p);
            if (names.len) {
                n = node(p, N_UNPACK, tok);
                n->cval = fixed ? 1 : 0;
                n->l1 = names;
                n->n1 = values(p, true);
            } else {
                n = node(p, N_LET, tok);
                n->s1 = name->value;
                n->flag = fixed;
                n->n1 = values(p, false);
                n->n2 = promise;
            }
        } else if (str_eq(v, "return")) {
            if (p->func_depth == 0) { param(p, "kw", tok->raw); fail(p, p->in_rule ? "flow_in_rule" : "return_outside", tok); }
            next(p);
            n = node(p, N_RETURN, tok);
            n->n1 = at_end(p) ? NULL : values(p, true);   /* return x, y: a list of them (1.4) */
        } else if (str_eq(v, "break") || str_eq(v, "continue")) {
            bool brk = str_eq(v, "break");
            if (p->loop_depth == 0) {
                param(p, "kw", tok->raw);
                fail(p, p->in_rule ? "flow_in_rule" : brk ? "break_outside" : "continue_outside", tok);
            }
            next(p);
            n = node(p, brk ? N_BREAK : N_CONTINUE, tok);
        } else if (str_eq(v, "resign")) {
            if (p->move_depth == 0 && (p->in_rule || g_level_1_0)) {   /* since 1.3 anywhere but a rule (D-064) */
                param(p, "kw", tok->raw);
                fail(p, p->in_rule ? "flow_in_rule" : "resign_outside", tok);
            }
            next(p);
            n = node(p, N_RESIGN, tok);
            n->n1 = at_end(p) ? NULL : expression(p);
        } else if (str_eq(v, "need")) {
            if (p->move_depth == 0 && (p->in_rule || g_level_1_0)) {
                param(p, "kw", tok->raw);
                fail(p, p->in_rule ? "flow_in_rule" : "need_outside", tok);
            }
            next(p);
            size_t start = p->pos;
            n = node(p, N_NEED, tok);
            n->n1 = expression(p);
            n->s2 = source_text(p, start);
            n->has_s2 = true;
        } else if (str_eq(v, "enable") || str_eq(v, "disable")) {
            next(p);
            Token *name = expect_name(p, "switch_needs_name", "kw", tok->raw);
            n = node(p, N_SWITCH, tok);
            n->s1 = name->value;
            n->flag = str_eq(v, "enable");
            n->n1 = node(p, N_NAME, name);
            n->n1->s1 = name->value;
        } else if (str_eq(v, "say")) {
            next(p);
            n = node(p, N_SAY, tok);
            if (at_end(p)) n->l1.present = true;
            else n->l1 = expr_list(p);
        } else if (str_eq(v, "inspect")) {
            next(p);
            n = node(p, N_INSPECT, tok);
            n->n1 = expression(p);
        } else if (str_eq(v, "use")) {
            next(p);
            Token *name = expect_name(p, "use_needs_name", "kw", tok->raw);
            n = node(p, N_USE, tok);
            n->s1 = name->value;
        } else if (use_kind_of(v)) {
            n = use_statement(p);
            if (n->cval == USE_LIBRARY && !n->flag) return n;     /* its block ended the statement */
        } else {
            n = simple_statement(p);
        }
    } else {
        if (!g_level_1_0 && tok->kind == T_NAME && peek(p, 1)->kind == T_NAME && is_kw(p, "use", 2)) {   /* as WHAT use ... */
            Token *kind = peek(p, 1);
            StrBuf kinds;
            sb_init(&kinds);
            for (int i = 0; i < USE_KIND_COUNT; i++) {
                if (i) sb_append_cstr(&kinds, ", ");
                sb_append_cstr(&kinds, maps_word_for(USE_KINDS[i], g_display));
            }
            param(p, "kind", kind->raw);
            err_param(p->ctx, "kinds", sb_cstr(&kinds));
            sb_free(&kinds);
            fail(p, "use_kind_unknown", kind);
        }
        n = simple_statement(p);
    }
    end_statement(p);
    return n;
}

/* as file use "enemies.qn" [named foes]  |  as module use files  |  as library use "libm.so.6" [named m] */
static Node *use_statement(Parser *p)
{
    Token *tok = next(p);
    Node *n = node(p, N_USE, tok);
    n->cval = use_kind_of(tok->value);
    bool module = n->cval == USE_MODULE;
    if (module) {
        n->s1 = expect_name(p, "use_needs_name", "kw", tok->raw)->value;
    } else {
        Token *t = peek(p, 0);
        if (t->kind != T_STR) { param(p, "kw", tok->raw); fail(p, "use_needs_text", t); }
        next(p);
        Node *text = string_node(p, t);
        if (text->kind != N_STR) fail(p, "use_text_plain", t);
        if (!text->s1.n) { param(p, "kw", tok->raw); fail(p, "use_needs_text", t); }
        n->s1 = text->s1;
    }
    if (n->cval == USE_LIBRARY)
        n->flag = (n->s1.n > 5 && !memcmp(n->s1.s + n->s1.n - 5, ".redo", 5))  /* a .redo file says it all, */
                  || package_file(n->s1);                                     /* and so does what comes with QUEEN */
    for (;;) {                                           /* named X, version "5.5": either order, once each */
        if (is_kw(p, "named", 0) && !n->has_s2) {
            Token *nt = next(p);
            if (module) { param(p, "kw", nt->raw); fail(p, "use_module_named", nt); }
            n->s2 = expect_name(p, "named_needs_name", "kw", nt->raw)->value;
            n->has_s2 = true;
        } else if (is_kw(p, "version", 0) && !n->n1) {
            Token *vt = next(p);
            if (n->cval != USE_LIBRARY || !n->flag) {    /* only a .redo file knows its versions */
                param(p, "kw", vt->raw);
                param(p, "what", tok->raw);
                fail(p, n->cval == USE_LIBRARY ? "use_version_block" : "use_version_where", vt);
            }
            Token *t = peek(p, 0);
            if (t->kind != T_STR) { param(p, "kw", vt->raw); fail(p, "version_needs_text", t); }
            next(p);
            Node *text = string_node(p, t);
            if (text->kind != N_STR) fail(p, "use_text_plain", t);
            if (!text->s1.n) { param(p, "kw", vt->raw); fail(p, "version_needs_text", t); }
            n->n1 = text;
        } else break;
    }
    if (n->cval == USE_LIBRARY) {
        if (!n->flag) c_block(p, n, tok);
        else if (is_op(p, ":", 0)) { param(p, "name", n->s1); fail(p, "redo_no_block", peek(p, 0)); }
    }
    return n;
}

/* ---------- the C block of `as library use`: prototypes as in a C header (D-055) ---------- */

static bool word_is(Str w, const char *const *list, size_t n)
{
    for (size_t i = 0; i < n; i++) if (str_eq(w, list[i])) return true;
    return false;
}

static const char *const C_QUALS[] = {"const", "volatile", "restrict", "__restrict", "__restrict__", "extern",
                                      "static", "inline"};
static const struct { const char *name; int base; } C_TYPEDEFS[] = {
    {"int8_t", CT_SCHAR}, {"uint8_t", CT_UCHAR}, {"int16_t", CT_SHORT}, {"uint16_t", CT_USHORT},
    {"int32_t", CT_INT}, {"uint32_t", CT_UINT}, {"int64_t", CT_LLONG}, {"uint64_t", CT_ULLONG},
    {"size_t", CT_ULONG}, {"ssize_t", CT_LONG}, {"ptrdiff_t", CT_LONG}, {"intptr_t", CT_LONG},
    {"uintptr_t", CT_ULONG}, {"intmax_t", CT_LLONG}, {"uintmax_t", CT_ULLONG}, {"off_t", CT_LONG},
    {"time_t", CT_LONG}, {"wchar_t", CT_INT}, {"char16_t", CT_USHORT}, {"char32_t", CT_UINT},
    {"bool", CT_BOOL}, {"_Bool", CT_BOOL},
};

/* T a[] / T[] is T *a: one more star; what it points at is const when the type began with const */
static int array_of(int t, Str spelled)
{
    bool c = CT_STARS(t) == 0 && spelled.n > 6 && !memcmp(spelled.s, "const ", 6);
    return ((t & ~CT_CONST) + CT_MAKE(0, 1)) | (c ? CT_CONST : 0);
}

/* the stars after a C type; whether what the last one points at is const (const char *, int *const *…) */
static int c_stars(Parser *p, StrBuf *spelled, bool seg_const, bool *pointee_const)
{
    int stars = 0;
    *pointee_const = false;
    while (is_op(p, "*", 0) || is_op(p, "**", 0)) {
        bool two = is_op(p, "**", 0);
        stars += two ? 2 : 1;
        *pointee_const = two ? false : seg_const;
        seg_const = false;
        bool glued = spelled->len && spelled->data[spelled->len - 1] == '*';
        sb_append_cstr(spelled, two ? (glued ? "**" : " **") : (glued ? "*" : " *"));
        next(p);
        while (peek(p, 0)->kind == T_NAME && word_is(peek(p, 0)->raw, C_QUALS, sizeof C_QUALS / sizeof C_QUALS[0])) {
            if (str_eq(peek(p, 0)->raw, "const")) { seg_const = true; sb_append_cstr(spelled, " const"); }
            next(p);                                  /* char *const p */
        }
    }
    return stars;
}

/* a C type: words, then stars. The name after it (of a function or a parameter) is left for the caller. */
static int c_type(Parser *p, StrBuf *spelled)
{
    enum { K_VOID, K_CHAR, K_SHORT, K_INT, K_LONG, K_FLOAT, K_DOUBLE, K_SIGNED, K_UNSIGNED, K_N };
    static const char *const SPEC[K_N] = {"void", "char", "short", "int", "long", "float", "double", "signed",
                                          "unsigned"};
    int count[K_N] = {0};
    bool specs = false;
    int named = -1;                                   /* a typedef or struct name instead of the words */
    bool base_const = false, pointee_const;
    Token *named_tok = NULL, *first = peek(p, 0);
    for (;;) {
        Token *t = peek(p, 0);
        if (t->kind != T_NAME) break;
        Str w = t->raw;
        if (word_is(w, C_QUALS, sizeof C_QUALS / sizeof C_QUALS[0])) {
            if (str_eq(w, "const")) { sb_append_cstr(spelled, "const "); base_const = true; }
            next(p);
            continue;
        }
        int k = 0;
        while (k < K_N && !str_eq(w, SPEC[k])) k++;
        if (p->structs && !specs && named < 0) {                 /* a struct of this .redo file */
            Str sname = w;
            if (str_eq(w, "struct") && peek(p, 1)->kind == T_NAME) sname = peek(p, 1)->raw;
            long found = -1;
            for (size_t q = 0; q < p->structs->len; q++)
                if (p->structs->data[q]->s1.n == sname.n && !memcmp(p->structs->data[q]->s1.s, sname.s, sname.n))
                    found = (long)q;
            if (found < 0 && p->defining.n && str_eq(sname, "") == false && sname.n == p->defining.n
                && !memcmp(sname.s, p->defining.s, sname.n))
                found = (long)p->structs->len;               /* itself: it gets the next number */
            if (found >= 0) {
                if (str_eq(w, "struct")) { sb_append_cstr(spelled, "struct "); next(p); }
                sb_append(spelled, sname.s, sname.n);
                next(p);
                while (peek(p, 0)->kind == T_NAME && str_eq(peek(p, 0)->raw, "const")) {   /* Vector2 const * */
                    base_const = true;
                    next(p);
                }
                int stars = c_stars(p, spelled, base_const, &pointee_const);
                return CT_MAKE_STRUCT((int)found, stars) | (pointee_const ? CT_CONST : 0);
            }
            if ((str_eq(w, "text") || str_eq(w, "текст")) && !specs) {   /* text = const char * */
                sb_append_cstr(spelled, "const char *");
                next(p);
                return CT_MAKE(CT_CHAR, 1) | CT_CONST;
            }
        }
        if (k < K_N) {
            if (named >= 0) break;
            count[k]++;
            specs = true;
        } else {
            if (specs || named >= 0) break;          /* the name of the function or parameter */
            named_tok = t;
            if (str_eq(w, "struct") || str_eq(w, "union") || str_eq(w, "enum")) {
                named = str_eq(w, "enum") ? CT_INT : CT_OTHER;     /* an enum is an int */
                sb_append(spelled, w.s, w.n);
                sb_append_char(spelled, ' ');
                next(p);
                t = peek(p, 0);
                if (t->kind != T_NAME) break;
                w = t->raw;
            } else {
                named = CT_OTHER;
                for (size_t i = 0; i < sizeof C_TYPEDEFS / sizeof C_TYPEDEFS[0]; i++)
                    if (str_eq(w, C_TYPEDEFS[i].name)) named = C_TYPEDEFS[i].base;
            }
        }
        sb_append(spelled, w.s, w.n);
        sb_append_char(spelled, ' ');
        next(p);
    }
    if (!specs && named < 0) {
        sb_free(spelled);                             /* a mistake jumps out: nothing may stay allocated */
        param(p, "got", first->raw);
        fail(p, "c_type_missing", first);
    }
    int base = named;
    if (base < 0) {
        bool u = count[K_UNSIGNED] > 0;
        if (count[K_VOID]) base = CT_VOID;
        else if (count[K_FLOAT]) base = CT_FLOAT;
        else if (count[K_DOUBLE]) {
            if (count[K_LONG]) {
                sb_free(spelled);
                param(p, "type", (Str){"long double", 11});
                fail(p, "c_type_unsupported", first);
            }
            base = CT_DOUBLE;
        } else if (count[K_CHAR]) base = u ? CT_UCHAR : count[K_SIGNED] ? CT_SCHAR : CT_CHAR;
        else if (count[K_SHORT]) base = u ? CT_USHORT : CT_SHORT;
        else if (count[K_LONG] >= 2) base = u ? CT_ULLONG : CT_LLONG;
        else if (count[K_LONG]) base = u ? CT_ULONG : CT_LONG;
        else base = u ? CT_UINT : CT_INT;
    }
    while (spelled->len && spelled->data[spelled->len - 1] == ' ') spelled->len--;
    int stars = c_stars(p, spelled, base_const, &pointee_const);
    while (spelled->len && spelled->data[spelled->len - 1] == ' ') spelled->len--;
    if (base == CT_OTHER && stars == 0 && named_tok && is_op(p, "(", 0)) {   /* cos(double x): no result type */
        sb_free(spelled);
        param(p, "got", named_tok->raw);
        fail(p, "c_type_missing", named_tok);
    }
    if (base == CT_OTHER && stars == 0) {             /* a struct by value, or a typedef C keeps to itself */
        Token *t = named_tok ? named_tok : first;
        Str shown = str_dup(p->ctx->arena, spelled->data ? spelled->data : "", spelled->len);
        sb_free(spelled);
        param(p, "type", shown);
        fail(p, "c_type_unknown", t);
    }
    return CT_MAKE(base, stars) | (pointee_const ? CT_CONST : 0);
}

static Str spelled_str(Parser *p, StrBuf *b)
{
    Str r = str_dup(p->ctx->arena, b->data ? b->data : "", b->len);
    sb_free(b);
    return r;
}

/* double frexp(double x, int *exp);  — one line, the ; at the end is optional */
static Node *c_decl(Parser *p)
{
    Token *first = peek(p, 0);
    Node *d = node(p, N_CDECL, first);
    StrBuf sp;
    sb_init(&sp);
    d->cval = c_type(p, &sp);
    d->s2 = spelled_str(p, &sp);
    Token *name = peek(p, 0);
    if (name->kind != T_NAME && name->kind != T_KW) { param(p, "got", name->raw); fail(p, "c_needs_name", name); }
    next(p);
    d->s1 = name->raw;
    if (!is_op(p, "(", 0)) { param(p, "name", d->s1); fail(p, "c_needs_parens", peek(p, 0)); }
    next(p);
    d->l1.present = true;
    if (peek(p, 0)->kind == T_NAME && str_eq(peek(p, 0)->raw, "void") && is_op(p, ")", 1)) next(p);
    else if (!is_op(p, ")", 0)) for (;;) {
        Token *pt = peek(p, 0);
        if (is_op(p, "...", 0)) { param(p, "name", d->s1); fail(p, "c_varargs", pt); }
        Node *pn = node(p, N_CPARAM, pt);
        StrBuf ps;
        sb_init(&ps);
        pn->cval = c_type(p, &ps);
        pn->s2 = spelled_str(p, &ps);
        if (is_op(p, "(", 0)) { param(p, "name", d->s1); fail(p, "c_callback", pt); }
        Token *pname = peek(p, 0);
        if (pname->kind == T_NAME || pname->kind == T_KW) { pn->s1 = pname->raw; next(p); }
        else pn->s1 = (Str){"", 0};
        while (is_op(p, "[", 0)) {                    /* int a[] is int *a */
            while (!is_op(p, "]", 0) && peek(p, 0)->kind != T_EOF) next(p);
            next(p);
            pn->cval = array_of(pn->cval, pn->s2);
            char *more = arena_alloc(p->ctx->arena, pn->s2.n + 3);
            memcpy(more, pn->s2.s, pn->s2.n);
            size_t k = pn->s2.n;
            if (k && more[k - 1] != '*') more[k++] = ' ';
            more[k++] = '*';
            pn->s2 = (Str){more, k};
        }
        pn->length = (int)pn->s2.n;
        if (pn->cval == CT_MAKE(CT_VOID, 0)) { param(p, "name", d->s1); fail(p, "c_void_param", pt); }
        list_push(p, &d->l1, pn);
        if (!is_op(p, ",", 0)) break;
        next(p);
        if (is_op(p, ")", 0)) { param(p, "got", peek(p, 0)->raw); fail(p, "c_type_missing", peek(p, 0)); }
    }
    if (!is_op(p, ")", 0)) { param(p, "got", peek(p, 0)->raw); fail(p, "c_needs_close", peek(p, 0)); }
    next(p);
    if (is_op(p, ";", 0)) next(p);
    end_statement(p);
    return d;
}

static void c_block(Parser *p, Node *n, Token *kw)
{
    if (!is_op(p, ":", 0)) { param(p, "name", n->s1); fail(p, "library_needs_block", peek(p, 0)); }
    next(p);
    if (peek(p, 0)->kind != T_NEWLINE) { param(p, "name", n->s1); fail(p, "library_needs_block", peek(p, 0)); }
    next(p);
    if (peek(p, 0)->kind != T_INDENT) { param(p, "name", n->s1); fail(p, "library_needs_block", peek(p, 0)); }
    next(p);
    (void)kw;
    n->l1.present = true;
    while (peek(p, 0)->kind != T_DEDENT && peek(p, 0)->kind != T_EOF) {
        if (peek(p, 0)->kind == T_NEWLINE) { next(p); continue; }
        if (peek(p, 0)->kind == T_INDENT) fail(p, "unexpected_indent", peek(p, 0));
        Node *d = c_decl(p);
        for (size_t i = 0; i < n->l1.len; i++)
            if (n->l1.data[i]->s1.n == d->s1.n && !memcmp(n->l1.data[i]->s1.s, d->s1.s, d->s1.n)) {
                param(p, "name", d->s1);
                err_param_int(p->ctx, "first", n->l1.data[i]->line);
                raise_error(p->ctx, "c_twice", d->line, d->col, (int)d->s2.n);
            }
        list_push(p, &n->l1, d);
    }
    if (peek(p, 0)->kind == T_DEDENT) next(p);
}

static Node *if_statement(Parser *p)
{
    Token *tok = next(p);
    Node *n = node(p, N_IF, tok);
    n->n1 = expression(p);
    n->l1 = block(p, false);
    if (is_kw(p, "else", 0)) {
        next(p);
        if (is_kw(p, "if", 0)) { NodeList l = {0}; list_push(p, &l, if_statement(p)); n->l2 = l; }
        else n->l2 = block(p, false);
    }
    return n;
}

static Node *func_statement(Parser *p)
{
    Token *tok = next(p);
    Token *name = expect_name(p, "func_needs_name", "kw", tok->raw);
    if (!is_op(p, "(", 0)) { param(p, "name", name->value); fail(p, "func_needs_paren", peek(p, 0)); }
    next(p);
    Node *n = node(p, N_FUNC, tok);
    n->s1 = name->value;
    if (!is_op(p, ")", 0)) {
        NodeList promises = {0};
        bool any = false;
        for (;;) {
            AVEC_PUSH(p->ctx->arena, n->params, expect_name(p, "param_needs_name", NULL, (Str){0})->value);
            Node *pr = NULL;
            if (is_op(p, ":", 0) && !g_level_1_0) {     /* amount: from 0 to 50 (1.4, D-071) */
                next(p);
                pr = range_of(p, true);
                any = true;
            }
            list_push(p, &promises, pr);
            if (is_op(p, ",", 0)) { next(p); continue; }
            break;
        }
        if (any) n->l2 = promises;
    }
    expect_close(p, ")");
    p->func_depth++;
    int saved_loop = p->loop_depth, saved_move = p->move_depth;
    bool saved_rule = p->in_rule;
    p->loop_depth = 0;
    p->move_depth = 0;
    p->in_rule = false;
    n->l1 = block(p, false);
    p->func_depth--;
    p->loop_depth = saved_loop;
    p->move_depth = saved_move;
    p->in_rule = saved_rule;
    return n;
}

/* an edge of a promise: a function without a name over the promise's scope, worked out at every check */
static Node *edge_func(Parser *p, Node *e, Token *tok)
{
    Node *f = node(p, N_FUNC, tok);
    f->flag = true;
    f->s1 = str_cstr("");
    Node *ret = node(p, N_RETURN, tok);
    ret->n1 = e;
    NodeList l = {0};
    list_push(p, &l, ret);
    f->l1 = l;
    return f;
}

/* from A to B, or only one of them (1.4, D-071). The edges sit above the comparisons, so `= 100` after a
 * promise is not swallowed. promise: the edges become live functions, and `clamp` may follow. s1/s2: their text */
static Node *range_of(Parser *p, bool promise)
{
    Token *tok = peek(p, 0);
    Node *r = node(p, N_RANGE, tok);
    if (is_kw(p, "from", 0)) {
        Token *k = next(p);
        size_t start = p->pos;
        if (at_end(p) || is_op(p, ":", 0) || is_op(p, "=", 0)) { param(p, "kw", k->raw); fail(p, "range_edge_missing", peek(p, 0)); }
        Node *e = bit_or(p);
        r->s1 = source_text(p, start);
        r->n1 = promise ? edge_func(p, e, k) : e;
    }
    if (is_kw(p, "to", 0)) {
        Token *k = next(p);
        size_t start = p->pos;
        if (at_end(p) || is_op(p, ":", 0) || is_op(p, "=", 0)) { param(p, "kw", k->raw); fail(p, "range_edge_missing", peek(p, 0)); }
        Node *e = bit_or(p);
        r->s2 = source_text(p, start);
        r->has_s2 = true;
        r->n2 = promise ? edge_func(p, e, k) : e;
    }
    if (!r->n1 && !r->n2) fail(p, "range_needs_edges", tok);
    if (promise && is_kw(p, "clamped", 0)) { next(p); r->flag = true; }
    return r;
}

/* choose x: — one of several ways, the first that fits (1.4, D-069). Arms: values (a, b:), `is Class:`, `if cond:`,
 * `else:` (last). cval of an arm: 0 values (in l2), 1 is, 2 if (test in n1), 3 else; its body in l1. */
static Node *choose_statement(Parser *p)
{
    Token *tok = next(p);
    size_t start = p->pos;
    Node *n = node(p, N_CHOOSE, tok);
    n->n1 = expression(p);
    n->s2 = source_text(p, start);
    n->has_s2 = true;
    if (!is_op(p, ":", 0)) fail(p, "missing_colon", peek(p, 0));
    next(p);
    if (peek(p, 0)->kind != T_NEWLINE) { param(p, "kw", tok->raw); fail(p, "choose_empty", peek(p, 0)); }
    next(p);
    if (peek(p, 0)->kind != T_INDENT) { param(p, "kw", tok->raw); fail(p, "choose_empty", peek(p, 0)); }
    next(p);
    NodeList arms = {0};
    Token *else_tok = NULL;
    while (peek(p, 0)->kind != T_DEDENT && peek(p, 0)->kind != T_EOF) {
        if (peek(p, 0)->kind == T_NEWLINE) { next(p); continue; }
        if (peek(p, 0)->kind == T_INDENT) fail(p, "unexpected_indent", peek(p, 0));
        Token *at = peek(p, 0);
        if (else_tok) { param(p, "kw", tok->raw); param(p, "else", else_tok->raw); fail(p, "choose_after_else", at); }
        Node *arm = node(p, N_ARM, at);
        if (is_kw(p, "else", 0)) { next(p); arm->cval = 3; else_tok = at; }
        else if (is_kw(p, "if", 0)) { next(p); arm->cval = 2; arm->n1 = expression(p); }
        else if (is_kw(p, "is", 0)) { next(p); arm->cval = 1; arm->n1 = expression(p); }
        else {
            NodeList vals = {0};
            for (;;) {
                list_push(p, &vals, expression(p));
                if (is_op(p, ",", 0)) { next(p); continue; }
                break;
            }
            arm->l2 = vals;
        }
        arm->l1 = block(p, false);
        list_push(p, &arms, arm);
    }
    if (peek(p, 0)->kind == T_DEDENT) next(p);
    n->l1 = arms;
    return n;
}

static Node *class_statement(Parser *p)
{
    Token *tok = next(p);
    Token *name = expect_name(p, "class_needs_name", "kw", tok->raw);
    Node *n = node(p, N_CLASS, tok);
    n->s1 = name->value;
    if (is_op(p, "(", 0)) {
        next(p);
        Token *pt = expect_name(p, "class_parent_needs_name", NULL, (Str){0});
        n->s2 = pt->value;
        n->has_s2 = true;
        n->n1 = node(p, N_NAME, pt);
        n->n1->s1 = pt->value;
        expect_close(p, ")");
    }
    if (!is_op(p, ":", 0)) fail(p, "missing_colon", peek(p, 0));
    next(p);
    if (peek(p, 0)->kind != T_NEWLINE || peek(p, 1)->kind != T_INDENT) fail(p, "class_needs_block", peek(p, 0));
    next(p);
    next(p);
    n->l1.present = n->l2.present = true;
    struct { Str *data; size_t len, cap; } seen = {0};
    while (peek(p, 0)->kind != T_DEDENT && peek(p, 0)->kind != T_EOF) {
        Token *t = peek(p, 0);
        if (t->kind == T_NEWLINE) { next(p); continue; }
        Str member;
        Token *mtok;
        if (is_kw(p, "func", 0)) {
            bool saved = p->in_method;
            p->in_method = true;
            Node *m = func_statement(p);
            p->in_method = saved;
            member = m->s1;
            mtok = t;
            list_push(p, &n->l2, m);
        } else if (is_kw(p, "let", 0) || (t->kind == T_NAME && (is_op(p, "=", 1) || (is_op(p, ":", 1) && !g_level_1_0)))) {
            if (is_kw(p, "let", 0)) next(p);
            mtok = expect_name(p, "field_needs_name", NULL, (Str){0});
            Node *promise = NULL;
            if (is_op(p, ":", 0) && !g_level_1_0) {     /* hp: from 0 to max_hp = 100 (1.4, D-071) */
                next(p);
                promise = range_of(p, true);
            }
            if (!is_op(p, "=", 0)) { param(p, "name", mtok->value); fail(p, "let_needs_eq", peek(p, 0)); }
            next(p);
            Node *f = node(p, N_FIELD, mtok);
            f->s1 = mtok->value;
            f->n1 = expression(p);
            f->n2 = promise;
            end_statement(p);
            member = mtok->value;
            list_push(p, &n->l1, f);
        } else {
            param(p, "got", t->raw.n ? t->raw : str_cstr("?"));
            fail(p, "class_bad_line", t);
        }
        for (size_t i = 0; i < seen.len; i++) {
            if (str_same(seen.data[i], member)) {
                param(p, "name", member);
                param(p, "cls", name->value);
                fail(p, "class_clash", mtok);
            }
        }
        AVEC_PUSH(p->ctx->arena, seen, member);
    }
    if (peek(p, 0)->kind == T_DEDENT) next(p);
    return n;
}

static Node *when_statement(Parser *p)
{
    Token *tok = next(p);
    size_t start = p->pos;
    Node *n = node(p, N_WHEN, tok);
    n->n1 = expression(p);
    n->s2 = source_text(p, start);
    n->has_s2 = true;
    int sf = p->func_depth, sl = p->loop_depth, sm = p->move_depth;
    bool sr = p->in_rule;
    p->func_depth = p->loop_depth = p->move_depth = 0;
    p->in_rule = true;
    n->l1 = block(p, false);
    p->func_depth = sf;
    p->loop_depth = sl;
    p->move_depth = sm;
    p->in_rule = sr;
    return n;
}

static Node *tactic_statement(Parser *p)
{
    Token *tok = next(p);
    Token *name = expect_name(p, "tactic_needs_name", "kw", tok->raw);
    if (!is_op(p, ":", 0)) fail(p, "missing_colon", peek(p, 0));
    next(p);
    if (peek(p, 0)->kind != T_NEWLINE) fail(p, "tactic_needs_block", peek(p, 0));
    next(p);
    if (peek(p, 0)->kind != T_INDENT) fail(p, "tactic_needs_block", peek(p, 0));
    next(p);
    Node *n = node(p, N_TACTIC, tok);
    n->s1 = name->value;
    n->l1.present = true;
    while (peek(p, 0)->kind != T_DEDENT && peek(p, 0)->kind != T_EOF) {
        Token *t = peek(p, 0);
        if (t->kind == T_NEWLINE) { next(p); continue; }
        if (!is_kw(p, "when", 0)) { param(p, "got", t->raw.n ? t->raw : str_cstr("?")); fail(p, "tactic_bad_line", t); }
        list_push(p, &n->l1, when_statement(p));
    }
    if (peek(p, 0)->kind == T_DEDENT) next(p);
    if (n->l1.len == 0) { param(p, "name", name->value); fail(p, "tactic_needs_rule", tok); }
    return n;
}

static Node *plan_statement(Parser *p)
{
    Token *tok = next(p);
    Token *name = expect_name(p, "plan_needs_name", "kw", tok->raw);
    if (!is_op(p, ":", 0)) fail(p, "missing_colon", peek(p, 0));
    next(p);
    if (peek(p, 0)->kind != T_NEWLINE) fail(p, "plan_needs_block", peek(p, 0));
    next(p);
    if (peek(p, 0)->kind != T_INDENT) fail(p, "plan_needs_block", peek(p, 0));
    next(p);
    Node *n = node(p, N_PLAN, tok);
    n->s1 = name->value;
    n->l1.present = true;
    while (peek(p, 0)->kind != T_DEDENT && peek(p, 0)->kind != T_EOF) {
        Token *t = peek(p, 0);
        if (t->kind == T_NEWLINE) { next(p); continue; }
        if (n->l2.present) fail(p, "else_not_last", t);
        if (is_kw(p, "move", 0)) {
            next(p);
            p->move_depth++;
            Node *m = node(p, N_MOVE, t);
            m->l1 = block(p, false);
            p->move_depth--;
            list_push(p, &n->l1, m);
        } else if (is_kw(p, "else", 0)) {
            next(p);
            n->l2 = block(p, false);
        } else if (t->kind == T_NAME && (lower_is(t->value, "fail") || lower_is(t->value, "провал")) && is_op(p, ":", 1)) {
            param(p, "got", t->raw);                  /* the 0.7 spelling (D-039) */
            fail(p, "plan_fail_renamed", t);
        } else {
            param(p, "got", t->raw.n ? t->raw : str_cstr("?"));
            fail(p, "plan_bad_line", t);
        }
    }
    if (peek(p, 0)->kind == T_DEDENT) next(p);
    if (n->l1.len == 0) { param(p, "name", name->value); fail(p, "plan_needs_move", tok); }
    return n;
}

static Node *simple_statement(Parser *p)
{
    size_t start = p->pos;
    Token *tok = peek(p, 0);
    bool deref = is_op(p, "*", 0) && !g_level_1_0;
    if (tok->kind == T_NAME || is_kw(p, "self", 0) || deref) {              /* possible assignment target */
        Node *target = deref ? unary(p) : postfix(p);
        Token *op = peek(p, 0);
        if (op->kind == T_OP && (str_eq(op->value, "=") || str_eq(op->value, "+=") || str_eq(op->value, "-=") ||
                                 str_eq(op->value, "*=") || str_eq(op->value, "/=") || str_eq(op->value, "|=") ||
                                 str_eq(op->value, "&=") || str_eq(op->value, "<<=") || str_eq(op->value, ">>="))) {
            next(p);
            if (target->kind != N_NAME && target->kind != N_INDEX && target->kind != N_ATTR && target->kind != N_DEREF)
                fail(p, "bad_target", tok);
            Node *n = node(p, N_ASSIGN, tok);
            n->n1 = target;
            n->s1 = op->value;
            n->n2 = values(p, false);
            return n;
        }
        if (is_op(p, ",", 0) && !g_level_1_0 && (target->kind == N_NAME || target->kind == N_INDEX ||
                                                  target->kind == N_ATTR || target->kind == N_DEREF)) {
            /* a, b = b, a: several targets at once (1.4) — only if `=` follows them; else it's an expression */
            NodeList targets = {0};
            list_push(p, &targets, target);
            bool ok = true;
            while (ok && is_op(p, ",", 0)) {
                next(p);
                Token *t = peek(p, 0);
                if (!(t->kind == T_NAME || is_kw(p, "self", 0) || is_op(p, "*", 0))) { ok = false; break; }
                Node *more = is_op(p, "*", 0) ? unary(p) : postfix(p);
                if (more->kind != N_NAME && more->kind != N_INDEX && more->kind != N_ATTR && more->kind != N_DEREF) ok = false;
                else list_push(p, &targets, more);
            }
            Token *eq = peek(p, 0);
            if (ok && eq->kind == T_OP && str_eq(eq->value, "=")) {
                next(p);
                Node *n = node(p, N_UNPACK, tok);
                n->cval = 2;
                n->l1 = targets;
                n->n1 = values(p, true);
                return n;
            }
            if (ok && eq->kind == T_OP && eq->value.n >= 2 && eq->value.s[eq->value.n - 1] == '=' &&
                !str_eq(eq->value, "==") && !str_eq(eq->value, "!=") && !str_eq(eq->value, "<=") && !str_eq(eq->value, ">=")) {
                param(p, "op", eq->value);
                fail(p, "multi_assign_op", eq);
            }
        }
        p->pos = start;
    }
    Node *n = node(p, N_EXPRSTMT, tok);
    n->n1 = expression(p);
    return n;
}

/* ---------- expressions ---------- */

static NodeList expr_list(Parser *p)
{
    NodeList l = {0};
    list_push(p, &l, expression(p));
    while (is_op(p, ",", 0)) { next(p); list_push(p, &l, expression(p)); }
    return l;
}

static Node *bin(Parser *p, NodeKind kind, Token *tok, Str op, Node *left, Node *right)
{
    Node *n = node(p, kind, tok);
    n->s1 = op;
    n->n1 = left;
    n->n2 = right;
    return n;
}

static Node *and_expr(Parser *p);
static Node *not_expr(Parser *p);
static Node *comparison(Parser *p);
static Node *bit_or(Parser *p);
static Node *additive(Parser *p);
static Node *term(Parser *p);
static Node *power(Parser *p);
static Node *primary(Parser *p);

static Node *expression(Parser *p)
{
    Node *left = and_expr(p);
    while (is_kw(p, "or", 0)) {
        Token *t = next(p);
        Node *right = and_expr(p);
        left = bin(p, N_LOGIC, t, str_cstr("or"), left, right);
    }
    return left;
}

static Node *and_expr(Parser *p)
{
    Node *left = not_expr(p);
    while (is_kw(p, "and", 0)) {
        Token *t = next(p);
        Node *right = not_expr(p);
        left = bin(p, N_LOGIC, t, str_cstr("and"), left, right);
    }
    return left;
}

static Node *not_expr(Parser *p)
{
    if (is_kw(p, "not", 0)) {
        Token *t = next(p);
        Node *n = node(p, N_NOT, t);
        n->n1 = not_expr(p);
        return n;
    }
    return comparison(p);
}

static Node *comparison(Parser *p)
{
    Node *left = bit_or(p);
    if (is_kw(p, "from", 0) || is_kw(p, "to", 0)) {     /* x from 0 to 100: a test, both edges in (1.4, D-071) */
        Token *t = peek(p, 0);
        Node *n = node(p, N_BETWEEN, t);
        n->n1 = left;
        n->n2 = range_of(p, false);
        return n;
    }
    for (;;) {
        Token *t = peek(p, 0);
        if (t->kind == T_OP && (str_eq(t->value, "==") || str_eq(t->value, "=") || str_eq(t->value, "!=") ||
                                str_eq(t->value, "<") || str_eq(t->value, ">") || str_eq(t->value, "<=") ||
                                str_eq(t->value, ">="))) {
            next(p);
            Str op = str_eq(t->value, "=") ? str_cstr("==") : t->value;   /* '=' inside a condition means "equals" */
            Node *right = bit_or(p);
            left = bin(p, N_BIN, t, op, left, right);
        } else if (is_kw(p, "in", 0)) {
            next(p);
            Node *right = bit_or(p);
            Node *n = bin(p, N_IN, t, (Str){0}, left, right);
            n->flag = false;
            left = n;
        } else if (is_kw(p, "is", 0)) {
            next(p);
            Node *right = bit_or(p);
            left = bin(p, N_IS, t, (Str){0}, left, right);
        } else if (is_kw(p, "not", 0) && is_kw(p, "in", 1)) {
            next(p);
            next(p);
            Node *right = bit_or(p);
            Node *n = bin(p, N_IN, t, (Str){0}, left, right);
            n->flag = true;
            left = n;
        } else {
            return left;
        }
    }
}

/* bits (1.4), above the comparisons — unlike C, `flags & MASK == 0` means (flags & MASK) == 0:
 * | < ~ < & < << >> < + - */
static Node *bit_and(Parser *p);
static Node *bit_xor(Parser *p);
static Node *shift(Parser *p);

static Node *bit_or(Parser *p)
{
    Node *left = bit_xor(p);
    while (is_op(p, "|", 0)) {
        Token *t = next(p);
        Node *right = bit_xor(p);
        left = bin(p, N_BIN, t, t->value, left, right);
    }
    return left;
}

static Node *bit_xor(Parser *p)
{
    Node *left = bit_and(p);
    while (is_op(p, "~", 0)) {
        Token *t = next(p);
        Node *right = bit_and(p);
        left = bin(p, N_BIN, t, t->value, left, right);
    }
    return left;
}

static Node *bit_and(Parser *p)
{
    Node *left = shift(p);
    while (is_op(p, "&", 0)) {
        Token *t = next(p);
        Node *right = shift(p);
        left = bin(p, N_BIN, t, t->value, left, right);
    }
    return left;
}

static Node *shift(Parser *p)
{
    Node *left = additive(p);
    while (is_op(p, "<<", 0) || is_op(p, ">>", 0)) {
        Token *t = next(p);
        Node *right = additive(p);
        left = bin(p, N_BIN, t, t->value, left, right);
    }
    return left;
}

static Node *additive(Parser *p)
{
    Node *left = term(p);
    while (is_op(p, "+", 0) || is_op(p, "-", 0)) {
        Token *t = next(p);
        Node *right = term(p);
        left = bin(p, N_BIN, t, t->value, left, right);
    }
    return left;
}

static Node *term(Parser *p)
{
    Node *left = unary(p);
    while (is_op(p, "*", 0) || is_op(p, "/", 0) || is_op(p, "%", 0) || is_kw(p, "div", 0)) {
        Token *t = next(p);
        Node *right = unary(p);
        left = bin(p, N_BIN, t, t->value, left, right);
    }
    return left;
}

static Node *unary(Parser *p)
{
    if (is_op(p, "-", 0)) {
        Token *t = next(p);
        Node *n = node(p, N_NEG, t);
        n->n1 = unary(p);
        return n;
    }
    if (is_op(p, "~", 0)) {                             /* ~x: the bits flipped (1.4) */
        Token *t = next(p);
        Node *n = node(p, N_BNOT, t);
        n->n1 = unary(p);
        return n;
    }
    if (is_op(p, "*", 0) && !g_level_1_0) {             /* *p — what the pointer points at (D-050) */
        Token *t = next(p);
        Node *n = node(p, N_DEREF, t);
        n->n1 = unary(p);
        return n;
    }
    if (is_kw(p, "pointer", 0)) {                       /* pointer to x: a variable, an item or a field */
        Token *t = next(p);
        Node *n = node(p, N_POINTER, t);
        n->n1 = postfix(p);
        if (n->n1->kind != N_NAME && n->n1->kind != N_INDEX && n->n1->kind != N_ATTR) fail(p, "pointer_needs_place", t);
        return n;
    }
    return power(p);
}

static Node *power(Parser *p)
{
    Node *base = postfix(p);
    if (is_op(p, "**", 0)) {
        Token *t = next(p);
        Node *right = unary(p);
        return bin(p, N_BIN, t, str_cstr("**"), base, right);
    }
    return base;
}

static Node *postfix(Parser *p)
{
    Node *n = primary(p);
    for (;;) {
        if (is_op(p, "(", 0)) {
            Token *t = next(p);
            Node *c = node(p, N_CALL, t);
            c->n1 = n;
            if (is_op(p, ")", 0)) c->l1.present = true;
            else c->l1 = expr_list(p);
            expect_close(p, ")");
            n = c;
        } else if (is_op(p, "[", 0)) {
            Token *t = next(p);
            Node *ix = node(p, N_INDEX, t);
            ix->n1 = n;
            ix->n2 = expression(p);
            expect_close(p, "]");
            n = ix;
        } else if (is_op(p, "°", 0)) {                  /* 90° — degrees, turned into radians */
            Token *t = next(p);
            Node *d = node(p, N_DEG, t);
            d->n1 = n;
            n = d;
        } else if (is_op(p, ".", 0)) {
            next(p);
            Token *name = peek(p, 0);
            if (name->kind == T_KW) { param(p, "word", name->raw); fail(p, "dot_keyword", name); }
            if (name->kind != T_NAME) fail(p, "dot_needs_name", name);
            next(p);
            Node *a = node(p, N_ATTR, name);
            a->n1 = n;
            a->s1 = name->value;
            n = a;
        } else {
            return n;
        }
    }
}

static Node *string_node(Parser *p, Token *tok);
static Node *dict_literal(Parser *p);

/* func(x, y): expression — a function without a name, its body one expression (1.4, D-068) */
static Node *unnamed_func(Parser *p)
{
    Token *tok = next(p);
    next(p);                                            /* ( */
    Node *n = node(p, N_FUNC, tok);
    n->flag = true;
    n->s1 = str_cstr("");                             /* the empty name: no variable has it */
    if (!is_op(p, ")", 0)) {
        for (;;) {
            AVEC_PUSH(p->ctx->arena, n->params, expect_name(p, "param_needs_name", NULL, (Str){0})->value);
            if (is_op(p, ",", 0)) { next(p); continue; }
            break;
        }
    }
    expect_close(p, ")");
    if (!is_op(p, ":", 0)) { param(p, "kw", tok->raw); fail(p, "unnamed_func_colon", peek(p, 0)); }
    next(p);
    if (peek(p, 0)->kind == T_NEWLINE || peek(p, 0)->kind == T_EOF) {
        param(p, "kw", tok->raw);
        fail(p, "unnamed_func_body", peek(p, 0));
    }
    int sf = p->func_depth, sl = p->loop_depth, sm = p->move_depth;
    bool sr = p->in_rule;
    p->func_depth = 1;
    p->loop_depth = p->move_depth = 0;
    p->in_rule = false;
    Node *body = expression(p);
    p->func_depth = sf;
    p->loop_depth = sl;
    p->move_depth = sm;
    p->in_rule = sr;
    Node *ret = node(p, N_RETURN, tok);
    ret->n1 = body;
    NodeList l = {0};
    list_push(p, &l, ret);
    n->l1 = l;
    return n;
}

/* a name that is QUEEN's word only in its place (1.5): find / where / by / first are names everywhere else, so
 * nobody's `first` or `where` breaks; the maps give their spellings (canon: the English word) */
static bool is_word(Parser *p, const char *canon, size_t k)
{
    Token *t = peek(p, k);
    if (t->kind != T_NAME) return false;
    const char *c = maps_alias_canon(t->value.s, t->value.n);
    return c && !strcmp(c, canon);
}

/* find … : a goal starts with `find` and then a name, [ or { — `find(t, "a")` stays the text function */
static bool goal_starts(Parser *p)
{
    if (g_level_1_0 || !is_word(p, "find", 0)) return false;
    Token *t = peek(p, 1);
    return t->kind == T_NAME || (t->kind == T_OP && (str_eq(t->value, "[") || str_eq(t->value, "{")));
}

static bool source_follows(Parser *p, size_t k)       /* NAME in … / NAME from … / NAME to … / NAME, NAME in … */
{
    return peek(p, k)->kind == T_NAME && (is_kw(p, "in", k + 1) || is_kw(p, "from", k + 1) || is_kw(p, "to", k + 1) ||
                                          is_op(p, ",", k + 1));
}

/* find [first] [what for each] sources [where cond] [by key] [first N] (1.5, D-072). A goal is a function
 * without a name, called at once: its names are its own, and a path to death says `find`.
 * N_GOAL: l1 sources (N_FOR: s1/s2 names, n1 list or N_RANGE), n1 what to take, n2 where, n3 by (text in s2),
 * l2 how many (first N), flag: `first` at the start — one thing, not a list; s1: the goal's text */
static Node *goal(Parser *p)
{
    size_t start = p->pos;
    Token *tok = next(p);
    Node *g = node(p, N_GOAL, tok);
    if (is_word(p, "first", 0) && !(is_kw(p, "in", 1) || is_kw(p, "from", 1) || is_kw(p, "to", 1) ||
                                    is_kw(p, "for", 1) || is_op(p, ",", 1) || is_op(p, ".", 1))) {
        next(p);
        g->flag = true;
    }
    if (!source_follows(p, 0)) {                        /* find h.name for each h in heroes */
        g->n1 = expression(p);
        if (!is_kw(p, "for", 0)) { param(p, "word", tok->raw); fail(p, "goal_needs_for", peek(p, 0)); }
        next(p);
    }
    size_t names = 0;
    for (;;) {
        Token *nt = peek(p, 0);
        if (nt->kind != T_NAME) { param(p, "word", tok->raw); fail(p, "goal_needs_name", nt); }
        next(p);
        Node *src = node(p, N_FOR, nt);
        src->s1 = nt->value;
        names++;
        if (is_op(p, ",", 0) && peek(p, 1)->kind == T_NAME && (is_kw(p, "from", 2) || is_kw(p, "to", 2))) {
            param(p, "a", nt->raw);
            param(p, "b", peek(p, 1)->raw);
            fail(p, "goal_range_one_name", peek(p, 1));
        }
        if (is_op(p, ",", 0) && peek(p, 1)->kind == T_NAME && is_kw(p, "in", 2)) {   /* k, v in a dictionary */
            next(p);
            src->s2 = next(p)->value;
            src->has_s2 = true;
            names++;
        }
        if (is_kw(p, "in", 0)) {
            next(p);
            if (at_end(p)) { param(p, "name", nt->raw); fail(p, "goal_needs_in", peek(p, 0)); }
            src->n1 = bit_or(p);
        } else if (is_kw(p, "from", 0) || is_kw(p, "to", 0)) {
            src->n1 = range_of(p, false);
            if (!src->n1->n1 || !src->n1->n2) { param(p, "kw", nt->raw); fail(p, "for_range_edges", peek(p, 0)); }
        } else {
            param(p, "name", nt->raw);
            fail(p, "goal_needs_in", peek(p, 0));
        }
        list_push(p, &g->l1, src);
        if (is_op(p, ",", 0) && source_follows(p, 1)) { next(p); continue; }
        break;
    }
    if (!g->n1) {                                       /* what is taken: the name, or all of them as a list */
        Node *only = g->l1.data[0];
        if (names == 1) {
            g->n1 = node(p, N_NAME, tok);
            g->n1->s1 = only->s1;
        } else {
            Node *l = node(p, N_LIST, tok);
            l->l1.present = true;
            for (size_t i = 0; i < g->l1.len; i++) {
                const Node *s = g->l1.data[i];
                for (int k = 0; k < (s->has_s2 ? 2 : 1); k++) {
                    Node *nm = node(p, N_NAME, tok);
                    nm->s1 = k ? s->s2 : s->s1;
                    list_push(p, &l->l1, nm);
                }
            }
            g->n1 = l;
        }
    }
    if (is_word(p, "where", 0)) {
        Token *w = next(p);
        if (at_end(p)) { param(p, "word", w->raw); fail(p, "goal_clause_empty", peek(p, 0)); }
        g->n2 = expression(p);
    }
    if (is_word(p, "by", 0)) {
        Token *w = next(p);
        if (at_end(p)) { param(p, "word", w->raw); fail(p, "goal_clause_empty", peek(p, 0)); }
        size_t ks = p->pos;
        g->n3 = expression(p);
        g->s2 = source_text(p, ks);
        g->has_s2 = true;
    }
    if (is_word(p, "first", 0)) {
        Token *w = next(p);
        if (g->flag) { param(p, "word", w->raw); fail(p, "goal_first_twice", w); }
        if (at_end(p)) { param(p, "word", w->raw); fail(p, "goal_clause_empty", peek(p, 0)); }
        list_push(p, &g->l2, bit_or(p));
    }
    g->s1 = source_text(p, start);
    Node *f = node(p, N_FUNC, tok);                     /* the goal runs in a function of its own */
    f->flag = true;
    f->s1 = tok->value;
    Node *ret = node(p, N_RETURN, tok);
    ret->n1 = g;
    list_push(p, &f->l1, ret);
    Node *call = node(p, N_CALL, tok);
    call->n1 = f;
    call->l1.present = true;
    return call;
}

static Node *primary(Parser *p)
{
    Token *tok = peek(p, 0);
    Node *n;
    if (!g_level_1_0 && is_kw(p, "func", 0) && is_op(p, "(", 1)) return unnamed_func(p);
    if (goal_starts(p)) return goal(p);
    switch (tok->kind) {
    case T_NUM:
        next(p);
        n = node(p, N_NUM, tok);
        n->s1 = tok->value;
        n->is_float = tok->is_float;
        return n;
    case T_STR:
        next(p);
        return string_node(p, tok);
    case T_NAME:
        next(p);
        n = node(p, N_NAME, tok);
        n->s1 = tok->value;
        return n;
    case T_KW:
        if (str_eq(tok->value, "true") || str_eq(tok->value, "false") || str_eq(tok->value, "nothing")) {
            next(p);
            n = node(p, N_CONST, tok);
            n->cval = str_eq(tok->value, "true") ? 1 : str_eq(tok->value, "false") ? 2 : 0;
            return n;
        }
        if (str_eq(tok->value, "self")) {
            if (!p->in_method) { param(p, "kw", tok->raw); fail(p, "self_outside", tok); }
            next(p);
            return node(p, N_SELF, tok);
        }
        if (str_eq(tok->value, "super")) {
            if (!p->in_method) { param(p, "kw", tok->raw); fail(p, "self_outside", tok); }
            next(p);
            if (!is_op(p, ".", 0)) { param(p, "kw", tok->raw); fail(p, "super_needs_dot", peek(p, 0)); }
            next(p);
            Token *name = expect_name(p, "dot_needs_name", NULL, (Str){0});
            n = node(p, N_SUPER, name);
            n->s1 = name->value;
            return n;
        }
        if (str_eq(tok->value, "ask")) {
            next(p);
            n = node(p, N_ASK, tok);
            Token *nx = peek(p, 0);
            bool starts = nx->kind == T_NUM || nx->kind == T_STR || nx->kind == T_NAME ||
                          is_op(p, "(", 0) || is_op(p, "[", 0) || is_op(p, "{", 0) || is_op(p, "-", 0) ||
                          (nx->kind == T_KW && (str_eq(nx->value, "true") || str_eq(nx->value, "false") ||
                                                str_eq(nx->value, "nothing") || str_eq(nx->value, "self") ||
                                                str_eq(nx->value, "super") || str_eq(nx->value, "ask")));
            if (starts) n->n1 = unary(p);              /* `ask -1` asks "-1"; it is not `(ask) - 1` */
            return n;
        }
        param(p, "word", tok->raw);
        fail(p, "kw_not_value", tok);
    default:
        break;
    }
    if (is_op(p, "(", 0)) {
        next(p);
        n = expression(p);
        expect_close(p, ")");
        return n;
    }
    if (is_op(p, "[", 0)) {
        next(p);
        n = node(p, N_LIST, tok);
        n->l1.present = true;
        while (!is_op(p, "]", 0)) {
            list_push(p, &n->l1, expression(p));
            if (is_op(p, ",", 0)) next(p);
            else break;
        }
        expect_close(p, "]");
        return n;
    }
    if (is_op(p, "{", 0)) return dict_literal(p);
    if (is_end_kind(tok->kind)) fail(p, "expr_cut", tok);
    if (is_op(p, ".", 0) && peek(p, 1)->kind == T_NUM) {
        param(p, "got", tok->raw);
        p->ctx->err.hint = "leading_dot";
        raise_error(p->ctx, "expected_value", tok->line, tok->col, 1);
    }
    param(p, "got", tok->raw);
    fail(p, "expected_value", tok);
}

static Node *dict_literal(Parser *p)
{
    Token *tok = next(p);
    Node *n = node(p, N_DICT, tok);
    n->l1.present = n->l2.present = true;
    while (!is_op(p, "}", 0)) {
        Token *kt = peek(p, 0);
        Node *key;
        if (kt->kind == T_NAME && is_op(p, ":", 1)) {
            next(p);
            key = node(p, N_STR, kt);
            key->s1 = kt->value;
        } else {
            key = expression(p);
        }
        if (!is_op(p, ":", 0)) fail(p, "dict_needs_colon", peek(p, 0));
        next(p);
        list_push(p, &n->l2, key);
        list_push(p, &n->l1, expression(p));
        if (is_op(p, ",", 0)) next(p);
        else break;
    }
    expect_close(p, "}");
    return n;
}

/* ---------- texts with {expressions} ---------- */

static Node *sub_expression(Parser *p, Str code, Token *tok)
{
    FrontCtx *ctx = p->ctx;
    jmp_buf saved;
    memcpy(saved, ctx->jmp, sizeof saved);
    Node *result = NULL;
    if (setjmp(ctx->jmp) == 0) {
        TokenList sub;
        lex(ctx, code.s, code.n, &sub);
        for (size_t i = 0; i < sub.len; i++) {
            sub.data[i].line = tok->line;
            sub.data[i].col = tok->col;
            sub.data[i].raw = tok->raw;
            sub.data[i].raw_chars = tok->raw_chars;
        }
        Parser q = {ctx, &sub, 0, 0, 0, 0, p->in_method, false, NULL, {"", 0}};   /* {self.name} inside a method's text */
        Node *e = expression(&q);
        if (peek(&q, 0)->kind != T_NEWLINE && peek(&q, 0)->kind != T_EOF) raise_error(ctx, "interp_bad", 0, 0, 1);
        result = e;
        memcpy(ctx->jmp, saved, sizeof saved);
        return result;
    }
    memcpy(ctx->jmp, saved, sizeof saved);            /* any error inside -> interp_bad on the whole text */
    err_reset(ctx);
    err_param_str(ctx, "code", code);
    raise_error(ctx, "interp_bad", tok->line, tok->col, tok->raw_chars);
}

static Node *string_node(Parser *p, Token *tok)
{
    /* walk the decoded text by code points */
    const char *s = tok->value.s;
    size_t n = tok->value.n;
    NodeList parts = {0};
    parts.present = true;
    struct { Str *data; size_t len, cap; } texts = {0};
    StrBuf buf, all;
    sb_init(&buf);
    sb_init(&all);
    bool any_expr = false;
    size_t i = 0;
    while (i < n) {
        if (s[i] == '{') {
            if (i + 1 < n && s[i + 1] == '{') { sb_append_char(&buf, '{'); sb_append_char(&all, '{'); i += 2; continue; }
            const char *close = memchr(s + i, '}', n - i);
            if (!close) { sb_free(&buf); sb_free(&all); fail(p, "interp_unclosed", tok); }
            size_t j = (size_t)(close - s);
            Str code = str_dup(p->ctx->arena, s + i + 1, j - i - 1);
            if (buf.len) {
                AVEC_PUSH(p->ctx->arena, texts, str_dup(p->ctx->arena, buf.data, buf.len));
                list_push(p, &parts, NULL);
                sb_clear(&buf);
            }
            Node *e;
            {
                /* sub_expression may longjmp: release the scratch buffers first via copies */
                StrBuf b2 = buf, a2 = all;
                sb_init(&buf);
                sb_init(&all);
                sb_free(&b2);
                sb_free(&a2);
                e = sub_expression(p, code, tok);
            }
            list_push(p, &parts, e);
            AVEC_PUSH(p->ctx->arena, texts, (Str){0});
            any_expr = true;
            i = j + 1;
        } else if (s[i] == '}' && i + 1 < n && s[i + 1] == '}') {
            sb_append_char(&buf, '}');
            sb_append_char(&all, '}');
            i += 2;
        } else {
            sb_append_char(&buf, s[i]);
            sb_append_char(&all, s[i]);
            i++;
        }
    }
    if (buf.len) {
        AVEC_PUSH(p->ctx->arena, texts, str_dup(p->ctx->arena, buf.data, buf.len));
        list_push(p, &parts, NULL);
    }
    Node *node_;
    if (!any_expr) {
        node_ = node(p, N_STR, tok);
        node_->s1 = str_dup(p->ctx->arena, sb_cstr(&all), all.len);
    } else {
        node_ = node(p, N_INTERP, tok);
        node_->l1 = parts;
        node_->texts = texts.data;
    }
    sb_free(&buf);
    sb_free(&all);
    return node_;
}

/* ====================================================================== .redo files (D-056)
 *
 *   library "libraylib.so", "libraylib.so.550"
 *   struct Vector2:
 *       x, y: float
 *   const RED = Color(230, 41, 55, 255)
 *   func DrawCircleV(center: Vector2, radius: float, color: Color)
 *   func GetMousePosition() -> Vector2
 *
 * A Redo file describes a C library in QUEEN's shape. Its own words (library, struct, const) are words of
 * the format, not of the language: in a program they stay free for names. Types after ':' are C's. */

static bool redo_word(Token *t, const char *en, const char *ru)
{
    return t->kind == T_NAME && (str_eq(t->raw, en) || str_eq(t->raw, ru));
}

static Token *redo_name(Parser *p, const char *key)
{
    Token *t = peek(p, 0);
    if (t->kind != T_NAME && t->kind != T_KW) { param(p, "got", t->raw); fail(p, key, t); }
    return next(p);
}

static void redo_unique(Parser *p, Node *redo, Token *name)
{
    for (size_t i = 0; i < redo->l1.len; i++) {
        Node *d = redo->l1.data[i];
        if (d->kind == N_CVERSION) continue;
        if (d->s1.n == name->raw.n && !memcmp(d->s1.s, name->raw.s, name->raw.n)) {
            param(p, "name", name->raw);
            err_param_int(p->ctx, "first", d->line);
            fail(p, "redo_twice", name);
        }
    }
}

/* name: type — a field or a parameter; a struct by value can't hold itself */
static Node *redo_typed(Parser *p, Token *name, const char *what_key, bool is_param)
{
    Node *f = node(p, N_CPARAM, name);
    f->s1 = name->raw;
    if (!is_op(p, ":", 0)) { param(p, "name", name->raw); fail(p, what_key, peek(p, 0)); }
    next(p);
    Token *tt = peek(p, 0);
    StrBuf sp;
    sb_init(&sp);
    f->cval = c_type(p, &sp);
    f->s2 = spelled_str(p, &sp);
    while (is_param && is_op(p, "[", 0) && is_op(p, "]", 1)) {     /* data: float[] — a list goes in */
        next(p);
        next(p);
        f->cval = array_of(f->cval, f->s2);
        char *more = arena_alloc(p->ctx->arena, f->s2.n + 3);
        memcpy(more, f->s2.s, f->s2.n);
        memcpy(more + f->s2.n, "[]", 2);
        f->s2 = (Str){more, f->s2.n + 2};
    }
    if (is_op(p, "[", 0)) { param(p, "name", name->raw); fail(p, "redo_array", peek(p, 0)); }
    if (f->cval == CT_MAKE(CT_VOID, 0)) { param(p, "name", name->raw); fail(p, "c_void_param", tt); }
    return f;
}

/* a constant's value: a number, a text, true/false/nothing, or Struct(values…) */
static Node *redo_value(Parser *p, NodeList *structs)
{
    Token *t = peek(p, 0);
    bool neg = false;
    if (is_op(p, "-", 0) && peek(p, 1)->kind == T_NUM) { neg = true; next(p); t = peek(p, 0); }
    if (t->kind == T_NUM) {
        next(p);
        Node *n = node(p, N_NUM, t);
        n->s1 = t->value;
        n->is_float = memchr(t->value.s, '.', t->value.n) != NULL;
        n->flag = neg;
        return n;
    }
    if (t->kind == T_STR) {
        next(p);
        Node *n = string_node(p, t);
        if (n->kind != N_STR) fail(p, "use_text_plain", t);
        return n;
    }
    if (t->kind == T_KW && (str_eq(t->value, "true") || str_eq(t->value, "false") || str_eq(t->value, "nothing"))) {
        next(p);
        Node *n = node(p, N_CONST, t);
        n->cval = str_eq(t->value, "nothing") ? 0 : str_eq(t->value, "true") ? 1 : 2;
        return n;
    }
    if (t->kind == T_NAME && is_op(p, "(", 1)) {
        long no = -1;
        for (size_t q = 0; q < structs->len; q++)
            if (structs->data[q]->s1.n == t->raw.n && !memcmp(structs->data[q]->s1.s, t->raw.s, t->raw.n)) no = (long)q;
        if (no < 0) { param(p, "name", t->raw); fail(p, "redo_not_struct", t); }
        next(p);
        next(p);
        Node *n = node(p, N_CVALUE, t);
        n->s2 = t->raw;
        n->cval = (int)no;
        n->l1.present = true;
        while (!is_op(p, ")", 0)) {
            list_push(p, &n->l1, redo_value(p, structs));
            if (!is_op(p, ",", 0)) break;
            next(p);
        }
        if (!is_op(p, ")", 0)) { param(p, "got", peek(p, 0)->raw); fail(p, "c_needs_close", peek(p, 0)); }
        next(p);
        if (n->l1.len > structs->data[no]->l1.len) {
            param(p, "name", t->raw);
            err_param_int(p->ctx, "want", (long)structs->data[no]->l1.len);
            err_param_int(p->ctx, "got", (long)n->l1.len);
            fail(p, "redo_struct_values", t);
        }
        return n;
    }
    param(p, "got", t->raw);
    fail(p, "redo_const_value", t);
}

/* ---------- versions in a Redo file (D-059) ---------- */

/* a plain, non-empty text: a version's name */
static Node *redo_version_text(Parser *p, Token *after)
{
    Token *t = peek(p, 0);
    if (t->kind != T_STR) { param(p, "kw", after->raw); fail(p, "version_needs_text", t); }
    next(p);
    Node *v = string_node(p, t);
    if (v->kind != N_STR) fail(p, "use_text_plain", t);
    if (!v->s1.n) { param(p, "kw", after->raw); fail(p, "version_needs_text", t); }
    return v;
}

/* the l1 index of the version called name, or -1 */
static int redo_version_no(const Node *redo, Str name)
{
    for (size_t i = 0; i < redo->l1.len; i++) {
        const Node *d = redo->l1.data[i];
        if (d->kind == N_CVERSION && d->s1.n == name.n && !memcmp(d->s1.s, name.s, name.n)) return (int)i;
    }
    return -1;
}

/* versions:
 *     "5.0"
 *     "5.5" after "5.0"        — a tree: each version comes after one that is listed above it, or none */
static void redo_versions(Parser *p, Node *redo, Token *t, bool *seen)
{
    if (*seen) fail(p, "redo_versions_twice", t);
    *seen = true;
    if (!is_op(p, ":", 0) || peek(p, 1)->kind != T_NEWLINE || peek(p, 2)->kind != T_INDENT)
        fail(p, "redo_versions_block", peek(p, 0));
    next(p);
    next(p);
    next(p);
    while (peek(p, 0)->kind != T_DEDENT && peek(p, 0)->kind != T_EOF) {
        if (peek(p, 0)->kind == T_NEWLINE) { next(p); continue; }
        Token *vt = peek(p, 0);
        Node *name = redo_version_text(p, t);
        int twice = redo_version_no(redo, name->s1);
        if (twice >= 0) {
            param(p, "name", name->s1);
            err_param_int(p->ctx, "first", redo->l1.data[twice]->line);
            fail(p, "redo_version_twice", vt);
        }
        Node *v = node(p, N_CVERSION, vt);
        v->s1 = name->s1;
        v->cval = -1;
        if (redo_word(peek(p, 0), "after", "после")) {
            Token *at = next(p);
            Token *pt = peek(p, 0);
            Node *parent = redo_version_text(p, at);
            v->cval = redo_version_no(redo, parent->s1);
            if (v->cval < 0) {
                param(p, "name", parent->s1);
                param(p, "kw", at->raw);
                fail(p, "redo_after_unknown", pt);
            }
            v->s2 = parent->s1;
            v->has_s2 = true;
        }
        list_push(p, &redo->l1, v);
        end_statement(p);
    }
    if (peek(p, 0)->kind == T_DEDENT) next(p);
}

/* since "5.5" / gone "5.5" (появилась / убрана) after a func or a const; checked once the whole file is read */
static void redo_marks(Parser *p, Node *d)
{
    for (;;) {
        Token *t = peek(p, 0);
        bool gone = redo_word(t, "gone", "убрана");
        if (!gone && !redo_word(t, "since", "появилась")) return;
        next(p);
        for (;;) {
            Token *vt = peek(p, 0);
            Node *v = redo_version_text(p, t);
            Node *m = node(p, N_CMARK, vt);
            m->s1 = v->s1;
            m->flag = gone;
            list_push(p, &d->l2, m);
            if (!is_op(p, ",", 0)) break;
            next(p);
        }
    }
}

static void redo_known(Parser *p, const Node *redo, Str name, const Node *at)
{
    if (redo_version_no(redo, name) >= 0) return;
    param(p, "name", name);
    StrBuf all;
    sb_init(&all);
    for (size_t i = 0; i < redo->l1.len; i++)
        if (redo->l1.data[i]->kind == N_CVERSION) {
            if (all.len) sb_append_cstr(&all, ", ");
            sb_append_char(&all, '"');
            sb_append(&all, redo->l1.data[i]->s1.s, redo->l1.data[i]->s1.n);
            sb_append_char(&all, '"');
        }
    bool none = !all.len;
    Str list = spelled_str(p, &all);
    param(p, "versions", list);
    raise_error(p->ctx, none ? "redo_no_versions_block" : "redo_version_unknown", at->line, at->col, at->length);
}

Node *parse_redo(FrontCtx *ctx, TokenList *toks)
{
    NodeList structs = {0};
    Parser P = {ctx, toks, 0, 0, 0, 0, false, false, &structs, {"", 0}};
    Parser *p = &P;
    Token *first = peek(p, 0);
    Node *redo = node(p, N_REDO, first);
    redo->l1.present = redo->l2.present = true;
    bool versions = false;
    while (peek(p, 0)->kind != T_EOF) {
        Token *t = peek(p, 0);
        if (t->kind == T_NEWLINE) { next(p); continue; }
        if (t->kind == T_INDENT) fail(p, "unexpected_indent", t);
        if (redo_word(t, "library", "библиотека")) {
            next(p);
            if (redo->l2.len) { err_param_int(ctx, "first", redo->l2.data[0]->line); fail(p, "redo_library_twice", t); }
            bool block = is_op(p, ":", 0) && peek(p, 1)->kind == T_NEWLINE && peek(p, 2)->kind == T_INDENT;
            if (block) { next(p); next(p); next(p); }          /* library:  — one file a line, in a block */
            for (;;) {
                if (block) while (peek(p, 0)->kind == T_NEWLINE) next(p);
                Token *s = peek(p, 0);
                if (s->kind != T_STR) { param(p, "kw", t->raw); fail(p, "use_needs_text", s); }
                next(p);
                Node *sn = string_node(p, s);
                if (sn->kind != N_STR || !sn->s1.n) fail(p, "use_text_plain", s);
                if (redo_word(peek(p, 0), "version", "версия")) {    /* "libraylib.so.550" version "5.5" */
                    Token *vt = next(p);
                    Token *at = peek(p, 0);
                    sn->n1 = node(p, N_CMARK, at);
                    sn->n1->s1 = redo_version_text(p, vt)->s1;
                }
                list_push(p, &redo->l2, sn);
                if (block) {
                    if (is_op(p, ",", 0)) next(p);
                    end_statement(p);
                    while (peek(p, 0)->kind == T_NEWLINE) next(p);
                    if (peek(p, 0)->kind == T_DEDENT || peek(p, 0)->kind == T_EOF) break;
                    continue;
                }
                if (!is_op(p, ",", 0)) break;
                next(p);
            }
            if (block) { if (peek(p, 0)->kind == T_DEDENT) next(p); }
            else end_statement(p);
        } else if (redo_word(t, "struct", "структура")) {
            next(p);
            Token *name = redo_name(p, "c_needs_name");
            redo_unique(p, redo, name);
            Node *st = node(p, N_CSTRUCT, name);
            st->s1 = name->raw;
            st->l1.present = true;
            p->defining = name->raw;
            if (!is_op(p, ":", 0) || peek(p, 1)->kind != T_NEWLINE || peek(p, 2)->kind != T_INDENT) {
                param(p, "name", name->raw);
                fail(p, "redo_struct_block", peek(p, 0));
            }
            next(p);
            next(p);
            next(p);
            while (peek(p, 0)->kind != T_DEDENT && peek(p, 0)->kind != T_EOF) {
                if (peek(p, 0)->kind == T_NEWLINE) { next(p); continue; }
                Token *names[64];
                int nn = 0;
                for (;;) {                                            /* x, y: float */
                    Token *fname = redo_name(p, "redo_field_name");
                    for (size_t q = 0; q < st->l1.len; q++)
                        if (st->l1.data[q]->s1.n == fname->raw.n
                            && !memcmp(st->l1.data[q]->s1.s, fname->raw.s, fname->raw.n)) {
                            param(p, "name", fname->raw);
                            err_param_int(ctx, "first", st->l1.data[q]->line);
                            fail(p, "redo_twice", fname);
                        }
                    if (nn == 64) fail(p, "redo_field_name", fname);
                    names[nn++] = fname;
                    if (!is_op(p, ",", 0)) break;
                    next(p);
                }
                Node *f = redo_typed(p, names[nn - 1], "redo_field_type", false);
                if (CT_BASE(f->cval) == CT_STRUCT && CT_STARS(f->cval) == 0 && CT_STRUCT_NO(f->cval) == (int)structs.len) {
                    param(p, "name", name->raw);
                    fail(p, "redo_struct_itself", names[nn - 1]);
                }
                for (int q = 0; q < nn; q++) {
                    Node *fq = q == nn - 1 ? f : node(p, N_CPARAM, names[q]);
                    if (fq != f) { fq->s1 = names[q]->raw; fq->cval = f->cval; fq->s2 = f->s2; }
                    list_push(p, &st->l1, fq);
                }
                end_statement(p);
            }
            if (!st->l1.len) { param(p, "name", name->raw); fail(p, "redo_struct_block", name); }
            p->defining = (Str){"", 0};
            if (peek(p, 0)->kind == T_DEDENT) next(p);
            list_push(p, &structs, st);
            list_push(p, &redo->l1, st);
        } else if (redo_word(t, "const", "константа")) {
            next(p);
            Token *name = redo_name(p, "c_needs_name");
            redo_unique(p, redo, name);
            if (!is_op(p, "=", 0)) { param(p, "name", name->raw); fail(p, "redo_const_value", peek(p, 0)); }
            next(p);
            Node *c = node(p, N_CCONST, name);
            c->s1 = name->raw;
            c->n1 = redo_value(p, &structs);
            c->l2.present = true;
            redo_marks(p, c);
            list_push(p, &redo->l1, c);
            end_statement(p);
        } else if (t->kind == T_KW && str_eq(t->value, "func")) {
            next(p);
            Token *name = redo_name(p, "c_needs_name");
            redo_unique(p, redo, name);
            Node *d = node(p, N_CDECL, name);
            d->s1 = name->raw;
            d->l1.present = true;
            if (!is_op(p, "(", 0)) { param(p, "name", name->raw); fail(p, "c_needs_parens", peek(p, 0)); }
            next(p);
            while (!is_op(p, ")", 0)) {
                if (is_op(p, "...", 0)) { param(p, "name", d->s1); fail(p, "c_varargs", peek(p, 0)); }
                Token *pname = redo_name(p, "redo_param_name");
                list_push(p, &d->l1, redo_typed(p, pname, "redo_param_type", true));
                if (!is_op(p, ",", 0)) break;
                next(p);
            }
            if (!is_op(p, ")", 0)) { param(p, "got", peek(p, 0)->raw); fail(p, "c_needs_close", peek(p, 0)); }
            next(p);
            if (is_op(p, "->", 0)) {
                next(p);
                StrBuf sp;
                sb_init(&sp);
                d->cval = c_type(p, &sp);
                d->s2 = spelled_str(p, &sp);
            } else {
                d->cval = CT_MAKE(CT_VOID, 0);
                d->s2 = (Str){"void", 4};
            }
            d->l2.present = true;
            redo_marks(p, d);
            list_push(p, &redo->l1, d);
            end_statement(p);
        } else if (redo_word(t, "versions", "версии")) {
            next(p);
            redo_versions(p, redo, t, &versions);
        } else {
            param(p, "got", t->raw);
            fail(p, "redo_unknown_line", t);
        }
    }
    if (!redo->l2.len) fail(p, "redo_no_library", first);
    for (size_t i = 0; i < redo->l2.len; i++)           /* every version named is one the block lists */
        if (redo->l2.data[i]->n1) redo_known(p, redo, redo->l2.data[i]->n1->s1, redo->l2.data[i]->n1);
    for (size_t i = 0; i < redo->l1.len; i++)
        for (size_t q = 0; q < redo->l1.data[i]->l2.len; q++)
            redo_known(p, redo, redo->l1.data[i]->l2.data[q]->s1, redo->l1.data[i]->l2.data[q]);
    return redo;
}
