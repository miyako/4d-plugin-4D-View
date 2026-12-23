# Working with data

| You want | Use |
|:--|:--|
| A copy of records or a collection | `.fill()` in ViewKit |
| A copy of arrays or fields | `PV ARRAY TO CELLS`, `PV FIELDS LIST TO CELLS` |
| Totals by group | `PV REPORT MANY` |
| A live view of many records | [dynamic columns](#dynamic-columns) |
| One cell tied to one variable or field | [linked cells](#linked-cells) |
| The whole sheet in a record | [a field](#keep-a-sheet-in-a-record) |

## A table from records

<!-- BEGIN lesson lesson4_fill -->
```4d
// A table from an entity selection, with titles, formats and totals.
$area.clear()
$area.range("A1").value:="Sales"
$area.range("A1").font("Arial"; 18).bold().height(28)
var $table : cs.ViewKit.Range
$table:=$area.fill("A3"; ds.Sales.all().orderBy("region, product"); [\
	{path: "region"; title: "Region"; width: 90}; \
	{path: "product"; title: "Product"; width: 130}; \
	{path: "day"; title: "Date"; width: 90}; \
	{path: "quantity"; title: "Quantity"; align: "right"; total: "sum"}; \
	{path: "amount"; title: "Amount"; format: "###,##0.00"; align: "right"; total: "sum"}])
$area.range($table.left; $table.top; $table.right; $table.top).bold().fill("#1F6FB4").color("#FFFFFF")
$area.range($table.left; $table.bottom+1; $table.right; $table.bottom+1).bold().border("top")
```
<!-- END lesson -->

![The table](images/lesson4_fill.png)

`path` can follow relations: `"customer.name"`. `total` adds a formula below: `sum`, `average`, `min`, `max` or `count`.

## Arrays

<!-- BEGIN lesson lesson4_arrays -->
```4d
// Arrays are the fastest way in and out for many cells.
$area.clear()
ARRAY TEXT($products; 0)
ARRAY REAL($amounts; 0)
ALL RECORDS([Sales])
SELECTION TO ARRAY([Sales]product; $products; [Sales]amount; $amounts)
SORT ARRAY($amounts; $products; <)
PV ARRAY TO CELLS($area.ref; pv to the bottom; 1; 2; 1; $products)  // 1: numbers stay numbers
PV ARRAY TO CELLS($area.ref; pv to the bottom; 2; 2; 1; $amounts)
$area.range("A1:B1").values:=[["Product"; "Amount"]]
$area.range("A1:B1").bold()
ARRAY REAL($back; 0)
PV CELLS TO ARRAY($area.ref; pv to the bottom; 2; 2; $back; Size of array($amounts))
```
<!-- END lesson -->

Mind `conversion`, the fifth parameter. In `PV ARRAY TO CELLS`, **1** keeps numbers as numbers and 0 writes text. In the field commands it is the other way round, as it was in 2004.

One call for many cells is much faster than one call for each. 100,000 cells take some milliseconds:

<!-- BEGIN lesson lesson10_fast -->
```4d
// 100,000 cells. Arrays take one call for a column, cells one call each.
var $i; $start; $time : Integer
ARRAY REAL($numbers; 50000)
ARRAY TEXT($texts; 50000)
For ($i; 1; 50000)
	$numbers{$i}:=$i/7
	$texts{$i}:="Row "+String($i)
End for
$area.clear()
$start:=Milliseconds
PV ARRAY TO CELLS($area.ref; pv to the bottom; 1; 1; 1; $texts)
PV ARRAY TO CELLS($area.ref; pv to the bottom; 2; 1; 1; $numbers)
$area.range("D1").formula:="=Sum(B1:B50000)"
$time:=Milliseconds-$start
```
<!-- END lesson -->

## A report

<!-- BEGIN lesson lesson4_report -->
```4d
// One line for each region, computed from the records.
$area.clear()
ALL RECORDS([Sales])
ORDER BY([Sales]; [Sales]region)
ARRAY LONGINT($operators; 2)
ARRAY LONGINT($tables; 2)
ARRAY LONGINT($fields; 2)
ARRAY LONGINT($break; 1)
$break{1}:=Field(->[Sales]region)
$operators{1}:=pv report function sum
$operators{2}:=pv report function average
$tables{1}:=Table(->[Sales])
$tables{2}:=Table(->[Sales])
$fields{1}:=Field(->[Sales]quantity)
$fields{2}:=Field(->[Sales]amount)
$area.range("A1:C1").values:=[["Region"; "Pieces"; "Average amount"]]
PV REPORT MANY($area.ref; 1; 2; Table(->[Sales]); Table(->[Sales]); $break; $operators; $tables; $fields; 0; 0; "#")
$area.range("A1:C1").bold().width(120)
$area.range("C2:C5").format("###,##0.00")
```
<!-- END lesson -->

![The report](images/lesson4_report.png)

Order the selection first: a new group starts when the value changes. People can do the same with **Database > Import Report…**.

## Dynamic columns

Dynamic columns show fields or arrays **without copying them**. The first columns of the sheet become a window on the current selection, and records are read as the user scrolls. Only the rows that are shown are read, whatever the size of the selection.

<!-- BEGIN lesson lesson5_fields -->
```4d
// Dynamic columns show the current selection. Nothing is copied: scrolling reads the records.
$area.clear()
ALL RECORDS([Sales])
ORDER BY([Sales]; [Sales]day)
ARRAY LONGINT($tables; 0)
ARRAY LONGINT($fields; 0)
ARRAY TEXT($methods; 0)
var $field : Pointer
var $c : Integer
For each ($c; [Field(->[Sales]product); Field(->[Sales]quantity); Field(->[Sales]price)])
	APPEND TO ARRAY($tables; Table(->[Sales]))
	APPEND TO ARRAY($fields; $c)
	APPEND TO ARRAY($methods; "")
End for each
PV ADD DYNAMIC FIELDS($area.ref; Table(->[Sales]); $tables; $fields; $methods)
PV SET COLUMN HEADER($area.ref; 1; "Product")
PV SET COLUMN HEADER($area.ref; 2; "Quantity")
PV SET COLUMN HEADER($area.ref; 3; "Price")
```
<!-- END lesson -->

A column can also be calculated by a method:

<!-- BEGIN lesson lesson5_calculated -->
```4d
// A calculated column: a method fills an array for the rows on screen.
lesson5_fields($area)
ARRAY LONGINT($tables; 1)
ARRAY LONGINT($fields; 1)
ARRAY TEXT($methods; 1)
$tables{1}:=0  // 0: calculated
$fields{1}:=Is real
$methods{1}:="tutorial_total"
PV ADD DYNAMIC FIELDS($area.ref; Table(->[Sales]); $tables; $fields; $methods)
PV SET COLUMN HEADER($area.ref; 4; "Total")
$area.range("D:D").format("###,##0.00").bold()
```
<!-- END lesson -->

`tutorial_total` fills an array for the rows on screen:

```4d
#DECLARE($area : Integer; $column : Integer; $type : Integer; $values : Pointer; $first : Integer; $count : Integer)
var $i : Integer
For ($i; 1; $count)
	GOTO SELECTED RECORD([Sales]; $first+$i-1)
	$values->{$i}:=[Sales]quantity*[Sales]price
End for
```

- An edit in a field's column is saved in its record at once. Lock the cells if you do not want that.
- After your code changes the selection or the arrays, call `PV UPDATE DYNAMIC AREA`.
- The columns beside them are normal cells, and formulas can use both.
- `PV ADD DYNAMIC ARRAYS` does the same for process arrays.

## Linked cells

A linked cell shows a variable, and typing in the cell changes it.

<!-- BEGIN lesson lesson6_variables -->
```4d
// Linked cells: the variable changes the cell, and typing in the cell changes the variable.
$area.clear()
view_discount:=15
$area.range("A1:A3").column:=["Price"; "Discount %"; "You pay"]
$area.range("B1").value:=200
$area.range("B2").bind("view_discount").fill("#FFF3D6")
$area.range("B3").formula:="=B1*(1-(B2/100))"
view_discount:=20
PV REDRAW($area.ref)  // reads the variables again
```
<!-- END lesson -->

`PV SET CELL FIELD` links a field of the current record in the same way. Your code saves the record.

Cells can also hold controls:

<!-- BEGIN lesson lesson6_controls -->
```4d
// Buttons, check boxes and menus in cells.
var $ref : Integer
$ref:=$area.ref
$area.clear()
view_express:=1
ARRAY TEXT(view_sizes; 3)
view_sizes{1}:="Small"
view_sizes{2}:="Medium"
view_sizes{3}:="Large"
view_sizes:=2
$area.range("A1:A3").column:=["Delivery"; "Size"; "Order"]
PV SET CELL CONTROL($ref; 2; 1; pv control check box; "view_express"; ""; "Express")
PV SET CELL CONTROL($ref; 2; 2; pv control drop down; "view_sizes"; ""; "")
PV SET CELL CONTROL($ref; 2; 3; pv control push button; ""; "tutorial_button"; "Send")
$area.range("C1").formula:="=If(B1=1;\"+ 12.00\";\"free\")"
$area.range("B1:C1").width(130)
```
<!-- END lesson -->

![Controls in cells](images/lesson6_controls.png)

## Keep a sheet in a record

<!-- BEGIN lesson lesson9_field -->
```4d
// The whole document fits in a BLOB field or an object attribute.
var $sale : cs.SalesEntity
lesson4_fill($area)
$sale:=ds.Sales.all().first()
$sale.sheet_:=$area.toBlob()
$sale.save()
$area.clear()
$area.fromBlob($sale.sheet_)
```
<!-- END lesson -->

On an input form this works by itself. Call the area `budget_plan` and add a BLOB field `budget_plan_` to the table: the same name with an underscore. The sheet is loaded and saved with the record.
