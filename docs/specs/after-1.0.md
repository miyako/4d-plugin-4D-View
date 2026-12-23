# 4D View after 1.0: specification

**Status:** proposal, 23 December 2026. Nothing here is built yet.
**Extends:** [DESIGN.md](../../DESIGN.md). Where the two disagree about something new, this file wins. Where they disagree about the 170 commands of 2004, DESIGN.md wins.

MUST, SHOULD and MAY have their usual meaning. "Today" means the branch `4d-view-1.0.0` at commit `2e278db`.

## Contents

1. [What is decided](#1-what-is-decided)
2. [Rules for every feature](#2-rules-for-every-feature)
3. [Defects to fix first](#3-defects-to-fix-first)
4. [Undo](#4-undo)
5. [Keep what a workbook holds](#5-keep-what-a-workbook-holds)
6. [ORDA: live columns](#6-orda-live-columns)
7. [Fill an Excel template](#7-fill-an-excel-template)
8. [Pivot tables](#8-pivot-tables)
9. [Formula entry and functions](#9-formula-entry-and-functions)
10. [Editing features](#10-editing-features)
11. [Commands, constants, events and errors](#11-commands-constants-events-and-errors)
12. [Tests and limits](#12-tests-and-limits)
13. [Stages](#13-stages)
14. [Decisions for the owner](#14-decisions-for-the-owner)

## 1. What is decided

| Topic | Decision |
|:--|:--|
| Pivot tables | In. This replaces their exclusion in DESIGN.md 1.3 |
| ORDA | In: entity selections and collections as live columns |
| Excel templates | In: a workbook made in Excel, filled by code |
| Parts of a workbook that View does not understand | Critical: kept, also through edits and undo |
| Accessibility for screen readers | Out of scope for now |
| Still out | Macros that run, Power Query, editing by several people at once, a chart editor, tabs for several sheets |

"Kept through undo" is read here in two ways, and both are required:

- An edit that damages or removes a kept part can be undone, and the part comes back **exactly** as it was.
- **Undo** itself never loses anything: it takes back the last thing the user did, and nothing else.

## 2. Rules for every feature

1. **The old language does not change.** The 170 commands keep their names, parameters, constants, selectors and error numbers. New commands come after selector 171.
2. **Old formulas keep their meaning.** A new spelling or function is tried only where the text fails today.
3. **No silent loss.** Anything that cannot be kept is reported to the user *and* to the code.
4. **One action, one undo step.** Each feature states its step.
5. **Excel's own storage first.** If Excel has a place for something, it is written there. The private part `customXml/4dview/document.xml` holds only what Excel does not know.
6. **Files are not trusted.** New features follow the trust rules of DESIGN.md 22.7: a file never runs a method, and never reads a variable or a record, until the host trusts it.
7. **Commands are the base, ViewKit is the comfortable way.** Everything can be done with `PV` commands; the examples use ViewKit.
8. **English and Japanese** for every text, from the first version.

## 3. Defects to fix first

**Fixed on 23 December 2026, before 1.0.** The table describes the build before that. Section 3.1 says what 1.0 does now.

D1 to D6 were found by running that build, D7 and D8 by reading the code. Most of them break rule 3 or 4, and DESIGN.md 0.1 ("no silent loss"). They SHOULD be fixed **before 1.0 is released**.

| # | What happens today | Correct |
|:--|:--|:--|
| D1 | A1 gets 1, then a cell linked with a variable gets 99 instead of 5. One **Undo** empties A1. The linked cell shows 5, but the variable is still 99 | Undo takes back the 99, in the cell and in the variable. A1 stays |
| D2 | **File > New** replaces a changed sheet without a question, and **Undo** is off afterwards | It asks, or it can be undone. See [U6](#42-rules) |
| D3 | Type, save, **Undo**: the document counts as not modified, although it differs from the file. An area that asks before it closes will not ask | Modified means "differs from what was saved" |
| D4 | A formula with a name that points to another sheet (`=SUM(B2:B3)*Rate`) opens as `#NAME?`. The formula and its last value are gone from the saved file, without a warning | Formula and last value are kept |
| D5 | These disappear on opening, without a warning: frozen panes, filter, tables, links, outline levels, sheet protection, tab color, the name of the sheet, mixed fonts in a cell | At least a warning in 1.0; kept from 1.1 |
| D6 | `Rates!A1` is written back although the sheet `Rates` is not in the new file | From 1.1 the sheet is kept. In 1.0: write the value only |
| D7 | Code gets no message about what was lost | See [`PV Get document report`](#54-the-report) |
| D8 | **Edit > Fill** does not send `pv on cell value changed`, so a method that checks values never sees the change | One event with column 0 and row 0, as [the decisions](../../contracts/compatibility-decisions.md) say |

D1 applies in the same way to linked fields, live columns and controls in cells: the code wrote them without making an undo step.

### 3.1 What 1.0 does now

| # | Now | Left for 1.1 |
|:--|:--|:--|
| D1 | A step keeps what it wrote outside the sheet, and rules U1 to U5 and U9 apply. Error 1015 | A record that is not the current one, or not in the selection, counts as a conflict |
| D2 | New and Open are steps. Where undo is off, they ask | |
| D3 | Saving marks every other state of the document as changed | |
| D4 | The formula and its value stay. The file gets the value, and the private part the formula | Calculated from the kept sheet (5.6) |
| D5 | A warning for each. The name of the sheet is kept. Shapes, sparklines and macros are named too | Kept (5) |
| D6 | The value only | Kept (5) |
| D7 | `PV Get document report`, selector 172, and `$area.report`. `kept` is always empty | `kept`, and changes after an edit |
| D8 | One event with column 0 and row 0 | |

A workbook opened from `.xlsm`, `.xltx` or `.xltm` has no name afterwards, because Excel does not open an `.xlsx` under those names.

## 4. Undo

### 4.1 Today

A step is a copy of the whole sheet that shares its unchanged blocks, so it is cheap and exact. This design stays. Its gap is everything **outside** the sheet: variables, fields, records, arrays, the rest of the workbook and the document itself.

### 4.2 Rules

| | Rule |
|:--|:--|
| **U1** | Every change by the user makes exactly one step. That includes linked cells, live columns, check boxes, radio buttons, menus and combo boxes in cells. A push button makes none: its method decides |
| **U2** | A step holds the sheet before the change **and** a list of outside writes: target, value before, value after |
| **U3** | Before undo writes to a target, it reads it. If the value is not the one that this step wrote, somebody else changed it: undo writes nothing, keeps the step, and says which cell and why |
| **U4** | A step is taken back completely or not at all. All targets are checked first. If a write then fails, those already done are put back |
| **U5** | Records are found by primary key, never by their place in the selection. A deleted or locked record is a conflict, as in U3 |
| **U6** | **File > New** and **Open** by the user are steps that hold the document they replaced. `PV OPEN DOCUMENT` and `PV BLOB TO AREA` still empty the list. `PV EXECUTE COMMAND` follows 4.4, because a method of `PV ON COMMAND` uses it to pass a command on |
| **U7** | Saving does not touch the list. The document remembers which state was saved, so "modified" is right after any undo or redo |
| **U8** | Kept parts, pivot tables, filters, rules, comments and links belong to the sheet that a step copies |
| **U9** | Redo follows the same rules |

### 4.3 What a step stores

```cpp
struct OutsideWrite {
    enum class Kind { variable, arrayItem, field, entity, collectionItem } kind;
    std::string name;                    // variable, array or attribute path
    std::int32_t table = 0, field = 0, row = 0;
    Value key;                           // primary key of the record
    Value before, after;
};
struct Step {
    Sheet sheet;
    std::vector<OutsideWrite> writes;
    std::unique_ptr<Document> replaced;  // only for New and Open
    std::string label;
    bool program = false;
    std::uint64_t state = 0;             // compared with the state that was saved
};
```

The core stores and checks this list but never calls 4D. The writes go through `Host`, without a lock on the area, as `assign()` does now.

A table without a primary key, or a record inside a transaction that was cancelled, cannot be found again reliably. Such a write is marked, and U3 refuses to undo it.

### 4.4 Steps made by code

The present rule stays the default: code alone makes no step, and code after a user action makes one. New is a named group:

```4d
$area.undoStep("Import prices"; Formula(import_prices($area)))
```

Everything inside is one step called "Import prices", also when the user has done nothing before. If the formula throws an error, the group is taken back. Groups may be nested; only the outer one makes a step.

### 4.5 Events

Undo does not send `pv on cell value changed`, as today. A new event `pv on undone` (101) comes after undo or redo, so that code can update what it calculated itself. Old projects do not listen to it and see no difference.

### 4.6 Memory

100 steps stay the limit. In addition the list has a limit of 256 MB that the host can change. When it is full, the oldest steps go. The step for the change being made is never dropped, and neither is a step that holds a replaced document while it is the newest one.

### 4.7 Accepted when

- D1, D2 and D3 are tests that pass.
- A random test makes 10,000 changes of all kinds, undoes them all and gets the first document back, cell for cell, with the same variables, records and kept parts. Then it redoes them all.
- A record changed by another process between edit and undo is not overwritten, and the user is told.
- A change to one cell of a sheet of 100,000 rows makes a step of less than 1 MB.

## 5. Keep what a workbook holds

### 5.1 Principle

View edits **one sheet** of a workbook and gives back the rest. A user who opens a file from a colleague, changes one number and saves it MUST NOT destroy anything else.

### 5.2 Three kinds of content

| Kind | Examples | Treatment |
|:--|:--|:--|
| **Understood** | Values, formulas, formats, borders, pictures, page setup; later rules, filters, comments, links, pivot tables | Read into the document and written from it |
| **Kept, tied to cells** | Charts and shapes, tables, slicers, sparklines, outline levels, frozen panes, protection, mixed fonts in a cell, and "understood" things in a form that View does not know | The XML is kept together with its cell range. The range moves when rows and columns move |
| **Kept, not tied to cells** | Other sheets, theme, custom XML, connections, macros, printer settings | The bytes are kept unchanged, except for references as in 5.5 |

### 5.3 How it is stored

```cpp
struct Package {                                    // never changes after loading; shared by all undo steps
    std::map<std::string, Bytes> parts;             // compressed, as in the file
    std::string sheetPart, sheetName;
};
struct KeptItem { std::string element; Range range; std::string xml; std::vector<std::string> relations; };

// in Sheet, and therefore restored by undo:
std::shared_ptr<const Package> package;
std::vector<KeptItem> kept;
std::vector<StructureChange> structure;             // inserted, deleted and moved cells since loading
```

Because `Package` never changes, a hundred undo steps share one copy. Because `kept` and `structure` are part of `Sheet`, undo brings back a deleted chart and its exact place without special code.

**Numbers into shared lists.** Kept sheets refer to styles, fonts, differential formats and shared texts by number. The writer therefore MUST keep the original `styles.xml` and `sharedStrings.xml` and only **add** entries at the end. A cell whose style the user did not change keeps its original style number, so that gradients, theme colors and diagonal borders survive too.

### 5.4 The report

`PV Get document report(area) : Object`, in ViewKit `$area.report`:

```json
{
  "sheets": [{"name": "Sales", "edited": true}, {"name": "Rates", "edited": false}],
  "kept":   [{"kind": "chart", "range": "D2:H12"}, {"kind": "comments", "count": 4}],
  "lost":   [{"kind": "signature", "reason": "The document changed"}],
  "warnings": []
}
```

- After opening, `lost` says what saving *would* lose. After an edit that removed something, it is brought up to date.
- `kind` is a fixed word for code; texts for people are translated.
- The user sees a message only if `lost` is not empty. Keeping things needs no message.

### 5.5 References from kept parts

Rows inserted in the edited sheet move cells that other parts point to: formulas on other sheets, chart data, names, rules, tables and pivot sources.

- The changes are recorded in `structure` and applied to those references **when the file is written**, in order. Undo makes the record shorter, so nothing has to be reversed.
- References are changed with the Excel parser of the formula engine, never by searching text.
- If a reference cannot be read, the part stays unchanged and is listed under `warnings` with its name.
- If the cells it points to were deleted, it becomes `#REF!`, as in Excel.
- The workbook is marked to be calculated again when Excel opens it, because results on kept sheets may be old.

### 5.6 Formulas that read other sheets

- `=Rates!A1` and names on other sheets are calculated from the values in the kept sheet. Those sheets are read-only and are read when first needed.
- If a formula cannot be calculated, it stays with its text and its last value (D4). It is never replaced by an error.
- Links to other **files** are never followed. The last value stays.

### 5.7 Edits that touch kept parts

| The user | Result |
|:--|:--|
| Changes a value | Kept parts stay |
| Inserts or deletes rows beside a chart | The chart moves as its own setting says |
| Deletes all rows of a table or a chart's place | The item goes with them. Undo brings it back |
| Edits a title of an Excel table | The title in the table's definition changes too, or Excel would repair the file |
| Sorts a range with comments or links | They move with their cells |
| Does something that would break a kept part, such as inserting cells through half a table | The command is refused with error 1012 and says why |

Kept charts and shapes are drawn as a frame with their name, so that the user knows that something is there. Drawing real charts is not part of this specification.

### 5.8 Exceptions

| Content | Treatment | Why |
|:--|:--|:--|
| Digital signature | Removed, reported | It is not valid after a change |
| Calculation chain | Removed, not reported | Excel builds it again |
| Macros (`.xlsm`) | Kept as bytes, never run. Saving as `.xlsx` drops them and reports it | The file name must fit the content |
| Encrypted workbook | Refused, as today | |

`.xlsm` MUST be saved with the content type for macros. Until then, saving to that extension is refused.

### 5.9 Choosing the sheet, and a clean copy

```4d
$area.open($file; {sheet: "Rates"})        // default: the active sheet
$area.save($file; {clean: True})           // only this sheet, nothing kept
```

A clean copy matters for privacy: a workbook can hold hidden sheets and old pivot data that should not go to a customer.

`PV Area to blob` returns the same bytes as saving, so kept parts are in the BLOB too. `File > New` and `$area.clear()` drop them. Exporting a range never includes them.

### 5.10 Accepted when

- A set of workbooks from Excel for Mac and Windows, LibreOffice and Google Sheets is opened, one cell is changed, and it is saved. All parts that are not tied to the change are the same, compared by their XML content. Excel opens every file without a repair message.
- The same after 20 random structural changes, and after undoing them all.
- D4 to D7 are covered by tests that pass.
- A 10 MB workbook opens in no more than 1.5 times the time it takes today.
- The fuzz test covers the new readers.

## 6. ORDA: live columns

### 6.1 What it does

Today, `.fill()` copies entities into cells, and live columns show only classic fields, arrays and calculated values. New: an entity selection or a collection is shown **without copying it**, and edits are saved in the entity.

```4d
$area.live(ds.Invoice.query("paid = :1"; False).orderBy("dueDate"); [\
	{path: "number"; title: "No."; width: 70}; \
	{path: "customer.name"; title: "Customer"; width: 180}; \
	{path: "dueDate"; title: "Due"; format: "short"}; \
	{path: "amount"; title: "Amount"; format: "###,##0.00"; align: "right"}; \
	{path: "comment"; title: "Comment"; editable: True}])
```

The columns have the same description as in `.fill()`, plus `editable`, which is **False** by default. As with dynamic columns today, live columns start at A1, their titles are in the column headers, and normal cells and formulas may stand beside them.

### 6.2 Behavior

| Topic | Rule |
|:--|:--|
| Reading | 100 rows at a time, as they are shown, in one request for all columns, related attributes included |
| Sorting by a click | Makes a new, ordered selection and shows it. The caller's object is not changed |
| Current data | `$area.liveData` returns the object that is shown, in its present order |
| Selected rows | `$area.liveSelected` returns the entities or items of the selected rows |
| After the data changed | `$area.refresh()`; `PV UPDATE DYNAMIC AREA` and `PV REDRAW` do the same |
| Another object | Call `.live()` again. Widths and formats that the user changed stay if the paths are the same |
| Paths that do not exist | Error in `.errors`, and nothing is shown |
| Pictures, objects | A picture is shown. Objects and BLOBs show nothing |
| Mixed with classic dynamic columns | Refused with error 1013 |

### 6.3 Saving an edit

1. The text is converted to the type of the attribute. If that is not possible, the entry stays open.
2. `pv on cell value changed` comes first, as for linked cells today. `True` cancels the edit.
3. The entity is loaded again by its primary key, the attribute is set, and the entity is saved.
4. If saving fails (locked, changed by someone else, refused by code in the data class), the cell shows the stored value again and the user sees the reason. Nothing is forced.
5. The write goes into the undo step (U2). Undo saves the entity in the same way and with the same checks.

A path through a relation (`customer.name`) is read-only, even with `editable: True`: changing it would rename the customer in every invoice. An item of a collection is changed in place; a shared collection is changed inside `Use`.

### 6.4 How the plug-in reads it

The plug-in keeps a reference to a small ViewKit object, the **source**, and calls its functions through the SDK (`PA_ExecuteObjectMethod`):

| Function | Returns |
|:--|:--|
| `count()` | Number of rows |
| `read(first; count)` | A collection with one collection of values for each column |
| `write(row; column; value; expected)` | `{success; message; key; before; after}` |
| `order(column; ascending)` | A new source |

This keeps ORDA out of the C++ code, and any project can write its own source class with these four functions, for example for a web service.

**Prototype first.** Three things must be proved in 4D 21 before the rest is built: that a function of a component's class can be called this way while the area draws; that the reference stays valid for the life of the form; and that it is safe when the form closes during a call. If the first fails, the source goes through a project method, as calculated columns do today.

### 6.5 Files

A saved workbook holds the **values** shown, as with dynamic columns today, and the paths, but never the query or the keys. After opening, the cells are normal cells until code calls `.live()` again.

### 6.6 Accepted when

- 1,000,000 entities show their first page in less than 200 ms locally, and only the pages that were shown were read.
- Another user's change is never overwritten, by an edit or by undo.
- Interpreted, compiled, local and client/server tests pass.

## 7. Fill an Excel template

### 7.1 What it does

A designer makes an invoice in Excel, with logo, fonts and print setup. Code supplies the data.

```4d
$area:=cs.ViewKit.Area.new()
$area.open(File("/RESOURCES/invoice.xlsx")).merge({customer: $invoice.customer; number: $invoice.number; items: $invoice.lines})
$area.print({file: $pdf})
$area.close()
```

`.merge()` is not called "template", because View already has templates: the saved form areas of **Save As Template**.

### 7.2 Markers

| In the cell | Result |
|:--|:--|
| `{{number}}` alone | The value with its type. The cell's format applies |
| `Invoice {{number}} of {{date}}` | Text. Numbers and dates are written in the user's format |
| `{{customer.address.city}}` | Follows the path, relations included |
| `{{items.product}}`, where `items` is a collection or an entity selection | The **row** is repeated for each item |
| `{{items.#}}` | The number of the item, from 1 |
| `\{{` | The two braces as text |

Markers are paths, not expressions: they never call a method or a formula, so a template from outside cannot run code. The data is text, too. A value such as `=1+1` stays text.

A marker works in a cell, in headers and footers, and in the name of the sheet. A picture is fitted into its cell or merged cells.

### 7.3 Repeated rows

- Rows with markers of the same list, one below the other, are repeated together as one block.
- For a block with other rows in it, give the rows in Excel a **name** equal to the path, here `items`. The name decides.
- A list inside a list (`orders` with `items`) works with names, up to three levels.
- Formats, heights, merged cells, borders and rules are repeated with the row.
- Everything below moves down: totals, pictures, page breaks and the print area.
- A formula inside the block refers to its own row. A formula outside that covers the block, such as `=SUM(E12:E12)`, grows to cover all repeated rows.
- An empty list leaves one empty row, so that totals still have a range. `{emptyRows: "remove"}` removes it.

### 7.4 Result and errors

`.merge()` works on the open document and is one undo step. Afterwards:

- A path that does not exist leaves its marker in place and adds an error with the cell and the path. A path that exists but is null gives an empty cell.
- With `{strict: True}` any error takes back the whole merge.
- `$area.markers()` lists the markers of a template, so that a project can check it before use.

Other sheets of the template are kept (section 5). Markers in them are not filled, and the report warns about that.

### 7.5 Accepted when

- An invoice, a price list with groups and a delivery note with pictures, all made in Excel, are filled and look right in View, in Excel and in the PDF.
- 10,000 repeated rows of 10 columns take less than one second.
- A template with `=`, `+`, `-` and `@` at the start of data values gives no formula in any cell.

## 8. Pivot tables

### 8.1 Scope

| In | Not in |
|:--|:--|
| Row, column, value and filter fields | Calculated fields and items |
| Sum, count, average, minimum, maximum, count of different values | Data models and connections to other databases |
| Dates by year, quarter, month and day | Slicers and timelines (kept, not shown) |
| Subtotals, grand totals, percent of the total, of the row and of the column | Pivot charts (kept, not shown) |
| Sorting by name or by value, the first *n* | Free grouping of items by hand |
| Refresh, and the rows behind a number | Editing values inside the pivot table |

### 8.2 Sources

| Source | Refresh |
|:--|:--|
| A range or an Excel table in the edited sheet or a kept sheet | Reads the cells again |
| A collection or an entity selection | Code supplies it again, or the live columns of this area are used |
| Classic records | Through arrays or a collection |

The source is read into a **cache** inside the document. The pivot table is calculated from the cache, so it works offline and after the records changed, until somebody refreshes it. For large tables, code should let the database do the first grouping and pass fewer rows.

### 8.3 In code

```4d
$pivot:=$area.pivot("G3"; ds.Sales.all(); {\
	rows: ["region"; "product"]; \
	columns: [{path: "day"; by: "month"}]; \
	values: [{path: "amount"; function: "sum"; format: "###,##0"; title: "Sales"}]; \
	filters: [{path: "year"; value: 2026}]; \
	totals: "both"})
$pivot.refresh(ds.Sales.all())
$rows:=$pivot.details("H5")     // the source rows behind this number, as a collection
$pivot.remove()
```

`details` returns copies of the cached values. For entities, the primary key is included if the option `{keys: True}` was given, so that code can open the record.

### 8.4 For the user

- **Insert > Pivot Table…** suggests the range around the active cell.
- A panel beside the sheet lists the fields. The user drags them to four boxes: rows, columns, values, filters. Every box can also be filled with a menu, without dragging.
- A click on a group opens or closes it. A double-click on a number shows its rows in a window.
- The panel appears only when a pivot table is selected. An area property hides it, for sheets that people should only read.

### 8.5 In the sheet

- The result is written as normal, locked cells, so printing, copying, export and old commands (`PV Get cell num value`) work without change.
- Formulas may refer to these cells. `GETPIVOTDATA` finds a number by its names and keeps working when the table changes its size.
- If a refresh needs more cells and would write over others, it is refused with error 1014, names the cells, and leaves the old result. It never writes over data.
- Rows cannot be inserted through a pivot table.
- Creating, changing and refreshing are one undo step each. The cache is shared between steps, so ten changes of the layout do not store the data ten times.

### 8.6 In the file

- A pivot table is written as a **real Excel pivot table**, with its cache, so that Excel can change it. A range source keeps its reference. Data from 4D is stored in the cache only, and Excel cannot refresh it: Excel's own message says so.
- The cache can hold more than the sheet shows, for example every salary behind an average. `{storeData: False}` writes the result without the cached rows. The manual MUST explain this, and a clean copy (5.9) never contains them.
- Pivot tables from Excel that use only what 8.1 lists become live in View. Others are kept and shown with their last values, and the user is told that they cannot be changed here.

### 8.7 Accepted when

- 60 pivot tables made in Excel give the same numbers in View, cell for cell, empty cells and dates included.
- Pivot tables made in View open in Excel without repair, and Excel's refresh gives the same numbers.
- 100,000 source rows with two row fields and one column field are calculated in less than 300 ms.

## 9. Formula entry and functions

### 9.1 Typing as in Excel

Today `=SUMIF(A1:A2;">5")` works, but `=sumif(…)` in small letters gives no result and commas between parameters are an error.

One trap decides the design: **the two programs calculate in a different order**. `=2*3^2` is 36 in View, which works from left to right as in 2004, and 18 in Excel. Text may therefore not simply be read with other separators.

When the user finishes an entry, or ViewKit's `.formula` is set:

1. The text is read as today. If that works, nothing changes.
2. If it fails, it is read with Excel's rules, including Excel's order of calculation.
3. If that works, it is stored in View's own notation, with parentheses where the order differs. `=sum(a1,2*3^2)` becomes `=Sum(A1;2*(3^2))`, and that is what the user sees in the cell afterwards.
4. If both fail, the first error is shown, as today.

Commands of 2004, such as `PV SET CELL FORMULA`, stay strict and return error 66 as they do now.

**Names.** An unknown name followed by a parenthesis is looked up in this order: function of 4D View, Excel function known in 1.0 in capitals, project method, 4D command, then any Excel function in any case. So a project method called `sumifs` still wins over the new function.

### 9.2 New functions

| Group | Functions |
|:--|:--|
| Conditions | `SUMIFS`, `COUNTIFS`, `AVERAGEIFS`, `MAXIFS`, `MINIFS`, `IFS`, `SWITCH`, `IFNA`, `XOR` |
| Text | `TEXTJOIN`, `SEARCH`, `REPLACE`, `PROPER`, `CHAR`, `CODE` |
| Dates | `NETWORKDAYS`, `WORKDAY`, `DATEDIF`, `WEEKNUM`, `ISOWEEKNUM`, `DAYS` |
| Lists and lookup | `XMATCH`, `OFFSET`, `ROWS`, `COLUMNS`, `RANK.EQ`, `SUBTOTAL`, `AGGREGATE`, `GETPIVOTDATA` |
| Finance | `NPV`, `IRR`, `IPMT`, `PPMT` |

`FILTER`, `SORT`, `UNIQUE`, `SEQUENCE` and `LET` return several cells or need a new kind of evaluation. They are kept with their last value (5.6), and may come later.

All functions, those that exist today without being documented included, get an entry in the insertion menu and in the manual, in both languages.

### 9.3 While typing

A list of matching functions and names appears after `=` and two letters. The parameters of the current function are shown below the cell. Tab accepts, Escape closes. With an input method in use, the list waits until the text is confirmed.

### 9.4 Accepted when

- Every new function is compared with Excel on at least 20 cases, errors and empty cells included.
- All formulas in the present tests give the same results as before.
- 500 formulas copied from Excel, half of them with mixed operators, give Excel's results after typing.

## 10. Editing features

Each is one undo step, is saved where Excel saves it, and can be done by code.

### 10.1 Fill handle

A small square at the corner of the selection. Dragging copies, or continues a series: numbers with a constant step, dates by day, workday, month or year, weekday and month names in English and Japanese, and texts that end in a number. Command (Ctrl on Windows) changes between copy and series. A double-click fills down as far as the column beside it. An area property turns the handle off. Areas that open documents or run code of 2004 show it too, because it adds no new kind of event: the value event comes once, with column 0 and row 0 (D8).

### 10.2 Conditional formats

Rules by value, text, date, formula, first or last *n*, above average, duplicate; color scales, data bars and icons. The order and "stop if true" work as in Excel. The result lies over the cell's own style and is never written into it: `PV Get cell property` returns the cell's own value, as before.

```4d
$area.range("D2:D500").rule({when: "<"; value: Current date; color: "#C00000"; bold: True})
```

### 10.3 Input rules

A list, whole or decimal number, date, time, length or formula, with a message and one of three reactions: refuse, warn, inform. Lists show a menu in the cell. Rules apply to what the **user** types and pastes, not to code, as locked cells do today. They are checked before `pv on cell value changed`. A paste that breaks a rule is refused as a whole and names the first cell.

### 10.4 Filters

Buttons in the title row: choose values, a condition or a color. Hidden by a filter and hidden by the user are two separate states, so removing the filter does not show rows that the user hid. `SUBTOTAL` counts only rows that the filter shows. Live columns filter their source: an entity selection gets a query, and the caller's object is not changed. Classic dynamic fields have no filter button, because it would change the current selection of the process.

### 10.5 Totals for the selection

Sum, average, count, smallest and largest of the selected cells, in a line at the bottom. It is **off** by default in areas on forms, so that old forms keep their layout, and on in windows. Large selections are calculated in pieces, so that typing never waits.

### 10.6 Comments and links

Simple comments are shown on hover and edited in a small box. Threads of newer Excel versions are kept and shown as text, but not changed. A link to a web address opens after a click with Command (Ctrl); `http`, `https` and `mailto` only. In a document that is not trusted, the address is shown first and the user must agree. Links that start with `4d:` never leave View: they send the new event `pv on link` (102), so that code can open a record.

### 10.7 Frozen panes

Excel's frozen panes are read as a locked splitter and written back as frozen panes. No new user interface.

## 11. Commands, constants, events and errors

### 11.1 New commands

`PV Get document report` is 172 and exists in 1.0. The others follow in this order. Selectors are never reused.

| Command | Section |
|:--|:--|
| `PV Get document report(area) : Object` | 5.4 |
| `PV SET DOCUMENT OPTIONS(area; options)` | 5.9: sheet, clean copy |
| `PV BEGIN UNDO STEP(area; label)`, `PV END UNDO STEP(area; keep)` | 4.4 |
| `PV SET DATA SOURCE(area; source; columns)`, `PV Get data source(area) : Object` | 6 |
| `PV MERGE DATA(area; data; options)`, `PV Get merge markers(area) : Collection` | 7 |
| `PV SET PIVOT(area; name; definition)`, `PV Get pivot(area; name) : Object`, `PV REFRESH PIVOT(area; name; data)`, `PV DELETE PIVOT(area; name)` | 8 |
| `PV SET RANGE RULES(area; left; top; right; bottom; kind; rules)`, `PV Get range rules(…) : Collection` | 10.2, 10.3 |
| `PV SET FILTER(area; left; top; right; bottom; filter)`, `PV Get filter(area) : Object` | 10.4 |
| `PV SET CELL NOTE(area; column; row; note)`, `PV Get cell note(…) : Object` | 10.6 |

New commands take objects for their options, so that a new option needs no new command. An unknown key in an object is an error, not ignored: a typing mistake must not go unnoticed.

All commands stay cooperative, as today. `PV BEGIN UNDO STEP` without its end is closed when the method that started it returns to 4D's event loop.

### 11.2 Events, properties and errors

| Kind | Value | Meaning |
|:--|--:|:--|
| Event | 101 | `pv on undone` |
| Event | 102 | `pv on link` |
| Area property | 100 | `pv show fill handle` |
| Area property | 101 | `pv show selection totals` |
| Area property | 102 | `pv show pivot panel` |
| Error | 1012 | This would damage a part of the workbook that is kept |
| Error | 1013 | Live columns cannot be mixed with linked columns |
| Error | 1014 | The pivot table needs cells that are in use |
| Error | 1015 | The value was changed elsewhere and cannot be undone |
| Error | 1016 | The value breaks an input rule |
| Error | 1017 | A marker of the template has no data |

These values are free in `contracts/` today. They MUST be entered there before any code uses them, and the generators run again.

### 11.3 Where the code goes

| Layer | New |
|:--|:--|
| `core` | `Undo` (steps and outside writes), `Rules`, `Filter`, `Pivot` (pure calculation), `Merge` |
| `formula` | Functions, entry with Excel's rules, moving references on other sheets |
| `codec` | `Package` (kept parts), `Styles` (adding to the original), rules, comments, pivot tables |
| `commands` | The commands of 11.1; new functions in `Host` for sources and outside writes |
| `render`, `ui` | Frames for kept charts, fill handle, filter buttons, completion list, pivot panel |
| `plugin` | Object parameters, calls to a source |
| `ViewKit` | `Pivot` and `Source` classes; new functions in `Area` and `Range` |

`core` still knows neither 4D nor the screen. `viewctl` gets `report`, `merge` and `pivot`, so that these can be tested without 4D.

## 12. Tests and limits

**On both systems, for every stage:** native tests with sanitizers, the fuzz test for each new reader, tool4d interpreted and compiled, form tests in 4D, and a new lesson in the tutorial with its check.

**With Excel:** files are opened in Excel for Mac and Windows, and any repair message is a failure. Test workbooks are made in Excel by us. No customer files are put in the repository.

**Compatibility:** the tests of 1.0 run unchanged in every stage. A test may change only if [the decisions](../../contracts/compatibility-decisions.md) change with it.

| Limit | Value |
|:--|:--|
| Speed of filling, calculating, opening and saving a plain sheet | No more than 10% slower than 1.0 |
| Kept package, uncompressed | 512 MB, with the same protection against damaged archives as today |
| Pivot cache | 1,000,000 rows |
| Repeated rows of a template | The sheet's 1,048,576 rows |

The times in this document are targets. None has been measured, except where "today" is written.

## 13. Stages

| Stage | Contents | Depends on |
|:--|:--|:--|
| **1.0** | Defects D1 to D8, as far as section 3 asks for 1.0 | |
| **1.1: nothing gets lost** | Undo (4), kept parts (5), formula entry and functions (9.1, 9.2), fill handle (10.1), frozen panes (10.7) | 1.0 |
| **1.2: business documents** | ORDA (6), templates (7), completion list (9.3), rules, filters, totals, comments and links (10.2 to 10.6) | Undo and kept parts |
| **1.3: analysis** | Pivot tables (8) | Undo, kept parts, ORDA sources |

Undo and kept parts come first, because every later feature stores its data in them. Building pivot tables earlier would mean building their undo and file handling twice.

Two prototypes come before their stage: calling a source object from the plug-in (6.4), and a pivot table written by View that Excel accepts and refreshes (8.6). If one fails, this specification is changed before the stage starts.

**A stage is finished** when its "accepted when" lists are met on macOS and Windows, the manual, the reference and the migration guide describe it in English, the interface is in both languages, and `docs/STATUS.md` says what was not tested.

## 14. Decisions for the owner

Work can start with the proposals in the middle column. Changing one later costs most where it says so.

| Question | Proposal | Cost of changing it later |
|:--|:--|:--|
| May undo write to records? | Yes, with the checks of U3 to U5. An area property can forbid it, and then undo stops at that step | Medium |
| Is a live column editable by default? | No. Each column must allow it | High: it would open existing forms to edits |
| Is the data behind a pivot table saved in the file? | Yes, as Excel does, with a way to turn it off | Medium |
| Should tabs for several sheets come after 1.3? | Decide after 1.1, when other sheets are already kept and readable | Low |
