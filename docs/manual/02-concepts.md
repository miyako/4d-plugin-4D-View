# Concepts

## Areas

An area holds one document with one sheet. It has a reference, a number.

| Area | Made by | Ends |
|:--|:--|:--|
| On a form | the form | with the form |
| Offscreen | `PV New offscreen area` | with `PV DELETE OFFSCREEN AREA` |
| In its own window | [`cs.ViewKit.Window`](07-viewkit.md#cs-viewkit-window) | with the window |

Area 0 is not an area. `PV SET AREA PROPERTY`, `PV ON EVENT` and `PV ON COMMAND` take it as the default for areas made later.

## Cells

A cell is a column and a row, both from 1: `B3` is column 2, row 3. A new sheet has 2,048 columns and 65,535 rows. Change that with `PV SET DOCUMENT PROPERTY`, up to 16,384 × 1,048,576.

A cell holds a text, a number, a date, a time, a date with a time, a boolean or a picture. Each type has its own command:

<!-- BEGIN lesson lesson1_types -->
```4d
$area.clear()
$area.range("A1").value:="A text"
$area.range("A2").value:=1234.5
$area.range("A3").value:=Add to date(!00-00-00!; 2026; 2; 28)
$area.range("A4").time(?14:30:00?)
$area.range("A5").value:=True
$area.range("A6").value:="=1+1"  // .value never makes a formula: use .formula
$area.range("A7").formula:="=1+1"
$area.range("A1:A7").align("left").width(200)
// Read them back with their types
var $v : Variant
var $types : Collection
$types:=[]
For each ($v; $area.range("A1:A7").column)
	$types.push(Value type($v))
End for each
```
<!-- END lesson -->

- `PV SET CELL TEXT VALUE` writes text as it is. Use it for text from users and files.
- `PV SET CELL STRING VALUE` makes a formula of a text that starts with `=`.
- Reading a number as text gives an empty text. Ask for the type first, with `PV Get cell value type`.

## Formulas

A formula starts with `=` and separates parameters with a **semicolon**.

<!-- BEGIN lesson lesson2_formulas -->
```4d
$area.clear()
$area.range("A1:C1").values:=[["Price"; "Quantity"; "Total"]]
$area.range("A2:B5").values:=[[12.5; 4]; [80; 1]; [3.2; 25]; [45; 3]]
$area.range("C2:C5").formula:="=A2*B2"
$area.range("A7").value:="Sum"
$area.range("C7").formula:="=Sum(C2:C5)"
$area.range("A8").value:="Average"
$area.range("C8").formula:="=Average(C2:C5)"
$area.range("A9").value:="Over 200?"
$area.range("C9").formula:="=If(C7>200;\"yes\";\"no\")"  // a semicolon between parameters, as in 4D
$area.range("A1:C1").bold()
$area.range("A2:C8").format("###,##0.00")
```
<!-- END lesson -->

![Formulas](images/lesson2_formulas.png)

| Write | For |
|:--|:--|
| `B3` | a cell; it moves when the formula is copied |
| `$B$3`, `B$3` | a cell whose column or row stays |
| `A1:B9` | a range |
| `tax` | a cell with that name |
| `rate` | a variable of your project |
| `price_with_tax(B3)` | a project method |
| `"yes"` | a text |

> `*`, `/`, `\`, `^` and `&` have **the same rank** and are worked out from left to right: `2*3^2` is 36, not 18. Then come `+` and `-`, then comparisons. Use parentheses when in doubt. `\` is the remainder, `÷` the whole quotient, `+` also joins texts, and `&` means *and*.

A formula calls methods and variables of your project directly:

<!-- BEGIN lesson lesson2_methods -->
```4d
// A formula can call a project method and read a process variable.
$area.clear()
view_rate:=1.08
$area.range("A1:C1").values:=[["Euro"; "Dollar"; "In words"]]
$area.range("A2:A4").column:=[10; 250; 1999]
$area.range("B2:B4").formula:="=A2*view_rate"
$area.range("C2:C4").formula:="=tutorial_words(A2)"
$area.range("A1:C1").bold()
$area.range("B2:B4").format("###,##0.00")
$area.range("C1").width(180)
```
<!-- END lesson -->

In a file from outside, such calls are [blocked](06-files-and-printing.md#trust) until you allow them.

When something is wrong, the cell shows it:

| Shown | Meaning |
|:--|:--|
| `#NAME?` | No such name, variable or method |
| `#REF!` | The cell it used was deleted |
| `#DIV/0!` | Division by zero |
| `#VALUE!` | A text where a number is needed, for example |
| `#NUM!` | A result that is no number, such as the root of −1 |
| `#CYCLE!` | The formula uses its own cell |
| `#BLOCKED!` | The document is not trusted |

### Functions

Excel's functions work too, under their English names in capitals: `=SUM(A1:A9)`.

<!-- BEGIN functions -->
| Database | |
|:--|:--|
| `Eval4D(command)` | No Excel function: a workbook gets the value |

| Math | |
|:--|:--|
| `Abs(number)` | Excel: ABS |
| `Average(range; …)` | Excel: AVERAGE |
| `Count(range; …)` | Excel: COUNTA |
| `Exp(number)` | Excel: EXP |
| `Log(number)` | Excel: LN |
| `Max(range; …)` | Excel: MAX |
| `Min(range; …)` | Excel: MIN |
| `Random()` | Excel: RAND |
| `Rounding(number; decimals)` | Excel: ROUND |
| `SquareRoot(number)` | Excel: SQRT |
| `StdDeviation(range; …)` | Excel: STDEV |
| `Sum(range; …)` | Excel: SUM |
| `Variance(range; …)` | Excel: VAR |

| Strings | |
|:--|:--|
| `Find(value; search range; result range)` | No Excel function: a workbook gets the value |
| `Length(text)` | Excel: LEN |
| `String(value; format)` | Excel: TEXT |
| `SubString(text; start; length)` | Excel: MID |

| Logical | |
|:--|:--|
| `And(condition; condition; …)` | Excel: AND |
| `Empty(cell)` | Excel: ISBLANK |
| `False()` | Excel: FALSE |
| `If(condition; value if true; value if false)` | Excel: IF |
| `Not(condition)` | Excel: NOT |
| `Or(condition; condition; …)` | Excel: OR |
| `True()` | Excel: TRUE |
| `Type(value)` | No Excel function: a workbook gets the value |

| Date | |
|:--|:--|
| `AddToDate(date; days; months; years)` | No Excel function: a workbook gets the value |
| `CurrentDate()` | Excel: TODAY |
| `CurrentTime()` | No Excel function: a workbook gets the value |

| Trigonometry | |
|:--|:--|
| `ArcCos(number)` | Excel: ACOS |
| `ArcSin(number)` | Excel: ASIN |
| `ArcTan(number)` | Excel: ATAN |
| `Cos(angle)` | Excel: COS |
| `Pi()` | Excel: PI |
| `Sin(angle)` | Excel: SIN |
| `Tan(angle)` | Excel: TAN |

| Financial | |
|:--|:--|
| `CVCompound(rate; periods; payment)` | No Excel function: a workbook gets the value |
| `CVSimple(rate; periods; future value)` | No Excel function: a workbook gets the value |
| `FVCompound(rate; periods; payment)` | No Excel function: a workbook gets the value |
| `FVSimple(rate; periods; present value)` | No Excel function: a workbook gets the value |
| `MonthlyValue(rate; periods; present value)` | No Excel function: a workbook gets the value |
| `PeriodNumber1(rate; payment; present value)` | No Excel function: a workbook gets the value |
| `PeriodNumber2(rate; future value; present value)` | No Excel function: a workbook gets the value |
| `Rate1(periods; payment; present value)` | No Excel function: a workbook gets the value |
| `Rate2(periods; future value; present value)` | No Excel function: a workbook gets the value |

| Cells | |
|:--|:--|
| `Area()` | No Excel function: a workbook gets the value |
| `Cell(cell name)` | Excel: INDIRECT |
| `Column(cell)` | Excel: COLUMN |
| `FindCell(value; range)` | No Excel function: a workbook gets the value |
| `Range(first cell; last cell)` | No Excel function: a workbook gets the value |
| `Row(cell)` | Excel: ROW |
<!-- END functions -->

## Styles

A cell takes its look from three places. The later one wins.

1. The style of all cells, style sheet `pv style cells`
2. A style sheet that you give it, with `pv style based on`
3. Properties set on the cell itself

A style sheet saves work: change it once, and all its cells follow.

<!-- BEGIN lesson lesson3_sheets -->
```4d
// A style sheet: change it once and every cell that uses it follows. There is no class for it.
var $style; $ref; $i : Integer
$ref:=$area.ref
$area.clear()
$style:=PV Add style($ref; "Heading")
PV SET STYLE PROPERTY($ref; $style; pv style text bold; pv value on)
PV SET STYLE PROPERTY($ref; $style; pv style text size; 16)
PV SET STYLE PROPERTY($ref; $style; pv style color text odd; 0x001F6FB4)
PV SET STYLE PROPERTY($ref; $style; pv style color text even; 0x001F6FB4)
For ($i; 0; 2)
	$area.range(1; 1+($i*4)).value:="Chapter "+String($i+1)
	PV SET CELL PROPERTY($ref; 1; 1+($i*4); pv style based on; $style)
	$area.range(1; 2+($i*4)).value:="Some text"
End for
PV SET STYLE PROPERTY($ref; $style; pv style text italic; pv value on)  // all three change
```
<!-- END lesson -->

Many color properties come in pairs, **odd** and **even**, for odd and even rows. Set both for one color.

## Display formats

A format is that of 4D's `String`: `###,##0.00`. Three parts, with semicolons, are for positive, negative and zero.

![Formats](images/lesson3_formats.png)

These formats cut decimals off, as 4D does. For rounding and percentages, use an Excel format after `[x]`: `[x]0.0%` shows 0.256 as 25.6%.

## Colors

A color is `0x00RRGGBB`: `0x001F6FB4`. `PV RGB to color` makes one from three numbers. The value −1 (`pv value ignore color`) takes a color away.

## Errors

A command that fails changes nothing and sets the error of its area.

<!-- BEGIN lesson lesson10_errors -->
```4d
var $code : Integer
var $text; $result : Text
$area.clear()
PV SET CELL NUM VALUE($area.ref; 0; 1; 5)
PV GET LAST ERROR($area.ref; $code; $text)
$result:="PV GET LAST ERROR: "+String($code)+" "+$text
// ViewKit collects errors and goes on
$area.range("Nowhere").value:=5
$area.range("A1").color("nonsense").value:="written all the same"
$result+=Char(Line feed)+"cs.ViewKit: "+$area.errors.extract("message").join(", ")
$area.clearErrors()
```
<!-- END lesson -->

- `PV GET LAST ERROR` gives the error of the last command, 0 when it worked.
- `PV ON ERROR` calls a method at each error. Without one, an area on screen shows an alert.
- ViewKit collects errors in `.errors`, so that you check once.

See [Error codes](reference/errors.md).

## Undo

The user can undo 100 steps. What your code changes on its own is no step, but after something the user did, it becomes one that **Undo** takes back as a whole.

An edit in a linked cell, a dynamic column or a control also changes a variable, an array or a record. Undo writes the old value back there too. It first checks that nobody has changed the value since. If somebody has, nothing is undone, and the error is 1015. The same happens when:

- the record is no longer in the selection, or is not the current record of a linked field
- the table has no primary key, so the record cannot be found again for certain
- the array was sorted by a click on its header

**File > New** and **Open** can be undone as well: the document before them comes back, with its name. Opening a document with `PV OPEN DOCUMENT` or `PV BLOB TO AREA` empties the list instead. Where undo is off, New and Open ask whether to save the changes, unless `pv saving dialog` is off.

Saving keeps the steps. `pv document modified` is 1 whenever the document differs from what was saved, also after an undo.

`PV SET AREA PROPERTY` with `pv allow undo redo` turns undo off, which saves memory in large sheets.
