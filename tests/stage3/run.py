import argparse
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime
from fnmatch import fnmatchcase
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
from uuid import uuid4

from catalog import PROJECT, additional_cases, backend_cases, standard_cases


DIAGNOSTIC = re.compile(r"^(?:Ошибка|Предупреждение) (\d+): (.+?)(?: \[([EWR]\d{3})\])?$")


SYNTAX_DIAGNOSTIC = re.compile(r"^(60[0-5]): (?:строка \d+, )?(.+)$")
SYNTAX_CODES = ("E201", "E201", "E202", "E203", "E204", "E205")


def run_process(args, directory, env, label, input_data=b""):
    try:
        result = subprocess.run(
            [str(arg) for arg in args], cwd=directory, env=env, input=input_data,
            capture_output=True, timeout=60, check=False,
        )
        code, stdout, stderr = result.returncode, result.stdout, result.stderr
    except subprocess.TimeoutExpired as error:
        code, stdout, stderr = "тайм-аут", error.stdout or b"", error.stderr or b""
    (directory / f"{label}.stdout.txt").write_bytes(stdout)
    (directory / f"{label}.stderr.txt").write_bytes(stderr)
    return code, stdout.decode("utf-8", "replace"), stderr.decode("utf-8", "replace")


def visual_studio_env(work):
    env = os.environ.copy()
    program_files = Path(env.get("ProgramFiles(x86)", r"C:\Program Files (x86)"))
    vswhere = program_files / "Microsoft Visual Studio" / "Installer" / "vswhere.exe"
    installation = subprocess.check_output(
        [str(vswhere), "-latest", "-products", "*", "-requires",
         "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath", "-utf8"],
    ).decode("utf-8-sig").strip()
    if not installation:
        raise RuntimeError("Набор MSVC x86 отсутствует.")
    vcvars = Path(installation) / "VC" / "Auxiliary" / "Build" / "vcvarsamd64_x86.bat"
    env["LVD_STAGE3_VCVARS"] = str(vcvars)
    setup = work / "stage3-vcvars.cmd"
    setup.write_bytes(b'@call "%LVD_STAGE3_VCVARS%" >nul\r\n@if errorlevel 1 exit /b 1\r\n@set\r\n')
    listing = subprocess.check_output(
        ["cmd.exe", "/d", "/u", "/c", setup.name], cwd=work, env=env,
    ).decode("utf-16-le", "replace")
    for line in listing.splitlines():
        key, _, value = line.partition("=")
        if key.upper() in ("PATH", "INCLUDE", "LIB", "LIBPATH"):
            env[key.upper()] = value
    tools = {name: shutil.which(name + ".exe", path=env["PATH"])
             for name in ("ml", "link")}
    if not all(tools.values()) or not env.get("INCLUDE") or not env.get("LIB"):
        raise RuntimeError("Требуются ml.exe, link.exe и Windows SDK для x86.")
    return env, tools


def program_result(actual, exit_code, stdout, stderr=""):
    actual["program_exit"] = exit_code
    actual["output"] = []
    for line in stdout.splitlines():
        if line.startswith("R401:"):
            actual["messages"].append(line)
        else:
            actual["output"].append(line)
    actual["messages"].extend(line for line in stderr.splitlines() if line.startswith("R401:"))
    if any(line.startswith("R401:") for line in actual["messages"]):
        actual["diagnostics"].append("R401")


def build_masm(actual, directory, env, tools, input_data):
    assemble = [tools["ml"], "/nologo", "/c", "/coff", "/safeseh", "/Foprogram.obj", "program.asm"]
    code, _, _ = run_process(assemble, directory, env, "ml")
    actual["ml"] = code
    if code != 0:
        return
    link = [tools["link"], "/nologo", "/MACHINE:X86", "/SUBSYSTEM:CONSOLE",
            "program.obj", "/OUT:program.exe"]
    code, _, _ = run_process(link, directory, env, "link")
    actual["link"] = code
    if code == 0:
        program_result(actual, *run_process([directory / "program.exe"], directory, env,
                                            "program", input_data))


def run_case(case, compiler, work, env, tools):
    directory = work / case.name
    directory.mkdir()
    source = directory / "case.lvd"
    source_bytes = case.source.read_bytes() if isinstance(case.source, Path) else case.source
    source.write_bytes(source_bytes)
    for blocker in case.blockers:
        (directory / blocker).mkdir()
    if case.input_data:
        (directory / "stdin.txt").write_bytes(case.input_data)
    args = [f"-in:{source.name}", *case.args]
    if case.mode == "masm":
        args.append("-out:program.asm")
    exit_code, stdout, stderr = run_process([compiler, *args], directory, env, "compiler", case.input_data)
    messages = []
    codes = []
    for line in stderr.splitlines():
        if match := DIAGNOSTIC.fullmatch(line):
            number, _, code = match.groups()
            codes.append(code or number)
        elif match := SYNTAX_DIAGNOSTIC.fullmatch(line):
            codes.append(SYNTAX_CODES[int(match[1]) - 600])
        else:
            continue
        messages.append(line)
    actual = {"exit": exit_code, "diagnostics": list(dict.fromkeys(codes)), "messages": messages}
    if "source_intact" in case.expected:
        actual["source_intact"] = source.is_file() and source.read_bytes() == source_bytes
    if "column" in case.expected:
        actual["column"] = any(re.search(r"позиция \d+", line) for line in messages)
    if "same_diagnostic" in case.expected:
        outputs = (directory / name for name in ("case.lvd.log", "case.lvd.out"))
        actual["same_diagnostic"] = bool(messages) and all(
            path.is_file() and set(messages).issubset(path.read_text(encoding="utf-8").splitlines())
            for path in outputs
        )
    if case.log_fragment:
        log = directory / "case.lvd.log"
        actual["log_fragment"] = log.is_file() and case.log_fragment in log.read_text(encoding="utf-8")
    if "asm_file" in case.expected:
        generated = directory / "case.lvd.out"
        actual["asm_file"] = generated.is_file() and ".model flat, c" in generated.read_text(encoding="utf-8")

    if exit_code == 0 and case.mode == "masm":
        build_masm(actual, directory, env, tools, case.input_data)

    if not case.expected:
        status = "наблюдение"
    elif all(actual.get(key) == value for key, value in case.expected.items()):
        status = "прошёл"
    else:
        status = "расхождение"
    origin = str(case.source.relative_to(PROJECT)) if isinstance(case.source, Path) else "сгенерирован"
    return {
        "name": case.name, "stage": case.stage, "source": origin,
        "command": subprocess.list2cmdline([r"..\LVD2026.exe", *args]),
        "directory": str(directory), "input": case.input_data.decode("ascii"), "setup": list(case.blockers),
        "expected": case.expected, "actual": actual, "status": status, "note": case.note,
    }


LABELS = {
    "exit": "код транслятора", "diagnostics": "диагностика", "asm_file": "MASM x86 создан",
    "column": "есть столбец", "program_exit": "код программы", "output": "вывод",
    "ml": "ml", "link": "link",
    "source_intact": "исходник сохранён",
    "same_diagnostic": "сообщения в консоли, протоколе и выходном файле совпадают",
    "log_fragment": "пара выражение и ПОЛИЗ",
}


def display(fields):
    parts = []
    for key, value in fields.items():
        if key == "messages":
            if value:
                parts.append(value[0])
            continue
        if isinstance(value, list) and len(value) > 12:
            description = json.dumps(value[:6], ensure_ascii=False) + f" … ({len(value)} строк)"
        else:
            description = json.dumps(value, ensure_ascii=False)
        parts.append(f"{LABELS[key]} **{description}**")
    return "<br>".join(parts).replace("|", "&#124;") or "Решение ожидается"


def write_results(work, compiler, binary_hash, counts, results):
    summary = " · ".join(f"{state} — {count}" for state, count in counts.items())
    lines = [
        "# Результаты тестирования LVD-2026",
        "",
        f"Компилятор {compiler}.",
        "",
        f"SHA-256 {binary_hash}.",
        "",
        f"Всего **{len(results)}** · {summary}.",
        "",
        "Каждая программа запускалась из своего каталога с ключом -in:case.lvd.",
        "Команды, полный вывод и все диагностические сообщения сохранены в results.json и каталогах проверок.",
        "",
        "| Проверка | Стадия | Ожидалось | Получено | Итог |",
        "| --- | --- | --- | --- | --- |",
    ]
    for row in results:
        name = row["name"]
        label = f"[{name}]({name}/case.lvd)"
        want = display(row["expected"])
        if row["note"]:
            want += "<br>" + row["note"]
        lines.append(f"| {label} | {row['stage']} | {want} | {display(row['actual'])} | {row['status']} |")
    (work / "results.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
    (work / "results.json").write_text(json.dumps(
        {"compiler": str(compiler), "sha256": binary_hash, "summary": counts, "cases": results},
        indent=2, ensure_ascii=False,
    ), encoding="utf-8")
    print(summary)
    print(work / "results.md")


def main():
    parser = argparse.ArgumentParser(description="Набор проверок LVD-2026")
    parser.add_argument("--compiler", type=Path, default=PROJECT / "build" / "Win32" / "Release" / "LVD2026.exe")
    parser.add_argument("--out", type=Path)
    parser.add_argument("--case", action="append", default=[])
    options = parser.parse_args()
    compiler = options.compiler.resolve(strict=True)
    cases = [*standard_cases(), *backend_cases(), *additional_cases()]
    if options.case:
        cases = [case for case in cases if any(fnmatchcase(case.name, pattern) for pattern in options.case)]
    if not cases:
        parser.error("Нет проверок, соответствующих --case.")
    tag = datetime.now().strftime("%Y%m%d-%H%M%S") + "-" + uuid4().hex[:6]
    work = options.out.resolve() if options.out else PROJECT / "build" / "Win32" / f"tests-{tag}"
    work.mkdir(parents=True, exist_ok=False)
    shutil.copyfile(compiler, work / "LVD2026.exe")
    test_compiler = work / "LVD2026.exe"
    env, tools = visual_studio_env(work)
    with ThreadPoolExecutor(max_workers=4) as executor:
        results = list(executor.map(lambda case: run_case(case, test_compiler, work, env, tools), cases))
    states = ("прошёл", "расхождение", "наблюдение")
    counts = {state: sum(row["status"] == state for row in results) for state in states}
    binary_hash = hashlib.sha256(test_compiler.read_bytes()).hexdigest()
    write_results(work, compiler, binary_hash, counts, results)
    return int(bool(counts["расхождение"]))


if __name__ == "__main__":
    raise SystemExit(main())
