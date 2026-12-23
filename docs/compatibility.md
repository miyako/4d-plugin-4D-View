# Compatibility with the 2004 plug-in

All 170 commands of the *4D View 2004 Language Reference* are here, with their names, parameters, constants and error numbers. This page says what each does. The [migration guide](migration/README.md) explains what that means for your project, and [the decisions](../contracts/compatibility-decisions.md) say why.

| Status | Meaning |
|:--|:--|
| exact | Works as the 2004 manual says |
| adapted | Works, with a difference: in a file format, on screen, or where the manual left a question open |

The original plug-in was not available. “Exact” means that it follows the manual, not that both were compared.

<!-- BEGIN compatibility -->
### Current Cell

| Command | Status | What it does |
|:--|:--|:--|
| [PV GET CURRENT CELL](manual/reference/current-cell.md#pv-get-current-cell) | exact | Gives the column and row of the active cell. |
| [PV VALIDATE CURRENT CELL](manual/reference/current-cell.md#pv-validate-current-cell) | exact | Ends the entry in progress as if the user had pressed Enter. The event method may refuse it. Nothing happens without an entry. |
| [PV GET NEXT FREE CELL](manual/reference/current-cell.md#pv-get-next-free-cell) | exact | Looks for the next empty cell from the active cell in one direction. Gives 0, 0 when there is none. The active cell does not move. |
| [PV GOTO CELL](manual/reference/current-cell.md#pv-goto-cell) | adapted | Ends the entry in progress, makes the cell active, selects it and scrolls to it. |
| [PV GOTO NEXT CELL](manual/reference/current-cell.md#pv-goto-next-cell) | adapted | Moves the active cell by one in a direction, over hidden rows and columns. At the edge of the sheet it stays. |
| [PV GET PREVIOUS ACTIVE CELL](manual/reference/current-cell.md#pv-get-previous-active-cell) | exact | Gives the cell that was active before the current one. |

### Area

| Command | Status | What it does |
|:--|:--|:--|
| [PV New offscreen area](manual/reference/area.md#pv-new-offscreen-area) | exact | Creates an area without a window, to calculate, print or write documents. It belongs to the database, not to the process: delete it with `PV DELETE OFFSCREEN AREA`. |
| [PV DELETE OFFSCREEN AREA](manual/reference/area.md#pv-delete-offscreen-area) | exact | Deletes an area made by `PV New offscreen area`. Any other area gives error 15. |
| [PV SET AREA PROPERTY](manual/reference/area.md#pv-set-area-property) | exact | Changes how the area looks and works: bars, headers, grid, scroll bars, entry, selection, zoom. The two pane counts are read-only. Allowing or refusing undo also empties the undo list when you refuse it. |
| [PV Get area property](manual/reference/area.md#pv-get-area-property) | exact | Reads one of these properties. |
| [PV BLOB TO AREA](manual/reference/area.md#pv-blob-to-area) | adapted | Replaces the document by one kept in a BLOB. Formulas may call the project's methods, because a BLOB comes from your own data. A BLOB of the 2004 plug-in gives error 1003. |
| [PV Area to blob](manual/reference/area.md#pv-area-to-blob) | adapted | Returns the document as the content of an Excel workbook, with a part that keeps what Excel does not know. |
| [PV ON EVENT](manual/reference/area.md#pv-on-event) | adapted | Calls a method when the event happens in the area. See [Events](manual/04-events.md). |
| [PV Get on event method](manual/reference/area.md#pv-get-on-event-method) | exact | Returns the method installed for an event, or an empty text. |
| [PV ON COMMAND](manual/reference/area.md#pv-on-command) | exact | Calls a method instead of a menu command. The method gets the area and the command. `PV EXECUTE COMMAND` still runs the built-in one, so your method can call it. |
| [PV Get on command method](manual/reference/area.md#pv-get-on-command-method) | exact | Returns the method installed for a command, or an empty text. |
| [PV ON ERROR](manual/reference/area.md#pv-on-error) | adapted | Calls a method after an error in a `PV` command, for all areas. It gets the area, the error code and the message. Without a method, an error in an area on screen shows an alert. |
| [PV Get on error method](manual/reference/area.md#pv-get-on-error-method) | exact | Returns the method installed by `PV ON ERROR`, or an empty text. |
| [PV GET LAST ERROR](manual/reference/area.md#pv-get-last-error) | exact | Gives the error of the last `PV` command on this area, 0 when it worked. It does not change it. |
| [PV EXECUTE COMMAND](manual/reference/area.md#pv-execute-command) | exact | Runs a menu command. A command with a dialog opens it. |
| [PV SET COMMAND STATUS](manual/reference/area.md#pv-set-command-status) | exact | Enables or disables a menu command and its button. A disabled command does nothing, also through `PV EXECUTE COMMAND`. |
| [PV GET COMMAND STATUS](manual/reference/area.md#pv-get-command-status) | exact | Gives the state of a menu command and its name in the user's language. |
| [PV REDRAW](manual/reference/area.md#pv-redraw) | exact | Reads the linked variables and fields again, recalculates and draws the area. |
| [PV SCROLL AREA](manual/reference/area.md#pv-scroll-area) | exact | Scrolls the active pane. |

### Borders

| Command | Status | What it does |
|:--|:--|:--|
| [PV SET RANGE BORDER](manual/reference/borders.md#pv-set-range-border) | exact | Draws the borders prepared with `PV SET BORDER STYLE` around and inside a range. |
| [PV SET BORDER STYLE](manual/reference/borders.md#pv-set-border-style) | exact | Prepares the borders for the next `PV SET RANGE BORDER`. The setting stays with the area: set all edges to 0 first. |
| [PV GET BORDER STYLE](manual/reference/borders.md#pv-get-border-style) | exact | Gives what `PV SET BORDER STYLE` prepared for one edge. |

### Cell Property

| Command | Status | What it does |
|:--|:--|:--|
| [PV SET CELL PROPERTY](manual/reference/cell-property.md#pv-set-cell-property) | exact | Changes one format property of a cell. The “ignore” value gives the property back to the style sheet. |
| [PV SET RANGE PROPERTY](manual/reference/cell-property.md#pv-set-range-property) | exact | Changes one format property of all cells of a range. |
| [PV Get cell property](manual/reference/cell-property.md#pv-get-cell-property) | exact | Returns the property as it applies, from the cell or from its style sheet. `pv cell width` and `pv cell height` return the size in pixels. |
| [PV Get range property](manual/reference/cell-property.md#pv-get-range-property) | exact | Returns the property when all cells of the range share it, else the “mixed” value. |
| [PV SET CELL NAME](manual/reference/cell-property.md#pv-set-cell-name) | exact | Names a cell. Formulas can use the name. An empty name removes it. |
| [PV Get cell name](manual/reference/cell-property.md#pv-get-cell-name) | exact | Returns the name of a cell, or an empty text. |
| [PV GET CELL NAME LIST](manual/reference/cell-property.md#pv-get-cell-name-list) | exact | Gives all named cells. |

### Cell Value

| Command | Status | What it does |
|:--|:--|:--|
| [PV Get cell value type](manual/reference/cell-value.md#pv-get-cell-value-type) | exact | Returns what the cell holds, or what its formula gives: 0 nothing, 1 number, 2 text, 3 time, 4 date, 5 date and time, 6 boolean, 7 picture. |
| [PV SET CELL STRING VALUE](manual/reference/cell-value.md#pv-set-cell-string-value) | exact | Writes a text. A text that starts with `=` becomes a formula; `12.5` stays text. |
| [PV Get cell string value](manual/reference/cell-value.md#pv-get-cell-string-value) | exact | Returns the text of a cell, or its error such as `#DIV/0!`. A number, date or time returns an empty text: read those with their own command. |
| [PV SET CELL TEXT VALUE](manual/reference/cell-value.md#pv-set-cell-text-value) | exact | Writes a text as it is. It never becomes a formula, so use it for text that comes from users or files. |
| [PV Get cell text value](manual/reference/cell-value.md#pv-get-cell-text-value) | exact | Works like `PV Get cell string value`. |
| [PV SET CELL NUM VALUE](manual/reference/cell-value.md#pv-set-cell-num-value) | exact | Writes a number. |
| [PV Get cell num value](manual/reference/cell-value.md#pv-get-cell-num-value) | exact | Returns the number of a cell, 0 when it holds something else. |
| [PV SET CELL DATE VALUE](manual/reference/cell-value.md#pv-set-cell-date-value) | exact | Writes a date. `!00-00-00!` empties the cell. |
| [PV Get cell date value](manual/reference/cell-value.md#pv-get-cell-date-value) | exact | Returns the date of a cell, `!00-00-00!` when it holds something else. |
| [PV SET CELL TIME VALUE](manual/reference/cell-value.md#pv-set-cell-time-value) | exact | Writes a time. |
| [PV Get cell time value](manual/reference/cell-value.md#pv-get-cell-time-value) | exact | Returns the time of a cell, or the time part of a date and time. |
| [PV SET CELL DATE TIME VALUE](manual/reference/cell-value.md#pv-set-cell-date-time-value) | exact | Writes a date and a time in one cell. With `!00-00-00!` only the time is written. |
| [PV GET CELL DATE TIME VALUE](manual/reference/cell-value.md#pv-get-cell-date-time-value) | exact | Gives both parts of a cell. |
| [PV SET CELL BOOLEAN VALUE](manual/reference/cell-value.md#pv-set-cell-boolean-value) | exact | Writes true or false. |
| [PV Get cell boolean value](manual/reference/cell-value.md#pv-get-cell-boolean-value) | exact | Returns 1 when the cell is true, or when its check box or radio button is on. |
| [PV SET CELL PICTURE VALUE](manual/reference/cell-value.md#pv-set-cell-picture-value) | exact | Writes a picture in a cell. An empty picture gives error 13. |
| [PV Get cell picture value](manual/reference/cell-value.md#pv-get-cell-picture-value) | exact | Returns the picture of a cell, empty when it holds something else. |
| [PV SET CELL VARIABLE](manual/reference/cell-value.md#pv-set-cell-variable) | adapted | Links a cell with a process or interprocess variable. The cell shows it, and typing in the cell changes it. `PV REDRAW` reads it again. |
| [PV Get cell variable](manual/reference/cell-value.md#pv-get-cell-variable) | exact | Returns the name of the linked variable, or an empty text. |
| [PV SET CELL FIELD](manual/reference/cell-value.md#pv-set-cell-field) | exact | Links a cell with a field of the current record. Typing in the cell changes the field; your code saves the record. |
| [PV GET CELL FIELD](manual/reference/cell-value.md#pv-get-cell-field) | exact | Gives the linked field, 0 and 0 when there is none. |
| [PV SET CELL FORMULA](manual/reference/cell-value.md#pv-set-cell-formula) | exact | Writes a formula. An empty text empties the cell. A formula with a mistake gives error 66 and leaves the cell as it was. |
| [PV Get cell formula](manual/reference/cell-value.md#pv-get-cell-formula) | exact | Returns the formula with its `=`, or an empty text. |
| [PV SET CELL CONTROL](manual/reference/cell-value.md#pv-set-cell-control) | adapted | Puts a control in a cell, linked with a variable. A click changes the variable, then calls the method with the area, the column, the row and a pointer to the variable. Type 0 takes the control away. |
| [PV GET CELL CONTROL](manual/reference/cell-value.md#pv-get-cell-control) | exact | Gives the control of a cell. |
| [PV ARRAY TO CELLS](manual/reference/cell-value.md#pv-array-to-cells) | adapted | Copies an array into cells, right or down. An array that does not fit gives error 5 and nothing is written. |
| [PV CELLS TO ARRAY](manual/reference/cell-value.md#pv-cells-to-array) | exact | Copies cells into an array. The values are converted to the type of the array. |
| [PV FIELD TO CELLS](manual/reference/cell-value.md#pv-field-to-cells) | adapted | Copies a field of all records in the current selection. A related field is read through its relation. |
| [PV FIELDS LIST TO CELLS](manual/reference/cell-value.md#pv-fields-list-to-cells) | adapted | Copies several fields at once, each to its own place. All arrays have the same size. |
| [PV REPORT MANY](manual/reference/cell-value.md#pv-report-many) | adapted | Writes a report of the current selection with a total line for each group. Order the selection by the break field first. All arrays of fields have the same size. |
| [PV REPORT ONE](manual/reference/cell-value.md#pv-report-one) | adapted | Works like `PV REPORT MANY`, for one field. |
| [PV ADD DYNAMIC ARRAYS](manual/reference/cell-value.md#pv-add-dynamic-arrays) | exact | Shows arrays as columns, from column 1 on, without copying them. An edit in the sheet changes the array. |
| [PV ADD DYNAMIC FIELDS](manual/reference/cell-value.md#pv-add-dynamic-fields) | exact | Shows fields of the current selection, or columns that a method calculates, without copying them. Records are read as the user scrolls. See [Dynamic columns](manual/05-database.md#dynamic-columns). |
| [PV CLEAR DYNAMIC COLUMNS](manual/reference/cell-value.md#pv-clear-dynamic-columns) | exact | Takes dynamic columns out of the sheet. The arrays and records stay as they are. |
| [PV UPDATE DYNAMIC AREA](manual/reference/cell-value.md#pv-update-dynamic-area) | exact | Reads the arrays and the current selection again, after your code changed them. |

### Cell Manipulation

| Command | Status | What it does |
|:--|:--|:--|
| [PV FIND ONE](manual/reference/cell-manipulation.md#pv-find-one) | adapted | Finds the next cell and makes it active. |
| [PV FIND ALL](manual/reference/cell-manipulation.md#pv-find-all) | adapted | Finds all cells and selects them. The first one becomes active. |
| [PV REPLACE ONE](manual/reference/cell-manipulation.md#pv-replace-one) | adapted | Finds the next cell and replaces the text in it. Locked cells are passed over. |
| [PV REPLACE ALL](manual/reference/cell-manipulation.md#pv-replace-all) | adapted | Replaces the text in all cells that are not locked, and selects them. |
| [PV SORT ONE](manual/reference/cell-manipulation.md#pv-sort-one) | exact | Sorts a range on one column or row. Empty cells go last. Relative references in formulas move with their row. |
| [PV SORT MANY](manual/reference/cell-manipulation.md#pv-sort-many) | exact | Sorts a range on several columns or rows. |
| [PV SORT COLUMN](manual/reference/cell-manipulation.md#pv-sort-column) | exact | Sorts as a click on a column header does; dynamic columns sort their arrays or their selection. `pv headers sort` must allow it, else error 35. |
| [PV SPECIAL CLEAR](manual/reference/cell-manipulation.md#pv-special-clear) | exact | Empties the chosen parts of the selected cells. |
| [PV SPECIAL PASTE](manual/reference/cell-manipulation.md#pv-special-paste) | exact | Pastes the chosen parts at the active cell. Cells of another program come in as values. |
| [PV SPECIAL CUT](manual/reference/cell-manipulation.md#pv-special-cut) | exact | Copies the selection to the clipboard, then empties the chosen parts. |
| [PV Copy to blob](manual/reference/cell-manipulation.md#pv-copy-to-blob) | adapted | Returns the selected cells for `PV PASTE FROM BLOB`. The clipboard is not used. |
| [PV PASTE FROM BLOB](manual/reference/cell-manipulation.md#pv-paste-from-blob) | adapted | Pastes cells from `PV Copy to blob` at the active cell. |

### Columns and Rows

| Command | Status | What it does |
|:--|:--|:--|
| [PV INSERT COLUMNS](manual/reference/columns-and-rows.md#pv-insert-columns) | exact | Inserts empty columns. References in formulas follow. Error 5 when used cells would leave the sheet. |
| [PV INSERT ROWS](manual/reference/columns-and-rows.md#pv-insert-rows) | exact | Inserts empty rows. References in formulas follow. |
| [PV INSERT CELLS](manual/reference/columns-and-rows.md#pv-insert-cells) | exact | Inserts cells and moves the others. |
| [PV DELETE COLUMNS](manual/reference/columns-and-rows.md#pv-delete-columns) | exact | Deletes columns. A formula that used one shows `#REF!`. |
| [PV DELETE ROWS](manual/reference/columns-and-rows.md#pv-delete-rows) | exact | Deletes rows. A formula that used one shows `#REF!`. |
| [PV DELETE CELLS](manual/reference/columns-and-rows.md#pv-delete-cells) | exact | Deletes cells and closes the gap. |
| [PV SET COLUMNS WIDTH](manual/reference/columns-and-rows.md#pv-set-columns-width) | exact | Sets a width in pixels. With 0 and 0 it sets the default and gives it to all columns. Width 0 hides columns. |
| [PV SET ROWS HEIGHT](manual/reference/columns-and-rows.md#pv-set-rows-height) | exact | Sets a height in pixels. With 0 and 0 it sets the default and gives it to all rows. Height 0 hides rows. |
| [PV Get column width](manual/reference/columns-and-rows.md#pv-get-column-width) | exact | Returns the width in pixels, 0 for a hidden column. |
| [PV Get row height](manual/reference/columns-and-rows.md#pv-get-row-height) | exact | Returns the height in pixels, 0 for a hidden row. |
| [PV SET COLUMN HEADER](manual/reference/columns-and-rows.md#pv-set-column-header) | exact | Changes the text above a column. An empty text brings the letter back. |
| [PV GET COLUMN HEADER](manual/reference/columns-and-rows.md#pv-get-column-header) | exact | Gives the text above a column. |
| [PV SET ROW HEADER](manual/reference/columns-and-rows.md#pv-set-row-header) | exact | Changes the text beside a row. An empty text brings the number back. |
| [PV Get row header](manual/reference/columns-and-rows.md#pv-get-row-header) | exact | Returns the text beside a row. |

### Document

| Command | Status | What it does |
|:--|:--|:--|
| [PV OPEN DOCUMENT](manual/reference/document.md#pv-open-document) | adapted | Opens a workbook (.xlsx), CSV, text or SYLK file. Formulas of a file cannot call the project's methods or read its variables until you [trust the document](manual/06-files-and-printing.md#trust). Sets the 4D variables `OK` and `Document`; `OK` is 0 when the user cancels. |
| [PV SAVE DOCUMENT](manual/reference/document.md#pv-save-document) | adapted | Saves the document. The file is written completely before it replaces an old one. Sets `OK` and `Document`. |
| [PV EXPORT](manual/reference/document.md#pv-export) | adapted | Writes the export area, or all used cells, in another format. The document keeps its name and its state. |
| [PV SET DOCUMENT PROPERTY](manual/reference/document.md#pv-set-document-property) | exact | Changes the number of columns or rows, the modified mark, or whether formulas may call 4D. The picture count is read-only. |
| [PV Get document property](manual/reference/document.md#pv-get-document-property) | exact | Reads one of these properties. |
| [PV SET DOCUMENT INFO](manual/reference/document.md#pv-set-document-info) | exact | Changes the information that Excel and the Finder show for the document. |
| [PV GET DOCUMENT INFO](manual/reference/document.md#pv-get-document-info) | exact | Gives this information, and when the document was made and last saved. |

### Panes

| Command | Status | What it does |
|:--|:--|:--|
| [PV ADD VERT SPLITTER](manual/reference/panes.md#pv-add-vert-splitter) | exact | Divides the area into columns of panes. |
| [PV ADD HOR SPLITTER](manual/reference/panes.md#pv-add-hor-splitter) | exact | Divides the area into rows of panes. |
| [PV REMOVE VERT SPLITTER](manual/reference/panes.md#pv-remove-vert-splitter) | exact | Joins the two panes beside a splitter. |
| [PV REMOVE HOR SPLITTER](manual/reference/panes.md#pv-remove-hor-splitter) | exact | Joins the two panes above and below a splitter. |
| [PV SET VERT PANE PROPERTY](manual/reference/panes.md#pv-set-vert-pane-property) | exact | Scrolls a pane to a column or a position, changes its size, or locks it. The column count is read-only, and so is the size of the last pane. |
| [PV SET HOR PANE PROPERTY](manual/reference/panes.md#pv-set-hor-pane-property) | exact | Scrolls a pane to a row or a position, changes its size, or locks it. The row count is read-only, and so is the size of the last pane. |
| [PV Get vert pane property](manual/reference/panes.md#pv-get-vert-pane-property) | exact | Reads one of these properties. |
| [PV Get hor pane property](manual/reference/panes.md#pv-get-hor-pane-property) | exact | Reads one of these properties. |

### Pictures

| Command | Status | What it does |
|:--|:--|:--|
| [PV Add picture](manual/reference/pictures.md#pv-add-picture) | exact | Puts a picture over the cells, at the active cell, and returns its number. It can come from a picture, a 4D expression or a field. |
| [PV REMOVE PICTURE](manual/reference/pictures.md#pv-remove-picture) | exact | Removes a picture. The numbers of the pictures after it go down by one. |
| [PV Get picture](manual/reference/pictures.md#pv-get-picture) | exact | Returns a picture that lies over the cells. |
| [PV Create picture](manual/reference/pictures.md#pv-create-picture) | adapted | Returns a picture of a range of cells, at twice the screen's sharpness. |
| [PV SET PICTURE PROPERTY](manual/reference/pictures.md#pv-set-picture-property) | exact | Changes the place, size or display of a picture. The size of its data is read-only. |
| [PV Get picture property](manual/reference/pictures.md#pv-get-picture-property) | exact | Reads one of these properties. |

### Printing

| Command | Status | What it does |
|:--|:--|:--|
| [PV PRINT](manual/reference/printing.md#pv-print) | adapted | Prints the document, or writes a PDF file when the destination is a file. No dialog appears. Sets `OK`. |
| [PV PRINT FORMULAS](manual/reference/printing.md#pv-print-formulas) | adapted | Prints the formulas instead of their values. |
| [PV SET HEADER](manual/reference/printing.md#pv-set-header) | exact | Sets one of the six page headers and footers. `#p` is the page, `#P` the number of pages, `#d`, `#D` the date, `#h` the time, `#F` the name of the area. See [Headers](manual/06-files-and-printing.md#headers-and-footers). |
| [PV Get header](manual/reference/printing.md#pv-get-header) | exact | Returns the text of a page header or footer, with its codes. |
| [PV SET PRINT PROPERTY](manual/reference/printing.md#pv-set-print-property) | adapted | Changes the page setup kept in the document: margins in points, repeated rows and columns, orientation, scale, copies, destination. Paper size and dead margins are read-only. |
| [PV Get print property](manual/reference/printing.md#pv-get-print-property) | adapted | Reads one of these properties. |
| [PV Print settings to blob](manual/reference/printing.md#pv-print-settings-to-blob) | adapted | Returns the page setup, to use it in other documents. |
| [PV BLOB TO PRINT SETTINGS](manual/reference/printing.md#pv-blob-to-print-settings) | adapted | Applies a page setup from `PV Print settings to blob`. |

### Selection

| Command | Status | What it does |
|:--|:--|:--|
| [PV SELECT CELL](manual/reference/selection.md#pv-select-cell) | exact | Changes the selection by one cell. |
| [PV Is cell selected](manual/reference/selection.md#pv-is-cell-selected) | exact | Returns 1 when the cell is selected. |
| [PV SELECT RANGE](manual/reference/selection.md#pv-select-range) | exact | Changes the selection by a range. |
| [PV Is range selected](manual/reference/selection.md#pv-is-range-selected) | exact | Returns 1 when all cells of the range are selected. |
| [PV SELECT RANGES LIST](manual/reference/selection.md#pv-select-ranges-list) | exact | Changes the selection by several ranges. The four arrays have the same size. |
| [PV GET SELECTED RANGES LIST](manual/reference/selection.md#pv-get-selected-ranges-list) | exact | Gives the selected ranges. |
| [PV SELECT COLUMNS](manual/reference/selection.md#pv-select-columns) | exact | Changes the selection by whole columns. |
| [PV Is column selected](manual/reference/selection.md#pv-is-column-selected) | exact | Returns 1 when the whole column is selected. |
| [PV SELECT ROWS](manual/reference/selection.md#pv-select-rows) | exact | Changes the selection by whole rows. |
| [PV Is row selected](manual/reference/selection.md#pv-is-row-selected) | exact | Returns 1 when the whole row is selected. |
| [PV Is all selected](manual/reference/selection.md#pv-is-all-selected) | exact | Returns 1 when the whole sheet is selected. |
| [PV SELECT ALL](manual/reference/selection.md#pv-select-all) | exact | Selects the whole sheet, or nothing. |

### Style

| Command | Status | What it does |
|:--|:--|:--|
| [PV Add style](manual/reference/style.md#pv-add-style) | exact | Makes a style sheet and returns its number, or the number of the one that has this name. |
| [PV REMOVE STYLE](manual/reference/style.md#pv-remove-style) | exact | Removes a style sheet. Its cells return to the style of all cells. The three built-in ones stay. |
| [PV SET STYLE NAME](manual/reference/style.md#pv-set-style-name) | exact | Renames a style sheet. |
| [PV GET STYLE LIST](manual/reference/style.md#pv-get-style-list) | exact | Gives the style sheets. |
| [PV SET STYLE PROPERTY](manual/reference/style.md#pv-set-style-property) | exact | Changes one property of a style sheet, and of every cell that uses it. |
| [PV Get style property](manual/reference/style.md#pv-get-style-property) | exact | Returns one property of a style sheet. |
| [PV Add font](manual/reference/style.md#pv-add-font) | exact | Returns the number of a font, for `pv style text font`. |
| [PV REMOVE FONT](manual/reference/style.md#pv-remove-font) | exact | Takes a font out of the document's list. Its cells use the default font. |
| [PV GET FONT LIST](manual/reference/style.md#pv-get-font-list) | exact | Gives the fonts of the document. |
| [PV Add format](manual/reference/style.md#pv-add-format) | exact | Returns the number of a display format, for `pv style format num`. |
| [PV REMOVE FORMAT](manual/reference/style.md#pv-remove-format) | exact | Takes a format out of the document's list. |
| [PV SET FORMAT](manual/reference/style.md#pv-set-format) | exact | Changes a format, and all cells that use it. |
| [PV GET FORMAT LIST](manual/reference/style.md#pv-get-format-list) | exact | Gives the formats of the document. |

### Drag and Drop

| Command | Status | What it does |
|:--|:--|:--|
| [PV SET DRAG SIGNATURES](manual/reference/drag-and-drop.md#pv-set-drag-signatures) | exact | Marks what this area sends when cells are dragged out. An area accepts it when it has one of the same signatures. |
| [PV GET DRAG SIGNATURES](manual/reference/drag-and-drop.md#pv-get-drag-signatures) | exact | Gives these signatures. |
| [PV SET DROP SIGNATURES](manual/reference/drag-and-drop.md#pv-set-drop-signatures) | exact | Sets which signatures this area accepts. |
| [PV GET DROP SIGNATURES](manual/reference/drag-and-drop.md#pv-get-drop-signatures) | exact | Gives these signatures. |
| [PV Get drop info](manual/reference/drag-and-drop.md#pv-get-drop-info) | exact | Returns a detail of the drag in progress or the last drop, in the method for `pv on drag` or `pv on drop`. |
| [PV GET DRAG SOURCE](manual/reference/drag-and-drop.md#pv-get-drag-source) | exact | Gives the area or 4D object where the drag started. |
| [PV GET DROP TARGET](manual/reference/drag-and-drop.md#pv-get-drop-target) | exact | Gives the area where the drop happened. |

### Plugin Property

| Command | Status | What it does |
|:--|:--|:--|
| [PV SET PLUGIN PROPERTY](manual/reference/plugin-property.md#pv-set-plugin-property) | exact | Sets a preference for all areas until 4D quits, such as the size of new sheets. |
| [PV Get plugin property](manual/reference/plugin-property.md#pv-get-plugin-property) | exact | Reads one of these preferences. |

### Tools

| Command | Status | What it does |
|:--|:--|:--|
| [PV RGB to color](manual/reference/tools.md#pv-rgb-to-color) | adapted | Returns a color from its three parts. |
| [PV COLOR TO RGB](manual/reference/tools.md#pv-color-to-rgb) | exact | Gives the three parts of a color. |
| [PV Color to index](manual/reference/tools.md#pv-color-to-index) | adapted | Returns the closest of the 256 palette colors. |
| [PV Index to color](manual/reference/tools.md#pv-index-to-color) | adapted | Returns a color of the palette. |
| [PV SET WINDOW TITLE](manual/reference/tools.md#pv-set-window-title) | exact | Changes the title of the window that a spreadsheet has for itself. An area on a form gives error 14. |
| [PV Get window title](manual/reference/tools.md#pv-get-window-title) | exact | Returns that title. |

### Allowed Input

| Command | Status | What it does |
|:--|:--|:--|
| [PV SET ALLOWED VAR LIST](manual/reference/allowed-input.md#pv-set-allowed-var-list) | exact | Sets which variables formulas may still read. Lists count only while formulas may not call 4D. |
| [PV GET ALLOWED VAR LIST](manual/reference/allowed-input.md#pv-get-allowed-var-list) | exact | Gives this list. |
| [PV SET ALLOWED MET LIST](manual/reference/allowed-input.md#pv-set-allowed-met-list) | exact | Sets which project methods formulas may still call. Lists count only while formulas may not call 4D. |
| [PV GET ALLOWED MET LIST](manual/reference/allowed-input.md#pv-get-allowed-met-list) | exact | Gives this list. |
| [PV SET ALLOWED COM LIST](manual/reference/allowed-input.md#pv-set-allowed-com-list) | exact | Sets which 4D commands formulas may still call. Lists count only while formulas may not call 4D. |
| [PV GET ALLOWED COM LIST](manual/reference/allowed-input.md#pv-get-allowed-com-list) | exact | Gives this list. |
<!-- END compatibility -->
