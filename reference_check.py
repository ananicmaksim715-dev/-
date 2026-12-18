"""Независимая проверка ядра: Python math используется ТОЛЬКО как эталон.

Запуск: python tests/reference_check.py путь/к/CalcProbe [путь/к/результату.json]
Сам калькулятор не использует Python, math.h, cmath или готовый парсер.
Генератор детерминирован: seed = 20261211.
"""
import json
import math
import random
import subprocess
import sys
from pathlib import Path

SEED = 20261211
rng = random.Random(SEED)
cases = []


def add(group, line, expected, tolerance=2e-12, relative=False):
    cases.append((group, line, expected, tolerance, relative))


def method(name, x, expected, y=None, group=None, tolerance=2e-12, relative=False):
    text = f"M\t{name}\t{x:.17g}"
    if y is not None:
        text += f"\t{y:.17g}"
    add(group or name, text, expected, tolerance, relative)


for _ in range(500):
    x = 10 ** rng.uniform(-300, 300)
    method("sqrt", x, math.sqrt(x), relative=True)
    method("ln", x, math.log(x))
    method("log", x, math.log10(x))
    a = rng.uniform(-300, 300)
    method("sin", a, math.sin(a))
    method("cos", a, math.cos(a))
    if abs(math.cos(a)) > 1e-4:
        method("tan", a, math.tan(a), tolerance=2e-11)
    u = rng.uniform(-1, 1)
    method("asin", u, math.asin(u))
    method("acos", u, math.acos(u))
    v = rng.uniform(-1e10, 1e10)
    method("atan", v, math.atan(v))
    w = rng.uniform(-700, 700)
    method("exp", w, math.exp(w), relative=True)
    b, e = 10 ** rng.uniform(-3, 3), rng.uniform(-20, 20)
    method("pow", b, b ** e, e, relative=True)

for _ in range(500):
    x = rng.uniform(-1e8, 1e8)
    method("sin", x, math.sin(x), group="sin_large", tolerance=2e-8)
    method("cos", x, math.cos(x), group="cos_large", tolerance=2e-8)

for x in [0.0, 5e-324, 1e-320, 1e-300, 1.0, 2.0, 1e300, sys.float_info.max]:
    method("sqrt", x, math.sqrt(x), group="boundary", relative=True)
for x in [-745.0, -744.0, -709.0, 0.0, 1.0, 709.0]:
    method("exp", x, math.exp(x), group="boundary", tolerance=2e-12, relative=x > -709)
for n in [0, 1, 5, 10, 20, 100, 170]:
    method("factorial", float(n), float(math.factorial(n)), group="boundary", relative=True)

scientific = [
    ("2+3*4", 14), ("(2+3)*4", 20), ("2^3^2", 512), ("-2^2", -4),
    ("(-2)^2", 4), ("2^-3", 0.125), ("5!", 120), ("0!", 1),
    ("sin(30)", 0.5), ("cos(60)", 0.5), ("tan(45)", 1),
    ("asin(1)", 90), ("acos(0)", 90), ("atan(1)", 45),
    ("pow(2,10)+sqrt(81)", 1033), ("ln(e)", 1), ("log(1000)", 3),
    ("1e3+2.5e-1", 1000.25), ("x^2+ans", 13), ("0^0", 1),
    ("1+-2", -1), ("abs(-12)", 12), ("2*(3+sqrt(16))", 14),
]
for expr, expected in scientific:
    add("scientific", f"S\tDEG\t3\t4\t{expr}", expected)
for i in range(201):
    x = -math.pi + 2 * math.pi * i / 200
    add("graph_samples", f"S\tRAD\t{x:.17g}\t0\tsin(x)", math.sin(x))

for bits in [8, 16, 32, 64]:
    mask = (1 << bits) - 1
    for _ in range(150):
        a, b = rng.randrange(mask + 1), rng.randrange(mask + 1)
        shift = rng.randrange(bits)
        for expr, expected in [
            (f"{a}+{b}", (a+b)&mask), (f"{a}-{b}", (a-b)&mask),
            (f"{a}*{b}", (a*b)&mask), (f"{a}^{b}", a^b),
            (f"{a}&{b}", a&b), (f"{a}|{b}", a|b),
            (f"~{a}", (~a)&mask), (f"{a}<<{shift}", (a<<shift)&mask),
            (f"{a}>>{shift}", a>>shift),
        ]:
            add("programmer", f"P\t{bits}\t10\t{expr}", expected, 0)
        if b:
            add("programmer", f"P\t{bits}\t10\t{a}/{b}", a//b, 0)
            add("programmer", f"P\t{bits}\t10\t{a}%{b}", a%b, 0)

bad_scientific = ["", "1/0", "sqrt(-1)", "ln(0)", "ln(-1)", "asin(2)",
    "acos(-2)", "tan(90)", "171!", "3.5!", "(-1)!", "(-2)^0.5", "0^-1",
    "unknown(2)", "2+", "(1+2", "1+2)", "1..2", "1e", "2(3)",
    "pow(2)", "pow(2,3,4)", "1e9999", "1e-9999", "exp(1000)",
    "sin(1e12)", "2;3", "1+"+"("*129+"1"+")"*129, "1"*4097]
for expr in bad_scientific:
    add("error_handling", f"S\tDEG\t0\t0\t{expr}", None)
for bits, base, expr in [(8,10,"256"),(64,10,"18446744073709551616"),
    (8,10,"1<<8"),(64,10,"1<<64"),(8,10,"1/0"),(8,10,"1%0"),
    (8,2,"102"),(8,10,"0x"),(8,10,"3.5"),(8,10,"1<<-1"),
    (8,10,"1+"),(8,10,"(1"),(8,10,"2 3"),(8,10,"0b2"),
    (7,10,"1"),(8,3,"1")]:
    add("error_handling", f"P\t{bits}\t{base}\t{expr}", None)

program = sys.argv[1]
execution = subprocess.run([program], input="\n".join(c[1] for c in cases)+"\n",
    text=True, encoding="utf-8", stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=60)
lines = execution.stdout.splitlines()
if execution.returncode or len(lines) != len(cases):
    raise SystemExit(f"Probe failed: rc={execution.returncode}, answers={len(lines)}/{len(cases)}\n{execution.stderr}")
groups = {}
failures = []
for case, answer in zip(cases, lines):
    group, query, expected, tolerance, relative = case
    g = groups.setdefault(group, {"total":0,"passed":0,"max_absolute_error":0.0,"max_relative_error":0.0,"max_scaled_error":0.0})
    g["total"] += 1
    parts = answer.split("\t")
    ok = parts[0] == "ERR" if expected is None else parts[0] == "OK"
    if ok and expected is not None:
        got = int(parts[1]) if tolerance == 0 else float(parts[1])
        err = abs(got-expected)
        rel = err / max(abs(expected), 5e-324)
        g["max_absolute_error"] = max(g["max_absolute_error"], err)
        g["max_relative_error"] = max(g["max_relative_error"], rel)
        g["max_scaled_error"] = max(g["max_scaled_error"], err/max(1.0,abs(expected)))
        if tolerance == 0:
            ok = got == expected
        elif relative:
            ok = math.isfinite(got) and (err == 0 or rel <= tolerance)
        else:
            ok = math.isfinite(got) and err <= tolerance*(1+abs(expected))
    if ok:
        g["passed"] += 1
    else:
        failures.append({"group":group,"query":query[:250],"expected":expected,"answer":answer})

result = {"seed":SEED,"reference":"Python math (standard library)",
          "test_date":"2026-12-11","total":len(cases),
          "passed":len(cases)-len(failures),"failed":len(failures),
          "groups":groups,"failures":failures}
output = Path(sys.argv[2]) if len(sys.argv)>2 else Path("reference_results.json")
output.write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding="utf-8")
summary = {**result,"failures":failures[:8]}
print(json.dumps(summary,ensure_ascii=False,indent=2))
sys.exit(bool(failures))
