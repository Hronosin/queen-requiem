<p align="center"><img src="docs/logo/logo.svg" width="160" alt="Queen Requiem logo"></p>

# 👑 Queen Requiem

**Languages:** [English](README.md) · [Русский](README.ru.md) · 📜 Specification: [EN](docs/spec.en.md) · [RU](docs/spec.ru.md)

> A language that lets you shoot yourself in the foot — and then shows you exactly where the bullet went.

Queen Requiem (QUEEN for short) is a programming language for people who "don't get programming".
Write in English or Russian (or mix them), and when something breaks, the language explains what
happened in plain words and performs an **autopsy**: what was in memory at the moment of death.

The anti–Gold Experience Requiem: you **always** reach the truth of why you died.

## Ecosystem

| Name | What it is | Status |
|---|---|---|
| **Queen Requiem** | the language | **v1.3** 👑 — [what's new](docs/releases.md) |
| **KING** | the engine that runs your code | **v1**: bytecode VM in C ✅ — the `queen` command |
| **QR Prototype** | KING v0, the Python tree-walker that designed the language | 🫡 retired with honours, [prototype/](prototype/README.md) |
| **Weathergirl** | the standard library | 1.1: core ✅ (text, sequences, math, time), `files` ✅; 1.3: `window` ✅ with sound, `raylib` ✅ (libraries that come with QUEEN) |
| **identity** | the magnifying glass: shows what any value is made of | ✅ |
| **VMOON** | Virtual Machine Of Ordered Nodes — the bytecode VM inside KING v1 (*Very Much Overengineered, Obviously Not*) | ✅ |
| **Episode X** | the garbage collector of KING v1: generational mark-and-sweep (D-029) | 🌗 stage 1: mark-and-sweep ✅ |
| **BRAIN** | JIT compiler | 🌙 someday |

## Running

You need a C compiler (`gcc` or `clang`) and `make`. Nothing else: `queen` is one file with no dependencies.

```bash
cd queen-requiem
make                               # builds ./queen (a few seconds)
./queen examples/07_hello_en.qn    # run a program
./queen                            # interactive mode
```

To use `queen` from any folder: `make install` (copies it to `~/.local/bin`; `make install PREFIX=/usr/local`
for everyone). Then a program can even start itself — the first line is just a comment to QUEEN:

```
#!/usr/bin/env queen
say "hi"
```

## Cheat sheet

```
# a comment                      // this too
/* and this, over many lines —
   /* they nest */, so you can comment out anything */

let score = 0                    # create a variable
score = score + 10               # change it (only an existing one!)
score += 5                       # same, shorter

say "hello"                      # print
say "score:", score              # several values, separated by commas
say "you have {score} points"    # a value right inside the text
let name = ask "Name?"           # ask the user (always returns text)

if score > 10:
    say "a lot"
else if score = 10:              # inside a condition both = and == work
    say "exactly"
else:
    say "not much"

while score < 100:
    score += 1

for each item in ["a", "b"]:
    say item

repeat 3 times:
    say "QUEEN"

func add(a, b):
    return a + b

inspect "aboba"                  # look under the hood: letters → codes → bytes
```

### The signature move: plans ♛

Say *what* you want as a list of moves. QUEEN plays them in order. A move fails only if it crashes,
if a `need` isn't met, or if it `resign`s — you can see every way out in the code. The first move that
works wins; `else:` runs if none did. `inspect` shows the game review.

```
plan get_food:
    move: buy("pizza")
    move: need "bread" in fridge
    move:
        need wallet >= 5
        go_shopping()
    else:
        say "starving tonight"

inspect get_food      # move 1 ✗ (why), move 2 ✗ needed: "bread" in fridge, move 3 ✓ ...
```

### Watchers and tactics

`when` fires every time its condition *becomes* true — an interrupt, not polling.
A `tactic` is a named group of rules you switch on and off.

```
when hp <= 0:
    say "💀 game over"

tactic careful:
    when hp < 40 and potions > 0:
        potions -= 1
        hp += 30

enable careful        # disable careful to switch it off
inspect careful       # how many times each rule fired
```

### Goals (1.5)

Say what you want found, not how to look for it. `inspect` shows how it was found.

```
find h in heroes where h.hp < 30                   # every one that fits — a list
find first h in heroes where h.role == "mage"      # one, or nothing
find h.name for each h in heroes by h.hp first 3   # what to take, in order, at most 3
find a from 1 to 20, b from 1 to 20 where a*a + b*b == 25   # every combination
```

Loops support `break` and `continue`. Logic: `and`, `or`, `not`, `in`, `not in`.
Values: `true`, `false`, `nothing`. Numbers: `+ - * / % **`.
Text: `+` joins, `*` repeats (`"a" * 3` → `aaa`). Lists: `[1, 2, 3]`, `list[0]` (numbering starts at 0, `list[-1]` is the last).
Dictionaries: `{name: "Hronos", gold: 10}` — `hero.gold`, `bag["potion"]`, `for each k, v in bag:`.
`bag["new"] = 1` adds a key; `hero.new = 1` is an error (a dot only changes existing fields, so typos can't create keys).

QUEEN is procedural by default: data + functions. Classes exist too (freedom!), but the language nudges
you to keep them simple:

```
class Unit:
    name = "nobody"          # fields are declared here; obj.typo = 1 is an error
    hp = 100
    func hit(damage):
        self.hp -= damage

class Mage(Unit):            # one parent at most; super.hit(...) calls the parent's version
    mana = 30

let goblin = Unit("goblin", 40)   # no init? values fill the fields in order
```

Inherit more than 3 levels deep and the Queen gives advice (a note, never an error; `--quiet` hides it).

### The core as a real language (1.4)

What C, Rust and Lua have, in QUEEN's words. Old programs keep working, unless they used one of the new words as a name.

```
const SIZE = 16                      # never changes — nor anything inside it
let flags = 0xff & ~4                # bits: & | ~ << >>, numbers 0xff 0b101 0o17
say 17 div 5, 17 % 5                 # 3 2 — whole-number division

func min_max(xs):
    return min(xs), max(xs)          # several values at once
let lo, hi = min_max([4, 1, 9])
lo, hi = hi, lo                      # swap

let max_hp = 100
let hp: from 0 to max_hp = 100       # a promise: an error if hp ever leaves it
let mana: from 0 to 50 clamped = 10  # …or pulled back to the edge
for each i from 1 to 3:              # counting, both ends included
    say i
if hp from 50 to 100:
    say "fine"

let command = "bow"
choose command:                      # or: match
    "bow", "crossbow":
        say "from afar"
    else:
        say "up close"

let heroes = [{name: "Rem", hp: 30}, {name: "Ram", hp: 70}]
say sort(heroes, func(h): -h.hp)     # a function without a name
```

### Weathergirl, the standard library (no `use` needed)

A text and a list are both sequences: where it makes sense, one function takes either, and gives back a
**new** value — only `push`, `remove` and `insert` change their list. Full list: [§12 of the spec](docs/spec.en.md#12-weathergirl-standard-library).

```
length, split, join, number, text, type, keys, values, get, range, min, max, sum, round, random, wait
upper("Straße")              # "STRASSE"        lower, trim, replace, starts, ends, find, count
pad("Rem", 8), pad_left(42, 5)                  # columns
sort(party, by_hp)           # a new list; by_hp is your function   reverse, shuffle, unique, copy
part("requiem", 0, 2)        # "req" — both ends included, like range;   insert(list, 0, x)
sin(30°), cos(pi)            # 0.5, -1 — radians, ° for degrees      tan, angle(dx, dy), in_degrees
abs, sign, sqrt(16) → 4, floor, ceil, clamp(x, 0, 100), log(8, 2) → 3, pi
now(), time(), date(), format_time(3725) → "1:02:05"
```

## Files

```
use files
let game = load("save.json", {"gold": 0})   # no file yet? start fresh
game.gold += 10
save("save.json", game)                      # readable JSON, next to your .qn file
```

Also `read`, `lines`, `write`, `append`, `exists`, `delete`. Relative paths start at the folder of your
program, wherever you launch it from. See `examples/12_save_game.qn` (run it a few times).

## Several files, pointers and C (1.2)

```
as file use "enemies.qn"                 # another .qn file: enemies.spawn("orc"), enemies.count
as file use "enemies.qn" named foes      # the same file under another name (it runs once)

let hp = 10
let p = pointer to hp                    # one kind of pointer, no references
*p -= 3                                  # or p.value -= 3; hp is 7 now
let spawn = pointer to enemies.spawn     # calling a pointer calls what it points at
spawn("goblin")

as library use "libm.so.6" named m:      # a C library: prototypes straight from the header
    double cos(double x);
    double frexp(double x, int *exp);
let e = 0
say m.cos(0), m.frexp(8, pointer to e), e    # 1 0.5 4 — C wrote into e
```

A **Redo file** describes a whole library once, structs included (1.3):

```
// raylib.redo                                as library use "redo/raylib.redo" named rl
library "libraylib.so"                        let v = rl.Vector2(10, 20)     # {x: 10, y: 20}
struct Vector2:                               rl.DrawCircleV(v, 8, rl.RED)
    x, y: float
func DrawCircleV(center: Vector2, radius: float, color: Color)
```

Libraries change, so a Redo file can keep their **version tree** — what came in when, what went away — and a
program can ask for exactly one (`as library use "raylib" named rl version "5.5"`): what isn't in that version
isn't there, and reaching for it says "came in 5.5" or "gone since 5.5" (D-059).

### A window for games (1.3)

`window` (`окно`) comes with QUEEN: a friendly layer on raylib 5.5 or 5.0 (`sudo dnf install raylib`), every name in
English and Russian. The game loop is just a `while`:

```
as library use "window"
window.open(800, 450, "Game")
let x = 400
while window.frame():
    window.clear(window.background)
    window.draw_circle(x, 225, 20, window.red)
    if window.key_down("right"):
        x += 300 * window.frame_time()
```

<p align="center"><img src="docs/img/starfall.png" width="480" alt="Starfall, a QUEEN mini-game"></p>

`examples/13_звездопад.qn` is a whole little game (catch the falling stars) in 50 lines.
`examples/14_паркур.qn` is a one-level platformer: running, jumps that forgive a late press, wall jumps, a
lift, spikes and checkpoints — physics in even steps, so it plays the same at 30 Hz and at 240 Hz. Its sounds
are notes made right in the program, no files: `window.tone("E5", 0.07)` (or `окно.тон("ми5", 0.07)`);
`window.sound("jump.wav")` and `window.music("theme.ogg")` take files.

<p align="center"><img src="docs/img/parkour.png" width="480" alt="Parkour, a QUEEN platformer"></p>

All of raylib's names are there too: `as library use "raylib" named rl`.

Nothing is downloaded behind your back: a file or library is there (by hand or fetched), or it's an
explained error. If C crashes, QUEEN says which function, from which library, on which line — and stops.
Details: spec [§8.18](docs/spec.en.md#818-pointers-since-12), [§8.19](docs/spec.en.md#819-bringing-files-in-as-file-use-since-12), [§15](docs/spec.en.md#15-c-libraries-since-12), [§15.1](docs/spec.en.md#151-redo-files-a-library-in-queens-shape-since-13), [§15.2](docs/spec.en.md#152-libraries-that-come-with-queen-since-13).

## Tests

```bash
./queen test                 # 354/354 passed
./queen test tests/plans     # one folder (or one file)
make test                    # everything: also sanitizers and the differential tests (needs Python 3)
```

Each test is a `.qn` program and a `.out` with its exact expected output — including errors and autopsies.
`queen test` works for your own programs too: put a `.qn` next to the `.out` you expect. CI runs every test
on gcc and clang on every push, and the prototype on Python 3.8–3.13. New feature or bug fix → new test.
`--update` rewrites the expected output, but only after you've read the diff and agree the new output is right.

## Languages

Every human language is just a dictionary in `lang/*.map` on top of the English core (built into `queen`;
`QUEEN_LANG_DIR=lang ./queen …` uses the files directly while you edit them).
All dictionaries work at once, so you can mix languages. Error messages follow *your* language
(`--lang`, `QUEEN_LANG`, or the system locale); what the program prints follows the program.

**Want to code in your native language?** A language pack is ~40 lines. Go ahead, make one.
Just don't whine afterwards about switching keyboard layouts for every bracket and keywords that can't
decline nouns. We warned you. 😏 (Russian ships as an example: `для каждого пункт в покупки:`.)

Show the same program in another language:

```bash
./queen show examples/02_покупки.qn --to en
```

## Philosophy

- **Freedom.** The language doesn't take the gun away. But it doesn't pretend the shot never happened.
- **No silent surprises.** `"5" + 3` is an explained error, not `"53"` like in JavaScript.
  `1` is not `true`. A condition needs true or false, not "something truthy".
- **An error is a lesson.** Where, what, why, how to fix it, and what was in memory.
- **A magnifying glass on everything.** Any value can be taken apart down to its bytes.

## Documentation

- 📜 [Language specification (EN)](docs/spec.en.md) · [Спецификация (RU)](docs/spec.ru.md)
- The English and Russian editions have identical section numbers (§). English is normative.
- 🧠 [Decisions log](docs/decisions.md) — why things are the way they are

## Roadmap

1. ~~Core: variables, conditions, loops, functions, teacher-style errors, inspect~~ ✅ v0.1
2. ~~Plans: moves, fail, resign, game review~~ ✅ v0.2 · ~~clearer: `need`, `else:`~~ ✅ v0.8
3. ~~Watchers and tactics: `when`, `tactic`, `enable`/`disable`~~ ✅ v0.3
4. ~~Dictionaries~~ ✅ v0.4 · ~~Classes (simple on purpose)~~ ✅ v0.5 · ~~classic: `self.x = ...`, `is`~~ ✅ v0.9
5. ~~Tests (golden files, CI)~~ ✅ v0.5.1 · ~~Files~~ ✅ v0.6
6. ~~Freeze v0.x — spec + tests become the contract~~ 🧊 v0.7 (D-025, D-027)
7. ~~KING v1: the engine rewritten in C (C11) as a bytecode VM, passing every test~~ 👑 **v1.0** — [how](king/README.md) · ~~comments `//`, `/* */`~~ ✅
8. ~~Redo files: C libraries with structs, in QUEEN's shape~~ ✅ · ~~`window` — graphics via raylib, mini-games~~ ✅ · ~~version trees~~ ✅ · ~~sound~~ ✅ 👑 **v1.3** · OpenGL (`as api use`)
9. The core as a real language: ~~bits `& | ~ << >>`, `div`, `0xff`~~ ✅ · ~~constants~~ ✅ · ~~unnamed functions~~ ✅ · ~~`choose`/`match`~~ ✅ · ~~several values at once~~ ✅ · ~~ranges and promises (`let hp: from 0 to max_hp`)~~ ✅ 👑 **v1.4** · ~~goals (`find … where …`)~~ ✅ · goal templates
10. ~~Several files (`as file use`), pointers, C libraries (`as library use`)~~ 👑 **v1.2** · manual memory with a watching allocator (D-017)
11. QRDK — the Queen Requiem Development Kit (D-037), with `.qro` build orders
12. BRAIN — JIT. Someday. The Queen is patient.
13. Hero, Execution Clap, Snow Drive — zones for code you don't trust, killed inside the VM without killing it (plan, D-063)
