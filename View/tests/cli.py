#!/usr/bin/env python3
"""Tests of viewctl from the outside: options, scripts, answers, and the files it writes, read by Python.

    tests/cli.py <viewctl>"""
import csv
import io
import json
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path

TOOL = sys.argv[1]
failed = 0
X = "{http://schemas.openxmlformats.org/spreadsheetml/2006/main}"


def run(*args, data=None):
    r = subprocess.run([TOOL, *map(str, args)], input=data, capture_output=True, timeout=60)
    return r.returncode, r.stdout, r.stderr.decode("utf-8", "replace")


def check(ok, what):
    global failed
    if not ok:
        failed += 1
        print("FAIL", what)


def script(*steps):
    return "\n".join(json.dumps(s, ensure_ascii=False) for s in steps).encode()


with tempfile.TemporaryDirectory(prefix="viewctl 試験 ") as folder:
    folder = Path(folder)
    check(run("--help")[0] == 0 and b"viewctl convert" in run("--help")[1], "help")
    check(re.match(rb"viewctl \d+\.\d+\.\d+\n", run("version")[1]), "version")
    for wrong in ([], ["nothing"], ["convert", "a"], ["convert", "a.xlsx", "b.zip"], ["info", "--range", "A1", "x"], ["convert", "a.xlsx", "b.pdf", "--range"]):
        code, out, error = run(*wrong)
        check(code in (2, 4) and not out and error.startswith("viewctl: "), f"usage {wrong}: {code}")
    check(run("info", folder / "none.xlsx")[0] == 4, "no file")

    book = folder / "表.xlsx"
    code, out, error = run("run", "--root", folder, data=script(
        {"variables": {"rate": 0.1}, "arrays": {"names": ["a", "b", "c"]}},
        ["PV SET CELL TEXT VALUE", 1, 1, "品名 <&> \"q\""], ["PV SET CELL NUM VALUE", 2, 1, 12.5], ["PV SET CELL DATE VALUE", 3, 1, {"date": "2024-02-29"}],
        ["PV SET CELL TIME VALUE", 4, 1, {"time": "01:02:03"}], ["PV SET CELL BOOLEAN VALUE", 5, 1, 1], ["PV SET CELL FORMULA", 2, 2, "=Sum(B1:B1)*2"],
        ["PV SET CELL FORMULA", 2, 3, "=rate*10"], ["PV SET CELL TEXT VALUE", 1, 2, "=1+1"], ["PV ARRAY TO CELLS", 1, 6, 1, 1, ["x", "y"]],
        ["PV SET CELL PROPERTY", 1, 1, 22, 1], ["PV Get cell num value", 2, 2], ["PV Get cell num value", 2, 3], ["PV GET CURRENT CELL"], ["PV Get cell date value", 3, 1],
        ["PV SAVE DOCUMENT", book.name, 0, 1, 0]))
    answers = [json.loads(line) for line in out.splitlines()]
    check(code == 0 and all(a["error"] == 0 for a in answers), "script " + error)
    by = {a["command"]: a for a in answers}
    check([a["result"] for a in answers if a["command"] == "PV Get cell num value"] == [25, 1], "formula and variable")
    check(by["PV GET CURRENT CELL"]["column"] == 1 and by["PV Get cell date value"]["result"] == "2024-02-29", "answers")
    code, out, error = run("run", data=script(["PV GOTO CELL", 0, 0]))
    check(code == 1 and json.loads(out)["error"] == 60 and "line 1" in error, "a command's error")
    for bad in (b"[", b'["PV NOTHING"]', b'["PV GOTO CELL", 1]', b'["PV GOTO CELL", "a", 1]', b'["PV GOTO CELL", 1, 1, 1]'):
        check(run("run", data=bad)[0] == 3, f"script {bad}")

    # The workbook, as other programs see it
    with zipfile.ZipFile(book) as z:
        check(z.testzip() is None, "zip")
        for name in z.namelist():
            if name.endswith((".xml", ".rels")):
                ET.fromstring(z.read(name))
        sheet = ET.fromstring(z.read("xl/worksheets/sheet1.xml"))
        cells = {c.get("r"): c for c in sheet.iter(X + "c")}
        check(cells["B2"].findtext(X + "f") == "SUM(B1:B1)*2" and cells["B2"].findtext(X + "v") == "25", "formula for Excel")
        check(cells["B3"].find(X + "f") is None, "a formula that needs 4D is a value")
        check(cells["A2"].find(X + "f") is None, "a text that starts with = stays a text")
        check(cells["C1"].findtext(X + "v") == "45351", "date")
        check(cells["E1"].get("t") == "b", "boolean")
        types = z.read("[Content_Types].xml").decode()
        check(all(n in types for n in ("worksheet+xml", "styles+xml")), "content types")

    info = json.loads(run("info", book)[1])
    check(info["cells"] == 10 and info["formulas"] == 2 and info["used"] == "F3", f"info {info}")
    code, out, _ = run("validate", book, folder / "none.xlsx")
    check(code == 4 and [json.loads(line)["valid"] for line in out.splitlines()] == [True, False], "validate")
    (folder / "bad.xlsx").write_bytes(book.read_bytes()[:500])
    check(run("validate", folder / "bad.xlsx")[0] == 3, "a damaged file")

    for extension, start in {"csv": b"", "txt": b"", "slk": b"ID;P", "html": b"<!DOCTYPE html>", "pdf": b"%PDF-", "png": b"\x89PNG", "jpg": b"\xff\xd8", "svg": b"<"}.items():
        target = folder / f"out.{extension}"
        code, _, error = run("convert", book, target)
        check(code == 0 and target.read_bytes().startswith(start) and target.stat().st_size > 5, f"convert {extension} {error}")
    rows = list(csv.reader(io.StringIO((folder / "out.csv").read_text(encoding="utf-8-sig"))))
    check(rows[0][0] == '品名 <&> "q"' and rows[0][1] == "12.5" and rows[0][5] == "x", f"CSV {rows[0]}")
    ET.fromstring((folder / "out.svg").read_bytes())
    width = lambda p: int.from_bytes(p.read_bytes()[16:20], "big")
    run("convert", book, folder / "one.png", "--range", "A1:B2", "--scale", 1)
    run("convert", book, folder / "three.png", "--range", "A1:B2", "--scale", 3)
    check(width(folder / "one.png") * 3 == width(folder / "three.png") and width(folder / "one.png") in range(216, 220), "range and scale")
    check(run("convert", book, folder / "print.pdf", "--print")[0] == 0 and (folder / "print.pdf").read_bytes().startswith(b"%PDF-"), "print")
    check(run("convert", book, folder / "a.pdf", "--range", "1A")[0] == 2, "a wrong range")
    # CSV in and out again; what looks like a formula is a text
    code, out, _ = run("convert", folder / "out.csv", "-" if False else folder / "again.csv")
    check((folder / "again.csv").read_bytes() == (folder / "out.csv").read_bytes(), "CSV is stable")

    code, out, error = run("run", "--root", folder, data=script(["PV SET CELL TEXT VALUE", 1, 1, "Shot"], {"snapshot": "s.png", "width": 400, "height": 300, "scale": 1, "dark": True, "language": "ja", "do": [{"click": "B2"}, {"type": "12"}]}))
    if "without the editor" not in error:
        check(code == 0 and width(folder / "s.png") == 400, "snapshot " + error)

print("cli: ok" if not failed else f"cli: {failed} failed")
sys.exit(1 if failed else 0)
