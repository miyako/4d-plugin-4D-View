#!/usr/bin/env python3
"""Renders the pictures of the manual, the brochure and the site with the plug-in's own code.

  python3 tools/render_images.py [--viewctl View/build/viewctl]

Needs the workbooks that tutorial_check writes (Samples/ViewTutorial/README.md) and pdftoppm (Poppler).
Writes docs/manual/images, docs/brochure/images/product, docs/brochure/images/art/printed.png and site/public/gallery.
The illustrations in docs/brochure/images/art and site/src/assets are generated, not drawn here, and are left alone. The lessons are the tutorial's;
the other sheets are made by tools/showcase.py."""
import argparse
import concurrent.futures
import json
import os
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

import showcase

ROOT = Path(__file__).resolve().parent.parent
CHECK = ROOT / "Samples/ViewTutorial/Output/check"
MANUAL = ROOT / "docs/manual/images"
BROCHURE = ROOT / "docs/brochure/images"
GALLERY = ROOT / "site/public/gallery"
# name: (title, caption, width, height)
LESSONS = {
    "lesson1_cells": ("A budget", "Values, formulas and a format, in ten lines of code.", 900, 300),
    "lesson2_formulas": ("Formulas", "The functions of 4D View. Excel's work too.", 900, 330),
    "lesson3_borders": ("Borders", "Fourteen line styles, on any edge.", 900, 330),
    "lesson3_formats": ("Display formats", "The formats of 4D, and Excel's.", 900, 330),
    "lesson3_styles": ("Styles", "Fonts, colors, alignment, wrapping.", 900, 400),
    "lesson4_fill": ("A table from records", "One call writes titles, rows and totals.", 900, 430),
    "lesson4_report": ("A report", "One line for each group, computed from the records.", 900, 270),
    "lesson6_controls": ("Controls in cells", "A check box, a menu and a button, tied to variables.", 900, 270),
    "lesson7_panes": ("Panes", "The titles stay when the rows below scroll.", 900, 430),
    "lesson7_viewer": ("A viewer", "No bars and no typing: a plain table.", 900, 330),
}
SCREENS = {"en-editor": ("The editor", "Menus, tools, a formula bar and the sheet."), "en-dark": ("Dark appearance", "The bars and the sheet follow the system."),
           "ja-editor": ("Japanese", "Menus, dialogs and messages, in English or Japanese."), "timesheet": ("Time sheet", "Times, sums and a weekend in gray."),
           "stock": ("Stock list", "Check boxes and choices beside the figures."), "en-format": ("Style", "Fonts, colors, alignment, formats and locks in one dialog.")}


# The same sheets for the brochure: no bars, only the cells. name: (width, height)
CLOSE = {"lesson1_cells": (480, 160), "lesson2_formulas": (480, 260), "lesson3_borders": (480, 260), "lesson3_formats": (480, 260), "lesson4_fill": (600, 360), "lesson4_report": (440, 130)}


def size(path):
    with open(path, "rb") as f:
        return struct.unpack(">II", f.read(24)[16:24])


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--viewctl", type=Path, default=ROOT / "View/build/viewctl")
    viewctl = parser.parse_args().viewctl.resolve()
    for d in (MANUAL, BROCHURE / "product", GALLERY):
        shutil.rmtree(d, ignore_errors=True)
        d.mkdir(parents=True)
    jobs = {}
    line = lambda *a: json.dumps(a[0] if len(a) == 1 else list(a), ensure_ascii=False)
    for name, (_, _, w, h) in LESSONS.items():
        jobs[name] = [line("PV OPEN DOCUMENT", str(CHECK / f"{name}.xlsx"), 0), line("PV SET DOCUMENT PROPERTY", 3, 0), line("PV GOTO CELL", 1, 1),
                      line({"snapshot": f"{name}.png", "width": w, "height": h, "scale": 2})]
    for name, (w, h) in CLOSE.items():
        jobs[f"close-{name}"] = jobs[name][:2] + showcase.bare(headers=True) + [line("PV GOTO CELL", 1, 1),
                                 line({"snapshot": f"close-{name}.png", "width": w, "height": h, "scale": 3})]
    r = subprocess.run([viewctl, "run"], input='["PV GET FORMAT LIST"]\n', capture_output=True, text=True, check=True)
    r = json.loads(r.stdout.splitlines()[0])
    jobs.update(showcase.scripts(dict(zip(r["strings"], r["formats"]))))
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)

        def run(item):
            name, lines = item
            (t / f"{name}.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
            r = subprocess.run([viewctl, "run", t / f"{name}.txt", "--root", t], capture_output=True, text=True)
            wrong = [l for l in r.stdout.splitlines() if json.loads(l).get("error")]
            if r.returncode or wrong:
                raise SystemExit(f"{name}: {r.stderr.strip()} {wrong[:3]}")
        with concurrent.futures.ThreadPoolExecutor(min(6, os.cpu_count() or 1)) as pool:
            list(pool.map(run, jobs.items()))
        subprocess.run(["pdftoppm", "-png", "-r", "110", "-f", "1", "-l", "1", "-singlefile", ROOT / "Samples/ViewTutorial/Output/printed.pdf", t / "printed"], check=True)
        for name in [*LESSONS, "printed"]:
            shutil.copy(t / f"{name}.png", MANUAL)
        shutil.copy(t / "en-editor.png", MANUAL / "editor.png")
        shutil.copy(t / "ja-editor.png", MANUAL / "editor-ja.png")
        for p in t.glob("*.png"):
            lang, _, rest = p.stem.partition("-")
            to = BROCHURE / "product" / lang / f"{rest}.png" if rest else BROCHURE / "art" / p.name
            if rest or p.stem == "printed":
                to.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy(p, to)
        index = []
        for name, (title, caption, *_) in {**SCREENS, **LESSONS}.items():
            shutil.copy(t / f"{name}.png", GALLERY)
            w, h = size(t / f"{name}.png")
            index.append({"name": name, "group": "screen" if name in SCREENS and name[2] == "-" else "sheet", "title": title, "caption": caption, "width": w, "height": h})
        (GALLERY / "gallery.json").write_text(json.dumps(index, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"{len(index)} pictures")


if __name__ == "__main__":
    main()
