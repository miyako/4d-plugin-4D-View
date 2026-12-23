# Migrating from 4D View 2004

This guide is for projects that used the 4D View plug-in of 4D 2004 and now run, or will run, in 4D 21 LTS or later.

**In short:** your `PV` code runs as it is. Documents saved by the old plug-in do not open, so export them from the old 4D first. A few things behave differently, and this page lists them all.

1. [What stays the same](#what-stays-the-same)
2. [Before you leave the old 4D](#before-you-leave-the-old-4d)
3. [Install](#install)
4. [Old documents](#old-documents)
5. [What works differently](#what-works-differently)
6. [External windows](#external-windows)
7. [Moving to the classes](#moving-to-the-classes)
8. [New things worth using](#new-things-worth-using)
9. [Checklist](#checklist)
10. [Questions](#questions)

## What stays the same

- All 170 commands, with their names, parameters, constants and codes. [Compatibility](../compatibility.md) lists each one.
- The area type `%PVArea`. Form areas keep working, with their object and variable names.
- Fields that load and save by themselves: an area `Budget` still uses the field `Budget_`.
- The language of formulas: `=Sum(A1:A10)`, semicolons, 4D's own methods, variables and fields in a cell.
- The numbers of menu commands, events and errors.

## Before you leave the old 4D

The old plug-in reads old documents. This one does not, so do the work while the old 4D still runs.

1. Find where documents are kept: `.4PV` files, templates, BLOB fields, and fields whose names end in `_`.
2. Export them with [the methods below](#old-documents).
3. Keep a printed or PDF copy of a few important sheets, to compare.
4. Keep the old data file.

## Install

1. Convert the project to 4D 21 as usual.
2. Remove the old 4D View from `Plugins` and copy `View.bundle` there. Copy `ViewKit.4dbase` to `Components` if you want the classes.
3. Open the project and compile it.

## Old documents

The format of the old files was never published, so this plug-in cannot read them. `PV OPEN DOCUMENT` and `PV BLOB TO AREA` answer error 1003 for one.

### Move them with two methods

The first runs in the **old** 4D and writes a sheet as a text file. The second runs in 4D 21 and builds it again.

What comes across: texts, numbers, dates, times and booleans, formulas, cell names, display formats, fonts, colors, alignment, locked cells, and the sizes of rows and columns.

What does not:

| Lost | Instead |
|:--|:--|
| Borders | The old commands cannot read them. Draw them again |
| Pictures | Place them again |
| Links to variables and fields, controls | Their value comes across. Link them again in code |
| Dynamic columns | Your code adds them, as before |
| Style sheets | The cells keep their look, without the sheet's name |
| Print settings, headers and footers, panes | Set them again |

**In the old 4D:** open or load the document in an area, then call `view_export(area;path;last column;last row)`.

<!-- BEGIN sample view_export -->
```4d
// view_export (area; path; last column; last row)   For the old 4D: uses only what 4D 2004 has.
C_LONGINT($1; $3; $4; $area; $columns; $rows)
C_TEXT($2; $path)
$area:=$1
$path:=$2
$columns:=$3
$rows:=$4
C_LONGINT($c; $r; $i; $k; $type; $v)
C_TEXT($line; $t; $tab)
C_DATE($d)
C_TIME($h; $file)
ARRAY LONGINT($fonts; 0)
ARRAY TEXT($fontNames; 0)
ARRAY LONGINT($formats; 0)
ARRAY TEXT($formatTexts; 0)
ARRAY LONGINT($p; 19)  // the properties, in the order view_import expects
$p{1}:=pv style format num
$p{2}:=pv style text font
$p{3}:=pv style format date time
$p{4}:=pv style color back even
$p{5}:=pv style color back odd
$p{6}:=pv style color text even
$p{7}:=pv style color text odd
$p{8}:=pv style color minus even
$p{9}:=pv style color minus odd
$p{10}:=pv style text size
$p{11}:=pv style text bold
$p{12}:=pv style text italic
$p{13}:=pv style text underline
$p{14}:=pv style hor alignment
$p{15}:=pv style vert alignment
$p{16}:=pv style rotation
$p{17}:=pv style automatic word wrap
$p{18}:=pv style locked
$p{19}:=pv style hidden
$tab:=Char(9)
$file:=Create document($path)
PV GET FONT LIST($area; $fonts; $fontNames)
PV GET FORMAT LIST($area; $formats; $formatTexts)
For ($i; 1; Size of array($fonts))
	SEND PACKET($file; "font"+$tab+String($fonts{$i})+$tab+$fontNames{$i}+Char(13))
End for
For ($i; 1; Size of array($formats))
	SEND PACKET($file; "format"+$tab+String($formats{$i})+$tab+$formatTexts{$i}+Char(13))
End for
For ($c; 1; $columns)
	SEND PACKET($file; "width"+$tab+String($c)+$tab+String(PV Get column width($area; $c))+Char(13))
End for
For ($r; 1; $rows)
	SEND PACKET($file; "height"+$tab+String($r)+$tab+String(PV Get row height($area; $r))+Char(13))
	For ($c; 1; $columns)
		$type:=PV Get cell value type($area; $c; $r)
		$t:=""
		Case of
			: ($type=pv value type numeric)
				$t:=String(PV Get cell num value($area; $c; $r))
			: ($type=pv value type string)
				$t:=PV Get cell text value($area; $c; $r)
			: ($type=pv value type boolean)
				$t:=String(PV Get cell boolean value($area; $c; $r))
			: (($type=pv value type date) | ($type=pv value type time) | ($type=pv value type date time))
				$d:=!00/00/00!
				$h:=?00:00:00?
				If ($type=pv value type time)
					$h:=PV Get cell time value($area; $c; $r)
				Else
					PV GET CELL DATE TIME VALUE($area; $c; $r; $d; $h)
				End if
				$v:=$h+0
				$t:=String(Year of($d))+"-"+String(Month of($d))+"-"+String(Day of($d))+"-"+String($v)
		End case
		$line:="cell"+$tab+String($c)+$tab+String($r)+$tab+String($type)
		For ($k; 1; 3)  // the value, the formula, the name
			If ($k=2)
				$t:=PV Get cell formula($area; $c; $r)
			End if
			If ($k=3)
				$t:=PV Get cell name($area; $c; $r)
			End if
			$t:=Replace string($t; $tab; " ")
			$t:=Replace string($t; Char(13); "¶")
			$line:=$line+$tab+$t
		End for
		For ($k; 1; Size of array($p))
			$line:=$line+$tab+String(PV Get cell property($area; $c; $r; $p{$k}))
		End for
		SEND PACKET($file; $line+Char(13))
	End for
End for
CLOSE DOCUMENT($file)
```
<!-- END sample -->

**In 4D 21:**

<!-- BEGIN sample view_import -->
```4d
// Rebuilds a sheet from the file of view_export. $encoding: "macintosh" or "windows-1252"
// for a file written by 4D 2004, "UTF-8" for one written by a later version.
#DECLARE($area : Integer; $file : 4D.File; $encoding : Text)
var $line; $t : Text
var $f; $d; $p; $formulas : Collection
var $fonts; $formats : Object
var $c; $r; $k; $v : Integer
var $day : Date
$p:=[pv style format num; pv style text font; pv style format date time; pv style color back even; pv style color back odd; pv style color text even; pv style color text odd; pv style color minus even; pv style color minus odd; pv style text size; pv style text bold; pv style text italic; pv style text underline; pv style hor alignment; pv style vert alignment; pv style rotation; pv style automatic word wrap; pv style locked; pv style hidden]
$fonts:={}
$formats:={}
$formulas:=[]
For each ($line; Split string($file.getText($encoding; Document with CR); Char(Carriage return); sk ignore empty strings))
	$f:=Split string($line; Char(Tab))
	$c:=Num($f[1])
	Case of
		: ($f[0]="font")
			$fonts["n"+$f[1]]:=$f[2]
		: ($f[0]="format")
			$formats["n"+$f[1]]:=$f[2]
		: ($f[0]="width")
			PV SET COLUMNS WIDTH($area; $c; $c; Num($f[2]))
		: ($f[0]="height")
			PV SET ROWS HEIGHT($area; $c; $c; Num($f[2]))
		: ($f[0]="cell")
			$r:=Num($f[2])
			$t:=Replace string($f[4]; "¶"; Char(Carriage return))
			Case of
				: ($f[5]#"")  // when all cells and names are there
					$formulas.push({column: $c; row: $r; formula: Replace string($f[5]; "¶"; Char(Carriage return))})
				: (Num($f[3])=pv value type numeric)
					PV SET CELL NUM VALUE($area; $c; $r; Num(Replace string($t; ","; "."); "."))
				: (Num($f[3])=pv value type string)
					PV SET CELL TEXT VALUE($area; $c; $r; $t)
				: (Num($f[3])=pv value type boolean)
					PV SET CELL BOOLEAN VALUE($area; $c; $r; Num($t))
				: (Num($f[3])=pv value type date) | (Num($f[3])=pv value type time) | (Num($f[3])=pv value type date time)
					$d:=Split string($t; "-")
					$day:=Add to date(!00-00-00!; Num($d[0]); Num($d[1]); Num($d[2]))
					Case of
						: (Num($f[3])=pv value type time)
							PV SET CELL TIME VALUE($area; $c; $r; Time(Num($d[3])))
						: (Num($f[3])=pv value type date)
							PV SET CELL DATE VALUE($area; $c; $r; $day)
						Else
							PV SET CELL DATE TIME VALUE($area; $c; $r; $day; Time(Num($d[3])))
					End case
			End case
			If ($f[6]#"")
				PV SET CELL NAME($area; $c; $r; $f[6]; 1)
			End if
			For ($k; 0; $p.length-1)
				$v:=Num($f[7+$k])
				Case of
					: ($k=0)
						$v:=($formats["n"+$f[7]]=Null) ? 0 : PV Add format($area; $formats["n"+$f[7]])
					: ($k=1)
						$v:=PV Add font($area; String($fonts["n"+$f[8]]))
				End case
				If ($v#PV Get cell property($area; $c; $r; $p[$k]))
					PV SET CELL PROPERTY($area; $c; $r; $p[$k]; $v)
				End if
			End for
	End case
End for each
var $formula : Object
For each ($formula; $formulas)
	PV SET CELL FORMULA($area; $formula.column; $formula.row; $formula.formula)
End for each
```
<!-- END sample -->

```4d
$area:=PV New offscreen area
view_import($area; File("/DATA/budget.txt"); "macintosh")
PV SAVE DOCUMENT($area; File("/DATA/budget.xlsx").platformPath; 0; 1; 0)
PV DELETE OFFSCREEN AREA($area)
```

These two methods are tested together in 4D 21: a sheet with every kind of value comes back the same. `view_export` uses only commands of 4D 2004, but **it has not been run in 4D 2004 itself**. Do not take it to 4D 21: the compiler there wants other declarations. Try it on a copy, with one sheet, and compare.

### With 4D View Pro

4D View Pro has a command for old documents, `VP Convert from 4D View`. If you have a licence, you can load the result in a 4D View Pro area, export it as an Excel workbook, and open that here. We have not tried this route. Formulas that call your methods may need work.

### Templates

An old template is a document too. Export it, build it in 4D 21, and save it with **File > Save as Template**.

## What works differently

### You will notice

| In 2004 | Now |
|:--|:--|
| Files are binary | Files are Excel workbooks. A private part keeps what Excel does not know |
| Dialogs are windows, and the code waits | Dialogs open inside the area, and `PV EXECUTE COMMAND` returns at once |
| The Quick Report window | A Report dialog |
| Toolbars can be moved | They can be hidden, not moved |
| `PV Create picture` gives a PICT | A PNG at twice the resolution |
| Printing to an EPS file | Error 4. Use a PDF |
| Any document can call your methods | One opened from disk cannot, until you allow it. See [Trust](../manual/06-files-and-printing.md) |
| Paper size can be set | It is read-only: the system's page setup decides |

### You may notice

- The event for a changed value follows only the user, not your code. When many cells change at once, it comes **once**, with column 0 and row 0.
- **Fill down** and **Fill right** send that event too.
- `True` from that event takes back the whole operation, not one cell.
- Arrays, fields and reports that do not fit the sheet give error 5, and nothing is written.
- A number too wide for its column shows `###` when it has a format.
- Offscreen areas belong to the database, not to the process. One that you forget stays in memory.
- Undo also writes the old value back to a linked variable, array or field. If it was changed elsewhere since, or the table has no primary key, nothing is undone: error 1015. Old converted tables often have no primary key, so add one.
- An error in an area on screen shows an alert, unless you installed a method with `PV ON ERROR`.
- An area smaller than 110 × 56 points shows a button.
- Plug-in areas on printed forms need `SET PRINT OPTION(Legacy printing layer option; 1)` on Windows.

### Where the 2004 manual leaves a question open

| About | This plug-in |
|:--|:--|
| Order of operators | `*`, `/`, `^` and `&` have one rank, from left to right |
| `PV SET CELL STRING VALUE` with a leading `=` | Makes a formula. `PV SET CELL TEXT VALUE` does not |
| `conversion` in `PV ARRAY TO CELLS` and in the field commands | As documented, and so opposite |
| Two constants called `pv style color minus odd` | One is now `pv style color minus even` |
| `!00-00-00!` | Empties the cell |

[The decisions](../../contracts/compatibility-decisions.md) list them all.

## External windows

`Open external window` is no longer a command of 4D. It becomes `_O_Open external window` when you convert, and gives error 33. This is the one place where old code must change.

Before:

```4d
C_LONGINT(vView)
vView:=Open external window(50;50;850;650;8;"Budget";"_4D View")
PV OPEN DOCUMENT(vView;"budget.4PV";0)
```

After:

```4d
vWindow:=cs.ViewKit.Window.new({title: "Budget"; left: 50; top: 50; width: 800; height: 600})
vWindow.area.open(File("/DATA/budget.xlsx"))
```

`vWindow.area.ref` is the area reference for your other `PV` commands. The process must keep running while the window is open.

## Moving to the classes

You do not have to. If you like, change one method at a time: both work on the same area.

Commands:

<!-- BEGIN lesson lesson1_commands -->
```4d
// The same with the commands of 4D View. Code written for the 2004 plug-in looks like this.
var $ref; $row; $format : Integer
$ref:=$area.ref
PV EXECUTE COMMAND($ref; pv cmd file new)
PV SET CELL TEXT VALUE($ref; 1; 1; "Budget")  // column first, then row
PV SET CELL TEXT VALUE($ref; 1; 3; "Travel")
PV SET CELL NUM VALUE($ref; 2; 3; 1200)
PV SET CELL NUM VALUE($ref; 3; 3; 860.5)
PV SET CELL FORMULA($ref; 4; 3; "=B3-C3")
PV SET RANGE PROPERTY($ref; 1; 1; 1; 1; pv style text bold; pv value on)
PV SET RANGE PROPERTY($ref; 1; 1; 1; 1; pv style text size; 18)
$format:=PV Add format($ref; "###,##0.00")
PV SET RANGE PROPERTY($ref; 2; 3; 4; 3; pv style format num; $format)
```
<!-- END lesson -->

Classes:

<!-- BEGIN lesson lesson1_cells -->
```4d
// range() takes an address, a name, or column and row numbers.
$area.clear()
$area.range("A1").value:="Budget"
$area.range("A3:D3").values:=[["Item"; "Plan"; "Spent"; "Left"]]
$area.range("A4:C6").values:=[["Travel"; 1200; 860.5]; ["Hardware"; 3000; 3140]; ["Training"; 800; 0]]
$area.range("D4:D6").formula:="=B4-C4"  // the cells below get =B5-C5 and =B6-C6
$area.range("A1").font("Arial"; 18).bold().height(28)
$area.range("A3:D3").bold().fill("#1F6FB4").color("#FFFFFF")
$area.range("B4:D6").format("###,##0.00;-###,##0.00").color("#202020"; "#C2334D")
```
<!-- END lesson -->

| Commands | Classes |
|:--|:--|
| `PV New offscreen area`, `PV DELETE OFFSCREEN AREA` | `cs.ViewKit.Area.new()`, `.close()` |
| Column 2, row 5 | `.range("B5")`, or `.range(2; 5)` |
| `PV SET CELL TEXT VALUE`, `PV SET CELL NUM VALUE`, … | `.value:=` |
| `PV ARRAY TO CELLS`, `PV FIELDS LIST TO CELLS` | `.values:=`, `area.fill()` |
| `PV SET CELL FORMULA` in a loop | `.formula:=` on the whole range |
| `PV SET RANGE PROPERTY` | `.bold()`, `.color()`, `.fill()`, `.align()`, … |
| `PV Add format`, then the property | `.format("###,##0.00")` |
| `PV SET BORDER STYLE`, `PV SET RANGE BORDER` | `.border("frame"; 2; "#1F2933")` |
| `PV GET LAST ERROR` after each command | `.errors` at the end |

See [The ViewKit classes](../manual/07-viewkit.md).

## New things worth using

- **Excel workbooks** in and out, with formulas, formats, borders and pictures.
- **PDF, PNG, SVG, CSV and HTML**, from code, without a window.
- **A million rows**, and dynamic columns that read only what is on screen.
- **Offscreen areas** in tool4d and on a server.
- **Undo** of the user's work and of your code's, in linked records too.
- **`PV Get document report`**, which tells what an Excel workbook held that the sheet does not. Ask it before you save over somebody's file.
- **Any script**, input methods, dark appearance, high contrast, English and Japanese menus.

## Checklist

- [ ] Old documents, BLOBs and templates exported, a few compared
- [ ] `Open external window` replaced
- [ ] Event methods accept column 0 and row 0
- [ ] No code that expects a dialog to be finished after `PV EXECUTE COMMAND`
- [ ] Documents from disk that call your methods: trust decided for each
- [ ] Offscreen areas deleted
- [ ] A primary key in each table that cells or columns show
- [ ] `Legacy printing layer option` set before printing forms, on Windows
- [ ] Compiled without errors
- [ ] One print and one save tested on each system you use

## Questions

**Can I use old and new 4D View together?** No. They have the same commands. Use one per project.

**Can I use it beside 4D View Pro?** They share no command names: `PV` here, `VP` there. We have not tested both in one project.

**Does it need a licence?** The plug-in is open source under the MIT licence and asks for no key.

**Can 4D 2004 open the new files?** No.
