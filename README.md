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
| `data/` | Game Data files ready to drop in |
| `src/` | SKSE plugin (CommonLibSSE-NG, SE/AE/GOG) |
| `tests/` | `python3 tests/rules_test.py`: C++ rules vs the preview's JavaScript |

## Plugin

- `BookPool` gives each bound book one of the 250 BOOK forms and writes its title, cover model and value onto it.
- `BookText` detours `BookMenu::OpenMenu_Impl` (IDs 50122 / 51053) so pool books open with the player's text.
- `Serialization` keeps drafts, library, printed stock, sales and reputation in the co-save.
- `Bridge` is every action the preview's page takes on `state`, done on the real save, gold and vanilla items.
- `PressRig` moves the press nodes (HQ_Carriage, HQ_Lever, HQ_Screw, HQ_Platen, HQ_Tympan, HQ_Frisket, HQ_Sheet) with the preview's numbers.
- `Ui` hosts the page in the HTML UI layer (not wired yet).

## Building

CI runs only by hand (Actions > build > Run workflow) or on a `v*` tag, and uploads a ready-to-install zip.

Credits: see CREDITS.md. The press model credit must ship with the mod.
