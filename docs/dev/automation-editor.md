<!-- Copyright (c) 2026 The QtDMM developers -->
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# QtDMM Automation Editor

A block editor that writes Python scripts for QtDMM's Python package
(`tools/qtdmm-py`). It is its own program, `qtdmm-automation-editor`, with
its own menu entry (`io.github.qtdmm.qtdmm.automation.desktop`). It shares
no code with `qtdmm_core`; the main build leaves `src/automation/` out
(`cmake/automation.cmake` builds it).

## Packages

- Linux: `bin/qtdmm-automation-editor` and its desktop file next to QtDMM's
  (deb, rpm via `qtdmm.spec`, Flatpak exports it by the app id prefix).
- Windows: `bin\qtdmm-automation-editor.exe` in QtDMM's installation, its
  own windeployqt run, a start menu entry (`CPACK_PACKAGE_EXECUTABLES`).
- macOS: its own bundle, `QtDMM Automation Editor.app`, in the same .dmg;
  the CI checks its libraries, signs it ad hoc and starts it (`--version`).

## Layout

- `src/automation/core/` (QtCore only, library `qtdmm_automation_core`)
  - `BlockDefinition`, `BlockRegistry`: the blocks, read from JSON
  - `Block`, `BlockModel`: the workspace; blocks, connections (type-checked,
    no cycles), variables, declared names (form parameters); JSON with
    `format` 1
  - `PythonGenerator`: template substitution per block, operator
    precedence by `order`, imports collected at the top
- `src/automation/ui/` (Qt Widgets, library `qtdmm_automation_ui`, no
  `qtdmm_core`): `AutomationWindow` (the tabs, one toolbar for the current
  tab, undo via `QUndoGroup`), `AutomationDocument` (one script: model,
  undo stack, file, blocks or Python), `WorkspaceView` (drag, snap,
  inline editing, zoom), `FlyoutView` (the palette), `BlockItem` (shapes and
  layout, sizes in `blockmetrics.h`), `SnapshotCommand` (undo), `FindBar`
  (find and replace in a Python tab), `CodeEdit` (the text of a Python
  script), `PythonHighlighter`, `TileButton`. QtDMM's script editor and
  *Add device* use these too: `qtdmm_core` links `qtdmm_automation_ui`,
  never the other way round.
  `automation.h` is what a host program calls: `initResources()`,
  `installTranslator()`, `loadBlockSets()`. The resources and translations
  are in the library.
- `src/automation/main.cpp`: the program `qtdmm-automation-editor` around it
- `assets/automation/blocks/`: `standard.json` (logic, loops, math, text,
  lists, variables, functions), `qtdmm.json` (Form, QtDMM, Bench)
- `assets/automation/samples/`: the samples of the toolbar

## A block

```json
{ "type": "qtdmm_read", "category": "QtDMM", "colour": "#c0662b", "shape": "value", "output": "Number",
  "rows": [ [ { "label": "reading of" }, { "input": "DEV", "check": ["Device"], "empty": "None" },
              { "label": "mean of" }, { "field": "AVG", "kind": "number", "default": "1" } ] ],
  "python": "{DEV}.read(avg={AVG})" }
```

Rows hold labels, fields (`text`, `number`, `identifier`, `variable`,
`reference`, `dropdown`, `stringlist`), value inputs and statement inputs.
A field with `"declares": "parameter"` names something; a `reference` field
with `"refers": "parameter"` offers those names. A `text` field with
`"suggest": "device"` (or `"alarm"`) offers the names the host knows while
it is edited (`AutomationDocument::setSuggestions()`; QtDMM gives its open
devices and their alarms), and still takes any other text: a script may be
written for a device that is not open now.

## The form

The *script with form* block writes an `argparse` parser. QtDMM runs a
script with `QTDMM_DESCRIBE=1` to read its arguments for the start dialog,
so the parser comes before `qtdmm.connect()`.

## In QtDMM

QtDMM's `ScriptEditor` hosts blocks itself: a `.blocks.json` tab holds an
`AutomationDocument` (`Tab::blocks`, `Tab::edit` null). F5 saves it and
writes `x.py` next to it with `ScriptEditor::generatedPython()`: two comment
lines and `# qtdmm-blocks-sha256: <hash of the code below>`.
`isUntouchedGenerated()` checks that hash: such a file is replaced without
asking, and *Edit as Python* takes it over; any other `x.py` is asked about
(F5) or left alone (`x-2.py`). `generated()` tells `ScriptsMenu`, which
trusts the `.py` when the blocks are trusted (`ScriptLibrary` hash; a new
blocks script is trusted when written). The `.py` is what the Scripts menu,
`QTDMM:SCRipt` and alarms see; `ScriptLibrary` knows no blocks.

Tracebacks: `PythonGenerator::lineBlocks()` gives the block id of each line
of the code (0 for imports and blank lines; a value block counts as its
statement), `AutomationDocument::python(&lines)` passes it on. `writePython()`
keeps that map and the `x.py` path in the tab as of the run, so later edits
do not shift it. `appendOutput()` makes a line of that `x.py` (minus the
three head lines) a `block:<id>` link; a click calls
`WorkspaceView::showBlock()`, which selects and scrolls to it, or says in
the status line that the block is gone. Other files stay file links.

## Blocks or Python

Every script has its own tab, blocks and Python side by side. *New*, *Open*
and the samples open a new tab, unless the tab shown is new and untouched; a
file open already gets its tab shown. *New* asks how the script is written:
with blocks, or in Python (then the tab shows only the code, in `CodeEdit`
of QtDMM's script editor: line numbers, indenting, Ctrl+/, brackets; with
`FindBar` for find and replace, Ctrl+G for a line). *Edit as Python* (the
button above the generated code, and the menu) turns the blocks into their
Python and goes on in Python; there is no way back. The blocks file stays as it was
saved, the Python is saved as a `.py` of its own (Save as, `x.py` offered for
`x.blocks.json`). *Open* takes both: `.blocks.json` as blocks, anything else
as Python.

## Translations

The editor has its own `.ts` files, `assets/automation/translations/automation_<lang>.ts`
(QtDMM's stay apart); `update_translations` updates both. The block texts
(categories, labels, the shown names of dropdown choices) come from the JSON:
`tools/automation_texts.py` writes them into `src/automation/core/blocktexts.cpp`
for lupdate, context `AutomationBlocks`; ctest `automation_texts` fails when
the file is behind the JSON. A word with two meanings gets a `"context"` in
the JSON (`{"label": "to", "context": "set to a value"}`), which becomes the
translator's comment. Values, defaults and the Python are never translated.

## The start block "when an alarm raises"

`qtdmm_when_alarm` (category Bench) runs its blocks only when QtDMM starts
the script as an alarm's action and the state matches (`QTDMM_ALARM_STATE`
`raised` or `cleared`). The alarm's name, unit, device name
(`qtdmm_alarm_text`), its value (`qtdmm_alarm_value`) and its device
(`qtdmm_alarm_device`) come from the environment, see the user guide on
alarms. Sample: *Supply off when an alarm raises*. In QtDMM the script is
chosen as the alarm's *Script when raised* (or *when it clears*) after it
has run once from *Scripts*.

## Tests

`ctest -R automation` (`tests/test_automation.cpp`): every block alone gives
valid Python (with `python3`), golden outputs of the samples, the model's
rules, and the form's arguments read back as QtDMM does (`QTDMM_PY`, set by
ctest).

## Open

