# Queen Requiem — Language Specification

**Version:** 1.3 — 👑 (implementation: `queen` 1.3.0, KING v1) · Decisions log: [decisions.md](decisions.md)
**Languages:** [English](spec.en.md) · [Русский](spec.ru.md)

> This document has two equal editions, English and Russian. Section numbers (§) are identical
> in both, so the same rule can be found in either language by its number. If the two editions
> ever disagree, the English edition is normative (the same way English is the canonical core of
> the language itself), and the disagreement is a bug to be fixed in the other edition.

---

## §1 Introduction

### §1.1 Goals

Queen Requiem (short name **QUEEN**) is a general-purpose, dynamically typed, interpreted
programming language. It is designed around three principles:

1. **Freedom.** The language does not forbid things for your own good.
2. **No silent surprises.** When something is ambiguous or wrong, the language stops and says so,
   instead of guessing (e.g. `"5" + 3` is an error, not `"53"`).
3. **Honest feedback.** Every error explains what happened, where, and how to fix it, and runtime
   errors show what was in memory at the moment of failure (§11.3).

Its signature feature is the **plan** (§8.13): instead of spelling out *how* to handle every
failure, you list the moves that could achieve a goal, and the language plays them in order and
keeps a game review of what happened. The vocabulary comes from chess, after the queen.

### §1.2 Components

| Name | Role |
|---|---|
| **Queen Requiem** | the language described here |
| **KING** | the execution engine: v1 is a bytecode VM in C (D-025, D-046); v0, the tree-walking interpreter in Python on which the language was designed, lives on as the QR Prototype |
| **Weathergirl** | the standard library (§12) |
| **identity** | the inspection facility (`inspect`, §8.12) |
| **VMOON** | Virtual Machine Of Ordered Nodes — the bytecode VM inside KING v1 (D-028) |
| **BRAIN** | a future JIT compiler (not part of v0.x) |

### §1.3 Notation

- `code` marks literal source text.
- *MUST*, *MUST NOT*, *MAY* are used in their usual normative sense.
- Examples show English keywords first and Russian keywords second where useful.
- The grammar in Appendix A uses EBNF: `{ x }` = zero or more, `[ x ]` = optional, `|` = choice.

### §1.4 Versioning

The specification version has the form `MAJOR.MINOR`. While `MAJOR` is `0`, any change may be
incompatible. An implementation states which specification version it follows.

**Stability.** Since 1.0 `MAJOR` is `1`: within 1.x the language only grows — a program that works in 1.0
works in every 1.x the same way, and an incompatible change would need 2.0. The golden tests (§13.1) are the
contract. History: 0.7 was frozen as the reference that KING v1 (the C engine) had to match; 0.8 (plans:
`need`, `else:`, D-039), 0.9 (classic classes, D-041), 0.9.1 (file edge cases, D-043) and 1.0 (comments `//`
and `/* */`, D-045) were made in both engines before KING v1 became the implementation (D-046).

---

## §2 Source text

### §2.1 Encoding

A source file is UTF-8 text. A leading byte-order mark (U+FEFF) is ignored. The conventional file
extension is `.qn`.

### §2.2 Lines

Lines end with LF (`\n`); a CR (`\r`) directly before LF is ignored. A statement normally occupies
one line. A line may continue onto following lines only while a `(` or `[` is open (§3.7).

### §2.3 Comments

Comments are ignored. Outside a text literal (since 1.0):
- `#` and `//` start a comment that runs to the end of the line — the same thing, two spellings.
- `/*` starts a block comment that runs to its `*/`: inside a line (`gold = 10 /* start */ + 5`) or over
  many lines. Block comments **nest**: `/* … /* … */ … */` is one comment, so code that already has block
  comments can be commented out as a whole. Inside a block comment only `/*` and `*/` mean anything.
- A line that holds only whitespace and comments is blank (§3.8). A line that starts with a block comment
  and goes on with code (`/* note */ say 1`) is indented where its comment starts.
- After a block comment that **started on an earlier line** closes, the rest of that line may hold only
  comments — unless a `(` or `[` is open — otherwise it's an error `code_after_comment` (the line's indent
  would be unclear).
- A `/*` that never closes is an error at the `/*` that opened it (`comment_unclosed`); a `*/` with no open
  comment is an error (`comment_stray_end`; to multiply and divide write `* /`).

---

## §3 Lexical structure

The source is split into tokens: **names**, **keywords**, **numbers**, **texts**, **operators**,
and the structural tokens **NEWLINE**, **INDENT**, **DEDENT**.

### §3.1 Names

A name starts with a Unicode letter or `_` and continues with Unicode letters, digits or `_`.
Names are **case-sensitive**: `score` and `Score` are different names. Cyrillic and other scripts
are allowed: `счётчик`, `ёжик`, `x_2`.

A word that matches a keyword (§4) is a keyword, not a name, and can't be used as a name.

### §3.2 Keywords

Keywords are written using any language map (§4). Keyword matching is **case-insensitive**
(`IF`, `If`, `if` are the same keyword). A keyword may consist of several words separated by
spaces or tabs on the same line (e.g. `for each`, `для каждого`). When several keyword phrases
could match at the same position, the **longest** one wins.

### §3.3 Numbers

```
number = digit { digit | "_" } [ "." digit { digit } ]
```

`_` may be used to group digits and is ignored (`1_000_000`). A number without a `.` is an
**integer**, with a `.` it is a **fraction**. There is no exponent form and no leading-dot form
(`.5` is not valid; write `0.5`). Letters directly after a number (`1e5`, `3abc`) are a compile-time
error. A negative number is written with unary minus (§6.4).

**Other bases (since 1.4).** A whole number may be written in hexadecimal, binary or octal after a prefix:
`0xff`, `0b1010`, `0o17` (the prefix and the digits in either case; `_` groups digits, `0xFF_FF`). It is the
same number as `255`, `10`, `15` — only the spelling differs, and it is displayed in decimal (§10). A digit that
doesn't belong to the base (`0b102`) or a prefix with no digits (`0x`) is a compile-time error
(`bad_based_number`). For other bases there are `text(n, base)` and `number(t, base)` (§12.1).

### §3.4 Texts

A text literal is enclosed in one of the quote pairs:

| opening | closing |
|---|---|
| `"` | `"` |
| `'` | `'` |
| `«` | `»` |
| `“` | `”` |
| `„` | `“` |

A text literal MUST end on the same line it starts on.

Escape sequences: `\n` (newline), `\t` (tab), `\\`, `\"`, `\'`. A backslash followed by any other
character is kept as-is (both characters).

### §3.5 Interpolation

Inside a text literal, `{expression}` is replaced at run time by the value of the expression,
formatted as by `say` (§10.2). `{{` produces a literal `{` and `}}` produces a literal `}`.
Inside the braces, quotes don't end the text, so `"a {"b"} c"` works.
An unclosed `{` or an invalid expression inside braces is a compile-time error.

```
say "you have {score * 2} points"
скажи "у тебя {очки} очков, {{это скобки}}"
```

### §3.6 Operators and punctuation

```
**  ==  !=  <=  >=  +=  -=  *=  /=
+  -  *  /  %  <  >  =  (  )  [  ]  {  }  ,  :  .
<<=  >>=  <<  >>  |=  &=  |  &  ~                    (since 1.4, §6.13)
```

Two spellings from other languages are compile-time errors with an explanation instead of a surprise
(since 1.4): `^` (a power is `**`, and an exclusive or of bits is `~`; in calculators `2^10` is 1024, in C it
is 8 — QUEEN says neither) and `~=` (not equal is `!=`).

When several operators could match, the longest one is taken (`**` before `*`). Any other
character outside a text or comment is a compile-time error.

### §3.7 Brackets and line continuation

`(` must be closed by `)`, `[` by `]` and `{` by `}`. While a bracket is open, line ends, indentation and blank
lines are ignored, so lists and calls may span several lines. A closing bracket without an opener,
a mismatched pair, or a bracket left open at the end of the file is a compile-time error.

### §3.8 Indentation

Outside brackets, the leading whitespace of every non-blank, non-comment line is its **indent**.
A tab counts as 4 columns, a space as 1. A single indent MUST NOT mix tabs and spaces.

- An indent larger than the current level opens a block (INDENT).
- A smaller indent closes blocks (DEDENT) until it equals an enclosing level; if it matches no
  enclosing level, it is a compile-time error.
- Blank lines and lines with nothing but comments don't affect indentation (§2.3).

The recommended indent is 4 spaces.

---

## §4 Language maps

### §4.1 Principle

The language has one canonical core whose keywords are English. Every human language is a
**map** from its own words onto the canonical keywords. Maps are applied by the lexer, once per
word; everything after the lexer sees only canonical keywords. Therefore programs in different
languages have identical meaning.

### §4.2 Map files

Maps live in `lang/<code>.map` (currently `en` and `ru`). Each line has the form:

```
canonical = word | another word | ...
```

`#` starts a comment. The left side is a canonical keyword or a canonical Weathergirl function
name; the right side lists the accepted spellings. Map files are the **normative source** of the
accepted spellings; the tables in §4.4 are informative copies.

A line may start with a version in brackets — `[1.3] false = нет` — when its spellings came after 1.0
(D-060); `QUEEN_LEVEL=1.0` (the language of 1.0, for comparing with the prototype) skips such lines. A
canonical word may have several lines; the first spelling of its first line is the one a program shows
(`ложь`, not `нет`). New spellings of value words (`true`, `false`, `nothing`) are names no more: a 1.0
program using one as a name gets `value_not_name` from 1.3 on.

**Word forms** (since 1.3, D-061). A `forms:` block lists a word and its other forms, one word a line:

```
forms:
    библиотека: библиотеку, библиотеки, библиотеке, библиотекой, библиотек
    каждый: каждого, каждой, каждую, каждому, каждом, каждая, каждое, каждые, каждых, каждым
```

Forms allow nothing new and reserve nothing: only the spellings on `=` lines are keywords, with no agreement
checked (`повтори 16 раза` is fine — it breaks nothing). They explain. When the words of a multi-word keyword
phrase are there, at least one exactly and the rest as other forms of the phrase's words (`как библиотекой
используй`, `для каждой звезды в звёзды`), the lexer notes it and changes nothing; if a parse error then happens
on that line, it is replaced by `word_form` — "«библиотекой» is the right word in another form: here it's
«библиотеку»", hint: the phrase. If the line parses (`для каждой в список:` — a variable named `каждой`), nothing
happens. The forms are an explicit list, written by hand — no rules that guess; `QUEEN_LEVEL=1.0` ignores them.

### §4.3 Mixing

All maps are active at the same time. A program may mix languages freely, even inside one line.
Consequently, every keyword spelling of every map is reserved everywhere (e.g. `и`, `в`, `да`
can't be used as names even in an English program). The separate words of a multi-word spelling are
not reserved on their own: `each` and `каждого` are ordinary names.

### §4.4 Canonical keywords (informative)

| canonical | English | Русский |
|---|---|---|
| `let` | `let` | `запомни`, `пусть` |
| `if` | `if` | `если` |
| `else` | `else` | `иначе` |
| `while` | `while` | `пока` |
| `for` | `for each`, `for` | `для каждого`, `для` |
| `in` | `in` | `в`, `из` |
| `not` | `not` | `не` |
| `and` | `and` | `и` |
| `or` | `or` | `или` |
| `true` | `true`, `yes` | `правда`, `да` |
| `false` | `false`, `no` | `ложь`, `нет` (since 1.3) |
| `nothing` | `nothing` | `ничего` |
| `func` | `func` | `функция` |
| `return` | `return` | `верни` |
| `break` | `break` | `хватит`, `прервать` |
| `continue` | `continue` | `дальше` |
| `say` | `say` | `скажи` |
| `ask` | `ask` | `спроси` |
| `repeat` | `repeat` | `повтори` |
| `times` | `times` | `раз`, `раза` |
| `inspect` | `inspect` | `лупа` |
| `use` | `use` | `используй` |
| `plan` | `plan` | `план` |
| `move` | `move` | `ход` |
| `resign` | `resign` | `сдаюсь` |
| `need` | `need` | `нужно`, `надо` |
| `when` | `when` | `когда` |
| `tactic` | `tactic` | `тактика` |
| `enable` | `enable` | `включи` |
| `disable` | `disable` | `выключи` |
| `class` | `class` | `класс` |
| `self` | `self` | `сам` |
| `super` | `super` | `родитель` |
| `is` | `is` | `это` |
| `div` | `div` | `нацело` (since 1.4) |
| `const` | `const` | `константа` (since 1.4) |
| `choose` | `choose`, `match` | `выбери` (since 1.4) |
| `from` | `from` | `от` (since 1.4) |
| `to` | `to` | `до` (since 1.4) |
| `clamped` | `clamped` | `прижать` (since 1.4) |

The constructor name `init` (§8.17) is also mapped (`создать` in Russian) but is not a keyword.
So are the words of a goal, `find`, `where`, `by`, `first` (since 1.5, §8.24): QUEEN's words only inside a goal.
Weathergirl function names are listed in §12. Unlike keywords, they are **not** reserved:
they are ordinary names that may be shadowed with `let` (§9.2).

### §4.5 Program language and message language

Each run uses two languages:

- The **program language** is the language the program speaks: it decides how `true`, `false`,
  `nothing`, type names (`type(x)`) and game records are displayed by the program itself. It is
  determined **only by the source**: `en` if the program contains more English-only keyword
  spellings than Russian-only ones, `ru` if the opposite; on a tie, `ru` if the source contains
  Cyrillic letters, otherwise `en`. Therefore a program's output never depends on who runs it or
  where.
- The **message language** is the language of the person reading errors and `inspect` output. It
  is the first of: the `--lang` option; the `QUEEN_LANG` environment variable; the system locale
  (`LC_ALL`, `LC_MESSAGES`, `LANG`) if it is a supported language; the program language.

Values quoted inside messages are shown in the program language, because they are part of the
program.

### §4.6 Translation

Because maps are bijective at the level of canonical keywords, an implementation MAY show a
program in another language by replacing keyword and Weathergirl spellings and leaving all other
text untouched (`queen show`, §13). A name the program makes itself — a variable, parameter, loop
variable, function, method, class, field, plan or tactic — is never translated, even when a Weathergirl
function has the same spelling (`let count = 0` stays `count`); the constructor `init` is QUEEN's word and is.

---

## §5 Values and types

Every value has exactly one of these types:

| type | values | notes |
|---|---|---|
| **number** | integers and fractions | integers have unlimited size; fractions are IEEE 754 64-bit |
| **text** | sequences of Unicode characters | immutable |
| **boolean** | `true`, `false` | not numbers: `true` is not `1`; `type(true)` is `"boolean"` |
| **list** | ordered, mutable sequence of any values | may contain mixed types |
| **dictionary** | mutable mapping from keys (texts or numbers) to values | §6.12 |
| **nothing** | `nothing` | the absence of a value |
| **function** | user functions and Weathergirl functions | |
| **game** | the record of a played plan (§8.13) | created only by `plan` |
| **tactic** | a switchable group of `when` rules (§8.16) | created only by `tactic` |
| **class** | a class (§8.17) | created only by `class` |
| **object** | an object of a class (§8.17) | its type name is the class name |

There is no implicit conversion between types. Conversions are explicit: `number(x)`, `text(x)`.

---

## §6 Expressions

### §6.1 Precedence

From lowest to highest:

| level | operators | associativity |
|---|---|---|
| 1 | `or` | left |
| 2 | `and` | left |
| 3 | `not` (prefix) | — |
| 4 | `=` `==` `!=` `<` `>` `<=` `>=` `in` `not in` `is`, `from … to …` (1.4) | left, see §6.6 |
| 5 | `\|` | left |
| 6 | `~` (exclusive or) | left |
| 7 | `&` | left |
| 8 | `<<` `>>` | left |
| 9 | `+` `-` | left |
| 10 | `*` `/` `%` `div` | left |
| 11 | `-` `~` (prefix) | — |
| 12 | `**` | right |
| 13 | call `f(...)`, index `x[...]`, field/method `x.name` | left |

Levels 5–8 came in 1.4 (§6.13). They sit **above** the comparisons, unlike C: `flags & MASK == 0` means
`(flags & MASK) == 0`, which is what anyone means by it.

Parentheses `( )` group.

### §6.2 Primary expressions

- number literal, text literal (with interpolation, §3.5)
- `true`, `false`, `nothing`
- a name (its value is looked up as in §9.3)
- a list: `[a, b, c]` (a trailing comma is allowed; `[]` is empty)
- a dictionary: `{key: value, ...}` (§6.12; `{}` is empty)
- `ask` with an optional prompt (§6.10)

### §6.3 Arithmetic

| expression | allowed operands | result |
|---|---|---|
| `a + b` | number+number, text+text, list+list | sum / joined text / joined list |
| `a - b` | numbers | difference |
| `a * b` | numbers | product |
| `a * n`, `n * a` | text or list, and a whole number `n ≥ 0` | `a` repeated `n` times |
| `a / b` | numbers, `b ≠ 0` | if both are integers and the division is exact, an integer; otherwise a fraction (`7 / 2` → `3.5`, `6 / 2` → `3`) |
| `a % b` | numbers, `b ≠ 0` | remainder; its sign follows `b` |
| `a div b` | numbers, `b ≠ 0` | division rounded **down** to a whole number (since 1.4): `7 div 2` → `3`, `-7 div 2` → `-4`, `7.5 div 2` → `3`. Always a whole number, and it fits `%`: `b * (a div b) + a % b == a` |
| `a ** b` | numbers | power; `0 ** negative` is a division-by-zero error; a negative number to a fractional power is an error (QUEEN has no complex numbers) |

Any other combination is a runtime error (e.g. `"5" + 3`, `true + 1`). Division or remainder by
zero is a runtime error. Integers never overflow; a fractional result that would be infinite or
undefined (beyond about ±1.8 × 10³⁰⁸) is a runtime error — there is no silent `∞` or `NaN`.
Running out of memory (e.g. `"a" * 10 ** 12`) is a runtime error.

### §6.4 Unary minus

`-x` requires a number.

### §6.5 Logic

`and`, `or`, `not` require **true/false** operands; any other type is a runtime error (there is
no "truthiness": `0`, `""`, `[]` are not false). `and` and `or` short-circuit: the right operand is
evaluated only when needed.

### §6.6 Comparison

- `a == b` and `a = b` (inside an expression `=` means "equals") are **true** when `a` and `b` have
  the same type and equal values. Values of different types are never equal: `1 == true` and
  `"1" == 1` are both `false`. Lists are equal when they have equal lengths and pairwise equal
  items. Dictionaries are equal when they have the same keys with equal values (order doesn't matter).
  Functions are equal only to themselves. A value is always equal to itself, even a list that contains
  itself.
- `a != b` is the negation of `a == b`.
- `<`, `>`, `<=`, `>=` work only on two numbers or two texts (texts compare by character codes).
  Any other combination is a runtime error.
- Comparisons do not chain: `1 < x < 5` compares the result of `1 < x` with `5` and fails.
  Write `1 < x and x < 5` — or, since 1.4, `x from 1 to 5` (both ends included, §8.23).

### §6.7 Membership

- `x in list` is true if some item of the list equals `x` (§6.6).
- `x in text` (where `x` is a text) is true if `x` occurs in the text.
- `key in dict` is true if the dictionary has that key.
- `x not in y` is `not (x in y)`.
- Any other right operand is a runtime error.

### §6.8 Indexing

`x[i]` takes an item of a list or a character of a text (as a one-character text).
`i` must be a whole number (an integral fraction like `2.0` is accepted). Numbering starts at
**0**. Negative indices count from the end: `-1` is the last item. An index outside
`-length … length-1` is a runtime error.

### §6.9 Calls

`f(a, b, ...)` evaluates `f`, then the arguments left to right, then calls `f`. Calling a value
that is not a function is a runtime error. Calling with the wrong number of arguments is a runtime
error (see §8.10 and §12).

### §6.10 `ask`

`ask` or `ask prompt` shows the prompt (one value, like the operand of unary minus: `ask -1` asks
`-1`, and `ask "a" + "b"` means `(ask "a") + "b"`) (formatted as by `say`, followed by a space if it doesn't
end with one), reads one line from the user and returns it as **text**. At end of input it returns
`""`. To get a number, convert explicitly: `number(ask "Age?")`.

### §6.11 Evaluation order

Operands and arguments are evaluated left to right, each exactly once (except where §6.5
short-circuits).

### §6.12 Dictionaries

A dictionary maps **keys** to values. Keys MUST be texts or numbers (not true/false, lists or
dictionaries); values can be anything. Keys keep the order in which they were first added.

```
let hero = {name: "Hronos", gold: 10}       # a bare name before ':' is a text key
let bag  = {"potion": 2, 7: "lucky"}        # any text or number expression works too
let k = "gold"
let d = {(k): 1}                            # parentheses: use the VALUE of a variable as the key
```

- A key appearing twice in one literal is a runtime error. `1` and `1.0` are the same key.
- `d[key]` reads a value; a missing key is a runtime error (with did-you-mean hints).
  `get(d, key, fallback)` (§12) reads without an error.
- (For objects, `.name` reads fields and methods instead, §8.17.)
- `d.name` is the same as `d["name"]` for keys that are valid names and not keywords; on a value that
  is not a dictionary it is a runtime error.
- Writing: see §8.2. `d[key] = v` creates or changes a key; `d.name = v` only changes an **existing**
  field, so a typo can't silently create a new one.
- Lists and dictionaries are shared, not copied: `let b = a` makes `b` the same dictionary as `a`.

### §6.13 Bits (since 1.4)

A whole number is also a row of bits. These operators work on whole numbers only:

| expression | result |
|---|---|
| `a & b` | the bits set in both |
| `a \| b` | the bits set in either |
| `a ~ b` | the bits set in exactly one (exclusive or) |
| `~a` | every bit flipped; the same as `-a - 1` |
| `a << n` | the bits moved `n` places up: `a × 2ⁿ` |
| `a >> n` | the bits moved `n` places down: `a ÷ 2ⁿ` rounded down (`-7 >> 1` is `-4`) |

Numbers are unlimited (§5), so there is no word size: a number behaves as if it had endlessly many bits, and a
negative one is endlessly many ones on the left in two's complement (`-1` is `…1111`, so `-1 & 0xff` is `255`).
Nothing overflows and nothing wraps around: `1 << 100` is 2¹⁰⁰. The answers are Python's.

- A fraction, true/false, a text or anything else that isn't a whole number is a runtime error
  (`bits_whole`) — not even `5.0`; for true/false the hint points at `and`, `or`, `not`.
- `n` in `<<` and `>>` MUST NOT be negative (`shift_negative`); `a >> n` with a huge `n` is `0` or `-1`; a
  result of more than 2⁴⁰ bits is an out-of-memory error, like `**`.
- `x |= m`, `x &= m`, `x <<= n`, `x >>= n` change a variable (§8.2). There is no `~=`: QUEEN reports it, because
  in some languages it means "not equal".

```
let FLAG_A = 0b001
let FLAG_B = 0b010
let flags = FLAG_A | FLAG_B
flags &= ~FLAG_A                       # FLAG_A off
if flags & FLAG_B != 0:
    say "B is on"
say text(flags, 2)                     # 10
```

---

## §7 Program structure

A program is a sequence of statements. Statements are executed in order, top to bottom.

### §7.1 Blocks

Compound statements (`if`, `while`, `for`, `repeat`, `func`, `when`; `plan` and `tactic` are special, §8.13, §8.16) end their header with `:` followed by
a **block**, which is either:

- a NEWLINE followed by one or more indented statements, or
- exactly one statement on the same line after the `:` (an *inline block*):

```
if lives = 0: say "game over"
```

A missing `:` or a missing indented block after `:` is a compile-time error.

### §7.2 Compile time and run time

The whole file is lexed and parsed before anything runs. If any compile-time error is found, the
program does not start and the first error is reported (§11.1).

---

## §8 Statements

### §8.1 `let`

```
let name = expression
запомни имя = выражение
```

Evaluates the expression and binds `name` to it in the **current scope** (§9). If `name` already
exists in the current scope it is rebound. `let` is the only way to create a variable.

### §8.2 Assignment

```
target = expression
target += expression      # also -=  *=  /=, and |=  &=  <<=  >>= (since 1.4)
```

`target` is a name or an index expression `x[i]`.

- For a name: the nearest scope containing the name is updated (§9.3). If no scope contains it,
  it is a runtime error (*"not remembered yet"*) — assignment never creates variables, so a typo
  can't silently create a new one. Assigning to a Weathergirl name without `let` is a runtime error.
- For `x[i]` where `x` is a list: `i` must be a valid index (§6.8). Texts are immutable.
- For `d[key]` where `d` is a dictionary: the key is created if missing (but `d[key] += 1` on a
  missing key is an error, because there is nothing to add to).
- For `obj.field` on an object: see §8.17 (only existing fields).
- For `d.name`: the field MUST already exist; otherwise it is a runtime error that suggests
  `d["name"] = ...` for adding a new one.
- `a op= b` means `a = a op b`, with `a` evaluated once.

### §8.3 Expression statement

An expression on its own line is evaluated and its value discarded (useful for calls). In the
interactive mode (§13) a non-`nothing` value is displayed.

### §8.4 `say`

```
say expr, expr, ...
```

Formats each value as in §10.2 and prints them separated by single spaces, followed by a newline.
`say` with no values prints an empty line.

### §8.5 `if`

```
if condition:
    ...
else if condition:
    ...
else:
    ...
```

The condition MUST evaluate to true/false (otherwise a runtime error). `else if` is `else`
followed by a nested `if`; any number of them may follow. `else` MUST directly follow the block
of an `if` at the same indent.

### §8.6 `while`

```
while condition:
    ...
```

Repeats the block while the condition (true/false, checked before each round) is true.

### §8.7 `for each`

```
for each item in collection:
    ...
для каждого пункт в коллекция:
    ...
```

`collection` must be a list (its items), a text (its characters) or a dictionary (its keys).
With two names, `for each a, b in collection`, the loop gets key and value for a dictionary, and
index and item (character) for a list (text). The loop walks over a
**copy** taken when the loop starts, so changing the list inside the loop doesn't affect the
rounds. Before each round the item is bound to the name in the current scope, as by `let`; the
name keeps its last value after the loop.

`for each i from 1 to 10:` counts over whole numbers (since 1.4, §8.23).

### §8.8 `repeat`

```
repeat count [times]:
    ...
```

`count` must be a whole number ≥ 0 (an integral fraction is accepted). The block runs `count`
times. `times` / `раз` / `раза` is optional decoration.

### §8.9 `break` and `continue`

Inside a loop (`while`, `for`, `repeat`), `break` ends the innermost loop and `continue` skips to
its next round. Using them outside a loop — including inside a function body that is itself inside
a loop — is a compile-time error.

### §8.10 `func` and `return`

```
func name(param1, param2):
    ...
    return value
```

Executing a `func` statement binds `name` in the current scope to a new function. A function is
defined when its statement runs, so it must run before the function is called (recursion works,
because by the time the body runs, the name exists).

A call creates a new scope whose parent is the scope where the function was **defined** (a
closure, §9.4), binds parameters to arguments, and runs the body. The number of arguments MUST
equal the number of parameters. `return expr` ends the call with that value; `return` alone or
reaching the end of the body gives `nothing`. `return` outside a function is a compile-time error.

Nested calls deeper than 400 are a runtime error (runaway recursion).

**A function without a name (since 1.4, D-068).** Where a value goes, `func(params): expression` is a function
too — no name, and its body is that one expression, given back:

```
say sort(heroes, func(h): h.hp)
let double = func(x): x * 2
func adder(n):
    return func(x): x + n
```

It is a closure like any function (§9.4), is displayed as `<function unnamed(x)>`, and is called `unnamed` in a
path to death (§11.3). The expression stays on the `func` line (`unnamed_func_body`); a function that needs more
lines, statements or a `return` of its own is a named `func`. `func(...)` without the colon is
`unnamed_func_colon`. At the start of a line `func` is the statement, so `func(x): x` alone there asks for a name.

### §8.11 `use`

```
use module
```

Switches on a Weathergirl module (§12.2): its functions become available from this point on (in the
Weathergirl scope of this file, so everywhere in it — every file has its own, §8.19). `as module use files`
is the same (since 1.2). Modules already in the core are a no-op. An unknown or
not-yet-implemented module is a runtime error. Using a module's function before `use` is an
unknown-name error whose hint names the module to switch on.

### §8.12 `inspect`

```
inspect expression
```

Prints a description of the value, down to its representation in memory: the type, and for
numbers their binary/byte form (IEEE 754 fields and the exact stored value for fractions), for
texts every character with its code and UTF-8 bytes, for lists every item with its type, for a
game record its game review (§8.13). The
exact layout of this output is informative and may change between versions.

### §8.13 `plan`, `move`, `else`

```
plan name:
    move: <block>
    move: <block>
    ...
    else: <block>          # optional, must be last: what to do if no move worked
```

A plan lists alternative ways (**moves**) to achieve one goal. Its body MUST contain at least one
`move:` and nothing except `move:` blocks and, at most once and last, an `else:` block. Each block
may be inline (`move: buy("bread")`) or indented. (Until 0.8 the last block was called `fail:`; that
word now gives a compile-time error pointing to `else:`.)

Executing a plan:

1. Moves are played in order; the commands of a move run one after another as in any block. A move
   **fails** if, and only if:
   - a runtime error happens inside it (the error is recorded, not reported);
   - it executes `need` (§8.14) with a false condition;
   - it executes `resign` (§8.14).

   Otherwise the move **succeeds**, and the remaining moves are not played. A line that merely gives
   `false` does not fail a move (before 0.8 a one-line move did); the language prints advice
   (§11.5) pointing to `need`. A move that fails because of an unknown name also gets advice: that
   is usually a typo, not a lost move.
2. Effects of a failed move are **not undone**: variables it changed before failing stay changed
   (a move made on the board can't be taken back).
3. If every move failed: when there is an `else:` block it is executed; otherwise the plan itself
   is a runtime error whose report includes the game review.
4. `return`, `break` and `continue` inside a move work as usual and leave the plan; the move counts
   as succeeded.
5. When the plan ends (in any way), `name` is bound in the current scope, as by `let`, to a
   **game** value: the record of which moves were played, how each one ended and why. `inspect name`
   prints this game review; `say name` shows a summary like `<game name: ✓ move 2>` or
   `<game name: ✗ lost>`.

Plans may be nested; an inner plan's failure is a runtime error for the outer move (and so fails
it) unless the inner plan has an `else:` block.

### §8.14 `need` and `resign`

```
need condition
resign
resign reason
```

`need condition` checks a condition (true/false, as for `if`): when it is false the current move
fails, and the game review shows the condition as written (`needed: wallet >= 5`). `resign` fails the
current move on purpose; the optional `reason` (any value) is written into the game review.

Since 1.3 (D-064) both work anywhere but inside a `when`/`tactic` rule. Inside a running move — however deep,
in a function it called — they fail that move, as above. With no move running they are runtime errors: `need`
says `Needed: x > 0 — and it isn't so` (`need_unmet`), `resign reason` says `I resign: reason`
(`resigned_here`; without a reason, `resigned_here_plain`). So `resign` is how a function or a library says "I
can't do this, and here is why" — and a plan around the call can catch it. Under `QUEEN_LEVEL=1.0` outside a
move they stay the compile-time errors of 1.0 (`need_outside`, `resign_outside`).

### §8.15 `when`

```
when condition:
    <block>
```

Executing a `when` statement **arms a rule** in the current scope; it does not run the block.
After **every** statement executed from then on (at any depth), all armed rules are checked in the
order they were armed: a rule **fires** — its block runs in the scope where it was armed — when its
condition is true now and was not true at the previous check. A rule therefore fires once each time
its condition *becomes* true (edge-triggered, like an interrupt), not on every statement while it
stays true. A condition that is already true when the rule is armed fires at the next check.

- The condition MUST be true/false.
- While a rule's block runs, rules are not checked; after it, the check repeats until no rule fires.
  More than 100 such rounds is a runtime error (rules triggering each other forever).
- A rule's block is not part of the program's flow: `return`, `break`, `continue` and `resign` are
  compile-time errors inside it.
- Executing the same `when` statement again in the same scope (e.g. inside a loop) does not create a
  second rule.
- A rule armed inside a function call is disarmed when that call ends. Rules armed in the main scope
  live until the program ends.
- Errors inside a rule are ordinary runtime errors; the autopsy path shows the rule.

### §8.16 `tactic`, `enable`, `disable`

```
tactic name:
    when condition: <block>
    when condition: <block>

enable name
disable name
```

A tactic is a named group of `when` rules (its body MUST contain only `when` statements, at least
one). Executing the `tactic` statement binds `name`, as by `let`, to a **tactic** value that is
**disabled**. `enable name` arms all its rules (with fresh state, so conditions already true fire at
the next check); `disable name` disarms them. Enabling an enabled tactic re-arms it. Using
`enable`/`disable` on something that is not a tactic is a runtime error. `inspect name` shows each
rule with its condition and how many times it fired. A tactic created inside a function call is
disabled when that call ends.

### §8.17 `class`

```
class Name:                    # or: class Name(Parent):
    field = default            # `let field = default` also works
    func method(params):
        ... self.field ...
```

A class body MUST contain only field declarations and `func` methods; a name MUST NOT be declared
twice (as two fields, two methods, or a field and a method). Executing the `class` statement binds
`Name`, as by `let`, to a **class** value.

**Inheritance.** At most one parent, which MUST be a class. The child gets the parent's fields
(first, in the parent's order) and methods; a child field with the same name changes the parent's
default; a child method with the same name overrides the parent's one. A child field MUST NOT reuse a
parent method's name and vice versa. A chain deeper than 3 classes is allowed but produces advice
(§11.5).

**Creating objects.** Calling a class, `Name(...)`, creates an **object**:

1. every field gets its default, evaluated **anew for each object** (so two objects never share a
   default list or dictionary), in the scope where the class was defined plus the fields above it:
   `h = w * 3` works when `w` is declared earlier;
2. if the class or a parent has a method named `init` (or its spelling in a language map, e.g.
   `создать`), it is called with the arguments; otherwise the arguments fill the fields in order of
   declaration, and more arguments than fields is a runtime error. The value `init` returns is ignored.

A field default sees only the fields **above** it (in the parent's order first); a later field is unknown
there.

**Using objects.**

- `obj.field` reads a field; `obj.method` gives the method bound to `obj` (it can be stored and
  called later); `obj.method(args)` calls it. A missing name is a runtime error with did-you-mean.
- `obj.field = v` (and `+=` etc.) changes an **existing** field. Inside the class's own methods,
  `self.name = v` with a new name **creates** the field, as in Python (typically in `init`); anywhere
  else a dot only changes fields that exist, so a typo can't create one (compare dictionaries, §6.12).
  Assigning to a method name is an error.
- `value is Class` is true when the value is an object of `Class` or of one of its children (`mage is
  Unit`); for any other value it is false. The right side MUST be a class (a runtime error otherwise).
- Inside a method, `self` is the object the method was called on, and `super.method(args)` calls
  the version of `method` from the parent of the class where the current method was defined.
  `self` and `super` outside a method are compile-time errors; `super` in a class without a parent
  is a runtime error.
- Objects are shared by reference; `==` is true only for the same object. `type(obj)` gives the
  class name.

---

### §8.18 Pointers (since 1.2)

One kind of pointer, no separate references (D-050). `pointer to PLACE` makes one; a place is a variable,
a list item, a dictionary key or an object's field (`pointer to score`, `pointer to party[0]`,
`pointer to hero["hp"]`, `pointer to hero.hp`). Anything else is an error (`pointer_needs_place`).

- `p.value` and `*p` are the same thing: what the pointer points at. Both read and write:
  `p.value += 1`, `*p = 0`. A pointer has nothing else inside (`p.hp` is an error; `p.value.hp` reaches
  inside). Following something that isn't a pointer is an error (`not_a_pointer`).
- A pointer at a variable points at the variable in the scope that owns it — not at a copy of its value —
  so `func bump(p): *p += 1` changes the caller's variable. Writing through a pointer at a Weathergirl
  name is an error, like assigning to it.
- **Nothing dangles.** A pointer keeps its place alive: a pointer at a local variable stays valid after its
  function has ended. If the place itself goes away — the list got shorter, the key was removed — reading
  through the pointer is an error that says so (`pointer_item_gone`, `pointer_key_gone`); writing through a
  pointer at a missing key puts the key back.
- **Moving.** A pointer at a list item moves along the list: `p + n`, `p - n` (whole numbers). It may stand
  anywhere from `[0]` to one past the end (to compare with) — farther is an error (`pointer_move_range`).
  `p - q` is the distance between two pointers into the same list. Other pointers don't move.
- `p == q` when they point at the same place. A pointer can point at itself (`p = pointer to p`). Text can't
  be pointed into (it never changes).
- A pointer is shown as `<pointer → score>`, `<pointer → [2]>`, `<pointer → ["hp"]>`, `<pointer → Hero.hp>`;
  `type` says `pointer`; `inspect` also shows what's there now. Pointers can't be saved to files.
- A pointer that came from C (§15) is an address: it can be kept, compared and given back to C, but QUEEN
  doesn't look inside (`pointer_from_c`).
- **Calling a pointer calls what it points at**: `let spawn = pointer to enemies.spawn` then `spawn("orc")`.
  No new level appears — a pointer at a pointer at a function still just calls the function, and the call
  follows the variable as it changes. A pointer at an object's method (`pointer to hero.hit`) calls it on
  that object and reads as the bound method; it can't be written through (`assign_method`). A pointer that
  leads back to itself has nothing to call (`pointer_loop`).

### §8.19 Bringing files in: `as file use` (since 1.2)

```
as file use "enemies.qn"                 # its names: enemies.spawn, enemies.count
as file use "enemies.qn" named foes      # the same names, under foes
as module use files                      # the same as `use files`
```

A program can be several files. `as KIND use "NAME"` says what is brought in and from where, so nothing is
guessed and nothing is fetched behind the program's back: the file is already there (put by hand or by a
fetch). The kinds are `file`, `module` (a Weathergirl module, §8.11) and `library` (a C library, §15).
Russian: `как файл используй "враги.qn" под именем враги`. Each `as KIND use` is one phrase (§4), and
`named` is a keyword only right after the name in such a line — elsewhere it stays a name, as in 1.0. So is
`version "…"` (`версии`), which asks a library with a Redo file for one of its versions (§15.1, D-059). The
kinds are one table in `queen` (with their words in the language maps), so a new kind is a line there and a
handler, not a new grammar.

- **Where.** The name is a path in quotes, plain text (no `{…}`). A relative path starts at the folder of
  the file that has the line — not the folder of the main program, not the folder it was launched from.
- **The name it goes by.** Without `named`, the file's name without its folder and extension: `"parts/
  enemies.qn"` → `enemies`. If that isn't a name a program can have (`my-enemies`), it is an error
  (`use_bad_name`) that suggests `named`. The name is made in the current scope, like `let`.
- **Once.** The file's commands run the first time any file brings it in, in a scope of its own (§9.1);
  every later `as file use` of the same file — by any path, under any name — gives the same file without
  running it again. A file that broke while running stays broken (`use_file_failed`); files run only once.
- **Its names** are the ones it makes at its top level (`let`, `func`, `class`): `enemies.spawn(…)`,
  `enemies.count`. They are live — `enemies.count` is the variable itself, and functions of the file change
  it. A name can be changed from outside (`enemies.count = 0`) but not created (`file_no_name`); a name it
  doesn't have is the same error, with a "did you mean". `pointer to enemies.spawn` points at the variable.
- **Its own Weathergirl.** Every file has its own Weathergirl scope: `use files` in one file doesn't switch
  `files` on in another. A file says itself what it uses.
- **Circles** — a file that, through other files, brings in itself (or the main program) — are an error
  (`use_circular`) that shows the circle: `a.qn → b.qn → a.qn`.
- **Errors in another file** show that file's name and line: `Error — parts/enemies.qn, line 7`. The path to
  death says where each step was called from when it isn't the main program: `deep (called on line 4,
  parts/a.qn)`; a file being brought in is a step too: `parts/a.qn (brought in on line 2)`. A mistake in the
  text of a file brought in is reported like one in the main program, with how it was brought in:
  `brought in: main.qn → parts/broken.qn`; a plan can't catch it.
- A missing file (`use_file_missing`), a folder (`use_file_folder`) and a file that isn't UTF-8
  (`use_file_not_utf8`) are runtime errors at the `use` line. A file is shown as `<file parts/enemies.qn>`;
  `type` says `file`; `inspect` lists its names. A module gets no name of its own (`use_module_named`).

### §8.20 `const` (since 1.4)

```
const MAX_HP = 100
константа ЦВЕТА = ["красный", "зелёный"]
```

Like `let` (§8.1), but the name is a **constant**: the value at this moment, forever.

- **The value is a copy that can't change.** A list, dictionary or object is copied deeply (like `copy`, §12.1)
  and the copy is frozen all the way down, so `const SNAPSHOT = party` stays as it was when `party` changes later,
  and nothing — `push`, `insert`, `remove`, `x[i] = …`, `x.name = …`, a method changing `self`, a pointer
  (§8.18) — can change the constant's parts: a runtime error (`frozen_change`), with `copy(…)` as the way to get
  a list you can change. Numbers, texts and functions never change anyway and are not copied. A part read out of a
  constant (`let row = MAP[0]`) is still the constant's: it stays frozen.
- **The name can't change.** `MAX_HP = 1`, `MAX_HP += 1` and writing through `pointer to MAX_HP` are runtime
  errors (`const_assign`) that say on which line (and in which file) the constant was made. So is making the name
  anew in the same scope — `let`, `const`, `func`, `class`, `for each`, `plan`, `tactic`, `named` (`const_again`).
- **Except by its own line:** a `const` line that runs again (in a loop) gives the constant its new value — each
  round has its own constant.
- Inside a function, `let NAME` makes the function's own variable, as always (§9.2); the constant outside is
  untouched. Through `as file use` a file's constants are constants for whoever uses it.
- The autopsy (§11.3) marks constants: `MAX_HP = 100 (constant)`.
- C (§15) gets a constant list as a copy, even through a pointer that isn't `const`: what C writes into it is not
  brought back.

`const` is not allowed inside a class body (fields are the object's own, §8.17). In a .redo file and in C
prototypes (§15) `const` keeps its own meaning there.

### §8.21 `choose` (since 1.4)

```
choose weapon:                       # match weapon: — the same
    "sword": damage = 10
    "bow", "crossbow":
        damage = 6
    is Mage: damage = weapon.mana
    if weapon in magic: damage = 99
    else: damage = 1
```

One of several ways. The expression after `choose` is worked out once; the choices below it are tried from the
top, and the **first** that fits runs its block — only it: no `break`, no falling into the next one. A block goes
after the colon on the same line or indented below it, as with `if`. A choice is:

- **values** separated by commas: fits if the thing `==` one of them (§6.6 — `1` fits `1.0`, lists by their
  items). Each value is worked out only when it is its turn, and not at all once something has fit;
- **`is` Class**: fits if the thing is an object of that class (`is`, §6.6);
- **`if` condition**: fits if the condition is true — for what one comparison can't say;
- **`else`**: fits always; it MUST be the last choice (`choose_after_else`).

**If nothing fits and there is no `else`, it is a runtime error** (`choose_no_match`) that shows what was chosen
by and its value. A case that was forgotten is a bug QUEEN won't hide; when nothing has to happen, say so with a
stub: `else: nothing`. A `choose` with no choices is a compile-time error (`choose_empty`).

`choose` and `match` are both English words for it (§4.4); in Russian `выбери`.

### §8.22 Several values at once (since 1.4)

```
func position():
    return 3, 4                      # the same as return [3, 4]
let x, y = position()
x, y = y, x                          # swap
const W, H = 800, 600
```

- After `return`, `=` of several names, values separated by commas make **one list** of them.
- `let a, b = list` (and `const`, §8.20) takes the list apart: the first name gets the first item, and so on. The
  list MUST have exactly as many items as there are names (`unpack_count`), and it MUST be a list
  (`unpack_not_list`, whose hint shows `return a, b`).
- `a, b = …` gives existing targets (names, `x[i]`, `obj.field`, `*p` — as in §8.2) new values. All the values
  are worked out first, then the targets get them from left to right: `a, b = b, a + b` works, and in
  `i, xs[i] = 2, 99` the index is the new `i`, as in Python. Only `=`: `a, b += 1` is an error (`multi_assign_op`).
- One name with several values (`let point = 3, 4`) is a compile-time error (`one_name_many_values`): a list is
  `[3, 4]`. And `1,5` without a space after the comma there is read as a decimal comma — QUEEN writes `1.5`
  (`decimal_comma`); two numbers are `1, 5`.

### §8.23 Ranges and promises: `from … to …` (since 1.4)

```
let max_hp = 100
let hp: from 0 to max_hp = 100       # a promise: hp stays from 0 to max_hp
let mana: from 0 to 50 clamped = 10  # clamped: pulled to the edge instead of an error
func heal(amount: from 0 to 50): ...
class Hero:
    max_hp = 100
    hp: from 0 to max_hp = 100
for each i from 1 to 10: ...         # counting, both ends included
if x from 0 to 100: ...              # is x between them
```

A **range** is `from a to b`: both ends are included. One end may be left out — `from 0` has no top, `to 10`
no bottom. A range is used in three places:

- **A promise** — after the name in `let NAME: range = value`, after a parameter of a function or method
  (`func f(x: range)`), or after a class field (`field: range = default`). From then on, every value the name gets
  MUST be a number between the edges: by `let`, `=`, `+=` and the others, by taking a list apart (§8.22), as the
  name of `for each`, through a pointer (§8.18), from another file (§8.19), as an object's field (`self.hp -= n`,
  `hero.hp = 5`, a constructor's argument). Not a number is an error (`promise_not_number`); out of range is an
  error (`promise_broken`, for a parameter `param_promise_broken`) that shows the new value, the edges with what
  they are now, and **the line where the promise was made**. For a parameter the error is at the call, on the
  argument that broke it — the caller is who passed the wrong value.
- **A count** — `for each NAME from a to b:` goes over the whole numbers from `a` to `b`, both included; if `a` is
  above `b` it counts down (`from 3 to 1` is 3, 2, 1). Both ends are needed (`for_range_edges`) and they MUST be
  whole numbers (`for_range_whole`); they are worked out once, before the loop. The name gets no promise.
  Counting down is a trap where other languages count nothing: `from 1 to n` with `n` = 0 runs twice (1, 0). So when
  an edge that isn't a written number makes the start exactly one above the end, QUEEN gives advice
  (`range_counts_down`, §11.5), once per line; `range(a, b)` (§12) does the same. Since 1.5 (D-073).
- **A test** — `x from a to b` inside an expression is `true` when `a <= x and x <= b` (with one edge, only that
  side is checked). It stands where comparisons stand (§6.1, level 4) and works on two numbers or two texts, like
  `<` (§6.6); anything else is an error (`cant_compare`).

**The edges are live.** An edge of a promise is an expression (`max_hp`, `level * 10`, `self.gold`, a call), worked
out again **every time** the promise is checked, where the promise was made: a `let`'s edges see the names around
that line, a parameter's edges see the function's earlier parameters, a field's edges see the object's other
fields. So `max_hp = 150` makes room for `hp` from the next write on. Changing an edge doesn't touch the value by
itself — the check happens when the name is written. An edge that is not a number is an error
(`promise_edge_bad`); a bottom edge above the top one is an error (`promise_crossed`).

**`clamped`** after a promise (`прижать` in Russian) changes what happens out of range: the value is pulled to the
nearest edge instead of an error (`mana += 100` gives 50). A value that is not a number is still an error.
`clamped` belongs to promises only; the function `clamp(x, lo, hi)` (§12.1) is a different, older thing.

A new `let` of the name drops its promise, as it makes a new variable. A promise needs one name: not with `const`
(a constant can't change anyway) and not with several names. In C prototypes and .redo files (§15) `from`, `to`
and `clamped` stay ordinary words.

### §8.24 Goals: `find … where …` (since 1.5)

```
let heroes = [{name: "Rem", hp: 30}, {name: "Ram", hp: 70}, {name: "Subaru", hp: 5}]
find h in heroes where h.hp < 50                    # every one that fits: a list
find h.name for each h in heroes where h.hp < 50    # what to take, then "for each"
find first h in heroes where h.hp > 60              # one: the first that fits, or nothing
find h.name for each h in heroes by h.hp first 2    # in order, at most 2
find a from 1 to 20, b from 1 to 20 where a*a + b*b == 25   # every combination
```

A **goal** says what is wanted, not how to look for it (D-013). It is an expression: `find`, then — in this order,
each optional except the sources — `first`, what to take followed by `for each`, the sources, `where` and a
condition, `by` and a key, `first` and how many.

- **A source** is `NAME in X` — the items of a list, the characters of a text, the keys of a dictionary; with two
  names (`k, v in dictionary`, `i, x in list`) as in `for each` (§8.7) — or `NAME from a to b`, whole numbers with
  both edges, as in §8.23. Each name gets its own range: `a, b from 1 to 20` is an error (`goal_range_one_name`).
  Several sources, separated by commas, give **every combination**, the first source changing slowest — like
  `for each` loops one inside the other, in the order written.
- **`where`** keeps the combinations whose condition is `true`; it MUST give `true` or `false`, as in `if`. Without
  `where` every combination fits.
- **What is taken** is the expression before `for each`; without it, the name — or, with several names, the list of
  them in the order written (`[a, b]`).
- **The result** is the list of what was taken from every combination that fits, in the order found; nothing fits —
  an empty list, not an error. `first` at the start gives one thing instead: the first that fits, or `nothing`, and
  the goal stops looking as soon as it has it. `by KEY` puts the result in order of the key, smallest first, equal
  keys in the order found; keys MUST be all numbers or all texts (`goal_by_mixed`). Largest first: `by -x` for
  numbers, or `reverse(…)`. `first N` at the end keeps at most N (a whole number, 0 or more — `goal_limit_bad`);
  without `by` the goal stops as soon as it has N. `first` at the start and at the end together is an error
  (`goal_first_twice`).
- **The names of a goal are its own.** A goal runs like a function without a name, called at once: its names don't
  touch variables of the same name around it, while every name around it can be read. In a path to death it is
  called `find`.
- **`inspect find …`** shows the answer as `inspect` does (§8.12), then the goal's review: its text, how many
  combinations were tried, how many fit, whether it stopped early, what it was put in order by.
- **Words.** `find`, `where`, `by` and `first` (Russian: `найди`, `где`, `по`, `первый` / `первые` / `первое` /
  `первую`) are QUEEN's words only inside a goal: everywhere else they are names, so `let first = 1` works, and
  `find(text, piece)` is still the function of §12. A goal begins where `find` is followed by a name, `[` or `{`.
  `QUEEN_LEVEL=1.0` has no goals.

## §9 Names and scopes

### §9.1 Scopes

There are three kinds of scopes:

1. the **Weathergirl scope**, containing the built-in functions (§12) — one for each file of the program;
2. the **main scope** of the program, whose parent is the Weathergirl scope — and a **file scope** for each
   file brought in with `as file use` (§8.19), whose parent is that file's Weathergirl scope;
3. a **function scope** for each call, whose parent is the scope where the function was defined.

Blocks (`if`, loops) do **not** create scopes.

### §9.2 Shadowing

`let` with a Weathergirl name creates a variable in the current scope that hides the built-in
function there.

### §9.3 Lookup

A name is looked up in the current scope, then in its parent, and so on up to the Weathergirl
scope. If it isn't found anywhere, it is a runtime error.

### §9.4 Closures

A function keeps a reference to the scope where it was defined. It can read and (with plain
assignment) change variables of that scope, even after the defining call has finished.

---

## §10 Displaying values

### §10.1 Rules

| value | displayed as |
|---|---|
| integer | decimal digits: `42`, `-7` |
| fraction | integral fractions below 10¹⁶ as integers (`2.0` → `2`); otherwise the shortest decimal representation of the stored value (`0.1 + 0.2` → `0.30000000000000004`); very large or small ones may use exponent form (`1e+17`), which QUEEN source can't contain yet |
| text | its characters as they are; **inside a list** in double quotes: `["a", "b"]` |
| true/false | `true`/`false` or `правда`/`ложь` (program language, §4.5) |
| nothing | `nothing` / `ничего` |
| list | `[` items separated by `, ` `]`; a list (or dictionary) that contains itself shows the loop as `[...]` (`{...}`) |
| dictionary | `{` `key: value` pairs separated by `, ` `}`, keys shown like list items: `{"gold": 10}` |
| function | `<function name(params)>` |
| game | `<game name: ✓ move N>` or `<game name: ✗ fail>` |
| tactic | `<tactic name: on, N × when>` (`off` when disabled) |
| object | `ClassName{field: value, ...}` |
| class | `<class Name>` |

### §10.2 Where these rules apply

`say`, interpolation (§3.5), `text(x)` and `join` use these rules.

---

## §11 Errors

### §11.1 Compile-time errors

Errors found while lexing or parsing (unknown character, unclosed text or bracket, bad indent,
missing `:`, keyword used as a name, `return`/`break`/`continue` in the wrong place, etc.).
The program does not run.

### §11.2 Runtime errors

Errors found while running (unknown name, assignment without `let`, type mismatch, division by
zero, index out of range, non-true/false condition, wrong argument count, runaway recursion,
etc.). Execution stops at the first runtime error, unless it happens inside a plan's move, which
then simply fails (§8.13). Plans are the only way to handle errors.

### §11.3 Error reports

Every error report MUST contain:

1. the file name and line number;
2. the source line with a marker under the place of the error;
3. an explanation in the message language (§4.5);
4. zero or more hints on how to fix it (e.g. *did you mean…*, ё/е confusion, how to convert);

and every runtime error report additionally contains an **autopsy** (when non-empty):

5. the variables visible at the moment of failure with their values (a constant is marked `(constant)`, since 1.4);
6. the chain of function calls that led there (repeated calls are collapsed: `f ×399`).

Reports are plain text: words, not pictures (since 1.3.x, D-065). Each part is named in the message language —
`Error — file, line N`, `Hint:`, `Autopsy`, `Path to death:` — so a report reads the same in any terminal
(a Linux console without emoji fonts included), lines up under the code and can be searched with `grep`.
In a terminal the parts are coloured (not when `NO_COLOR` is set or the output goes elsewhere). What a
program itself prints is its own business: `say "💀 game over"` stays as written.

An error inside a library that comes with QUEEN (`<queen>/…`, §15.2) is shown at the program's own line that
called into it — what was called is underlined, `window.tone` — and the autopsy shows the program's variables,
not the library's insides. One more line says where in the library it happened: `It happened inside
<queen>/window.qn, line 295 (pitch)` (since 1.3, D-064). A program's own files (`as file use`) are not
libraries: their errors stay where they are.

### §11.4 Exit status

`0` — the program finished; `1` — an error (compile-time, runtime, or file not found);
`2` — wrong command-line usage. Interrupting with Ctrl+C prints a short notice and exits with `1`.

### §11.5 Advice

Some things are allowed but discouraged. For those the language prints **advice** (once per place,
to the error stream, starting with *The Queen's advice*) and keeps running. Advice is never an error and never changes
what a program does. It can be silenced with `--quiet` or `QUEEN_QUIET=1`. Currently advice is given
for class inheritance chains deeper than 3 classes, and (since 1.5) for a worked-out range that counts one step
down, where an empty one was likely meant (§8.23).

### §11.6 No mentor

`--no-mentor` (also `--i-dont-need-a-mentor`, `--без-наставника`, or `QUEEN_NO_MENTOR=1`) is for people who
know what they're doing: error reports drop their hints and no advice is printed. Everything else stays —
what happened, where, the caret, the autopsy and the exit status (D-036).

---

## §12 Weathergirl (standard library)

### §12.1 Core functions

Available without `use`. Each has an English and a Russian name (both always work). A wrong
number of arguments or an argument of a wrong type is a runtime error.

| English | Русский | arguments | result |
|---|---|---|---|
| `length(x)` | `длина` | text, list or dictionary | number of characters / items / keys |
| `split(t)` | `разрежь` | text | list of words split by whitespace |
| `split(t, sep)` | | text, text | list split by `sep`; `sep = ""` splits into characters |
| `join(list)` / `join(list, sep)` | `склей` | list[, text] | items displayed (§10) and joined with `sep` (default `""`) |
| `number(t, base)` | | text, integer 2–36 | a whole number written in that base (since 1.4): `number("ff", 16)` is `255`. A sign, then digits; letters in either case; spaces and `_` are ignored; a prefix that names the same base (`"0xff"` for 16) is allowed. Anything else is an error (`not_a_number_base`) |
| `number(x)` | `число` | number or text | the number. A text must look like a QUEEN number: an optional `+`/`-`, digits, and an optional fractional part after `.` or `,`; spaces and `_` are ignored (`"1 000"`, `"-3,25"`). Anything else (`"nan"`, `"inf"`, `"1e5"`, `".5"`, `""`) is an error, and so is a fraction beyond about ±1.8 × 10³⁰⁸ |
| `text(x)` | `текст` | any | the value displayed as text (§10) |
| `text(n, base)` | | integer, integer 2–36 | the whole number in that base, small letters, no prefix (since 1.4): `text(255, 16)` is `"ff"`, `text(-5, 2)` is `"-101"`. A base outside 2–36 is an error (`base_range`), and so is a number that isn't whole (`base_whole`) |
| `random()` | `случайное`, `случайно` | — | fraction in `[0, 1)` |
| `random(list)` | | list | a random item; an empty list is an error |
| `random(a, b)` | | two integers | random integer from `a` to `b` inclusive (order doesn't matter) |
| `push(list, x)` | `добавь` | list, any | appends `x` to the end; returns `nothing` |
| `remove(list, x)` | `убери` | list, any | removes the first item equal to `x`; an error if there is none |
| `remove(dict, key)` | | dictionary, key | removes the key; an error if there is none |
| `range(n)` | `диапазон` | integer | `[0, 1, …, n-1]` — exactly `n` numbers, matching list indices; a list too long to fit in memory is an out-of-memory error at the call |
| `range(a, b)` | | two integers | from `a` to `b` **inclusive**; descending if `b < a` (advice when it is one step down, §8.23) |
| `round(x)` / `round(x, d)` | `округли` | number[, integer ≥ 0] | rounded half away from zero (`2.5` → `3`, `-2.5` → `-3`), working on the number as displayed (`2.675` → `2.68`); without `d` the result is an integer (an integer comes back unchanged), with `d` a fraction |
| `min(...)` / `max(...)` | `минимум` / `максимум` | one list, or several values | smallest / largest; all numbers or all texts |
| `sum(list)` | `сумма` | list of numbers | the sum, added left to right with `+` (`sum([])` is `0`) |
| `keys(d)` / `values(d)` | `ключи` / `значения` | dictionary | list of keys / values, in order |
| `get(d, key)` / `get(d, key, fallback)` | `возьми` | dictionary, key[, any] | the value, or `fallback` (default `nothing`) if there is no such key |
| `type(x)` | `тип` | any | the type name as text, in the program language (§4.5) |
| `wait(s)` | `подожди` | number ≥ 0 | pauses for `s` seconds |

**Since 1.1.** A text and a list are both sequences, so a function that makes sense for both takes either:
a text looks for a piece of text, a list for an item equal to it (`==`, §6.6). None of these functions
changes its argument — each returns a new value. Positions count characters (a text) or items (a list)
from `0`, like indices (§6.8).

| English | Русский | arguments | result |
|---|---|---|---|
| `upper(t)` / `lower(t)` | `большими`, `заглавными` / `маленькими`, `строчными` | text | the text in capitals / small letters, character by character with Unicode's full mapping (`"ß"` → `"SS"`) |
| `trim(t)` | `обрежь` | text | without whitespace at both ends |
| `replace(x, old, new)` | `замени` | text, text, text / list, any, any | every `old` replaced by `new`, left to right without overlaps; in a list, every item equal to `old`. Looking for an empty text is an error (`empty_needle`) |
| `starts(x, y)` / `ends(x, y)` | `начинается` / `заканчивается` | text, text / list, list | does `x` begin / end with `y` |
| `find(x, y)` | `найди` | text, text / list, any | the position of the first `y` in `x`, or `nothing` if there is none (`find(t, "")` is `0`) |
| `count(x, y)` | `посчитай`, `сколько` | text, text / list, any | how many times `y` is in `x` (in a text, without overlaps; an empty text is an error) |
| `pad(x, n)` / `pad_left(x, n)` | `дополни` / `дополни_слева` | any, integer | `x` shown as text (§10) with spaces added after / before it up to `n` characters — for columns. A longer text stays as it is; `n` is at most 1 000 000 |
| `sort(x)` / `sort(x, key)` | `отсортируй`, `по_порядку` | list or text [, function] | a new list (text) in order, by `<` (§6.6) — or by what `key(item)` returns for each item, called once per item. Stable: equal items keep their order. Items that `<` can't compare are an error (`sort_mixed`) |
| `reverse(x)` | `переверни` | list or text | a new list (text) back to front |
| `shuffle(x)` | `перемешай` | list or text | a new list (text) in random order (Fisher–Yates; `QUEEN_SEED` makes it repeatable) |
| `unique(x)` | `без_повторов` | list or text | a new list (text) with every item only the first time it appears (`==`; `nan` is never a repeat) |
| `part(x, a, b)` | `часть` | list or text, integer, integer | a new list (text) of positions `a` to `b`, **both included** (like `range`); negative positions count from the end. `b` one before `a` gives an empty part; a position outside is an error (`part_range`) |
| `insert(list, i, v)` | `вставь` | list, integer, any | **changes the list:** puts `v` so that afterwards `list[i]` is `v`; `i` from `0` to `length(list)`, negative counts from the end (`-1`: at the end). Gives `nothing` |
| `copy(x)` | `копия`, `скопируй` | any | a deep copy: new lists, dictionaries and objects all the way down; parts that were shared (or contained themselves) are shared the same way in the copy. Texts, numbers and functions never change, so they are not copied |

| `abs(x)` / `sign(x)` | `модуль` / `знак` | number | the size without the sign / `-1`, `0` or `1` |
| `sqrt(x)` | `корень` | number ≥ 0 | the square root; a whole number that is a square gives a whole number (`sqrt(16)` is `4`, of any size). Negative: an error (`sqrt_negative`) |
| `floor(x)` / `ceil(x)` | `вниз`, `округли_вниз` / `вверх`, `округли_вверх` | number | the whole number just below / above (whole numbers stay as they are) |
| `clamp(x, lo, hi)` | `ограничь` | three numbers | `x` kept between `lo` and `hi` (`lo` above `hi` is an error) |
| `log(x)` / `log(x, base)` | `логарифм` | number > 0 [, base > 0, not 1] | the natural logarithm / the logarithm in `base`; a whole power of a whole base is exact (`log(8, 2)` is `3`) |
| `sin(x)`, `cos(x)`, `tan(x)` | `синус`, `косинус`, `тангенс` | angle in **radians** | as in mathematics. An angle that is a whole number of degrees, the way QUEEN writes it (`30°`), gives the textbook value: `sin(30°)` is `0.5`, `cos(90°)` is `0`, `tan(45°)` is `1`; `tan` of a right angle is an error (`tan_infinite`) |
| `angle(dx, dy)` | `угол` | two numbers | which way an arrow from `(0, 0)` to `(dx, dy)` points, in radians (`atan2`; `(0, 0)` gives `0`) |
| `degrees(x)` / `in_degrees(x)` | `градусы` / `в_градусах` | number | degrees turned into radians / radians into degrees |
| `pi` | `пи` | — | the number π (a value, not a function) |
| `now()` | `сейчас` | — | seconds since the program started, a fraction (a steady clock: for games and timing) |
| `time()` / `time(y, m, d[, h, min, s])` | `время` | — / whole numbers | seconds since 1970-01-01 UTC, a fraction / that local moment, a whole number. A moment that doesn't exist (31 February) is an error (`bad_date`) |
| `date()` / `date(seconds)` | `дата` | — / number | the local moment as a dictionary: year, month, day, hour, minute, second, weekday (Monday `1` … Sunday `7`); the keys are in the program language (§4.5): `date()["year"]`, `дата()["год"]` |
| `format_time(seconds)` | `как_время` | number | `"m:ss"`, or `"h:mm:ss"` from an hour on — for timers (whole seconds, rounded down) |
| `message_language()` | `язык_сообщений` | — | the language QUEEN speaks to the human now: `"en"`, `"ru"` (§4.5) — so a library can speak it too (since 1.3) |

**Degrees: `°`.** Angles are radians — the functions' own language. A value followed by `°` (U+00B0) is in
degrees: `sin(90°)`. A number written with `°` is turned into radians once, before the program runs — it costs
nothing. Anything turned while the program runs (`a°`, `degrees(a)`) costs a couple of CPU cycles, and the Queen
says so, once per line, with an old sysadmin's grief (a note, §12.1; `--no-mentor` hides it).

A `key` is any function: one without a name (since 1.4, §8.10) — `sort(party, func(h): h.hp)` — one you named
(`func by_hp(h): return h.hp`, then `sort(party, by_hp)`), or a Weathergirl function: `sort(words, length)`.

### §12.2 Modules

| module | Русский | status |
|---|---|---|
| `text` | `текст` | in the core (no-op `use`) |
| `math` | `математика` | in the core (no-op `use`) |
| `random` | `случайное` | in the core (no-op `use`) |
| `files` | `файлы` | ✅ needs `use files`, §12.3 |
| `window` | `окно` | reserved, not implemented |
| `sound` | `звук` | reserved, not implemented |

### §12.3 Module `files`

Available after `use files` (`используй файлы`). Paths are texts. A **relative path starts at the folder
of the file the line is in** — for one file, the running program's folder (not the folder it was launched
from); in a file brought in with `as file use`, that file's folder (since 1.2); in interactive mode, the
current folder. All files are read and written as UTF-8 text.

| English | Русский | arguments | result |
|---|---|---|---|
| `read(path)` | `прочитай` | text | the whole file as text |
| `lines(path)` | `строки` | text | list of lines, without line endings |
| `write(path, t)` | `запиши` | text, text | creates or **overwrites** the file with `t` |
| `append(path, t)` | `допиши` | text, text | adds `t` to the end (creates the file if needed) |
| `exists(path)` | `существует` | text | true if a file or folder exists there |
| `full_path(path)` | `полный_путь` | text | where the path really leads, absolute; the file needn't exist (since 1.3) |
| `delete(path)` | `удали` | text | deletes a file (not a folder) |
| `save(path, value)` | `сохрани` | text, data | writes the value as human-readable JSON |
| `load(path)` / `load(path, fallback)` | `загрузи` | text[, any] | reads a value saved by `save`; with `fallback`, returns it **only if the file doesn't exist** |

- `write`/`append` accept only text (convert with `text(x)`, or use `save` for lists and dictionaries).
- `save` accepts only data: numbers, texts, true/false, nothing, lists and dictionaries **with text keys**
  (number keys would silently turn into text after `load`, so they are an error). Functions, classes,
  objects and other values are errors that name the exact place, e.g. `hero["skill"]`.
- A missing file, a missing folder, a folder instead of a file, no permission, a non-UTF-8 file, and a
  file that `load` can't understand are runtime errors (so inside a plan's move they just fail the move).
  `load(path, fallback)` does **not** hide a broken file: only a missing one.
- Text is read the way it was meant: line ends `\r\n` and `\r` become `\n`; `lines` also splits at the
  other Unicode line separators.
- The JSON is exactly what Python's `json.dumps(value, indent=2, ensure_ascii=False)` writes (plus a final
  line end), and `load` accepts exactly what `json.loads` accepts, reporting a broken file at the line where
  reading broke. (Since 0.9.1.)
- Lists and dictionaries may be nested at most **1000** levels deep in a file, both ways: deeper values
  aren't saved and deeper files don't load. A list or dictionary that contains itself can't be saved —
  the file would never end. Half of a character written in JSON as a lone `\ud800`…`\udfff` loads as `�`.
  A path that runs through a file (`notes.txt/x`) counts as missing; any other refusal of the system is
  reported with the system's own words. (Since 0.9.1.)

---

## §13 Command line (informative)

```
queen                         interactive mode
queen file.qn                 run a program (also: queen run file.qn)
queen show file.qn --to en    show the program in another language
queen test [dir|file]         run the golden-file tests (§13.1)
queen check file.qn [--ast]   only parse the program (--ast prints the parse tree)
queen version | help
--lang en|ru                  set the message language (QUEEN_LANG works too)
--quiet                       hide advice (§11.5; QUEEN_QUIET=1 works too)
--no-mentor                   no hints and no advice, just the errors (§11.6)
```

In interactive mode each line is run immediately in one persistent main scope; a line ending
with `:` starts a block that ends with an empty line.

---

### §13.1 Tests

`queen test [folder|file]` (default: `tests` in the current folder) runs every `name.qn` under it as a separate process and compares everything it printed
(output and errors, in order) plus its exit code with `name.out`. `name.in` is fed as keyboard input,
`name.args` replaces the command-line arguments (`{file}` stands for the test file), `name.level` runs it at
that language level (`1.0`: a test of 1.0 behaviour that a later version changed, since 1.3). The environment is
pinned (no colours, `C` locale, `QUEEN_SEED=42` for `random`, `TZ=UTC` for `date`) so results don't depend on the machine.
`queen test --update` rewrites `.out` files; it is used only after reading the diff and agreeing that the
new output is correct. `queen test --engine PATH` runs the same tests with another engine — e.g. `prototype/queen`, the Python
prototype — so one set of golden files is the ruler for every engine. A folder named `parts` holds files
the tests bring in (`as file use`): it is copied into every test's sandbox with the test and never run as tests.

---

## §14 Not yet (reserved for the future)

Goals (`find … where …`); **manual memory** — a block where you allocate, read,
write and free bytes yourself, with the language tracking every block (who allocated, who freed,
who touched it after) so out-of-bounds, use-after-free and double free are explained errors and
leaks are reported when the program ends (see decisions log D-017); a sound module; callbacks, fixed
arrays and `...` for C libraries (§15), and an `unsafe` (`опасно`) block with manual memory; the bytecode KING VM and the BRAIN
JIT. Behaviour not described in this document is unspecified.

---

## §15 C libraries (since 1.2)

```
as library use "libm.so.6" named m:
    double cos(double x);
    double frexp(double x, int *exp);      /* the ; is optional */

say m.cos(0)                               # 1
let e = 0
say m.frexp(8, pointer to e), e            # 0.5 4 — C wrote into e
```

`as library use "NAME" [named X]:` (Russian `как библиотеку используй`) loads a C shared library and
makes the functions listed in its block callable as `X.function(…)`. The block holds **prototypes as in a C
header** — the program says what it expects, because a library can't tell (until Redo files exist, D-047).

- **Where.** A name without `/` (`"libm.so.6"`, `"libraylib.so"`) is a library of the system, found the
  system's way. A name with `/` is your own, a path from the folder of the file that has the line
  (`"./libs/libgame.so"`). A path to a library of the system works but gets the Queen's advice: it is found
  by name, a path only works on one machine. Nothing is ever downloaded: a missing library is an error
  (`library_not_there`, `library_missing` with the system's own words).
- **The name it goes by.** Without `named`: the file name without `lib` and from the first dot on —
  `libm.so.6` → `m`, `libraylib.so` → `raylib`.
- **Prototypes.** `RESULT name(TYPE [param], …)`, one per line, `;` optional, C comments allowed; `(void)`
  and `()` take nothing. Types: `void`, `bool`/`_Bool`, `char`, `signed`/`unsigned char`, `short`, `int`,
  `long`, `long long` (with `unsigned`), `float`, `double`, `int8_t`…`uint64_t`, `size_t`, `ssize_t`,
  `intptr_t`, `uintptr_t`, `ptrdiff_t`, `off_t`, `time_t`, `wchar_t`, an `enum` (an `int`), and any type
  followed by `*` — including names QUEEN doesn't know (`FILE *`, `struct window *`). `const`, `volatile`,
  `restrict` are ignored; `int a[]` is `int *a`. Not in a block: structs and unknown typedefs by value
  (`c_type_unknown` — a struct is described in a Redo file, §15.1). Not yet: `long double`, `...`
  (`c_varargs`), functions as parameters (`c_callback`), more values than fit in one call (`c_too_many_args`). A name the library doesn't have is an error
  at its line (`c_no_function`); a name not in the block is `library_no_name`.
- **Values in.** Whole types take whole numbers within the type's range (`c_arg_range`); `float`/`double`
  take any number; `bool` takes true or false. `char *` (and `const char *`) takes text — a copy ending in a
  zero byte (text with a zero character inside is an error) — or `nothing` (NULL). A pointer to a number
  type (`int *`, `double *`…) takes `pointer to x`: C gets a place holding x's value, and what C writes there
  goes back into x after the call. Any pointer type takes a pointer that came from C, or `nothing`.
- **Lists as arrays** (since 1.3, D-058). A pointer that says what it points at (`float *`, `const Vec2 *`,
  `const char **` — not `void *`, not `FILE *`) takes a **list**: C gets an array of its items, each converted
  to the pointed type (an error names the item: `const float *xs, item 2`), with one zeroed item after the
  last, so NULL-terminated arrays work too. If the pointer isn't `const`, what C writes comes back into the
  list's items after the call — the list changes, as `pointer to x` changes x (but never a QUEEN constant's list,
  §8.20: C writes into a copy). The list's length is C's to
  respect: QUEEN can't know how far C writes. A list for `void *` is an error (`c_array_void`): a .redo file can
  say what's inside (`data: float[]`).
- **Values out.** Whole numbers (beyond int64 for big `unsigned long`), fractions (an infinite or NaN result
  is an error, `c_not_finite`), true/false, `nothing` for `void`. `char *` comes back as text (a copy;
  NULL → `nothing`; bytes that aren't UTF-8 → `�`). Any other pointer comes back as a pointer from C (§8.18),
  `nothing` for NULL. QUEEN never frees what C gives: a library's own `free` can be declared and called.
- **Calls.** A C function is shown as `<func double cos(double x) — C, libm.so.6>`; `type` says `func`; it
  can be pointed at and called through a pointer. The library is `<library libm.so.6>`; `inspect` lists its
  functions. What the program printed is flushed before C runs.
- **Crashes.** C can't be checked from QUEEN. If a C function crashes (segmentation fault, bus error,
  arithmetic error, illegal instruction), the program reports which function, from which library, at which
  line, with the autopsy, and stops (`c_crashed`) — a plan can't catch it: memory C touched can't be trusted.
- **Where it works.** x86-64 with Linux, the BSDs or macOS, and AArch64 with Linux or the BSDs
  (`library_platform` elsewhere). Under the hood there is no libffi: on these systems whole numbers/pointers
  and fractions travel in separate registers and the rest on the stack in order, so every function is called
  through one shape — 8 whole, 8 fraction and 16 stack words — laid out the way that machine's ABI wants
  (D-055, D-056).

### §15.1 Redo files: a library in QUEEN's shape (since 1.3)

```
// raylib.redo
library "libraylib.so.550", "libraylib.so"

struct Vector2:
    x, y: float
struct Color:
    r, g, b, a: unsigned char

const RED = Color(230, 41, 55, 255)

func DrawCircleV(center: Vector2, radius: float, color: Color)
func GetMousePosition() -> Vector2
```
```
as library use "redo/raylib.redo" named rl
let v = rl.Vector2(10, 20)                 # {x: 10, y: 20}
rl.DrawCircleV(v, 8, rl.RED)
say rl.GetMousePosition().x
```

A **Redo file** (`.redo`, D-047, D-056) describes a C library once, so programs don't repeat its prototypes.
`as library use "NAME.redo" [named X]` reads it — a path from the folder of the file that has the line, read
once however many times it's used — and has no block under it (`redo_no_block`); without `named` the library
goes by the file's name (`raylib`). A Redo file has five kinds of lines (`redo_unknown_line`); their words are
the format's own and stay free as names in programs:

- `library "FILE", "FILE"…` (`библиотека`) — exactly one line, required (`redo_no_library`): the library it
  was written for, the files to try in order (by name: the system's; with `/`: from the .redo's folder). It is
  loaded **before anything else**, and if none loads, the error stands its ground at that line — the file said
  so up front (`redo_library_missing`). A long list goes into a block: `library:` and one file a line.
  A file may say which version it is: `"libraylib.so.550" version "5.5"` (see Versions below).
- `versions:` (`версии`) — the library's versions, as a tree (see Versions below).
- `struct NAME:` (`структура`) and a block of fields `name: TYPE`, several names a line allowed (`x, y: float`).
  A field may be another struct declared above, or a pointer to anything. Not yet: fixed arrays
  (`redo_array`). A struct can't hold itself by value (`redo_struct_itself`).
- `const NAME = VALUE` (`константа`): a number (a `-` allowed), a text, `true`/`false`/`nothing`, or
  `Struct(values…)` (`redo_const_value`).
- `func NAME(param: TYPE, …) [-> TYPE]` (`функция`): no arrow means `void`.

Types are C's, as in §15, plus the structs of the file, `text` (`const char *`) and, for parameters,
`TYPE[]` — a pointer that takes a list (`data: float[]`, `const` before it if C only reads). A name appears once in a
file (`redo_twice`).

**Structs travel as dictionaries** — procedural: data apart, functions apart. `X.Vector2(10, 20)` is the
struct's **maker**: values fill the fields in order, the rest are zero (`0`, `0.0`, `false`, `nothing`, nested
zero structs), each value checked against its C type (`c_struct_values`). Any dictionary with **exactly** the
struct's fields works too: a missing field (`c_struct_missing`), an extra key (`c_struct_extra`) or something
that isn't a dictionary (`c_struct_not_dict`) is an error that names the field (`Vec2 target, field x`).
Structs come back from C as new dictionaries, fields in order; nested structs nested. A pointer to a struct
(`Vector2 *`) takes `pointer to v`: C gets v's fields (zeros if v is `nothing`), and what C wrote comes back
into v as a new dictionary. Constants are values in the library's names (a struct constant is a dictionary:
changing it changes it for everyone who reads it later; passing it to C never does). A maker is shown as
`<struct Vector2 — C, redo/raylib.redo>`.

**How structs are passed.** Each machine's C rules: on x86-64 a struct of up to 16 bytes is split into
8-byte parts, each going in a whole-number or fraction register by what it holds, and bigger ones are copied
onto the stack; a bigger result comes back through a place the caller gives. On AArch64 a struct of 1–4
fractions of one kind goes in fraction registers, others up to 16 bytes in whole-number registers, bigger ones
as a pointer to a copy; results likewise (x8 for big ones). When registers run out, values go to the stack in
order — up to the words the call shape can fill (`c_too_many_args`, checked when the library is brought in).

**Versions** (D-059). A library changes: functions come, functions go. A Redo file can list the library's
versions as a tree and mark what is in which:

```
library:
    "libraylib.so.550" version "5.5"
    "libraylib.so.500" version "5.0"
    "libraylib.so"

versions:
    "4.5"
    "5.0" after "4.5"
    "5.5" after "5.0"

func IsTextureReady(texture: Texture2D) -> bool gone "5.5"
func IsTextureValid(texture: Texture2D) -> bool since "5.5"
```
```
as library use "raylib" named rl version "5.5"
```

- `versions:` (`версии`) is a block, one version a line. `after "V"` (`после`) names the version it grew from,
  listed above it (`redo_after_unknown`) — so the versions make a tree: a line of releases, and branches beside
  it (`"3.3 core"` and `"3.3 compatibility"`, both after `"3.2"`). A version is listed once (`redo_version_twice`).
- `since "V", …` (`появилась`) and `gone "V", …` (`убрана`) after a `func` or a `const`. "X grew from V" means V
  is X itself, or X's `after`, and so on up the tree. Something is **in** version X when it has no `since` or X
  grew from one of them, and X grew from none of its `gone`. Several `since` are for branches
  (`since "2.0", "1.5 lite"`).
- Every version the file names is one its `versions:` block lists (`redo_version_unknown`,
  `redo_no_versions_block`).

The use line asks for one: `version "5.5"` (`версии "5.5"`) after the name, before or after `named`. Like
`named`, `version` is a keyword only there (1.0 programs keep it as a name). It is for a library with a Redo file
only (`use_version_where`, `use_version_block`), and a version its file lists (`redo_version_not_known`; a file
with no versions: `redo_no_versions`). The file loaded:

1. **A version asked for:** first the files of exactly that version, then of a version that grew from it (5.5 for
   5.0: newer, same line), then the files that name no version — taken at the program's word. A file of any other
   version (older, or on another branch) loads only to say so: `redo_version_mismatch` — "asks for 5.5, and this
   machine has 5.0" — with the hint to update or to ask for what is there. Whatever file loaded, the program sees
   **the version it asked for**.
2. **None asked:** the files in order; the program sees the version of the one that loaded — or, if it names
   none, all the file declares.

What isn't in that version isn't among the library's names, and reaching for it is an error that says why:
`c_since_version` ("came in 5.5", the hint names the version to ask for), `c_gone_version` ("gone since 5.5"),
`c_gone_in_found_library` (5.0 asked for, 5.5 here, and 5.5 took it out). A function with versions that the
loaded file lacks stops nothing when the library is brought in, only when it is used: `c_not_in_found_library`,
or `c_not_in_unknown_version` for a file that names no version; functions without versions are still checked up
front (`c_no_function`). One program, one version of a library: asking the same Redo file for another one later
is `redo_version_conflict` (without `version` the same library is simply given again). A library shows its
version: `<library raylib.redo, 5.5>`.

### §15.2 Libraries that come with QUEEN (since 1.3)

Some names in `as library use "NAME"` are libraries that come inside `queen` itself (D-057): a name without
`/` is looked up there first, then among the system's libraries. They are files like any other — a `.redo`
or a QUEEN program — kept in the binary (`lib/` in the source), so an error in them names them:
`<queen>/window.qn, line 40`. Each still needs its C library on the machine, and says so up front (§15.1).

| Name | What it is |
|---|---|
| `raylib` | `lib/raylib.redo`: a part of raylib under raylib's own names — window, drawing, text and fonts, keys and mouse, collisions, textures, sound and music, colors (`rl.RED`…), a few keys (`rl.KEY_SPACE`…). Versions 4.5, 5.0 and 5.5 (§15.1): `version "5.5"` asks for one. Tries `libraylib.so.550`, `.so.500`, then `.so.450` — that name says no version: it is 4.5's, and also 5.0's when built with CMake (Fedora, Homebrew). Fedora: `raylib`. |
| `window`, `окно` | `lib/window.qn`: a friendly layer in QUEEN on top of `raylib`, every name in English and in Russian. |

**window / окно.** Positions and sizes are pixels from the top-left corner; colors are dictionaries
`{r, g, b, a}`. The game loop is an ordinary `while`: `frame()` shows the frame before, starts a new one and
says whether the window is still open (when it is being closed, it closes it and gives `false`).

```
как библиотеку используй "окно"
окно.открой(800, 450, "Игра")
пока окно.кадр():
    окно.очисти(окно.фон)
    окно.нарисуй_круг(x, 225, 20, окно.красный)
    если окно.зажата("вправо"):
        x += 200 * окно.время_кадра()
```

| English | Русский | What it does |
|---|---|---|
| `open(w, h, title)` | `открой` | opens the window, 60 frames a second; loads a font with Cyrillic if the system has one (else raylib's, English letters only) |
| `frame()` | `кадр` | ends the frame before, starts the next; `false` once the window is closed. Without `open`, opens 800×450 "QUEEN" |
| `close()` | `закрой` | closes the window early |
| `width()`, `height()` | `ширина`, `высота` | the window's size |
| `frame_time()` | `время_кадра` | seconds since the frame before: `x += speed * frame_time()` |
| `clear(color)` | `очисти` | fills the window |
| `draw_circle(x, y, r, color)` | `нарисуй_круг` | |
| `draw_rect(x, y, w, h, color)` | `нарисуй_прямоугольник` | |
| `draw_line(x1, y1, x2, y2, color)` | `нарисуй_линию` | |
| `draw_triangle(x1, y1, x2, y2, x3, y3, color)` | `нарисуй_треугольник` | corners counter-clockwise |
| `write(words, x, y, size, color)` | `напиши` | text; its top-left corner at x, y |
| `text_width(words, size)` | `ширина_текста` | how wide that text would be (`0` for `""`, on every raylib) |
| `use_font(path)` | `шрифт` | letters from a `.ttf`/`.otf` file |
| `color(r, g, b)` | `цвет` | a color, 0…255 each |
| `see_through(color, how)` | `прозрачнее` | the same color, 0 invisible … 1 solid |
| `key_down(name)` | `зажата` | held now: `"left"`/`"влево"`, `"right"`, `"up"`, `"down"`, `"space"`/`"пробел"`, `"enter"`/`"ввод"`, `"a"`…`"z"`, `"0"`…`"9"`, … |
| `key_pressed(name)` | `нажата` | pressed in this very frame |
| `mouse()` | `мышь` | `{x, y}` |
| `clicked()`, `mouse_down()` | `щелчок`, `мышь_зажата` | the left button: clicked in this frame, held |
| `touch(a, b)` | `касаются` | do two shapes touch: a circle `{x, y, r}`, a rectangle `{x, y, w, h}` |
| `sound(path)` | `звук` | a sound from a file (`.wav`, `.ogg`, `.mp3`, `.qoa`), whole in memory — for short sounds |
| `music(path)` | `музыка` | music from a file, played as it goes and round and round; `frame()` keeps it going |
| `tone(note, seconds)` | `тон`, `нота` | a beep made right there, no file: a pitch in hertz (`440`) or a note — `"A4"`, `"ля4"`, `"до#5"`, `"Bb3"` (octave 4 if none) |
| `play(s)`, `stop(s)` | `играй` / `сыграй`, `стоп` / `останови` | a sound plays from the start; music goes on from where it stopped |
| `volume(s, how)` | `громкость` | 0 silent … 1 as it is |
| `white` `black` `red` `green` `blue` `yellow` `orange` `purple` `pink` `gray` `sky` `brown` `gold` `background` | `белый` `чёрный` `красный` `зелёный` `синий` `жёлтый` `оранжевый` `фиолетовый` `розовый` `серый` `голубой` `коричневый` `золотой` `фон` | colors |

An unknown key name is the dictionary's own error, with a "did you mean". Files (sounds, music, fonts) are
found from the program's folder, and a file that isn't there is an error at once, naming it. Without a sound
card everything sound-related still works, quietly — the game goes on (D-062). For everything else, raylib
is right there: `as library use "raylib" named rl`.

---

## Appendix A — Grammar (EBNF)

Keywords are written in canonical form; any spelling from a language map may be used (§4).
`NEWLINE`, `INDENT`, `DEDENT`, `NAME`, `NUMBER`, `TEXT` are tokens from §3.

```ebnf
program     = { NEWLINE | statement } ;

statement   = compound | simple NEWLINE ;
compound    = if_stmt | while_stmt | for_stmt | repeat_stmt | func_stmt | plan_stmt
            | when_stmt | tactic_stmt | class_stmt | choose_stmt ;
simple      = let_stmt | assign | return_stmt | "break" | "continue" | resign_stmt
            | switch_stmt
            | say_stmt | inspect_stmt | use_stmt | expression ;

block       = ":" ( NEWLINE INDENT statement { statement } DEDENT | statement ) ;

if_stmt     = "if" expression block [ "else" ( if_stmt | block ) ] ;
choose_stmt = "choose" expression ":" NEWLINE INDENT choice { choice } DEDENT ;   (* 1.4, §8.21; "match" too *)
choice      = ( expression { "," expression } | "is" expression | "if" expression | "else" ) block ;
while_stmt  = "while" expression block ;
for_stmt    = "for" NAME [ "," NAME ] "in" expression block
            | "for" NAME "from" bit_or "to" bit_or block ;      (* 1.4, §8.23 *)
repeat_stmt = "repeat" expression [ "times" ] block ;
func_stmt   = "func" NAME "(" [ fparam { "," fparam } ] ")" block ;
fparam      = NAME [ ":" promise ] ;                     (* promise: 1.4, §8.23 *)
plan_stmt   = "plan" NAME ":" NEWLINE INDENT
                { "move" block } "move" block [ "fail" block ]
              DEDENT ;                                (* at least one move *)
resign_stmt = "resign" [ expression ] ;              (* only inside a move *)
when_stmt   = "when" expression block ;
tactic_stmt = "tactic" NAME ":" NEWLINE INDENT when_stmt { when_stmt } DEDENT ;
switch_stmt = ( "enable" | "disable" ) NAME ;
class_stmt  = "class" NAME [ "(" NAME ")" ] ":" NEWLINE INDENT member { member } DEDENT ;
member      = [ "let" ] NAME [ ":" promise ] "=" expression NEWLINE | func_stmt ;

let_stmt    = ( "let" | "const" ) NAME { "," NAME } "=" values ;   (* const, several names: 1.4, §8.20, §8.22 *)
            | "let" NAME ":" promise "=" expression ;              (* 1.4, §8.23 *)
assign      = target ( "=" | "+=" | "-=" | "*=" | "/=" | "|=" | "&=" | "<<=" | ">>=" ) expression   (* the last four: 1.4 *)
            | target "," target { "," target } "=" values ;              (* 1.4, §8.22 *)
values      = expression { "," expression } ;            (* several: a list (1.4) *)
target      = ( NAME | "self" ) { call_suffix | index_suffix | attr_suffix } ;        (* must end as a name or an index *)
return_stmt = "return" [ values ] ;
say_stmt    = "say" [ expression { "," expression } ] ;
inspect_stmt= "inspect" expression ;
use_stmt    = "use" NAME
            | "as" "module" "use" NAME
            | "as" "file" "use" STRING [ "named" NAME ]
            | "as" "library" "use" STRING [ "named" NAME ] ":" NEWLINE INDENT
                  { C_PROTOTYPE [ ";" ] NEWLINE } DEDENT       (* 1.2: each "as … use" is one phrase, §4; §15 *)
            | "as" "library" "use" STRING use_extras ;        (* a .redo file, or a library that comes with QUEEN *)
use_extras  = [ "named" NAME ] [ "version" STRING ]
            | "version" STRING "named" NAME ;                  (* 1.3, D-059: "version" is a keyword only here *)

expression  = or_expr ;
or_expr     = and_expr { "or" and_expr } ;
and_expr    = not_expr { "and" not_expr } ;
not_expr    = "not" not_expr | comparison ;
comparison  = bit_or ( range | { ( "==" | "=" | "!=" | "<" | ">" | "<=" | ">=" | "in" | "not" "in" | "is" ) bit_or } ) ;
range       = "from" bit_or [ "to" bit_or ] | "to" bit_or ;   (* 1.4, §8.23 *)
promise     = range [ "clamped" ] ;
bit_or      = bit_xor { "|" bit_xor } ;                  (* bits: 1.4, §6.13 *)
bit_xor     = bit_and { "~" bit_and } ;
bit_and     = shift { "&" shift } ;
shift       = sum { ( "<<" | ">>" ) sum } ;
sum         = product { ( "+" | "-" ) product } ;
product     = unary { ( "*" | "/" | "%" | "div" ) unary } ;   (* div: 1.4 *)
unary       = "-" unary | "~" unary | power ;
power       = postfix [ "**" unary ] ;
postfix     = primary { call_suffix | index_suffix | attr_suffix } ;
call_suffix = "(" [ expression { "," expression } ] ")" ;
index_suffix= "[" expression "]" ;
attr_suffix = "." NAME ;
primary     = NUMBER | TEXT | "true" | "false" | "nothing" | NAME
            | "self" | "super" "." NAME                   (* only inside a method *)
            | "func" "(" [ NAME { "," NAME } ] ")" ":" expression   (* a function without a name: 1.4, §8.10 *)
            | "(" expression ")"
            | "[" [ expression { "," expression } [ "," ] ] "]"
            | "{" [ pair { "," pair } [ "," ] ] "}"
            | "ask" [ unary ]
            | goal ;                                     (* 1.5, §8.24 *)
goal        = "find" [ "first" ] [ expression "for" ] source { "," source }
              [ "where" expression ] [ "by" expression ] [ "first" bit_or ] ;   (* find/where/by/first: words only here *)
source      = NAME [ "," NAME ] "in" bit_or | NAME "from" bit_or "to" bit_or ;
pair        = ( NAME | expression ) ":" expression ;   (* a bare NAME before ":" is a text key *)

(* a .redo file, §15.1 (since 1.3); its words are the format's own: library/библиотека, struct/структура,
   const/константа, versions/версии, after/после, version/версия, since/появилась, gone/убрана;
   func is the keyword *)
redo_file   = { "library" ( lib_file { "," lib_file } NEWLINE
                          | ":" NEWLINE INDENT { lib_file [ "," ] NEWLINE } DEDENT )
              | "versions" ":" NEWLINE INDENT { STRING [ "after" STRING ] NEWLINE } DEDENT
              | "struct" NAME ":" NEWLINE INDENT { NAME { "," NAME } ":" C_TYPE NEWLINE } DEDENT
              | "const" NAME "=" redo_value { mark } NEWLINE
              | "func" NAME "(" [ param { "," param } ] ")" [ "->" C_TYPE ] { mark } NEWLINE } ;
lib_file    = STRING [ "version" STRING ] ;
mark        = ( "since" | "gone" ) STRING { "," STRING } ;    (* 1.3, D-059 *)
param       = NAME ":" C_TYPE { "[" "]" } ;      (* T[] is T *: it takes a list (1.3, D-058) *)
redo_value  = [ "-" ] NUMBER | STRING | "true" | "false" | "nothing"
            | NAME "(" [ redo_value { "," redo_value } ] ")" ;
```

A statement is recognised as an assignment when, after a name and any call/index suffixes, the
next token is an assignment operator; otherwise it is an expression statement.
