# Windows handover

For the agent, or person, who takes over on **Windows**. The plugin is complete and tested on macOS.
On Windows it builds and passes the automated checks of section 2 since 23 December 2026.
Checks by hand are open: [section 6](#6-done-means) has the state.

Read first: [AGENTS.md](../AGENTS.md) and [SKILL.md](../SKILL.md) for the repository's rules, then
[DESIGN.md](../DESIGN.md) as needed. [STATUS.md](STATUS.md) says what is tested.

## Ground rules

- Do not run the **Build** release workflow, create releases or tags, or touch credentials or the
  signing policy. Each needs the owner's explicit approval.
- Never edit `.github/workflows/{bump-version,test,release}.yml` by hand. They are generated:
  `python scripts/generate_plugin_pipeline.py --config .github/plugin-pipeline.json --output . --check`.
- Work on a branch. Commit or push only when the owner asks.
- After changing shared code (`core`, `formula`, `codec`, `commands`, `render`, `ui`, `PluginArea.cpp`,
  `SdkHost.cpp`), say in the pull request that macOS must be tested again. You cannot run its form tests.
- The 4DX may import system DLLs only. Load anything else at run time, as `HostWin.cpp` does with
  `winspool.drv`.
- Answer 4D's questions without a lock: never call 4D while `Area::mutex` is held.

## 1. Build

You need Visual Studio 2022 with **C++ Clang tools for Windows** (ClangCL), CMake 3.21 or later,
Git, Python 3.12 or later and 4D 21 LTS.

```powershell
git submodule update --init --recursive
./tools/build-windows.ps1
```

or

```powershell
cmake -S View -B View/build -A x64
cmake --build View/build --config Release --parallel
```

The result is `View/View-test/Plugins/View/Contents/Windows64/View.4DX`. Configuration downloads the
pinned Skia archive and checks its SHA-256. Set `SKIA_ARCHIVE_DIR` to build offline. A computer that built
4D Draw has the same archive in `Draw/build/_deps`.

The build files come from 4D Draw, where they work with Visual Studio 2022 (ClangCL 19.1.5).
Look here first if the build fails:

| Suspect | Where | Why |
|:--|:--|:--|
| Compiler errors | `View/src/plugin/HostWin.cpp`, `View/src/cli/Files.cpp`, `wmain` in `View/src/cli/main.cpp` | Checked with mingw's headers only |
| ICU | `View/src/render/Icu_win.cpp`, `View/cmake/icu.rc.in` | The archive's ICU functions end in `_skiko`. The data is embedded as the resource `ICUDTL` in every program. Without it text has no line breaks, or the first text call fails |
| Linker map | `linkmap.rsp`, `View/cmake/CollectMap.cmake` | The Visual Studio generator drops a literal `/MAP` with ClangCL |
| Long string literals | `StringsData.inc` | Split for MSVC's limit |
| C runtime | `CMAKE_MSVC_RUNTIME_LIBRARY` | Must be `/MT` in every configuration, like the Skia archive |

What the first Windows build needed:

- `PA_long32` is `long` on Windows and `int` on macOS, so `std::min` with an `int32_t` needs a cast.
- LF line endings for files that are compared byte for byte (`.gitattributes`). In a checkout from before
  the rule, delete those files and check them out again.
- `cmake` is not on the `PATH` with Visual Studio alone. It is in
  `Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin` of the Visual Studio folder.

## 2. Automated checks

```powershell
ctest --test-dir View/build -C Release --output-on-failure
python tools/run_4d_tests.py --engine "C:\Program Files\4D\<version>\tool4d\tool4d.exe"
python tools/run_gui_tests.py --engine "C:\Program Files\4D\<version>\4D\4D.exe" --keep gui-results
```

| Command | Expected |
|:--|:--|
| `ctest` | `view_tests` (62), `fuzz`, `sources`, `contract`, `dialogs`, `test_methods`, `cli`, `link_closure` |
| `run_4d_tests.py test_component_compile` | `PASS`: ViewKit compiles. Run it first: a compiled project cannot load ViewKit before that |
| `run_4d_tests.py` | One `ok` line per test, then `PASS` |
| `run_4d_tests.py test_compile`, then `run_4d_tests.py --compiled` | `PASS` both times |
| `run_gui_tests.py` | `ok` for `gui_form`, `gui_ime`, `gui_template`, `gui_record`, `gui_full`, `gui_window`, `gui_print` |

The tutorial project has checks of its own: `tutorial_check` in tool4d and `tutorial_form_check` in 4D, 29 steps each.
See [its README](../Samples/ViewTutorial/README.md#check-it) for the commands.

The message `-10508 Project method not found` belongs to a test and is not an error.

Run one 4D at a time. Two of them on the same project fight over its `DerivedData`.

`run_gui_tests.py` needs 4D in front: `POST CLICK` and `POST KEY` go to the front application. The runner
brings 4D forward and says when another application was in front, but Windows may refuse the first.
Do not touch the computer during the tests, and repeat a test before looking for a bug. A test that does
not end is usually showing a dialog.

`GET WINDOW RECT` is relative to 4D's main window on Windows, and `POST CLICK(…; *)` wants screen
coordinates: use `CONVERT COORDINATES`.

`__COMPAT_LAYER=DpiUnaware` in the environment runs 4D at 100% without changing the display settings.

`tools/run_pipeline_tests.py` is for macOS and Linux. On this Windows computer 9 of its 28 groups fail:
symbolic links need a privilege, Git's object files are read-only, and some fixtures expect LF.

`View/build/Release/view_fuzz.exe 60 7` feeds damaged files to every reader for 60 seconds, with seed 7.
`view_bench` prints times; the values from macOS are in [STATUS.md](STATUS.md).

Environment variables for unattended runs:

| Variable | Effect |
|:--|:--|
| `PV_TRACE=1` | Area events and commands on stderr. `run_gui_tests.py` puts it in `<test>.trace.txt` |
| `PV_IME_TEST=1` | Types `a`, `b`, then composes にほん and commits 日本, through the subclassed window procedure in `HostWin.cpp` (`Script`, `testTick`) |
| `PV_FILE` | Answers for the open and save dialogs, separated by <code>&#124;</code>. Empty means Cancel |
| `PV_PAGE_SETUP=1` | Accepts 4D's page setup without its dialog |

## 3. What to check in particular

### Drawing

`present()` in `HostWin.cpp` puts the pixels into 4D's device context. Run `gui_form` at **100%, 150% and
200%** scaling and look at the screenshots and at the screen. The area must be in place, the right way up,
clipped and sharp; one-pixel grid lines must not be blurred. `backingScale()` reads the device context's
transform and falls back to `LOGPIXELSX / 96`. Then drag the window to a display of another scale, and
repeat in a project that uses Fluent UI. Look at dark appearance (`AppsUseLightTheme`) and at a contrast
theme (`SPI_GETHIGHCONTRAST`).

### Japanese input

`gui_ime` must leave `ab日本` in the cell. Then by hand with the Microsoft IME: click a cell and type
`nihon` **without** opening the cell first, convert, commit. The first key must not be lost, and the
candidate window must be beside the cell. Escape cancels the composition. Close the form while composing:
no crash, and the window works normally (its procedure is restored).

This differs from macOS: there a hidden view takes the keys, here 4D sends key events to the area and only
the composition is caught.

### System formats

`systemFormats()` reads the decimal and thousands separators, the currency and the short date from Windows
(`GetLocaleInfoEx`). Do not use 4D's `GET SYSTEM FORMAT` instead: called from a plugin it stops the
method that called the plugin. Try a French or German region: `12,5` typed in a cell must be a number.

### Clipboard and drag and drop

- Copy cells to Excel and back: text, HTML with colours, and between two areas the cells with formulas.
  `wrapHtml()` writes byte offsets, so test with Japanese text.
- Paste a picture from another program.
- Drag cells within the area, to a second area on the form, and to a 4D field.

### Printing

- 4D refuses the PDF destination (3) on Windows. The tests use **Microsoft Print to PDF** with the file
  destination (2).
- An area on a printed form needs `SET PRINT OPTION(Legacy printing layer option; 1)`. 4D's default
  printing layer never asks the area to draw. `gui_print` sets it.
- `print()` renders at up to 600 dpi for the printer that 4D has chosen. macOS prints vectors. The sheet
  is the whole paper: `print()` subtracts the printer's offset. Text and grid must be sharp and the
  margins right. Paper must be white: GDI ignores alpha, and `gui_print` does not notice it. Look at the PDF.
- On paper: copies, both sides, black and white, landscape, repeated rows, and Cancel in the dialog.

### The rest by hand

- Edit menu, Tab order, every menu by keyboard, in English and Japanese.
- Open an exported workbook in Excel for Windows, change it, save it, and open it again in the area.
- A template saved on 4D Server and opened by a client. This is **not tested on macOS either**.
- A clean Windows computer without Visual Studio: text must lay out, which proves the ICU data is found.

## 4. Facts learned on macOS

- An area in a form starts with event 602 (`eAE_InitAdvancedProperties`), not 16.
- 4D does not always send the mouse up. `PluginArea.cpp` asks the system whether the button is down.
- 4D may send Deselect (22) while the area's text input still has the focus. It is ignored then. If keys get
  lost in a test, first make sure that 4D was in front.
- A 4D command that fails inside the plugin stops the method that called the plugin, silently.
- Pointer parameters (`&Z`): in interpreted code the parameter is the pointer itself, in compiled code a
  `PA_Variable`. `setPointer()` in `Marshal.cpp` handles both. Getting this wrong crashes compiled 4D only.
- Times are seconds, also in arrays.
- `PA_ExecuteObjectMethod` in the SDK leaves a byte of two variables unset, and 4D crashes at random.
  `callObject()` in `SdkHost.cpp` makes the same call with cleared variables.
- `Open external window` no longer exists in 4D 21. `cs.ViewKit.Window` replaces it.
- Printing a form makes a second instance of the area.
- tool4d reports 0 × 0 for every SVG picture. 4D itself measures them.
- Writing a field needs a data file, so `run_4d_tests.py` makes one.

## 5. Where things are

| Part | Files |
|:--|:--|
| Windows: drawing, printing, clipboard, input method, formats | `View/src/plugin/HostWin.cpp` (macOS: `HostMac.mm`; interface: `Adapter.h`) |
| Area events, record field, templates, full window, drag and drop | `View/src/plugin/PluginArea.cpp` |
| Arguments of the 170 commands | `View/src/plugin/Marshal.cpp`, generated table `View/src/core/Tables.inc` |
| Calls to 4D | `View/src/plugin/SdkHost.cpp` |
| Commands, without 4D | `View/src/commands` |
| Cells, styles, undo, recalculation | `View/src/core` |
| Formulas | `View/src/formula` |
| XLSX, CSV, SYLK, HTML | `View/src/codec` |
| Screen, PDF, PNG, SVG, text layout | `View/src/render` |
| Editor | `View/src/ui` |
| 4D tests | `View/View-test/Project/Sources/Methods/{test_*,gui_*}` |

`viewctl run script.jsonl` runs the same commands outside 4D, and `viewctl convert a.xlsx a.pdf` renders a
file. If `viewctl` works and the plugin does not, look in `View/src/plugin`.

## 6. Done means

- [x] The build has no errors, and `link_closure` lists only declared components.
- [x] `dumpbin /dependents` shows system DLLs only: no `VCRUNTIME`, `MSVCP` or `api-ms-win-crt`.
- [x] All automated checks of section 2 pass, interpreted and compiled (4D 21.2).
- [ ] `gui_form` looks right at 100%, 150% and 200%. Done at 100% and 200%; 150% needs the display setting changed.
- [ ] Japanese input checked by hand. `gui_ime` passes; the Microsoft IME itself was not used.
- [ ] Clipboard with Excel, both ways. Excel was not installed. The formats and byte offsets were checked, and pasting from a .NET program.
- [ ] Printing checked with Microsoft Print to PDF and with a real printer. Done to PDF, as a form and with `PV PRINT`; no printer was available.
- [x] The other hand checks done, or listed as open with the reason: none was done, because they need a person, Excel, 4D Server or another computer.
- [ ] After the build and with everything committed: `python scripts/package.py stage --platform windows --output .package-inputs`.
- [x] The Windows lines of `docs/STATUS.md` updated with the Windows version, scaling and printer.

Report anything you could not do. A build that succeeds is not a test that passed.
