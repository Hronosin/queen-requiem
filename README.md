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
| **Queen Requiem** | the language | v0.1 ✅ |
| **KING** | the engine that runs your code | v0: tree-walker ✅ → later a bytecode VM |
| **Weathergirl** | the standard library | core ✅, `window`/`sound`/`files` later |
| **identity** | the magnifying glass: shows what any value is made of | ✅ |
| **BRAIN** | JIT compiler | 🌙 someday |

## Running

Only Python 3.8+ is needed. No dependencies.

```bash
cd queen-requiem
./queen examples/07_hello_en.qn    # run a program
./queen                            # interactive mode
```

To use `queen` from any folder:

```bash
mkdir -p ~/.local/bin
ln -s "$PWD/queen" ~/.local/bin/queen
```

## Cheat sheet

```
# a comment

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

Loops support `break` and `continue`. Logic: `and`, `or`, `not`, `in`, `not in`.
Values: `true`, `false`, `nothing`. Numbers: `+ - * / % **`.
Text: `+` joins, `*` repeats (`"a" * 3` → `aaa`). Lists: `[1, 2, 3]`, `list[0]` (numbering starts at 0, `list[-1]` is the last).

Built-in functions (Weathergirl): `length`, `split`, `join`, `number`, `text`, `random`, `push`,
`remove`, `range`, `round`, `min`, `max`, `sum`, `type`, `wait` — see [§12 of the spec](docs/spec.en.md#12-weathergirl-standard-library).

## Languages

Every human language is just a dictionary in `queen_requiem/lang/*.map` on top of the English core.
All dictionaries work at once, so you can mix languages. Show the same program in another language:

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

## Roadmap

1. ~~Core: variables, conditions, loops, functions, teacher-style errors, inspect~~ ✅ v0.1
2. Dictionaries (`{"name": "Hronos"}`), files
3. `use window` — graphics via raylib, mini-games
4. KING v1: bytecode and a virtual machine
5. A bridge to C libraries and an `unsafe` block with manual memory
6. BRAIN — JIT. Someday. The Queen is patient.
