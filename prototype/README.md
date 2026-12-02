# 🫡 QR Prototype — KING v0

**Languages:** English below · [Русский](#-qr-prototype--king-v0-ру)

This is where Queen Requiem was born. KING v0 is a tree-walking interpreter in plain Python 3.8+, and every
rule of the language was first tried here: the teacher-style errors and the autopsy, the Russian and English
keywords on one core, plans and the game review, watchers and tactics, the magnifying glass. It was the
**reference** for the whole of 0.x — when the C engine and the prototype disagreed, the prototype was right.

Since 1.0 the language runs on **KING v1** (`../king`, the `queen` command): a bytecode VM in C, with no
dependencies, which passes every golden test this prototype passes. So the prototype retires — with honours,
not to the bin:

- **It stays the ruler for 1.0.** The differential tests in `../king/tests` (`make test`) feed the same
  generated programs, broken programs, data files and interactive sessions to both engines and demand
  identical output. Thousands of programs per run; that is how KING v1 got to 1.0.
- **It still passes every golden test**, on Python 3.8–3.13, in CI.
- **It is frozen at 1.0.** New language features after 1.0 go to KING v1 only, proven by golden tests.
  The differential tests keep checking everything 1.0 can do.

```bash
./prototype/queen examples/07_hello_en.qn      # still runs everything 1.0 can
./prototype/queen test                         # 👑 every golden test
./queen test --engine prototype/queen          # the same, launched by KING's own tester
```

Files: `queen_requiem/lexer.py`, `parser.py` (text → tree), `king.py` (walks the tree), `weathergirl.py`
(the standard library), `errors.py` (the reports and the autopsy), `identity.py` (the magnifying glass),
`tester.py`, `cli.py`. The keyword maps and every message live in `../lang/`, shared with KING v1.

Thank you, little tree-walker. 👑

---

# 🫡 QR Prototype — KING v0 (ру)

Здесь Queen Requiem родился. KING v0 — интерпретатор на чистом Python 3.8+, который обходит дерево программы, и
каждое правило языка сначала было опробовано здесь: учительские ошибки и вскрытие, русские и английские
ключевые слова на одном ядре, планы и разбор партии, наблюдатели и тактики, лупа. Всю ветку 0.x он был
**эталоном**: если движок на C и прототип расходились, прав был прототип.

С 1.0 язык работает на **KING v1** (`../king`, команда `queen`): байткод-VM на C без зависимостей, которая
проходит каждый эталонный тест, который проходит этот прототип. Поэтому прототип уходит в отставку —
почётную, а не в мусорку:

- **Он остаётся линейкой для 1.0.** Дифф-тесты в `../king/tests` (`make test`) скармливают обоим движкам
  одни и те же сгенерированные программы, сломанные программы, файлы данных и интерактивные сессии и требуют
  одинакового вывода. Тысячи программ за прогон — так KING v1 и дошёл до 1.0.
- **Он по-прежнему проходит все эталонные тесты** на Python 3.8–3.13 в CI.
- **Он заморожен на 1.0.** Новые возможности языка после 1.0 появляются только в KING v1, доказательство —
  эталонные тесты. Дифф-тесты продолжают проверять всё, что умеет 1.0.

```bash
./prototype/queen examples/02_покупки.qn       # по-прежнему выполняет всё, что умеет 1.0
./prototype/queen test                         # 👑 все эталонные тесты
./queen test --engine prototype/queen          # то же, но запускает тестер самого KING
```

Файлы: `queen_requiem/lexer.py`, `parser.py` (текст → дерево), `king.py` (обходит дерево), `weathergirl.py`
(стандартная библиотека), `errors.py` (отчёты и вскрытие), `identity.py` (лупа), `tester.py`, `cli.py`.
Словари ключевых слов и все сообщения лежат в `../lang/` — общие с KING v1.

Спасибо, маленький обходчик деревьев. 👑
