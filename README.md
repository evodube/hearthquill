# Hearthquill

Skyrim SE SKSE mod in the Hearth series: write your own books, bind them, print copies on a printing press and sell them.

**The preview is the spec.** `preview/index.html` plays the whole loop in a browser. The game does the same thing with
the same numbers: the in-game menu is that page, `src/Rules.cpp` is a line-for-line port of its rules
(`tests/rules_test.py` checks the two against each other), and the press meshes are built from the preview's own geometry.

## Layout

| Path | What |
| --- | --- |
| `preview/` | The browser preview (index.html, 3D module `p3new.js`, assets). Edit `p3new.js`, then `python3 tools/splice.py`. |
| `tools/` | splice.py, p3test2.py (Playwright run of the whole print), Skyrim readers (bsa, books, nif, glb) |
| `art/` | NIF + DDS pipeline: `build.py` writes `data/meshes` and `data/textures` from `preview/assets/press.json` and `art/tools.json` (dumped from the preview by `dump_tools.py`); `view.py` renders the built NIFs from their bytes |
| `esp/gen_esp.py` | Writes `data/Hearthquill.esp` (ESL-flagged): 250 pool BOOKs (0x800-0x8F9), press activator (0xA00), prop statics (0xA01-0xA04) |
| `data/` | Game Data files ready to drop in (meshes, textures, Hearthquill.esp, SKSE/Plugins/Hearthquill: menu fonts and cover pictures) |
| `tools/render_covers.py` | Pictures of the 54 cover looks as the preview renders them, and the menu fonts, into `data/SKSE/Plugins/Hearthquill` |
| `art/covers.py` | The 45 recoloured covers (9 vanilla covers x 5 dyes), the preview's `dyeTex()` ported exactly |
| `art/dump_binding.py`, `art/binding.py` | Binding pieces (sewn block, hide, hinged cover) dumped from a full preview run, built as NIFs |
| `src/` | SKSE plugin (CommonLibSSE-NG, SE/AE/GOG) |
| `tests/` | `rules_test.py` (C++ rules vs the preview's JS), `dye_test.py` (cover dye vs the preview's JS), `pages_test.py` + `pagetest.cpp` (native pagination vs the preview's), `markup_test.py` + `editor_test.cpp` (editor markup vs the preview's load/serialize; scripted typing; page turns; `drawshot.py` renders a frame) |

## Plugin

- `BookPool` gives each bound book one of the 250 BOOK forms and writes its title, cover model and value onto it.
- `BookText` detours `BookMenu::OpenMenu_Impl` (IDs 50122 / 51053) so pool books open with the player's text.
- `Serialization` keeps drafts, library, printed stock, sales and reputation in the co-save.
- `Overlay` + `Menu`: the menu, drawn natively with ImGui over the game (no other mod needed), as Hearthsworn's classic
  ledger is. F6 (`Hearthquill.ini` iMenuKey) opens and closes it (with [Hearthhub](https://github.com/evodube/hearthhub)
  installed, its launcher opens it instead and F6 only closes it, until Hearthquill is unticked there: `Hub`). It is the
  preview's menu: same tabs, wording, palette and fonts, and each action is the preview's function ported onto the same
  state object.
- `Book`: the preview's tokenize / paginate / page layout on the same page box and font (`tests/pages_test.py`).
- `Editor`: the writing desk's WYSIWYG manuscript editor (no visible tags; Heading, Centre, Bold, Italic, Page break,
  Show tags; word wrap, caret, selection, mouse, clipboard, undo/redo). Reads and writes the preview's markup exactly
  (`tests/markup_test.py`).
- `Reader`: the two-page spread for Preview and Read, with the preview's half-page fold turn, pager and Page box.
- `Sync`: applies each change of that state to the game (gold, vanilla materials, the bought press (owned only: printing is done from the menu, nothing is placed in the world), a newly bound book's
  pool form and the bound original).
- `PressRig` moves the press nodes (HQ_Carriage, HQ_Lever, HQ_Screw, HQ_Platen, HQ_Tympan, HQ_Frisket, HQ_Sheet) with the preview's numbers.

## Building

`git submodule update --init` (CommonLibSSE-NG, same commit as Hearthsworn). CI builds on every push to `main` (or by hand), publishes the package to the `dist` branch and its logs to `ci-logs`.

Credits: see CREDITS.md. The press model credit must ship with the mod.
