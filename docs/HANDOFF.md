# Hearthquill handoff

Dec 4, 2026

## Overview

Hearthquill is a Skyrim SE (1.5.97) SKSE mod in the Hearth series: the player writes their own books, binds them, prints copies on a printing press and sells them. The browser preview plays the whole loop and is the spec: the in-game build must behave exactly like it. The in-game build has started in evodube/Hearthquill.

| What | Where |
| --- | --- |
| Live preview | [Hearthquill Preview](https://claude.ai/artifact/UA8FYXoJtsPBM6EZwo2vAP) (artifact dbece7fb-b73d-4eaa-82fc-e9287a4d52dc) |
| Repo | evodube/Hearthquill: preview/, art/ (NIF pipeline), esp/, src/ (SKSE), data/, tests/ |
| Game-ready meshes/textures (Dan's PC) | ...\Hearthquill press\game\meshes\Hearthquill and ...\game\textures\Hearthquill |
| Blender work and exports (Dan's PC) | C:\Users\Dan\Desktop\Fallout 4 Utilities\BSA Browser\Hearthquill press\ |
| Extracted vanilla meshes / textures | BSA Browser\New folder\meshes and BSA Browser\New folder (3)\textures |
| Game data | G:\Program Files\Steam\steamapps\common\Skyrim Special Edition\Data |

The preview tabs are Writing desk, Preview, Bind cover, Library and Print. Everything below describes the preview as last published (version 1796357493-2108).

## Design decisions

These are the choices Dan made; treat them as settled unless he reopens them.

| Topic | Decision |
| --- | --- |
| Book count | Hard cap of 250 bound books (a fixed pool of BOOK forms) |
| Book length | 40,000 characters, matching the longest vanilla book; drafts need at least 500 visible characters to bind |
| Covers | 9 distinct vanilla covers, plus 5 recolours (Oxblood, Forest, Midnight, Ebony, Saddle) offered as a colour option rather than extra covers |
| Editor | WYSIWYG manuscript editor with no visible tags, centred on its own tab; the page preview lives on a separate tab |
| Drafts | Save book / drafts; New book never erases work |
| Desk buttons | Grouped clearly, test button removed |
| Page turning | Two-half page fold; spine must not move; a Page [  ] box under the spread jumps to a 2-digit page |
| Price | Length value × reputation multiplier × print grade |
| Binding hide | The cover is cut from one of the run's Leather (one hide covers up to 10 copies) |
| Reputation | Starts at level 1 |
| Printing cost | About 10% of price, paid in vanilla items |
| Press | Bought from a menu for 1,000g |
| Print quality | A print minigame; its grade changes the sale price |

Pricing as implemented:

```
price = round((10 + 0.6 * sqrt(visibleChars)) * REPM[level] * GRADE)
```

- REPM by level: 1, 1.2, 1.4, 1.6, 1.8, 2, 2.25, 2.5, 2.75, 3. Level thresholds (reputation): 0, 10, 30, 60, 100, 160, 240, 350, 500, 700.
- GRADE: Fine 1.1, Good 1, Smudged 0.85. Fine is an average of 80+, Smudged under 50.
- Merchants pay 50% of value. Each title sells 3 + level copies a week at full price, then −20% per extra copy, down to a 30% floor.

Materials for a run of n copies (pages = page count of the book):

| Item | Amount | Value | Form ID (Skyrim.esm) |
| --- | --- | --- | --- |
| Roll of Paper | ceil(pages·n / 50) | 4 | 033761 |
| Inkwell | ceil(pages·n / 100) | 1 | 04C3C6 |
| Charcoal | 1 | 2 | 033760 |
| Leather Strips | ceil(n / 4) | 3 | 0800E4 |
| Leather | ceil(n / 10) | 10 | 0DB5D2 |

## Print minigame as built

A print run is four steps; each scores 0–100 and the average sets the grade. A 2D fallback exists if WebGL fails, but it still uses the older timing mechanics.

1. **Ink the type.** A hand roller (composition drum, iron fork, turned handle) is held and rolled up and down the forme. The drum turns as it moves; ink goes on in proportion to distance rolled, sideways sliding lays none. Score = share of type cells evenly inked; rolling one spot far too often marks it over-inked (−3 each). Done button or Enter ends the step.
2. **Lay the paper.** The sheet (same 44×30 size as the forme) waits above the inked type; drag it onto the type and let go. Within 3.5 units it snaps square. No timing. Frisket then tympan fold down and the carriage runs fully in.
3. **Pull the press.** Two pulls, the bed fully under the platen both times. Hold the mouse and drag right to haul the bar round (Space still works as hold-to-pull). Let go in the gold band (0.66–0.80 of travel); pulling to the end tears the paper. The bar swings at most 27° so it never enters the cheek (contact is at 30°). Afterwards the carriage runs out, tympan and frisket lift, and the printed sheet lies on the type.
4. **Bind the book**, on the rail ends to the right of the press:
   1. Punch five holes along the spine with an awl (click each gold ring).
   2. Sew string through each hole in turn; it wraps the spine and ties off in a knot at the last hole.
   3. Cut the cover from a hide with the vanilla embalming scissors: hold and drag round the chalk outline (opened cover plus turn-in). The scissors stay near the line; the cut wavers as much as the hand does, and that wavering is the binding score. The cut shows as a pale edge over the chalk.
   4. Brush paste over the cut leather until 92% is covered; paste shows as a capped milky sheen.
   5. Drag the sewn book onto the leather, spine to the fold line (snaps within 3.5).
   6. Drag the free side across to fold the leather up the spine and over the top; the outside shows clean leather. The chosen cover model then appears, spine on the left.

The table and its props were removed at Dan's request; binding happens beside the press. The tympan and frisket are plain wood and the tympan points (pins) are gone.

## 3D press and assets

The press is "Colonial Printing Press" by morzenmebs (CC BY 4.0), reduced to about 11k triangles in Blender, split into working parts and retextured with vanilla-derived textures. The credit line is in the preview and must ship with the mod.

| Part (Blender object) | Pivot (Skyrim units) | Moves |
| --- | --- | --- |
| HQ_Frame | 0, 0, 0 | static |
| HQ_Screw | 0, 0, 114.957 | turns with the bar |
| HQ_Lever (the bar) | 0, 0, 102.572 | swings toward the pressman, max 27° |
| HQ_Platen | −0.58, 0.112, 76.46 | comes straight down 6.9, never turns |
| HQ_Carriage (bed joined in) | 86.9, 0, 55.7 | runs in along x by 86.9 |
| HQ_Tympan (parent Carriage) | 123.8, 0, 57.5 | folds −136° |
| HQ_Frisket (parent Tympan) | 168, 0, 101.5 | folds −134° |

- Blender file hearthquill_press.blend has scenes HearthquillPress and HearthquillInkBall; exports hearthquill_press.glb and inkball.glb (ink balls are no longer used). Units: 1 Blender unit = 1 Skyrim unit, Z up.
- Materials per object as HQ_{mat}_{part}: planar tile UV (tile 110), a second UV layer with baked AO (Cycles) and baked edge wear (Bevel node), exported as HQ_*_AO.png and HQ_*_EDGE.png.
- Textures: presswood (warm-graded vanilla woodwall01) + normal, pressiron, pressstone, pressfloor (woodwalkway01).
- In the preview, the stone bed and the tympan wood use a small depth offset because their faces sit exactly on the surrounding wood and iron (this stopped the flicker).
- The Blender animation (310 frames, 30 fps) matches the preview: sheet lowered onto the forme (HQ_Sheet, parented to the carriage), frisket then tympan fold, carriage fully in, two pulls at a clean release (bar 19.7°, platen down 6.98), carriage out, tympan and frisket lift. hearthquill_press.glb re-exported with it.

Vanilla assets used in the preview: the 9 book cover meshes and textures, tgparchmentpaper (sheet), leather01 (hide), largebookpaper01, and the embalming scissors clutter\ruins\ruinsscissor01.nif with textures\clutter\ruins\RuinsTools.dds (exported to shears.json / ruinstools.jpg). The roller, awl, needle, string, paste brush and hide shape are built in code.

## Preview code map

The preview is one self-contained index.html plus an assets folder; the 3D press module is edited in p3new.js and spliced into the page. three.js r128 loads from cdnjs.

| Piece | Where / names |
| --- | --- |
| Skyrim book markup | tokenize, build, paginate; Book(stage, pager) renders the two-half page fold |
| Editor | #text.ed with load(markup) / serialize(); blocks are divs with classes h, c, pb; inline b / i |
| Drafts | state.drafts, state.cur, saveDraft, leaveCurrent, loadDesk, updSave |
| Covers | DYES, dyeTex, G.thumb, G.makeCover(cover, dye) |
| Print tab | renderPrint, renderRun, needs, bookValue, sell, weekLimit, saleFactor, updPurse; STEPS holds the step titles and hints |
| 3D module P3 | P3.ink, P3.paper, P3.pull, P3.bind, P3.reset, P3.fail (falls back to the 2D canvas); helpers slideBed, stepBed, tween, DEG, hitY, view, printSheet |
| Key constants | BEDX 86.9, BEDTOP 57.8, binding surface TX −87 / TZ 14 / Y0 54.2 |
| Assets | books.json, props.json, press.json (pivots + parts), shears.json, inkball.json (unused), textures as .jpg / .png |

Workflow used:

- Edit p3new.js, then run tools/splice.py. It writes the module into index.html and a hooked copy into test.html (test hooks __sheet, __mark, __outline, __glue, __book, __fold); index.html must stay free of hooks.
- tools/p3test2.py drives the whole print in Playwright with SwiftShader (shadows off), saving screenshots t_*.png. A full run takes about 4 minutes.
- Publish with publish_files in patch mode (index.html plus any changed assets).
- Skyrim data readers in tools: bsa.py, books.py (ESM records, localized strings), nif.py (SSE BSTriShape, skin partitions), glb.py.

The cloud workspace is temporary; the zip and the published artifact keep every file.

## In-game implementation plan

The plan keeps the mod light on requirements (SKSE only, unlike Dynamic Book Framework) by reusing a fixed pool of forms. None of this is built yet.

- **Books:** the ESP holds 250 BOOK forms. The SKSE DLL restores each bound book's title, cover and text from the co-save, and swaps the text in when BookMenu opens.
- **Covers:** chosen per form by swapping model and texture. Skyrim can't tint book meshes, so the 5 recolours ship as extra textures.
- **Materials:** the vanilla items and form IDs in Design decisions; costs follow the materials formula.
- **Press:** unlocked through a menu purchase (1,000g); the minigame needs the press and ink-roller meshes exported to .nif, plus the binding tools.
- **Engine notes:** Skyrim SE 1.5.97; SSE NIF triangle counts are u16 for bsver < 130; book text 40,000 characters max.

## In-game build (started)

- NIFs (art/build.py, from preview/assets/press.json and the tools dumped from the running preview): HQ_Press.nif with nodes HQ_Frame, HQ_Screw, HQ_Lever, HQ_Platen, HQ_Carriage > (HQ_Forme, HQ_Sheet > HQ_SheetBlank / HQ_SheetPrinted, HQ_Tympan > HQ_Frisket), two static convex-hull collisions (body, rails); HQ_InkRoller.nif (node HQ_RollerDrum turns), HQ_Awl, HQ_Needle, HQ_PasteBrush. Baked AO and edge wear are vertex colours; tympan/frisket paper panels are wood. SSE layout copied from vanilla (tangent = +v, bitangent = +u, as vanilla stores them). art/view.py renders the built files from their bytes.
- ESP (esp/gen_esp.py): ESL-flagged Hearthquill.esp, HQ_Book001-250 at 0x800-0x8F9 (VendorItemBook keyword), HQ_PressActivator 0xA00, props 0xA01-0xA04.
- SKSE (src/, CommonLibSSE-NG submodule at Hearthsworn's commit): Rules (line-for-line port; tests/rules_test.py), BookPool, BookText (MinHook detour on BookMenu::OpenBookMenu 50122/51053), Serialization (co-save holds the preview-shaped state JSON + pool slots + press), Sync (state changes -> real gold, materials, press, bound books), Overlay + Menu (ImGui: F6 / using the press), Book (pagination), PressRig (preview numbers).
- In game the menu is native ImGui (no Magelight), the preview's layout and actions; cover pictures rendered from the preview (data/SKSE/Plugins/Hearthquill/Covers). Printed copies live in the co-save and sell from the Library tab as in the preview; the bound original goes to the inventory.
- CI (.github/workflows/build.yml) runs only by hand or on v* tags.

## Open items and working preferences

- [x] Blender animation matches the preview
- [x] Press, ink roller and binding tools exported to .nif
- [x] The binding hide uses up the run's Leather
- [ ] 2D fallback minigame: Dan said not to do this
- [x] In-game build started
- [x] Menu without Magelight (Dan's call): native ImGui (Overlay.cpp from Hearthsworn's classic ledger, Menu.cpp), the preview's tabs and actions on the same state object; Bind, Library (drafts, shelf, printed copies, selling) and Print are done
- [x] Writing desk: native WYSIWYG editor (src/Editor.cpp); markup identical to the preview's load()/serialize() on 15/15 test cases (tests/markup_test.py)
- [x] Preview tab and Read: src/Reader.cpp, the spread drawn from Book.cpp's layout, half-page fold turn (old page folds to the spine, new one unfolds), pager, Page box
- Native pagination matches the browser's page count on 12 of 13 test books (tests/pages_test.py); the other is one page off
- [x] Print run: src/Print.cpp, the preview's four steps (ink, paper, two pulls, binding) in a scene of its own over the paused game (src/lab: Hearthedging's renderer), with lab meshes per part (art/build.py lab, art/binding.py lab), the preview's camera views, mouse-on-plane hits (Scene::Unproject) and scoring; finish() updates stock and materials; Esc stops a run with nothing used
- [x] Cover recolours: 45 NIF copies + dyed DDS (art/covers.py, matches the preview's dyeTex pixel for pixel)
- [x] Binding pieces as NIFs: HQ_BookBlock (mark/hole/sewing nodes), HQ_Hide, HQ_Cover (hinged); layout in art/binding_layout.json
- [ ] In game the paste shows clean -> pasted in one swap (the preview paints it on as you brush); the cut edge likewise

How Dan likes to work:

- Fix the cause proportionately; don't rip out a feature that misbehaves.
- Be decisive and concrete; he gives quick visual feedback with screenshots and red markup.
- Mechanics should be drag and physical (drag paper, drag the bar, drag the book), not timing games.
- Leather must read as leather throughout; no parchment look.
- Prefer vanilla Skyrim assets where one exists (he pointed to the embalming scissors).
- The in-game version must be exactly like the preview.
