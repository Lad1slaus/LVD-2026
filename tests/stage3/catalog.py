from dataclasses import dataclass
from math import isqrt
from pathlib import Path


SUITE = Path(__file__).resolve().parent
TESTS = SUITE.parent
PROJECT = TESTS.parent
FIXTURES = SUITE / "fixtures"


@dataclass(frozen=True)
class Case:
    name: str
    stage: str
    source: Path | bytes
    expected: dict
    mode: str = "compiler"
    input_data: bytes = b""
    args: tuple[str, ...] = ()
    blockers: tuple[str, ...] = ()
    note: str = ""
    log_fragment: str = ""


def expected(exit_code=0, diagnostics=(), **fields):
    return {"exit": exit_code, "diagnostics": list(diagnostics), **fields}


def large_output():
    value = 0
    lines = ["0", "A", "0", "B"]
    for index in range(60):
        value = 4294967294 - (value or index)
        lines.append(str(value))
        value = isqrt(value)
    return lines + [str(value), "A"]


def many_arguments():
    names = [f"a{i}" for i in range(1, 22)]
    parameters = ", ".join(f"unsigned int {name}" for name in names)
    value = " : ".join([f"{name} ? {name}" for name in names[:-1]] + [names[-1]])
    arguments = ", ".join(["0"] * 20 + ["21"])
    return (
        f"function last({parameters}): unsigned int {{\n    return {value};\n}}\n"
        f"procedure main() {{\n    output(last({arguments}));\n}}\n"
    ).encode("ascii")


def standard_cases():
    stages = {"E1": "Лексика", "E2": "Синтаксис", "E3": "Семантика", "W0": "Предупреждения"}
    syntax_messages = {
        "E201": "601: строка 2, Ошибочный оператор",
        "E202": "602: строка 3, Ожидалась точка с запятой",
        "E203": "603: строка 2, Не согласованы круглые или фигурные скобки",
        "E204": "604: строка 3, Нарушена структура выражения или тернарной операции",
        "E205": "605: строка 1, Нарушена структура объявления функции, процедуры или параметров",
    }
    for row in (TESTS / "cases.txt").read_text(encoding="utf-8-sig").splitlines():
        if not row.strip() or row.startswith("#"):
            continue
        filename, exit_code, code = row.split("\t")
        fields = {"messages": [syntax_messages[code]], "same_diagnostic": True} if code in syntax_messages else {}
        yield Case(
            Path(filename).stem,
            stages.get(code[:2], "Трансляция"),
            TESTS / "cases" / filename,
            expected(int(exit_code), [] if code == "-" else [code], **fields),
        )


def backend_cases():
    programs = (
        ("control-25-K", TESTS / "control.lvd", b"25\r\nK\r\n",
         ["0", "0", "D", "G", "1", "4294967294", "4294967294", "K", "1", "7"]),
        ("control-0-A", TESTS / "control.lvd", b"0\r\nA\r\n",
         ["0", "0", "D", "G", "0", "0", "4294967292", "Z", "7", "7"]),
        ("features", TESTS / "features.lvd", b"", ["9", "7", "4294967288", "Q", "4", "4", "Q"]),
        ("edge", TESTS / "edge_cases.lvd", b"",
         ["8", "42", "6", "5", "6", "100", "6", "Z", "0", "Q", "4294967290",
          "1", "2", "3", "4", "5", "4", "4", "4294967295", "3", "2"]),
        ("large", TESTS / "large.lvd", b"", large_output()),
        ("ternary", TESTS / "ternary_effects.lvd", b"", ["1", "1", "0"]),
        ("uint-boundaries", FIXTURES / "uint_boundaries.lvd", b"",
         ["4294967295", "0", "4294967295", "0", "65535", "4294967295", "0", "9", " "]),
        ("argument-order", FIXTURES / "argument_order.lvd", b"", ["1", "2", "1", "2"]),
        ("ternary-types", b"""procedure main() {
    char flag;
    unsigned int counter = 20;
    input(flag);
    output(flag ? 'A' : ++counter);
    output(counter);
    output(flag ? ++counter : 'B');
    output(counter);
    output(flag ? 'C' : 'D');
    output((flag ? 'E' : 0) ? 'F' : 'G');
    if (flag) { output(1); } else { output(0); }
}
""", b"Z\r\n", ["65", "20", "21", "21", "C", "F", "1"]),
        ("ternary-zero", b"""procedure main() {
    unsigned int counter = 30;
    output('\x00' ? ++counter : 'B');
    output(counter);
    output('\x00' ? 'A' : ++counter);
    output(counter);
    if ('\x00') { output(1); } else { output(0); }
}
""", b"", ["66", "30", "31", "31", "0"]),
    )
    for name, source, input_data, output in programs:
        yield Case(f"{name}-masm", "MASM x86", source,
                   expected(ml=0, link=0, program_exit=0, output=output), mode="masm", input_data=input_data)


def additional_cases():
    for code in range(128):
        source = f"procedure main() {{ output('{chr(code)}'); }}\n".encode("ascii")
        yield Case(f"ascii-{code:03d}", "Лексика", source, expected(asm_file=True))

    ascii_sample = (0, 9, 39, 92, 127)
    ascii_source = ("procedure main() {\n" +
                    "".join(f"output('{chr(code)}');\n" for code in ascii_sample) + "}\n").encode("ascii")
    yield Case("ascii-delimiters-masm", "MASM x86", ascii_source,
               expected(program_exit=0, output=[chr(code) for code in ascii_sample]), mode="masm")
    for name, source, line, column in (
        ("long-column", b" " * 40000 + b"@", 1, 40001),
        ("long-line", b"\n" * 40000 + b"@", 40001, 1),
    ):
        message = ("Ошибка 111: Недопустимый символ в исходном файле (-in), "
                   f"строка {line}, позиция {column} [E101]")
        yield Case(name, "Диагностика", source, expected(1, ["E101"], messages=[message], same_diagnostic=True))
    yield Case("ascii-multiple-bytes", "Лексика", b"procedure main() { output('A\r'); }\n",
               expected(1, ["E103"]))
    yield Case("declaration-name-starts-with-digit", "Лексика",
               b"unsigned int 2value;\nprocedure main() {}\n",
               expected(1, ["E104"], same_diagnostic=True, messages=[
                   "Ошибка 130: Имя идентификатора не может начинаться с цифры, строка 1, позиция 14 [E104]"
               ]))
    for name, source, line, column in (
        ("keyword-as-variable-name", b"procedure main() {\n    char if;\n}\n", 2, 10),
        ("keyword-as-procedure-name", b"procedure unsigned() {}\nprocedure main() {}\n", 1, 11),
    ):
        message = ("Ошибка 131: Ключевое слово использовано вместо имени идентификатора, "
                   f"строка {line}, позиция {column} [E104]")
        yield Case(name, "Лексика", source, expected(1, ["E104"], messages=[message], same_diagnostic=True))

    minimal = TESTS / "cases" / "OK_minimal.lvd"
    yield Case("ascii-punctuation-masm", "Лексика и MASM x86", FIXTURES / "ascii_punctuation.lvd",
               expected(program_exit=0, output=["!"]), mode="masm")
    yield Case("name-collision", "MASM x86", FIXTURES / "cpp_name_collision.lvd",
               expected(program_exit=0, output=["1", "2"]), mode="masm")
    yield Case("runtime-name-collision", "MASM x86", FIXTURES / "cpp_runtime_name.lvd",
               expected(program_exit=0, output=["3", "2"]), mode="masm")
    source = (
        b"unsigned int state = 5;\n"
        b"unsigned int result = gcd(++state, ~state);\n"
        b"procedure main() { output(result); output(state); }\n"
    )
    yield Case("global-argument-order-masm", "MASM x86", source,
               expected(program_exit=0, output=["3", "6"]), mode="masm")
    yield Case("self-initializer", "Семантика", FIXTURES / "self_initializer.lvd",
               expected(1, ["E301"]), note="E301 следует из обоих предложенных правил области видимости.")
    yield Case("shadow-initializer", "Семантика", FIXTURES / "shadow_initializer.lvd",
               expected(1, ["E301"]))
    yield Case("global-self-initializer", "Семантика",
               b"unsigned int x = x;\nprocedure main() { output(x); }\n", expected(1, ["E301"]))
    yield Case("utf8-bom", "Ввод исходника", b"\xef\xbb\xbf" + minimal.read_bytes(),
               expected(asm_file=True))
    for encoding in ("utf-8", "cp1251"):
        source = "// комментарий\nprocedure main() { output(7); }\n".encode(encoding)
        yield Case(f"input-{encoding}", "Ввод исходника", source, expected(asm_file=True))
    yield Case("utf8-bom-invalid", "Ввод исходника", b"\xef\xbb\xbf//\xc2\n" + minimal.read_bytes(),
               expected(1, ["E101"]))
    yield Case("lone-cr-separates-tokens", "Ввод исходника", b"procedure main() { output(1\r2); }\n",
               expected(1, ["E204"], same_diagnostic=True, messages=[
                   "604: строка 2, Нарушена структура выражения или тернарной операции"
               ]))
    yield Case("mixed-line-endings-masm", "Ввод исходника",
               b"// one\rprocedure main() {\r\n/* two\r three */ output(1 ? '\r' : 0);\r}\n",
               expected(ml=0, link=0, program_exit=0, output=["13"]), mode="masm")
    yield Case("position-E202", "Синтаксис", TESTS / "cases" / "E202_missing_semicolon.lvd",
               expected(1, ["E202"], messages=["602: строка 3, Ожидалась точка с запятой"]))
    yield Case("position-E301", "Позиция ошибки", TESTS / "cases" / "E301_undeclared.lvd",
               expected(1, ["E301"], column=True))
    yield Case("syntax-program-structure", "Синтаксис", b"output(1);\n",
               expected(1, ["E201"], messages=["600: строка 1, Неверная структура программы"],
                        same_diagnostic=True))
    for name, source, line in (
        ("structure-after-procedure", b"procedure helper() {}\nunsigned int n;\noutput(n);\n", 2),
        ("structure-after-main", b"procedure main() {}\noutput(1);\n", 2),
    ):
        yield Case(name, "Синтаксис", source,
                   expected(1, ["E201"], messages=[f"600: строка {line}, Неверная структура программы"],
                            same_diagnostic=True))
    for name, prefix, line in (
        ("first-function-invalid-header", b"", 1),
        ("later-function-invalid-header", b"procedure helper() {}\n", 2),
    ):
        source = prefix + b"function (unsigned int x): unsigned int { return x; }\nprocedure main() {}\n"
        message = f"605: строка {line}, Нарушена структура объявления функции, процедуры или параметров"
        yield Case(name, "Синтаксис", source, expected(1, ["E205"], messages=[message], same_diagnostic=True))
    yield Case("procedure-missing-body", "Синтаксис", b"procedure main() {} procedure main()\n",
               expected(1, ["E205"], same_diagnostic=True, messages=[
                   "605: строка 1, После заголовка функции или процедуры ожидается тело в фигурных скобках { ... }"
               ]))
    yield Case("duplicate-main", "Семантика",
               b"procedure main() {}\nprocedure main() {}\n",
               expected(1, ["E310"], messages=["Ошибка 310: В программе должна быть ровно одна процедура main без параметров, строка 2, позиция 11 [E310]"], same_diagnostic=True))
    yield Case("ternary-mixed-narrowing", "Семантика",
               b"procedure main() { char c = 'A' ? 'B' : 42; output(c); }",
               expected(1, ["E303"], same_diagnostic=True, messages=[
                   "Ошибка 303: Несовместимые типы при инициализации или присваивании, строка 1, позиция 25 [E303]"
               ]))
    yield Case("input-requires-variable", "Семантика", b"procedure main() { input(gcd); }\n",
               expected(1, ["E303"], same_diagnostic=True, messages=[
                   "Ошибка 315: Для присваивания или ввода требуется переменная, строка 1, позиция 26 [E303]"
               ]))
    yield Case(
        "postfix-log", "ПОЛИЗ",
        b"procedure main() { unsigned int x = 0009; output(gcd(x, 0x0C)); }\n",
        expected(log_fragment=True),
        log_fragment="Выражение: gcd(x, 0x0C)\nПОЛИЗ: x 12 gcd\n",
    )
    source = ("procedure main() {\n" + "    output(0);\n" * 6600 + "}\n").encode("ascii")
    yield Case("parser-capacity", "Синтаксис", source, expected(asm_file=True),
               note="33 006 лексем, что помещается в таблицу на 65 536 элементов.")
    for count in (13106, 13107):
        source = ("procedure main() {\n" + "    output(0);\n" * count + "}\n").encode("ascii")
        result = expected(asm_file=True) if count == 13106 else expected(1, ["125"])
        yield Case(f"parser-capacity-{count * 5 + 6}", "Предел таблицы лексем", source, result)
    yield Case("write-failure", "Запись MASM x86", minimal, expected(1, ["113"]),
               blockers=("case.lvd.out",))
    yield Case("duplicate-output-path", "Запись артефактов", minimal, expected(1, ["105"]),
               args=("-out:shared.txt", "-log:shared.txt"),
               note="Одинаковые пути к двум новым выходным файлам в каталоге прогона.")
    yield Case("input-path-alias", "Параметры", minimal, expected(1, ["105"], source_intact=True),
               args=(r"-log:.\CASE.LVD",))
    for flag in ("jit", "vm", "bc", "asm"):
        option = "-" + flag + (":ignored" if flag in ("bc", "asm") else "")
        yield Case(f"unknown-{flag}", "Параметры", minimal, expected(1, ["103"]), args=(option,))
    yield Case("duplicate-out", "Параметры", minimal, expected(1, ["102"]),
               args=("-out:first.asm", "-out:second.asm"))
    yield Case("wide-call-masm", "MASM x86", many_arguments(),
               expected(program_exit=0, output=["21"]), mode="masm")
    declarations = "\n".join(f"    unsigned int v{index} = {index};" for index in range(1200))
    large_frame = (
        f"procedure heavy() {{\n{declarations}\n    output(v1199);\n}}\n"
        "procedure main() { heavy(); }\n"
    ).encode("ascii")
    yield Case("large-frame-masm", "ABI MASM", large_frame,
               expected(diagnostics=["W001"], program_exit=0, output=["1199"]), mode="masm")
    for name, input_data, output, code in (
        ("uint-invalid", b"wrong\r\n", [], "R401"),
        ("uint-overflow", b"4294967296\r\n", [], "R401"),
        ("uint-padded", b"0" * 68 + b"7\r\n", ["7"], ""),
        ("uint-max", b"\t4294967295", ["4294967295"], ""),
        ("uint-invalid-tail", b"0" * 68 + b"x\r\n", [], "R401"),
        ("char-eof", b"", [], "R401"),
    ):
        program_exit = int(bool(code))
        fixture = FIXTURES / ("input_char.lvd" if name == "char-eof" else "input_uint.lvd")
        yield Case(
            f"{name}-masm", "Время выполнения MASM x86", fixture,
            expected(diagnostics=[code] if code else [], program_exit=program_exit, output=output),
            mode="masm", input_data=input_data,
        )
