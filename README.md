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
| `data/` | Game Data files ready to drop in (meshes, textures, Hearthquill.esp, Magelight/Hearthquill menu) |
| `tools/make_ingame.py` | Builds the in-game menu from the preview: `data/Magelight/Hearthquill` (page, fonts, cover pictures) |
| `art/covers.py` | The 45 recoloured covers (9 vanilla covers x 5 dyes), the preview's `dyeTex()` ported exactly |
| `art/dump_binding.py`, `art/binding.py` | Binding pieces (sewn block, hide, hinged cover) dumped from a full preview run, built as NIFs |
| `src/` | SKSE plugin (CommonLibSSE-NG, SE/AE/GOG) |
| `tests/` | `rules_test.py` (C++ rules vs the preview's JS), `dye_test.py` (cover dye vs the preview's JS), `ingame_test.py` (the in-game page as Magelight runs it) |

## Plugin

- `BookPool` gives each bound book one of the 250 BOOK forms and writes its title, cover model and value onto it.
- `BookText` detours `BookMenu::OpenMenu_Impl` (IDs 50122 / 51053) so pool books open with the player's text.
- `Serialization` keeps drafts, library, printed stock, sales and reputation in the co-save.
- `Sync`: the page keeps the preview's own `state` and saves it after every action; Sync applies what changed to the
  game (gold, vanilla materials, the bought press, a newly bound book's pool form and the bound original).
- `PressRig` moves the press nodes (HQ_Carriage, HQ_Lever, HQ_Screw, HQ_Platen, HQ_Tympan, HQ_Frisket, HQ_Sheet) with the preview's numbers.
- `WebUi` hosts the page in Magelight UI (required, 1.5.0+): F6 (`Hearthquill.ini` iMenuKey) opens the writing desk,
  using the press opens the Print tab. Magelight has no WebGL, so the page shows covers rendered from the preview, and a
  print run is handed to the real press in the world (that minigame is the next piece).

## Building

`git submodule update --init` (CommonLibSSE-NG, same commit as Hearthsworn). CI runs only by hand (Actions > Build Hearthquill > Run workflow) or on a `v*` tag, and uploads a ready-to-install package.

Credits: see CREDITS.md. The press model credit must ship with the mod.
