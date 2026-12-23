# The editor

![The editor](images/editor.png)

From the top: menus, the standard toolbar, numbers, style and borders, the formula bar, and the sheet.

## Work in the sheet

| To | Do this |
|:--|:--|
| Type in a cell | Select it and type. The old content is replaced |
| Edit a cell | Double-click it, or press F2 |
| Finish | Enter, Tab or an arrow key. Escape gives up |
| Type a new line in a cell | Ctrl-Return, when the area allows it |
| Point at a cell in a formula | Type `=`, then click the cell or drag over a range |
| Turn references into values | **Tools > Freeze References** |
| Select several ranges | Command-click, or Ctrl-click on Windows |
| Move cells | Drag the edge of the selection |
| Fit a column | Double-click the edge of its header |
| Zoom | The zoom menu, Command (Ctrl) and the scroll wheel, or pinch |

Text is entered with the system's input methods, so Japanese and other languages work inside the cell.

## Decide what people see and may do

`PV SET AREA PROPERTY` shows and hides each part. Two examples:

**An editor with everything:**

<!-- BEGIN lesson lesson7_editor -->
```4d
var $p : Integer
lesson4_fill($area)
For each ($p; [pv show menu bar; pv show standard toolbar; pv show numbers toolbar; pv show style toolbar; pv show formula toolbar; pv show column headers; pv show row headers])
	PV SET AREA PROPERTY($area.ref; $p; 1)
End for each
```
<!-- END lesson -->

**A table to look at:**

<!-- BEGIN lesson lesson7_viewer -->
```4d
// A plain table to look at.
var $p : Integer
lesson4_fill($area)
For each ($p; [pv show menu bar; pv show standard toolbar; pv show numbers toolbar; pv show style toolbar; pv show borders toolbar; pv show formula toolbar; pv show column headers; pv show row headers; pv show vert grid])
	PV SET AREA PROPERTY($area.ref; $p; 0)
End for each
PV SET AREA PROPERTY($area.ref; pv input trigger; pv trigger none)  // nothing starts an entry
PV SET AREA PROPERTY($area.ref; pv select mode; pv select multiple rows)
```
<!-- END lesson -->

![A viewer](images/lesson7_viewer.png)

| Question | Property |
|:--|:--|
| What starts an entry? | `pv input trigger`, a sum of [triggers](reference/codes.md#pv-triggers) |
| What can be selected? | `pv select mode` |
| Can columns be resized? | `pv resizable columns`, `pv resizable rows` |
| Does a click on a header sort? | `pv headers sort` |
| What does Enter do? | `pv input enter key mode` |
| How large? | `pv zoom factor`, 25 to 1000 |

`PV SET COMMAND STATUS` turns off single menu commands.

To protect some cells only, lock them:

```4d
$area.range("A1:D3").lock()
```

The user cannot change a locked cell. Your code can.

## Panes

A splitter divides the area. Each pane scrolls on its own, so titles can stay in view.

<!-- BEGIN lesson lesson7_panes -->
```4d
lesson4_fill($area)
PV ADD HOR SPLITTER($area.ref; 1; 90; 1)  // locked: the user cannot move it
PV SET HOR PANE PROPERTY($area.ref; 1; pv pane lock scrollbar; pv value on)
```
<!-- END lesson -->

![Two panes](images/lesson7_panes.png)

The user makes a splitter by dragging the small bar at the end of a scroll bar.

## Language and appearance

The editor is in **English or Japanese**, after the language of 4D. It follows the system's light or dark appearance and high contrast. Colors that you set in cells stay as they are, and paper is always light.

![Japanese and dark](images/editor-ja.png)

## Small areas

An area smaller than 110 × 56 pixels shows a button. It opens the sheet in the full window, and **Go To Full Screen** in the File menu does the same for any area.
