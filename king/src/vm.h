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

typedef enum { O_BIG, O_TEXT, O_LIST, O_DICT, O_SCOPE, O_FUNC, O_BUILTIN, O_ITER, O_GAME, O_TACTIC, O_WATCHER,
              O_CLASS, O_INSTANCE, O_BOUND, O_POINTER, O_MODULE, O_CFUNC, O_CSTRUCT, O_PROMISE } ObjType;

struct Obj {
    Obj *next;          /* every managed object is on one list (Episode X sweeps it) */
    uint8_t type;
    bool mark;
    bool frozen;        /* a list, dictionary or object that belongs to a constant (1.4, D-067) */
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

struct Promise;
typedef struct { int sym; Value val; const struct Node *fixed; struct Promise *promise; } Var;
/* fixed: the `const` line (1.4, D-067); promise: `name: from … to …` (1.4, D-071) */
typedef struct Scope {
    Obj h;
    struct Scope *parent;   /* NULL only for the Weathergirl scope */
    Var *vars;              /* insertion order (the autopsy shows them in this order) */
    size_t n, cap;
    int32_t *index;         /* hash index once there are many vars */
    size_t icap;
    int name_sym;           /* "main", a function's name... */
    struct Instance *self_obj;   /* a method's scope: the object `self` is */
    struct ClassV *owner;        /* ...and the class the method was found in (for `super`) */
} Scope;

typedef struct Proto Proto;
typedef struct { Obj h; Proto *p; Scope *closure; } Func;
/* name: from A to B — a promise kept by a variable, a parameter or a field (1.4, D-071). The edges are
 * functions over the scope where the promise lives, worked out at every check: live edges; nothing = no edge. */
typedef struct Promise { Obj h; const struct Node *at; Value lo, hi; } Promise;   /* at: the N_RANGE */

typedef struct { Obj h; int id; } Builtin;

/* ---- classes (§8.17) ---- */
typedef struct FieldInfo FieldInfo;
typedef struct { int sym; const FieldInfo *info; Scope *scope; } ClassField;   /* default: code + where to run it */
typedef struct { int sym; Func *fn; } ClassMethod;
typedef struct ClassV {
    Obj h;
    Str name;
    int name_sym;
    const char *cname;      /* the name, NUL-terminated (the symbol table owns it) */
    struct ClassV *parent;
    int line;
    ClassField *fields;     /* the parent's first, in its order */
    int nfields;
    ClassMethod *methods;   /* own methods, in order */
    int nmethods;
} ClassV;
typedef struct Instance { Obj h; ClassV *cls; Scope *fields; } Instance;   /* fields: a parentless scope, in order */
typedef struct { Obj h; Func *fn; Instance *obj; ClassV *owner; } Bound;
/* a pointer (D-050): at a place in QUEEN — a variable, a list item, a dictionary key, an object's field — or at
 * an address that came from C. A QUEEN place stays alive as long as the pointer does: nothing dangles. */
typedef enum { P_VAR, P_ITEM, P_KEY, P_FIELD, P_C } PtrKind;
typedef struct {
    Obj h;
    PtrKind kind;
    Scope *scope;           /* P_VAR, P_FIELD: whose variable / the object's fields */
    int sym;                /* P_VAR, P_FIELD */
    Obj *box;               /* P_ITEM: the list; P_KEY: the dictionary; P_FIELD: the object */
    int64_t index;          /* P_ITEM */
    Value key;              /* P_KEY */
    void *addr;             /* P_C */
} Pointer;     /* id indexes the Weathergirl table */
/* a file brought in with `as file use` (D-054): its names live in its own scope; enemies.spawn reads them */
typedef struct {
    Obj h;
    Scope *scope;
    int file;               /* the file it is (a file), or the file that brought it in (a library) */
    bool lib;               /* a C library: `as library use` (D-055) */
    int lib_sym;            /* the library's name as written */
    const Node *redo;       /* a library from a Redo file: that file (N_REDO), else NULL */
    int ver;                /* …and the version it is used as: an index into redo->l1 (N_CVERSION), -1 unknown */
    Str libfile;            /* …the library file that loaded ("libraylib.so.550") */
    int found;              /* …and the version that file says it is: an index as ver, -1 unknown */
} Module;
/* a function of a C library: its address and its prototype from the block (N_CDECL, lives with its file) */
typedef struct { Obj h; void *fn; const Node *decl; int lib_sym; int sbase; } CFunc;   /* sbase: its .redo's structs */
/* a struct of a .redo file (D-056): its layout, as this machine's C lays it out */
typedef struct { const Node *decl; size_t size, align; size_t *off; int base; } CStructInfo;
/* rl.Vector2(10, 20): makes the dictionary a struct travels as */
typedef struct { Obj h; int sidx; int lib_sym; } CMaker;

/* the source files of a program: 0 is the main program, the rest came with `as file use` */
enum { FILE_LOADING = 1, FILE_DONE, FILE_FAILED };
typedef struct {
    char *name;             /* as errors show it: the path from the main program's folder */
    char *real;             /* realpath: one file reached two ways is still one file (NULL: the REPL) */
    char *dir;              /* its folder: its relative paths start here */
    const char *src;        /* its text */
    size_t len;
    bool owned;             /* src and the tree belong to this table (not to main.c) */
    Arena arena;            /* its tree */
    Value module;           /* the Module once it runs; nothing before */
    int state;
} SrcFile;

typedef enum { IT_LIST, IT_TEXT, IT_DICT } IterMode;
typedef struct {
    Obj h;
    Value src;          /* a private copy of the list, the text itself, or a list of [key, value] lists */
    size_t i, byte;
    uint8_t mode;
} Iter;

/* ---- plans (§8.13) ---- */
enum { MOVE_UNPLAYED, MOVE_OK, MOVE_LOST };
typedef struct { int n, line, status; Value reason; } MoveRec;   /* reason: text, or nothing */
typedef struct Game {
    Obj h;
    Str name;               /* points into the parse tree (alive for the whole run) */
    int line;
    MoveRec *moves;
    int nmoves;
    bool won, fallback;
} Game;

/* ---- rules (§8.15-8.16) ---- */
typedef struct RuleInfo RuleInfo;
typedef struct Tactic Tactic;
typedef struct Watcher {
    Obj h;
    const RuleInfo *rule;   /* the `when`: its node and where its code is */
    struct Scope *scope;
    Tactic *tactic;         /* NULL: a lone `when` */
    bool last;              /* was the condition true at the previous check? */
    long fired;
} Watcher;
struct Tactic {
    Obj h;
    Str name;
    int line;
    struct Scope *scope;
    Watcher **rules;
    int nrules;
    bool active;
};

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
#define QUEEN_PI 3.141592653589793238462643383279502884   /* C11 has no M_PI */
#define QUEEN_LN10 2.302585092994045684017991454684364208
#define AS_BIG(v) (&((BigObj *)(v).as.o)->b)

/* ====================================================================== bytecode */

typedef enum {
    OP_STMT,            /* node            statement start: a safe point for Episode X */
    OP_POP,
    OP_CONST,           /* k */
    OP_NOTHING, OP_TRUE, OP_FALSE,
    OP_LOAD,            /* sym node */
    OP_LET,             /* sym node        [v] -> []           current scope */
    OP_FIND,            /* sym node        [] -> [owner]       the scope that has the name */
    OP_LOAD_OWNER,      /* sym             [owner] -> [owner v] */
    OP_STORE_OWNER,     /* sym node        [owner v] -> []     (node: 1.4, for promises) */
    OP_BIN,             /* opcode node     [a b] -> [r] */
    OP_NOT,             /* node */
    OP_NEG,             /* node */
    OP_BNOT,            /* node            ~x, the bits flipped (1.4) */
    OP_LET_CONST,       /* sym node        [v] -> []           const NAME = v: a frozen copy (1.4) */
    OP_DUP,             /*                 [v] -> [v v]        (1.4: choose) */
    OP_SWAP,            /*                 [a b] -> [b a]      (1.4: a, b = …) */
    OP_ROT,             /*                 [a b c] -> [b c a]  (1.4: x[i], y = …) */
    OP_UNPACK,          /* n node          [list] -> [x(n-1) … x0]   several names at once (1.4) */
    OP_LET_PROMISE,     /* sym node lo hi  [v] -> []           let x: from … to … = v (lo/hi: proto, -1 none) */
    OP_BETWEEN,         /* node lo? hi?    [x lo hi] -> [bool] x from A to B (only the edges given are there) */
    OP_RANGE_INCL,      /* node            [a b] -> [list]     for each i from a to b (1.4) */
    OP_GOAL_BEGIN,      /* node            [limit] -> [found tried limit]   find … (1.5, D-072) */
    OP_GOAL_TRY,        /* k               counts one more try (k iterators above the three) */
    OP_GOAL_ADD,        /* k keyed full    [(key) value] -> []  into found; enough found: jump to full */
    OP_GOAL_END,        /* node early      [found tried limit] -> [result]  sort, keep N, one or a list */
    OP_INSPECT_GOAL,    /* node            like OP_INSPECT, then the goal's review */
    OP_CHOOSE_FAIL,     /* node            [v] -> error        no arm of a choose fit (1.4) */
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
    OP_FOR_NEXT,        /* sym sym2 target node (sym2 = -1: one name) */
    OP_REPEAT_PREP,     /* node            [count] -> [counter] */
    OP_REPEAT_NEXT,     /* target */
    OP_DEGREES,         /* node            [deg] -> [rad], with the sysadmin's note */
    OP_PTR_VAR,         /* sym node        -> [pointer at the variable, in the scope that owns it] */
    OP_PTR_ITEM,        /* node            [obj key] -> [pointer at the item / key] */
    OP_PTR_FIELD,       /* node            [obj] -> [pointer at the field / key] */
    OP_DEREF,           /* node            [pointer] -> [what it points at] */
    OP_DEREF_CHECK,     /* node            [pointer] -> [pointer marker], for *p = v (then GETITEM_RAW / SETITEM) */
    OP_HALT,
    /* plans and rules (milestone 5) */
    OP_EXPR_POP,        /*                 [v] -> []           an expression statement: remembers v (move advice) */
    OP_LAST_RESET,      /*                 before each command of a move */
    OP_MOVE_NOTE,       /* node            after an expression command of a move: false -> advice */
    OP_RULES,           /*                 after every command: check the `when` rules */
    OP_PLAN,            /* plan index      plays the moves (nested), then jumps to the way out or the end */
    OP_MOVE_END,        /*                 a move finished: it worked */
    OP_MOVE_EXIT,       /* levels target   break / continue out of a move: leaves `levels` plans */
    OP_MOVE_RETURN,     /* levels          [v] return from inside a move */
    OP_NEED,            /* node            [v] need: false fails the move */
    OP_RESIGN,          /* has_reason node [reason] */
    OP_WHEN,            /* rule index */
    OP_TACTIC,          /* tactic index */
    OP_SWITCH,          /* node */
    OP_COND_END,        /*                 [v] a rule condition was evaluated */
    OP_RULE_END,        /*                 a rule body finished */
    OP_CLASS,           /* class index */
    OP_FIELD_END,       /*                 [v] a field default was evaluated */
    OP_SELF,
    OP_SUPER,           /* node */
    OP_IS,              /* node            [v cls] -> [bool] */
    OP_COUNT
} OpCode;

/* binary operators (OP_BIN operand) */
typedef enum { B_ADD, B_SUB, B_MUL, B_DIV, B_MOD, B_POW, B_EQ, B_NE, B_LT, B_GT, B_LE, B_GE,
               B_IDIV, B_BAND, B_BOR, B_BXOR, B_SHL, B_SHR } BinOp;     /* div, & | ~ << >> (1.4) */

/* where a plan's code is: moves, the way out, the end (absolute positions in the proto's code) */
typedef struct {
    const Node *node;
    size_t *moves;
    int nmoves;
    long fallback;          /* -1: no `else:` */
    size_t end;
} PlanInfo;

struct FieldInfo {
    const Node *node;       /* the Field node */
    Proto *lo, *hi;         /* its promise's edges (1.4), NULL: none */
    Proto *p;
    size_t code;            /* the default's code, ends with OP_FIELD_END */
};

typedef struct {
    const Node *node;       /* the Class node */
    FieldInfo **fields;
    int nfields;
    int *methods;           /* proto indices */
    int nmethods;
} ClassInfo;

struct RuleInfo {
    const Node *node;       /* the When node */
    Proto *p;
    size_t cond, body;      /* code positions */
};

typedef struct {
    const Node *node;       /* the Tactic node */
    RuleInfo **rules;
    int nrules;
} TacticInfo;

struct Proto {
    int name_sym;           /* -1 for the main program */
    int *params;
    int nparams;
    const Node **pp;        /* the parameters' promises (N_RANGE or NULL), NULL if none has one (1.4) */
    Proto **pp_lo, **pp_hi; /* their edges */
    size_t nstmts;          /* commands in the body (inspect shows it) */
    struct { int32_t *data; size_t len, cap; } code;
    struct { Value *data; size_t len, cap; } consts;
    struct { const Node **data; size_t len, cap; } nodes;
    struct { PlanInfo *data; size_t len, cap; } plans;
    struct { RuleInfo **data; size_t len, cap; } rules;
    struct { TacticInfo *data; size_t len, cap; } tactics;
    struct { ClassInfo *data; size_t len, cap; } classes;
};

/* ====================================================================== the machine */

typedef struct {
    Proto *p;
    const int32_t *ip;
    Scope *scope;
    Func *fn;               /* NULL for the main program */
    size_t base;            /* stack index of the callee slot */
    int label_sym;          /* name shown in the path to death */
    int call_line;          /* 0: no "called on line" (rules) */
    uint8_t hidden;         /* not a step on the path to death: HIDDEN_COND (a rule's condition, its own scope in
                               the autopsy) or HIDDEN_FIELD (a field default: the caller's scope in the autopsy) */
    struct Instance *ctor;  /* running `init`: the call gives this object, not init's value */
    int call_file;          /* the file call_line is in */
    bool is_file;           /* a file brought in with `as file use`, running its commands once */
    const Node *call_at;    /* the call (or the use line) that made this frame: where a library's error points */
} Frame;
enum { VISIBLE = 0, HIDDEN_COND = 1, HIDDEN_FIELD = 2 };

typedef struct { const Node *node; Scope *scope; Obj *obj; } Known;   /* ctx.known: a `when`/`tactic` already run here */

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

    /* the program: its files (vm_main_file sets the first) */
    struct { SrcFile *data; size_t len, cap; } files;
    struct { int *data; size_t len, cap; } loading;          /* files running their commands, in order */
    struct { CStructInfo *data; size_t len, cap; } cstructs;  /* every struct of every .redo file (D-056) */
    struct { void **data; size_t len, cap; } ctemps;         /* memory one C call lends to C; freed after it */
    bool repl;              /* interactive mode: expression commands show their value */
    const Node *ptr_at;     /* where the pointer being written was written: for errors in OP_SETITEM */
    const Node *set_at;     /* obj.field = …: where, for a promise on the field (1.4) */
    struct { const Node *at; int64_t tried; size_t fit; bool early; } last_goal;   /* for inspect find … (1.5) */
    size_t stop_frames;     /* vm_call: a return that leaves this many frames ends the nested run (0: none) */
    bool started;           /* vm_begin done: builtins and the main scope exist */

    /* output */
    bool out_tty;

    /* rules and plans */
    struct { Watcher **data; size_t len, cap; } watchers;   /* armed rules, in the order they were armed */
    struct { Known *data; size_t len, cap; } known;
    bool in_rule;
    int depth;              /* visible frames above the main program (ctx.stack) */
    size_t blamed;          /* an error inside a library that comes with QUEEN, shown at the program's call to it:
                               the frame of that call's callee (its autopsy is the caller's); 0: none */
    int moves;              /* plan moves running now: need/resign outside them are errors (D-064) */
    Value last_value;       /* the value of the last expression command (for the move advice) */
    Value signal;           /* resign's reason / need's text, while the signal flies to its plan */
    bool err_fatal;         /* not a QUEEN error (out of memory, interrupted, ...): plans don't catch it */
    struct { char **data; size_t len, cap; } noted;          /* advice already given: "key\x1fline" */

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
Game *game_new(VM *vm, const Node *plan);
Watcher *watcher_new(VM *vm, const RuleInfo *rule, Scope *scope, Tactic *tactic);
Tactic *tactic_new(VM *vm, const Node *node, Scope *scope);
Instance *instance_new(VM *vm, ClassV *cls);
Value bound_new(VM *vm, Func *fn, Instance *obj, ClassV *owner);
Func *find_method(ClassV *cls, int sym, ClassV **owner);

/* ---- numbers (num.c) ---- */
bool num_to_double(Value v, double *out);             /* false: too big for a fraction */
int num_cmp(Value a, Value b);                         /* exact, like Python's int/float comparisons */
bool num_eq(Value a, Value b);
uint32_t num_hash(Value v);
Value num_binop(VM *vm, BinOp op, Value a, Value b, const Node *at);   /* + - * / % ** on two numbers */
Value num_neg(VM *vm, Value v);
Value int_bitop(VM *vm, BinOp op, Value a, Value b, const Node *at);   /* & | ~ << >> on two whole numbers (1.4) */
Value int_bnot(VM *vm, Value v);                                       /* ~x = -x - 1 (1.4) */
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
void goal_review(VM *vm, StrBuf *out, const Node *goal, int64_t tried, size_t fit, bool early);   /* 1.5 */
void review_lines(VM *vm, Game *g, StrBuf *out, const char *indent);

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
int vm_run(VM *vm, const NodeList *body);        /* vm_begin + vm_exec */
bool vm_begin(VM *vm);
/* the main program's file (file 0): its name in errors, its text (borrowed, may change in the REPL),
 * its folder, its real path (NULL: nothing can `use` it back) */
void vm_main_file(VM *vm, const char *name, const char *src, size_t len, const char *dir, const char *real);
const char *vm_file_dir(VM *vm, int file);           /* where a file's relative paths start */
/* the file an `as … use "PATH"` line names: found again (same real path), or read anew (*fresh; state LOADING) */
int vm_bring_file(VM *vm, const Node *at, bool *fresh);
Node *vm_parse_redo(VM *vm, int idx);                 /* a .redo file's text, or its mistake reported */
void vm_run_module(VM *vm, int idx, const Node *at);  /* a QUEEN file brought in: its commands, once */
int vm_bring_embedded(VM *vm, const Node *at, const char *file, bool *fresh);   /* lib/ inside the binary */
/* calls a QUEEN value (function, method, class, builtin) from C — e.g. sort's key — and gives its result.
 * `args` must not point into the VM stack. An error flies out like any other. */
Value vm_call(VM *vm, Value fn, const Value *args, int argc, const Node *at);
/* pointer.c */
Pointer *ptr_new(VM *vm, PtrKind kind);
Value ptr_read(VM *vm, Pointer *p, const Node *at);
void ptr_write(VM *vm, Pointer *p, Value v, const Node *at);
bool ptr_same(VM *vm, const Pointer *a, const Pointer *b);
bool ptr_peek(VM *vm, const Pointer *p, Value *out);
void ptr_fmt(VM *vm, StrBuf *out, const Pointer *p);
bool ptr_value_word(const Node *attr);          /* `.value` / `.значение` */
Value wg_radians(VM *vm, Value deg, const Node *at);
/* C libraries (clib.c, D-055) */
void clib_use(VM *vm, const Node *at);                         /* as library use "…" [named x]: + prototypes */
Value clib_call(VM *vm, CFunc *f, const Value *args, int argc, const Node *at);
Value clib_make(VM *vm, CMaker *m, const Value *args, int argc, const Node *at);   /* rl.Vector2(10, 20) */
bool redo_has(const Node *redo, const Node *d, int ver, const Node **gone);   /* is d in that version? (D-059) */
void clib_free(VM *vm);                                        /* layouts and lent memory, at the end */   /* degrees -> radians while running (weathergirl.c) */
int vm_order(Value a, Value b, bool *ok);   /* <0, 0, >0 like `<` (§6.6); *ok false: they can't be compared */
void vm_root(VM *vm, Value v);          /* keeps a value alive for Episode X while a builtin calls QUEEN code */
void vm_unroot(VM *vm, size_t n);                            /* builtins, the main scope, signals; false on failure */
int vm_exec(VM *vm, const NodeList *body);        /* runs one program (or one REPL chunk) in the main scope;
                                                   * after an error the VM is ready for the next one */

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
Value frozen_copy(VM *vm, Value v);       /* const: a deep copy, frozen all the way down (1.4) */
_Noreturn void frozen_change(VM *vm, Value box, const Node *at);   /* changing what belongs to a constant */
void const_guard(VM *vm, Scope *s, int sym, const Node *at);
_Noreturn void const_error(VM *vm, const char *key, int sym, const Var *var, const Node *at);
void vm_push(VM *vm, Value v);
Promise *promise_new(VM *vm, const Node *range, Proto *lo, Proto *hi, Scope *where);
Value promise_keep(VM *vm, Promise *pr, int sym, Value v, const Node *at, bool param);   /* 1.4, D-071 */
void wg_range_note(VM *vm, Value a, Value b, const Node *ea, const Node *eb, int line);   /* 1.5 */
Value wg_range(VM *vm, Value a, Value b, const Node *at);                                /* range(a, b) */        /* binding a name that is a constant here */
int wg_max_args(const BuiltinDef *b);     /* max_args, as the language level knows it */
void weathergirl_seed(VM *vm);
const char *module_canonical(const char *name, size_t n);   /* NULL if unknown */
bool module_ready(const char *canon);
char *files_join(const char *dir, const char *rel);   /* normpath(join(dir, rel)), malloc'd */
char *files_dirname(const char *path);                /* posixpath.dirname, malloc'd */
char *files_base_dir(const char *program);   /* os.path.dirname(os.path.abspath(program)), malloc'd */
void module_list(int lang, StrBuf *out);
const char *module_of_name(const char *name, size_t n);     /* for hints: which module has it */
const char *module_word(const char *canon, int lang);       /* how a module is called in a language */

/* output helpers (vm.c); vm_check_interrupt stops the run if Ctrl+C was pressed */
void vm_check_interrupt(VM *vm);
/* advice (errors.note): once per place, not with --quiet / --no-mentor */
void vm_note(VM *vm, const char *key, int line, const Param *params, int nparams);
extern bool g_quiet;
void out_write(VM *vm, const char *s, size_t n);
void out_flush(VM *vm);

#endif
