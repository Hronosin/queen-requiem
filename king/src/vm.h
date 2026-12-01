/* VMOON — Virtual Machine Of Ordered Nodes (decision D-028), and everything it runs on:
 * values, Episode X (the garbage collector, D-029), the compiler from parse trees to bytecode,
 * Weathergirl's core functions and identity (`inspect`).
 *
 * Every behaviour is a port of the reference engine (queen_requiem/king.py, values.py, weathergirl.py,
 * identity.py, errors.py): same results, same evaluation order, same error keys and positions.
 *
 * Values. A Value is a small tagged struct: nothing, true/false, a 64-bit integer, a fraction (double),
 * or a pointer to a managed object. Whole numbers that don't fit 64 bits are BigInt objects; the
 * invariant "fits int64 => V_INT" always holds, so equal numbers have one shape.
 *
 * Episode X, stage 1: a plain mark-and-sweep collector over a list of all objects. It runs only at
 * SAFE POINTS — the start of a statement — where every live value is reachable from the VM stack,
 * the frames, the scopes or the constants. C code never holds an object across a safe point, so no
 * object can be freed under C's feet. Marking uses an explicit stack (deep lists can't overflow C).
 *
 * Errors. A runtime error is raised with rt_begin / rt_param... / rt_throw, which longjmps to the
 * runner. Temporary C memory is owned by the VM (scratch buffers), so nothing leaks on the jump. */
#ifndef KING_VM_H
#define KING_VM_H

#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "base.h"
#include "bigint.h"
#include "front.h"

/* ====================================================================== values */

typedef enum { V_NOTHING, V_BOOL, V_INT, V_FLOAT, V_OBJ } VTag;

typedef struct Obj Obj;
typedef struct {
    uint8_t tag;
    union { bool b; int64_t i; double f; Obj *o; } as;
} Value;

typedef enum { O_BIG, O_TEXT, O_LIST, O_DICT, O_SCOPE, O_FUNC, O_BUILTIN, O_ITER } ObjType;

struct Obj {
    Obj *next;          /* every managed object is on one list (Episode X sweeps it) */
    uint8_t type;
    bool mark;
};

typedef struct { Obj h; BigInt b; } BigObj;

typedef struct {
    Obj h;
    size_t len;         /* bytes of UTF-8 */
    size_t nchars;      /* characters (code points) */
    bool ascii;         /* len == nchars: indexing is O(1) */
    char s[];           /* NUL-terminated for convenience; may contain NULs */
} Text;

typedef struct { Obj h; Value *items; size_t len, cap; } List;

typedef struct { Value key, val; uint32_t hash; bool live; } DictEntry;
typedef struct {
    Obj h;
    DictEntry *e;       /* insertion order; removed entries stay as holes until compaction */
    size_t n, live, cap;
    int32_t *index;     /* open addressing: -1 empty, -2 deleted, else index into e */
    size_t icap;        /* power of two */
} Dict;

typedef struct { int sym; Value val; } Var;
typedef struct Scope {
    Obj h;
    struct Scope *parent;   /* NULL only for the Weathergirl scope */
    Var *vars;              /* insertion order (the autopsy shows them in this order) */
    size_t n, cap;
    int32_t *index;         /* hash index once there are many vars */
    size_t icap;
    int name_sym;           /* "main", a function's name... */
} Scope;

typedef struct Proto Proto;
typedef struct { Obj h; Proto *p; Scope *closure; } Func;

typedef struct { Obj h; int id; } Builtin;     /* id indexes the Weathergirl table */

typedef enum { IT_LIST, IT_TEXT, IT_DICT } IterMode;
typedef struct {
    Obj h;
    Value src;          /* a private copy of the list, the text itself, or a list of [key, value] lists */
    size_t i, byte;
    uint8_t mode;
} Iter;

static inline Value v_nothing(void) { Value v; v.tag = V_NOTHING; v.as.i = 0; return v; }
static inline Value v_bool(bool b) { Value v; v.tag = V_BOOL; v.as.i = 0; v.as.b = b; return v; }
static inline Value v_int(int64_t i) { Value v; v.tag = V_INT; v.as.i = i; return v; }
static inline Value v_float(double f) { Value v; v.tag = V_FLOAT; v.as.f = f; return v; }
static inline Value v_obj(void *o) { Value v; v.tag = V_OBJ; v.as.o = (Obj *)o; return v; }
static inline bool is_obj(Value v, ObjType t) { return v.tag == V_OBJ && v.as.o->type == t; }
static inline bool is_int(Value v) { return v.tag == V_INT || is_obj(v, O_BIG); }
static inline bool is_num(Value v) { return v.tag == V_FLOAT || is_int(v); }
static inline bool is_text(Value v) { return is_obj(v, O_TEXT); }
static inline bool is_list(Value v) { return is_obj(v, O_LIST); }
static inline bool is_dict(Value v) { return is_obj(v, O_DICT); }
#define AS_TEXT(v) ((Text *)(v).as.o)
#define AS_LIST(v) ((List *)(v).as.o)
#define AS_DICT(v) ((Dict *)(v).as.o)
#define AS_BIG(v) (&((BigObj *)(v).as.o)->b)

/* ====================================================================== bytecode */

typedef enum {
    OP_STMT,            /* node            statement start: a safe point for Episode X */
    OP_POP,
    OP_CONST,           /* k */
    OP_NOTHING, OP_TRUE, OP_FALSE,
    OP_LOAD,            /* sym node */
    OP_LET,             /* sym             [v] -> []           current scope */
    OP_FIND,            /* sym node        [] -> [owner]       the scope that has the name */
    OP_LOAD_OWNER,      /* sym             [owner] -> [owner v] */
    OP_STORE_OWNER,     /* sym             [owner v] -> [] */
    OP_BIN,             /* opcode node     [a b] -> [r] */
    OP_NOT,             /* node */
    OP_NEG,             /* node */
    OP_IN,              /* node */
    OP_BOOL,            /* node            need_bool on the top value (kept) */
    OP_JUMP,            /* target */
    OP_AND,             /* target          top false: keep it and jump; else pop */
    OP_OR,              /* target          top true: keep it and jump; else pop */
    OP_COND,            /* node target     pop; need_bool; jump if false */
    OP_LIST,            /* n */
    OP_DICT_NEW,
    OP_DICT_KEY,        /* node            [d k] checks the key */
    OP_DICT_PUT,        /*                 [d k v] -> [d] */
    OP_SHOW,            /*                 [v] -> [text]       display form (interpolation) */
    OP_CONCAT,          /* n               n texts -> one */
    OP_INDEX,           /* node */
    OP_ATTR,            /* node */
    OP_SETITEM_CHECK,   /* node compound   [obj idx] -> [obj key] */
    OP_SETATTR_CHECK,   /* node            [obj] -> [obj key] */
    OP_GETITEM_RAW,     /*                 [obj key] -> [obj key v] */
    OP_SETITEM,         /*                 [obj key v] -> [] */
    OP_CALL,            /* argc node */
    OP_RETURN,          /*                 [v] */
    OP_RETURN_NOTHING,
    OP_ASK,             /* has_prompt */
    OP_SAY,             /* argc */
    OP_INSPECT,
    OP_USE,             /* node */
    OP_FUNC,            /* proto index */
    OP_FOR_PREP,        /* node            [iterable] -> [iter] */
    OP_FOR_NEXT,        /* sym sym2 target (sym2 = -1: one name) */
    OP_REPEAT_PREP,     /* node            [count] -> [counter] */
    OP_REPEAT_NEXT,     /* target */
    OP_HALT,
    OP_COUNT
} OpCode;

/* binary operators (OP_BIN operand) */
typedef enum { B_ADD, B_SUB, B_MUL, B_DIV, B_MOD, B_POW, B_EQ, B_NE, B_LT, B_GT, B_LE, B_GE } BinOp;

struct Proto {
    int name_sym;           /* -1 for the main program */
    int *params;
    int nparams;
    size_t nstmts;          /* commands in the body (inspect shows it) */
    struct { int32_t *data; size_t len, cap; } code;
    struct { Value *data; size_t len, cap; } consts;
    struct { const Node **data; size_t len, cap; } nodes;
};

/* ====================================================================== the machine */

typedef struct {
    Proto *p;
    const int32_t *ip;
    Scope *scope;
    Func *fn;               /* NULL for the main program */
    size_t base;            /* stack index of the callee slot */
    int label_sym;          /* name shown in the path to death */
    int call_line;
} Frame;

typedef struct VM {
    Value *stack;
    size_t sp, scap;
    Frame *frames;
    size_t nframes, fcap;
    Scope *builtins, *main;

    /* Episode X */
    Obj *objects;
    size_t bytes, next_gc;
    bool gc_wanted;
    struct { Obj **data; size_t len, cap; } gray;
    size_t collections;
    bool gc_stress;         /* KING_GC_STRESS=1: collect at EVERY safe point (finds GC bugs fast) */

    /* names */
    StrMap symtab;
    struct { char **data; size_t len, cap; } names;
    int sym_main, sym_builtins;

    struct { Proto **data; size_t len, cap; } protos;

    /* errors */
    jmp_buf *jmp;
    QError err;
    Arena err_arena;
    bool err_has_scope;
    StrBuf scratch[4];      /* temporary text owned by the VM (never leaks on a longjmp) */
    const Node *oom_node;   /* where an out-of-memory error is reported, if inside an operator */

    /* the program */
    const char *src;
    size_t src_len;
    const char *filename;
    const char *base_dir;

    /* output */
    bool out_tty;

    /* random (MT19937, identical to CPython's random module) */
    uint32_t mt[624];
    int mti;
} VM;

/* ---- memory and objects (value.c) ---- */
void vm_init(VM *vm);
void vm_free(VM *vm);
void *vm_alloc_raw(VM *vm, size_t n);                  /* malloc; out_of_memory error on failure */
void *vm_realloc_raw(VM *vm, void *p, size_t old, size_t n);
void vm_free_raw(VM *vm, void *p, size_t n);
Obj *vm_new_obj(VM *vm, ObjType t, size_t size);
_Noreturn void vm_oom(VM *vm);
void gc_collect(VM *vm);
void gc_mark_value(VM *vm, Value v);

int sym_intern(VM *vm, const char *s, size_t n);
const char *sym_name(VM *vm, int sym);

Value text_new(VM *vm, const char *s, size_t n);       /* s must be valid UTF-8 */
Value text_cstr(VM *vm, const char *s);
Value text_char_at(VM *vm, Text *t, size_t index);    /* index in characters, in range */
Value list_new(VM *vm, size_t cap);
void list_push(VM *vm, List *l, Value v);
void list_remove_at(List *l, size_t i);
Value dict_new(VM *vm);
DictEntry *dict_find(VM *vm, Dict *d, Value key);     /* key must be a valid key */
void dict_set(VM *vm, Dict *d, Value key, Value val); /* keeps the ORIGINAL key if present */
bool dict_remove(VM *vm, Dict *d, Value key);
Value big_value(VM *vm, BigInt *b);                    /* takes ownership; normalises to V_INT if it fits */
Scope *scope_new(VM *vm, Scope *parent, int name_sym);
Var *scope_get_local(Scope *s, int sym);
void scope_set(VM *vm, Scope *s, int sym, Value v);    /* like scope.vars[name] = v */
Scope *scope_find(Scope *s, int sym);
Value func_new(VM *vm, Proto *p, Scope *closure);
Value iter_new(VM *vm, Value src, IterMode mode);

/* ---- numbers (num.c) ---- */
bool num_to_double(Value v, double *out);             /* false: too big for a fraction */
int num_cmp(Value a, Value b);                         /* exact, like Python's int/float comparisons */
bool num_eq(Value a, Value b);
uint32_t num_hash(Value v);
Value num_binop(VM *vm, BinOp op, Value a, Value b, const Node *at);   /* + - * / % ** on two numbers */
Value num_neg(VM *vm, Value v);
bool num_is_integral_float(double d);
bool int_to_i64(Value v, int64_t *out);
int int_sign(Value v);
Value int_from_double(VM *vm, double d);               /* int(d) for an integral d, exact */
void int_to_dec(VM *vm, Value v, StrBuf *out);
BigInt *int_as_big(Value v, BigInt *tmp);              /* view any integer as a BigInt (tmp may be filled) */
Value int_add(VM *vm, Value a, Value b);
Value int_sub(VM *vm, Value a, Value b);
size_t int_bitlen(Value v);

/* ---- displaying and comparing (display.c) ---- */
void fmt_value(VM *vm, StrBuf *out, Value v, bool nested);
void fmt_number(VM *vm, StrBuf *out, Value v);
const char *type_key(Value v);
const char *type_name_in(Value v, int lang);
const char *type_name(Value v);                        /* in the message language */
bool deep_eq(VM *vm, Value a, Value b);
bool is_key(Value v);
uint32_t key_hash(Value k);
bool key_eq(Value a, Value b);
void inspect_value(VM *vm, StrBuf *out, Value v);

/* ---- errors (vm.c) ---- */
void rt_begin(VM *vm, const char *key, const Node *where);
void rt_begin_at(VM *vm, const char *key, int line, int col, int length);
void rt_param(VM *vm, const char *name, const char *s, size_t n);
void rt_param_cstr(VM *vm, const char *name, const char *s);
void rt_param_long(VM *vm, const char *name, long long v);
void rt_param_val(VM *vm, const char *name, Value v, bool nested);
void rt_param_int(VM *vm, const char *name, Value v);  /* a whole number, any size */
void rt_hints(VM *vm);                                  /* explicit hint list from now on (maybe empty) */
void rt_hint(VM *vm, const char *key);
void rt_hint_param(VM *vm, const char *name, const char *s, size_t n);
_Noreturn void rt_throw(VM *vm);
_Noreturn void rt_recursion(VM *vm);                   /* "recursion too deep", like Python's RecursionError */

/* ---- "did you mean" (difflib.c): index of difflib.get_close_matches(word, cands, 1, cutoff)[0], or -1 ---- */
long close_match(const char *word, size_t wn, const Str *cands, size_t ncands, double cutoff);

/* ---- compiler (compile.c) ---- */
Proto *compile_program(VM *vm, const NodeList *body);

/* ---- running (vm.c) ---- */
/* Runs a parsed program; prints the error report itself. Returns the exit status (0 / 1). */
int vm_run(VM *vm, const NodeList *body);

/* ---- Weathergirl (weathergirl.c) ---- */
typedef Value (*BuiltinFn)(VM *vm, Value *args, int argc, const Node *at, const char *fname);
typedef struct {
    const char *name;       /* canonical */
    BuiltinFn fn;
    int min_args, max_args;
    const char *module;     /* NULL: core, always there */
} BuiltinDef;
extern const BuiltinDef WEATHERGIRL[];
extern const int WEATHERGIRL_COUNT;
void weathergirl_install(VM *vm, Scope *s, const char *module);
void weathergirl_seed(VM *vm);
const char *module_canonical(const char *name, size_t n);   /* NULL if unknown */
bool module_ready(const char *canon);
void module_list(int lang, StrBuf *out);
const char *module_of_name(const char *name, size_t n);     /* for hints: which module has it */
const char *module_word(const char *canon, int lang);       /* how a module is called in a language */

/* output helpers (vm.c); vm_check_interrupt stops the run if Ctrl+C was pressed */
void vm_check_interrupt(VM *vm);
void out_write(VM *vm, const char *s, size_t n);
void out_flush(VM *vm);

#endif
