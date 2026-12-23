# Troubleshooting

## The commands are not there

- Is `View.bundle` directly in `Plugins`, and `Plugins` beside `Project`?
- Restart 4D: plug-ins load when the project opens.
- macOS says that the plug-in cannot be checked: use the package of a release, which is notarized.

## The area stays empty or gray

- The type of the plug-in area must be **%PVArea**.
- The variable must be a longint, and no other object may use it.
- In `On Load`, the area of another form page does not exist yet.

## Error 15, “4D View plug-in area expected”

The reference is 0 or belongs to an area that has closed. A variable of another process has another value: pass the reference as a parameter.

## A cell shows `#BLOCKED!`

The document came from a file and is not trusted. See [Trust](06-files-and-printing.md#trust).

## A cell shows `#NAME?`

No cell, variable or method has that name. An undeclared variable counts as missing in compiled mode. Local variables such as `$x` cannot be used.

## A cell shows `###`

The number is too wide for the column. Double-click the edge of the column header.

## Numbers became text

`PV ARRAY TO CELLS` was called with `conversion` 0. Pass 1 to keep the type.

## A time became a number

It was written with `.value` in ViewKit. Use `.time()`.

## A number is cut, not rounded

Formats of 4D cut decimals. Use `[x]#,##0.00`, or `Rounding` in the formula.

## Old documents do not open

Error 1003: the format of 4D View 2004 cannot be read. See [Old documents](../migration/README.md#old-documents).

## The sheet is slow

- Fill it with arrays, not cell by cell.
- Show many records with [dynamic columns](05-database.md#dynamic-columns).
- A calculated column that reads records should read all it needs with one `SELECTION RANGE TO ARRAY`.
- Filled cells take memory: 100,000 rows of 5 columns about 100 MB, a million rows about 1 GB. Dynamic columns do not.

## Report a problem

Give the versions of 4D and the system, the error number, and the shortest method that shows the problem. A sample workbook helps; take private data out first.

For problems with typing or drawing, start 4D from a terminal with `PV_TRACE=1`. It prints the events that the area gets.
