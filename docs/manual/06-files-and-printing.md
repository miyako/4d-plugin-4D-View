# Files and printing

## Excel workbooks

A document is an ordinary `.xlsx` file. Excel opens it, edits it and saves it, and 4D View opens it again.

<!-- BEGIN lesson lesson9_save -->
```4d
var $file : 4D.File
$file:=tutorial_output().file("sales.xlsx")
lesson4_fill($area)
$area.save($file)
$area.range("A1").value:="Changed after saving"
$area.open($file; {trust: True})  // without trust, formulas of a file cannot call your methods
```
<!-- END lesson -->

Values, formulas, formats, borders, names, pictures, page setup and column widths are in the workbook as Excel knows them. What Excel does not know goes into a part of its own: controls, links, dynamic columns, panes. Excel keeps that part when it saves.

| After an edit in Excel | |
|:--|:--|
| Cells you did not touch | Keep links and controls |
| Cells you changed | Have what Excel wrote |
| Pictures inside cells | Come back as pictures over the cells |

Formulas that call your methods, and the few functions that Excel lacks, are written as their value.

4D View opens other people's workbooks too, with these limits:

- It reads the **active sheet** only.
- Charts, shapes, comments, links, conditional formats, data validation, frozen panes, filters, outlines and macros are left out. Tables and pivot tables come in as plain cells.
- A formula that needs another sheet, a table or a function that View does not have keeps its text and its last value. It is not calculated again. If it needs something that is not in the saved file, Excel finds the value there, and View finds the formula too.
- Encrypted files are refused.
- A workbook with macros (`.xlsm`) or a template (`.xltx`) opens without a name, so **Save** asks for one.

**Saving under the same name loses what was left out.** When a user opens such a file, a message says what is missing. Your code asks:

```4d
var $report : Object
$report:=PV Get document report(budget)  // in ViewKit: $area.report
If ($report.lost.length>0)
	ALERT($report.lost.extract("text").join("\r"))
End if
```

| Property | |
|:--|:--|
| `sheets` | The sheets of the file: `name`, and `edited` for the one you see |
| `lost` | What saving would lose. `kind` is a word for your code, such as `charts` or `sheets`; `text` is a sentence in English |
| `kept` | Empty in this version |
| `warnings` | Other remarks about the file |

After saving, `lost` is empty: the file then holds what the document holds.

## Other formats

<!-- BEGIN lesson lesson9_export -->
```4d
var $name : Text
lesson4_fill($area)
For each ($name; ["sales.csv"; "sales.pdf"; "sales.html"; "sales.png"; "sales.svg"])
	$area.save(tutorial_output().file($name))
End for each
```
<!-- END lesson -->

| Format | Open | Save | Notes |
|:--|:-:|:-:|:--|
| Excel workbook | yes | yes | Everything |
| CSV | yes | yes | UTF-8. Text that looks like a formula stays text |
| Text with tabs | yes | yes | Separators from the area's properties |
| SYLK | yes | yes | Values, formulas, simple formats |
| HTML | | yes | A table with styles |
| PDF | | yes | One page as large as the cells. For paper pages, [print to a file](#print) |
| PNG, JPEG, SVG | | yes | A picture of the cells |

Documents of 4D View 2004 are not in this list. See [Old documents](../migration/README.md#old-documents).

## Trust

A formula can call your project's methods, so a file from outside could run your code. For that reason a document that you **open from a file** is not trusted:

- formulas that call 4D show `#BLOCKED!`
- linked variables and fields, dynamic columns and controls do nothing
- event and command methods kept in the file are not installed

If the file is yours, trust it:

```4d
PV SET DOCUMENT PROPERTY(budget; pv no external call; 0)
```

or `$area.open($file; {trust: True})`. To allow a few things only, list them instead with `PV SET ALLOWED MET LIST`, `PV SET ALLOWED VAR LIST` and `PV SET ALLOWED COM LIST`.

`PV BLOB TO AREA` trusts the document, because it comes from your own data. Do not use it for a file that somebody sent.

## Print

<!-- BEGIN lesson lesson9_print -->
```4d
lesson4_fill($area)
$area.print({landscape: True; margins: 36; repeatRows: 3; grid: True; file: tutorial_output().file("printed.pdf")})
```
<!-- END lesson -->

![A printed page](images/printed.png)

Output is vectors, on paper and in PDF. Without `file`, the sheet goes to the current printer, and no dialog appears.

The page setup is part of the document. With commands:

```4d
PV SET PRINT PROPERTY(budget; pv print orientation; pv landscape orientation)
PV SET PRINT PROPERTY(budget; pv print left margin; 36)  // points
PV SET PRINT PROPERTY(budget; pv print scale; 80)
PV PRINT(budget)
```

An area on a printed form (`PRINT RECORD`, `Print form`) shows the cells that fit in it.

## Headers and footers

There are three headers and three footers: left, center, right.

```4d
PV SET HEADER(budget; pv header left; "Budget 2026")
PV SET HEADER(budget; pv footer right; "Page #p of #P")
```

| Code | Prints |
|:--|:--|
| `#p`, `#P` | Page, number of pages |
| `#d`, `#D` | Date, short and long |
| `#h`, `#H` | Time, without and with seconds |
| `#F` | Name of the area, or of the table |

## Templates

**File > Save As Template** stores the sheet beside the `Project` folder, as `<area>_.xlsx`. Every new area of that name starts with it.
