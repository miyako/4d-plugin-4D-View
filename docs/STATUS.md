# Status

Version 1.0.0, in preparation. Nothing has been released yet.

## Works on macOS

All 170 commands of 2004 and one new one, the editor, printing, ViewKit, the tutorial and the documentation. Checked on 23 December 2026 on Apple silicon:

| Check | How to run it | Result |
|:--|:--|:--|
| Core, files, renderer, editor and command-line tests | `ctest --test-dir View/build` | 8 of 8 |
| The same core tests with address and undefined-behavior sanitizers | build with `-fsanitize=address,undefined` | 70 of 70 |
| Commands and classes in tool4d, interpreted and compiled | `python3 tools/run_4d_tests.py`, then with `--compiled` | pass in 4D 21.3 LTS and 21 R5 |
| Forms, input methods, templates, records, windows, print in 4D | `python3 tools/run_gui_tests.py` | 7 of 7 in 4D 21.3 LTS. Earlier the same day, before the last fixes, `gui_form`, `gui_template` and `gui_print` in 21 R5 and 21.2 |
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

Built and tested on 23 December 2026 with Windows 11 (10.0.26300), Visual Studio 2022 (ClangCL 19.1.5) and 4D 21.2, on an ARM computer that runs the x64 code in emulation. Display at 200%, Japanese system, dark appearance.

The table was made **before** the last fixes: undo in variables and records, undo of New and Open, warnings for workbooks, and `PV Get document report`. With them, GitHub's Windows computer builds the plug-in and passes `ctest` and the 4D tests in tool4d, interpreted (commit `d16a10e`). For the window tests, the compiled tests and the tutorial with these fixes, no results are recorded here yet.

| Check | Result |
|:--|:--|
| `ctest` | 8 of 8 |
| `view_fuzz 60 7` | 13,960 damaged files for each reader, no error |
| `run_4d_tests.py`, interpreted and compiled | pass |
| `run_gui_tests.py` | 7 of 7 at 200%; `gui_form` and `gui_window` also at 100% (4D run as a DPI-unaware process) |
| Tutorial | 29 steps in tool4d and in 4D |
| Imports of `View.4DX` | system DLLs only |
| Clipboard | text, HTML with colors and exact byte offsets, cells with formulas between two areas; text and a bitmap from a .NET program |
| Printing to Microsoft Print to PDF, as a form and with `PV PRINT` | white paper, sharp, right margins |

**Speed**, in emulation: 100,000 rows of 5 columns fill in 409 ms, calculate in 92 ms, save in 0.9 s and open in 1.0 s; a frame takes about 2 ms. A real x64 processor was not measured.

The [handover](WINDOWS-HANDOVER.md#6-done-means) lists what is open.

## Not done

- **Windows, by hand**: 150% scaling and a display of another scale, Fluent UI, a contrast theme, the Microsoft IME, another region, Excel, paper, menus by keyboard, drag and drop, a computer without Visual Studio, 4D 21.3 and a real x64 processor.
- **Release**: the workflows and the Apple secrets are in place, and the read-only check before a release passes for `v1.0.0`. Windows signing waits for [the policy entry](https://github.com/miyako/4d-windows-signing/pull/147). Notarization and the Build workflow have not been run.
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
