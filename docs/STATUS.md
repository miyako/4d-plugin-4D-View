# Status

Version 1.0.0, in preparation. Nothing has been released yet.

## Works on macOS

All 170 commands, the editor, printing, ViewKit, the tutorial and the documentation. Checked on 23 December 2026 on Apple silicon:

| Check | How to run it | Result |
|:--|:--|:--|
| Core, files, renderer, editor and command-line tests | `ctest --test-dir View/build` | 8 of 8 |
| The same core tests with address and undefined-behavior sanitizers | build with `-fsanitize=address,undefined` | 62 of 62 |
| Commands and classes in tool4d, interpreted and compiled | `python3 tools/run_4d_tests.py`, then with `--compiled` | pass in 4D 21.3 LTS and 21 R5 |
| Forms, input methods, templates, records, windows, print in 4D | `python3 tools/run_gui_tests.py` | 7 of 7 in 4D 21.3 LTS; `gui_form`, `gui_template` and `gui_print` in 21 R5 and 21.2 |
| Tutorial | [tutorial](../Samples/ViewTutorial/README.md#check-it) | 29 steps in tool4d and in 4D |
| Number formats against 4D's `String` | recorded in `View/tests/data` | 454 of 462 the same; in 8 cases 4D loses the sign or the number, and View does not |
| Pipeline scripts | `python3 tools/run_pipeline_tests.py` | 240 pass |
| An exported workbook in Excel for Mac | by hand | opens without repair; edited, saved and read again |

`python3 tools/package_local.py` makes a macOS package for tests. It is signed but **not notarized**, so Gatekeeper rejects a downloaded copy. The package was unpacked, its signature checked, and the tutorial run with it in tool4d: 29 steps pass.

### Speed

Apple silicon, release build, sheets of 5 filled columns:

| | 10,000 rows | 100,000 rows | 1,000,000 rows |
|:--|--:|--:|--:|
| Fill | 9 ms | 84 ms | 1.2 s |
| Calculate everything | 2 ms | 20 ms | 322 ms |
| Save as a workbook | 42 ms | 437 ms | 4.8 s |
| Open the workbook | 40 ms | 439 ms | 5.0 s |
| Memory | 10 MB | 106 MB | 1,022 MB |

A frame takes about 1.5 ms at any of these sizes. These numbers are from an earlier build of the same day.

## Windows

**Builds on GitHub's Windows runner, but has never run in 4D there.** In the first run that got through the build, 7 of the 8 native test groups passed, the core, file, renderer and editor tests among them. The eighth, `dialogs`, failed only because Git had changed the line endings of its source files; `.gitattributes` now prevents that. The [handover](WINDOWS-HANDOVER.md) says what to check in 4D.

## Not done

- **Windows**: everything that needs 4D, as above.
- **Release**: notarization and the Build workflow have not been run.
- **Translations**: the Japanese menus and brochure have not been read by a native speaker.
- **`view_export`**, in the migration guide, has not been run in 4D 2004.

## Not tested

- Comparison with the 2004 plug-in, which was not available: the 2004 manuals are the only source
- An Intel Mac
- A real printer: prints went to PDF
- Client/server: templates kept on the server
- Dragging cells by hand in 4D, between areas and to 4D objects
- Converting an old document with 4D View Pro
- LibreOffice
