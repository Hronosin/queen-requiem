# Decisions log · Журнал решений

**Why this file exists.** The author's memory is bad and the AI's conversation context is not infinite.
Every decision that shaped the language goes here, with the reason, so nobody has to re-argue it.
Newest at the bottom. To change a decision, add a new entry that supersedes the old one — don't edit history.

**Зачем этот файл.** Память у автора плохая, а контекст разговора у ИИ не бесконечный. Каждое решение,
которое сформировало язык, записывается сюда вместе с причиной, чтобы его не приходилось обсуждать заново.
Новые записи — внизу. Чтобы поменять решение, добавь новую запись, которая отменяет старую, а историю не трогай.

Format · Формат: `D-NNN — title · название (date)`, then EN, then RU.

---

### D-001 — English core, languages are maps · Английское ядро, языки — это карты (2026-11-30)

**EN.** The canonical keywords are English. Every human language is a dictionary (`lang/*.map`) applied
once per word by the lexer; nothing after the lexer knows which language was used. All maps are active
at once, so languages can be mixed. Consequence: free translation of a whole program (`queen show`).
**RU.** Канонические ключевые слова английские. Каждый человеческий язык — словарь (`lang/*.map`), который
лексер применяет по разу на слово; после лексера никто не знает, на каком языке написан код. Все карты
работают одновременно, языки можно смешивать. Следствие — бесплатный перевод программы (`queen show`).

### D-002 — Names · Имена (2026-11-30)

**EN.** Language: **Queen Requiem** (QUEEN), after Kanaria's songs "QUEEN" and "Requiem". Engine: **KING**,
JIT: **BRAIN**, inspection: **identity** (also Kanaria songs). Standard library: **Weathergirl** (the name of
the whole library; its modules have boring obvious names like `text`, `math`, `window`). Extension: `.qn`.
**RU.** Язык — **Queen Requiem** (QUEEN), в честь песен Канарии «QUEEN» и «Requiem». Движок — **KING**,
JIT — **BRAIN**, осмотр значений — **identity** (тоже песни Канарии). Стандартная библиотека — **Weathergirl**
(имя всей библиотеки; модули внутри называются скучно и очевидно: `text`, `math`, `window`). Расширение — `.qn`.

### D-003 — Freedom with honest feedback · Свобода с честной обратной связью (2026-11-30)

**EN.** Not Rust (forbid everything), not C (allow everything silently): you may shoot yourself in the foot,
but the language always shows where the bullet went. "Anti–Gold Experience Requiem: you always reach the
truth." Hence: no implicit type conversions, `1` is not `true`, conditions need true/false, equality is
type-strict.
**RU.** Не Rust (всё запретить) и не C (всё молча разрешить): стрелять себе в ногу можно, но язык всегда
покажет, куда улетела пуля. «Анти-Gold Experience Requiem: ты всегда достигаешь истины». Отсюда: никаких
неявных преобразований типов, `1` — не `правда`, условию нужна правда/ложь, равенство строгое по типам.

### D-004 — Teacher errors and autopsy · Учительские ошибки и вскрытие (2026-11-30)

**EN.** Every error: where, what, why, how to fix (did-you-mean, ё/е confusion, conversion hints). Runtime
errors also print an autopsy: variables in memory at the moment of death and the call path.
**RU.** Каждая ошибка: где, что, почему, как починить (может, ты имел в виду; путаница ё/е; подсказки по
преобразованию). Ошибки во время работы ещё и печатают вскрытие: переменные в памяти в момент смерти и путь вызовов.

### D-005 — `let` creates, `=` only changes · `запомни` создаёт, `=` только меняет (2026-11-30)

**EN.** Assignment never creates a variable, so a typo can't silently create a new one. Inside an expression
`=` means "equals" (`if x = 5:`), because beginners write it that way; `==` also works.
**RU.** Присваивание никогда не создаёт переменную, поэтому опечатка не создаст новую молча. Внутри выражения
`=` значит «равно» (`если x = 5:`), потому что новички пишут именно так; `==` тоже работает.

### D-006 — Indexing from 0 · Нумерация с 0 (2026-11-30)

**EN.** Lists start at 0 like nearly every other language and like memory offsets. `range(n)` = `0..n-1`
(exactly n numbers, matching indices); `range(a, b)` is inclusive on both ends, because that's how people say it.
**RU.** Списки с 0, как почти везде и как смещения в памяти. `диапазон(n)` = `0..n-1` (ровно n чисел, как
номера элементов); `диапазон(a, b)` включает оба конца, потому что так говорят люди.

### D-007 — Blocks by indentation · Блоки отступами (2026-11-30)

**EN.** `:` plus indent, like Python. A tab = 4 columns; mixing tabs and spaces in one indent is an error.
Inline blocks allowed: `if x: say 1`.
**RU.** `:` и отступ, как в Python. Таб = 4 колонки; смешивать табы и пробелы в одном отступе — ошибка.
Строчные блоки разрешены: `если x: скажи 1`.

### D-008 — Foundation first: a slow, dumb, reliable KING · Сначала фундамент: медленный, тупой и надёжный KING (2026-11-30)

**EN.** v0 is a Python tree-walking interpreter with no dependencies. Later: bytecode VM, then the BRAIN JIT,
a C bridge and an `unsafe` block. The whole file is parsed before running.
**RU.** v0 — интерпретатор на Python, обходящий дерево, без зависимостей. Потом: байткод-VM, затем JIT BRAIN,
мост к C и блок `опасно`. Весь файл разбирается до запуска.

### D-009 — School rounding · Округление по-школьному (2026-11-30)

**EN.** `round(2.5)` is `3`, not Python's banker's `2`: the language is for humans.
**RU.** `округли(2.5)` — это `3`, а не «банковское» `2` из Python: язык для людей.

### D-010 — Bilingual docs, English normative · Документация на двух языках, нормативна английская (2026-11-30)

**EN.** Spec and docs exist in English and Russian with identical § numbers. If they disagree, English wins
(mirrors D-001) and the other edition gets fixed. The spec is the project's memory, not a frozen standard.
**RU.** Спека и документация есть на английском и русском с одинаковыми номерами §. При расхождении побеждает
английская (зеркало D-001), а другую редакцию правят. Спека — это память проекта, а не застывший стандарт.

### D-011 — Native-language keywords are a pack, not the default · Родные ключевые слова — это пакет, а не умолчание (2026-11-30)

**EN.** Writing code in Russian turned out to be painful: switching keyboard layouts for every bracket,
grammatical cases that keywords can't follow ("для каждого пункт в покупки"), and the everyday meaning of
words getting in the way. The Russian map stays as a language pack and an easter egg ("make your own
language pack — just don't whine afterwards"). Examples and docs use English syntax by default from v0.2 on.
The real value of localization is in **messages**, not keywords.
**RU.** Писать код на русском оказалось больно: переключение раскладки ради каждой скобки, падежи, которые
ключевые слова не умеют («для каждого пункт в покупки»), бытовой смысл слов мешает. Русская карта остаётся
языковым пакетом и пасхалкой («делай свой языковой пакет, только потом не ной»). Примеры и документация с v0.2
по умолчанию на английском синтаксисе. Настоящая польза локализации — в **сообщениях**, а не в ключевых словах.

### D-012 — Program language vs message language · Язык программы и язык сообщений (2026-11-30)

**EN.** Supersedes the single "display language" of spec 0.1. What the program prints (`true`, type names)
follows only the source, so output never depends on who runs it. Errors and `inspect` follow the reader:
`--lang` → `QUEEN_LANG` → system locale → program language.
**RU.** Заменяет единый «язык отображения» из спеки 0.1. То, что печатает программа (`правда`, названия типов),
зависит только от исходника, поэтому вывод не зависит от того, кто запускает. Ошибки и `лупа` — для читателя:
`--lang` → `QUEEN_LANG` → системная локаль → язык программы.

### D-013 — Signature: chess tactics · Фирменная фишка: шахматная тактика (2026-11-30)

**EN.** QR's recognizable thing is saying *what you want* rather than *how*, with chess vocabulary (after the
queen). Order: **plans** first (v0.2), then **watchers/tactics** (`when` rules, switchable groups), then
**goals** (`find … where …`). Every piece of "magic" must be reviewable: `inspect` shows the game review.
Chess words are used only when they carry real semantics — no gimmicks.
**RU.** Узнаваемая фишка QR — говорить, *что* хочешь, а не *как*, шахматным словарём (в честь ферзя). Порядок:
сначала **планы** (v0.2), потом **наблюдатели/тактики** (правила `когда`, включаемые группы), потом **цели**
(`найди … где …`). Любая «магия» должна быть разбираемой: `лупа` показывает разбор партии. Шахматные слова —
только когда за ними реальный смысл, без украшательства.

### D-014 — Plans: moves, fail, resign; no take-backs · Планы: ходы, провал, сдаюсь; ходы назад не берут (2026-11-30)

**EN.** A move fails on a runtime error, on a lone expression that gives `false`, or on `resign`. Failed moves
are **not** rolled back (simple and honest; rollback may come later as an explicit feature). With no `fail:`
block, a lost plan is an error that carries the game review. Plans are the only error handling — there is no
separate try/catch.
**RU.** Ход проваливается при ошибке во время работы, при одиночном выражении, давшем `ложь`, или при `сдаюсь`.
Проваленные ходы **не** откатываются (просто и честно; откат может появиться позже как явная фича). Без блока
`провал:` проигранный план — ошибка с разбором партии внутри. Планы — единственная обработка ошибок, отдельного
try/catch нет.

### D-015 — `when` is edge-triggered and checked after every statement · `когда` срабатывает по фронту и проверяется после каждой команды (2026-12-01)

**EN.** A rule fires when its condition *becomes* true, not while it stays true — like a hardware interrupt,
not polling, and it can't spam. Rules are checked after every statement (simple and predictable; fast enough
for v0). An already-true condition fires right after arming. A rule's block is not part of the program's flow,
so `return`/`break`/`continue`/`resign` are forbidden inside. Re-running the same `when` doesn't duplicate it.
Rules die with the function call that armed them. Endless cascades stop after 100 rounds with an error.
**RU.** Правило срабатывает, когда условие *становится* истинным, а не пока оно истинно — как аппаратное
прерывание, а не опрос, и спамить оно не может. Правила проверяются после каждой команды (просто и предсказуемо;
для v0 достаточно быстро). Уже истинное условие срабатывает сразу после взвода. Блок правила — не часть хода
программы, поэтому `верни`/`хватит`/`дальше`/`сдаюсь` внутри запрещены. Повторный `когда` не дублирует правило.
Правила умирают вместе с вызовом функции, который их взвёл. Бесконечные каскады останавливаются после 100 кругов.

### D-016 — Tactics start disabled · Тактики создаются выключенными (2026-12-01)

**EN.** A plain `when` is "define and forget" and is armed immediately. A `tactic` exists to be switched, so it is
created **off** and turned on with `enable`. Enabling re-arms with fresh state. `inspect` shows how often each rule
fired — the tactic's version of the game review (D-013: all magic must be reviewable).
**RU.** Обычный `когда` — «объявил и забыл», он взводится сразу. `тактика` существует, чтобы её переключали,
поэтому создаётся **выключенной** и включается через `включи`. Включение перевзводит правила с чистого листа.
`лупа` показывает, сколько раз сработало каждое правило — тактическая версия разбора партии (D-013: любая магия
должна быть разбираемой).

### D-017 — Manual memory: planned, not now · Ручная память: в планах, не сейчас (2026-12-01)

**EN.** By default memory is automatic. Planned: a block (name TBD: `by hand` / `руками`, `unsafe` / `опасно`, or
a chess word with real meaning) where you `allocate`, `read`, `write` and `free` bytes yourself. Because the
allocator is ours, the language tracks every block — who allocated it, who freed it, who touched it after — so
out-of-bounds, use-after-free and double free are teacher errors with an autopsy, leaks are grumbled about at the
end of the program, `inspect` shows a hex dump, and memory errors inside a plan's move just fail the move.
While KING is in Python this is a simulated byte heap; when KING moves to C it becomes real memory, and the
checks become a debug mode (fast and dangerous in release, watched byte by byte in debug). Deferred because it
doesn't affect the core and the core still lacks dictionaries and files.
**RU.** По умолчанию память автоматическая. В планах — блок (название не выбрано: `by hand` / `руками`,
`unsafe` / `опасно` или шахматное слово с честным смыслом), где ты сам делаешь `allocate`, `read`, `write` и
`free`. Раз аллокатор наш, язык следит за каждым блоком — кто выделил, кто освободил, кто полез после, — так что
выход за границу, чтение после освобождения и двойное освобождение — учительские ошибки со вскрытием, на утечки
язык ворчит в конце программы, `лупа` показывает hex-дамп, а ошибка памяти внутри хода плана просто проваливает
ход. Пока KING на Python, это симуляция байтовой кучи; когда KING переедет на C, память станет настоящей, а
проверки — отладочным режимом (в релизе быстро и опасно, в отладке — слежка за каждым байтом). Отложено, потому
что на ядро не влияет, а в ядре ещё нет словарей и файлов.

### D-018 — A chimera on purpose · Химера — это нормально (2026-12-01)

**EN.** QR borrows freely: Python's indentation, Lua's simplicity, Prolog/SQL-style goals, event rules like
hardware interrupts, C-style manual memory, chess vocabulary. That's fine and fun. What keeps the chimera one
animal is the character: freedom + honest review. Every new feature must answer "how does the user see what
happened?" (game review, rule counters, autopsy, hex dump).
**RU.** QR свободно заимствует: отступы из Python, простоту Lua, цели в духе Prolog/SQL, правила-события как
аппаратные прерывания, ручную память как в C, шахматный словарь. Это нормально и весело. Химеру делает одним
зверем характер: свобода + честный разбор. Каждая новая фича должна отвечать на вопрос «как пользователь увидит,
что произошло?» (разбор партии, счётчики правил, вскрытие, hex-дамп).

### D-019 — Procedural-primitive on purpose · Процедурно-примитивный — намеренно (2026-12-01)

**EN.** QUEEN is data + functions. No classes, inheritance, methods or interfaces — a "record" is just a
dictionary, behaviour is just functions. This is the author's own style (procedural, simplest option that
works, room to grow) and it keeps the language explainable to a beginner. New features build on this,
not around it. Also: we do what's needed before what's next on the roadmap (dictionaries jumped ahead of goals).
**RU.** QUEEN — это данные + функции. Никаких классов, наследования, методов и интерфейсов: «запись» — это
просто словарь, поведение — просто функции. Это собственный стиль автора (процедурно, самый простой
рабочий вариант, с запасом на рост), и так язык остаётся объяснимым новичку. Новые фичи строятся на этом,
а не в обход. А ещё: сначала делаем нужное, потом следующее по плану (словари обогнали цели).

### D-020 — Dictionaries: brackets are a bag, the dot is a record · Словари: скобки — мешок, точка — запись (2026-12-01)

**EN.** `{name: "Hronos"}` — a bare name before `:` is a text key (records read naturally); `{(k): 1}` uses a
variable's value. Keys: text or number only (true/false would collide with 1/0). `d[key] = v` creates or
updates (a bag); `d.field = v` only updates an existing field, so `hero.glod = 5` is an error with
did-you-mean instead of a silent new key (same idea as D-005). A missing key on read is an error; `get(d, k,
fallback)` is the polite way. Duplicate keys in a literal are an error. Lists and dicts are shared by reference.
**RU.** `{name: "Hronos"}` — голое имя перед `:` это текстовый ключ (записи читаются естественно); `{(k): 1}`
берёт значение переменной. Ключи — только текст или число (правда/ложь столкнулись бы с 1/0). `d[ключ] = v`
создаёт или меняет (мешок); `d.поле = v` меняет только существующее поле, поэтому `hero.glod = 5` — ошибка с
«может, ты имел в виду», а не молча новый ключ (та же идея, что D-005). Чтение отсутствующего ключа — ошибка;
`возьми(d, k, запасное)` — вежливый способ. Повтор ключа в литерале — ошибка. Списки и словари разделяются по ссылке.

### D-021 — Two-name loops · Цикл с двумя именами (2026-12-01)

**EN.** `for each k, v in dict` gives key and value; `for each i, x in list` gives index and item (enumerate
without a function). One name over a dictionary gives keys.
**RU.** `для каждого k, v в словарь` даёт ключ и значение; `для каждого i, x в список` — номер и элемент
(enumerate без функции). Одно имя по словарю даёт ключи.

### D-022 — Classes exist, simplicity is encouraged · Классы есть, простота поощряется (2026-12-01)

**EN.** Supersedes the "no classes" part of D-019 (procedural stays the default style). Freedom means classes
are allowed; the language nudges towards readable code instead of forbidding: objects have a **fixed shape**
(fields declared in the class; `obj.typo = 1` is an error, like D-020's dot rule), defaults are evaluated anew
for every object (no Python shared-list trap), **single** inheritance only, `super.method()` for the parent's
version, no `init` → arguments fill fields in order (records in one line: `Point(1, 2)`). Dictionaries remain
the tool for bags of arbitrary keys. Keywords: `class`/`класс`, `self`/`сам`, `super`/`родитель`; the
constructor is `init`/`создать` (mapped, not a keyword).
**RU.** Заменяет часть D-019 про «никаких классов» (процедурный стиль остаётся стилем по умолчанию). Свобода
значит, что классы разрешены; язык не запрещает, а подталкивает к читаемому коду: у объектов **фиксированная
форма** (поля объявляются в классе; `obj.опечатка = 1` — ошибка, как правило точки из D-020), значения по
умолчанию вычисляются заново для каждого объекта (без ловушки Python с общим списком), наследование только
**одиночное**, `родитель.метод()` для версии родителя, нет `init` → аргументы раскладываются по полям по порядку
(запись в одну строку: `Point(1, 2)`). Словари остаются инструментом для мешка произвольных ключей. Ключевые
слова: `class`/`класс`, `self`/`сам`, `super`/`родитель`; конструктор — `init`/`создать` (в карте, не ключевое слово).

### D-023 — Advice, not prohibition · Советы, а не запреты (2026-12-01)

**EN.** "The language encourages" is implemented as **advice**: a 🤔 note printed once per place to stderr,
never an error, never changing behaviour, silenced by `--quiet` / `QUEEN_QUIET=1`. First advice: inheritance
deeper than 3 classes → consider composition. Future discouraged-but-allowed things get advice the same way.
**RU.** «Язык поощряет» реализовано как **советы**: заметка с 🤔, печатается один раз на место в stderr, никогда
не ошибка и никогда не меняет поведение, выключается `--quiet` / `QUEEN_QUIET=1`. Первый совет: наследование
глубже 3 классов → подумай о композиции. Будущие «можно, но не стоит» получают советы так же.

### D-024 — Golden-file tests guard everything · Тесты с эталонным выводом охраняют всё (2026-12-01)

**EN.** Before rewriting the engine (KING v1) or adding big features, behaviour is pinned by tests: a `.qn`
program plus the exact expected output **including teacher errors and autopsies** (they are a feature, so they are
tested too). Expected output is never accepted blindly: every `.out` was read against the spec, and doing that
already found real bugs (quotes inside `{…}`, misleading messages for `return` in a rule, a nested plan's review,
hints suggesting code in the wrong language). `--update` only after reading the diff. CI runs the suite on
Python 3.8–3.13 on every push. Rule for the future: every new feature or bug fix comes with tests.
**RU.** Перед переписыванием движка (KING v1) и крупными фичами поведение закрепляется тестами: программа `.qn` и
точный ожидаемый вывод, **включая учительские ошибки и вскрытия** (это фича, значит, её тоже тестируем). Эталон
никогда не принимается вслепую: каждый `.out` прочитан и сверен со спекой, и это уже нашло настоящие баги (кавычки
внутри `{…}`, сбивающие сообщения про `return` в правиле, разбор вложенного плана, подсказки с кодом не на том
языке). `--update` — только после чтения diff. CI гоняет тесты на Python 3.8–3.13 на каждый пуш. Правило на будущее:
каждая новая фича или исправление бага приходит вместе с тестами.

### D-025 — Freeze, then port KING to C (C11) · Заморозка, потом перенос KING на C (C11) (2026-12-01)

**EN.** After files, the v0.x feature set is frozen: spec + golden tests become the contract. Then KING is rewritten
in **C (C11)**, directly as a bytecode VM (this *is* roadmap item "KING v1"). It is done when it passes every test
byte for byte, including error texts and autopsies; the Python implementation stays as the **reference** to compare
against. Why C over C++: "runs anywhere" (from microcontrollers to WebAssembly), the simplest ABI for the future C
bridge and manual memory (D-017), and an interpreter's hot loop is no faster in C++. The price is routine (hash
maps, dynamic arrays, UTF-8 strings, big integers) written once in a small base layer. `use window` comes after
the port, on the new engine, because raylib is a C library (no need to build the window twice). Open questions for
the port, to be decided then: memory reclamation (reference counting vs a GC) and the big-integer implementation.
**RU.** После файлов набор возможностей v0.x замораживается: спека + эталонные тесты становятся контрактом. Затем
KING переписывается на **C (C11)** сразу как байткод-VM (это и есть пункт roadmap «KING v1»). Готов, когда проходит
все тесты байт в байт, включая тексты ошибок и вскрытия; реализация на Python остаётся **эталонной** для сверки.
Почему C, а не C++: «запускается где угодно» (от микроконтроллеров до WebAssembly), самый простой ABI для будущего
моста к C и ручной памяти (D-017), а горячий цикл интерпретатора на C++ не быстрее. Цена — рутина (хэш-таблицы,
динамические массивы, строки UTF-8, большие целые), написанная один раз в маленьком базовом слое. `используй окно`
— после переноса, уже на новом движке, потому что raylib — библиотека на C (окно не придётся делать дважды).
Открытые вопросы переноса, решаются тогда: освобождение памяти (подсчёт ссылок или сборщик мусора) и реализация
больших целых.

### D-026 — Files: modules switch on, paths start at the program, saves are honest · Файлы: модули включаются, пути от программы, сохранения честные (2026-12-01)

**EN.** `use files` is the first module that really adds names (the mechanism `window` will reuse): before it,
`read` is an unknown name with a hint "use files". Relative paths start at the **program's folder**, not the launch
folder — the classic beginner trap ("it works only when I run it from here") is gone. `write`/`append` take only text
(D-003: no implicit conversion). `save`/`load` store plain data as readable JSON; number dictionary keys are refused
because JSON would silently turn them into text; objects and functions are refused with the exact place named.
`load(path, fallback)` covers "load or start fresh", but only for a **missing** file — a broken save is still an
error, never silently replaced. `delete` exists (freedom), folders can't be deleted. Tests now run in a temporary
copy of their folder, so file tests can't leave junk behind.
**RU.** `используй файлы` — первый модуль, который реально добавляет имена (этот же механизм потом возьмёт `окно`):
до него `прочитай` — неизвестное имя с подсказкой «используй файлы». Относительные пути считаются от **папки
программы**, а не от папки запуска, — классическая ловушка новичка («работает, только если запускать отсюда»)
исчезла. `запиши`/`допиши` принимают только текст (D-003: никаких неявных преобразований). `сохрани`/`загрузи`
хранят простые данные как читаемый JSON; числовые ключи словаря отклоняются, потому что JSON молча превратил бы их
в текст; объекты и функции отклоняются с указанием точного места. `загрузи(путь, запасное)` закрывает сценарий
«загрузи или начни заново», но только для **отсутствующего** файла — сломанное сохранение остаётся ошибкой и
никогда не заменяется молча. `удали` есть (свобода), папки удалить нельзя. Тесты теперь запускаются во временной
копии своей папки, так что файловые тесты не оставляют мусор.

### D-027 — The freeze review · Ревизия перед заморозкой (2026-12-01)

**EN.** Before freezing, the whole language was probed for places where the host language (Python) leaks
through, because those would become accidental "behaviour" the C engine has to copy. Found and fixed:
float overflow crashed (`10.0 ** 400`) or silently gave `∞` → now a teacher error (integers stay unlimited);
running out of memory crashed → error; integers longer than 4300 digits couldn't become text on new Pythons →
fixed (the spec promises unlimited integers); `number()` accepted `nan`, `inf`, `1e5` → now exactly QUEEN's
own number syntax; `ask -1` meant `(ask) - 1` → the prompt is any one value; self-containing lists printed 20
levels deep and `a == a` crashed → shown as `[...]`, equal to itself; `type(true)` was `"true/false"` →
`"boolean"` / `"логическое"`. Clarified in the spec: words of multi-word keywords aren't reserved alone, `1`
and `1.0` are the same key, `init`'s return value is ignored, field defaults don't see other fields (with a
precise hint). Spec 0.7 is the frozen reference for KING v1 (tag `v0.7.0`).
**RU.** Перед заморозкой весь язык прощупан на места, где сквозь него «просачивается» язык-носитель (Python):
иначе это стало бы случайным «поведением», которое движку на C пришлось бы копировать. Найдено и исправлено:
переполнение дробных падало (`10.0 ** 400`) или молча давало `∞` → теперь учительская ошибка (целые по-прежнему
не ограничены); нехватка памяти падала → ошибка; целые длиннее 4300 цифр не превращались в текст на новых Python
→ исправлено (спека обещает неограниченные целые); `число()` принимало `nan`, `inf`, `1e5` → теперь ровно
синтаксис чисел самого QUEEN; `спроси -1` значило `(спроси) - 1` → вопрос — любое одно значение; список,
содержащий сам себя, печатался на 20 уровней, а `a == a` падало → показывается как `[...]` и равен себе;
`тип(правда)` был `"true/false"` → `"boolean"` / `"логическое"`. Уточнено в спеке: слова многословных ключевых
слов по отдельности не зарезервированы, `1` и `1.0` — один ключ, значение из `init` игнорируется, значения полей
по умолчанию не видят другие поля (с точной подсказкой). Спека 0.7 — замороженный эталон для KING v1 (тег `v0.7.0`).

### D-028 — The VM is VMOON · Виртуальная машина — VMOON (2026-12-01)

**EN.** The virtual machine inside KING v1 is **VMOON — Virtual Machine Of Ordered Nodes**: bytecode is exactly an
ordered chain of instruction nodes that the VM walks. The moon circles the king. Easter-egg expansion for the README
only: *Very Much Overengineered, Obviously Not*.
**RU.** Виртуальная машина внутри KING v1 — **VMOON, Virtual Machine Of Ordered Nodes**: байткод — это и есть
упорядоченная цепочка узлов-инструкций, по которой идёт VM. Луна вращается вокруг короля. Пасхальная расшифровка —
только для README: *Very Much Overengineered, Obviously Not*.

### D-029 — Episode X, the garbage collector · Episode X — сборщик мусора (2026-12-01)

**EN.** KING v1's GC is **Episode X**. Terms: **managed** memory is what Episode X cleans up (all ordinary QUEEN
values); **unmanaged** memory is the manual block of D-017. Rule: a value dies only when the program can no longer
**reach** it from its variables — never because it hasn't been used for a while (that would free data the program
still needs, e.g. settings loaded at start and read at "Game Over": a use-after-free). So Episode X is a
**mark-and-sweep** collector: mark everything reachable, sweep the rest; cycles are no problem. Growth path:
(1) simple mark-and-sweep, correct first; (2) **generations** — the author's "lifetime of N cycles" idea, recast
safely: surviving N collections promotes a value to the old generation, which is checked less often (most values
die young), so the counter decides *how often to check*, not *when to kill*; (3) chunked arenas and parallel
collection once QUEEN has threads. Marks are one internal bit per object: users write no types, QUEEN stays dynamic.
**RU.** Сборщик мусора KING v1 — **Episode X**. Термины: **управляемая** память — та, которую убирает Episode X (все
обычные значения QUEEN); **неуправляемая** — ручной блок из D-017. Правило: значение умирает, только когда программа
больше не может до него **дотянуться** от своих переменных, и никогда — за то, что его давно не трогали (иначе
удалятся данные, которые ещё нужны, например настройки, загруженные в начале и прочитанные на «Game Over», —
use-after-free). Поэтому Episode X — **mark-and-sweep**: пометить всё достижимое, смести остальное; циклы не
проблема. Путь роста: (1) простой mark-and-sweep, сначала правильный; (2) **поколения** — идея автора про «жизнь в N
циклов» в безопасной форме: значение, пережившее N сборок, переезжает в старое поколение, которое проверяется реже
(большинство значений умирают молодыми), то есть счётчик решает, *как часто проверять*, а не *когда убить*;
(3) арены-чанки и параллельная сборка, когда в QUEEN появятся потоки. Метки — один служебный бит на объект внутри
движка: пользователь типов не пишет, QUEEN остаётся динамическим.

### D-030 — Numbers stay unlimited; sizes only where bytes matter · Числа остаются неограниченными; размеры — только там, где важны байты (2026-12-01)

**EN.** Outside, a whole number is exact and unlimited (spec 0.7). Inside, VMOON computes in fast 64-bit integers and
switches to its own big integers on overflow (checked with compiler overflow builtins — no C undefined behaviour);
the switch never changes a result, unlike JavaScript, whose real problem is that *everything* is a float64 and large
integers silently lose precision. Rejected: making users pick integer sizes by decimal digits (`int0`, `int1`) —
it breaks the main goal (a beginner adding `5 + 7` must not hit "doesn't fit in one digit"), and hardware is binary,
so decimal limits add checks without saving memory. The author's point that you should know what you ask for is kept
where size really matters: explicit binary-sized types (`int8`, `int16`, `int32`, `uint64`) in the manual-memory
block (D-017) and in binary file formats. Own big-integer code, no third-party dependency.
**RU.** Снаружи целое число точное и неограниченное (спека 0.7). Внутри VMOON считает в быстрых 64-битных целых и при
переполнении переходит на собственные длинные (проверка встроенными функциями компилятора — никакого UB в C);
переход никогда не меняет результат — в отличие от JavaScript, чья настоящая беда в том, что *всё* — float64, и
большие целые молча теряют точность. Отклонено: заставлять пользователя выбирать размер целого по десятичным
разрядам (`int0`, `int1`) — это ломает главную цель (новичок, сложивший `5 + 7`, не должен получить «не влезло в одну
цифру»), а железо двоичное, так что десятичные лимиты добавляют проверки, не экономя память. Мысль автора, что
нужно понимать, что просишь, сохранена там, где размер реально важен: явные двоичные типы (`int8`, `int16`, `int32`,
`uint64`) в блоке ручной памяти (D-017) и в бинарных форматах файлов. Длинные числа — свой код, без сторонних зависимостей.

### D-031 — Idea for later: range promises · Идея на потом: обещания-диапазоны (2026-12-01)

**EN.** Not now (the spec is frozen, the foundation comes first), recorded so it isn't lost: optional meaning-level
constraints instead of bit sizes — `let hp: 0..100 = 100`; `hp -= 150` is then an error with an autopsy ("hp went to
-50, but you promised 0..100"). In human terms, optional, catches real bugs. Grew out of the author's `int0/int1` idea (D-030).
**RU.** Не сейчас (спека заморожена, сначала фундамент), записано, чтобы не потерялось: необязательные ограничения по
смыслу вместо размеров в битах — `запомни hp: 0..100 = 100`; тогда `hp -= 150` — ошибка со вскрытием («hp ушло в -50,
а ты обещал 0..100»). В человеческих терминах, по желанию, ловит настоящие баги. Выросла из идеи автора про `int0/int1` (D-030).

### D-032 — KING v1, milestone 1: the base layer · KING v1, веха 1: базовый слой (2026-12-01)

**EN.** Every text QUEEN says to a human moved from Python code to `lang/messages.en` / `lang/messages.ru`
(sections `[msg] [hint] [note] [ui] [type]`, `key = text`); both engines read the same files, so they can't drift
apart. The move was checked by the golden tests: 165/165 unchanged. (Some smaller texts — `inspect` layout, the CLI
help — still live in code and move when KING v1 reaches them.) The C base layer (`king/src`) has byte buffers,
dynamic arrays, UTF-8, a string hash map, unlimited integers (32-bit limbs, Knuth's division, floor semantics,
correctly rounded conversion to fractions) and shortest round-trip printing of fractions. Verified by unit tests
under AddressSanitizer + UBSan with `-Werror -Wconversion`, and by a differential test: 270k random cases compared
with the reference's own arithmetic, 0 mismatches, on gcc and clang, -O1/-O2/-O3. Bugs the comparison caught:
54-bit integers rounded wrongly to fractions; the "shortest" printing must also try the neighbour one unit
away, because near powers of two the correctly rounded digits may not read back while the neighbour does
(2^-24 is `5.960464477539063e-08`); `0 / -5` must be `-0.0`, which `inspect` can see. CI builds the base layer with
gcc + sanitizers and clang -O2.
**RU.** Все тексты, которые QUEEN говорит человеку, переехали из кода на Python в `lang/messages.en` / `lang/messages.ru`
(секции `[msg] [hint] [note] [ui] [type]`, `ключ = текст`); оба движка читают одни файлы и не могут разойтись.
Переезд проверен эталонными тестами: 165/165 без изменений. (Некоторые мелкие тексты — раскладка `лупы`, справка
командной строки — пока в коде и переедут, когда до них дойдёт KING v1.) Базовый слой на C (`king/src`): байтовые
буферы, динамические массивы, UTF-8, хэш-таблица со строковыми ключами, неограниченные целые (32-битные лимбы,
деление Кнута, деление с округлением вниз, корректно округлённый перевод в дробные) и кратчайшая обратимая запись
дробных. Проверено юнит-тестами под AddressSanitizer + UBSan с `-Werror -Wconversion` и дифференциальным тестом:
270 тысяч случайных примеров сверены с арифметикой эталона, 0 расхождений, на gcc и clang, -O1/-O2/-O3. Баги,
пойманные сверкой: 54-битные целые неверно округлялись в дробные; «кратчайшая» запись должна пробовать и соседа
на единицу в последнем знаке, потому что у степеней двойки правильно округлённые цифры могут не читаться обратно,
а соседние — читаться (2^-24 — это `5.960464477539063e-08`); `0 / -5` должно быть `-0.0`, что видно в `лупе`. CI
собирает базовый слой на gcc с санитайзерами и на clang -O2.

### D-033 — KING v1, milestone 2: the front end, proven by breaking things · KING v1, веха 2: фронтенд, проверенный поломками (2026-12-01)

**EN.** The C lexer and parser are ports of the reference, function by function, with the same error keys and the same
token for every position; positions count characters, like Python. Character classes (what is a letter, a digit, a
space, printable) are **generated from Python itself** (`king/tools/gen_unicode.py`, Unicode 15.1), because the reference
follows Python's Unicode rules — an Arabic `٣` is a digit, `²` may start a name, `İ` lowercases into two characters.
A new reference command `queen check [--ast]` (parse only; `--ast` prints the tree in a canonical form, `astdump.py`)
is the ruler: `king check` must print the same bytes and exit with the same code. Verified on all 177 test/example
programs plus ~14,500 randomly broken versions of them, on gcc with ASan+UBSan, gcc -O2 and clang -O3: 0 differences.
The breaking found two C traps that Python can't have: a local changed between `setjmp` and `longjmp` must be
`volatile` (otherwise the language of the error message was picked wrongly), and text with a NUL character was cut
at it (message parameters now carry their length). Also moved to the catalog: the CLI's "file not found / not UTF-8".
CI runs the comparison with Python 3.13 (the Unicode version the tables come from).
**RU.** Лексер и парсер на C — перенос эталона функция за функцией, с теми же ключами ошибок и тем же токеном для каждой
позиции; позиции считаются в символах, как в Python. Классы символов (что буква, цифра, пробел, печатный символ)
**генерируются из самого Python** (`king/tools/gen_unicode.py`, Unicode 15.1), потому что эталон следует юникодным
правилам Python: арабская `٣` — цифра, `²` может начинать имя, `İ` в нижнем регистре — два символа. Новая команда
эталона `queen check [--ast]` (только разбор; `--ast` печатает дерево в каноническом виде, `astdump.py`) — линейка:
`king check` обязан напечатать те же байты и выйти с тем же кодом. Проверено на всех 177 тестовых программах и
примерах плюс ~14 500 случайно сломанных их версиях, на gcc с ASan+UBSan, gcc -O2 и clang -O3: 0 различий. Поломки
нашли две ловушки C, которых у Python не бывает: локальная переменная, меняющаяся между `setjmp` и `longjmp`, должна
быть `volatile` (иначе язык сообщения об ошибке выбирался неверно), а текст с символом NUL обрезался на нём (параметры
сообщений теперь хранят длину). Ещё в словарь переехали «файл не найден / не UTF-8» командной строки. CI гоняет сверку
на Python 3.13 (той версии Unicode, из которой взяты таблицы).

### D-034 — Holes in the reference, found by porting it · Дыры в эталоне, найденные при переносе (2026-12-01)

**EN.** Writing the C engine means reading every line of the reference, and seven places turned out to
leak Python through the frozen spec. Fixed as bug fixes (spec 0.7 allows those), each with a golden test:
(1) `(-8) ** 0.5` answered with a **complex number** printed Python-style — now an error, `pow_fraction`
(QUEEN has no complex numbers); (2) `round(10 ** 30)` crashed inside Python's `decimal` (28-digit precision) —
an integer now comes back unchanged, and fractions are rounded from the number **as displayed**, with enough
precision; (3) `number("9" * 400 + ".5")` gave a silent `∞` — now "too big"; with this there is no way left to
make `∞` at all; (4) `sum` silently overflowed to `∞`, and since Python 3.12 adds fractions with extra hidden
precision, its results depended on the Python version — `sum` is now plain left-to-right `+`;
(5) `range(10 ** 30)` crashed with Python's own `OverflowError` — now an out-of-memory error at the call, like
any list too big to exist; (6) `wait(10 ** 30)` crashed — the OS can't sleep that long in one go, so it sleeps in
day-long chunks; (7) a user function called `builtins` was mistaken for the Weathergirl scope (assignments in it
failed, its autopsy was empty) — the Weathergirl scope is now recognised by having no parent, not by its name.
**RU.** Писать движок на C — значит прочитать каждую строку эталона, и в семи местах сквозь замороженную спеку
просвечивал Python. Исправлено как баги (спека 0.7 это разрешает), на каждое — эталонный тест:
(1) `(-8) ** 0.5` отвечал **комплексным числом** в записи Python — теперь ошибка `pow_fraction` (комплексных
чисел в QUEEN нет); (2) `округли(10 ** 30)` падал внутри питоновского `decimal` (точность 28 цифр) — целое теперь
возвращается как есть, а дробные округляются по числу **так, как оно показывается**, с достаточной точностью;
(3) `число("9" * 400 + ".5")` молча давал `∞` — теперь «слишком большое»; после этого получить `∞` вообще больше
нечем; (4) `сумма` молча переполнялась в `∞`, а начиная с Python 3.12 дробные складываются с дополнительной скрытой
точностью, и результат зависел от версии Python — теперь `сумма` — это обычный `+` слева направо;
(5) `диапазон(10 ** 30)` падал с питоновским `OverflowError` — теперь это ошибка нехватки памяти в месте вызова,
как у любого списка, которому не существовать; (6) `подожди(10 ** 30)` падал — ОС не умеет спать так долго за раз,
поэтому сон идёт кусками по суткам; (7) пользовательская функция с именем `builtins` принималась за область
Weathergirl (присваивания в ней падали, вскрытие было пустым) — теперь область Weathergirl узнаётся по тому, что у
неё нет родителя, а не по имени.

### D-035 — KING v1, milestone 3: VMOON runs, Episode X cleans up · KING v1, веха 3: VMOON работает, Episode X убирает (2026-12-01)

**EN.** The C engine now **runs programs**: `king file.qn`. The parse tree is compiled into bytecode (one
instruction stream per function) that VMOON walks with a value stack and a frame stack — no C recursion for QUEEN
calls, so the 400-call limit is exact. Every instruction that can fail points at its parse-tree node, so errors
carry the reference's positions and parameters; evaluation order is the reference's, including the subtle
spots (`x += f()` reads `x` before calling `f`; `say a, push(a, 1)` shows `a` before the push). Values are
small tagged structs; whole numbers live in 64 bits and move to big integers on overflow, never changing a result
(D-030); dictionaries keep insertion order, and `1`, `1.0` and a huge integer equal to a fraction are one key.
Scopes are real objects (closures capture them), so the autopsy shows exactly the reference's variables.
**Episode X, stage 1** is a plain mark-and-sweep that runs only at the start of a statement, where everything alive
is reachable from the stacks, scopes and constants — C code never holds an object across that point, so nothing
can be freed from under it. `KING_GC_STRESS=1` makes it collect at every statement for testing. Python's Mersenne
Twister is ported (seeding, `random()`, `choice`, `randint` with unlimited integers), so seeded programs print the
same numbers. Ctrl+C and a closed pipe behave like the reference. Proof: 20 of 21 core golden tests and 63 of 64
error tests pass with `queen test --engine king/build/king` (the rest need plans or "did you mean"); and
`king/tests/diff_run.py` compared ~15,000 runs — every runnable test and example, thousands of generated programs,
mutants of the real ones, hand-written edge programs — on gcc with ASan+UBSan, gcc -O2 and clang -O3, with and
without collecting at every statement: **0 differences**. Left for milestone 4 on purpose: "did you mean ...?"
(difflib), advice notes, the last inline texts. Left for milestone 5: plans, rules, classes, files — `king` refuses
such programs with exit code 2 instead of running them half-way. Roughly 10–30× faster than the reference on small
benchmarks. Known limitations: very deep nesting in `==` (the reference hits Python's recursion limit at a depth
that depends on Python's own frames); invalid UTF-8 typed into `ask`.
**RU.** Движок на C теперь **выполняет программы**: `king файл.qn`. Дерево разбора компилируется в байткод (свой
поток инструкций у каждой функции), по которому идёт VMOON со стеком значений и стеком вызовов — вызовы QUEEN не
используют рекурсию C, поэтому предел в 400 вызовов точный. Каждая инструкция, которая может упасть, знает свой
узел дерева, поэтому у ошибок те же позиции и параметры, что у эталона; порядок вычисления — тоже эталонный, включая
тонкие места (`x += f()` читает `x` до вызова `f`; `скажи a, добавь(a, 1)` показывает `a` до добавления). Значения —
маленькие структуры с тегом; целые живут в 64 битах и переходят на длинные при переполнении, не меняя результат
(D-030); словари помнят порядок добавления, а `1`, `1.0` и огромное целое, равное дробному, — один и тот же ключ.
Области видимости — настоящие объекты (замыкания их захватывают), поэтому вскрытие показывает ровно те же
переменные, что и эталон. **Episode X, этап 1** — простой mark-and-sweep, который запускается только в начале
команды, где всё живое достижимо из стеков, областей и констант: код на C никогда не держит объект через эту точку,
поэтому ничего не может быть удалено у него из-под ног. `KING_GC_STRESS=1` заставляет собирать мусор на каждой
команде — для тестов. Перенесён питоновский вихрь Мерсенна (начальное зерно, `random()`, `choice`, `randint` с
неограниченными целыми), поэтому программы с зерном печатают те же числа. Ctrl+C и закрытая труба ведут себя как у
эталона. Доказательства: 20 из 21 эталонного теста ядра и 63 из 64 тестов ошибок проходят через
`queen test --engine king/build/king` (остальным нужны планы или «может, ты имел в виду»); а
`king/tests/diff_run.py` сравнил ~15 000 запусков — все тесты и примеры, которые можно выполнить, тысячи
сгенерированных программ, мутанты настоящих, написанные руками программы на краевые случаи — на gcc с ASan+UBSan,
gcc -O2 и clang -O3, со сборкой мусора на каждой команде и без: **0 различий**. Нарочно оставлено на веху 4:
«может, ты имел в виду…» (difflib), советы королевы, последние тексты в коде. На веху 5: планы, правила, классы,
файлы — такие программы `king` отклоняет с кодом 2, а не выполняет наполовину. На маленьких замерах примерно в
10–30 раз быстрее эталона. Известные ограничения: очень глубокая вложенность в `==` (эталон упирается в предел
рекурсии Python на глубине, которая зависит от его собственных кадров); невалидный UTF-8, введённый в `спроси`.

### D-036 — Ideas for later: a mentor switch, and a findable library name · Идеи на потом: выключатель наставника и находимое имя библиотеки (2026-12-01)

**EN.** Recorded, not built yet. (1) **`--no-mentor`** (alias `--i-dont-need-a-mentor`, Russian
`--без-наставника`): for people who know what they're doing. It hides the 💡 hints and the Queen's advice; the
error itself — what happened, where, the caret, the exit code — always stays (the "no silent surprises" principle),
and so does the autopsy, because that's data, not teaching. `--quiet` keeps meaning "no advice notes". Built in
both engines together with the hints, in milestone 4. Long flags use two dashes, like every other QUEEN flag.
(2) When Weathergirl becomes a separate build artifact (the C bridge, `use window`), its files are called
**`libq_weathergirl`** (`libq_weathergirl.a` / `.so`), following the `lib*` convention: someone looking for "the
standard library" finds it by name instead of having to know that Weathergirl is the stdlib. Until then it stays
`king/src/weathergirl.c` inside one binary.
**RU.** Записано, пока не сделано. (1) **`--no-mentor`** (синоним `--i-dont-need-a-mentor`, по-русски
`--без-наставника`): для тех, кто знает, что делает. Прячет подсказки 💡 и советы королевы; сама ошибка — что
случилось, где, стрелка, код выхода — остаётся всегда (принцип «никаких молчаливых сюрпризов»), как и вскрытие,
потому что это данные, а не поучения. `--quiet` по-прежнему значит «без советов». Делается в обоих движках вместе с
подсказками, на вехе 4. Длинные флаги — через два дефиса, как все флаги QUEEN. (2) Когда Weathergirl станет
отдельным файлом сборки (мост к C, `используй окно`), её файлы будут называться **`libq_weathergirl`**
(`libq_weathergirl.a` / `.so`), по соглашению `lib*`: кто ищет «стандартную библиотеку», найдёт её по имени, а не
будет гадать, что Weathergirl — это и есть stdlib. До тех пор она остаётся `king/src/weathergirl.c` внутри одного бинарника.

### D-037 — Idea for later: QRDK, the Queen Requiem Development Kit · Идея на потом: QRDK (2026-12-01)

**EN.** Recorded, built after milestone 5 (when KING v1 is the default and Python is no longer needed). QRDK is
**one versioned download** that puts everything into **one folder**: `bin/queen` (the C engine — users type
`queen`, the engine's name is an inside detail), `lang/` (maps and messages), `lib/libq_weathergirl`, `docs/`,
`examples/`, and later the tools (formatter, editor support, test runner). A QRDK version pins a language version
and an engine (e.g. QRDK 1.0 = QUEEN 0.7 + KING v1). Taken from Java: one kit, one version number. NOT taken from
Java: the JDK/JRE split and `JAVA_HOME`/`CLASSPATH` pain — nothing is required to run a program except the
`queen` binary next to its `lang/` folder (KING already finds `lang/` relative to itself), one `bin/` on `PATH`,
no environment variables, uninstall = delete the folder. Several versions side by side (`qrdk use 1.2`) can come
later if it's ever needed. First form: an archive + a small install script for Linux (Fedora first).
**RU.** Записано, делается после вехи 5 (когда KING v1 станет основным и Python больше не нужен). QRDK — это **одна
скачиваемая версия**, которая кладёт всё в **одну папку**: `bin/queen` (движок на C — пользователь пишет `queen`, имя
движка — внутренняя подробность), `lang/` (карты и сообщения), `lib/libq_weathergirl`, `docs/`, `examples/`, позже
инструменты (форматтер, поддержка редакторов, запуск тестов). Версия QRDK закрепляет версию языка и движка
(например, QRDK 1.0 = QUEEN 0.7 + KING v1). Взято у Java: один набор, один номер версии. НЕ взято у Java: деление на
JDK/JRE и мучения с `JAVA_HOME`/`CLASSPATH` — для запуска программы не нужно ничего, кроме бинарника `queen` рядом с
папкой `lang/` (KING уже находит `lang/` относительно себя), один `bin/` в `PATH`, никаких переменных окружения,
удаление = удалить папку. Несколько версий рядом (`qrdk use 1.2`) — потом, если когда-нибудь понадобится. Первая
форма: архив + маленький скрипт установки для Linux (сначала Fedora).

### D-038 — KING v1, milestone 4: the teacher, complete · KING v1, веха 4: учитель целиком (2026-12-01)

**EN.** "Did you mean ...?" in the C engine is a port of Python's `difflib.get_close_matches` (`king/src/difflib.c`):
SequenceMatcher's longest-match rule (earliest in the first text, then in the second), its quick upper bounds,
and the "popular element" rule for texts of 200+ characters — because the reference chooses suggestions with it,
and a different but "also reasonable" suggestion would still be a difference. Checked on 120,000 random cases against
Python's own difflib (typos, Cyrillic, emoji, long words): all agree. D-036's `--no-mentor` is built in both
engines (§11.6): no hints, no advice, the error and the autopsy stay. Every text the magnifying glass prints, the
REPL greeting, the CLI help, the advice heading and the short on/off of tactics moved from Python code to
`lang/messages.*` (new section `[inspect]`); the C engine reads the same lines. Golden tests: unchanged by the move
(176/176 with three new `--no-mentor` tests); with the C engine every error test passes (64/64). `diff_run.py` now
compares full reports, hints included, and its generator makes typos on purpose: 0 differences.
**RU.** «Может, ты имел в виду…» в движке на C — перенос питоновского `difflib.get_close_matches`
(`king/src/difflib.c`): правило самого длинного совпадения (раньше всего в первом тексте, потом во втором), быстрые
верхние оценки и правило «популярных элементов» для текстов от 200 символов — потому что эталон выбирает подсказки
именно им, а другая, «тоже разумная» подсказка всё равно была бы различием. Проверено на 120 000 случайных примеров
против самого difflib (опечатки, кириллица, эмодзи, длинные слова): совпадают все. `--без-наставника` из D-036
сделан в обоих движках (§11.6): ни подсказок, ни советов, ошибка и вскрытие остаются. Все тексты лупы, приветствие
интерактивного режима, справка командной строки, заголовок совета и короткие вкл/выкл у тактик переехали из кода
на Python в `lang/messages.*` (новая секция `[inspect]`); движок на C читает те же строки. Эталонные тесты переезд не
изменил (176/176 с тремя новыми тестами на `--без-наставника`); движком на C проходят все тесты ошибок (64/64).
`diff_run.py` теперь сравнивает отчёты целиком, с подсказками, а его генератор нарочно делает опечатки: 0 различий.

### D-039 — Spec 0.8: plans you can read without the manual · Спека 0.8: планы, понятные без инструкции (2026-12-01)

**EN.** The author's yardstick: you should understand QUEEN almost at once, without writing code. Plans failed it in
three places, and they were fixed before plans were ported to C (so the port doesn't happen twice); this is the one
deliberate language change during the freeze. (1) A hidden rule — "a one-line move that gives `false` fails, the same
line in a longer move doesn't" — is replaced by an explicit command, **`need condition`** (`нужно` / `надо`), that
works on any line of a move; the game review shows the condition as written (`needed: wallet >= 5`). Only three
things fail a move now, all visible in the code: an error, an unmet `need`, `resign`. (2) The last block, `fail:`,
read like an order ("fail!") — it is now **`else:`** (`иначе:`), the word people already know from `if`; the old
word gives a compile error that points to the new one. (3) A move that fails on an unknown name is usually a typo,
not a lost move, so the Queen now says so (advice, §11.5); a line inside a move that gives `false` gets advice too,
pointing to `need` — the safety net for code written for 0.7. Errors inside moves are still recorded, not
reported: trying alternatives until one works is what plans are for. Condition texts (in `need` and in `when`
rules) now keep the spaces as written: `length(xs) > 0`, not `length ( xs ) > 0`. Both parsers changed together
(checked on 6,000 broken programs: identical); `queen` is 0.8.0.
**RU.** Мерило автора: в QUEEN должно быть можно разобраться почти сразу, не написав ни строчки. Планы не проходили
его в трёх местах, и их поправили до переноса планов на C (чтобы не переносить дважды); это единственное
сознательное изменение языка во время заморозки. (1) Скрытое правило — «строчный ход, давший `ложь`, проваливается,
а та же строка в ходе подлиннее — нет» — заменено явной командой **`нужно условие`** (синоним `надо`, по-английски
`need`), которая работает на любой строке хода; разбор партии показывает условие так, как оно написано
(`нужно было: деньги >= 5`). Теперь ход проваливают только три вещи, и все видны в коде: ошибка, невыполненное
`нужно`, `сдаюсь`. (2) Последний блок `провал:` читался как приказ «провались» — теперь это **`иначе:`**, слово,
знакомое по `если`; старое слово даёт ошибку компиляции с подсказкой про новое. (3) Ход, проваленный из-за
неизвестного имени, — обычно опечатка, а не проигранный ход, поэтому королева теперь об этом говорит (совет, §11.5);
строка внутри хода, давшая `ложь`, тоже получает совет с подсказкой про `нужно` — страховка для кода, написанного
под 0.7. Ошибки внутри ходов по-прежнему записываются, а не выводятся: пробовать варианты, пока что-то не
сработает, — в этом и смысл планов. Тексты условий (в `нужно` и в правилах `когда`) теперь сохраняют пробелы как в
коде: `длина(xs) > 0`, а не `длина ( xs ) > 0`. Оба парсера изменены вместе (проверено на 6 000 сломанных программ:
совпадают); `queen` — версия 0.8.0.

### D-040 — KING v1, milestone 5, part 1: plans and rules in C · KING v1, веха 5, часть 1: планы и правила на C (2026-12-02)

**EN.** Ported spec 0.8 (D-039), not 0.7. A plan plays each move in a nested run of VMOON under its own error
handler: an error, an unmet `need` or `resign` jumps back to the plan, which unwinds the functions the move had
called (dropping their local rules, as the reference's `finally` does) and writes the game review. `break`,
`continue` and `return` that leave a move are compiled into an exit that knows how many plans it crosses; each
plan on the way marks its move as worked and records its game, like the reference's signals do. Errors that
aren't QUEEN errors in the reference (out of memory, Ctrl+C) pass through plans untouched. `when` rules are
checked after every command — after an `if` and after each command inside it — because the reference checks them
there, and a condition with side effects must run the same number of times. Conditions are evaluated in a hidden
frame (not a step on the path to death), rule bodies in a visible one (`when (line 5)`). Proof: every plan, rule
and core golden test passes with the C engine; `diff_run.py` now generates plans (moves with `need`, `resign`,
lines that give false, `break`/`return` out of nested plans) and rules (cascades, tactics switched on and off,
rules inside functions): ~8,000 more runs on gcc+ASan/UBSan, gcc -O2 and clang, with and without collecting at
every statement — 0 differences. Hand-written edge programs are in `king/tests/programs/`.
**RU.** Перенесена спека 0.8 (D-039), а не 0.7. План играет каждый ход во вложенном запуске VMOON со своим
обработчиком ошибок: ошибка, невыполненное `нужно` или `сдаюсь` возвращают управление плану, а он сворачивает
функции, которые ход успел вызвать (и убирает их локальные правила, как это делает `finally` у эталона), и пишет
разбор партии. `хватит`, `дальше` и `верни`, выходящие из хода, компилируются в выход, который знает, сколько планов
он пересекает; каждый план по пути отмечает свой ход сработавшим и записывает партию — как сигналы у эталона. Ошибки,
которые у эталона не являются ошибками QUEEN (нехватка памяти, Ctrl+C), проходят сквозь планы. Правила `когда`
проверяются после каждой команды — и после `если`, и после каждой команды внутри него, — потому что так их проверяет
эталон, и условие с побочными эффектами должно выполниться столько же раз. Условия вычисляются в скрытом кадре (это
не шаг на пути к смерти), тела правил — в видимом (`когда (строка 5)`). Доказательства: все эталонные тесты
планов, правил и ядра проходят движком на C; `diff_run.py` теперь генерирует планы (ходы с `нужно`, `сдаюсь`,
строками, дающими ложь, выходами `хватит`/`верни` из вложенных планов) и правила (каскады, тактики, которые
включают и выключают, правила внутри функций): ещё ~8 000 запусков на gcc с ASan+UBSan, gcc -O2 и clang, со сборкой
мусора на каждой команде и без — 0 различий. Ручные программы на краевые случаи — в `king/tests/programs/`.

### D-041 — Spec 0.9: classic classes · Спека 0.9: классические классы (2026-12-02)

**EN.** The author's wish: classes should be the classic thing people know from Python or Java — an object full
of values, with methods working on them — an advanced tool, never a required one. They mostly were already
(D-022); three changes close the gap, made before classes were ported to C. (1) Inside the class's own methods,
`self.name = value` with a new name **creates** the field, the way Python's `__init__` does; anywhere else a dot
still only changes existing fields, so a typo outside the class can't silently make a new one (inside the class
you are its author; outside you are a user of the object). (2) A field default sees the fields **above** it
(`max_hp = hp`), which is how people read a class top to bottom; a later field is still unknown. (3) `value is
Class` (`это`) is true for an object of the class or of one of its children — Python's `isinstance`, Java's
`instanceof`; the right side must be a class. Rejected again: several parents (which of two same-named methods
wins is a classic source of confusion; put the second thing in a field). `queen` is 0.9.0.
**RU.** Пожелание автора: классы должны быть той классикой, которую знают по Python и Java, — объект со значениями
и методами, которые с ними работают; продвинутый инструмент, а не обязательный. Во многом они такими уже были
(D-022); три изменения закрывают разрыв, сделаны до переноса классов на C. (1) Внутри методов самого класса
`сам.имя = значение` с новым именем **создаёт** поле, как в `__init__` у Python; в любом другом месте точка
по-прежнему только меняет существующие поля, поэтому опечатка снаружи класса молча не создаст новое (внутри класса
ты его автор, снаружи — пользователь объекта). (2) Значение поля по умолчанию видит поля **выше** него
(`макс_хп = хп`) — так люди и читают класс, сверху вниз; поле ниже по-прежнему неизвестно. (3) `значение это Класс`
(`is`) — истина для объекта класса или одного из его потомков, как `isinstance` в Python и `instanceof` в Java;
справа должен быть класс. Снова отклонено: несколько родителей (какой из двух одноимённых методов победит —
классический источник путаницы; второе лучше положить в поле). `queen` — версия 0.9.0.

### D-042 — KING v1, milestone 5, part 2: classes in C · KING v1, веха 5, часть 2: классы на C (2026-12-02)

**EN.** Ported spec 0.9 (D-041). A class keeps its fields as (name, default's code, scope it was declared in), the
parent's first, and its own methods as functions closed over the scope of the class statement — the reference's
model. An object stores its fields in a parentless scope, so they keep their order (`Unit{name: …, hp: …}`) and
reuse the scope machinery; `self.new = …` inside a method appends. A field default is evaluated in a hidden frame
over a fresh scope holding the fields above it; an error there shows the caller's scope in the autopsy (where the
reference's innermost command is), and a default that names a field below it gets the "sees only the fields above"
hint even when the name was missed deep inside a called function. `init` (or `создать`) runs as an ordinary frame
marked "constructor", so returning from it gives the object; no C recursion. Methods are named `Owner.method` in
errors and on the path to death; `super` finds the version in the parent of the class that owns the running method.
Proof: all 23 class golden tests pass with the C engine, as do plans, rules, core and errors; `diff_run.py` now
generates classes (inheritance, overrides, `super`, fields that use the fields above — or below, by mistake —,
`self` making new fields, `init` and positional construction, wrong arguments, typos in fields and methods, `is`):
~5,000 more runs on gcc+ASan/UBSan and clang, with and without collecting at every statement, 0 differences;
hand-written edge programs in `king/tests/programs/classes*.qn`.
**RU.** Перенесена спека 0.9 (D-041). Класс хранит поля как (имя, код значения по умолчанию, область, где объявлено),
сначала поля родителя, и свои методы как функции, замкнутые на область команды `класс`, — модель эталона. Объект
хранит поля в области без родителя: так они сохраняют порядок (`Юнит{имя: …, хп: …}`) и пользуются готовым
механизмом областей; `сам.новое = …` в методе добавляет поле в конец. Значение поля по умолчанию вычисляется в
скрытом кадре над свежей областью с полями выше него; ошибка там показывает во вскрытии область вызывающего (где у
эталона самая внутренняя команда), а значение, назвавшее поле ниже, получает подсказку «видит только поля выше»,
даже если имя не нашлось глубоко внутри вызванной функции. `создать` (`init`) выполняется как обычный кадр с
пометкой «конструктор», поэтому возврат из него отдаёт объект; рекурсии C нет. Методы называются `Класс.метод` в
ошибках и на пути к смерти; `родитель` ищет версию в родителе того класса, которому принадлежит выполняемый метод.
Доказательства: все 23 эталонных теста классов проходят движком на C, как и планы, правила, ядро и ошибки;
`diff_run.py` теперь генерирует классы (наследование, переопределения, `родитель`, поля, использующие поля выше —
или, по ошибке, ниже, —, `сам`, создающий новые поля, `создать` и создание по порядку полей, неверные аргументы,
опечатки в полях и методах, `это`): ещё ~5 000 запусков на gcc с ASan+UBSan и clang, со сборкой мусора на каждой
команде и без, 0 различий; ручные программы на краевые случаи — в `king/tests/programs/classes*.qn`.

### D-043 — KING v1, milestone 5, part 3a: files in C; spec 0.9.1 · KING v1, веха 5, часть 3а: файлы на C; спека 0.9.1 (2026-12-02)

**EN.** `use files` now runs in C (`king/src/files.c`). Paths follow Python's `posixpath` (`~`, joining with the
program's folder, which is `dirname(abspath(program))`); text is strict UTF-8 with universal newlines, `lines`
splits like `str.splitlines`; `save` writes what `json.dumps(indent=2, ensure_ascii=False)` writes, `load` is
a port of CPython's `_json.c` scanner, so a broken file is reported at the same line. Porting it showed holes
in the reference, fixed there first and written into the spec (0.9.1, §12.3):
- a list or dictionary that contains itself made `save` recurse forever → error `save_cycle`, naming the
  place (`party["members"][0]`);
- nesting: Python's JSON reader gives up around 10,000 levels with a crash, the writer's limit was the Python
  stack → one rule both ways, **1000 levels**: `save_too_deep`, and `load` reports a deeper file as broken at
  the line of the first bracket too many (whichever comes first, that or another break, as reading goes);
- a lone `\ud800`…`\udfff` in JSON made a text Python couldn't print → it loads as `�`;
- `notes.txt/x` (a path through a file) and a path with a zero character crashed with an internal error →
  "no such file"; any other refusal of the system → `file_failed` with the system's own words;
- saving `nan` showed the hint about objects — removed; file names that aren't UTF-8 are never suggested.
The test bench changed too: each engine now runs in its own fresh copy of the folder (one level deep, so
`../x` stays private), and the files left behind must be byte-identical. Proof: all 25 file golden tests pass
with the C engine; `diff_json.py` (new, in `make test`): 1,500 + 2,000 random/broken data files, 0 differences;
`diff_run.py` generates file work (missing files, typos for "did you mean", folders, paths through files,
values that can't be saved, fallbacks): ~7,000 runs on gcc+ASan/UBSan, clang -O0/-O2, with and without
collecting at every statement, 0 differences. Not verified here: "no permission" (the sandbox runs as root).
**RU.** `используй файлы` теперь работает на C (`king/src/files.c`). Пути — как `posixpath` в Python (`~`,
склейка с папкой программы, а это `dirname(abspath(программа))`); текст — строгий UTF-8 с универсальными
переносами, `строки` режет как `str.splitlines`; `сохрани` пишет то же, что `json.dumps(indent=2,
ensure_ascii=False)`, `загрузи` — перенос сканера `_json.c` из CPython, поэтому сломанный файл называется на
той же строке. Перенос показал дыры в эталоне — они сначала закрыты там и записаны в спеку (0.9.1, §12.3):
- список или словарь, содержащий сам себя, заставлял `сохрани` уходить в бесконечную рекурсию → ошибка
  `save_cycle` с указанием места (`party["members"][0]`);
- вложенность: читатель JSON в Python сдаётся около 10 000 уровней с падением, у писателя предел — стек
  Python → одно правило в обе стороны, **1000 уровней**: `save_too_deep`, а `загрузи` называет более глубокий
  файл сломанным на строке первой лишней скобки (что встретится раньше при чтении — это или другая поломка);
- одиночный `\ud800`…`\udfff` в JSON давал текст, который Python не мог напечатать → загружается как `�`;
- `notes.txt/x` (путь сквозь файл) и путь с нулевым символом падали с внутренней ошибкой → «файла нет»;
  любой другой отказ системы → `file_failed` её собственными словами;
- при сохранении `nan` показывалась подсказка про объекты — убрана; имена файлов не в UTF-8 не предлагаются.
Стенд тоже поменялся: каждый движок запускается в своей свежей копии папки (на уровень глубже, чтобы `../x`
тоже был своим), и оставленные файлы должны совпадать байт в байт. Доказательства: все 25 эталонных тестов
файлов проходят движком на C; `diff_json.py` (новый, в `make test`): 1 500 + 2 000 случайных и сломанных
файлов данных, 0 различий; `diff_run.py` генерирует работу с файлами (нет файла, опечатки для «может, ты имел
в виду», папки, пути сквозь файлы, несохраняемые значения, запасные значения): ~7 000 запусков на gcc с
ASan+UBSan, clang -O0/-O2, со сборкой мусора на каждой команде и без, 0 различий. Не проверено здесь: «нет
прав» (песочница работает от root).

### D-044 — KING v1, milestone 5, part 3b: the interactive mode in C · KING v1, веха 5, часть 3б: интерактивный режим на C (2026-12-02)

**EN.** `king` with no file starts the same REPL as `queen`: same greeting, prompts (`👑 `, `.. `), blocks
ended by an empty line, `exit`/`выход`/`quit`, Ctrl+D, Ctrl+C (stops a running chunk, the session goes on);
an expression command shows its value; the program language follows each chunk and stays when a chunk has no
keywords. One VM lives through the session: every chunk is compiled into the same main scope, and its tree and
source stay alive, since a function or rule made in one chunk runs in later ones. `show --to`, `help` and
`version` are ported too, so every golden test now passes with the C engine (195/195).
Two differences were found by the new `tests/diff_repl.py` (sessions from `diff_run`'s generator typed into
both engines, with expressions, blocks cut in half by empty lines, errors mid-session, files):
- **C, also outside the REPL:** the reference renders an error after its `finally` blocks ran, so the functions
  the error flew out of have already dropped their rules — a local tactic shows as `off` in the autopsy. KING
  rendered first. Now it drops them first (golden test `rules/err_local_tactic_autopsy`).
- **The reference:** rules were remembered by `(id(node), id(scope))`. In the REPL a finished chunk's tree is
  freed and Python may give its id to a new node — a new tactic then turned into an old one (`tactic2` shown as
  `tactic1`). Keys are now the objects themselves.
Proof: 195/195 golden tests with the C engine; `diff_repl.py` (in `make test`): 300 + 100 (collecting at every
statement) sessions per run, plus 900 more on clang -O2 — 0 differences after the two fixes; everything else
still green on gcc+ASan/UBSan and clang. Not ported: arrow keys and history (Python's `readline`) — KING v1 has
no dependencies; the terminal's own line editing works.
**RU.** `king` без файла запускает тот же интерактивный режим, что и `queen`: то же приветствие, приглашения
(`👑 `, `.. `), блоки до пустой строки, `выход`/`exit`/`quit`, Ctrl+D, Ctrl+C (останавливает выполняющийся
кусок, сессия продолжается); команда-выражение показывает своё значение; язык программы следует за каждым
куском и сохраняется, если в куске нет ключевых слов. Одна VM живёт всю сессию: каждый кусок компилируется в
ту же главную область, а его дерево и текст остаются жить, ведь функция или правило из одного куска работают в
следующих. Перенесены и `show --to`, `help`, `version` — теперь все эталонные тесты проходят движком на C
(195/195).
Новый `tests/diff_repl.py` (сессии из генератора `diff_run`, набранные в оба движка построчно, с выражениями,
блоками, разрезанными пустыми строками, ошибками посреди сессии, файлами) нашёл два различия:
- **В C, и не только в REPL:** эталон рисует ошибку после своих `finally`, поэтому функции, из которых вылетела
  ошибка, уже сбросили свои правила — локальная тактика во вскрытии видна как `выкл`. KING рисовал раньше.
  Теперь сначала сбрасывает (эталонный тест `rules/err_local_tactic_autopsy`).
- **В эталоне:** правила запоминались по `(id(узла), id(области))`. В REPL дерево законченного куска
  освобождается, и Python может отдать его id новому узлу — новая тактика превращалась в старую (`tactic2`
  показывалась как `tactic1`). Теперь ключи — сами объекты.
Доказательства: 195/195 эталонных тестов движком на C; `diff_repl.py` (в `make test`): 300 + 100 (сборка на
каждой команде) сессий за прогон и ещё 900 на clang -O2 — 0 различий после двух исправлений; всё остальное
по-прежнему зелёное на gcc с ASan+UBSan и clang. Не перенесено: стрелки и история (`readline` в Python) — у
KING v1 нет зависимостей; работает построчное редактирование самого терминала.

### D-045 — Comments: `#`, `//` and nested `/* */` · Комментарии: `#`, `//` и вложенные `/* */` (2026-12-02)

**EN.** Hronosin's idea: many ways to comment anything out, as in C. Since 1.0: `#` and `//` run to the end
of the line (the same thing, two spellings — people from Python and from C both feel at home); `/* … */` is a
block comment inside a line or over many lines, and it **nests**, so code that already holds block comments can
be commented out whole (the classic C pain). `//` is free in QUEEN (there's no integer-division `//`), and
`/*`, `*/` never occur in correct code, so nothing changes meaning. Indentation stays honest: a line with
nothing but comments is blank; `/* note */ say 1` is indented where the comment starts; code right after the
`*/` of a comment that began on an earlier line is an error (`code_after_comment`: "move it to the next line")
because its indent would be a guess — inside `(`/`[` it's allowed, indents don't matter there. A `/*` never
closed and a stray `*/` are errors with hints (`comment_unclosed` points at the `/*`; `comment_stray_end` says
to write `* /`). Done in both engines before the prototype is frozen, so the differential tests cover it:
`diff_check.py` mutations now insert comment fragments (`/*`, `*/`, `/* /* */`, `**/`, `*/*`…), `diff_run.py`'s
generator writes comments of every kind; 12,000 broken programs + 2,700 runs, 0 differences; new golden tests
`core/comments`, `errors/lex_comment_*`, `errors/lex_code_after_comment`. Spec §2.3.
**RU.** Идея Hronosin: много способов закомментировать что угодно, как в C. С 1.0: `#` и `//` — до конца
строки (одно и то же, два написания — уютно и тем, кто из Python, и тем, кто из C); `/* … */` — блочный
комментарий внутри строки или на много строк, и он **вкладывается**, поэтому код, где уже есть блочные
комментарии, закомментируется целиком (классическая боль C). `//` в QUEEN свободен (целочисленного деления `//`
нет), а `/*` и `*/` в правильном коде не встречаются, так что смысл ничего не меняет. Отступы остаются честными:
строка, где только комментарии, — пустая; у `/* заметка */ скажи 1` отступ там, где начался комментарий; код
сразу после `*/` комментария, начатого строкой выше, — ошибка (`code_after_comment`: «перенеси на следующую
строку»), потому что его отступ был бы догадкой — внутри `(`/`[` можно, там отступы не важны. Незакрытый `/*` и
лишний `*/` — ошибки с подсказками (`comment_unclosed` показывает на `/*`; `comment_stray_end` советует писать
`* /`). Сделано в обоих движках до заморозки прототипа, чтобы дифф-тесты это покрывали: мутации `diff_check.py`
вставляют обрывки комментариев (`/*`, `*/`, `/* /* */`, `**/`, `*/*`…), генератор `diff_run.py` пишет
комментарии всех видов; 12 000 сломанных программ + 2 700 прогонов, 0 различий; новые эталонные тесты
`core/comments`, `errors/lex_comment_*`, `errors/lex_code_after_comment`. Спека §2.3.

### D-046 — Queen Requiem 1.0: KING v1 is `queen`; the Python engine retires as the QR Prototype · Queen Requiem 1.0: KING v1 — это `queen`; движок на Python уходит в отставку как QR Prototype (2026-12-02)

**EN.** KING v1 passes every golden test (200/200) and the differential tests against the Python engine on
everything the language can do, so it becomes the implementation and the language becomes **1.0**.
- **One file, no dependencies.** `make` in the root builds `./queen` (-O2) and `make install` copies it to
  `~/.local/bin`. The keyword maps and every message (`lang/`) are built into the binary by `king/tools/embed.c`,
  so an installed `queen` needs nothing next to it; `QUEEN_LANG_DIR=lang` reads the files instead, for editing
  translations live. `#!/usr/bin/env queen` works as a first line (it's a comment to QUEEN).
- **`queen test` in C** (`king/src/tester.c`), the port of `tester.py`: same sandbox per test, pinned
  environment, `.in`/`.args`, `--update`, `--engine PATH` (e.g. `prototype/queen`), with a small unified diff.
  Default folder: `tests` in the current folder, so it works for anyone's own programs.
- **The Python engine retires with honours** (Hronosin: "отдать честь как прототипной версии"): moved to
  `prototype/`, version string "QR Prototype (KING v0 …)", a README that says what it did. It is frozen at 1.0
  and stays in the repository as the ruler: the differential tests (`make test`) keep demanding identical
  behaviour on everything 1.0 can do, and CI still runs every golden test on it with Python 3.8–3.13. Features
  after 1.0 go to KING v1 only, proven by golden tests.
- **Stability** (spec §1): since 1.0 the language only grows within 1.x; an incompatible change would need 2.0.
- A gcc `-O2` build (new in CI) showed a `-Wclobbered` warning: a variable of `instantiate` could in principle
  be clobbered by the `longjmp` of a field default. The default now runs in a function of its own.
Proof: `./queen test` 200/200 (gcc and clang, -O2); `make test` — unit tests, the golden tests on the ASan
build, and every differential test against the prototype — green on gcc+ASan/UBSan and clang; the prototype
200/200 via `./queen test --engine prototype/queen` and its own tester.
**RU.** KING v1 проходит все эталонные тесты (200/200) и дифф-тесты против движка на Python на всём, что умеет
язык, поэтому он становится реализацией, а язык — **1.0**.
- **Один файл, без зависимостей.** `make` в корне собирает `./queen` (-O2), `make install` копирует его в
  `~/.local/bin`. Словари ключевых слов и все сообщения (`lang/`) встраиваются в бинарник через
  `king/tools/embed.c`, поэтому установленному `queen` рядом ничего не нужно; `QUEEN_LANG_DIR=lang` читает файлы
  напрямую — чтобы править переводы на лету. `#!/usr/bin/env queen` работает первой строкой (для QUEEN это
  комментарий).
- **`queen test` на C** (`king/src/tester.c`) — перенос `tester.py`: та же песочница на каждый тест,
  закреплённое окружение, `.in`/`.args`, `--update`, `--engine ПУТЬ` (например `prototype/queen`), с небольшим
  unified diff. Папка по умолчанию — `tests` в текущей папке, так что это работает и для своих программ.
- **Движок на Python уходит в почётную отставку** (Hronosin: «отдать честь как прототипной версии»):
  переехал в `prototype/`, строка версии «QR Prototype (KING v0 …)», README о том, что он сделал. Он заморожен
  на 1.0 и остаётся в репозитории линейкой: дифф-тесты (`make test`) по-прежнему требуют одинакового поведения
  на всём, что умеет 1.0, а CI гоняет на нём все эталонные тесты на Python 3.8–3.13. Возможности после 1.0
  появляются только в KING v1, доказательство — эталонные тесты.
- **Стабильность** (спека §1): с 1.0 язык внутри 1.x только растёт; несовместимое изменение потребовало бы 2.0.
- Сборка gcc `-O2` (новая в CI) показала предупреждение `-Wclobbered`: переменная `instantiate` теоретически
  могла испортиться при `longjmp` из значения поля по умолчанию. Теперь значение вычисляется в отдельной функции.
Доказательства: `./queen test` 200/200 (gcc и clang, -O2); `make test` — модульные тесты, эталонные тесты на
сборке с ASan и все дифф-тесты против прототипа — зелёный на gcc с ASan+UBSan и clang; прототип 200/200 через
`./queen test --engine prototype/queen` и своим тестером.

### D-047 — Idea: Redo, a soft integration of graphics and sound APIs · Идея: Redo — мягкая интеграция графических и звуковых API (2026-12-02)

**Status: an idea, after the standard library and an FFI in KING. · Статус: идея, после стандартной библиотеки и FFI в KING.**

**EN.** Hronosin's idea, named after Konomi Suzuki's "Redo". Not OpenGL/Vulkan/OpenAL inside the standard library,
but a **wrapper** over their functions, so that QUEEN knows exactly what you're about to do to Vulkan.
- **It says up front what it needs.** Redo states plainly that it assumes the SDKs are installed. If they
  aren't, it fails — and stands its ground, because it warned you. (In QUEEN terms: the check happens at the
  `use` line, not ten minutes into the game, and the error names what to install.)
- **Two ways to use it.** As before — the API's own functions, one to one, but checked (types, order such as
  "instance before device", "begin before end", who frees what). Or straight in QUEEN — and the compiler looks
  at your mistakes and fits the shaders, the sound, whatever you use, to your code.
- The order of work: an FFI in KING → the Redo description format → a first, small binding (raylib for
  `use window`) → OpenAL (`use sound`) → OpenGL → Vulkan, the final boss. The QUEEN-side mode needs a real
  compiler (QUEEN → shaders), so the raw mode comes first. - **"Fits" means: whole-program optimisation across code and shaders**, like LTO for shaders (Hronosin's
  clarification). The compiler has seen both your code and your shaders, so it marks the shaders with its own
  service information and specialises them: which inputs are really used, which values never change, which
  branches never run, what the vertex layout is — and the rest of the code knows exactly what to expect. Then,
  since KING is a VM + JIT (BRAIN), the running program can specialise them again on what really happens.
  Parts of this exist elsewhere (Slang's link-time specialisation, Vulkan specialisation constants, Julia's
  CUDA.jl and Numba compiling GPU kernels for the argument types they meet); doing it for a whole beginner's
  program, with teacher-style errors, is new. The trap to keep in mind: compiling shaders while a game runs is
  the famous "shader stutter" — re-specialising must happen in the background, with a cache, swapping a
  shader only once its new version is ready.
**RU.** Идея Hronosin, названа в честь песни Konomi Suzuki «Redo». Не тащить OpenGL/Vulkan/OpenAL в стандартную
библиотеку, а сделать **обёртку** над их функциями, чтобы QUEEN явно понимал, что ты собираешься натворить с тем
же Vulkan.
- **Заранее говорит, что ей нужно.** Redo прямо заявляет, что считает нужные SDK уже установленными. Если их нет —
  падает и качает права, потому что права: заранее предупредила. (В терминах QUEEN: проверка — на строке `use`,
  а не через десять минут игры, и ошибка называет, что поставить.)
- **Два способа.** Как раньше — родными функциями API один к одному, но с проверками (типы, порядок вроде
  «сначала instance, потом device», «begin до end», кто что освобождает). Или сразу на QUEEN — и компилятор
  посмотрит на твои ошибки и подгонит шейдеры, звук, вообще что используешь, под код.
- Порядок работы: FFI в KING → формат описания Redo → первая небольшая привязка (raylib для `use window`) →
  OpenAL (`use sound`) → OpenGL → Vulkan, финальный босс. Режиму «на QUEEN» нужен настоящий компилятор (QUEEN →
  шейдеры), поэтому первым идёт режим «как раньше». - **«Подгоняет» — это оптимизация всей программы сразу, через код и шейдеры**, как LTO для шейдеров
  (уточнение Hronosin). Компилятор своими глазами видел и код, и шейдеры, поэтому расставляет в шейдерах свои
  служебные метки и специализирует их: какие входы реально используются, какие значения не меняются, какие
  ветки никогда не выполняются, какая раскладка вершин — и остальной код тоже точно знает, чего ожидать. А раз
  KING — это ВМ + JIT (BRAIN), работающая программа может специализировать их ещё раз по тому, что происходит на
  самом деле. Кусочки этого есть в других местах (link-time specialization в Slang, specialization constants в
  Vulkan, CUDA.jl в Julia и Numba, компилирующие GPU-ядра под встреченные типы аргументов); сделать это для всей
  программы новичка, с учительскими ошибками, — ново. Ловушка, о которой помнить: компиляция шейдеров во время
  игры — знаменитые «статтеры от шейдеров», поэтому переспециализация — в фоне, с кешем, а шейдер подменяется
  только когда новая версия готова.

### D-048 — Weathergirl 1.1, part 1: text (and lists); how post-1.0 work is tested · Weathergirl 1.1, часть 1: текст (и списки); как проверяется то, что после 1.0 (2026-12-02)

**EN.** The standard library grows in KING only (Hronosin: the prototype stays frozen). Decisions taken with
Hronosin for the whole of 1.1: functions are **universal** — a text and a list are both sequences, so one
function takes either where it makes sense; nothing returns a changed argument except the commands that say
so (`push`, `remove`, `insert`) — `sort`, `reverse`, `shuffle` give a new value; `part(x, a, b)` includes `b`,
like `range`; `date()` keys are in the program language, like `type()`; angles: see the math part.
Part 1, text: `upper`/`lower` (Unicode's full mapping, generated from Python's tables like the rest of
`unicode_tables.c`), `trim`, `replace`, `starts`/`ends`, `find`, `count`, `pad`/`pad_left` — with Russian
names, errors `empty_needle`, `pad_too_wide`. Spec §12.1.
- **Old programs keep working:** `let count = 0` or `func find(...)` already shadowed Weathergirl in 1.0;
  a golden test (`weathergirl/shadow_names`) keeps it so.
- **`show` translated a program's own names** when a Weathergirl function was spelled the same — with the new
  common words (`count`, `сколько`) that would rename variables and break programs (two golden tests caught
  it). Now names the program makes itself are never translated (spec §4.6); the constructor still is.
- **Testing after 1.0.** `QUEEN_LEVEL=1.0` makes KING show only what Weathergirl had in 1.0; the
  differential tests set it, so "did you mean" hints still match the prototype. The prototype reads the shared
  `lang/` files but keeps the frozen list of its own functions. A test folder with a `.since` file (here
  `tests/weathergirl`) tests what came after 1.0: KING runs it, the prototype skips it and says so.
**RU.** Стандартная библиотека растёт только в KING (Hronosin: прототип остаётся замороженным). Решения,
принятые с Hronosin на всю 1.1: функции **универсальные** — текст и список оба последовательности, поэтому одна
функция берёт любой из них, где это имеет смысл; аргумент меняют только команды, которые так и говорят (`добавь`,
`убери`, `вставь`), а `отсортируй`, `переверни`, `перемешай` дают новое значение; `часть(x, a, b)` включает `b`,
как `диапазон`; ключи `дата()` — на языке программы, как у `тип()`; углы — см. часть про математику.
Часть 1, текст: `большими`/`маленькими` (полное отображение Юникода, сгенерированное из таблиц Python, как и
остальное в `unicode_tables.c`), `обрежь`, `замени`, `начинается`/`заканчивается`, `найди`, `посчитай`,
`дополни`/`дополни_слева` — с английскими именами, ошибки `empty_needle`, `pad_too_wide`. Спека §12.1.
- **Старые программы работают:** `запомни сколько = 0` или `функция найди(...)` и в 1.0 перекрывали Weathergirl;
  это держит эталонный тест (`weathergirl/shadow_names`).
- **`show` переводил собственные имена программы**, если так же пишется функция Weathergirl — с новыми частыми
  словами (`count`, `сколько`) это переименовывало бы переменные и ломало программы (поймали два эталонных
  теста). Теперь имена, которые программа заводит сама, не переводятся никогда (спека §4.6); конструктор —
  переводится.
- **Проверка после 1.0.** `QUEEN_LEVEL=1.0` заставляет KING показывать только то, что было в Weathergirl 1.0;
  дифф-тесты его ставят, поэтому подсказки «может, ты имел в виду» по-прежнему совпадают с прототипом. Прототип
  читает общие файлы `lang/`, но держит замороженный список своих функций. Папка тестов с файлом `.since`
  (здесь `tests/weathergirl`) проверяет то, что появилось после 1.0: KING её гоняет, прототип пропускает и
  говорит об этом.

### D-049 — Weathergirl 1.1, part 2: sequences; calling QUEEN from C · Weathergirl 1.1, часть 2: последовательности; вызов QUEEN из C (2026-12-02)

**EN.** `sort` (with an optional key function), `reverse`, `shuffle`, `unique`, `part`, `insert`, `copy` — lists and
texts, new values out (only `insert` changes its list, like `push` and `remove`); `part` includes both ends, like
`range`. Spec §12.1. Notes:
- **`vm_call`**: a builtin can now call a QUEEN function (sort's key). It pushes the call and runs the VM until
  that frame returns (`R_CALL_END`), so there is no C recursion per QUEEN call beyond the one nested run; an error
  inside flies out as usual, and whoever catches it (a plan, the REPL) resets the stop mark. Values a builtin keeps
  while QUEEN code runs are rooted on the VM stack (`vm_root`), so Episode X can collect at any statement inside
  the key — checked with collection at every statement. A Weathergirl function given as a key speaks under its
  own name in errors (`sort(xs, length)` → "'length': value #1 must be…", not "'sort'").
- `sort` compares like `<` (numbers with numbers, texts by character codes) and, for anything else, says what to
  do instead: give it a key that turns items into numbers or texts (`sort_mixed`). Stable merge sort.
- QUEEN has no functions inside expressions, so a key is a named function (or a Weathergirl one: `length`,
  `lower`). Kept that way: a name reads better than a lambda for a beginner.
- `copy` is deep and keeps sharing: parts shared in the original (or containing themselves) are shared the same
  way in the copy.
- Proof: golden tests `weathergirl/sequences`, `sequences_ru`, `key_errors_in_plan` (a key that dies inside a
  move, then sort again), errors `err_sort_mixed`, `err_part_range`, `err_insert_range`, `err_sort_key` (the path
  to death goes through the key) — also with collection at every statement.
**RU.** `отсортируй` (с необязательной функцией-ключом), `переверни`, `перемешай`, `без_повторов`, `часть`,
`вставь`, `копия` — списки и тексты, на выходе новые значения (только `вставь` меняет свой список, как `добавь` и
`убери`); `часть` включает оба конца, как `диапазон`. Спека §12.1. Заметки:
- **`vm_call`**: встроенная функция теперь может вызвать функцию QUEEN (ключ сортировки). Она кладёт вызов и
  гоняет VM, пока этот кадр не вернётся (`R_CALL_END`), так что рекурсии C на каждый вызов QUEEN нет, кроме одного
  вложенного прогона; ошибка внутри вылетает как обычно, а тот, кто её ловит (план, REPL), сбрасывает метку
  остановки. Значения, которые встроенная функция держит, пока работает код QUEEN, закреплены на стеке VM
  (`vm_root`), поэтому Episode X может собирать мусор на любой команде внутри ключа — проверено сборкой на каждой
  команде. Функция Weathergirl, переданная ключом, в ошибках говорит своим именем (`отсортируй(xs, длина)` →
  «'длина': значение №1 должно быть…», а не «'отсортируй'»).
- `отсортируй` сравнивает как `<` (числа с числами, тексты по кодам символов), а для остального говорит, что
  делать: дать ключ, который превращает элементы в числа или тексты (`sort_mixed`). Устойчивая сортировка слиянием.
- В QUEEN нет функций внутри выражений, поэтому ключ — именованная функция (или функция Weathergirl: `длина`,
  `маленькими`). Так и оставлено: для новичка имя читается лучше лямбды.
- `копия` — глубокая и сохраняет общность: части, общие в оригинале (или содержащие сами себя), так же общие в копии.
- Доказательства: эталонные тесты `weathergirl/sequences`, `sequences_ru`, `key_errors_in_plan` (ключ умирает
  внутри хода, потом снова сортировка), ошибки `err_sort_mixed`, `err_part_range`, `err_insert_range`,
  `err_sort_key` (путь к смерти идёт через ключ) — в том числе со сборкой мусора на каждой команде.

### D-050 — Idea: no hidden references — one universal pointer · Идея: никаких скрытых ссылок — один универсальный указатель (2026-12-02)

**Status: an idea for the future. · Статус: идея на будущее.**

**EN.** Hronosin: "references don't exist; a pointer is a universal thing — it can point at itself, at an
object, at anything." Today QUEEN shares lists, dictionaries and objects silently: after `let b = a`, changing
`b` changes `a` — the classic surprise for beginners, which `copy` (D-049) only patches. The idea: sharing
becomes something you *write*. Two ways to get there, to decide later:
- **Additive (fits 1.x):** a pointer value that can point at a variable, an item, an object or itself
  (`let p = pointer(score)`; `p.value += 1` changes `score`), next to today's sharing.
- **The full idea (2.0):** values by default — `let b = a` gives `b` its own list — and sharing only through
  pointers. Changing what `let b = a` means breaks 1.x programs, so by our own rule (spec §1) it needs 2.0.
  Copies must stay cheap: copy-on-write inside the VM (as Swift does for its value types), so a list is really
  copied only when one side changes it. Episode X already handles cycles, so a pointer at itself is fine, and no
  pointer can dangle.
- **One pointer, no references** (Hronosin, the same day): a reference is a narrow special case of a pointer —
  why have both, if a pointer does the same and more. The usual reasons for references are safety (never null,
  never re-aimed, no arithmetic); in QUEEN the garbage collector already makes dangling impossible, a pointer at
  `nothing` is a teacher-style error, and moving a pointer along a list (if we add it) is bounds-checked. So QUEEN
  gets one pointer kind and no separate reference.
**RU.** Hronosin: «ссылок не существует; указатель — универсальная штука: может указывать и на себя, и на
объект, вообще на что угодно». Сейчас QUEEN молча делит списки, словари и объекты: после `запомни b = a`
изменение `b` меняет `a` — классический сюрприз для новичков, который `копия` (D-049) только латает. Идея: делёж
становится тем, что *пишешь*. Два пути, решать позже:
- **Добавочный (влезает в 1.x):** значение-указатель, которое может указывать на переменную, элемент, объект или
  на себя (`запомни у = указатель(очки)`; `у.значение += 1` меняет `очки`), рядом с нынешним делёжом.
- **Полная идея (2.0):** по умолчанию значения — `запомни b = a` даёт `b` свой список — а делёж только через
  указатели. Смена смысла `запомни b = a` ломает программы 1.x, поэтому по нашему же правилу (спека §1) это 2.0.
  Копии должны оставаться дешёвыми: копирование при записи внутри VM (как Swift делает для своих типов-значений),
  чтобы список реально копировался, только когда одна из сторон его меняет. Episode X уже справляется с циклами,
  так что указатель на себя — не проблема, и висячих указателей не бывает.
- **Один указатель, никаких ссылок** (Hronosin, в тот же день): ссылка — узкий частный случай указателя; зачем оба,
  если указатель умеет то же и больше. Обычно ссылки нужны ради безопасности (не бывает пустой, не
  перенацеливается, без арифметики); в QUEEN сборщик мусора и так исключает висячие указатели, указатель на
  `ничего` — учительская ошибка, а движение указателя по списку (если добавим) проверяет границы. Поэтому в QUEEN
  будет один вид указателя и никаких отдельных ссылок.

### D-051 — Weathergirl 1.1, part 3: math; radians, and `°` for degrees · Weathergirl 1.1, часть 3: математика; радианы и `°` для градусов (2026-12-02)

**EN.** `abs`, `sign`, `sqrt`, `floor`, `ceil`, `clamp`, `log`, `sin`, `cos`, `tan`, `angle`, `degrees`,
`in_degrees` and the first Weathergirl constant, `pi`. Spec §12.1.
- **Angles** (Hronosin): radians are the functions' own language; degrees too, but they are "expensive". The
  honest version of "expensive": a number written with the new postfix `°` (`sin(90°)`) is folded into radians by
  the compiler — free; a conversion while running (`a°`, `degrees(a)`) is one multiplication, and the Queen says
  so in a note, once per line, in Hronosin's words: a couple of CPU cycles, and an old sysadmin from the 70s is
  furious. `--no-mentor` hides it. `°` is U+00B0, a postfix operator on any value (lexer, parser `N_DEG`,
  `OP_DEGREES`).
- **Textbook answers.** An angle that is a whole number of degrees, the way QUEEN turns them (`deg / 180 · pi`),
  gives the textbook value — `sin(30°)` is `0.5`, `cos(90°)` is `0`, `tan(45°)` is `1` — instead of
  `0.49999999999999994`; `tan` of a right angle is an error with a hint (`angle(dx, dy)` has no such hole). Other
  angles go to the C library, folded into 0..90°. `pi / 2` written by hand is the same number as `90°`, so it
  gets the same exactness.
- **Whole numbers stay whole and unlimited:** `sqrt` of a square gives a whole number of any size (Newton on
  bigints), of a huge non-square a fraction via the logarithm; `log` of a whole power of a whole base is exact
  (`log(8, 2)` is `3`); `floor`/`ceil` give whole numbers of any size.
- Golden tests: `weathergirl/math`, `math_ru`, `math_no_mentor` (the same without the note), errors
  `err_tan_infinite`, `err_sqrt_negative`, `err_degrees_text`.
**RU.** `модуль`, `знак`, `корень`, `вниз`, `вверх`, `ограничь`, `логарифм`, `синус`, `косинус`, `тангенс`,
`угол`, `градусы`, `в_градусах` и первая константа Weathergirl — `пи`. Спека §12.1.
- **Углы** (Hronosin): радианы — родной язык функций; градусы тоже можно, но они «дорогие». Честная версия
  «дорогих»: число, записанное с новым постфиксным `°` (`синус(90°)`), компилятор сворачивает в радианы — бесплатно;
  перевод во время работы (`a°`, `градусы(a)`) — одно умножение, и Королева говорит об этом заметкой, раз на
  строку, словами Hronosin: пара тактов процессора, и старый сисадмин из 70-х в ярости. `--no-mentor` её прячет.
  `°` — это U+00B0, постфиксный оператор на любом значении (лексер, парсер `N_DEG`, `OP_DEGREES`).
- **Ответы из учебника.** Угол в целое число градусов, переведённый так, как это делает QUEEN (`градусы / 180 ·
  пи`), даёт значение из учебника — `синус(30°)` это `0.5`, `косинус(90°)` — `0`, `тангенс(45°)` — `1` — вместо
  `0.49999999999999994`; `тангенс` прямого угла — ошибка с подсказкой (у `угол(dx, dy)` такой дыры нет). Остальные
  углы считает библиотека C, после сворачивания в 0..90°. `пи / 2`, написанное руками, — то же число, что `90°`,
  поэтому получает ту же точность.
- **Целые остаются целыми и безграничными:** `корень` из квадрата даёт целое любого размера (Ньютон на больших
  числах), из огромного не-квадрата — дробь через логарифм; `логарифм` целой степени целого основания — точный
  (`логарифм(8, 2)` — `3`); `вниз`/`вверх` дают целые любого размера.
- Эталонные тесты: `weathergirl/math`, `math_ru`, `math_no_mentor` (то же без заметки), ошибки
  `err_tan_infinite`, `err_sqrt_negative`, `err_degrees_text`.

### D-052 — Weathergirl 1.1, part 4: time; Queen Requiem 1.1 · Weathergirl 1.1, часть 4: время; Queen Requiem 1.1 (2026-12-02)

**EN.** `now()` (seconds since the start, a steady clock), `time()` (seconds since 1970) and `time(y, m, d[, h,
min, s])` (that local moment; one that doesn't exist — 29 February 2027 — is an error, `mktime` isn't allowed to
quietly move it), `date()` / `date(seconds)` (a dictionary, keys in the program language — Hronosin's choice — with
the weekday Monday 1 … Sunday 7), `format_time(seconds)` (`"1:02:05"`). `queen test` now pins `TZ=UTC` too, so a
golden test with dates gives the same output everywhere. Spec §12.1, §13.1; golden tests `weathergirl/time`,
`time_ru`, `err_bad_date`.
With that, the standard library planned with Hronosin (D-048) is in: text, sequences, math, time — 35 new names (34 functions and `pi`),
each in English and Russian, all in KING only (the prototype stays 1.0, the differential tests run at
`QUEEN_LEVEL=1.0`). **The language is 1.1**: everything 1.0 had works the same (the stability rule, spec §1),
`show` stopped renaming programs' own names (a 1.0 bug, D-048), and there is one new operator, `°`.
**RU.** `сейчас()` (секунды с запуска, ровные часы), `время()` (секунды с 1970 года) и `время(г, м, д[, ч, мин,
с])` (этот местный момент; несуществующий — 29 февраля 2027 — ошибка, `mktime` не позволено тихо его сдвинуть),
`дата()` / `дата(секунды)` (словарь, ключи на языке программы — выбор Hronosin — с днём недели: понедельник 1 …
воскресенье 7), `как_время(секунды)` (`"1:02:05"`). `queen test` теперь закрепляет и `TZ=UTC`, так что эталонный
тест с датами выдаёт одно и то же везде. Спека §12.1, §13.1; эталонные тесты `weathergirl/time`, `time_ru`,
`err_bad_date`.
На этом стандартная библиотека, запланированная с Hronosin (D-048), на месте: текст, последовательности,
математика, время — 35 новых имён (34 функции и `пи`), каждое по-английски и по-русски, всё только в KING (прототип остаётся 1.0,
дифф-тесты идут на `QUEEN_LEVEL=1.0`). **Язык — 1.1**: всё, что было в 1.0, работает так же (правило стабильности,
спека §1), `show` перестал переименовывать собственные имена программ (баг 1.0, D-048), и появился один новый
оператор — `°`.

### D-053 — Pointers, the additive way (1.2) · Указатели, добавочный путь (1.2) (2026-12-02)

**EN.** D-050's additive path, chosen with Hronosin together with calling C libraries — "they're tied
together": C functions give results through pointers and hand pointers back. Syntax (Hronosin's choices):
`pointer to x` / `указатель на x`; `p.value` / `у.значение` **and** `*p` — both. One pointer object, five kinds
inside: a variable (the owning scope + the name), a list item (list + position), a dictionary key, an object's
field, and — for the next step — an address from C. Writing goes through the same opcodes as `obj.x = …` and
`a[i] = …` (the pointer stands in for the object), so `+=` and friends work on `*p` and `p.value` for free.
Decisions made on the way: a pointer at a variable points at the variable, not at its value (so a function can
change its caller's variable); nothing dangles (the pointer keeps its place alive — a pointer at a local outlives
its function); a vanished item or key is an error that names it; only item pointers move, one past the end
allowed like in C; text can't be pointed into; `p.hp` doesn't reach through (`p.value.hp` does), because a silent
`->` would hide which thing you're touching. `inspect` shows what's there now. Spec §8.18 (EN/RU); golden tests in
`tests/pointers` (a `.since` folder: KING only). `QUEEN_LEVEL=1.0` now also hides the new syntax (`pointer to`, unary `*`,
`°`), so the differential tests on broken programs keep comparing like with like.
**RU.** Добавочный путь из D-050, выбран с Hronosin вместе с вызовом C-библиотек — «это взаимосвязанные
задачи»: C-функции отдают результаты через указатели и возвращают указатели. Синтаксис (выбор Hronosin):
`указатель на x` / `pointer to x`; `у.значение` / `p.value` **и** `*у` — оба. Один объект-указатель, внутри
пять видов: переменная (область-владелец + имя), элемент списка (список + место), ключ словаря, поле объекта и —
для следующего шага — адрес из C. Запись идёт через те же опкоды, что и `obj.x = …` и `a[i] = …` (указатель
встаёт на место объекта), поэтому `+=` и компания работают с `*у` и `у.значение` бесплатно. Решения по дороге:
указатель на переменную указывает на саму переменную, а не на значение (так функция может поменять переменную
вызывающего); ничего не повисает (указатель держит своё место живым — указатель на локальную переменную
переживает свою функцию); исчезнувший элемент или ключ — ошибка, которая его называет; двигаются только указатели
на элементы, на одно за концом можно, как в C; внутрь текста указывать нельзя; `у.хп` не проходит насквозь
(`у.значение.хп` — проходит), потому что молчаливый `->` прятал бы, чего именно ты касаешься. `лупа` показывает,
что там сейчас. Спека §8.18 (EN/RU); эталонные тесты в `tests/pointers` (папка с `.since`: только KING). `QUEEN_LEVEL=1.0` теперь прячет и новый синтаксис (`указатель на`, унарную `*`, `°`),
поэтому дифф-тесты на сломанных программах по-прежнему сравнивают одинаковое.


### D-054 — `as KIND use`, files as names, calling through pointers (1.2) · `как ВИД используй`, файлы как имена, вызов через указатель (1.2) (2026-12-02)

**EN.** Hronosin's replacement for Python's `import`: one statement for every dependency, and it says *what* it
brings in so the compiler never guesses — `as file use "enemies.qn" [named foes]`, `as module use files`,
`as library use "…"` (the C library part is the next step of 1.2). Unlike `import`, nothing is ever fetched
silently: the file is already there, put by hand or by a fetch. Each `as KIND use` is one phrase in the
maps (`as file use` / `как файл используй`), so `as`, `file`, `как`, `файл` stay free as names; only `named` /
`под именем` is new. Choices made with Hronosin: by default the file goes by its name (`enemies.spawn()`),
`named` gives another; and "reusing a function through a pointer": `let spawn = pointer to enemies.spawn` —
it looks like a pointer to a pointer, but no new level appears: calling a pointer just repeats what it points
at (functions, Weathergirl functions, classes, an object's methods). Decisions made on the way, as simple as
possible: a file runs **once** (later uses give the same file; a file that broke stays broken — no half-run
re-runs); paths start at the folder of the file that has the line (the files module too); every file has its
**own Weathergirl scope**, so `use files` in one file can't secretly make another work; names of a file can be
changed from outside but not created; circles are an error that draws the circle; a mistake in a file's text
can't be caught by a plan. Under the hood the engine learned that a program has several files: every node and
error carries its file, errors show that file's line, and the path to death names the file of each step
(`deep (called on line 4, parts/a.qn)`, `parts/a.qn (brought in on line 2)`). A pointer at a method used to be
refused with a false "no such method" (a 1.2 bug) — now it works. `queen test` learned `parts/` folders (helper
files copied along, not run). Spec §8.11, §8.18, §8.19, §9.1, §12.3, §13.1, grammar; golden tests in `tests/use`
and `tests/pointers`. `QUEEN_LEVEL=1.0` hides all of it.
**RU.** Замена питоновскому `import` от Hronosin: одна инструкция для любой зависимости, и она говорит, *что*
подключает, чтобы компилятор не гадал, — `как файл используй "враги.qn" [под именем недруги]`,
`как модуль используй файлы`, `как библиотеку используй "…"` (часть про библиотеки на C — следующий шаг 1.2). В
отличие от `import`, ничего никогда не скачивается молча: файл уже лежит на месте — руками или через фетч.
Каждое `как ВИД используй` — одна фраза в картах (`как файл используй` / `as file use`), поэтому `как`, `файл`,
`as`, `file` остаются свободными для имён; новое только `под именем` / `named`. Выбор вместе с Hronosin: по
умолчанию файл зовётся своим именем (`враги.создай()`), `под именем` даёт другое; и «переиспользование функции
через указатель»: `пусть создай = указатель на враги.создай` — выглядит как указатель на указатель, но нового
уровня не появляется: вызов указателя просто повторяет то, на что он указывает (функции, функции Weathergirl,
классы, методы объекта). Решения по дороге, как можно проще: файл запускается **один раз** (дальше — тот же
файл; сломавшийся так и остаётся сломанным — никаких перезапусков наполовину выполненного); пути считаются от
папки файла, где стоит строка (и в модуле файлов тоже); у каждого файла **своя область Weathergirl**, так что
`используй файлы` в одном файле не может тайком заставить работать другой; имена файла можно менять снаружи,
но не создавать; круги — ошибка, которая рисует круг; ошибку в тексте файла план не ловит. Под капотом движок
узнал, что программа бывает из нескольких файлов: каждый узел и каждая ошибка знают свой файл, ошибка
показывает строку из того файла, а путь к смерти называет файл каждого шага (`deep (вызвана на строке 4,
parts/a.qn)`, `parts/a.qn (подключён на строке 2)`). Указатель на метод раньше отклонялся с ложным «нет такого
метода» (баг 1.2) — теперь работает. `queen test` научился папкам `parts/` (вспомогательные файлы копируются
вместе с тестом и не запускаются). Спека §8.11, §8.18, §8.19, §9.1, §12.3, §13.1, грамматика; эталонные тесты в
`tests/use` и `tests/pointers`. `QUEEN_LEVEL=1.0` всё это прячет.

### D-055 — C libraries: `as library use` with prototypes from the header; language 1.2 · Библиотеки на C: `как библиотеку используй` с прототипами из заголовка; язык 1.2 (2026-12-02)

**EN.** The second half of what Hronosin tied together with pointers. Syntax — his choice of three: the block
under `as library use "libm.so.6" [named m]:` holds **C prototypes as in the header**, copied line for line
(`double frexp(double x, int *exp);`, the `;` optional), not a QUEEN-flavoured rewrite: a library can't say
what it takes, the header can, and the program shouldn't make anyone translate it. The lexer knows it is in
such a block (`;` and `...` mean something only there — `let x = 1;` is still the old friendly error), and
`show` never translates C's words. How it calls, without libffi or assembler: on x86-64 and AArch64 System V,
whole numbers/pointers and fractions go in separate registers, each class counted on its own, so every C
function is called as `f(i0…i5, d0…d7)` through three pointer types (by the result: whole, double, float);
a float argument travels as its bits in a double register. Limits that follow honestly: 6 + 8 parameters, no
structs by value, no `...`, no callbacks — each an error that says so (structs come with Redo, D-047).
Decisions made on the way: system libraries by name, your own by a path from the file's folder — and a path
to a system library gets the Queen's advice (the reminder from D-037); nothing is ever downloaded; default
name `libm.so.6` → `m`; `char *` is text both ways (a copy, NULL ↔ nothing, non-UTF-8 → �); `int *` & co.
take `pointer to x` — C writes, x changes (the link to D-053); other pointers are pointers from C; QUEEN never
frees what C gives; results that are ∞/NaN are errors (QUEEN numbers are finite). A crash in C (SIGSEGV, SIGBUS,
SIGFPE, SIGILL, on its own signal stack) is caught and reported like any error — function, library, line,
autopsy — and the program stops (a plan can't catch it: C's memory can't be trusted after). Found on the way
and fixed: `named` had become a reserved word in D-054, which would break a 1.0 program with a variable called
`named` — against the 1.x stability rule (§1). Now it is a keyword only right after the name in an `as … use`
line. **Language 1.2**: files as names (D-054), pointers (D-053), C libraries — all KING-only (the prototype
stays 1.0), all hidden by `QUEEN_LEVEL=1.0`. Spec §15 (new), §8.19, §14, grammar; golden tests `tests/clib`
(glibc: Linux on x86-64/AArch64).
**RU.** Вторая половина того, что Hronosin связал с указателями. Синтаксис — его выбор из трёх: в блоке под
`как библиотеку используй "libm.so.6" [под именем м]:` лежат **прототипы C как в заголовке**, скопированные
строка в строку (`double frexp(double x, int *exp);`, `;` по желанию), а не пересказ в стиле QUEEN: библиотека не
может сказать, что принимает, а заголовок может, и программа не должна заставлять его переводить. Лексер знает,
что он внутри такого блока (`;` и `...` что-то значат только там — `пусть x = 1;` по-прежнему даёт старую дружелюбную
ошибку), а `show` никогда не переводит слова C. Как идёт вызов без libffi и ассемблера: в x86-64 и AArch64 System V
целые/указатели и дробные едут в разных регистрах, и каждый класс считается сам по себе, поэтому любая функция C
зовётся как `f(i0…i5, d0…d7)` через три типа указателя (по результату: целое, double, float); аргумент float едет
своими битами в регистре double. Честные пределы отсюда: 6 + 8 параметров, никаких структур по значению, `...` и
обратных вызовов — каждое ошибка, которая так и говорит (структуры придут с Redo, D-047). Решения по дороге:
системные библиотеки — по имени, свои — путём от папки файла, а путь к системной библиотеке получает совет
Королевы (то самое напоминание из D-037); ничего никогда не скачивается; имя по умолчанию `libm.so.6` → `m`;
`char *` — текст в обе стороны (копия, NULL ↔ ничего, не UTF-8 → �); `int *` и компания берут `указатель на x` —
C пишет, x меняется (связь с D-053); прочие указатели — указатели из C; QUEEN не освобождает то, что дал C; ∞/NaN в
ответе — ошибка (числа QUEEN конечны). Падение в C (SIGSEGV, SIGBUS, SIGFPE, SIGILL, на своём стеке сигналов)
ловится и показывается как любая ошибка — функция, библиотека, строка, вскрытие, — и программа останавливается
(план это не ловит: памяти C после такого верить нельзя). Найдено и исправлено по дороге: в D-054 `named` стал
зарезервированным словом, и программа 1.0 с переменной `named` сломалась бы — против правила стабильности 1.x
(§1). Теперь это служебное слово только сразу после имени в строке `as … use`. **Язык — 1.2**: файлы как имена
(D-054), указатели (D-053), библиотеки на C — всё только в KING (прототип остаётся 1.0), всё прячется под
`QUEEN_LEVEL=1.0`. Спека §15 (новый), §8.19, §14, грамматика; эталонные тесты `tests/clib` (glibc: Linux на
x86-64/AArch64).

### D-056 — Redo files: C libraries with structs, in QUEEN's shape (1.3) · Файлы Redo: библиотеки C со структурами в форме QUEEN (1.3) (2026-12-03)

**EN.** The Redo of D-047, first layer: a `.redo` file describes a C library once. Three choices by Hronosin:
structs are **dictionaries plus a maker** (`rl.Vector2(10, 20)` = `{x: 10, y: 20}` — procedural, data apart
from functions), the file is in **QUEEN's own shape** (`struct Vector2:` / `x, y: float`, `func f(a: int) -> T`,
`const RED = Color(…)`), not a header excerpt, and it is used with the same `as library use "raylib.redo"`.
The `library` line comes first and is loaded before anything else: if it's missing, the error stands on that
line ("it said so up front") — D-047's "falls and stands its ground". The format's words (library, struct,
const, and Russian ones) are words of the format only: programs keep them as names (1.x stability); `->`
exists only in .redo files. Decisions made on the way: a maker fills fields in order and zeroes the rest,
checking each value against its C type; a dictionary must have exactly the struct's fields; structs come back
as new dictionaries; `Vector2 *` takes `pointer to v` like `int *` (copy in, copy back); constants are values in
the namespace; a .redo is read once. **The ABI work** — still no libffi: the call shape grew to 8 whole + 8
fraction registers + 16 stack words, and arguments are laid out per machine — x86-64 eightbyte classes
(INTEGER/SSE, memory over 16 bytes, hidden result pointer) and AArch64 rules (HFAs in v-registers, ≤16 bytes in
x-registers, a pointer to a copy above that, x8 for big results); whatever doesn't fit in registers goes to the
stack in order, so the old "6 + 8" limit is gone (checked when the library is brought in). Tested against a
little C library built by `make` (`tests/redo/parts/qrtest.c`: every class both ways, stack overflow, a medley
of everything), on x86-64 (gcc, clang, ASan/UBSan) and on AArch64 under qemu — a new CI job. macOS on ARM is
left out for now (its stack packing differs).
**RU.** Redo из D-047, первый слой: файл `.redo` описывает библиотеку C один раз. Три выбора Hronosin: структуры —
**словари плюс сборщик** (`rl.Vector2(10, 20)` = `{x: 10, y: 20}` — процедурно, данные отдельно от функций), файл —
в **собственной форме QUEEN** (`struct Vector2:` / `x, y: float`, `func f(a: int) -> T`, `const RED = Color(…)`), а
не кусок заголовка, и подключается тем же `как библиотеку используй "raylib.redo"`. Строка `library` идёт первой и
загружается раньше всего: если библиотеки нет, ошибка стоит на этой строке («я же сказал заранее») — то самое
«падает и качает права» из D-047. Слова формата (library, struct, const и русские) — только слова формата: в
программах они остаются именами (стабильность 1.x); `->` есть только в файлах .redo. Решения по дороге: сборщик
заполняет поля по порядку и обнуляет остальные, сверяя каждое значение с типом C; у словаря должны быть ровно поля
структуры; структуры возвращаются новыми словарями; `Vector2 *` берёт `указатель на в`, как `int *` (копия туда,
копия обратно); константы — значения среди имён; .redo читается один раз. **Работа с ABI** — по-прежнему без libffi:
форма вызова выросла до 8 целых + 8 дробных регистров + 16 слов стека, и аргументы раскладываются по правилам
машины — классы восьмибайтов x86-64 (INTEGER/SSE, память больше 16 байт, скрытый указатель на результат) и правила
AArch64 (HFA в v-регистрах, ≤16 байт в x-регистрах, указатель на копию — больше, x8 для больших результатов); что не
влезло в регистры — на стек по порядку, так что старого предела «6 + 8» больше нет (проверяется при подключении).
Проверено на маленькой библиотеке C, которую собирает `make` (`tests/redo/parts/qrtest.c`: каждый класс в обе
стороны, переполнение на стек, смесь всего сразу), на x86-64 (gcc, clang, ASan/UBSan) и на AArch64 под qemu — новая
задача в CI. macOS на ARM пока не поддерживается (там иначе упаковывается стек).

### D-057 — `window` / `окно`: the first library that comes with QUEEN (1.3) · `окно` / `window`: первая библиотека, которая приходит с QUEEN (1.3) (2026-12-03)

**EN.** Hronosin's choices: no special `use window` — the window is brought in like any library, by name:
`as library use "window"` / `как библиотеку используй "окно"`; inside is Redo (raylib) plus a friendly layer; the
game loop is an ordinary `while window.frame():`, no new syntax. How it's built, as simply as possible: a name
without `/` that matches a library shipped with QUEEN wins over the system's (the same "by name: the
system's / with a path: yours" rule, QUEEN being part of the system). Shipped libraries are plain files kept in
the binary next to `lang/` (`lib/raylib.redo`, `lib/window.qn`), run like any other file brought in, so their
errors point into them (`<queen>/window.qn`). `raylib.redo` covers what mini-games need from raylib 5.5 under
raylib's own names (window, drawing, text and fonts, input, collisions, textures, colors) and asks for
`libraylib.so.550` (Fedora's `raylib` package; macOS names too). `window.qn` is QUEEN — the friendly layer is
written in the language itself — with every name in English and Russian (aliases are plain `let`s), positions
in pixels, colors as dictionaries, `frame()` doing EndDrawing/WindowShouldClose/BeginDrawing, opening a default
800×450 window if `open` wasn't called (so a forgotten `open` can't crash raylib), keys by name
(`"вправо"`, `"space"`, letters, digits — an unknown name is the dictionary's own error), shapes as dictionaries
for `touch`. Found on the way: raylib's own font has only English letters, so `open` loads a system font with
Cyrillic (Adwaita, Noto, DejaVu, Liberation… the first one there) through `LoadCodepoints`/`LoadFontEx` — which
made a good test of the ABI work: a 48-byte `Font` by value both ways, an `int *` from C passed back in.
`use window` keeps its old "not ready" error, because that output is part of the prototype's frozen golden
tests. Tested with raylib 5.5 built from source under Xvfb: a smoke test of every name (also on the ASan build
and with Episode X at every statement) in a new CI job, and `examples/13_звездопад.qn`, a whole little game,
whose screenshot is in the README. `queen check` learned `.redo` files, and `make test` checks both shipped files.
**RU.** Выбор Hronosin: никакого особого `используй окно` — окно подключается как любая библиотека, по имени:
`как библиотеку используй "окно"` / `as library use "window"`; внутри Redo (raylib) плюс дружелюбный слой; игровой
цикл — обычный `пока окно.кадр():`, без нового синтаксиса. Как сделано, как можно проще: имя без `/`, совпадающее с
библиотекой, которая идёт с QUEEN, побеждает системную (то же правило «по имени — системная, с путём — твоя», QUEEN
здесь часть системы). Встроенные библиотеки — обычные файлы, которые лежат в бинарнике рядом с `lang/`
(`lib/raylib.redo`, `lib/window.qn`) и подключаются как любой другой файл, так что их ошибки показывают внутрь них
(`<queen>/window.qn`). `raylib.redo` покрывает то, что мини-играм нужно из raylib 5.5, под собственными именами
raylib (окно, рисование, текст и шрифты, ввод, столкновения, текстуры, цвета), и просит `libraylib.so.550` (пакет
`raylib` в Fedora; имена для macOS тоже). `window.qn` написан на QUEEN — дружелюбный слой написан на самом языке, —
и каждое имя есть по-английски и по-русски (синонимы — простые `пусть`); положения в пикселях, цвета — словари,
`кадр()` делает EndDrawing/WindowShouldClose/BeginDrawing и открывает окно 800×450, если `открой` не позвали (так
забытый `открой` не уронит raylib), клавиши по имени (`"вправо"`, `"space"`, буквы, цифры — неизвестное имя даёт
собственную ошибку словаря), фигуры для `касаются` — словари. Найдено по дороге: в шрифте raylib только английские
буквы, поэтому `открой` загружает системный шрифт с кириллицей (Adwaita, Noto, DejaVu, Liberation… первый, что
нашёлся) через `LoadCodepoints`/`LoadFontEx` — и это вышла хорошая проверка работы с ABI: 48-байтовый `Font` по
значению в обе стороны и `int *` из C, переданный обратно. `используй окно` оставил прежнюю ошибку «не готов»,
потому что этот вывод — часть замороженных эталонных тестов прототипа. Проверено на raylib 5.5, собранном из
исходников под Xvfb: тест каждого имени (ещё и на сборке с ASan и с Episode X на каждой команде) в новой задаче CI и
`examples/13_звездопад.qn` — целая маленькая игра, её снимок в README. `queen check` научился файлам `.redo`, а
`make test` проверяет оба встроенных файла.

### D-058 — Lists as C arrays; `as WHAT use` is open-ended (1.3) · Списки как массивы C; `как ЧТО используй` открыт (1.3) (2026-12-04)

**EN.** First step toward OpenGL (vertices, matrices, shader sources are arrays). A pointer that says what it
points at takes a QUEEN list: C gets an array of the items, each converted to the pointed type, plus one zeroed
item (so NULL-terminated arrays like `const char *const *` work); if the pointer isn't `const`, what C wrote
comes back into the list's items after the call — the same "C writes, the variable changes" as `pointer to x`
(D-055). Errors name the item (`const float *xs, item 2`, nested fields too). `void *` can't take a list —
nothing says what's inside — and the hint points at Redo, which may be more exact than C: `data: float[]`.
For that, C types now remember whether what the last `*` points at is `const`, and parameters may be written
`T[]` in .redo files (and `T a[]` in blocks, as before, now with const kept). The list's length is C's to
respect: QUEEN can't know how far C writes. Tested on x86-64 (gcc, clang, ASan/UBSan, Episode X at every
statement) and AArch64 under qemu. — Also recorded from the same talk (Hronosin): `as WHAT use` is meant to be
open — not three phrases but a slot for any kind of dependency, each telling the compiler what to do with it:
file, module, library, and next **api** (OpenGL/Vulkan/OpenAL: a specification with a version tree, a loader
and a driver to ask), later **abi** and **standard** (`as standard use "weathergirl" version "1.1"`, a cousin of
`QUEEN_LEVEL`); `version "…"` becomes a common part of the form; kinds will live in a table in the language
maps (both languages) with one handler each. And Hronosin's idea for versions: one .redo per library with a
**version tree** — each function says where it appears and where it's gone (`since 1.0, gone in core`), the
program names its node (`"3.3 core"`), Redo walks the tree and gives exactly what's there; errors say "appeared
in 4.3". Planned order: arrays (this) → kinds table + version tree (tried on raylib 5.0/5.5) → GL loader and the
driver check → a .redo generated from Khronos's gl.xml → the first triangle.
**RU.** Первый шаг к OpenGL (вершины, матрицы, исходники шейдеров — это массивы). Указатель, который говорит, на что
указывает, берёт список QUEEN: C получает массив элементов, каждый переведён в нужный тип, плюс один нулевой элемент
(так работают массивы, кончающиеся NULL, вроде `const char *const *`); если указатель не `const`, то, что C записал,
после вызова возвращается в элементы списка — то же «C пишет — переменная меняется», что и `указатель на x` (D-055).
Ошибки называют элемент (`const float *xs, элемент 2`, и вложенные поля тоже). `void *` список не берёт — ничто не
говорит, что внутри, — а подсказка ведёт в Redo, который может быть точнее C: `data: float[]`. Для этого типы C теперь
помнят, `const` ли то, на что указывает последняя `*`, а параметры в файлах .redo можно писать `T[]` (и `T a[]` в
блоках, как раньше, теперь с сохранённым const). Длину списка соблюдает C: QUEEN не может знать, как далеко C пишет.
Проверено на x86-64 (gcc, clang, ASan/UBSan, Episode X на каждой команде) и AArch64 под qemu. — Из того же разговора
записано (Hronosin): `как ЧТО используй` задуман открытым — не три фразы, а место для любого вида зависимости, и каждый
вид говорит компилятору, что с ним делать: файл, модуль, библиотека, дальше **апи** (OpenGL/Vulkan/OpenAL:
спецификация с деревом версий, загрузчик и драйвер, которого надо спросить), потом **аби** и **стандарт**
(`как стандарт используй "weathergirl" версии "1.1"`, родственник `QUEEN_LEVEL`); `версии "…"` становится общей
частью формы; виды будут лежать в таблице в картах языка (на обоих языках), у каждого свой обработчик. И идея Hronosin
про версии: один .redo на библиотеку с **деревом версий** — у каждой функции написано, где она появилась и где её
убрали (`since 1.0, gone in core`), программа называет свой узел (`"3.3 core"`), Redo проходит по дереву и даёт ровно
то, что там есть; ошибки говорят «появилась в 4.3». Порядок: массивы (этот шаг) → таблица видов + дерево версий
(обкатать на raylib 5.0/5.5) → загрузчик GL и проверка драйвера → .redo, сгенерированный из gl.xml Khronos → первый
треугольник.

### D-059 — Kinds in one table; versions as a tree in Redo (1.3) · Виды одной таблицей; версии деревом в Redo (1.3) (2026-12-04)

**EN.** Second step toward OpenGL, tried on raylib. (1) **Kinds.** What may stand in `as WHAT use` is one table in
`queen` (`USE_KINDS`, support.c), read by the lexer, the parser and their messages; the words live in the language
maps. A new kind (api, abi, standard) is a line there, its words and a handler — not new grammar. (2) **The use
line** gets `version "5.5"` (`версии "5.5"`) after the name, before or after `named`, once each. Like `named`, it is
a keyword only in that place, so 1.0 programs keep `version` as a name (tested). Only a library with a Redo file
has versions to choose from; elsewhere it's an error at parse time. (3) **Redo** (Hronosin's idea): a `versions:`
block lists the library's versions as a **tree** — each one `after` the one it grew from, listed above (so no
cycles, and branches like `"3.3 core"` / `"3.3 compatibility"` come for free); `func` and `const` take `since "V", …`
and `gone "V", …`; a library file may say `version "5.5"`; long library lists may be a `library:` block. Something is
in version X when X grew from one of its `since` (or it has none) and from none of its `gone` — one rule, no
numbers compared, so version names are free text ("es 3.0", "1.5 lite"). Russian words: версии, после, версия,
появилась, убрана (feminine both for функция and константа). (4) **Which file loads:** exactly the asked version,
then a newer one of its line, then files that name no version (taken at the program's word); a file of another
version loads only to say "asks for 5.5, this machine has 5.0". The program sees **the version it asked for**,
whatever loaded — the same idea GL will need (a 4.6 driver serving a 3.3 core program). Without a version: the first
file that loads, and its version. (5) **What isn't in the version isn't in the names.** Not stubs: the names simply
aren't there, and the error for a missing name looks in the Redo file and says why — appeared in, gone since, gone
in the newer file that's here, or missing from the file found. A function *with* versions missing from the file
doesn't stop the program at load (the file may be another version than it says); one without versions still does
(D-047's stand-your-ground). One program, one version of a library (a second ask for another is an error). — On
raylib, the tree caught real things: 5.0 → 5.5 renamed `IsTextureReady` to `IsTextureValid`; 4.5 lacks
`DrawCircleLinesV`; and raylib 5.0 built with CMake (Fedora, Homebrew) is `libraylib.so.450` — 4.5's name — so that
file says no version and stays honest. The tree also showed a behavior difference our layer now hides: 5.0 measures
`""` as `-spacing` wide; `window.text_width("")` is 0 everywhere. CI's window job now runs raylib 5.5 and 5.0.
Tested on x86-64 (gcc, clang, ASan/UBSan, Episode X at every statement) and AArch64 under qemu; raylib 5.0 and 5.5 by
hand and in CI. Next: the GL loader and the driver check (`api`).
**RU.** Второй шаг к OpenGL, обкатанный на raylib. (1) **Виды.** Что может стоять в `как ЧТО используй` — одна таблица
в `queen` (`USE_KINDS`, support.c), её читают лексер, парсер и их сообщения; слова лежат в картах языка. Новый вид
(апи, аби, стандарт) — это строка там, его слова и обработчик, а не новая грамматика. (2) **Строка подключения**
получает `версии "5.5"` (`version "5.5"`) после имени, до или после `под именем`, каждое по разу. Как и `под именем`,
это ключевое слово только на этом месте, так что в программах 1.0 `version` остаётся именем (есть тест). Версии на
выбор бывают только у библиотеки с файлом Redo; в остальных местах — ошибка при разборе. (3) **Redo** (идея
Hronosin): блок `versions:` перечисляет версии библиотеки **деревом** — каждая `after` той, из которой выросла и
которая перечислена выше (так что циклов нет, а ветки вроде `"3.3 core"` / `"3.3 compatibility"` получаются сами);
`func` и `const` берут `since "V", …` и `gone "V", …`; файл библиотеки может сказать `version "5.5"`; длинный список
файлов можно писать блоком `library:`. Что-то есть в версии X, если X выросла из одной из его `since` (или их нет) и ни
из одной его `gone`, — одно правило, без сравнения чисел, так что имена версий — свободный текст ("es 3.0", "1.5
lite"). Русские слова: версии, после, версия, появилась, убрана (женский род подходит и функции, и константе).
(4) **Какой файл загружается:** ровно попрошенной версии, потом более новой той же линии, потом файлы без версии (им
верят на слово программы); файл другой версии загружается только чтобы сказать «просит 5.5, а на этой машине 5.0».
Программа видит **ту версию, которую попросила**, что бы ни загрузилось, — та же мысль понадобится GL (драйвер 4.6
обслуживает программу на 3.3 core). Без версии — первый загрузившийся файл и его версия. (5) **Чего нет в версии,
того нет среди имён.** Не заглушки: имён просто нет, а ошибка о недостающем имени заглядывает в файл Redo и говорит
почему — появилась в, убрали в, убрали в более новом файле, который стоит, или нет в найденном файле. Функция *с*
версиями, которой нет в файле, не останавливает программу при подключении (файл может оказаться не той версии, что
говорит); функция без версий — останавливает, как раньше (D-047: стоять на своём). Одна программа — одна версия
библиотеки (второй запрос другой — ошибка). — На raylib дерево поймало настоящее: 5.0 → 5.5 переименовала
`IsTextureReady` в `IsTextureValid`; в 4.5 нет `DrawCircleLinesV`; а raylib 5.0, собранная через CMake (Fedora,
Homebrew), — это `libraylib.so.450`, имя 4.5, так что этот файл версию не называет и остаётся честным. Ещё дерево
показало разницу в поведении, которую наш слой теперь прячет: 5.0 считает ширину `""` равной `-spacing`;
`окно.ширина_текста("")` — 0 везде. В CI задача window теперь гоняет raylib 5.5 и 5.0. Проверено на x86-64 (gcc,
clang, ASan/UBSan, Episode X на каждой команде) и AArch64 под qemu; raylib 5.0 и 5.5 — руками и в CI. Дальше:
загрузчик GL и проверка драйвера (`апи`).

### D-060 — `нет` is `false`; map lines carry their version (1.3) · `нет` — это `ложь`; строки карт знают свою версию (1.3) (2026-12-04)

**EN.** Writing the parkour example, the first thing typed was `нет` — and QUEEN didn't know it, while English had
`yes`/`no` since 1.0 and Russian only `да` without its pair. Hronosin: all for such conveniences. So `нет` is a
second spelling of `false`; `ложь` stays the one shown. A new spelling reserves a word, which 1.x promises not to do
to 1.0 programs — `named` and `version` dodged that by being contextual, a value word can't. Two parts, then:
(1) **map lines carry their version**: `[1.3] false = нет`. `QUEEN_LEVEL=1.0` skips bracketed lines, the frozen
prototype skips them too, so the 1.0 language and the differential tests stay exactly as they were. The words of
1.2 and 1.3 (`pointer`, the `as … use` kinds, `named`, `version`) moved to this mark, replacing the list that was
hard-coded in `queen` — which words are newer now lives in one place, the maps. (2) **The honest error** for the
rare 1.0 program that used such a word as a name: not "a keyword can't be a value" (it *is* a value) but
`value_not_name` — "«нет» is already a value (ложь), so it can't be a name; pick another, e.g. «нет_»". The parkour
example now says `нет`.
**RU.** Когда писался пример с паркуром, первым набралось `нет` — и QUEEN его не знал, хотя в английском `yes`/`no`
есть с 1.0, а в русском было только `да` без пары. Hronosin: только за такие удобства. Так что `нет` — второе
написание `false`; показывается по-прежнему `ложь`. Новое написание резервирует слово, а 1.x обещает не делать так с
программами 1.0 — `под именем` и `версии` обошли это, будучи контекстными, слово-значение так не может. Поэтому две
части: (1) **строки карт знают свою версию**: `[1.3] false = нет`. `QUEEN_LEVEL=1.0` пропускает строки со скобками,
замороженный прототип тоже, так что язык 1.0 и сравнительные тесты остались ровно какими были. Слова 1.2 и 1.3
(`pointer`, виды `как … используй`, `под именем`, `версии`) переехали на эту метку вместо списка, зашитого в `queen`, —
какие слова новее, теперь хранится в одном месте, в картах. (2) **Честная ошибка** для редкой программы 1.0, где такое
слово было именем: не «служебное слово нельзя использовать как значение» (оно и *есть* значение), а `value_not_name` —
«„нет“ — это уже значение (ложь), поэтому именем оно быть не может; придумай другое, например „нет_“». Пример с
паркуром теперь говорит `нет`.

### D-061 — Word forms in the maps: they explain, they don't allow (1.3) · Формы слов в картах: объясняют, а не разрешают (1.3) (2026-12-04)

**EN.** Hronosin's idea: language packs like Redo — the base words and their possible forms. The trap: every
spelling of a keyword is reserved everywhere (§4.3), so accepting all forms would take `библиотеке`, `версию`,
`каждой` away from names. And Hronosin drew the line himself: QUEEN speaks up when a wrong form *breaks* something
("как библиотекой используй"); "16 раза" breaks nothing, let it be. So: a `forms:` block in each map (a word, then its
other forms; an explicit list, by hand — Hronosin is for that too; Russian rules guess wrong too often:
книга → книги, свеча → свечи). Forms are never keywords. The lexer, when the words of a multi-word phrase are there
with at least one exact and the rest other forms of the phrase's words, only *notes* it; the program is read exactly
as before. If a parse error is raised on that line, the note replaces it: `word_form`, pointing at the word, with
the phrase as the hint. A line that parses — `для каждой в список:`, a variable named `каждой` — is untouched, so
1.x programs keep working. Single words are left alone (a form of a one-word keyword would be a reserved word in
disguise). Russian forms cover каждый, файл, модуль, библиотека, используй, имя, указатель; English: use, file,
module, library, pointer. The frozen prototype and QUEEN_LEVEL=1.0 ignore the block.
**RU.** Идея Hronosin: языковые пакеты как Redo — базовые слова и их возможные формы. Ловушка: каждое написание
ключевого слова зарезервировано везде (§4.3), так что принять все формы значило бы отнять у имён `библиотеке`,
`версию`, `каждой`. И Hronosin сам провёл границу: QUEEN говорит, когда неправильная форма *ломает* что-то («как
библиотекой используй»); «16 раза» ничего не ломает — пусть пишет. Поэтому: блок `forms:` в каждой карте (слово, за ним
его другие формы; явный список, руками — Hronosin за; русские правила слишком часто угадывают неверно: книга → книги,
свеча → свечи). Формы никогда не становятся ключевыми словами. Лексер, когда слова многословной фразы на месте — хотя бы
одно точно, остальные в других формах слов фразы, — только *отмечает* это; программа читается ровно как раньше. Если на
этой строке случается ошибка разбора, отметка её заменяет: `word_form`, указывает на слово, подсказка — фраза. Строка,
которая разбирается, — «для каждой в список:», переменная `каждой`, — не трогается, так что программы 1.x продолжают
работать. Одиночные слова не трогаются (форма однословного ключевого слова была бы замаскированным
зарезервированным словом). Русские формы: каждый, файл, модуль, библиотека, используй, имя, указатель; английские: use,
file, module, library, pointer. Замороженный прототип и QUEEN_LEVEL=1.0 блок не замечают.

### D-062 — Sound in `window` (1.3) · Звук в `окне` (1.3) (2026-12-04)

**EN.** The game kit wasn't whole without sound (Hronosin: sound first, then the 1.3 release; GL waits). raylib.redo
gets the audio part (device, Sound, Music, Wave; `Is…Ready` gone and `Is…Valid` since 5.5, `LoadSoundAlias` since
5.0 — the version tree at work again), and `window` a friendly layer: `sound(path)` for short sounds, `music(path)`
streamed round and round (`frame()` feeds every music that plays — a beginner can't forget `UpdateMusicStream`),
`play`, `stop`, `volume`, and `tone(note, seconds)`: a beep made right in the program — a sine with soft ends,
built as an 8-bit .wav in memory (a QUEEN list becomes a C array, D-058). A note is a pitch in hertz or a name:
`"A4"`, `"ля4"`, `"до#5"`, `"Bb3"` (equal temperament, A4 = 440). So the parkour example has sounds with no sound
files at all. Choices: (1) **files from the program's folder**, as with `files` — a new `files.full_path` /
`полный_путь` (1.3) turns a program's path into the real one, and the libraries that come with QUEEN already
count from the program's folder; a missing file is an error at once, naming it (fonts got the same fix). (2) **No
sound card is no error**: the device is opened when the first sound is made; if it isn't there, everything goes
on, quietly, and the program's output is the same — tested both ways, and CI runs PulseAudio's null sink so the
"on" side is tested too. (3) A name missing from a Redo library now gets a hint about the .redo file, not about a
C block (`library_no_name_redo`). Not yet: errors raised inside `window` point at `window.qn`'s line, with the
path to it; pointing at the program's own line is a polish item for the standard library.
**RU.** Набор для игр был неполным без звука (Hronosin: сначала звук, потом выпуск 1.3; GL подождёт). raylib.redo
получил аудио (устройство, Sound, Music, Wave; `Is…Ready` убрали и `Is…Valid` появились в 5.5, `LoadSoundAlias` — с
5.0: дерево версий снова в деле), а `окно` — дружелюбный слой: `звук(путь)` для коротких звуков, `музыка(путь)` —
по ходу и по кругу (`кадр()` сам кормит всю играющую музыку — новичок не забудет `UpdateMusicStream`), `играй`,
`стоп`, `громкость` и `тон(нота, секунды)`: писк, сделанный прямо в программе, — синус с мягкими краями, собранный
как 8-битный .wav в памяти (список QUEEN становится массивом C, D-058). Нота — это высота в герцах или имя:
`"ля4"`, `"до#5"`, `"A4"`, `"Bb3"` (равномерный строй, ля4 = 440). Так что у паркура есть звуки вообще без файлов
звуков. Выборы: (1) **файлы — от папки программы**, как у `файлов`: новая `files.full_path` / `полный_путь` (1.3)
превращает путь программы в настоящий, а библиотеки, которые приходят с QUEEN, и так считают от папки программы;
файла нет — ошибка сразу, с его именем (шрифты получили то же исправление). (2) **Нет звуковой карты — не
ошибка**: устройство открывается, когда делается первый звук; если его нет, всё идёт дальше, тихо, и вывод
программы тот же — проверено в обе стороны, а CI запускает нулевой выход PulseAudio, чтобы проверялась и сторона
«есть». (3) Имя, которого нет в библиотеке из Redo, теперь получает подсказку про файл .redo, а не про блок C
(`library_no_name_redo`). Пока нет: ошибки внутри `окна` показывают строку `window.qn` с путём до неё; показывать
строку самой программы — пункт причёсывания стандартной библиотеки.

### D-063 — PLAN: Hero, Execution Clap, Snow Drive — zones for QUEEN code · ПЛАН: Hero, Execution Clap, Snow Drive — зоны для кода на QUEEN (2026-12-04)

*Status: a plan, agreed in outline; Hronosin reviews it before any code. Target: after 1.3 and the standard-library
polish, before GL.* · *Статус: план, согласован в общих чертах; Hronosin проверяет его до кода. Когда: после 1.3 и
причёсывания стандартной библиотеки, до GL.*

**EN.** Hronosin's idea: you don't want to trust someone else's QUEEN code, so the VM is split into zones, and a zone
can be killed without killing the VM. The names are his, after songs and their lyrics: **Hero** (Mili — the first
Project Moon reference) — the zones; **Execution Clap** (Trap Chick) — forced death of a zone's code inside the VM;
**Snow Drive** (Omoi) — the marks that tell Execution Clap what belongs to which zone. Every file that carries
logic is a program — the Unix way.
- **Scope.** QUEEN code only. C libraries are at your own risk: C in the same process sees all its memory, and no
  VM can wall it in (that would take a separate process — not planned). So a zone may not `as library use` by
  default; allowing it is an explicit "yes", and the zone then says plainly it has no protection. `window` is a
  permission of its own: QUEEN on top of raylib, a narrow, checked API — still a conscious "yes".
- **Hero — a zone is like a C++ namespace:** a block with a beginning and an end, opened anywhere, as often as
  needed; reopening continues the same zone. Names inside are reached as `zone.name`. Nothing new is needed to
  bring code in: whatever is brought in inside the block lives in the zone.
  ```
  зона "чужое" (время: 2 секунды):
      как файл используй "мод.qn" под именем мод
  скажи чужое.мод.что_то()
  ```
- **Snow Drive — a mark on every object, like ZGC's colored pointers.** The VM sets it itself on every function,
  list, dictionary, made in controlled code; in uncontrolled code (manual memory, D-017 — not there yet) you set
  it yourself, on memory. In KING the mark is a field in the object header, not bits of the pointer: values are
  already tagged, pointer bits buy nothing and sanitizers dislike them — same idea as ZGC. The marks give
  Execution Clap its view of the zone. Two things follow from them:
  1. **A write barrier, as in ZGC:** zone code may read what it is given and may not change objects with another
     zone's mark — the program's dictionaries, lists, variables. So nothing needs copying at the border; the mark
     says whose it is. Pointers (D-053) stay inside their zone.
  2. **Execution by marks:** the stack unwinds to where the zone was entered; the zone is marked dead; calling its
     functions afterwards is an honest error: "чужое.помощник: the zone «чужое» was executed (over 2 seconds on
     line 14, мод.qn)". The program goes on.
- **Execution Clap's triggers:** time, steps, memory — checked where the VM already stops at every statement (where
  Episode X lives). Useful even without distrust: a beginner's endless loop becomes "killed: ran 10 seconds on
  line 7".
- **Open points, with the proposed answers:** limits are written on the first opening (`зона "…" (время: 2
  секунды):`) and reopenings inherit them; zone code may read data passed in and may not change it.
- **Order:** (1) the `зона` block, reopening, `zone.name`, marks on objects; (2) Execution Clap — time and steps,
  killing a zone, dead functions; (3) the write barrier; (4) permissions — files, `window`, C (explicit, and
  honest about it).

**RU.** Идея Hronosin: не хочешь доверять чужому коду на QUEEN — VM делится на зоны, и зону можно убить, не убивая VM.
Имена его, по песням и их текстам: **Hero** (Mili — первая отсылка к Project Moon) — зоны; **Execution Clap** (Trap
Chick) — принудительная смерть кода зоны внутри VM; **Snow Drive** (Omoi) — метки, которые говорят Execution Clap,
что какой зоне принадлежит. Каждый файл, который несёт логику, — программа, по-юниксовски.
- **Границы.** Только код на QUEEN. C-библиотеки — на свой страх и риск: C в том же процессе видит всю его память, и
  никакая VM его не запрёт (для этого нужен отдельный процесс — не в планах). Поэтому зоне по умолчанию нельзя `как
  библиотеку используй`; разрешить — явное «да», и тогда зона прямо говорит, что защиты у неё нет. `окно` — отдельное
  разрешение: QUEEN поверх raylib, узкий проверенный API — но всё равно осознанное «да».
- **Hero — зона как пространство имён C++:** блок с началом и концом, открывается где угодно и сколько угодно раз;
  переоткрытие продолжает ту же зону. Имена внутри — через `зона.имя`. Для подключения ничего нового не нужно: что
  подключено внутри блока, то живёт в зоне.
- **Snow Drive — метка на каждом объекте, как цветные указатели в ZGC.** VM ставит её сама на каждую функцию, список,
  словарь, созданные в контролируемом коде; в неконтролируемом (ручная память, D-017 — её пока нет) ставишь сам, на
  память. В KING метка — поле в заголовке объекта, а не биты указателя: значения и так помечены, биты указателя ничего
  не дают, а санитайзеры их не любят, — смысл тот же, что в ZGC. Метки дают Execution Clap видимость зоны. Из них
  следуют две вещи:
  1. **Барьер записи, как в ZGC:** код зоны может читать то, что ему дали, и не может менять объекты с меткой чужой
     зоны — словари, списки, переменные программы. Так что на границе ничего не копируется: метка говорит, чьё это.
     Указатели (D-053) остаются внутри своей зоны.
  2. **Казнь по меткам:** стек разматывается до входа в зону; зона помечается мёртвой; вызов её функций потом — честная
     ошибка: «чужое.помощник: зону „чужое“ казнили (больше 2 секунд на строке 14, мод.qn)». Программа живёт дальше.
- **Что запускает Execution Clap:** время, шаги, память — проверяются там, где VM и так останавливается на каждой
  команде (где живёт Episode X). Полезно и без недоверия: вечный цикл новичка превращается в «убил: крутилась 10
  секунд на строке 7».
- **Открытые вопросы, с предложенными ответами:** лимиты пишутся при первом открытии (`зона "…" (время: 2 секунды):`),
  переоткрытия их наследуют; код зоны может читать переданные данные и не может их менять.
- **Порядок:** (1) блок `зона`, переоткрытие, `зона.имя`, метки на объектах; (2) Execution Clap — время и шаги, казнь
  зоны, мёртвые функции; (3) барьер записи; (4) права — файлы, `окно`, C (явно и честно).

### D-064 — Errors: libraries point at your line; `resign` and `need` work anywhere (1.3.x) · Ошибки: библиотеки показывают твою строку; `сдаюсь` и `нужно` работают везде (2026-12-05)

**EN.** First item of polishing the standard library (Hronosin: errors first). (1) **An error inside a library that
comes with QUEEN** was shown inside `window.qn`, with an autopsy of the library's insides — a beginner who wrote
`окно.тон("ху5", 0.2)` saw a line he never wrote and a hundred variables he never made. Now the report is moved to
the program's own line that called into the library (the nearest frame whose call is not in `<queen>/…`), with
what was called underlined (`окно.тон`); the autopsy and the path to death are the caller's; and one line keeps the
truth for whoever wonders: `📚 It happened inside <queen>/window.qn, line 295 (pitch)`. Frames now remember the call
node that made them. The program's own files are not libraries: their errors stay put. The game review of a plan
names the program's line too. (2) **A way for a library to say "error: …"** — not a new word: `resign reason`
already said "I give up, and here is why", but only inside a plan's move. Since 1.3 `resign` and `need` work
anywhere but inside rules: inside a running move (however deep) they fail the move, as before; with no move running
they are runtime errors — `I resign: …`, `Needed: x > 0 — and it isn't so`. So a plan around a call catches a
library's resign — plans stay the only way to handle errors (§11.2). (3) **`message_language()`** /
`язык_сообщений()`: `"en"` or `"ru"` — so a library speaks the human's language; `window` uses it for its own
errors (a note that isn't one, a sound file that isn't there — with where it looked). The 1.0 tests of the old
compile-time errors run at their level through a new `name.level` file; `QUEEN_LEVEL=1.0` keeps 1.0 exactly.
**RU.** Первый пункт причёсывания стандартной библиотеки (Hronosin: сначала ошибки). (1) **Ошибка внутри
библиотеки, которая приходит с QUEEN**, показывалась внутри `window.qn`, со вскрытием внутренностей библиотеки —
новичок, написавший `окно.тон("ху5", 0.2)`, видел строку, которую не писал, и сотню переменных, которых не заводил.
Теперь отчёт переезжает к собственной строке программы, которая позвала библиотеку (ближайший кадр, чей вызов не в
`<queen>/…`), подчёркнуто то, что позвали (`окно.тон`); вскрытие и путь до смерти — вызывающего; и одна строка
сохраняет правду для любопытных: `📚 Это случилось внутри <queen>/window.qn, строка 295 (pitch)`. Кадры теперь помнят
узел вызова, который их создал. Собственные файлы программы — не библиотеки: их ошибки остаются на месте. Разбор
партии плана тоже называет строку программы. (2) **Способ для библиотеки сказать «ошибка: …»** — не новое слово:
`сдаюсь причина` и так говорило «сдаюсь, и вот почему», но только внутри хода плана. С 1.3 `сдаюсь` и `нужно` работают
где угодно, кроме правил: внутри идущего хода (как бы глубоко) они проваливают ход, как раньше; когда ход не идёт —
это ошибки во время работы: `Сдаюсь: …`, `Нужно было: x > 0 — а это не так`. Так что план вокруг вызова ловит
`сдаюсь` библиотеки — планы остаются единственным способом обрабатывать ошибки (§11.2). (3) **`язык_сообщений()`** /
`message_language()`: `"ru"` или `"en"` — чтобы библиотека говорила на языке человека; `окно` пользуется этим в своих
ошибках (нота, которая не нота; файл звука, которого нет, — с тем, где искала). Тесты 1.0 на старые ошибки компиляции
идут на своём уровне через новый файл `имя.level`; `QUEEN_LEVEL=1.0` держит 1.0 в точности.

### D-065 — Reports in words, not pictures · Отчёты словами, а не картинками (1.3.x) (2026-12-05)

**EN.** Hronosin: "great Linus wouldn't approve of emoji in errors". The reason that holds for QUEEN isn't the
kernel's, it's practical: a Linux console (Ctrl+Alt+F3) and old Windows consoles draw boxes instead of 💀; terminals
disagree on how wide an emoji is, so carets can drift; `grep "Error"` over logs is easier without pictures. Rust's
and Elm's errors are the friendliest around and have none — the character lives in the text and the layout
("Autopsy — what was in memory at the moment of death"), and colour, which QUEEN already had (only in a terminal,
`NO_COLOR` respected), does the job the pictures did. So everything QUEEN itself says is plain text: `💀 Error` →
`Error`, `🔬 Autopsy` → `Autopsy`, `📜 Path to death` → `Path to death`, `💡` → `Hint:` (a new ui key, `hint_mark`,
`Подсказка:` in Russian), `🤔`, `📥`, `📚`, `🔍`, `⏹` dropped; a missing file is `Error — file not found: …`; the
interactive prompt is `> ` (was `👑 `); the engine's own last-gasp lines are Unix-style (`queen: out of memory`);
the test runners print `ok`/`FAIL` and `N/M passed`. Kept: `✓`/`✗` in a game review and `│` in front of the code —
they are one-cell text symbols, not emoji, and they carry meaning. What a program prints is its own business: the
examples keep their 👑 and 💥. The prototype reads the same message files, so only its hard-coded `💡` and prompt
changed with it; every golden test and every differential test still agrees. Not a new language version.
**RU.** Хроносин: «великий Линус не одобрил бы смайлики в ошибках». Причина, которая важна для QUEEN, не
ядерная, а практическая: консоль Linux (Ctrl+Alt+F3) и старые консоли Windows рисуют квадратики вместо 💀;
терминалы по-разному считают ширину эмодзи, и стрелка может съехать; `grep "Ошибка"` по логам проще без
картинок. Ошибки Rust и Elm — самые дружелюбные, и картинок там нет: характер живёт в тексте и раскладке
(«Вскрытие — что лежало в памяти в момент смерти»), а цвет, который у QUEEN уже был (только в терминале, с
уважением к `NO_COLOR`), делает работу картинок. Поэтому всё, что говорит сам QUEEN, — простой текст: `💀 Ошибка` →
`Ошибка`, `🔬 Вскрытие` → `Вскрытие`, `📜 Путь до смерти` → `Путь до смерти`, `💡` → `Подсказка:` (новый ключ ui,
`hint_mark`, по-английски `Hint:`), `🤔`, `📥`, `📚`, `🔍`, `⏹` убраны; нет файла — `Ошибка — файл не найден: …`;
приглашение интерактивного режима — `> ` (было `👑 `); последние слова самого движка — в духе Unix
(`queen: out of memory`); тестеры печатают `ok`/`FAIL` и `N/M passed`. Оставлены `✓`/`✗` в разборе партии и `│`
перед кодом: это текстовые символы в одну клетку, не эмодзи, и они несут смысл. Что печатает программа — её дело:
примеры сохраняют свои 👑 и 💥. Прототип читает те же файлы сообщений, поэтому в нём поменялись только зашитые `💡`
и приглашение; все эталонные и все сравнительные тесты по-прежнему сходятся. Не новая версия языка.

### D-066 — Bits, `div`, numbers in other bases (1.4) · Биты, `нацело`, числа в других основаниях (1.4) (2026-12-05)

**EN.** First step of "QUEEN without Weathergirl should be a real language, not English assembler" (Hronosin):
what C, Rust and Lua have and QUEEN lacked. **Bits:** `&`, `|`, `<<`, `>>`, and — the author's choice, Lua's
spelling — `~` for both exclusive or (`a ~ b`) and flipping (`~a`). `^` is not xor: a beginner writes `2^10` and
means 1024 (calculators, Excel), C would give 8; QUEEN gives neither and says "a power is `**`, xor is `~`". `~=`
is reported too (it is "not equal" in Lua). Numbers are unlimited (D-030), so there is no word size: every number
acts as if it had endless bits, negatives in two's complement — Python's answers, checked against Python on
random big numbers (bigcalc). The bit levels sit **above** the comparisons, so `flags & MASK == 0` means what it
says (C's famous trap is gone); order `|` < `~` < `&` < shifts < `+ -`. Only whole numbers: `5.0 & 1`, `true | x`
and texts are errors with a hint (`and/or/not` for true/false, `round/floor` for fractions). `|= &= <<= >>=`
exist; there is no `~=` for the reason above. **Whole-number division:** `//` is a comment in QUEEN (D-045), so
the author chose a word, Pascal's: `a div b` / `a нацело b` — floor division, always a whole number, consistent
with `%` (`b * (a div b) + a % b == a`), for fractions too (`7.5 div 2` is `3`). **Bases:** literals `0xff`,
`0b1010`, `0o17` (with `_`), and `text(n, base)` / `number(t, base)` for bases 2–36 — without them bits are blind.
`window`'s WAV header now builds its bytes with `x >> 8 & 0xff`. Everything is hidden at QUEEN_LEVEL=1.0 (the
prototype's language): there `0xff` is still "letters after a number", `^` an unknown character, and
`text(x, 16)` a wrong number of arguments. Language 1.4 (not released yet).
**RU.** Первый шаг «QUEEN без Weathergirl должен быть настоящим языком, а не ассемблером на английском»
(Хроносин): то, что есть в C, Rust и Lua, а у QUEEN не было. **Биты:** `&`, `|`, `<<`, `>>` и — выбор автора, запись
Lua — `~` и для исключающего или (`a ~ b`), и для переворота (`~a`). `^` — не xor: новичок пишет `2^10` и имеет в
виду 1024 (калькуляторы, Excel), C дал бы 8; QUEEN не даёт ни того, ни другого и говорит «степень — `**`, xor — `~`».
`~=` тоже объясняется (в Lua это «не равно»). Числа не ограничены (D-030), поэтому размера слова нет: каждое число
ведёт себя так, будто у него бесконечно много битов, отрицательные — в дополнительном коде; ответы как в Python,
сверены с Python на случайных больших числах (bigcalc). Уровни битов стоят **выше** сравнений, поэтому
`флаги & МАСКА == 0` значит то, что написано (знаменитой ловушки C нет); порядок `|` < `~` < `&` < сдвиги < `+ -`.
Только целые числа: `5.0 & 1`, `правда | x` и тексты — ошибки с подсказкой (`и/или/не` для правды/лжи,
`округли/вниз` для дробных). `|= &= <<= >>=` есть; `~=` нет по причине выше. **Деление нацело:** `//` в QUEEN —
комментарий (D-045), поэтому автор выбрал слово, как в Паскале: `a div b` / `a нацело b` — деление с округлением вниз,
всегда целое, сходится с `%` (`b * (a нацело b) + a % b == a`), и для дробных тоже (`7.5 нацело 2` — это `3`).
**Основания:** записи `0xff`, `0b1010`, `0o17` (с `_`) и `текст(n, основание)` / `число(t, основание)` для оснований
2–36 — без них биты слепые. Заголовок WAV в `окне` теперь собирает байты через `x >> 8 & 0xff`. Всё это спрятано при
QUEEN_LEVEL=1.0 (язык прототипа): там `0xff` — по-прежнему «буквы после числа», `^` — непонятный символ, а
`текст(x, 16)` — не то число аргументов. Язык 1.4 (ещё не выпущен).

### D-067 — Constants: `const` / `константа` (1.4) · Константы: `const` / `константа` (1.4) (2026-12-05)

**EN.** Second step of the real-language core (D-066). `const NAME = value` is `let` whose name and value never
change. Choices: **(1) deep, not shallow.** JavaScript's `const` freezes only the name, and `const COLORS = [...]`
then `push(COLORS, …)` working is a classic surprise; for someone who isn't a programmer "constant" means the
thing doesn't change, so everything inside is frozen too (lists, dictionaries, objects; a part read out stays
frozen), and every way of changing — `push/insert/remove`, `x[i] =`, `x.name =`, methods on `self`, pointers —
says so, with `copy(…)` as the way out. **(2) A copy, not the original.** Freezing the list the value came from
would change the program behind its back (`const SNAPSHOT = party` would forbid `push(party, …)`); the constant
is the value at this moment, the original stays free — "the honest snapshot". **(3) The name** can't be assigned
(`=`, `+=`, a pointer, `file.NAME =`) nor made anew in its scope by `let/const/func/class/for/plan/tactic/named` —
except by its own `const` line run again in a loop, so `const` inside a loop body works (each round has its
constant; QUEEN has no block scopes). A function's own `let NAME` still makes a local variable (shadowing, §9.2).
**(4) Honest reports:** the error names the line (and file) where the constant was made, and the autopsy marks it
`(constant)`. **(5) C:** a constant list goes to C as a copy even through a non-const pointer (many C headers
forget `const`); what C writes is dropped rather than refused, so constants still work with such libraries. The
word: `const` — the one .redo files already use for the same idea (in .redo files and C prototypes it keeps
being their word); Russian `константа`. Not in a class body. QUEEN_LEVEL=1.0 doesn't know the word (`let const = 5`
still works there). Language 1.4.
**RU.** Второй шаг ядра-настоящего-языка (D-066). `константа ИМЯ = значение` — это `запомни`, у которого ни имя, ни
значение не меняются. Решения: **(1) вглубь, а не поверхностно.** `const` в JavaScript замораживает только имя, и то,
что после `const ЦВЕТА = [...]` работает `добавь(ЦВЕТА, …)`, — классический сюрприз; для непрограммиста «константа»
значит, что вещь не меняется, поэтому заморожено и всё внутри (списки, словари, объекты; прочитанная часть остаётся
замороженной), и каждый способ поменять — `добавь/вставь/убери`, `x[i] =`, `x.имя =`, методы через `сам`, указатели —
об этом говорит, а выход — `копия(…)`. **(2) Копия, а не оригинал.** Заморозить список, из которого взято значение,
значило бы поменять программу за её спиной (`константа СНИМОК = отряд` запретила бы `добавь(отряд, …)`); константа —
это значение в этот момент, а оригинал остаётся свободным, — «честный снимок». **(3) Имя** нельзя присвоить (`=`,
`+=`, указатель, `файл.ИМЯ =`) и нельзя создать заново в его области через `запомни/константа/функция/класс/для/план/
тактика/под именем` — кроме её собственной строки `константа`, выполненной снова в цикле, так что `константа` в теле
цикла работает (у каждого круга своя константа; блочных областей в QUEEN нет). Собственное `запомни ИМЯ` функции по-
прежнему создаёт локальную переменную (затенение, §9.2). **(4) Честные отчёты:** ошибка называет строку (и файл), где
константа создана, а вскрытие отмечает её `(константа)`. **(5) C:** список-константа уходит в C копией даже через
указатель без const (многие заголовки C забывают `const`); то, что C записал, отбрасывается, а не запрещается, так
что константы работают и с такими библиотеками. Слово: `const` — то самое, которое уже используют файлы .redo для той
же идеи (в .redo и прототипах C оно остаётся их словом); по-русски `константа`. Не внутри класса. QUEEN_LEVEL=1.0 этого
слова не знает (`запомни const = 5` там по-прежнему работает). Язык 1.4.

### D-068 — Functions without a name: `func(x): expression` (1.4) · Функции без имени: `функция(x): выражение` (1.4) (2026-12-06)

**EN.** Third step of the real-language core (D-066). A `key` for `sort`, a small rule passed to your own function,
a function made by a function — each needed a named `func` somewhere else. Options were `func(x): x * 2`,
`x -> x * 2` (but `->` is the result type in .redo files) and `(x) => x * 2` (a spell to a beginner); the author
also weighed a special short word of its own ("Namonaki", nameless) and set it aside himself — a new word to learn
where an old one does. Chosen: the same `func`, no name, a colon, **one expression** that is given back. One
expression and not a block, because QUEEN's blocks are lines and indentation: a block inside an expression would
need a second way to write blocks; a function that needs lines gets a name, and the error says so. At the start
of a line `func` stays the statement (it asks for a name), so nothing written before changes. A closure like
every function; shown `<function unnamed(x)>` / `<функция без имени(x)>`, `unnamed` in a path to death (the name
is the empty name, which no variable can have). QUEEN_LEVEL=1.0 keeps the old error (`func` is a keyword there).
Language 1.4.
**RU.** Третий шаг ядра-настоящего-языка (D-066). Ключ для `отсортируй`, маленькое правило для собственной функции,
функция, которую делает функция, — каждому нужна была `функция` с именем где-то в другом месте. Варианты:
`функция(x): x * 2`, `x -> x * 2` (но `->` — тип результата в файлах .redo) и `(x) => x * 2` (заклинание для
новичка); автор ещё взвесил особое короткое слово («Namonaki», безымянная) и сам от него отказался — новое слово
там, где справляется старое. Выбрано: то же `функция`, без имени, двоеточие и **одно выражение**, которое
возвращается. Одно выражение, а не блок, потому что блоки QUEEN — это строки и отступы: блоку внутри выражения
понадобился бы второй способ писать блоки; функции, которой нужны строки, дают имя, и ошибка так и говорит. В
начале строки `функция` остаётся командой (просит имя), так что ничего написанное раньше не меняется. Замыкание,
как любая функция; показывается `<функция без имени(x)>`, в пути до смерти — `без имени` (имя — пустое, такого не
бывает ни у одной переменной). QUEEN_LEVEL=1.0 сохраняет прежнюю ошибку (там `функция` — служебное слово). Язык 1.4.

### D-069 — `choose` / `match` / `выбери` (1.4) · `выбери` (1.4) (2026-12-06)

**EN.** Fourth step of the real-language core (D-066): a ladder of `else if` comparing one thing becomes a list of
choices. The author's sketch was "choose from …: if this, use that"; his dispatch table of functions already works
with D-068 (`actions[command]()`), so the statement took his `if` arms instead. A choice is values (`"bow",
"crossbow":`, compared with `==`, worked out lazily), `is Class:` (the `is` QUEEN already has), `if condition:` or
`else:` (last). The first that fits runs, only it — none of C's `break`/fall-through. **Nothing fits and no `else`
is a runtime error** — the author's call: a forgotten case is a bug, and who wants "nothing" writes the stub
`else: nothing`; stricter than C/Python, in the spirit of `need`. The thing chosen by is shown in the error by its
source text and value, underlined. Words: both `choose` and `match` in English (the maps allow several words for one
keyword — the author's idea), `выбери` in Russian. The subject sits on the stack only while choices test it and is
dropped before a block runs, so `break`/`continue`/`return` inside work as anywhere. Not added: type tests
(`is number`) — `is` takes classes, as before; `if type(x) == "number":` covers it. QUEEN_LEVEL=1.0 doesn't know the
words. Language 1.4.
**RU.** Четвёртый шаг ядра-настоящего-языка (D-066): лестница из `иначе если`, сравнивающая одну вещь, становится
списком вариантов. Набросок автора — «выбери из …: если то — используй это»; его таблица функций уже работает
благодаря D-068 (`действия[команда]()`), поэтому команда взяла его варианты с `если`. Вариант — это значения (`"лук",
"арбалет":`, сравниваются через `==`, вычисляются по очереди), `это Класс:` (то `это`, что уже есть в QUEEN), `если
условие:` или `иначе:` (последний). Выполняется первый подошедший и только он — без `break` и проваливания, как в C.
**Ничего не подошло и нет `иначе` — ошибка во время работы**, решение автора: забытый случай — это баг, а кому нужно
«ничего», тот пишет заглушку `иначе: ничего`; строже, чем в C/Python, в духе `нужно`. То, из чего выбирали, ошибка
показывает его исходным текстом и значением и подчёркивает. Слова: по-английски и `choose`, и `match` (карты
позволяют несколько слов для одного служебного — идея автора), по-русски `выбери`. То, из чего выбирают, лежит на
стеке, только пока варианты его проверяют, и убирается до запуска блока, поэтому `прерви`/`продолжи`/`верни` внутри
работают, как везде. Не добавлено: проверка типов (`это число`) — `это` по-прежнему берёт классы; её покрывает
`если тип(x) == "число":`. QUEEN_LEVEL=1.0 этих слов не знает. Язык 1.4.

### D-070 — Several values at once (1.4) · Несколько значений сразу (1.4) (2026-12-06)

**EN.** Fifth step of the real-language core (D-066); a small one the author let go without asking. `return a, b`
gives a list (QUEEN has no tuples and needs none: the list *is* the several values), `let x, y = …` / `const W, H =
…` take a list apart, `a, b = b, a` swaps — Python's order: every value first, then the targets left to right
(`i, xs[i] = 2, 99` indexes with the new `i`). The count must match exactly; anything but a list is an error whose
hint shows `return a, b`. Only `=` for several targets. **Decimal comma:** a Russian speaker writes 1,5 for one and
a half; with commas now making lists, `let price = 1,5` would silently become `[1, 5]`. So after `=` and `return`
two whole numbers with a comma and no spaces (`1,5`) are an error that says QUEEN writes `1.5` and two numbers are
`1, 5`; one name with several values is an error too (a list is written `[3, 4]`). `say 1,5` and `[1,5]` are left as
they were — there programmers' `1,2,3` is common and the meaning didn't change. The subject list is on the stack
only between OP_UNPACK and the stores (new OP_SWAP/OP_ROT put the value under a target's owner or object/key).
QUEEN_LEVEL=1.0 keeps the old "the line should have ended" errors. Language 1.4.
**RU.** Пятый шаг ядра-настоящего-языка (D-066); маленький, автор разрешил делать без спроса. `верни a, b` даёт
список (кортежей в QUEEN нет и не нужно: список *и есть* несколько значений), `запомни x, y = …` / `константа Ш, В =
…` разбирают список, `a, b = b, a` меняет местами — порядок как в Python: сначала все значения, потом цели слева
направо (`i, xs[i] = 2, 99` берёт номер из нового `i`). Количество должно совпасть точно; не список — ошибка, чья
подсказка показывает `верни a, b`. Для нескольких целей — только `=`. **Десятичная запятая:** по-русски полтора —
это 1,5; раз запятые теперь делают списки, `запомни цена = 1,5` молча стало бы `[1, 5]`. Поэтому после `=` и `верни`
два целых числа через запятую без пробелов (`1,5`) — ошибка, которая говорит, что QUEEN пишет `1.5`, а два числа —
это `1, 5`; одно имя с несколькими значениями — тоже ошибка (список пишется `[3, 4]`). `скажи 1,5` и `[1,5]` оставлены
как были: там программистское `1,2,3` обычно, а смысл не поменялся. Список лежит на стеке только между OP_UNPACK и
записями (новые OP_SWAP/OP_ROT кладут значение под владельца или объект/ключ цели). QUEEN_LEVEL=1.0 сохраняет
прежние ошибки «строка должна была закончиться». Язык 1.4.

### D-071 — Ranges and promises: `from … to …` (1.4) · Диапазоны и обещания: `от … до …` (1.4) (2026-12-07)

**EN.** Sixth step of the real-language core (D-066), and D-031's idea made real — with the author's design, not
`0..100`. **Words:** `from … to …` / `от … до …` (the author: plain words, like everything else in QUEEN); both ends
included, either may be left out. **Three uses of one shape:** a promise (`let hp: from 0 to max_hp = 100`), a count
(`for each i from 1 to 10:`, down if the start is bigger, whole numbers, ends worked out once), a test (`if x from 0
to 100:`, at the comparisons' level, numbers or texts). **Promises go on `let`, on parameters and on class fields**,
and are kept by every write: `=`, `+=`…, unpacking, `for each`, pointers, another file, `self.hp -= n`, constructor
arguments. **Live edges (the author's option "a"):** an edge is an expression compiled into a small function over the
place the promise was made, worked out again at every check — `hp: from 0 to max_hp` follows `max_hp` with no extra
code (his example: `max_hp = start_hp * level`). Changing an edge doesn't move the value; the next write is checked.
**Two kinds:** an error by default, or `clamped` / `прижать` — pulled to the nearest edge. The English word is
`clamped`, not `clamp`: `clamp(x, lo, hi)` has been a Weathergirl function since 1.1, and a keyword can't share its
word with a function. **The error shows both sides** (the author's ask): the line that broke it with the new value
and the edges as they are now ("from 0 to max_hp (now 50)"), plus the line where the promise was made; for a
parameter the caret is on the caller's argument — the caller passed the bad value — while the excerpt shows the
function's promise. Crossed edges and non-number edges are their own errors. Not added: promises on texts or lists
(a range of numbers is what people mean), promises on `const` (it can't change anyway), on several names at once.
QUEEN_LEVEL=1.0 keeps `from`, `to`, `clamped` as names; in C prototypes and .redo files they stay words. Language 1.4.
**RU.** Шестой шаг ядра-настоящего-языка (D-066) и воплощённая идея D-031 — по замыслу автора, а не `0..100`.
**Слова:** `от … до …` / `from … to …` (автор: обычные слова, как всё в QUEEN); оба конца включены, любой можно не
писать. **Одна форма — три применения:** обещание (`запомни здоровье: от 0 до макс = 100`), счёт (`для каждого i от 1
до 10:`, вниз, если начало больше, целые числа, концы вычисляются один раз), проверка (`если x от 0 до 100:`, на уровне
сравнений, числа или тексты). **Обещания — у `запомни`, у параметров и у полей класса** и соблюдаются при любой
записи: `=`, `+=`…, разбор списка, `для каждого`, указатели, другой файл, `сам.здоровье -= n`, аргументы конструктора.
**Живые края (вариант автора «а»):** край — это выражение, скомпилированное в маленькую функцию над местом, где дано
обещание, и вычисляемое заново при каждой проверке — `здоровье: от 0 до макс` следует за `макс` без лишнего кода
(его пример: `макс_здоровье = старт_здоровье * уровень`). Изменение края значение не двигает; проверяется следующая
запись. **Два вида:** по умолчанию ошибка, или `прижать` / `clamped` — к ближайшему краю. Английское слово —
`clamped`, а не `clamp`: `clamp(x, низ, верх)` — функция Weathergirl с 1.1, а служебное слово не может делить слово с
функцией. **Ошибка показывает обе стороны** (просьба автора): строку, которая нарушила, с новым значением и краями как
они есть сейчас («от 0 до макс (сейчас 50)»), и строку, где дано обещание; для параметра галочка стоит на аргументе
вызывающего — неверное значение передал он, — а выдержка показывает обещание функции. Перепутанные края и края не
числа — отдельные ошибки. Не добавлено: обещания для текстов и списков (диапазон чисел — то, что имеют в виду),
обещания у `константа` (её и так не изменить), у нескольких имён сразу. QUEEN_LEVEL=1.0 оставляет `from`, `to`,
`clamped` именами; в прототипах C и файлах .redo они остаются словами. Язык 1.4.

### D-072 — Goals: `find … where …` (1.5) · Цели: `найди … где …` (1.5) (2026-12-13)

**EN.** The third piece of QUEEN's signature (D-013: plans, watchers, goals) and the first of two steps the author
asked for — "like C++ templates mixed with SQL", read as SQL's part now (this decision) and named, parameterised
goals next. A goal is an expression: `find [first] [what for each] sources [where cond] [by key] [first N]`. Sources
are `name in list/text/dictionary` (two names as in `for each`) or `name from a to b` (D-071's ranges, so a search
over numbers needs no list); several sources give every combination, the first changing slowest — so `find a from 1
to 20, b from 1 to 20 where a*a + b*b == 25` is a small Prolog without new ideas. Choices: **(1) a list by
default, `first` for one** (the author's choice): `find first …` gives the first that fits or `nothing` and stops
looking — work not done is visible in the review. **(2) Nothing found is an empty list / `nothing`, not an error**
(the author's choice): "not found" is an answer; in a plan's move `need` turns it into a failed move. **(3) `by`
ascending and stable, `first N` at the end** (SQL's ORDER BY and LIMIT); no `descending` word yet — `by -x` or
`reverse(…)`. **(4) The words live only in a goal** (the author: tell `find` the function from `find` the goal by the
bracket): `find`, `where`, `by`, `first` / `найди`, `где`, `по`, `первый` are names everywhere else, so neither
`find(t, "a")` nor anyone's `let first = …` breaks — the lesson of `clamp` (D-071). A goal starts where `find` is
followed by a name, `[` or `{`. **(5) Its names are its own:** the parser wraps the goal in a function without a name,
called at once (named `find` / `найди`, so a path to death says where it died); nothing leaks, everything around can
be read, and the autopsy shows the candidate that broke it. **(6) Reviewable** (D-013): `inspect find …` adds the
goal's text, tries, fits, an early stop and the order. Inside, a goal is nested `for each` loops (OP_FOR_PREP/NEXT)
around four new opcodes: GOAL_BEGIN (the list, the try counter, the limit), GOAL_TRY, GOAL_ADD (stops every loop at
once when enough are found) and GOAL_END (sort by key, cut, one or a list). Each name gets its own range (`a, b from
1 to 20` is an error that says so). Not now: templates — the next step. QUEEN_LEVEL=1.0 has no goals. Language 1.5.
**RU.** Третья часть фирменного почерка QUEEN (D-013: планы, наблюдатели, цели) и первый из двух шагов, о которых
просил автор, — «как шаблоны C++ в смеси с SQL», прочитано как SQL-часть сейчас (это решение) и именованные цели с
параметрами следом. Цель — это выражение: `найди [первый] [что для каждого] источники [где условие] [по ключ]
[первые N]`. Источники — `имя в список/текст/словарь` (два имени, как в `для каждого`) или `имя от a до b` (отрезки
D-071, так что поиску по числам не нужен список); несколько источников дают все сочетания, первый меняется медленнее
всех — так `найди a от 1 до 20, b от 1 до 20 где a*a + b*b == 25` становится маленьким Прологом без новых идей.
Выбор: **(1) по умолчанию список, `первый` — для одного** (выбор автора): `найди первый …` даёт первое подходящее или
`ничего` и прекращает поиск — несделанная работа видна в разборе. **(2) Ничего не нашлось — пустой список /
`ничего`, а не ошибка** (выбор автора): «не нашлось» — это ответ; в ходе плана `нужно` превращает его в проваленный
ход. **(3) `по` — по возрастанию и устойчиво, `первые N` — в конце** (ORDER BY и LIMIT из SQL); слова «по убыванию»
пока нет — `по -x` или `переверни(…)`. **(4) Слова живут только в цели** (автор: отличать функцию `найди` от цели
`найди` по скобке): `найди`, `где`, `по`, `первый` / `find`, `where`, `by`, `first` в остальных местах — имена, так
что не ломаются ни `найди(т, "а")`, ни чьё-то `запомни первый = …` — урок `clamp` (D-071). Цель начинается там, где
за `найди` идёт имя, `[` или `{`. **(5) Её имена — её собственные:** парсер заворачивает цель в функцию без имени и
сразу её вызывает (под именем `найди` / `find`, чтобы путь до смерти говорил, где умерло); ничего не утекает, всё
вокруг можно читать, а вскрытие показывает кандидата, на котором сломалось. **(6) Разбираемо** (D-013): `лупа
найди …` добавляет текст цели, сколько перебрано, сколько подошло, раннюю остановку и порядок. Внутри цель — это
вложенные циклы `для каждого` (OP_FOR_PREP/NEXT) вокруг четырёх новых операций: GOAL_BEGIN (список, счётчик попыток,
предел), GOAL_TRY, GOAL_ADD (сразу выходит из всех циклов, когда набрано достаточно) и GOAL_END (упорядочить по
ключу, обрезать, одно или список). У каждого имени свой отрезок (`a, b от 1 до 20` — ошибка, которая так и говорит).
Не сейчас: шаблоны — следующий шаг. В QUEEN_LEVEL=1.0 целей нет. Язык 1.5.

### D-073 — Advice for a range that counts one step down (1.5) · Совет для отрезка, который считает на шаг вниз (1.5) (2026-12-13)

**EN.** Found while testing goals (D-072): QUEEN's ranges count down when the start is bigger — `range(5, 1)` since
1.0, `from … to …` since 1.4 — so `for each i from 1 to n` with n = 0 runs twice (1, 0), and `find d from 2 to n - 1`
with n = 2 checks d = 2. Python and Lua give nothing there. Options: count down only with a word (`down`), changing
what 1.0 programs do; or keep it and say so. The author chose an explicit warning. Advice (§11.5, never an error, once
per line, `--quiet` hides it) comes exactly where the trap is: the start is one above the end — the "nothing to count"
case of a loop — and at least one edge is worked out, not a written number (`from 10 to 9` is meant). A longer count
down (`from top to 1`) is meant too and stays quiet. For `for each … from … to …`, a goal's sources and `range(a, b)`.
QUEEN_LEVEL=1.0 is silent, as the prototype.
**RU.** Найдено при тестах целей (D-072): отрезки QUEEN считают вниз, когда начало больше, — `диапазон(5, 1)` с 1.0,
`от … до …` с 1.4, — поэтому `для каждого i от 1 до n` при n = 0 выполняется дважды (1, 0), а `найди d от 2 до n - 1`
при n = 2 проверяет d = 2. В Python и Lua там ничего. Варианты: считать вниз только со словом (`вниз`), меняя то, что
делают программы 1.0; или оставить и сказать об этом. Автор выбрал явное предупреждение. Совет (§11.5, никогда не
ошибка, один раз на строку, `--quiet` его прячет) появляется ровно там, где ловушка: начало на единицу больше конца —
случай «считать нечего» у цикла — и хотя бы один край вычислен, а не записан числом (`от 10 до 9` — это намеренно).
Более длинный счёт вниз (`от верх до 1`) тоже намеренный и молчит. Для `для каждого … от … до …`, источников цели и
`диапазон(a, b)`. QUEEN_LEVEL=1.0 молчит, как прототип.
