# 4D View

English | [日本語](README.ja.md)

A spreadsheet for [4D](https://www.4d.com). People type, calculate and format in a form. Code fills sheets from records, prints them and saves them as Excel workbooks.

![The editor](docs/manual/images/editor.png)

```4d
$area:=cs.ViewKit.Area.new()
$area.range("A1:A2").values:=[[12]; [30]]
$area.range("A3").formula:="=Sum(A1:A2)"
$area.range("A3").bold()
$area.save(File("/DATA/sum.xlsx"))
$area.close()
```

It has all 170 commands of the 4D View plug-in that came with 4D 2004, so old code runs again.

## Install

Copy `View.bundle` to your project's `Plugins` folder, and `ViewKit.4dbase` to `Components` if you want the classes. You need 4D 21 LTS or later.

It is made for macOS (Apple silicon and Intel) and Windows x64. On Windows the automated tests pass, but some checks by hand are still open. [Status](docs/STATUS.md) says what was tested.

## Learn

- [Tutorial project](Samples/ViewTutorial/README.md): ten lessons to run
- [Manual](docs/manual/README.md) and [command reference](docs/manual/reference/README.md)
- [Migration guide](docs/migration/README.md) from 4D View 2004
- [Brochure](docs/brochure/4D-View-brochure.pdf), also in [Japanese](docs/brochure/4D-View-brochure.ja.pdf)

## Build on macOS

You need Xcode and CMake.

```bash
git submodule update --init
```

```bash
cmake -S View -B View/build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build View/build --parallel
```

```bash
ctest --test-dir View/build --output-on-failure
```

The plug-in is written to `View/View-test/Plugins/View.bundle`. Two more checks run in 4D itself: `python3 tools/run_4d_tests.py` in tool4d, and `python3 tools/run_gui_tests.py` with windows. For Windows, start with the [handover](docs/WINDOWS-HANDOVER.md).

`View/` is the plug-in, `Component/ViewKit` the classes, `contracts/` the commands and codes that code and manual are generated from, `DESIGN.md` the specification.

## Release

The **Bump version** and **Build** workflows make releases. Read the next section before changing them.

## The 4D plug-in pipeline

Start with the canonical [agent skill](SKILL.md) and
[pipeline generation guide](docs/plugin-pipeline.md).
The historical [example](https://github.com/miyako/4d-plugin-template/tree/example)
branch is not synchronized with this contract; do not copy its release recipes.

Canonical [plugin development guidance](.github/instructions/plugin-dev.instructions.md#required-github-secrets-for-release) includes release-credential setup with the bundled user-run `scripts/set-release-secrets.sh` helper.

Canonical [native-plugin pipeline generation](docs/plugin-pipeline.md) is owned
here on `main`: tracked templates, controlled configuration, shared acceptance
helpers, and deterministic generation checks. The two release-facing actions are
**Bump version** (source-only) and **Build** (no version/tag input).
The separate **Build and Test** workflow provides unsigned checks.
Build preflights the immutable dispatch revision and version availability before
native work, and publishes `vVERSION` only after package verification.
The `example` branch remains the runnable scaffold and is updated separately;
the older `miyako-4d-plugin-tutorial` branch is historical, not a generation source.

The **Canonical checks** workflow tests/lints this source repository without
building, signing or publishing plugins.

The worked tutorial lives in [4d-plugin-example](https://github.com/miyako/4d-plugin-example)
and pins this canonical source as a submodule. See the
[repository compatibility notes](docs/plugin-pipeline.md#repository-identity-and-submodule-compatibility)
before changing repository names or consumer URLs.

## Licence

[MIT](LICENSE). Skia, Dear ImGui and the other libraries keep [their own licences](THIRD-PARTY-NOTICES). 4D is a trademark of 4D SAS.
