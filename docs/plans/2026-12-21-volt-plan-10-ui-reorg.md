# Volt plan 10: reorganized screen — stage, live cards, collapsible deck (implementation plan)

> **For Claude:** each front runs as a parallel Sonnet agent. Read [the design](2026-12-21-volt-ui-reorg-design.md) first. It is in Portuguese and is the source of truth for behaviour and layout. The mockups the user approved are on the canvas "Volt — 4 propostas de organização", board "B2 + B3 · com o teclado visível".

**Goal:** replace the PALCO / PAINEL / BATERIA screens with a shell:

- a top bar whose left side belongs to the open module;
- an upper area showing the stage or one module (SOM, RITMO, ACOMP, MIX);
- a column of live cards on the right;
- a deck at the bottom with three heights (CHEIO, COMPACTO, MÍNIMO).

It must work on a phone (~800 × 360 dp) and on a tablet (≥ 1000 × 600 dp). The release is 1.5.0.

**Architecture:** the shell is UI only. The engine, `DrumState`, `AccompState`, `MixState` and `SynthState` do not change. Every control keeps its `LearnTarget` with the same `MidiAction` or `Target.Param` name, so saved MIDI maps keep working.

**Tech:** Kotlin, Jetpack Compose (Material 3), JUnit 4 for the pure parts.

---

## 0. The spine (done, commit 8af943a)

- `ui/Shell.kt`:
  - `Module` (PALCO, SOM, RITMO, ACOMP, MIX; `CARDS`) and `ModuleHues`;
  - `DeckHeight` (`next`, `dragged`, `defaultFor`), `DeckStore` and `DeckPrefs` (`Prefs` implements `DeckStore`);
  - `ShellLayout.of(w, h)`: `tablet`, cards widths, keyboard heights, `rowDp`, `topBarDp`, `deckDp(h)`, `upperDp`, `effective`;
  - `CardGesture.classify` / `dragPos`.

  Tested in `ShellTest`.
- `DrumUi.rowsThatFit`, `tracksWithNotes`, `visibleRows` (→ `Rows(tracks, add)`) and `hiddenTracks`. Tested in `VisibleRowsTest`.
- `VoltScreen` is the shell. It holds `open`, the deck height per module (`io.deck`), `accPage`, the family and operator of SOM, `base` and `sustain`. It lays out `TopBar(left = …)`, the upper area, `LiveCards` and `Deck`. The back button closes a module.
- `TopBar` (`TopBar.kt`): the global part (play, PÂNICO, MIDI, ⋮), `PresetBox`, `ModuleTitle` and `BarAction`.
- `PalcoScreen.kt`: `StageArea` (macros 2 × 2 on each side + portrait). `WheelStrip` and `PerfButton` are now `internal` so the deck can use them. `PalcoScreen()` itself is no longer called.
- **Contracts with placeholder bodies** (signatures are final; fill the bodies, do not change the parameter lists without asking the integrator):
  - `Deck(...)` in `Deck.kt`;
  - `LiveCards(...)` and `CardText` in `LiveCards.kt`;
  - `RowScope.RitmoBarContent(drums, onStep)` and `RitmoModule(drums, onStep, modifier)` at the end of `BateriaScreen.kt`;
  - `AccompModule(accomp, drums, page, onStep, modifier)` at the end of `AccompScreen.kt`;
  - `MixModule(mix, accomp, tablet, modifier)` at the end of `MixerUi.kt`.
  - `PainelScreen(...)` keeps its signature; the SOM front changes how it lays out.

Baseline after the spine: 474 JVM tests green; `compileDebugKotlin` OK.

## 1. Rules for every front

- Own only your files (listed per front). You may **read** and **call** anything else. If you need a change in a file you do not own, say so in the report.
- **Do not commit and do not touch git state.**
- Build and test from the repo root in PowerShell:

  ```powershell
  Set-Location 'c:\Users\criap\OneDrive\Documentos\Github\volt-synth'
  . .\tools\env.ps1
  .\gradlew.bat :app:compileDebugKotlin --console=plain -q
  .\gradlew.bat :app:testDebugUnitTest --console=plain -q
  ```

  Other fronts build in the same tree at the same time:
  - retry after "Timeout waiting to lock";
  - a compile error in a file you do not own means another front is mid-edit: wait a minute and retry. Do not touch that file.
- TDD for the pure parts: put the logic in an `object` (like `DrumUi` and `AccompUi`), write the JUnit test first, then the code.
- Comments in English; UI strings in Portuguese.
- Touch targets ≥ 34 dp where the space allows (the old screens' size). Never below 28 dp.
- No per-frame allocation in draw blocks that run every frame (`LocalFrame`).
- Keep every `LearnTarget` you move, with the same target.
- The final report lists:
  - the files you touched;
  - what is done;
  - the commands you ran, with the test counts;
  - anything the integrator must do.

## 2. Fronts

### F-DECK: the deck (and the leftovers of PALCO)

**Owns:**

- `ui/Deck.kt`;
- `ui/PalcoScreen.kt` (except `StageArea`, which must keep its signature);
- `ui/ArrangerBar.kt`;
- `ui/Keyboard.kt`;
- the new `app/src/test/kotlin/com/criapix/volt/ui/DeckUiTest.kt`.

**Build** (design 3.4 and 3.5):

1. **Grip** (phone only; `layout.tablet` hides it). A 12 dp strip with a 44 × 4 dp handle.
   - A tap calls `onHeight(height.next())`.
   - A vertical drag calls `onHeight(height.dragged(n))`, with one notch per 40 dp: up grows (negative n), down shrinks.
   - Put the drag-to-notches math in a pure `DeckUi` object and test it.
2. **Arranger row**, `layout.rowDp` tall:
   - the rhythm name ▾, which opens `RitmoPickerDialog`;
   - the `ArrangerBar` buttons (INTRO A B VIRADA FINAL SYNC, `compact = true`);
   - the accompaniment `AccompBar(accomp, onStep, compact = true)` when `accomp != null`;
   - there is **no** play button here: the top bar has it.

   With no rhythm loaded, the row shows "escolha um ritmo ▾" (opens the picker) and nothing else. In MÍNIMO the rhythm name is left out, and a ⌨ button at the end calls `onHeight(DeckHeight.CHEIO)`.

   Reuse or adapt `ArrangerStrip`. It must fit 800 − 2 × 8 dp; the buttons give up room first, as today.
3. **CHEIO**, below the row, `layout.keysFullDp` tall:
   - ARP / SEGURAR / OITAVA − / OITAVA + (`PerfButton`, same behaviour as the old `PalcoScreen`);
   - bend and mod (`WheelStrip`);
   - `PerformanceKeyboard`, with `split = AccompUi.keyboardSplit(mode, split)` as in the old PALCO.

   On a tablet use wider buttons (140 dp block) and 34 dp strips.
4. **COMPACTO**, `layout.keysCompactDp` tall: OIT − / OIT + and a `PerformanceKeyboard` that plays at a fixed velocity of 0.8. Add an optional `fixedVelocity: Float? = null` parameter to `PerformanceKeyboard`.
5. **MÍNIMO**: the arranger row alone.
6. The whole deck is `layout.deckDp(layout.effective(height))` tall, with the background `Color(0xFF13141B)` and a 1 dp top border `Color(0xFF262833)`. Use exactly that height, because the upper area is computed from it.
7. **Clean-up:**
   - delete `PalcoScreen()` and `MacroColumn` if unused (keep `StageArea` and its helpers);
   - delete `KeyboardDrawer` (its PAINEL drawer is gone);
   - delete `ArrangerStrip` if you replaced it.

   Run `compileDebugKotlin` to make sure nothing else used them.
8. **Tests** (`DeckUiTest`): the drag notches, the label of the rhythm button (name / "escolha um ritmo"), and that the arranger row's button weights still sum the same.

### F-CARDS: the live cards

**Owns:**

- `ui/LiveCards.kt`;
- the new `app/src/test/kotlin/com/criapix/volt/ui/LiveCardsUiTest.kt`.

**Build** (design 3.3):

1. **`object LiveCardsUi`** (pure, tested first):
   - `som(presetName, dirty, fm) → CardText("SOM · ANALÓGICO"/"SOM · FM", name + " •" when dirty)`;
   - `ritmo(ritmoName?, view: EngineView, stepsPerBeat, barSteps?) → CardText`:
     - title `RITMO · <part label> · <bar>.<beat>` while playing (part label from `Parts.LABELS`; bar 1-based from `view.bar`; beat from the step position);
     - `RITMO` when stopped;
     - value = rhythm name or "—";
   - `acomp(mode, chordName) → CardText("ACOMP · MAN/AUTO/SPLIT", chord, dim = AccompUi.chordDim(mode, chord))`;
   - `mix(voices, limit) → CardText("MIX", "", warn = "$voices/$limit" when limit < 16)`;
   - `busOf(Module) → Int?` (SOM → `MixBus.SYNTH`, RITMO → `DRUMS`, ACOMP → `ACCOMP`, MIX → null).

   Read `ArrangerUi`, `Parts`, `EngineView`, `AccompUi` and `AccMode` for the exact data.
2. **The column:** four cards stacked with 4 dp gaps, each `weight(1f)` (MIX `weight(0.8f)`), rounded 9 dp, background = the module hue mixed into `Color(0xFF15161D)` (about 15 %).
   - The open module's card is filled with the hue at ~45 % and has a 1.5 dp border in the hue.
   - A muted bus shows its value dimmed and a small "MUDO" tag.
3. **Content:**
   - title: 8–10 sp, bold, letter-spaced, in the hue;
   - value: 12–15 sp, bold, one line, ellipsis;
   - level bar: the bus fader position (`mix.position(bus)`), 4–6 dp, in the hue.

   On the MIX card, three small vertical peak meters (`mix.peaks`, read inside the draw block so they repaint with `LocalFrame` without recomposing) and the `warn` text in `VoltColors.danger`. With `narrow`, show only the title and the value (no bar). With `tablet`, use the larger sizes.
4. **Gestures**, with `pointerInput` and `CardGesture.classify`:
   - use `viewConfiguration.touchSlop`;
   - check the long press on a timeout (`withTimeoutOrNull(CardGesture.LONG_MS)`) so it fires while the finger is still down;
   - TAP → `onOpen(module)`;
   - VDRAG → `mix.setPosition(bus, CardGesture.dragPos(start, dy, density))`;
   - LONG → `mix.setMute(bus, !muted)` + `onStep()` (the haptic tick);
   - the MIX card only opens.

   Consume the events so the card does not also scroll anything.
5. **MIDI Learn:** wrap each bus card in `LearnTarget(Target.Param(MixTargets.SYNTH / DRUMS / ACCOMP))`. Read `LearnUi.kt` to see how `LearnTarget` takes the tap while learning; your gesture handler must not swallow that tap when learn is active (check `LocalLearn.current != null`).
6. The ACOMP card hides when `accomp == null`; the bus cards fall back to the level bar alone when `mix == null`.

### F-RITMO: the RITMO module

**Owns:**

- `ui/BateriaScreen.kt`, `ui/DrumWidgets.kt`, `ui/DrumDialogs.kt`, `ui/RitmoPicker.kt` and `ui/DrumUi.kt`;
- the tests `DrumUiTest.kt` and `VisibleRowsTest.kt`.

**Build** (design 3.1, 6.2):

1. **`RowScope.RitmoBarContent(drums, onStep)`**: the old `TopRow` minus play:
   - RITMO ▾, KIT ▾ + lock, AJUSTAR, BPM, SWING, PASSOS, 16 | 12 and REC;
   - it owns the dialogs those open (rhythm picker, kit picker, kit card, BPM).

   It sits after `ModuleTitle` (≈ 34 + 70 dp) and before the global part (≈ 38 + 70 + 80 + 32 dp). On an 800 dp phone that leaves ≈ 450 dp, so tighten:
   - RITMO and KIT boxes `weight(1f)` each;
   - AJUSTAR becomes "⚙";
   - SWING and PASSOS 54 dp;
   - REC 42 dp.

   On a tablet keep today's sizes.
2. **`RitmoModule(drums, onStep, modifier)`**:
   - one row (30 dp): `MiniSegment(PADRÕES | PERCUSSÃO)` (bound to `drums.showPerc`) + `PartTabs(drums, onStep)` (which has SEGUIR);
   - then the grid + the pads (pads `width(min(236 dp, 28 % of the width))`, 5 × 2 or 3 × 2 as today).

   The arranger buttons and the ACOMP bar are **not** here (the deck has them), and neither are HARMONIA or ACOMP (the ACOMP module has them).
3. **Only the rows with notes** (design 6.2), in `StepGrid`:
   - measure the grid height (`BoxWithConstraints`); `fit = DrumUi.rowsThatFit(height)`;
   - the visible rows come from `DrumUi.visibleRows(first, count, DrumUi.tracksWithNotes(pattern, first, count), selected, pinned, fit)`;
   - `pinned` is a `remember`ed `mutableStateSetOf<Int>()`:
     - add a track when the user paints into it or picks it in "+ trilha";
     - clear it when `drums.editPart` or `drums.ritmo` changes, with a `LaunchedEffect` on both.

     REC hits select the track (`drums.selectTrack` is already called on pad hits), so they show through `selected`.
   - **Freeze during a gesture:** compute the rows once when the finger goes down, use that list until it lifts, and then recompute. Keep the frozen list in the gesture coroutine, and read the live list through `rememberUpdatedState` only at down.
   - The labels column and the canvas use the **same** list:
     - `rowAt` maps y to an index in the list;
     - `drawGrid` takes the list of tracks instead of `first, count`.

     Update both and their tests.
   - When `rows.add`, the last row is "+ trilha" (dim text, full width of the labels column plus the canvas). A tap opens a small `DropdownMenu` with `DrumUi.hiddenTracks(...)` by `DrumUi.rowLabel(t)` in its hue; picking one pins and selects it.
4. **Delete** the old `BateriaScreen()` and `TopRow` once nothing calls them (`VoltScreen` no longer does). The HARMONIA and ACOMP branches go away with them; `AccompScreen.kt` keeps `HarmoniaGrid` and `AccompTab`.
5. **Tests:**
   - extend `VisibleRowsTest` and `DrumUiTest` for the list-based `rowAt`;
   - a pure `DrumUi.barLayout(widthDp, tablet)` (or similar) for the bar sizes, tested at 800 and 1280 dp.

### F-ACOMP: the ACOMP and MIX modules

**Owns:**

- `ui/AccompScreen.kt`, `ui/AccompUi.kt` and `ui/MixerUi.kt`;
- the test `AccompUiTest.kt` and the new `MixUiTest.kt`.

**Build** (design 6.3, 6.4):

1. **`AccompModule(accomp, drums, page, onStep, modifier)`**, CAMADAS (`page == 0`), in a vertical scroll if it does not fit:
   - row 1 (34 dp):
     - `MiniSegment(MANUAL | AUTO | SPLIT)` with `LearnTarget(ACC_MODE)`;
     - the big chord box (the `AccompBar` chord, larger: 22–28 sp);
     - by mode: AUTO → the key label + lock (`ACC_KEYLOCK`); SPLIT → APRENDER SPLIT (`ACC_LEARN_SPLIT`), the SPLIT drag box and MEMÓRIA (`ACC_MEMORY`); MANUAL → the hint "só a bateria toca; o teclado é todo seu".

     These come from the full `AccompBar` and `AccompTab` today; reuse them, do not duplicate the logic.
   - one row per layer, as in `AccompTab` (34 dp on a phone, 38 dp on a tablet);
   - the timbre lock row, without APRENDER SPLIT, SPLIT and MEMÓRIA (they moved up).

   Remove those from `AccompTab`, or fold `AccompTab` into the module.
2. **HARMONIA** (`page == 1`): `PartTabs(drums, onStep)` (30 dp) above `HarmoniaGrid(drums, onStep)`, because the grid edits `drums.editPart`.
3. **`MixModule(mix, accomp, tablet, modifier)`**:
   - **tablet**: today's `MixerDialog` row of vertical strips, without the dialog chrome;
   - **phone**: one horizontal strip per row, each 34–40 dp:
     - name (90 dp, in the hue);
     - a horizontal fader with its peak meter underneath (drag along x; double tap resets to 0 dB for the buses or to 0.8 for the layers);
     - the readout (56 dp);
     - MUDO (52 dp).

     The order is INSTRUMENTO, BATERIA, ACOMP, then a thin divider, then BAIXO, ACORDE, PAD when `accomp != null`. Scroll vertically if they do not fit.

   Keep each strip's `LearnTarget(Target.Param(MixTargets.BUSES[b] / LAYERS[l]))`. Put the x → position math in a pure `MixUi` object (`MixUiTest`).
4. **Delete** `MixerDialog` (the integrator already removed its call). Keep `MixStrip`, `Fader` and `LevelBar` if the tablet layout uses them.

### F-SOM: the SOM module

**Owns:**

- `ui/PainelScreen.kt` and `ui/Cards.kt`;
- the new `app/src/test/kotlin/com/criapix/volt/ui/PainelLayoutTest.kt`.

**Build** (design 6.1):

1. In `PainelScreen`, measure the height (`BoxWithConstraints`). When it is under 260 dp:
   - the `FamilyStrip` is 40 dp tall instead of 58, keeping its live drawings;
   - the EFEITOS page uses one `CardRow` (horizontal scroll) instead of 2 rows of 3;
   - the operators page's tiles go from 52 dp to 40 dp.
2. Cards that are taller than the area scroll vertically inside themselves, so no knob is clipped. Check `CardView` in `Cards.kt`; add `verticalScroll` on the card body when its content is taller than the card.
3. Put the thresholds and sizes in a pure `PainelLayout.of(heightDp)` and test it at 182, 222 and 544 dp (the phone's CHEIO and COMPACTO upper areas and the tablet's).
4. `PanelTest` must stay green: do not touch `Panel.kt`.

## 3. Integration (me, after the fronts)

1. Review each report and diff. Build clean: `assembleDebug` and `testDebugUnitTest`.
2. **Emulator, phone geometry** (914 × 411):
   - each module;
   - each deck height and the grip;
   - the card gestures (tap, vertical drag, long press);
   - the RITMO rows with notes, "+ trilha", and a row that empties during painting;
   - ACOMP CAMADAS and HARMONIA, and MIX;
   - MIDI Learn on a card and on an arranger button in the deck.
3. **Emulator, tablet geometry**: `adb shell wm size 2560x1600` + `adb shell wm density 320` (1280 × 800 dp), the same pass, then `adb shell wm size reset` + `wm density reset`. If this is not run, the report says the tablet layout is unverified.
4. Update `README.md` (screens), `NOTES.md`, `docs/DEVICE-TEST.md` (a new plan for 1.5.0, with steps for the S25 and a tablet) and the screenshots in `docs/screenshots`. Bump the version to 1.5.0 (versionCode 150). Commit.
