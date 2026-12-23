# The ViewKit classes

ViewKit is a component with four classes. They use the `PV` commands and add nothing to the file, so you can change one method at a time and mix both.

```4d
$area:=cs.ViewKit.Area.new(budget)  // the area on the form
$area.range("A1:D1").bold().fill("#1F6FB4").color("#FFFFFF")
```

Its source is in `Component/ViewKit`.

## Ranges

`range()` takes an address, a cell name, or numbers.

| Write | Cells |
|:--|:--|
| `range("B2")` | one cell |
| `range("A1:C10")` | a rectangle |
| `range("B:D")`, `range("2:4")` | whole columns, whole rows |
| `range("tax")` | the cell with that name |
| `range(2; 5)`, `range(2; 5; 3; 9)` | column first, then row |

Functions that change cells return the range, so calls can follow each other:

<!-- BEGIN lesson lesson3_styles -->
```4d
$area.clear()
$area.range("A1").value:="Fonts, colors and alignment"
$area.range("A1").font("Arial"; 20).bold().italic().height(30)
$area.range("A3:C3").values:=[["left"; "center"; "right"]]
$area.range("A3").align("left")
$area.range("B3").align("center")
$area.range("C3").align("right")
$area.range("A4:C4").values:=[["bold"; "italic"; "underline"]]
$area.range("A4").bold()
$area.range("B4").italic()
$area.range("C4").underline()
$area.range("A6:C12").fill("#FFFFFF"; "#EAF2FB")  // every other row
$area.range("A6").value:="A long text wraps inside its cell when you ask for it."
$area.range("A6").wrap().align("left"; "top")
$area.range("A6").height(54)
$area.range("A:C").width(150)
```
<!-- END lesson -->

![Styles](images/lesson3_styles.png)

<!-- BEGIN lesson lesson3_borders -->
```4d
$area.clear()
$area.range("B2:D5").border("all"; pv border style half; "#9AA5B1")
$area.range("B2:D5").border("frame"; pv border style 2; "#1F2933")
$area.range("B7:D7").border("bottom"; pv border style 111; "#C2334D")
$area.range("F2:F5").border(["left"; "right"]; pv border style 1; "#2E8540")
$area.range("B2:D2").values:=[["Q1"; "Q2"; "Q3"]]
$area.range("B2:D2").bold().align("center").fill("#EAF2FB")
```
<!-- END lesson -->

![Borders](images/lesson3_borders.png)

`.value` and `.values` write text as text, never as a formula. Use `.formula` for formulas. 4D hands a time to a class as a number of seconds, so write times with `.time()`.

## Errors

A call that fails adds `{code; message; command}` to `.errors`, and the next call goes on.

```4d
$area.range("A1").value:="Total"
$area.save($file)
If (Not($area.ok))
	ALERT($area.errors[0].message)
End if
```

## cs.ViewKit.Area

<!-- BEGIN viewkit Area -->
| Function | |
|:--|:--|
| `.close()` | Deletes an offscreen area. An area on a form belongs to its form. |
| `.ok` → Boolean | True when no call has failed. |
| `.clearErrors()` → cs.ViewKit.Area | Empties `.errors`. |
| `.clear()` → cs.ViewKit.Area | An empty document in place of the area's. |
| `.open($file; $options)` → cs.ViewKit.Area | Opens a workbook (.xlsx), or .csv, .txt or .slk. `$options`: `{trust: True}` lets the document call the project's methods and variables; without it a file cannot. |
| `.save($file)` → cs.ViewKit.Area | Saves in the format of the file's extension: .xlsx, .csv, .txt, .slk, .html, .pdf, .png, .jpg or .svg. |
| `.toBlob()` → 4D.Blob | The document as a workbook, to keep in a field or an attribute. |
| `.fromBlob($blob)` → cs.ViewKit.Area | Replaces the document by one from `.toBlob()`. |
| `.trusted` → Boolean | Whether formulas and links may use the project's methods and variables. False after open(). |
| `.modified` → Boolean | Whether the user or the program changed the document since it was opened or saved. |
| `.report` → Object | What the opened file held and the document does not: `{sheets; kept; lost; warnings}`. Each item of lost has a kind for code and a text. Saving under the same name would lose it. |
| `.range($left; $top; $right; $bottom)` → cs.ViewKit.Range | range(`"B2"`), range(`"A1:C10"`), range(`"Total"`) (a cell name) or range(2; 2; 3; 10). |
| `.names()` → Object | `{Total: {left; top; right; bottom}`; …} for the named cells. |
| `.selection` → Collection | The selected ranges. |
| `.fill($at; $data; $columns)` → cs.ViewKit.Range | Writes a collection or an entity selection as a table, titles first, and returns its cells. `$columns`: [`{path; title; format; width; align; total}`], or names. total: `"sum", "average", "min", "max"` or `"count"`. |
| `.print($options)` → cs.ViewKit.Area | `$options`: `{landscape; scale; margins (points); grid; headers; repeatRows; file (a PDF); copies}`. |
<!-- END viewkit -->

## cs.ViewKit.Range

<!-- BEGIN viewkit Range -->
| Function | |
|:--|:--|
| `.address` → Text | `"B2:C10"` |
| `.value` → Variant | The first cell's value: a text, number, date, time, boolean, picture or Null. A text is written as text, never as a formula. |
| `.time($time)` → cs.ViewKit.Range | The same time for every cell. |
| `.values` → Collection | The rows, each a collection of values. |
| `.column` → Collection | The first column's values, downwards. |
| `.formula` → Text | The first cell's formula, with its equals sign; `""` when it has none. Setting it copies it to every cell, with its relative references moved. |
| `.text` → Text | The first cell's value as text; a number in the cell's display format. |
| `.name($name)` → cs.ViewKit.Range | A name for the first cell, for formulas and range(). |
| `.bind($variable)` → cs.ViewKit.Range | Links the first cell with a process variable of the database. |
| `.clear($what)` → cs.ViewKit.Range | Empties the cells. `$what`: `"values", "formats", "borders"` or nothing for all. |
| `.bold($on)` → cs.ViewKit.Range | Bold, or not with False. |
| `.italic($on)` → cs.ViewKit.Range | Italic, or not with False. |
| `.underline($on)` → cs.ViewKit.Range | Underlined, or not with False. |
| `.font($name; $size)` → cs.ViewKit.Range | `$size` 0 keeps the size. |
| `.color($color; $negative)` → cs.ViewKit.Range | The text's color, see cs.ViewKit.Style.color. `$negative` is for numbers below zero. |
| `.fill($color; $even)` → cs.ViewKit.Range | The cells' background; `$even` for every other row. |
| `.align($horizontal; $vertical)` → cs.ViewKit.Range | `$horizontal`: `"left", "center", "right"` or `"default"`; `$vertical`: `"top", "center"` or `"bottom"`. |
| `.wrap($on)` → cs.ViewKit.Range | Long texts take several lines, or one with False. |
| `.format($format)` → cs.ViewKit.Range | A display format of 4D, such as `"###,##0.00"`. |
| `.border($edges; $style; $color)` → cs.ViewKit.Range | `$edges`: `"all", "frame", "inside"`, or some of [`"left"`; `"top"`; `"right"`; `"bottom"`; `"horizontal"`; `"vertical"`]. `$style` is a pv border style constant (1 when it is omitted). |
| `.width($pixels)` → cs.ViewKit.Range | Column width in pixels. |
| `.height($pixels)` → cs.ViewKit.Range | Row height in pixels. |
| `.lock($on)` → cs.ViewKit.Range | The user cannot change the cells, or can with False. |
| `.select()` → cs.ViewKit.Range | Selects the cells. |
| `.sort($column; $order)` → cs.ViewKit.Range | Sorts the rows on a column (its letters or number). `$order`: `"asc"` or `"desc"`. |
| `.toPicture()` → Picture | The cells as a picture. |
<!-- END viewkit -->

## cs.ViewKit.Style

One object for the whole project: `cs.ViewKit.Style.me`.

<!-- BEGIN viewkit Style -->
| Function | |
|:--|:--|
| `.color($color)` → Integer | A color for the PV commands (0x00RRGGBB) from `"#1F6FB4", "1F6FB4"`, a number, `{red; green; blue}` (0 to 255) or `{index}` (4D View's palette). -1 when it is none of these. |
| `.letters($column)` → Text | `"AB"` for 28. |
| `.parse($reference)` → Object | `{left; top; right; bottom}` from `"B2", "$A$1:C10", "B:D"` (columns) or `"2:4"` (rows). Null when it is no reference. |
<!-- END viewkit -->

## cs.ViewKit.Window

A spreadsheet in a window of its own.

```4d
$window:=cs.ViewKit.Window.new({title: "Budget"; left: 80; top: 80; width: 900; height: 600})
$window.area.range("A1").value:="Item"
```

The window belongs to the process that opens it, which must keep running: one with a form on screen, or a worker.

<!-- BEGIN viewkit Window -->
| Function | |
|:--|:--|
| `.close()` | Closes the window and its spreadsheet. |
<!-- END viewkit -->
