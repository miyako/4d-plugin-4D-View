# 4D View Next
## Full Developer Implementation Specification

**Revision:** 2.0 — 23 December 2026  
**Status:** Engineering baseline for implementation  
**Product:** Modern, cross-platform replacement for the classic 4D View plug-in  
**Primary implementation:** C++20 and the 4D Plug-in SDK  
**Platforms:** macOS (arm64 + x86_64 universal) and Windows x64  
**Compatibility authority:** 4D View 2004.6 Language Reference and 4D View 2004 User Reference; supplied `manifest.json` and `constants.xlf` are extraction artefacts to be verified against those manuals

---

## 0. How to use this specification

This document consolidates the strongest and most consistent recommendations in the five supplied proposals (`claude-DESIGN.md`, `gemini-DESIGN.md`, `gpt-DESIGN.md`, `grok-DESIGN.md`, and `meta-DESIGN.md`). It resolves the common architectural direction into an implementation contract and identifies decisions that must be verified rather than guessed.

Normative terms **MUST**, **MUST NOT**, **SHOULD**, **SHOULD NOT**, and **MAY** are used in their usual RFC 2119 sense.

The original 4D View manuals—not this document's assumptions—are the final authority for legacy command signatures, constants, event order, default values, error codes, and user-visible behaviour. Where this specification does not state an exact legacy detail, the developer MUST extract it from the manuals and record it in the compatibility contract.

### 0.1 Priority order

1. **Source and behavioural compatibility:** existing `PV` code must continue to compile and behave as documented.
2. **Correct 4D integration:** database bindings, callbacks, reports, process model, and area lifecycle are first-class requirements.
3. **Document integrity and data safety:** no silent loss of cell content, formatting, formulas, metadata, or pictures.
4. **Modernization:** Unicode, 32-bit integer interface, current file formats, DPI-aware rendering, modern input and appearance.
5. **New features:** extensions must not change legacy command semantics or delay parity-critical work.

### 0.2 Product definition

The plug-in has three equally important roles:

- **Spreadsheet:** cells, formulas, styles, pictures, selection, editing, printing.
- **Database-backed list editor:** dynamic arrays/fields, live values, in-cell controls, events and callbacks.
- **Report generator:** `PV REPORT ONE/MANY`, grouping, breaks, subtotals and formatted output.

It is not intended to become a general Excel clone. XLSX is a primary interchange and persistence format; 4D-specific behaviour remains defined by the `PV` API and the native document model.

---

## 1. Scope and compatibility contract

### 1.1 Required compatibility

The implementation MUST preserve, for every legacy command:

- Command name and registration identity.
- Parameter order, optional parameter rules, and return-value convention.
- Constant theme names, constant names, and legacy numeric values.
- 1-based row and column indexing.
- Area `0` semantics, including its documented use for defaults and future areas.
- Legacy event names, callback argument positions, modifier values, and callback order.
- Selection modes, trigger priorities, keyboard semantics, control callbacks, drag/drop signatures.
- Legacy error codes and `PV ON ERROR` behaviour.
- Document modified-state behaviour, preference persistence, and form-area lifecycle.
- The documented behaviour of commands that are no-ops or errors for particular area types.

No command may be considered implemented merely because it is registered. Its full documented semantics, errors, and thread-safety classification must be implemented and tested.

### 1.2 Modernizations applied globally

| Concern | Required modern behaviour |
|---|---|
| Integer ABI | Use signed 32-bit `Longint`/`int32_t` for indices, counts, sizes, flags and new integer results. Convert legacy 16-bit callers at the SDK boundary where required. |
| Text | Unicode end-to-end. Preserve original text exactly; use UTF-8 internally in the core and the correct 4D Unicode string type at the plug-in boundary. |
| Delimiters / key codes | Use Unicode code points, not platform code-page bytes. |
| Geometry | Store and manipulate UI geometry in logical device-independent units (DIP); convert only at render/input boundaries. |
| Images | Replace QuickDraw/PICT/EPS dependencies with PNG, JPEG, SVG and PDF, retaining supported legacy import paths only through a migration/conversion layer. |
| Tabular files | XLSX supported by default; XLS optional. CSV must follow RFC 4180 parsing/writing rules, not string concatenation. |
| UI | Per-monitor DPI awareness, keyboard accessibility, IME support, light/dark/high-contrast appearance. |
| Large sheets | Sparse storage and visible-region virtualization. Keep classic limits by default unless the original contract or explicit opt-in says otherwise; extended limits must be documented. |

**Compatibility caution:** do not casually widen legacy sentinel values or change legacy constants. Preserve old sentinel values where they are part of the API, and allocate new IDs outside reserved ranges. The proposals differ on the precise legacy default sheet dimensions and upper limits; these MUST be verified against the original manuals and encoded in the compatibility manifest before implementation.

### 1.3 Non-goals for v1

- Full Excel application compatibility (VBA, Power Query, pivot tables, external data connections).
- Reimplementing the 4D application framework.
- Silent conversion of unsupported Excel formulas into a different formula.
- Unverified direct opening of proprietary legacy binary documents where no reliable parser or converter exists.
- Multi-sheet user interface unless explicitly approved as a phase-2 extension. Legacy area commands continue to address one sheet per area in v1.

---

## 2. Source of truth, manifests and generated contracts

### 2.1 Contract-first implementation

Create machine-readable contracts before implementing the command handlers:

- `contracts/commands.json`
- `contracts/constants.json`
- `contracts/errors.json`
- `contracts/functions.json`
- `contracts/events.json`
- `contracts/formats.json`
- `contracts/compatibility-decisions.md`

The supplied archive contains a generated `manifest.json` and `constants.xlf`. These are valuable extraction inputs, not proof of complete correctness. The command proposals report slightly different command totals (170 versus 171), so the first task is to reconcile the inventory against the original Language Reference, including the area/plugin registration entry. No command may be dropped merely to make totals agree.

### 2.2 Command contract fields

Each command entry MUST include:

- Stable command ID and exact legacy name.
- Exact syntax and parameter sequence.
- Parameter types, optionality, default values and output direction.
- Legacy theme/category.
- Thread class: `preemptive`, `cooperative`, or `ui`.
- Supported area types.
- Side effects and modified-state behaviour.
- Error codes and validation rules.
- Callback/event effects.
- Compatibility notes and tests.

Example (illustrative schema, not a replacement for extracted signatures):

```json
{
  "id": "pv_get_current_cell",
  "syntax": "PV GET CURRENT CELL(area; column; row)",
  "thread": "ui",
  "areas": ["form"],
  "sideEffects": [],
  "errors": [],
  "compatibility": "legacy"
}
```

### 2.3 Generated artefacts

Generate from the contracts:

- 4D command registration/dispatch table.
- C++ command IDs and typed parameter wrappers.
- Constant headers and 4D constant resources.
- Command reference documentation.
- Compatibility matrix.
- Command-level test skeletons and coverage report.

Generated files MUST NOT be hand-edited. CI MUST fail if generated outputs are stale.

### 2.4 Constant policy

- Every legacy constant name and value MUST be preserved.
- New constants MUST be appended in a reserved extension range; existing numeric values MUST never move.
- Keep `constants.xlf` as a compatibility deliverable and maintain a machine-readable source of truth.
- Preserve legacy mixed-value sentinels where documented; do not reuse them for new style/font/format IDs.

---

## 3. Technology and repository architecture

### 3.1 Recommended stack

| Layer | Technology | Responsibility |
|---|---|---|
| Core | C++20 | Document model, formula parser/evaluator, selection, undo, transactions, data binding abstractions |
| Rendering | Skia | Shared drawing pipeline for screen, raster, SVG and PDF |
| UI chrome | Dear ImGui | Menus, toolbars, panels, dialogs and command routing |
| Text input | Native platform edit overlay | IME, candidate windows, spellcheck, text accessibility |
| XLSX | OOXML via a pinned XML/ZIP stack | Workbook read/write |
| XLS | Optional BIFF reader/writer dependency | Legacy Excel interchange, behind build option |
| CSV | Dedicated RFC 4180 state machine | Correct quoted-field and newline handling |
| Build | CMake + 4D Plug-in SDK | Cross-platform build and packaging |
| Tests | CTest plus 4D/tool4d integration harness | Unit, integration, regression and performance tests |

Skia is the preferred common renderer because one rendering implementation can target screen, PNG/JPEG, SVG and PDF. CoreGraphics/Direct2D may be used as platform bridges where necessary, but must not create divergent document rendering semantics.

Dear ImGui is for surrounding UI, not the spreadsheet's text editor. A native edit overlay is required for reliable IME, candidate-window anchoring, accessibility and platform text services.

### 3.2 Layer boundaries

```text
4D Plug-in SDK / registration / parameter marshalling
                    |
              plugin adapter
                    |
          UI + platform input bridge
                    |
              render (Skia)
                    |
           core document engine
                    |
          format and data codecs
```

Recommended source layout:

```text
4d-view-next/
  CMakeLists.txt
  cmake/
  contracts/
    commands.json constants.json errors.json functions.json
    events.json formats.json
  generated/
  src/
    core/
      document/ formula/ selection/ styles/ undo/ transactions/
    codecs/
      json/ xlsx/ xls/ csv/ tsv/ html/ sylk/ images/ pdf/
    render/
    ui/
    platform/
      macos/ windows/
    plugin/
  include/
  tests/
    unit/ integration/ compatibility/ fixtures/ visual/ performance/
  docs/
    architecture/ api/ compatibility/ migration/ decisions/
  tools/
    cli/ migration/
  THIRD-PARTY-NOTICES
```

### 3.3 Dependency rules

- `core` MUST NOT include 4D SDK, Skia, ImGui, or OS-specific headers.
- `codecs` depend on core abstractions and their pinned codec libraries.
- `render` depends on core and Skia.
- `ui` depends on render, ImGui and platform input/accessibility bridges.
- `plugin` is the only layer that includes the 4D Plug-in SDK.
- All third-party versions MUST be pinned and checksummed.
- Licences MUST be reviewed. No copyleft component may be statically linked unless the project owner explicitly approves the legal implications.
- `THIRD-PARTY-NOTICES` MUST be generated/checked in CI.

### 3.4 Platform and ABI

Build a macOS universal binary (arm64 + x86_64) and Windows x64 package. Keep platform-specific code behind narrow interfaces. Confirm actual 4D SDK support for each target architecture and minimum 4D version before locking release packaging. Windows ARM64 is not a v1 requirement unless validated and explicitly added.

---

## 4. Area lifecycle, identity and process model

### 4.1 Area types

1. **Form area:** created by 4D when a form containing a View plug-in area loads; owns document and view state; destroyed on form unload.
2. **Offscreen area:** created and destroyed through the documented/new offscreen API; no UI, no dialogs, suitable for reports and headless processing.
3. **External window:** implement only if required by the original user reference and confirmed supported by the selected SDK. Treat its lifecycle as a separate area type, not as a form area with a detached window.

### 4.2 Area registry

- Use opaque signed 32-bit area references.
- `0` retains its exact legacy special meaning.
- Reserve negative values only where the legacy contract or extension explicitly defines them.
- IDs MUST NOT be reused during a session.
- Registry lookups MUST validate stale IDs and return a defined error.
- Area destruction MUST release callbacks, native handles, render resources, dynamic links and pending work deterministically.

### 4.3 Form lifecycle

- Load persisted preferences at the same lifecycle point as the original.
- Save preferences on the same client/server side and lifecycle point as the original.
- Preserve document modified-state rules.
- On unload, cancel or drain work safely; detach database links before destroying the document.
- Never invoke a callback into an unloaded form or destroyed area.

### 4.4 Offscreen contract

Offscreen areas MUST support all operations that can be performed without a window: document construction, cell/style/formula manipulation, data transfer, calculation, supported import/export, and non-interactive rendering/printing. UI-only commands MUST return a documented error rather than silently doing nothing unless the original command explicitly specified a no-op.

---

## 5. Threading and concurrency

### 5.1 Execution classes

| Class | Meaning | Typical operations |
|---|---|---|
| `preemptive` | Safe in a preemptive 4D process | Offscreen document operations, pure formula calculation, CSV/XLSX/JSON IO, picture export |
| `cooperative` | Requires 4D process context | Field/variable/method references, dynamic database bindings, reports, external formula calls, 4D callbacks |
| `ui` | Requires owning form/UI thread | Dialogs, clipboard, interactive input, screen rendering, print dialog |

The final class of each command MUST be derived from the SDK and command semantics, not inferred solely from the operation name.

### 5.2 Rules

- Every command is classified in `commands.json`.
- Calling a cooperative or UI command from an incompatible process MUST return a defined error; it MUST NOT deadlock or crash.
- Core model objects may be mutated from one owning execution context at a time. Concurrent access must use explicit synchronization or immutable snapshots.
- Do not hold core locks while invoking 4D callbacks.
- Callbacks MUST run in the process that owns the area.
- No raw 4D string or pointer may outlive its command frame. Copy/convert at the adapter boundary.
- Preemptive safety is a tested property, not a declaration for convenience.

---

## 6. Document model

### 6.1 Core principles

- One logical sheet per legacy area in v1.
- Rows and columns are 1-based.
- Sparse cell storage is mandatory. Logical row/column extents do not imply materialized empty cells.
- The model is independent of rendering and file codecs.
- Preserve original values and metadata even when a renderer cannot display a feature.

### 6.2 Suggested model

```cpp
struct Document {
  uint32_t rowCount;
  uint32_t columnCount;
  SparseGrid<Cell> cells;
  DimensionTable<RowDimension> rows;
  DimensionTable<ColumnDimension> columns;
  StyleTable styles;
  FontTable fonts;
  FormatTable formats;
  NamedRangeTable namedRanges;
  std::vector<FloatingPicture> pictures;
  std::vector<MergedRange> mergedRanges; // extension/import fidelity
  PrintSetup printSetup;
  DocumentInfo info;
  DynamicBinding dynamicBinding;
  bool modified;
  TrustState trust;
};
```

### 6.3 Cell representation

Cell kinds MUST preserve legacy distinctions, including at least:

- Empty
- String and Text (distinct where `PV Get cell value type` distinguishes them)
- Number
- Date, Time and DateTime
- Boolean
- Picture
- Variable and Field reference
- Formula
- Control

A `Cell` contains a typed value, style reference, borders, optional formula AST/source, control descriptor, comment/hyperlink extensions, and cached display value where needed.

Dates and times use a well-defined internal representation. Keep timezone-naive semantics if that is what the legacy contract specifies. Convert to Excel serial values only in Excel codecs.

### 6.4 Dimensions and sparse storage

- Default row height and column width are document properties.
- Store overrides only for non-default dimensions.
- Hidden state and custom header information are preserved.
- Use a sparse map or tiled sparse grid. The implementation MUST avoid allocating empty cells in large dynamic ranges.
- A million-row logical range must not allocate a million cell objects.
- All range operations must be bounded by actual stored cells or dimension runs where possible.

### 6.5 Styles, fonts and formats

- Preserve all legacy style properties and IDs.
- Style sheets support based-on inheritance; unset values inherit from parent.
- Root defaults use semantic theme tokens; explicitly assigned RGB values never change with dark mode.
- Intern equivalent resolved styles.
- Store font family names as Unicode. Preserve missing font names even when substituting at render time.
- Store original 4D format strings and parsed forms. Excel format translation is best-effort and must report unsupported mappings.
- Range style operations should use run-based spans for large uniform regions.

### 6.6 Borders

Represent borders per edge, including line style and colour. Range operations must distinguish inside/outside edges and render shared corners without gaps at all zoom levels.

### 6.7 Selection and panes

- Selection supports all legacy modes and multiple disjoint ranges where documented.
- Maintain active cell and anchor.
- `PV Is ... selected` queries must operate on ranges, not iterate every cell.
- Split panes share the document and selection but maintain their own scroll positions.
- Freeze panes may be an extension implemented using locked panes; do not alter legacy splitter behaviour.

---

## 7. Formula engine

### 7.1 Legacy dialect

Implement the formula grammar and built-in function set documented in the 4D View language reference. Preserve:

- Leading `=` entry convention.
- Cell references, absolute/relative/mixed references, ranges and named cells.
- Operators and original precedence.
- 4D variables, fields and method/command calls where permitted.
- Function names case-insensitively.
- Legacy argument separator and accepted input variants.
- Formula reference adjustment during row/column insert/delete, copy, fill, paste and sort.
- Freeze-reference behaviour.

The complete function list must be extracted into `functions.json`. Each function requires normal, boundary and error tests.

### 7.2 Parser and evaluator

- Parse formulas to an AST once; retain source text.
- Build a dependency graph and recalculate only dirty dependents.
- Evaluate in dependency order.
- Detect cycles deterministically; return a defined circular-reference error and report affected cells once per calculation pass.
- Represent errors as typed values with legacy numeric error codes and localizable display strings.
- Volatile functions recalculate according to documented rules.
- Support automatic and (if approved as extension) manual calculation modes.
- Pure formula graphs must be eligible for preemptive evaluation; external-reference subgraphs must be scheduled cooperatively.

### 7.3 Coercion

Create and publish an explicit coercion table for empty, text, number, Boolean, date/time, picture and control values. Match the original where documented. Where undocumented, make a deliberate, tested choice and record it in the compatibility matrix. Never leave coercion to accidental C++ conversion behaviour.

### 7.4 Excel formula handling

- Translate formulas where a known mapping exists.
- Preserve unsupported/foreign Excel formula source and cached result; do not replace with a guessed equivalent.
- 4D-external formulas export as cached values unless a safe and faithful representation is possible. Return a warning count through a documented extension result channel.
- Importing a workbook MUST NOT execute external 4D methods or commands by default.

### 7.5 Formula security

- Preserve legacy allow/deny commands and allowlists.
- Host-created documents follow the legacy trust default.
- Imported files and clipboard content are untrusted: external calls remain disabled until the host explicitly trusts the document.
- A denied call returns a defined formula error and never executes.
- Trust state must be explicit, inspectable and persisted where appropriate.

---

## 8. Rendering and user interface

### 8.1 Rendering pipeline

Use a single renderer for on-screen, offscreen, print and export output. Draw order must be deterministic, broadly:

1. Background pictures
2. Cell fills
3. Gridlines
4. Borders
5. Cell content (text, values, pictures, controls)
6. Foreground pictures
7. Selection and active-cell indicators
8. Row/column headers
9. Splitters and scrollbars
10. Menus, toolbars, dialogs and other chrome

Only visible cells are laid out and drawn. Cache text layout and invalidate it on text, style, font, width, zoom or DPI changes.

### 8.2 DPI and coordinate handling

- Store geometry in DIP.
- Use backing scale on macOS and per-monitor DPI on Windows.
- Moving a window between monitors must trigger scale/resource refresh without changing document geometry.
- Hit-testing must use the exact inverse transform of rendering.
- Test 100%, 125%, 150%, 175% and 200% scaling, including monitor transitions.
- Picture export scale is explicit; default 2× is a reasonable extension default, not a legacy compatibility rule.

### 8.3 Appearance

- Support Auto (follow 4D/OS), Light and Dark.
- Honour OS high-contrast mode.
- Theme semantic UI elements: chrome, headers, gridlines, focus, selection and default semantic fills.
- Never invert explicit user RGB cell colours.
- Printing and standard exports default to a light document presentation unless the user explicitly selects another export theme.
- Colour must not be the only indicator of selected, locked, hidden or invalid state.

### 8.4 UI composition

Recreate the legacy interaction model and recognizable menus, toolbars, dialogs and keyboard workflows. Modernize visual quality, scaling and accessibility without removing familiar functionality.

- Menus and toolbars should be command-driven; every item maps to a stable command ID.
- `PV EXECUTE COMMAND` and command status APIs must address the same command registry.
- Toolbars may overflow into menus at narrow widths.
- Dialogs may be implemented as in-area panels, provided modal/non-modal and return semantics match the original contract.
- Localize using 4D's language setting. English and Japanese are required for v1; other languages may follow.
- All UI strings must be externalized.

### 8.5 Text editing and IME

Use native edit controls positioned over the active cell. Required: Unicode input, IME composition, candidate-window anchoring, multiline support where specified, spellcheck where available, copy/paste, accessibility and correct focus behaviour. The editor must not lose composition when zooming, scrolling or changing DPI.

Formula editing should support reference picking by clicking/dragging cells. Function completion is a useful extension.

### 8.6 Keyboard and accessibility

Preserve all documented legacy navigation and trigger behaviour. Add standard shortcuts only where they do not shadow legacy bindings. At minimum test arrows, Tab/Shift-Tab, Return/Shift-Return, Enter modes, Page Up/Down, Home/End, type-to-edit, delete/clear, copy/paste, undo/redo, find/replace and save/print.

Every feature must be operable by keyboard. Native editor and dialogs must expose accessible labels and focus. The grid must expose row/column/active-cell semantics through platform accessibility APIs to the extent supported by the host SDK. Focus indicators must always be visible.

---

## 9. Input, events and callbacks

### 9.1 Legacy event compatibility

`PV ON EVENT` must preserve the legacy callback signature, argument meanings, modifier constants, event ordering and cancellation semantics. Verify the exact callback contract against the manual and encode each event in `events.json`.

The proposals describe the familiar six-argument shape (area, event, modifiers, column, row, event-specific value); this is a useful implementation guide but must be verified command-by-command before treating it as normative.

### 9.2 Modern input

Support mouse, trackpad, touch and pen where the platform/host exposes them:

- Click/tap and double-click/double-tap.
- Right-click, contextual click and long press.
- Wheel and two-finger scrolling.
- Pointer-centred zoom by pinch or documented modifier-wheel gesture.
- Hover with throttling.
- Drag selection, fill, move/copy and drop.
- Touch scrolling that does not require hover.

New gesture events are extensions. They must use new event identifiers and must not change legacy event values or callback argument interpretation.

### 9.3 Callback discipline

- Preserve synchronous callback semantics where required by the legacy contract.
- Callbacks execute in the owning 4D process.
- Never call 4D while holding core/document locks.
- Respect cancellation only for events where the original or extension contract allows it.
- Define reentrancy rules and test callbacks that invoke additional `PV` commands.
- Ensure event ordering is documented and covered by integration tests.

---

## 10. Database integration, dynamic areas and controls

### 10.1 Dynamic arrays and fields

Preserve the semantics of `PV ADD DYNAMIC ARRAYS/FIELDS`, update and clear commands:

- One dynamic block per area if that is the documented legacy behaviour.
- Correct source mapping and row/column offsets.
- Two-way live binding where specified.
- Replacement and detachment semantics.
- Same-process restrictions where required.
- Type validation and rollback on failed writes.
- Sorting and selection mapping back to source indices.
- Lazy rendering; do not materialize all source rows.

Dynamic blocks should be views over source data, not copied grids. Updating a dynamic area refreshes extents and invalidates only affected display data.

### 10.2 Fields, variables and bulk transfer

Preserve field/variable reference cells and their live display semantics. Implement bulk transfer commands (`PV FIELD TO CELLS`, `PV FIELDS LIST TO CELLS`, `PV ARRAY TO CELLS`, `PV CELLS TO ARRAY`, and related APIs) with explicit type mapping and O(n) behaviour. Avoid per-cell callback overhead.

### 10.3 In-cell controls

Implement documented push buttons, radio buttons, check boxes, drop-downs and combo boxes. Controls must support keyboard operation, correct binding to named variables/arrays, group behaviour, callback signatures and refresh semantics. Do not invent control behaviours where the manual specifies otherwise.

### 10.4 Reports

Implement `PV REPORT ONE/MANY` with documented ordering prerequisites, break fields, break titles, detail options, insert/replace modes and subtotal/count/average/min/max operations. If required ordering is absent, return the documented error. Preserve report layout and callback semantics.

### 10.5 Synchronization

Define how a bound view reacts to source edits, deletion, record changes, transaction rollback, form unload and process termination. No dangling pointers or stale callbacks. The source of truth remains the 4D data source for bound cells.

---

## 11. File formats and persistence

### 11.1 Format policy

| Format | v1 status | Requirements |
|---|---|---|
| XLSX | Required, default workbook format | Read/write values, formulas, styles, dimensions, merges and pictures to supported fidelity |
| XLS | Optional build feature | Prefer read support first; write only if approved and tested |
| CSV | Required | RFC 4180 state-machine parser/writer; UTF-8 |
| TSV | Required if legacy command surface exposes it | Correct quoting/escaping policy documented |
| JSON native | Required | Versioned, lossless 4D document representation |
| PNG/JPEG | Required | Raster import/export |
| SVG | Required | Vector import/export with defined subset and sanitization |
| PDF | Required | Vector print/export where possible |
| HTML/SYLK | Preserve if exposed by legacy API | Compatibility-tested import/export |

### 11.2 XLSX

- XLSX is the default spreadsheet interchange/persistence format.
- Preserve supported workbook properties: cell values/types, formulas, formats, fonts, fills, borders, row/column dimensions, hidden state, merged ranges, named ranges and pictures.
- Preserve unsupported workbook parts when feasible; otherwise report a clear warning rather than silently discarding them.
- Formula translation must follow §7.4.
- Use a standards-compliant OOXML package implementation; handle ZIP relationships, shared strings, styles, dates, relationships and media correctly.
- Save atomically: write temporary file, validate, then replace destination.
- Round-trip tests must use Excel and LibreOffice fixtures.

**Important distinction:** the legacy model is one sheet per area. XLSX files can contain multiple sheets. For v1, define a deterministic mapping (e.g. selected/first sheet on import and one sheet on export) and report what is omitted. Multi-sheet support is a separately scoped extension, not an accidental partial implementation.

### 11.3 XLS

- Gate behind `VIEW_WITH_XLS`.
- Decide explicitly whether v1 needs read-only, read/write, or no XLS.
- If enabled, unsupported BIFF features must be reported.
- Do not make XLS a prerequisite for the core engine.

### 11.4 RFC 4180 CSV

Implement a real parser state machine. It MUST support:

- Comma-separated fields and CRLF record endings.
- Quoted fields.
- Doubled quote escaping (`""`).
- Commas, CR and LF inside quoted fields.
- Empty fields and trailing empty fields.
- UTF-8, including multibyte characters.
- Optional UTF-8 BOM on input; documented BOM policy on output.
- Correct distinction between empty field and empty record.
- Deterministic malformed-quote errors with row/column diagnostics.

Writer MUST quote fields containing commas, quotes, CR or LF and double embedded quotes. Do not use naive split/join or string concatenation. Define whether formula-looking text is preserved literally; any spreadsheet-injection mitigation must be opt-in or clearly documented so ordinary data is not silently modified.

### 11.5 Native document format

Provide a versioned JSON-based native document representation, optionally wrapped in a `.4pvx` ZIP container when binary assets or package structure justify it. The proposals differ between a plain `.4pv` JSON file and `.4pvx` archive. Recommended resolution:

- Canonical logical schema: UTF-8 JSON with stable schema name and integer version.
- `.4pvx`: ZIP package containing the canonical JSON manifest plus media assets, when needed.
- A plain JSON form may be used for diagnostics and simple documents.
- Define the default extension and package layout before release.

Requirements:

- Sparse serialization: write only non-empty cells and non-default properties.
- Preserve formulas as source text plus cached values.
- Preserve pictures in original encoded form where possible.
- Preserve unknown fields within the same major schema version.
- Reject unsupported newer major versions with a defined error.
- Load-save-load must be lossless for supported model properties.
- Support blob conversion APIs using the same canonical representation.
- If embedding document data in PNG metadata is implemented, it is an extension and must not be required for basic PNG export.

### 11.6 Images and legacy migration

- Replace PICT/QuickDraw rendering with PNG, JPEG, SVG and PDF.
- Preserve picture mapping modes and placement semantics.
- Sanitize SVG; reject scripts, external resource fetches and unsafe embedded content.
- Define supported PDF page/raster/vector behaviour.
- Do not claim full legacy `.4pv` binary compatibility without a verified parser.
- If migration from old binary documents is needed, provide a separate converter using a known-good legacy runtime or a documented export bridge. Never silently corrupt unsupported documents.

---

## 12. Clipboard, drag/drop and interchange

Preserve legacy clipboard and drag/drop semantics. Support Unicode text and appropriate native formats. For spreadsheet interoperability, support TSV/HTML clipboard representations where feasible, while retaining a lossless internal representation for same-app operations.

- Copy/paste must preserve values, formulas, formats and relative reference adjustment as documented.
- Drag/drop must preserve legacy callback signatures and action modifiers.
- Cross-area drag/drop must validate destination and source lifetime.
- Clipboard operations are UI-thread operations unless the SDK explicitly permits otherwise.
- Never trust formulas imported from clipboard to invoke external 4D methods.

---

## 13. Printing and export

- Use the same layout engine for screen, print and export.
- Preserve legacy page setup, margins, headers/footers, scaling, orientation, page breaks and print-area semantics.
- Support PDF output as a first-class vector format.
- Raster export supports PNG/JPEG with explicit resolution/scale.
- SVG export preserves vector geometry and text where supported.
- Define font embedding/substitution and unsupported effect behaviour.
- Print dialog requires UI thread; headless PDF generation must be available offscreen where the original command semantics allow.
- Export errors and partial fidelity must be reported, not silently ignored.

---

## 14. ViewKit wrapper and developer experience

Provide a modern 4D class/component wrapper (proposed namespace `cs.ViewKit`, exact naming to be confirmed) over the stable `PV` command API. The wrapper is additive and must not replace or alter the legacy API.

Recommended deliverables:

- `cs.ViewKit.Area` lifecycle and helper methods.
- Typed wrappers for document, range, style, import/export and events.
- Collection/entity-selection binding helpers if supported by 4D target version.
- CLI utility for headless fixture generation, validation and conversion.
- Sample 4D project demonstrating spreadsheet, dynamic list, report, formulas, import/export and event callbacks.

The wrapper must be thin: the core behaviour remains in the native plug-in and is testable without the wrapper.

---

## 15. Errors and diagnostics

### 15.1 Legacy errors

Preserve legacy error numbers and triggering conditions. Implement `PV ON ERROR`, last-error retrieval and error-method configuration exactly as documented.

### 15.2 New errors

Allocate new error codes in a reserved range that does not collide with legacy codes. Maintain a registry containing:

- Code and stable symbolic name.
- Human-readable localized message.
- Cause and recovery guidance.
- Affected command(s).
- Whether the error is recoverable.
- Whether an error callback is fired.

Do not adopt a proposed numeric range until checked against every legacy code.

### 15.3 Diagnostics

In debug builds, expose structured diagnostics for command, area, process class, thread class, duration, and error. Do not log cell contents, formula secrets or personal data by default. Add optional trace logging with explicit opt-in.

---

## 16. Performance and reliability requirements

These are initial engineering targets and must be validated on agreed reference hardware; they are not claims about current performance.

- Visible rendering work scales with visible cells, not total logical sheet size.
- Sparse storage must handle large logical extents without allocating empty cells.
- Bulk cell operations must avoid per-cell SDK round trips.
- Formula recalculation must be incremental for ordinary dependency graphs.
- Opening/saving must avoid loading entire media payloads into duplicate buffers where practical.
- UI input should remain responsive during long imports/calculation; cancellable work should expose progress.
- No unbounded memory growth from undo, caches, pictures or stale area references.
- Establish benchmark fixtures for 10k, 100k and 1M logical rows, dense and sparse cases.
- Set measurable release budgets after the first baseline implementation; do not invent universal millisecond promises before profiling.

Reliability requirements:

- No crash on malformed files; return a defined error.
- Atomic save and recoverable failure.
- Fuzz-test CSV, JSON, ZIP/OOXML and SVG parsers.
- Validate integer overflow and allocation sizes.
- Handle missing fonts and unsupported image codecs gracefully.
- Clean shutdown and deterministic resource release.

---

## 17. Testing and acceptance

### 17.1 Test layers

1. **Core unit tests:** cell model, sparse storage, style inheritance, selection, undo, formula parsing/evaluation, dependency graph.
2. **Command contract tests:** generated from `commands.json`, run inside 4D/tool4d.
3. **Compatibility tests:** execute original examples and compare results, errors, callbacks and document state.
4. **File-format tests:** XLSX/CSV/JSON/image/PDF round-trips, malformed input and external application interoperability.
5. **Database tests:** dynamic binding, field/variable transfer, callbacks, sorting, transactions, unload and process termination.
6. **UI tests:** keyboard, mouse, trackpad, IME, accessibility, DPI, themes, menus and dialogs.
7. **Visual regression:** render known fixtures to PNG and compare with approved baselines.
8. **Performance and stress:** sparse million-row extents, large dense blocks, formula dependency graphs, repeated area create/destroy.
9. **Fuzz and security:** malformed archives, formulas, SVG, CSV quoting, path traversal and untrusted external formula calls.

### 17.2 Compatibility matrix

For every legacy command, record:

- Implemented status.
- Signature match.
- Behaviour match.
- Errors match.
- Thread class.
- Area-type support.
- Test ID.
- Any deliberate deviation and rationale.

Every deviation MUST be documented. An undocumented difference is a bug.

### 17.3 Release acceptance criteria

A release candidate is acceptable only when:

- Every command and constant in the verified source inventory is accounted for.
- All parity-critical commands are implemented, not stubbed.
- Existing sample methods compile and run without application-logic rewrites, apart from documented type/format migrations.
- Legacy error and event behaviour is covered by tests.
- XLSX and RFC 4180 CSV tests pass.
- Unicode and 32-bit boundary tests pass.
- Offscreen operations work in the supported preemptive/cooperative contexts.
- macOS and Windows builds pass the same contract suite.
- DPI, IME, keyboard and light/dark/high-contrast acceptance tests pass.
- No known data-loss issue remains in supported round-trip formats.
- Documentation, migration guide, generated references and notices are complete.

---

## 18. Implementation plan and gates

### Phase 0 — Source extraction and risk prototypes

**Deliverables**
- Verified command/constant/error/function/event inventories.
- Compatibility matrix skeleton.
- SDK/4D version and platform support decision.
- Prototype: text input/IME overlay, DPI transitions, Skia packaging, XLSX preservation.
- Architecture decision records for native format, XLS scope, external window support and legacy document migration.

**Exit gate:** all public contracts are traceable to the manuals; high-risk platform assumptions have prototypes.

### Phase 1 — Build and plug-in foundation

- CMake, SDK integration, platform packaging.
- Command registration and generated dispatch.
- Area registry and lifecycle skeleton.
- Logging, error plumbing, CI and test harness.

**Exit gate:** minimal plug-in loads on both platforms and registers the verified command surface.

### Phase 2 — Core document engine

- Sparse model, cells, styles, dimensions, selection.
- Transactions and undo/redo.
- JSON native schema and round-trip property tests.
- Formula parser, AST, evaluator and dependency graph.

**Exit gate:** headless unit tests and core serialization tests pass.

### Phase 3 — Offscreen compatibility and IO

- Offscreen lifecycle.
- Pure-model legacy commands.
- XLSX and RFC 4180 CSV.
- Pictures, blob conversion and export.
- Reports and database-linked operations according to thread class.

**Exit gate:** headless 4D integration suite passes; no UI dependency in offscreen paths.

### Phase 4 — Interactive grid and legacy UX

- Skia grid renderer and virtualization.
- Selection, editing, native text overlay and IME.
- Menus, toolbars, dialogs, panes and keyboard.
- Legacy events, controls and dynamic data.

**Exit gate:** representative legacy projects operate in form areas.

### Phase 5 — Modernization and hardening

- DPI, dark/light/high contrast.
- Trackpad/touch/pen gestures.
- SVG/PDF/PNG/JPEG polish and printing.
- Accessibility, performance, fuzzing and leak tests.
- Optional XLS and migration tools.

**Exit gate:** full cross-platform acceptance matrix passes.

### Phase 6 — Release

- Signed/notarized macOS build and Windows package.
- Migration guide and generated API reference.
- Tutorial/sample project and release notes.
- Reproducible build and third-party notices.

---

## 19. Architecture decisions requiring owner approval

Resolve these explicitly; do not let implementation teams silently choose incompatible answers.

| Decision | Recommended baseline | Required confirmation |
|---|---|---|
| Minimum 4D version | Select after SDK/ABI prototype; proposals mention v20+ and 21 LTS | Owner must set supported minimum |
| Native extension | Canonical JSON schema, optionally `.4pvx` ZIP package | Choose default extension/package |
| XLS | Optional; read-first if needed | Confirm read/write requirement |
| XLSX sheets | One-sheet-per-area v1 mapping | Confirm first/active sheet and warning policy |
| Legacy binary files | Converter only if a verified route exists | Supply sample files/runtime if direct migration required |
| External windows | Implement only after original behaviour and SDK support confirmed | Confirm v1 requirement |
| Extended grid dimensions | Preserve legacy default; opt-in larger extents | Confirm exact manual limits |
| Formula functions | Full documented legacy set | Confirm external 4D execution constraints |
| UI toolkit | ImGui chrome + Skia renderer + native text overlay | Prototype accessibility and IME |
| New extensions | Separate namespace/IDs, after parity | Approve extension list and naming |

---

## 20. Required developer deliverables

The developer must deliver:

1. Source repository with reproducible CMake build.
2. Verified contracts and generated command/constant resources.
3. Full implementation and tests for the `PV` API.
4. macOS universal and Windows x64 plug-in packages.
5. Core engine and headless CLI test tool.
6. XLSX, RFC 4180 CSV, native JSON/package and image/PDF codecs.
7. Interactive form-area UI with legacy workflows.
8. Compatibility matrix and test evidence.
9. Migration guide, command reference and user manual.
10. Tutorial/sample 4D project.
11. Architecture decision records and third-party notices.
12. Release pipeline for build, test, sign and package.

## 21. Final engineering directive

Do not build a generic spreadsheet with a thin 4D wrapper. Build a native 4D component whose public programming model remains the classic `PV` interface.

The modern implementation may replace every internal subsystem, but externally observable legacy behaviour must remain stable unless a deviation is explicitly documented and approved. The first successful release is one in which existing 4D View applications can migrate with minimal source changes and gain Unicode, 32-bit parameters, modern document exchange, robust CSV, high-quality graphics, DPI awareness, modern input and reliable offscreen processing.

**A registered command is not an implemented command. A file that opens is not a successful round trip. A visually similar grid is not functional parity.**


---

## 22. Source-specific implementation contract and decisions

This section records decisions that are particularly important in the supplied 23 December 2026 sketch and the five proposals. It overrides any more generic wording elsewhere in this document.

### 22.1 Verified extraction baseline

The supplied archive contains:

- `manifest.json`: 170 command entries, including the area registration entry (`%PVArea`); the manifest currently uses plug-in ID `0` and marks every entry not thread-safe.
- `constants.xlf`: 482 constants distributed across 34 themes.
- Five design proposals: Claude, Gemini, GPT, Grok and Meta.

These counts are extraction baselines, not proof that the command registration identity is correct. The manifest's plug-in ID, area name, command ordering and optional-parameter metadata are unresolved placeholders. The original 2004 plug-in bundle, if available, MUST be used to confirm plug-in ID and command numbering because converted 4D methods may reference commands numerically.

**Required first milestone:** compare every manifest entry, in order, with the original Language Reference and the original plug-in bundle. Publish a signed-off inventory showing exact command name, exact syntax, parameter types, optional parameters, return types, theme, registration number and source page. Do not reorder entries to make an inventory count match.

### 22.2 Compatibility invariants

The following are fixed unless the product owner explicitly approves a breaking change:

- Preserve every legacy command name, parameter order, constant name and constant numeric value.
- Preserve the original four file-format values: `pv view = 0`, `pv tab tab return = 1`, `pv sylk = 2`, and `pv html = 3`.
- Preserve legacy error numbers, including documented examples such as error 86 for insertion inside a dynamic area.
- Preserve RGB `Longint` representation `0x00RRGGBB`; `-1` retains its legacy “ignore” meaning.
- Preserve the legacy 256-colour palette mapping used by `PV Color to index`.
- Preserve 1-based row/column addressing and legacy special values such as mixed-value sentinels (including 65535 and 255 where documented).
- Preserve `PV ON EVENT` callback ordering and its synchronous cancellation contract. The six-Longint callback shape described in the sketch must be verified against the manual and original plug-in before implementation.
- Preserve `PV ON COMMAND` and control/dynamic-column callback parameter conventions.
- Preserve the documented BLOB round-trip and autosave field convention where applicable.
- Preserve the default legacy sheet dimensions of 65,535 rows × 2,048 columns. Larger extents are opt-in and may extend to XLSX limits (1,048,576 × 16,384) only when the host and document format can represent them safely.

All integer parameters and returned integer values in the new ABI use 32-bit signed `Longint`. Where old 4D methods pass `C_INTEGER`, conversion is performed at the plug-in boundary; do not reinterpret the caller's memory as a 32-bit value.

### 22.3 File-format contract: ordinary XLSX is the everyday file

The ordinary user-facing document is `.xlsx`, not a proprietary replacement extension. `pv view` (legacy format value 0) opens and saves an XLSX package that carries both standard workbook content and a private 4D View extension part.

Recommended package layout:

```text
[Content_Types].xml
_rels/.rels
xl/workbook.xml
xl/_rels/workbook.xml.rels
xl/worksheets/sheet1.xml
xl/styles.xml
xl/sharedStrings.xml          (optional)
xl/media/*
customXml/4dview/document.xml
customXml/4dview/relationships.xml
```

The custom part stores information that ordinary OOXML cannot express, including (where applicable):

- Original 4D View formula source and dialect metadata.
- Dynamic field/array definitions and source bindings.
- Cell controls and control-specific properties.
- Event/callback method names and area-level properties.
- Drag/drop signatures and plug-in-specific state.
- Legacy print settings not representable in standard OOXML.
- 4D-specific style metadata, palette-index identity and compatibility flags.

The custom part MUST be versioned, namespaced and relationship-linked through OOXML. It MUST NOT overwrite or corrupt standard Excel parts. The workbook remains usable in Excel/LibreOffice if the custom part is stripped; only 4D-specific behaviour may be lost.

When importing a workbook that has been edited by another application, validate each custom extension record against its target cell/range fingerprint. If a row, column, sheet or cell identity has changed, discard only the stale extension record, preserve the standard workbook content, and emit a structured warning. Never attach a control, callback or dynamic binding to a different cell merely because its old address still exists.

`PV Area to blob` MUST return the same XLSX bytes as a normal save of the corresponding document. `PV BLOB to area` MUST accept that representation and restore supported 4D extension parts. Save atomically and ensure the resulting package passes ZIP and OOXML structural validation.

A standalone `.4pvx` ZIP/JSON package MAY be offered as a diagnostic or future native archival format, but it is not the default everyday file in v1 and must not replace `.xlsx` compatibility.

### 22.4 Format constants and extension values

Keep the four legacy format values unchanged. Allocate new values beginning at 100, after checking all existing constants and reserved ranges:

| Proposed value | Constant | Read | Write |
|---:|---|---:|---:|
| 100 | `pv xlsx` | Yes | Yes |
| 101 | `pv xls` | Optional | Optional |
| 102 | `pv csv` | Yes | Yes |
| 103 | `pv pdf` | No | Yes |
| 104 | `pv png` | No | Yes |
| 105 | `pv jpeg` | No | Yes |
| 106 | `pv svg` | No | Yes |

The values above are proposed extension values and MUST be checked against the complete constants inventory before they are committed. Existing values may not be renumbered. HTML write support remains compatible with the legacy value; read support is not required unless the manual says otherwise.

### 22.5 CSV contract

CSV uses UTF-8 by default and an RFC 4180-compatible state machine. Required behaviour:

- CRLF record terminators on output.
- Commas, quotes, CR and LF inside quoted fields.
- Embedded quotes doubled.
- Empty fields and trailing empty fields retained.
- Equal field count per record for generated rectangular exports.
- Optional UTF-8 BOM on output for Excel interoperability; input accepts BOM.
- Parser reports malformed quoting with row and column diagnostics.
- Import does not evaluate formula-looking strings.
- Formula-injection neutralization on export is an explicit option, not silent default data mutation. If enabled, it must be documented and report modified fields.
- Legacy `pv field tag`, `pv record tag` and `pv field wrapper` behaviour remains available for tab-delimited and clipboard paths; CSV defaults follow RFC rules.

### 22.6 Formula dialect and translation

Maintain two formula front ends:

1. **4D View dialect:** user entry and `PV SET CELL FORMULA`, preserving legacy syntax, separators, operators, name resolution and coercion.
2. **Excel dialect:** formulas imported from XLSX, parsed according to OOXML/Excel syntax.

Both produce a shared internal AST where semantics are equivalent. Store original source text and dialect metadata so that round-trip export does not rewrite formulas unnecessarily.

The implementation MUST explicitly test and resolve these source-manual ambiguities before claiming parity:

- Operator precedence, especially the manual's apparent grouping of multiplication, division, exponentiation and concatenation.
- `Rate2` printed formula versus its numeric example.
- `PeriodNumber2` truncation/rounding behaviour.
- Negative-number semantics for integer division and remainder.
- Locale-specific decimal and argument separators.
- Name-resolution priority: cell reference, cell name, 4D View function, project method, 4D command, variable.
- Whether external methods/commands can be called during recalculation and on which process.

Do not “correct” an apparent manual inconsistency based on Excel conventions. Reproduce observed legacy behaviour, or document a product-owner-approved deviation.

Excel functions unsupported by the 4D View evaluator must retain their formula source and cached result, display the cached result and be marked unsupported. Never silently replace them with a guessed formula.

### 22.7 Formula trust policy

The sketch's security change is deliberate and is the one intentional default-behaviour difference:

- Documents constructed programmatically through the legacy API retain the legacy trust default.
- Documents loaded from external files start with external formula calls disabled.
- External 4D methods, commands and variable access are permitted only after the host explicitly trusts the document and the configured allow-list permits the call.
- `PV` allow-list commands remain source-compatible.
- A blocked call returns a defined formula error and cannot execute as a side effect of opening, importing, recalculating or previewing an untrusted document.
- Trust transitions are explicit and auditable. A UI prompt alone is not sufficient unless the host records the decision.

### 22.8 Legacy document migration

Do not claim direct `.4pv` or legacy BLOB compatibility until a parser is demonstrated against real files. The old binary layout is not specified by the supplied manuals.

Prototype the proposed migration route using 4D View Pro's `VP Convert from 4D View` command:

1. Convert legacy BLOB to a View Pro object.
2. Load into an offscreen View Pro area.
3. Export to XLSX.
4. Open the XLSX in the new plug-in.
5. Compare values, formulas, formats, pictures, dimensions and print settings.

This path is unverified and may lose dynamic links, controls and callbacks. Publish a migration report that lists exactly what survives, what is converted, and what is lost. Provide a clear unsupported-format error when migration is not possible.

The 2004 open dialog also references `.4tp`, `.4sp` and `.4qr`. These formats require separate specifications and must not be advertised as supported until their structures and conversion paths are established.

### 22.9 External window and Quick Report behaviour

The original “Open external window” workflow must be checked against current 4D SDK and form APIs. The preferred v1 direction is a component method that opens a normal 4D form window containing a plug-in area, rather than relying on a removed legacy external-window mechanism. This must be prototyped and approved.

The Quick Report destination labelled “4D View” belongs to 4D itself and may no longer be extensible. Do not promise restoration of that destination. Preserve the programmatic report APIs (`PV REPORT ONE` and `PV REPORT MANY`) and provide a documented helper method/sample workflow.

### 22.10 UI parity inventory

The interactive implementation must include the legacy user workflows, not merely a cell grid:

- Menus: File, Edit, View, Insert, Style, Tools and Database.
- Toolbars: Standard, Numbers, Style and Borders, plus formula bar; hide, dock and float where host support allows.
- Grid headers, multiple splitters, discontinuous selection, in-cell/formula-bar editing and 25–1000% zoom.
- Formula insertion pop-up grouped into Database, Math, Strings, Logical, Date/Time, Trigonometry, Financial, Cell Names and Cell References.
- Format dialog pages: Font, Color, Alignment, Format and Attributes.
- Style sheets for cells, headers, page header/footer and user-named styles.
- Find/replace, names, Go To, four-key sort, paste/clear choices, insert/delete, row/column sizing, preferences, print options, page setup, preview and document information.
- Database workflows for importing fields, reports, pictures, linked cells and linked columns.
- Advanced Properties/Code page only if the current 4D form editor still exposes a supported extension point; otherwise provide equivalent component documentation and sample methods.
- Localized UI; English and Japanese are v1 languages.
- Legacy keyboard shortcuts, using Command in place of Ctrl on macOS.

Every menu and toolbar item must route through the same command registry used by `PV EXECUTE COMMAND`, `PV SET COMMAND STATUS` and `PV GET COMMAND STATUS`.

### 22.11 Pointer and gesture contract

Legacy events and modifier values remain unchanged. New gestures are opt-in extensions and use new event identifiers.

| Input | Expected action | Event contract |
|---|---|---|
| Click/tap | Select cell/row/column | Legacy clicked event |
| Double-click/double-tap | Edit or header autofit | Legacy double-click event; preserve click-before-double-click order |
| Right-click/contextual click/long press | Context menu | Legacy right-click/contextual events as applicable |
| Wheel/two-finger scroll | Smooth vertical/horizontal scroll | Legacy scrolled event |
| Pinch or Ctrl/Command + wheel | Pointer-centred zoom | New zoom-changed event, proposed ID 100 after collision audit |
| Two-finger double-tap | Toggle 100% and fit selection | New zoom-changed event |
| Touch drag | Scroll or manipulate selection handles | Existing selection/scroll events where meaningful |
| Pen | Pointer-equivalent select/edit | Existing click/hover events |

The proposed event ID 100 is provisional and must be checked against all legacy and reserved event values. Native event interception is a prototype gate: macOS view/event monitor and Windows window-message handling must be validated without breaking 4D's own input routing.

### 22.12 Data-binding implementation

Dynamic field and array areas must remain lazy views over 4D data sources:

- A dynamic area does not eagerly materialize all rows as cells.
- The renderer requests only visible row ranges.
- Dynamic callbacks receive the documented first-row and row-count arguments.
- Source edits invalidate affected visible rows and cached values.
- Sort operations preserve a source-index mapping and do not mutate source ordering unless the legacy contract says they do.
- Writes validate target type and transaction state before changing the source.
- On record deletion, transaction rollback, form unload or process termination, bindings detach safely.
- No callback or pointer may survive its owning process/area.
- Field, variable, method and report operations remain cooperative unless individually proven safe by SDK contract and tests.

### 22.13 Print and picture semantics

- Preserve the six legacy picture mapping modes and their exact placement/scale semantics.
- Preserve picture ordering and the documented renumbering behaviour after removal.
- `PV Add picture` accepts 4D pictures and stores PNG/JPEG/SVG/PDF source bytes unchanged where possible.
- PICT and QuickDraw are not supported in the new runtime; return a clear conversion error or use a separately approved converter.
- `PV Create picture` returns SVG or PNG at a requested scale.
- Print/PDF/raster output uses the light document theme by default.
- Preserve all 30 legacy print properties and the page setup semantics.
- Print settings BLOB is versioned and migrated; old BLOB compatibility must be proven, not assumed.

---

## 23. Required prototypes before production implementation

These prototypes are mandatory because they represent the largest technical or compatibility risks:

1. **SDK and ABI prototype:** command registration order, plug-in ID, 32-bit parameter marshalling, optional parameters, callbacks and area lifecycle.
2. **IME/accessibility prototype:** native text overlay, Japanese IME candidate positioning, focus transitions, screen-reader tree for the grid.
3. **DPI prototype:** macOS backing scale and Windows per-monitor DPI; move a live area between monitors and validate hit testing.
4. **Gesture prototype:** pinch, two-finger scroll, contextual click and touch target scaling without disrupting 4D event delivery.
5. **XLSX extension prototype:** save custom XML, open/save in Excel and LibreOffice, then verify extension retention or fingerprint-based stale-record handling.
6. **Formula parity prototype:** execute a golden suite against a running 4D View 2004 instance and compare results, errors and reference adjustment.
7. **Migration prototype:** legacy BLOB → View Pro → XLSX → new plug-in, with a loss report.
8. **Skia packaging prototype:** build and sign the renderer on macOS universal and Windows x64; verify PDF/SVG output and font handling.

No architecture choice dependent on these prototypes should be treated as fully validated before the relevant prototype passes.

---

## 24. Command implementation workflow

For each command in the manifest:

1. Verify its exact syntax against the manual.
2. Record parameter type, optionality, default, input/output direction and return type.
3. Define validation order and exact legacy error behaviour.
4. Define area-type support and thread class.
5. Define document state changes and whether the modified flag changes.
6. Define callback/event side effects.
7. Implement a typed handler in the adapter/core boundary.
8. Add unit tests for the core operation.
9. Add 4D integration tests for marshalling, callbacks, errors and process context.
10. Add regression tests for boundary and malformed inputs.
11. Update generated docs and compatibility matrix.

Command handlers must not contain document algorithms directly. They validate/marshal arguments, invoke a typed service, map errors and marshal results. This keeps the engine testable without a running 4D process.

---

## 25. Final release gate

In addition to the acceptance criteria above, v1 MUST NOT ship until:

- The original 2004 command ordering and plug-in identity are verified.
- All 482 extracted constants are compared with the manual and retained without renumbering.
- The 170-entry manifest is reconciled with the full command inventory, including the area registration command and any optional/hidden entries.
- The exact legacy default dimensions and the opt-in extended-size behaviour are tested.
- XLSX custom-part behaviour is validated after Excel and LibreOffice round trips.
- Formula ambiguities identified in §22.6 are resolved against the original runtime or documented as approved deviations.
- The trust policy for external formula calls is implemented and security-tested.
- The migration tool reports data loss rather than silently dropping unsupported content.
- The interactive UI parity checklist is test-covered.
- macOS and Windows packages pass the same compatibility suite.

