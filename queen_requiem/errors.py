"""Teacher-style errors. Every error says what happened, where, and what to try.
Runtime errors also come with an autopsy: what was in memory at the moment of death."""

import os
import sys

LANG = "ru"      # language of messages for the human (errors, inspect); set by the runner
QUIET = False    # silence the Queen's advice notes (--quiet / QUEEN_QUIET=1)
DISPLAY = "en"   # language the program itself speaks (true/false/nothing, type names); set by the runner


class QueenError(Exception):
    def __init__(self, *where, **params):
        # QueenError(key, line, col, length=..., hints=..., **message_params).
        # Positional-only by hand, so ANY name (even `key` or `line`) can be a message parameter.
        key, line, col = (tuple(where) + (None, None, None))[:3]
        length = params.pop("length", 1)
        hints = params.pop("hints", None)
        super().__init__(key)
        self.key = key
        self.line = line
        self.col = col
        self.length = max(1, length or 1)
        self.hints = hints  # list of (hint_key, params) or None -> default hint
        self.params = params
        self.details = []   # extra lines shown under the message (e.g. a plan's game record)
        self.scope = None   # filled in by KING at the moment of death
        self.stack = None


# key: (ru, en)
MSG = {
    # --- lexer / parser ---
    "unknown_char": ("Непонятный символ {ch}. Я не знаю, что он значит в коде.",
                     "Unknown character {ch}. It means nothing to me in code."),
    "unclosed_string": ("Текст начался с кавычки, но так и не закрылся до конца строки.",
                        "A text started with a quote but never closed before the end of the line."),
    "mixed_indent": ("В отступе смешаны пробелы и табы. Для меня они разные, даже если на экране выглядят одинаково.",
                     "Spaces and tabs are mixed in this indent. They look the same to you, not to me."),
    "bad_dedent": ("Отступ не совпадает ни с одним уровнем выше — не понимаю, к какому блоку относится строка.",
                   "This indent doesn't match any level above, so I can't tell which block the line belongs to."),
    "unexpected_indent": ("Тут лишний отступ. Отступ нужен только внутри блока — после строки с двоеточием ':'.",
                          "Unexpected indent. Indents only go inside a block, after a line ending with ':'."),
    "unexpected_close": ("Закрывающая скобка {ch}, но её никто не открывал.",
                         "Closing bracket {ch}, but nobody opened it."),
    "bracket_mismatch": ("Скобка {open} (открыта на строке {oline}) закрывается скобкой {close}. Пары такие: ( ), [ ] и {{ }}.",
                         "Bracket {open} (opened on line {oline}) is closed with {close}. Pairs are ( ), [ ] and {{ }}."),
    "bad_number": ("Сразу после числа идут буквы: «{raw}».", "Letters right after a number: '{raw}'."),
    "unclosed_bracket": ("Скобка {open} открылась здесь и так и не закрылась.",
                         "Bracket {open} opened here and never closed."),
    "let_needs_name": ("После «{kw}» должно идти имя — как назвать то, что запоминаем.",
                       "After '{kw}' there must be a name for the thing you remember."),
    "let_needs_eq": ("После имени «{name}» нужен знак = и значение.",
                     "After the name '{name}' there must be = and a value."),
    "missing_colon": ("Тут должно быть двоеточие ':' — оно говорит «дальше идёт блок команд».",
                      "A colon ':' is expected here — it means 'a block of commands follows'."),
    "expected_block": ("После двоеточия должен идти блок команд с отступом, а его нет.",
                       "After a colon there must be an indented block of commands, but there isn't."),
    "extra_stuff": ("Строка должна была закончиться, но тут ещё что-то есть: «{got}».",
                    "The line should have ended, but there's something more: '{got}'."),
    "expr_cut": ("Строка оборвалась на полуслове — тут ожидалось значение.",
                 "The line was cut short — a value was expected here."),
    "expected_value": ("Ожидалось значение (число, текст, имя, список...), а тут «{got}».",
                       "Expected a value (number, text, name, list...), got '{got}'."),
    "kw_not_value": ("«{word}» — служебное слово, его нельзя использовать как значение или имя.",
                     "'{word}' is a keyword; it can't be used as a value or a name."),
    "for_needs_name": ("После «{kw}» нужно имя для текущего элемента.",
                       "After '{kw}' there must be a name for the current item."),
    "for_needs_in": ("Тут нужно слово «{IN}»: «{FOR} Х {IN} чём-то».",
                     "The word '{IN}' is needed here: '{FOR} X {IN} something'."),
    "func_needs_name": ("После «{kw}» нужно имя функции.", "After '{kw}' there must be a function name."),
    "func_needs_paren": ("После имени функции нужны скобки со списком параметров, даже пустые: {name}()",
                         "A function name must be followed by parameters in brackets, even empty: {name}()"),
    "param_needs_name": ("Параметр функции должен быть именем.", "A function parameter must be a name."),
    "expected_close": ("Тут ожидалась «{ch}». Может, пропущена запятая между значениями?",
                       "Expected '{ch}' here. Maybe a comma between values is missing?"),
    "return_outside": ("«{kw}» можно писать только внутри функции.", "'{kw}' only works inside a function."),
    "break_outside": ("«{kw}» работает только внутри цикла.", "'{kw}' only works inside a loop."),
    "continue_outside": ("«{kw}» работает только внутри цикла.", "'{kw}' only works inside a loop."),
    "else_without_if": ("«{kw}» без «{IF}» — не к чему его привязать.",
                        "'{kw}' without '{IF}' — nothing to attach it to."),
    "bad_target": ("Присвоить значение можно только переменной или элементу списка.",
                   "You can only assign to a variable or a list item."),
    "interp_bad": ("Внутри {{...}} в тексте должно быть нормальное выражение, а тут: «{code}».",
                   "Inside {{...}} in a text there must be a valid expression, got: '{code}'."),
    "interp_unclosed": ("В тексте открыта «{{», но не закрыта «}}».",
                        "A '{{' was opened in the text but never closed with '}}'."),
    "plan_needs_name": ("После «{kw}» нужно имя плана — по нему потом смотрят разбор партии.",
                        "After '{kw}' there must be a plan name — it's used to review the game later."),
    "plan_needs_block": ("У плана должен быть блок с ходами на следующих строках, с отступом.",
                         "A plan needs a block of moves on the following lines, indented."),
    "plan_needs_move": ("В плане «{name}» нет ни одного хода.", "Plan '{name}' has no moves."),
    "plan_bad_line": ("Внутри плана могут быть только «{MOVE}:» и «{FAIL}:», а тут «{got}».",
                      "Inside a plan there can only be '{MOVE}:' and '{FAIL}:', got '{got}'."),
    "fail_not_last": ("«{FAIL}:» должен быть последним в плане — после запасного выхода ходов нет.",
                      "'{FAIL}:' must be last in a plan — no moves after the way out."),
    "move_outside_plan": ("«{kw}» имеет смысл только внутри «{PLAN}».", "'{kw}' only makes sense inside a '{PLAN}'."),
    "resign_outside": ("«{kw}» можно сказать только внутри хода плана.", "'{kw}' only works inside a plan's move."),
    "plan_lost_short": ("вложенный план «{name}» проигран — все его ходы провалились",
                        "inner plan '{name}' lost — every one of its moves failed"),
    "flow_in_rule": ("«{kw}» нельзя писать внутри правила «{WHEN}»: правило срабатывает само, вне хода программы, и ему некуда возвращаться.",
                     "'{kw}' can't be used inside a '{WHEN}' rule: a rule fires on its own, outside the program's flow, so there's nowhere to go back to."),
    "plan_lost": ("Все ходы плана «{name}» провалились, а запасного выхода («{FAIL}:») нет. Разбор партии:",
                  "Every move of plan '{name}' failed, and there's no way out ('{FAIL}:'). Game review:"),
    "tactic_needs_name": ("После «{kw}» нужно имя тактики — по нему её включают и выключают.",
                          "After '{kw}' there must be a tactic name — it's used to switch it on and off."),
    "tactic_needs_block": ("У тактики должен быть блок с правилами «{WHEN}» на следующих строках, с отступом.",
                           "A tactic needs a block of '{WHEN}' rules on the following lines, indented."),
    "tactic_bad_line": ("Внутри тактики могут быть только правила «{WHEN}», а тут «{got}».",
                        "Inside a tactic there can only be '{WHEN}' rules, got '{got}'."),
    "tactic_needs_rule": ("В тактике «{name}» нет ни одного правила.", "Tactic '{name}' has no rules."),
    "switch_needs_name": ("После «{kw}» нужно имя тактики.", "After '{kw}' there must be a tactic name."),
    "not_a_tactic": ("«{name}» — это {type}, а включать и выключать можно только тактику.",
                     "'{name}' is a {type}; only a tactic can be enabled or disabled."),
    "rule_storm": ("Правила «{WHEN}» срабатывают друг от друга по кругу — после {n} кругов я остановилась.",
                   "'{WHEN}' rules keep triggering each other — I stopped after {n} rounds."),
    "dict_needs_colon": ("В словаре после ключа нужно двоеточие ':' и значение.",
                         "In a dictionary a key must be followed by ':' and a value."),
    "dot_needs_name": ("После точки нужно имя поля.", "A field name is needed after the dot."),
    "dot_keyword": ("«{word}» — служебное слово, через точку его не достать. Пиши через скобки: x[\"{word}\"]",
                    "'{word}' is a keyword and can't follow a dot. Use brackets: x[\"{word}\"]"),
    "class_needs_name": ("После «{kw}» нужно имя класса.", "After '{kw}' there must be a class name."),
    "class_parent_needs_name": ("В скобках после имени класса нужно имя класса-родителя.",
                                "The brackets after a class name must contain the parent class name."),
    "class_needs_block": ("У класса должен быть блок с полями и методами на следующих строках, с отступом.",
                          "A class needs a block of fields and methods on the following lines, indented."),
    "class_bad_line": ("Внутри класса могут быть только поля (имя = значение) и методы ({FUNC}), а тут «{got}».",
                       "Inside a class there can only be fields (name = value) and methods ({FUNC}), got '{got}'."),
    "field_needs_name": ("Тут нужно имя поля.", "A field name is needed here."),
    "class_clash": ("«{name}» в классе {cls} объявлено дважды (или и как поле, и как метод).",
                    "'{name}' is declared twice in class {cls} (or both as a field and a method)."),
    "self_outside": ("«{kw}» имеет смысл только внутри метода класса.", "'{kw}' only makes sense inside a class method."),
    "super_needs_dot": ("После «{kw}» нужна точка и имя метода родителя: {kw}.метод(...)",
                        "'{kw}' must be followed by a dot and a parent method name: {kw}.method(...)"),
    "use_needs_name": ("После «{kw}» нужно имя модуля.", "After '{kw}' there must be a module name."),

    # --- runtime ---
    "not_found": ("Я не знаю, что такое «{name}». Такой переменной или функции нет.",
                  "I don't know what '{name}' is. There's no such variable or function."),
    "not_remembered": ("Переменная «{name}» ещё не запомнена, а ты уже пытаешься её изменить.",
                       "Variable '{name}' was never remembered, but you're trying to change it."),
    "assign_builtin": ("«{name}» — встроенная функция из Weathergirl, просто так её не перезаписать.",
                       "'{name}' is a built-in Weathergirl function; you can't just overwrite it."),
    "need_bool": ("Тут нужен ответ «{T}» или «{F}», а получилось {type}: {val}.",
                  "A '{T}' or '{F}' answer is needed here, but got {type}: {val}."),
    "type_mix": ("Не могу сделать {a_type} {op} {b_type}:  {a} {op} {b}",
                 "Can't do {a_type} {op} {b_type}:  {a} {op} {b}"),
    "neg_bad": ("Минус можно поставить только перед числом, а тут {type}: {val}.",
                "A minus only goes before a number, got {type}: {val}."),
    "cant_compare": ("Нельзя сравнить {a_type} и {b_type} через {op}.",
                     "Can't compare {a_type} and {b_type} with {op}."),
    "div_zero": ("Деление на ноль. Даже королева на такое не способна.",
                 "Division by zero. Not even the Queen can do that."),
    "not_iterable": ("Тут нужен список, текст или словарь, а пришло значение типа «{type}».",
                     "A list, a text or a dictionary is needed here, got a {type}."),
    "repeat_bad": ("Повторить можно только целое неотрицательное число раз, а тут {val}.",
                   "Repeat needs a whole non-negative number of times, got {val}."),
    "not_indexable": ("У значения типа «{type}» нельзя взять элемент по номеру через [ ].",
                      "You can't take an item by number with [ ] from a {type}."),
    "index_type": ("Номер элемента должен быть целым числом, а тут {type}: {val}.",
                   "An item number must be a whole number, got {type}: {val}."),
    "index_range": ("Элемента с номером [{idx}] нет — всего элементов: {n}.",
                    "There's no item [{idx}] — the number of items is {n}."),
    "text_immutable": ("Текст нельзя менять по одной букве.", "Text can't be changed letter by letter."),
    "not_callable": ("«{name}» — это {type}, а не функция. Вызвать через ( ) нельзя.",
                     "'{name}' is a {type}, not a function. It can't be called with ( )."),
    "func_arity": ("Функция «{name}» ждёт значений: {want} ({params}), а получила: {got}.",
                   "Function '{name}' expects {want} value(s) ({params}), got {got}."),
    "builtin_arity": ("«{name}» принимает значений: {want}, а получила: {got}.",
                      "'{name}' takes {want} value(s), got {got}."),
    "bad_arg": ("«{fn}»: значение №{n} должно быть {want}, а пришло {got}: {val}.",
                "'{fn}': value #{n} must be {want}, got {got}: {val}."),
    "key_missing": ("В словаре нет ключа {k}.", "The dictionary has no key {k}."),
    "dot_new_key": ("Поля «{name}» в словаре нет, а через точку можно менять только существующие поля.",
                    "There's no field '{name}' in the dictionary, and a dot can only change existing fields."),
    "dot_not_dict": ("Через точку («.{name}») можно достать поле только у словаря, а тут {type}.",
                     "A dot ('.{name}') only works on a dictionary, got {type}."),
    "bad_key": ("Ключом словаря может быть только текст или число, а тут {type}.",
                "A dictionary key can only be text or a number, got {type}."),
    "dup_key": ("Ключ {k} встречается в словаре дважды.", "The key {k} appears twice in the dictionary."),
    "class_clash_parent": ("«{name}» в классе {cls} совпадает с именем из родителя {parent}: поле не может заменить метод, а метод — поле.",
                           "'{name}' in class {cls} clashes with a name from parent {parent}: a field can't replace a method, nor a method a field."),
    "file_not_found": ("Файла «{path}» нет.", "There's no file '{path}'."),
    "folder_not_found": ("Не могу создать «{path}»: такой папки нет.", "Can't create '{path}': that folder doesn't exist."),
    "file_is_folder": ("«{path}» — это папка, а не файл.", "'{path}' is a folder, not a file."),
    "file_no_permission": ("Система не разрешает трогать «{path}».", "The system doesn't allow touching '{path}'."),
    "file_not_text": ("«{path}» — не текстовый файл (или не в кодировке UTF-8).", "'{path}' is not a text file (or not UTF-8)."),
    "write_needs_text": ("«{fn}» записывает только текст, а пришло {type}: {val}.", "'{fn}' writes only text, got {type}: {val}."),
    "save_bad": ("Сохранить можно только данные (числа, текст, правда/ложь, ничего, списки, словари), а в {where} лежит {type}.",
                 "Only data can be saved (numbers, text, true/false, nothing, lists, dictionaries), but {where} is {type}."),
    "save_number_key": ("В файле ключи словаря становятся текстом, а в {where} есть числовой ключ {key} — после загрузки он бы молча стал текстом.",
                        "In a file dictionary keys become text, but {where} has a number key {key} — after loading it would silently become text."),
    "load_bad": ("Файл «{path}» не похож на сохранённые данные (сломано около строки {at}).",
                 "File '{path}' doesn't look like saved data (broken around line {at})."),
    "not_a_class": ("Родителем может быть только класс, а «{name}» — это {type}.",
                    "Only a class can be a parent, but '{name}' is a {type}."),
    "no_member": ("У объекта {cls} нет поля или метода «{name}».", "An object of {cls} has no field or method '{name}'."),
    "obj_new_field": ("У {cls} нет поля «{name}». Поля объекта объявляются в классе — на лету их не добавить.",
                      "{cls} has no field '{name}'. An object's fields are declared in its class and can't be added on the fly."),
    "assign_method": ("«{name}» — метод класса {cls}, его нельзя перезаписать значением.",
                      "'{name}' is a method of class {cls}; it can't be overwritten with a value."),
    "ctor_too_many": ("У {cls} нет метода init, поэтому значения раскладываются по полям по порядку, а полей всего {want} ({fields}), значений же {got}.",
                      "{cls} has no init method, so values fill its fields in order — but it has {want} field(s) ({fields}) and you gave {got}."),
    "no_parent": ("У класса {cls} нет родителя, поэтому «родитель» тут не к кому обратить.",
                  "Class {cls} has no parent, so 'super' has nowhere to go."),
    "no_method": ("У родительского класса {cls} нет метода «{name}».", "Parent class {cls} has no method '{name}'."),
    "not_a_number": ("Текст «{text}» не похож на число.", "The text '{text}' doesn't look like a number."),
    "remove_missing": ("В списке нет значения {val} — убирать нечего.",
                       "The list has no {val} — nothing to remove."),
    "empty_choice": ("Нельзя выбрать случайный элемент из пустого списка.",
                     "Can't pick a random item from an empty list."),
    "too_deep": ("Слишком глубокая рекурсия — функция вызывает саму себя без конца.",
                 "Recursion is too deep — a function keeps calling itself forever."),
    "module_unknown": ("Модуля «{name}» в Weathergirl нет. Есть: {list}.",
                       "Weathergirl has no module '{name}'. Available: {list}."),
    "module_not_ready": ("Модуль «{name}» пока не готов — он появится в следующих версиях.",
                         "Module '{name}' isn't ready yet — it's coming in future versions."),
    "number_too_big": ("Число получилось слишком большим (или неопределённым) для дробного числа — больше примерно 1.8 × 10³⁰⁸.",
                       "The result is too big (or undefined) for a fractional number — beyond about 1.8 × 10³⁰⁸."),
    "out_of_memory": ("Не хватило памяти: значение получилось слишком огромным.",
                      "Out of memory: the value got far too huge."),
    "internal": ("Это не твоя ошибка, а баг внутри самого QUEEN: {msg}",
                 "This isn't your fault, it's a bug inside QUEEN itself: {msg}"),
}

HINT = {
    "unknown_char": ("Если это часть текста — возьми его в кавычки: \"...\"",
                     "If it's meant as text, put it in quotes: \"...\""),
    "unclosed_string": ("Добавь закрывающую кавычку {q} в конце текста.",
                        "Add the closing quote {q} at the end of the text."),
    "mixed_indent": ("Выбери что-то одно — лучше 4 пробела.", "Pick one — 4 spaces is best."),
    "bad_dedent": ("Выровняй строку по началу блока, к которому она относится.",
                   "Align the line with the start of the block it belongs to."),
    "unexpected_indent": ("Убери пробелы в начале строки.", "Remove the spaces at the start of the line."),
    "unexpected_close": ("Проверь пары скобок или убери лишнюю.", "Check bracket pairs or remove the extra one."),
    "unclosed_bracket": ("Добавь закрывающую {close}.", "Add the closing {close}."),
    "bad_number": ("Записи вроде 1e5 в QUEEN нет — пиши 100000. А если это имя, оно не может начинаться с цифры.",
                   "QUEEN has no 1e5 notation — write 100000. And if it's a name, it can't start with a digit."),
    "leading_dot": ("Дробь пишется с нулём впереди: 0.5", "Write fractions with a leading zero: 0.5"),
    "no_chain": ("Сравнения не цепляются друг за друга: вместо 1 < x < 5 пиши 1 < x {AND} x < 5",
                 "Comparisons don't chain: instead of 1 < x < 5 write 1 < x {AND} x < 5"),
    "let_needs_name": ("Например: {LET} счёт = 0", "For example: {LET} score = 0"),
    "let_needs_eq": ("Вот так: {LET} {name} = ...", "Like this: {LET} {name} = ..."),
    "missing_colon": ("Поставь ':' в конце строки с условием, циклом или функцией.",
                      "Put ':' at the end of the line with the condition, loop or function."),
    "expected_block": ("Добавь под этой строкой хотя бы одну строку с отступом (4 пробела).",
                       "Add at least one line indented with 4 spaces below this one."),
    "extra_stuff": ("Может, пропущена запятая, + или кавычка?", "Maybe a comma, + or quote is missing?"),
    "expr_cut": ("Допиши, что должно стоять дальше.", "Finish the line with a value."),
    "kw_not_value": ("Если это имя — придумай другое, например «{word}_».",
                     "If it's a name, pick another, e.g. '{word}_'."),
    "for_needs_name": ("Вот так: {FOR} пункт {IN} список:", "Like this: {FOR} item {IN} list:"),
    "for_needs_in": ("Вот так: {FOR} пункт {IN} список:", "Like this: {FOR} item {IN} list:"),
    "else_without_if": ("«{kw}» должен стоять сразу после блока «{IF}», на том же уровне отступа.",
                        "'{kw}' must come right after an '{IF}' block, at the same indent."),
    "interp_unclosed": ("Если нужна просто фигурная скобка — напиши её дважды: {{{{",
                        "If you just need a curly brace, write it twice: {{{{"),
    "not_remembered": ("Сначала создай её: {LET} {name} = ...", "Create it first: {LET} {name} = ..."),
    "assign_builtin": ("Хочешь своё значение с таким именем — {LET} {name} = ...",
                       "Want your own value with that name — {LET} {name} = ..."),
    "need_bool": ("Сравни с чем-нибудь, например: x > 0  или  x = \"да\"",
                  "Compare it with something, e.g.: x > 0  or  x = \"yes\""),
    "div_zero": ("Проверь делитель заранее: {IF} делитель != 0: ...",
                 "Check the divisor first: {IF} divisor != 0: ..."),
    "not_iterable": ("Чтобы пройти по числам: {FOR} i {IN} {RANGE}(1, 10):",
                     "To loop over numbers: {FOR} i {IN} {RANGE}(1, 10):"),
    "index_range": ("Нумерация с 0: первый — [0], последний — [{last}].",
                    "Numbering starts at 0: first is [0], last is [{last}]."),
    "text_immutable": ("Собери новый текст вместо старого, например через +.",
                       "Build a new text instead, e.g. with +."),
    "key_missing": ("Проверить заранее: {k} {IN} словарь — или {GET}(словарь, {k}, запасное_значение)",
                    "Check first: {k} {IN} dict — or {GET}(dict, {k}, fallback)"),
    "dot_new_key": ("Новое поле добавляется через скобки: {obj}[\"{name}\"] = ...",
                    "Add a new field with brackets: {obj}[\"{name}\"] = ..."),
    "obj_new_field": ("Нужно новое поле — допиши его в класс: {name} = начальное_значение. Нужен мешок с любыми ключами — возьми словарь.",
                      "Need a new field? Add it to the class: {name} = initial_value. Need a bag of any keys? Use a dictionary."),
    "not_a_number": ("Число выглядит так: 42, -7, 3.14 или 3,14", "A number looks like: 42, -7, 3.14"),
    "too_deep": ("Проверь, что у рекурсии есть условие остановки ({RETURN} раньше нового вызова).",
                 "Make sure the recursion has a stop condition ({RETURN} before calling again)."),
    "plan_needs_block": ("Вот так:\n       {PLAN} имя:\n           {MOVE}: ...\n           {FAIL}: ...",
                         "Like this:\n       {PLAN} name:\n           {MOVE}: ...\n           {FAIL}: ..."),
    "plan_lost": ("Добавь ещё ход или «{FAIL}:» в конце плана — что делать, если ничего не вышло.",
                  "Add another move, or '{FAIL}:' at the end — what to do if nothing worked."),
    "rule_storm": ("Проверь, что правило не меняет то, от чего зависит другое правило, и наоборот.",
                   "Make sure rules don't change what other rules depend on, back and forth."),
    "resign_outside": ("Чтобы просто остановить цикл — {BREAK}; чтобы сообщить об ошибке — верни значение.",
                       "To stop a loop use {BREAK}; to report a problem, return a value."),
    "number_too_big": ("Целые числа в QUEEN не ограничены: если можно, считай в целых (10 ** 400, а не 10.0 ** 400).",
                       "Whole numbers in QUEEN are unlimited: if you can, compute with them (10 ** 400, not 10.0 ** 400)."),
    "internal": ("Запусти с QUEEN_DEBUG=1, чтобы увидеть подробности.",
                 "Run with QUEEN_DEBUG=1 to see details."),
    # extra hints used dynamically
    "needs_use": ("«{name}» живёт в модуле Weathergirl. Подключи его в начале программы: {use} {mod}",
                  "'{name}' lives in a Weathergirl module. Switch it on at the top of the program: {use} {mod}"),
    "file_not_found": ("Относительные пути считаются от папки, где лежит твоя программа. Проверить заранее: {EXISTS}(путь)",
                       "Relative paths start at the folder your program is in. Check first: {EXISTS}(path)"),
    "write_needs_text": ("Число превращается в текст через {TXT}(x); списки и словари сохраняются через {SAVE}(путь, значение).",
                         "Turn a number into text with {TXT}(x); save lists and dictionaries with {SAVE}(path, value)."),
    "save_bad": ("Объект класса можно сохранить, сложив его поля в словарь.", "To save an object, put its fields into a dictionary."),
    "save_number_key": ("Используй текстовые ключи: {TXT}(ключ).", "Use text keys: {TXT}(key)."),
    "field_sees_no_fields": ("Значения полей по умолчанию не видят друг друга. Посчитай это в {INIT}: {SELF}.y = {SELF}.x + 1",
                             "Field defaults can't see each other. Compute it in {INIT}: {SELF}.y = {SELF}.x + 1"),
    "did_you_mean": ("Может, ты имел в виду «{s}»?", "Did you mean '{s}'?"),
    "yo_hint": ("Похоже на «{s}» — проверь букву ё/е.", "Looks like '{s}' — check ё/е."),
    "maybe_new": ("Если это новая переменная, создай её: {LET} {name} = ...",
                  "If it's a new variable, create it: {LET} {name} = ..."),
    "numeric_text": ("Похоже, тут число, записанное как текст (например, ответ от «{ASK}»). Преврати его: {NUM}(...)",
                     "Looks like a number stored as text (e.g. from '{ASK}'). Convert it: {NUM}(...)"),
    "text_join": ("Чтобы приклеить число к тексту: {TXT}(x), или прямо внутри текста: \"очки: {{x}}\"",
                  "To glue a number to text: {TXT}(x), or inside the text: \"score: {{x}}\""),
    "list_bool": ("Для списка обычно проверяют длину: {LEN}(x) > 0", "For a list, usually check: {LEN}(x) > 0"),
    "index_empty": ("Он вообще пустой.", "It's completely empty."),
    "range_hint": ("Для чисел подряд есть {RANGE}(от, до).", "For numbers in a row use {RANGE}(from, to)."),
}

NOTES = {
    "deep_inheritance": ("Класс {cls} наследуется на {depth} уровня в глубину ({chain}). Так можно, но читать это будет больно. "
                         "Подумай, не проще ли положить нужное в поле (композиция) вместо ещё одного родителя.",
                         "Class {cls} inherits {depth} levels deep ({chain}). Allowed, but painful to read. "
                         "Consider putting what you need into a field (composition) instead of another parent."),
}

UI = {
    "error": ("💀 Ошибка", "💀 Error"),
    "line": ("строка", "line"),
    "autopsy": ("🔬 Вскрытие — что лежало в памяти в момент смерти:",
                "🔬 Autopsy — what was in memory at the moment of death:"),
    "autopsy_empty": ("(память была пуста)", "(memory was empty)"),
    "path": ("📜 Путь до смерти:", "📜 Path to death:"),
    "main": ("главная программа", "main program"),
    "from_line": ("вызвана на строке", "called on line"),
    "interrupted": ("⏹  Остановлено по Ctrl+C. Королева отступила.", "⏹  Stopped with Ctrl+C. The Queen retreats."),
    "game_title": ("разбор партии «{name}»:", "game review of '{name}':"),
    "move_ok": ("✓ сработал", "✓ worked"),
    "move_lost": ("✗ провал", "✗ failed"),
    "move_unplayed": ("· не понадобился", "· not needed"),
    "move_word": ("ход", "move"),
    "line_word": ("строка", "line"),
    "fallback_played": ("→ сыгран запасной выход «{FAIL}:»", "→ the way out '{FAIL}:' was played"),
    "returned_false": ("вернул {F}", "returned {F}"),
    "resigned": ("сдался", "resigned"),
    "tactic_title": ("тактика «{name}»: {state}", "tactic '{name}': {state}"),
    "on": ("включена", "on"),
    "off": ("выключена", "off"),
    "rule_line": ("правило {n} (строка {line}): {WHEN} {cond} — сработало раз: {fired}",
                  "rule {n} (line {line}): {WHEN} {cond} — fired {fired} time(s)"),
    "more_vars": ("... и ещё {n}", "... and {n} more"),
}


def t(table, key):
    pair = table[key]
    return pair[0] if LANG == "ru" else pair[1]


class _Safe(dict):
    def __missing__(self, key):
        return "{" + key + "}"


def keyword_params():
    """Code words used inside messages and hints. They are in the PROGRAM's language,
    because a hint is code the user will paste into that program."""
    from .langs import word_for
    code = DISPLAY
    return {
        "LET": word_for("let", code), "FOR": word_for("for", code), "IN": word_for("in", code),
        "IF": word_for("if", code), "RETURN": word_for("return", code), "ASK": word_for("ask", code),
        "T": word_for("true", code), "F": word_for("false", code),
        "RANGE": word_for("range", code), "NUM": word_for("number", code),
        "TXT": word_for("text", code), "LEN": word_for("length", code),
        "PLAN": word_for("plan", code), "MOVE": word_for("move", code), "FAIL": word_for("fail", code),
        "BREAK": word_for("break", code), "WHEN": word_for("when", code), "GET": word_for("get", code),
        "FUNC": word_for("func", code), "AND": word_for("and", code),
        "EXISTS": word_for("exists", code), "SAVE": word_for("save", code),
        "INIT": word_for("init", code), "SELF": word_for("self", code),
    }


def fill(template, params):
    p = _Safe(keyword_params())
    p.update(params)
    return template.format_map(p)


_noted = set()


def note(key, line, **params):
    """Advice, not an error: the Queen grumbles once and lets you carry on."""
    if QUIET or (key, line) in _noted:
        return
    _noted.add((key, line))
    head = "🤔 Совет королевы" if LANG == "ru" else "🤔 The Queen's advice"
    where = f" ({t(UI, 'line')} {line})" if line else ""
    color = sys.stderr.isatty() and not os.environ.get("NO_COLOR")
    print(_color("35", f"{head}{where}: " + fill(t(NOTES, key), params), color), file=sys.stderr, flush=True)


def short_message(err, same_line=None):
    """One-line version of an error, for game reviews."""
    key = "plan_lost_short" if err.key == "plan_lost" else err.key
    msg = fill(t(MSG, key), err.params) if key in MSG else key
    if err.line and err.line != same_line:
        msg += f" ({t(UI, 'line')} {err.line})"
    return msg


def _color(code, s, on):
    return f"\033[{code}m{s}\033[0m" if on else s


def render(err, source, filename, color=None):
    """Builds the full human-readable error report."""
    from .values import fmt
    if color is None:
        color = sys.stderr.isatty() and not os.environ.get("NO_COLOR")
    out = []
    head = t(UI, "error")
    if err.line:
        head += f" — {filename}, {t(UI, 'line')} {err.line}"
    out.append(_color("1;31", head, color))

    lines = source.split("\n") if source else []
    if err.line and 1 <= err.line <= len(lines):
        code = lines[err.line - 1].rstrip("\r").replace("\t", "    ")
        num = str(err.line)
        out.append(f"  {num} │ {code}")
        if err.col:
            pad = " " * (len(num) + 3 + err.col - 1)
            out.append(_color("31", "  " + pad + "^" * err.length, color))

    msg = fill(t(MSG, err.key), err.params) if err.key in MSG else err.key
    out.append("  " + msg)
    for d in err.details:
        out.append("     " + d)

    hints = err.hints
    if hints is None:
        hints = [(err.key, {})] if err.key in HINT else []
    for hkey, hp in hints:
        params = dict(err.params)
        params.update(hp)
        out.append(_color("33", "  💡 " + fill(t(HINT, hkey), params), color))

    if err.scope is not None:
        shown = []
        s = err.scope
        seen = set()
        while s is not None and s.name != "builtins":
            for name, val in s.vars.items():
                if name not in seen:
                    seen.add(name)
                    shown.append((name, val))
            s = s.parent
        if shown or err.stack:
            out.append("")
            out.append(_color("36", "  " + t(UI, "autopsy"), color))
        if not shown and err.stack:
            out.append("     " + t(UI, "autopsy_empty"))
        for name, val in shown[:12]:
            v = fmt(val, nested=True)
            if len(v) > 60:
                v = v[:57] + "..."
            out.append(f"     {name} = {v}")
        if len(shown) > 12:
            out.append("     " + t(UI, "more_vars").format(n=len(shown) - 12))
        if err.stack:
            # collapse repeats: f → f → f → f  becomes  f ×4
            steps = []
            for n, ln in err.stack:
                label = n if ln is None else f"{n} ({t(UI, 'from_line')} {ln})"
                if steps and steps[-1][0] == label:
                    steps[-1][1] += 1
                else:
                    steps.append([label, 1])
            parts = [t(UI, "main")] + [lab if k == 1 else f"{lab} ×{k}" for lab, k in steps]
            if len(parts) > 8:
                parts = parts[:3] + ["…"] + parts[-4:]
            out.append(_color("36", "  " + t(UI, "path") + " " + " → ".join(parts), color))
    return "\n".join(out)
