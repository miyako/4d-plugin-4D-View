# Events and menus

## React to the user

`PV ON EVENT` names a method for one event. It can refuse what the user did.

<!-- BEGIN lesson lesson8_events -->
```4d
// A method sees what the user does, and can refuse it.
$area.clear()
$area.range("A1:B1").values:=[["Item"; "Quantity (1 to 100)"]]
$area.range("A2:A4").column:=["Pencils"; "Paper"; "Ink"]
$area.range("B2:B4").fill("#FFF3D6")
$area.range("B1").width(150)
PV ON EVENT($area.ref; pv on cell value changed; "tutorial_changed")
PV ON EVENT($area.ref; pv on double clicked; "tutorial_changed")
```
<!-- END lesson -->

The method:

```4d
#DECLARE($area : Integer; $event : Integer; $modifiers : Integer; $column : Integer; $row : Integer; $key : Integer) : Boolean
var $quantity : Real
If (($event=pv on cell value changed) & ($column=2) & ($row>1))
	$quantity:=PV Get cell num value($area; $column; $row)
	return ($quantity<1) | ($quantity>100)  // True refuses it
End if
return False
```

| Parameter | |
|:--|:--|
| `$area` | The area |
| `$event` | The [event](reference/codes.md#pv-event) |
| `$modifiers` | Sum of 512 Shift, 2048 Option or Alt, 4096 Command or Ctrl |
| `$column`, `$row` | The cell. A click on a column header has row 0, on a row header column 0 |
| `$key` | The key, for `pv on keyboard` |

Return `True` to cancel: the key is not typed, the click selects nothing, the value goes back.

`pv on cell value changed` comes once for each thing the user does. When that changed several cells, such as a paste, column and row are 0. Changes by your own code do not cause it, so a method can write to the sheet without calling itself.

With area 0, the method serves every area made later.

## Change what a menu does

<!-- BEGIN lesson lesson8_commands -->
```4d
// Replace or switch off what a menu does.
lesson4_fill($area)
PV ON COMMAND($area.ref; pv cmd file save; "tutorial_save")
PV SET COMMAND STATUS($area.ref; pv cmd file open; 0)
var $status; $checkbox : Integer
var $name : Text
PV GET COMMAND STATUS($area.ref; pv cmd file open; $status; $checkbox; $name)
```
<!-- END lesson -->

The method gets the area and the command, and replaces what the menu, the button and the keys would do. To add something and still do the usual, call `PV EXECUTE COMMAND` in it.

```4d
#DECLARE($area : Integer; $command : Integer)
[Log]what:="Printed"
SAVE RECORD([Log])
PV EXECUTE COMMAND($area; $command)
```

`PV EXECUTE COMMAND` runs any [menu command](reference/codes.md#pv-commands) from your own buttons.

## Drag and drop

Cells can be dragged to other areas and other 4D objects. `pv drag allowed` and `pv drop allowed` say what, and signatures say between which areas: a drop works when both areas share one.

```4d
ARRAY TEXT($signatures; 1)
$signatures{1}:="orders"
PV SET DRAG SIGNATURES(list; $signatures)
PV SET DROP SIGNATURES(basket; $signatures)
```

To handle a drop yourself, install a method for `pv on drop`. It replaces the built-in one. In it, `PV Get drop info` tells what comes from where.
