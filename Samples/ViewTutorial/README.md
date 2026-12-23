# Tutorial project

Ten lessons for 4D View. Each step shows its code beside the sheet it makes. The sheet is live: type in it, format it, use its menus.

| Lesson | Steps |
|:--|:--|
| 1. A first sheet | with ViewKit, with PV commands, types |
| 2. Formulas | calculate, `$` and names, your methods |
| 3. Appearance | styles, borders, formats, style sheets |
| 4. Sheets from data | a table, sort, arrays, a report |
| 5. Dynamic columns | fields, calculated columns |
| 6. Links and controls | variables, controls |
| 7. The editor | everything on, a viewer, panes |
| 8. Events | check entries, menus |
| 9. Files and printing | save, export, in a field, print to PDF |
| 10. Errors and speed | two ways to check, a fast loop |

## Open it

You need 4D 21 LTS and a copy of the whole repository, because the project uses ViewKit from its source.

1. Create the folder `Samples/ViewTutorial/Plugins` and copy `View.bundle` there (on Windows, the folder `View` from `View/View-test/Plugins`).
2. Open `Project/ViewTutorial.4DProject` in 4D.

The window opens by itself. To open it again, run the method `tutorial_open`.

Each step is a project method, `lesson<number>_<name>`. Copy one into your own project to start from it. Files that lessons write go to `Output`.

## Check it

`tutorial_check` runs every step that needs no window, compiles the project and prints `PASS` or `FAIL`. It also writes each sheet to `Output/check`, from which `tools/render_images.py` makes the pictures of the manual. In this folder:

```bash
"/Applications/4D 21.3 LTS (100719)/tool4d.app/Contents/MacOS/tool4d" --opening-mode interpreted --startup-method=tutorial_check --create-data "--data=$PWD/Data/check.4DD" "--project=$PWD/Project/ViewTutorial.4DProject"
```

`tutorial_form_check` runs the steps in the window, in 4D, and writes a picture of each lesson to the `Logs` folder beside the data file:

```bash
open -n -a "/Applications/4D 21.3 LTS (100719)/4D.app" --args --project "$PWD/Project/ViewTutorial.4DProject" --opening-mode interpreted --user-param tutorial_form_check
```
