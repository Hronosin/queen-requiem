# 👑 Queen Requiem — releases · выпуски

**Languages:** English below · [Русский](#queen-requiem-14--русский)

## Queen Requiem 1.4 — English

*KING v1, `queen` 1.4.0. Every 1.3 program keeps working — unless it used one of the new words as a name, below.*

**The core as a real language** — what C, Rust and Lua have, in QUEEN's words (D-066 … D-071)
- **Bits:** `&`, `|`, `~` (exclusive or, and flipping: `~a`), `<<`, `>>`, and `&= |= <<= >>=`. They bind tighter than
  comparisons, so `flags & MASK == 0` means what it says. `2^10` gets a hint: a power is `**`, xor is `~`.
- **`a div b`** / `a нацело b`: whole-number division (`//` is a comment in QUEEN).
- **Numbers in other bases:** `0xff`, `0b1010`, `0o17` (with `_`), `text(n, 16)`, `number("ff", 16)`.
- **Constants:** `const SIZE = 16` / `константа`. Deep: nothing inside a constant list or object changes either, and
  every attempt says where the constant was made; `copy(…)` is the way out.
- **Functions without a name:** `sort(heroes, func(h): h.hp)` — one expression, given back.
- **`choose` / `match` / `выбери`:** the first choice that fits runs — values, `is Class:`, `if condition:`,
  `else:`. Nothing fits and no `else` is an error: a forgotten case is a bug.
- **Several values at once:** `return a, b`, `let x, y = …`, `a, b = b, a`. `let price = 1,5` asks whether you meant
  `1.5`.
- **Ranges and promises:** `let hp: from 0 to max_hp = 100` — every write to `hp` is checked, with live edges that
  follow `max_hp`; `clamped` pulls the value to the edge instead. Promises go on variables, parameters and class
  fields; the error shows the line that broke it and the line where the promise was made. Also `for each i from 1
  to 10:` and `if x from 0 to 100:`.

**Errors**
- An error inside a library that comes with QUEEN (`window`, …) points at **your** line that called it, with your
  autopsy; one line says where inside the library it happened (D-064).
- `resign` and `need` work anywhere now, not only in a plan's move: a library can say "error: …", and a plan around
  the call catches it. `message_language()` tells a library which language to speak.
- **Plain text, no emoji** (D-065): `Error`, `Autopsy`, `Path to death`, `Hint:`. A Linux console, old Windows
  terminals and `grep` all read it; colour still does its job in a terminal.

**Incompatibilities**
- New words: `div`, `const`, `choose`, `match`, `from`, `to`, `clamped` (Russian: `нацело`, `константа`, `выбери`,
  `от`, `до`, `прижать`). A program that used one of them as a name needs another name. In C prototypes and .redo
  files they stay ordinary words; `QUEEN_LEVEL=1.0` still speaks exactly 1.0.
- What QUEEN itself prints has no emoji: a script that looked for `💀` should look for `Error`.

**Under the hood:** 450 golden tests, every 1.0 program still compared against the 1.0 prototype, the engine under
ASan/UBSan with the garbage collector at every statement (it found an overflow in the test runner itself — fixed), AArch64 under qemu, a real window under Xvfb. Decisions
D-064 … D-071.

**Next:** goals (`find … where …`); Hero, Execution Clap and Snow Drive — zones for code you don't trust (D-063);
OpenGL.

---

## Queen Requiem 1.4 — русский

*KING v1, `queen` 1.4.0. Все программы 1.3 продолжают работать — если только не брали новое слово в имена, ниже.*

**Ядро как настоящий язык** — то, что есть в C, Rust и Lua, словами QUEEN (D-066 … D-071)
- **Биты:** `&`, `|`, `~` (исключающее или и переворот: `~a`), `<<`, `>>`, а ещё `&= |= <<= >>=`. Они сильнее
  сравнений, поэтому `флаги & МАСКА == 0` значит то, что написано. На `2^10` есть подсказка: степень — `**`, xor — `~`.
- **`a нацело b`** / `a div b`: деление нацело (`//` в QUEEN — комментарий).
- **Числа в других основаниях:** `0xff`, `0b1010`, `0o17` (с `_`), `текст(n, 16)`, `число("ff", 16)`.
- **Константы:** `константа РАЗМЕР = 16` / `const`. Глубокие: внутри константного списка или объекта тоже ничего не
  меняется, и каждая попытка говорит, где константа создана; выход — `копия(…)`.
- **Функции без имени:** `отсортируй(герои, функция(г): г.здоровье)` — одно выражение, которое возвращается.
- **`выбери` / `choose` / `match`:** выполняется первый подходящий вариант — значения, `это Класс:`, `если условие:`,
  `иначе:`. Ничего не подошло и нет `иначе` — ошибка: забытый случай — это баг.
- **Несколько значений сразу:** `верни a, b`, `запомни x, y = …`, `a, b = b, a`. На `запомни цена = 1,5` QUEEN
  спросит, не `1.5` ли имелось в виду.
- **Диапазоны и обещания:** `запомни здоровье: от 0 до макс_здоровье = 100` — каждая запись в `здоровье`
  проверяется, края живые и следуют за `макс_здоровье`; `прижать` вместо ошибки прижимает значение к краю. Обещания —
  у переменных, параметров и полей класса; ошибка показывает строку, которая нарушила, и строку, где обещание дано.
  А ещё `для каждого i от 1 до 10:` и `если x от 0 до 100:`.

**Ошибки**
- Ошибка внутри библиотеки, которая идёт с QUEEN (`окно`, …), показывает **твою** строку, которая её вызвала, с твоим
  вскрытием; одна строка говорит, где внутри библиотеки это случилось (D-064).
- `сдаюсь` и `нужно` работают везде, а не только в ходе плана: библиотека может сказать «ошибка: …», а план вокруг
  вызова её поймает. `язык_сообщений()` подсказывает библиотеке, на каком языке говорить.
- **Обычный текст без смайликов** (D-065): `Ошибка`, `Вскрытие`, `Путь до смерти`, `Подсказка:`. Его читают и
  консоль Linux, и старые терминалы Windows, и `grep`; цвет в терминале по-прежнему делает своё дело.

**Несовместимости**
- Новые слова: `нацело`, `константа`, `выбери`, `от`, `до`, `прижать` (по-английски: `div`, `const`, `choose`,
  `match`, `from`, `to`, `clamped`). Программе, которая брала одно из них в имена, нужно другое имя. В прототипах C
  и файлах .redo они остаются обычными словами; `QUEEN_LEVEL=1.0` по-прежнему говорит ровно на 1.0.
- В том, что печатает сама QUEEN, нет смайликов: скрипту, который искал `💀`, нужно искать `Ошибка`.

**Под капотом:** 450 golden-тестов, каждая программа 1.0 по-прежнему сверяется с прототипом 1.0, движок под
ASan/UBSan со сборщиком мусора на каждой инструкции (он нашёл переполнение в самом запускателе тестов — исправлено), AArch64 под qemu, настоящее окно под Xvfb. Решения D-064 … D-071.

**Дальше:** цели (`найди … где …`); Hero, Execution Clap и Snow Drive — зоны для кода, которому не доверяешь
(D-063); OpenGL.

---

## Queen Requiem 1.3 — English

*KING v1, `queen` 1.3.0. Every 1.0 and 1.2 program keeps working — with one exception, below.*

**Libraries in QUEEN's shape**
- **Redo files** (`.redo`): a C library described once — structs as dictionaries with a maker, constants,
  functions — in QUEEN's own format: `as library use "raylib.redo" named rl` (§15.1, D-056).
- **Lists become C arrays** where a pointer says what it points at (`float *`, `const Vec2 *`, `T[]`), and are
  copied back if C may change them (D-058).
- **Version trees**: a Redo file lists a library's versions as a tree (`after`) and marks what is in which
  (`since`, `gone`); a program asks for one — `as library use "raylib" version "5.5"` — and sees exactly that
  version, or hears why not: "came in 5.5", "gone since 5.5", "this machine has 5.0" (D-059).
- What may stand in `as WHAT use` is one table now, ready for new kinds.

**Libraries that come with QUEEN** (§15.2, D-057, D-062)
- `raylib`: a part of raylib 4.5 / 5.0 / 5.5 under its own names.
- `window` / `окно`: a friendly layer on it, every name in English and Russian — a window, drawing, text with
  Cyrillic, keys and mouse, collisions, and **sound**: `sound`, `music`, `play`, `stop`, `volume`, and
  `tone("ля4", 0.2)` — a note made right in the program, no file. Files are found from the program's folder; no
  sound card means quiet, not broken.
- Two games in `examples/`: Starfall (`13_звездопад.qn`) and Parkour (`14_паркур.qn`) — a one-level platformer
  with wall jumps, a lift, checkpoints and sounds made of notes; it plays the same at 30 and 240 Hz.

**The language**
- `нет` is `false`, in a pair with `да` (D-060). Words of the maps carry the version they came in (`[1.3] …`):
  `QUEEN_LEVEL=1.0` still speaks exactly 1.0.
- **Word forms** (D-061): a phrase with a word in another form — `как библиотекой используй`, `для каждой звезды` —
  is no longer a puzzling error: QUEEN says which form goes there. Forms allow nothing new and reserve nothing.
- `files.full_path` / `полный_путь`: where a path really leads.

**Honest errors, more of them** — a missing library names only this system's files and the command to get them;
a name missing from a Redo library points at the .redo file; `value_not_name` when a value word is used as a name.

**One incompatibility:** `нет` is a value now, so a program that used `нет` as a name gets `value_not_name` —
"«нет» is already a value (ложь)" — and needs another name.

**Under the hood:** 348 golden tests, the same programs compared against the 1.0 prototype (thousands of them,
broken on purpose too), x86-64 (gcc, clang, ASan/UBSan, the garbage collector at every statement), AArch64 under
qemu, a real window and sound under Xvfb with raylib 5.5 and 5.0. Decisions D-056 … D-063.

**Next:** polishing the standard library and the language; then Hero, Execution Clap and Snow Drive — zones for
code you don't trust (D-063, a plan); then OpenGL.

---

## Queen Requiem 1.3 — русский

*KING v1, `queen` 1.3.0. Все программы 1.0 и 1.2 продолжают работать — с одним исключением, ниже.*

**Библиотеки в форме QUEEN**
- **Файлы Redo** (`.redo`): библиотека на C, описанная один раз — структуры как словари со сборщиком, константы,
  функции — в собственном формате QUEEN: `как библиотеку используй "raylib.redo" под именем rl` (§15.1, D-056).
- **Списки становятся массивами C** там, где указатель говорит, на что указывает (`float *`, `const Vec2 *`,
  `T[]`), и копируются обратно, если C может их поменять (D-058).
- **Деревья версий**: файл Redo перечисляет версии библиотеки деревом (`after`) и отмечает, что в какой есть
  (`since`, `gone`); программа просит одну — `как библиотеку используй "raylib" версии "5.5"` — и видит ровно эту
  версию или слышит, почему нет: «появилась в 5.5», «убрали в 5.5», «на этой машине стоит 5.0» (D-059).
- Что может стоять в `как ЧТО используй` — теперь одна таблица, готовая к новым видам.

**Библиотеки, которые приходят с QUEEN** (§15.2, D-057, D-062)
- `raylib`: часть raylib 4.5 / 5.0 / 5.5 под её собственными именами.
- `окно` / `window`: дружелюбный слой над ней, каждое имя по-русски и по-английски — окно, рисование, текст с
  кириллицей, клавиши и мышь, столкновения и **звук**: `звук`, `музыка`, `играй`, `стоп`, `громкость` и
  `тон("ля4", 0.2)` — нота, сделанная прямо в программе, без файла. Файлы ищутся от папки программы; нет звуковой
  карты — значит тихо, а не сломано.
- Две игры в `examples/`: Звездопад (`13_звездопад.qn`) и Паркур (`14_паркур.qn`) — платформер на один уровень с
  прыжками от стен, лифтом, флажками и звуками из нот; на 30 и 240 Гц играется одинаково.

**Язык**
- `нет` — это `ложь`, в пару к `да` (D-060). Слова карт помнят версию, в которой появились (`[1.3] …`):
  `QUEEN_LEVEL=1.0` по-прежнему говорит ровно на 1.0.
- **Формы слов** (D-061): фраза со словом в другой форме — `как библиотекой используй`, `для каждой звезды` — больше
  не загадочная ошибка: QUEEN говорит, какая форма тут нужна. Формы ничего не разрешают и ничего не резервируют.
- `файлы.полный_путь` / `full_path`: куда путь ведёт на самом деле.

**Честных ошибок больше** — нет библиотеки — называются только файлы этой системы и команда, чтобы их поставить; имени
нет в библиотеке из Redo — подсказка про файл .redo; `value_not_name`, когда слово-значение пытаются сделать именем.

**Одна несовместимость:** `нет` теперь значение, так что программа, где `нет` было именем, получит `value_not_name` —
«„нет“ — это уже значение (ложь)» — и ей нужно другое имя.

**Под капотом:** 348 эталонных тестов, сравнение тех же программ с прототипом 1.0 (тысячи, в том числе нарочно
сломанных), x86-64 (gcc, clang, ASan/UBSan, сборщик мусора на каждой команде), AArch64 под qemu, настоящее окно и звук
под Xvfb с raylib 5.5 и 5.0. Решения D-056 … D-063.

**Дальше:** причёсывание стандартной библиотеки и языка; потом Hero, Execution Clap и Snow Drive — зоны для кода,
которому не доверяешь (D-063, план); потом OpenGL.
