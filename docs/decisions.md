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
