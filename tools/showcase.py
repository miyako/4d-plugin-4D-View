"""The showcase sheets for tools/render_images.py, as scripts for viewctl run. Nothing else draws them."""
import json
import math
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
K = {n: int(v) for v, n in re.findall(r'd4:value="([^"]+):L"[^>]*><source>([^<]+)</source>', (ROOT / "View/constants.xlf").read_text(encoding="utf-8"))}
NAVY, BLUE, PALE, SAND, RED, GREEN, GRAY, WHITE = 0x1B2A4A, 0x1F6FB4, 0xEAF2FB, 0xFFF3D6, 0xC2334D, 0x2E8540, 0x5B6673, 0xFFFFFF


class Sheet:
    def __init__(self, **data):
        self.lines = [data] if data else []

    def call(self, name, *args):
        self.lines.append([name, *[K[a] if isinstance(a, str) and a in K else a for a in args]])
        return self

    def rows(self, column, row, rows):
        for y, r in enumerate(rows, row):
            for x, v in enumerate(r, column):
                if v is None:
                    continue
                kind = ("FORMULA" if v.startswith("=") else "TEXT VALUE") if isinstance(v, str) else "DATE VALUE" if isinstance(v, dict) and "date" in v else "TIME VALUE" if isinstance(v, dict) else "NUM VALUE"
                self.call(f"PV SET CELL {kind}", x, y, v)
        return self

    def style(self, l, t, r, b, **p):
        for k, v in p.items():
            names = {"bold": ["text bold"], "italic": ["text italic"], "size": ["text size"], "align": ["hor alignment"], "valign": ["vert alignment"], "wrap": ["automatic word wrap"], "date": ["format date time"],
                     "color": ["color text odd", "color text even", "color zero odd", "color zero even", "color minus odd", "color minus even"], "minus": ["color minus odd", "color minus even"],
                     "fill": ["color back odd", "color back even"], "stripe": ["color back even"]}.get(k)
            if k == "format":
                self.call("PV Add format", v)
                self.lines.append(("format", (l, t, r, b), v))
                continue
            for n in names:
                self.call("PV SET RANGE PROPERTY", l, t, r, b, f"pv style {n}", v)
        return self

    def border(self, l, t, r, b, edge, style, color):
        return self.call("PV SET BORDER STYLE", 63, 0, 0).call("PV SET BORDER STYLE", edge, style, color).call("PV SET RANGE BORDER", l, t, r, b)

    def widths(self, *w):
        for i, v in enumerate(w, 1):
            self.call("PV SET COLUMNS WIDTH", i, i, v)
        return self

    def script(self, name, formats, **snapshot):
        out, known = [], dict(formats)                        # a new format gets the next number
        for l in self.lines:
            if isinstance(l, list) and l[0] == "PV Add format" and l[1] not in known:
                known[l[1]] = max(known.values()) + 1
            if isinstance(l, tuple):
                l = ["PV SET RANGE PROPERTY", *l[1], K["pv style format num"], known[l[2]]]
            out.append(json.dumps(l, ensure_ascii=False))
        out.append(json.dumps({"snapshot": f"{name}.png", "scale": 2, **snapshot}, ensure_ascii=False))
        return out


def budget(ja=False):
    t = (["年間予算 2026", "単位: 千円", "部門", "第1四半期", "第2四半期", "第3四半期", "第4四半期", "合計", "前年比", "合計", ["営業", "開発", "サポート", "マーケティング", "総務"]] if ja else
         ["Budget 2026", "in thousands", "Department", "Q1", "Q2", "Q3", "Q4", "Total", "Change", "Total", ["Sales", "Development", "Support", "Marketing", "Administration"]])
    n = [(420, 455.5, 470, 512, 1702), (610, 640, 655.5, 690, 2480), (215, 210, 224, 231.5, 905), (180, 260, 175, 310, 860), (142.5, 140, 139, 141, 575)]
    s = Sheet().rows(1, 1, [[t[0]], [t[1]], [], t[2:9]])
    s.rows(1, 5, [[d, *v[:4], f"=Sum(B{y}:E{y})", f"=(F{y}-{v[4]})/{v[4]}*100"] for y, (d, v) in enumerate(zip(t[10], n), 5)])
    s.rows(1, 10, [[t[9], *[f"=Sum({c}5:{c}9)" for c in "BCDEF"]]]).widths(170, 100, 100, 100, 100, 110, 100)
    font = 20 if not ja else 19
    s.style(1, 1, 1, 1, size=font, bold=1, color=NAVY).style(1, 2, 1, 2, italic=1, color=GRAY).style(1, 4, 7, 4, bold=1, fill=BLUE, color=WHITE).style(2, 4, 7, 4, align=3)
    s.style(1, 5, 7, 9, stripe=PALE).style(2, 5, 6, 10, format="###,##0.0").style(7, 5, 7, 9, format="[x]+0.0;-0.0", color=GREEN, minus=RED).style(1, 10, 7, 10, bold=1)
    s.border(1, 10, 7, 10, 2, 2, NAVY).call("PV SET ROWS HEIGHT", 1, 1, 34).call("PV SET ROWS HEIGHT", 4, 10, 24).style(1, 4, 7, 10, valign=2)
    return s.call("PV SET CELL NAME", 6, 10, "total", 1).call("PV GOTO CELL", 6, 10)


def timesheet():
    days = [("Mon", 2, "08:30", "12:00", "13:00", "17:30"), ("Tue", 3, "08:45", "12:15", "13:00", "18:00"), ("Wed", 4, "09:00", "12:00", "12:45", "17:15"), ("Thu", 5, "08:30", "12:30", "13:15", "17:45"), ("Fri", 6, "08:00", "12:00", "12:30", "15:00")]
    s = Sheet().rows(1, 1, [["Time sheet"], ["Week 10, March 2026"], [], ["Day", "Date", "In", "Out", "In", "Out", "Hours"]])
    s.rows(1, 5, [[d, {"date": f"2026-03-{n:02}"}, *[{"time": t + ":00"} for t in v], f"=(D{y}-C{y})+(F{y}-E{y})"] for y, (d, n, *v) in enumerate(days, 5)])
    s.rows(1, 10, [["Sat", {"date": "2026-03-07"}], ["Sun", {"date": "2026-03-08"}], ["Total", None, None, None, None, None, "=Sum(G5:G9)"]])
    s.widths(80, 100, 90, 90, 90, 90, 100).style(1, 1, 1, 1, size=20, bold=1, color=NAVY).style(1, 2, 1, 2, color=GRAY)
    s.style(1, 4, 7, 4, bold=1, fill=GREEN, color=WHITE, align=2).style(3, 5, 7, 12, date=18, align=2).style(1, 10, 7, 11, fill=0xECECF1, color=GRAY).style(7, 5, 7, 12, bold=1)
    s.border(1, 4, 7, 11, 63, 14, 0x9AA5B1).border(1, 12, 7, 12, 2, 2, NAVY).call("PV SET ROWS HEIGHT", 1, 1, 34).call("PV SET ROWS HEIGHT", 4, 12, 24).style(1, 4, 7, 12, valign=2)
    return s.call("PV GOTO CELL", 7, 12)


def stock():
    rows = [("Desk", 34, 20, 349), ("Chair", 12, 40, 129.9), ("Lamp", 85, 30, 42.5), ("Shelf", 7, 15, 89), ("Cabinet", 22, 10, 215)]
    s = Sheet(variables={**{f"order{i}": v for i, v in enumerate((0, 1, 0, 1, 0), 1)}}, arrays={"places": ["Tokyo", "Osaka", "Paris"]})
    s.rows(1, 1, [["Stock list"], [], ["Article", "In stock", "Minimum", "Price", "Value", "State", "Order"]])
    s.rows(1, 4, [[n, q, m, p, f"=B{y}*D{y}", f'=If(B{y}<C{y};"low";"fine")'] for y, (n, q, m, p) in enumerate(rows, 4)])
    s.rows(1, 9, [["Total", None, None, None, "=Sum(E4:E8)"]]).widths(140, 90, 90, 100, 120, 90, 120)
    s.style(1, 1, 1, 1, size=20, bold=1, color=NAVY).style(1, 3, 7, 3, bold=1, fill=NAVY, color=WHITE).style(2, 3, 5, 3, align=3).style(4, 4, 5, 9, format="###,##0.00").style(1, 4, 7, 8, stripe=PALE)
    s.style(6, 4, 6, 8, align=2, color=GREEN).style(6, 5, 6, 5, color=RED, bold=1).style(6, 7, 6, 7, color=RED, bold=1).style(1, 9, 7, 9, bold=1).border(1, 9, 7, 9, 2, 2, NAVY)
    for i in range(1, 6):
        s.call("PV SET CELL CONTROL", 7, 3 + i, "pv control check box", f"order{i}", "", "Order")
    return s.call("PV SET ROWS HEIGHT", 1, 1, 34).call("PV SET ROWS HEIGHT", 3, 9, 25).style(1, 3, 7, 9, valign=2).call("PV GOTO CELL", 5, 9)


def mix(a, b, t):
    return sum(round((a >> k & 255) * (1 - t) + (b >> k & 255) * t) << k for k in (16, 8, 0))


def bare(headers=False):
    """An area without bars, as lines for viewctl."""
    names = ["menu bar", "standard toolbar", "numbers toolbar", "style toolbar", "borders toolbar", "formula toolbar", "hor scrollbar", "vert scrollbar"]
    names += [] if headers else ["column headers", "row headers", "hor grid", "vert grid"]
    return [json.dumps(["PV SET AREA PROPERTY", K[f"pv show {n}"], 0]) for n in names]


def art(columns, rows, size, formula):
    """A heat map without bars or grid: each cell a number, each number a color."""
    s = Sheet()
    s.lines += [json.loads(l) for l in bare()]
    s.call("PV SET COLUMNS WIDTH", 1, columns, size[0]).call("PV SET ROWS HEIGHT", 1, rows, size[1])
    stops = (0x14203A, NAVY, 0x1F5F8B, 0x0EA5A4, 0xF2B84B, 0xEF6F51)
    for y in range(1, rows + 1):
        for x in range(1, columns + 1):
            v = max(0.0, min(0.999, formula(x / columns, y / rows)))
            k = v * (len(stops) - 1)
            c = mix(stops[int(k)], stops[int(k) + 1], k - int(k))
            s.call("PV SET CELL NUM VALUE", x, y, round(v * 100, 1)).style(x, y, x, y, fill=c, color=mix(c, WHITE, 0.32))
    return s.style(1, 1, columns, rows, align=2, valign=2, size=10).call("PV GOTO CELL", columns + 5, rows + 5).call("PV SELECT ALL", 1)


def scripts(formats):
    """{name: lines}. formats are those of a new document, with their numbers."""
    full = {"width": 1000, "height": 520}
    wave = lambda x, y: 0.10 + 0.95 * math.exp(-((x - 0.80 - 0.10 * math.sin(6 * y)) ** 2) / 0.05) * (0.55 + 0.45 * math.sin(5.5 * y + 2.2 * x + 0.6))
    hill = lambda x, y: 0.12 + 0.85 * x ** 1.4 * (0.5 + 0.5 * math.sin(7 * x + 3.2 * y))
    ripple = lambda x, y: 0.1 + 0.8 * x * (0.5 + 0.5 * math.cos(16 * math.hypot(x - 0.85, (y - 0.4) * 0.5)))
    out = {"cover": art(17, 44, (50, 27), wave).script("cover", formats, width=842, height=1184), "hills": art(24, 14, (50, 27), hill).script("hills", formats, width=1190, height=374),
           "ripples": art(24, 14, (50, 27), ripple).script("ripples", formats, width=1190, height=374)}
    for l in ("en", "ja"):
        b = lambda: budget(l == "ja")
        out[f"{l}-editor"] = b().script(f"{l}-editor", formats, language=l, **full)
        out[f"{l}-dark"] = b().script(f"{l}-dark", formats, language=l, dark=True, **full)
        out[f"{l}-format"] = b().call("PV SELECT RANGE", 2, 5, 6, 9, 0).script(f"{l}-format", formats, language=l, do=[{"dialog": 187}], **full)
        out[f"{l}-menu"] = b().script(f"{l}-menu", formats, language=l, do=[{"at": [165, 12] if l == "en" else [231, 12]}], **full)
    out["timesheet"] = timesheet().script("timesheet", formats, width=900, height=460)
    close = stock()
    close.lines += [json.loads(l) for l in bare(headers=True)]
    out["close-stock"] = close.script("close-stock", formats, width=800, height=262)
    out["stock"] = stock().script("stock", formats, width=960, height=420)
    return out
