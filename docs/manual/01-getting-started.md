# Getting started

## Install

1. Quit 4D.
2. Copy `View.bundle` to the `Plugins` folder of your project, beside the `Project` folder. Make the folder if there is none.
3. Copy `ViewKit.4dbase` to the `Components` folder, if you want the [classes](07-viewkit.md).
4. Open the project.

The commands that start with `PV` are now in the method editor.

One bundle works on macOS and Windows. The plug-in asks for no licence key.

## Put a spreadsheet on a form

1. Open a form and draw a **plug-in area**.
2. In the property list, choose the type **%PVArea**.
3. Name the variable, for example `budget`, and declare it: `var budget : Integer`.
4. Run the form. You can type at once.

The variable holds the **area reference**. Every command takes it first.

```4d
PV SET CELL TEXT VALUE(budget; 1; 1; "Hello")
```

The reference is ready when the form is on screen. In the form method, wait for the first `On Timer`, or use `On Load` for areas of page 1.

## A first sheet

With the classes of ViewKit:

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

![The budget](images/lesson1_cells.png)

`$area` is `cs.ViewKit.Area.new(budget)`.

## The same with commands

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

The column comes before the row, and both count from 1. Classes and commands work on the same area, so you can mix them.

## Without a window

An offscreen area calculates, prints and writes files with no form. It also works in tool4d and on a server.

```4d
$area:=cs.ViewKit.Area.new()
$area.fill("A1"; ds.Product.all(); [{path: "name"; title: "Product"}; {path: "price"; title: "Price"}])
$area.save(File("/PACKAGE/products.xlsx"))
$area.close()
```

Close it when you are done: it stays in memory until then.

## Next

Open the [tutorial project](../../Samples/ViewTutorial/README.md). It shows ten lessons with their code beside a live sheet.
