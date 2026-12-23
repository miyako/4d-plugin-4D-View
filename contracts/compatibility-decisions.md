# Compatibility decisions

Where the 2004 manuals leave a question open, contradict themselves, or describe something that no longer exists, this file says what the plug-in does. The tests hold it to that. For people who use the plug-in, the same facts are in the [migration guide](../docs/migration/README.md) and in [Compatibility](../docs/compatibility.md).

The original plug-in was not available, so nothing here was compared with it. The source is always the *4D View 2004 Language Reference* and *User Reference*.

## Cells and selection

| Question | Decision |
|:--|:--|
| Does `PV GOTO CELL` select the cell? | Yes. So does `PV GOTO NEXT CELL`, which passes over hidden rows and columns |
| Which cells do clear, cut and paste use? | The selection, or the active cell when nothing is selected |
| Select mode 0 | Clears the selection and refuses new ones |
| Getter for another type | 0, an empty text, or a null date. No error |
| `PV SET CELL STRING VALUE` with `=` | Makes a formula. `PV SET CELL TEXT VALUE` does not |
| `!00-00-00!` | Empties the cell |
| `PV Get cell formula` | Returns the leading `=` |
| Meaning of `conversion` | As documented, and so opposite: 0 is text for `PV ARRAY TO CELLS` and the original type for the field commands |
| Arrays, fields and reports that do not fit | Error 5, and nothing is written |
| Sheet size | 2,048 columns and 65,535 rows for a new sheet; up to 16,384 and 1,048,576 |
| Default sizes | Columns 108 pixels, rows 19. One pixel at 100% is one point on paper |

## Formulas

| Question | Decision |
|:--|:--|
| Operator order | One level for `*`, `/`, `\`, `÷`, `^` and `&`, from left to right |
| `Random` | 0 to 32,767, as in 4D |
| `Rate2` | For a lump sum |
| `PeriodNumber2`, the manual's example | 58.6 periods |
| Text of a document that is not trusted | Formulas that call 4D show `#BLOCKED!` |
| Functions of Excel in a workbook | Kept and calculated when known, written in capitals. An unknown one shows `#NAME?` |

## Events and commands

| Question | Decision |
|:--|:--|
| Do commands cause events? | Active cell and selection events, yes. The value event only follows the user |
| Value event for many cells | Once per operation, with column 0 and row 0 |
| `True` from the value event | Takes the whole operation back |
| Method of `PV ON COMMAND` | Replaces the command. `PV EXECUTE COMMAND` runs the built-in one |
| Disabled command | Does nothing, without an error |
| Method for `pv on drop` | Replaces the built-in drop |
| Error without a `PV ON ERROR` method | An alert for an area on screen, nothing for an offscreen area |
| Undo of changes made by code | No step while the user has done nothing. After that, all changes of the code between two user actions are one step |
| Undo of linked cells, dynamic columns and controls | Writes the variable, array or record back, if it still holds the value that the step wrote. Otherwise nothing is undone: error 1015. Records are found by primary key |
| Undo of **New** and **Open** | Brings the document back. `PV OPEN DOCUMENT` and `PV BLOB TO AREA` empty the list. `PV EXECUTE COMMAND` follows the rule for code |
| Fill down and right | Send the value event once, with column 0 and row 0 |

## Appearance

| Question | Decision |
|:--|:--|
| Number formats | As `String` in 4D 21, which cuts decimals off and does not multiply for `%`. Three kinds of format where 4D loses the minus sign or the number show it |
| A number that is too wide | `###` with a format. Without one, decimals go first |
| Border edges that were never set | Left as they are |
| Several style commands on one cell | The last one wins |
| Palette | The 256 colors of 4D, counted from 0. Entries 17 to 256 are not in the manual |
| Two constants called `pv style color minus odd` | One; the other is `pv style color minus even` |
| Toolbars | Can be hidden, not moved |
| An area smaller than 110 × 56 | Shows a button that opens the full window |

## Files and printing

| Question | Decision |
|:--|:--|
| Format 0 | An Excel workbook with a private part for what Excel does not know |
| Formula that refers to another sheet, a table or a name defined elsewhere | Keeps its text and last value. The workbook gets the value, the private part the formula |
| What a workbook holds and View does not | The user sees a message, code calls `PV Get document report` (new) |
| Documents, templates and BLOBs of 2004 | Not read: error 1003 |
| Cancel in a file dialog | `OK` is 0. Not an error |
| Templates | `<Area>_.xlsx` in the database folder. In client/server, `pv write template on server` and `pv load template on server` choose the server |
| Destinations “file” and “PDF file” | Both write a PDF. “EPS file” gives error 4 |
| Paper size and dead margins | Read-only. The system's page setup decides |
| Print dialog | Only when the user chose Print |
| `PV Create picture` | PNG at twice the resolution, not PICT |
| Quick Report window | Replaced by the Report dialog |
| `pv no external call` | 1 means that formulas may not call 4D |
| Pictures in cells, after an edit in Excel | Come back as pictures over the cells |
| Offscreen areas | Belong to the database, not to the process |
