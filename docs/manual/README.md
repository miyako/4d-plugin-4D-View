# 4D View manual

4D View puts a spreadsheet in a 4D form. People type, calculate, format and print, as in any spreadsheet. Your code fills it from records and arrays, reacts to what people do, and saves it as an Excel workbook.

This plug-in runs in **4D 21 LTS or later**, on macOS (Apple silicon and Intel) and Windows (64-bit). It keeps the command language of the 4D View that came with 4D 2004, so old code runs. If you have such code, start with the [migration guide](../migration/README.md).

![A table of sales, filled from records](images/lesson4_fill.png)

## Chapters

1. [Getting started](01-getting-started.md): install the plug-in and make a first sheet
2. [Concepts](02-concepts.md): areas, cells, formulas, styles, errors
3. [The editor](03-editor.md): what people can do, and how to change that
4. [Events and menus](04-events.md): run your code when something happens
5. [Working with data](05-database.md): records, arrays, linked cells, reports
6. [Files and printing](06-files-and-printing.md): Excel, CSV, PDF, trust, paper
7. [The ViewKit classes](07-viewkit.md): `cs.ViewKit`
8. [Troubleshooting](08-troubleshooting.md)

## Reference

- [Commands](reference/README.md): the 170 of 2004 and one new one, by theme
- [Constants](reference/codes.md)
- [Error codes](reference/errors.md)
- [Compatibility](../compatibility.md) with the 2004 plug-in, command by command

The longer examples in this manual are steps of the [tutorial project](../../Samples/ViewTutorial/README.md), which the plug-in's tests run. The pictures show the sheets they make.
