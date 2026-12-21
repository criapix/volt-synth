# Volt plan 8: rhythm arranger, 40 rhythms, 16 tracks (implementation plan)

> **For Claude:** each front runs as a parallel Sonnet agent. Read [the design](2026-12-20-volt-arranger-design.md) first. It is in Portuguese and is the source of truth for behaviour.

**Goal:** a Yamaha-style arranger in the engine:

- each rhythm has INTRO, variations A and B, four fills and FINAL, played live with the buttons INTRO, A, B, VIRADA, FINAL and SYNC;
- a library of about 40 synthesized rhythms;
- 16 drum tracks;
- articulation per step;
- three new percussion models.

The release is 1.3.0.

**Architecture:**

- The engine plays a `Style`: 8 `Pattern`s, in the flat encoding of `drums/style.h`.
- A pure `Arranger` state machine (`drums/arranger.h`) tells the sequencer, step by step, which part and which step of it to play.
- Kotlin parses the rhythm text files (`assets/ritmos/**.txt`), keeps the arranger UI state, and sends styles and commands through JNI.

**Tech:** C++20 engine (`engine/`, tests on the PC), Kotlin/Compose app (`app/`), kotlinx.serialization.

---

## 0. The spine (done, commit "feat(arranger): spine")

Everything below already exists. The fronts build on it and do not rename it.

**Engine:**

- `pattern.h`: the format is v2. `Step::artic` is 0..3 and `kStepInts` is 8. v1 still decodes, and the voice is clamped to `kTracks-1`.
- `drum_params.h`:
  - `kTracks` = 16; tracks `perc3..perc6` are added.
  - The table has 258 entries (golden file `app/src/test/resources/drum_params.txt`).
  - The models `kPandeiro`, `kChocalho` and `kCuica` exist in `models.h`, as silent stubs in `models_perc.h`.
  - `HitParams::artic` exists.
- `style.h/.cpp`: `Style`, `Part`, `fillPart()`, `ArrCommand`, `decodeStyle` / `encodeStyle`.
- `arranger.h`: the `Arranger` contract. `arranger.cpp` is a stub that loops part A.
- `mailbox.h`: `Mailbox<T>`, with `PatternMailbox` and `StyleMailbox`.
- `SeqHit::artic` carries the step's articulation to `HitParams::artic`.
- `DrumMachine`:
  - `postStyle(data, n, atBarEnd)` decodes into `styleBox`; nothing consumes it yet.
  - `arranger(cmd)` and `noteStart()` are stubs.
  - `trigger(track, vel, artic)`.
  - The new `readState` layout has 64 ints (`kSt*` constants, design 5.1).
- `Event::DrumArr` (a = command). `DrumTrigger`'s `a` is `track | artic << 8`. `Engine::handle(NoteOn)` calls `drums_->noteStart()`.
- JNI: `drumStyle(IntArray, Boolean)`, `drumArranger(Int)` and `drumTrigger(track, vel, artic)`.

**Kotlin:**

- `DrumTracks`:
  - `COUNT` = 16, plus `DRUM_COUNT` = 10 and `PERC_FIRST` = 10.
  - `DrumHit(track, artic)` and `hitForNote(note)`, with the GM map of design 4.
- `Pattern`: `Step.artic`, `VERSION` = 2, `toInts()` with 8 ints a step.
- `Ritmo.kt`: `Parts`, `ArrCmd`, `Ritmo` (serializable), `Ritmo.toStyleInts(serial)`, `RitmoRef`, `RitmoCategories`.
- `DrumOut`: `style()`, `arranger()`, `trigger(track, vel, artic)`.
- `EngineView`: the arranger fields plus `EngineView.of(ints)` and `STATE_INTS` = 64.
- `DrumState`: **API contract** (placeholder bodies) for:
  - rhythms: `ritmo`, `ritmoRef`, `ritmos()`, `selectRitmo`, `previewRitmo`, `stopPreview`, `renameRitmo`, `deleteRitmo`, `exportRitmo`, `importRitmo`;
  - the edited part: `editPart` / `setEditPart`, `follow` / `setFollow`;
  - the arranger: `command`;
  - toggles: `kitLock` / `setKitLock`, `showPerc` / `setShowPerc`.
- `MidiAction`: `ARR_INTRO`, `ARR_A`, `ARR_B`, `ARR_FILL`, `ARR_FINAL`, `ARR_SYNC`, `DRUM_PLAY` and `DRUM_STOP`, wired in `MainActivity`.

**Tools and data:**

- The 8 factory kits contain `perc3..perc6`, with the table defaults.
- `tools/check-ritmos.py` validates rhythm files.
- `assets/ritmos/rock-pop/rock.txt` is the reference rhythm.

**Known red test until front E-MOD lands:** `drum_kits_every_track_sounds_and_dies`. P5 defaults to `kChocalho`, which is silent as a stub.

## 1. Rules for every front

- **Own only your files.** The list below is exclusive. If a file you need is owned by someone else, work around it, or write what you need in your final report. Never edit another front's files.
- **Do not commit**, do not push, do not touch git state (no stash, checkout or reset). The integrator (me) commits.
- **Engine builds go to your own build dir** (`build\arr-<front>`):

  ```powershell
  Set-Location 'c:\Users\criap\OneDrive\Documentos\Github\volt-synth'
  . .\tools\env.ps1
  cmake -S engine -B build\arr-<front> -G Ninja -DCMAKE_BUILD_TYPE=Release -DVOLT_TESTS=ON
  cmake --build build\arr-<front>
  .\build\arr-<front>\volt_tests.exe
  ```

- **Gradle** runs with `. .\tools\env.ps1` loaded:

  ```powershell
  .\gradlew.bat :app:testDebugUnitTest --console=plain
  .\gradlew.bat :app:assembleDebug --console=plain
  ```

  - Several fronts share Gradle. If you see "Timeout waiting to lock", wait a minute and retry.
  - If compilation fails in a file you do not own, another front is mid-edit. Wait and retry; do not fix it.
- **Audio thread:**
  - no allocation, lock, I/O or exception in `render`/`advance`/`next`;
  - everything is sized in constructors;
  - `test_alloc` must stay green.
- **Code style:**
  - Follow the surrounding code: comments in English, UI strings in Portuguese.
  - Code is engine-style C++ (no STL containers on the audio path) and Kotlin with StateFlow.
- **Your final report** must give:
  - the files changed;
  - what is done and what is not;
  - the test commands you ran and their results (counts);
  - anything the integrator must do.

## 2. Fronts

### E-ARR: engine arranger (C++)

**Owns:**

- `engine/src/drums/arranger.h`, `arranger.cpp`, `sequencer.h`, `sequencer.cpp`, `drum_machine.h`, `drum_machine.cpp`, `mailbox.h`, `style.h`, `style.cpp`;
- `engine/src/engine.cpp` / `engine.h`, for the drum lines only;
- `engine/tests/test_drum_seq.cpp`, `test_drum_machine.cpp`, `test_alloc.cpp`, a new `test_arranger.cpp`, `bench.cpp`, `render.cpp`, and the test list in `engine/CMakeLists.txt`;
- `tools/render-presets.ps1`.

**Build:**

1. **Arranger state machine** (`arranger.cpp`), exactly as design section 5:
   - INTRO arms when stopped. When playing, it starts the intro at the next bar line, then returns to the variation.
   - A/B when stopped choose the starting variation. When playing they trigger an **immediate fill**: from the next scheduled step, play `fillPart(cur, target)` at step `(stepInPart % barSteps) % fillLength`; when the fill ends, play the target from step 0.
   - Asking for the current variation plays the fill back to it. VIRADA is the same as asking for the current variation.
   - An empty fill makes the change pending for the next bar line.
   - A/B during a fill change only the target.
   - A/B during INTRO or FINAL take effect at the end of the part; during FINAL they cancel the ending.
   - FINAL starts the ending at the next bar line, then returns `part = -1`, which means stop. With no FINAL, it stops at the next bar line.
   - SYNC toggles the sync arm when stopped and disarms when playing.
   - Empty INTRO: start goes to the variation. Empty B: B requests are ignored. Empty A (only B present): start on B.
   - "Next bar line" means the next multiple of `barSteps` inside the current part.
2. **Sequencer style mode:**
   - The sequencer plays a `Style` through the `Arranger`.
   - At each `scheduleStep` it asks `next()` and plays `parts[part]` at `step`. Per-track lengths wrap: `step % track.length`.
   - The step length (`stepsPerBeat`) and swing come from the part being played.
   - **Mid-bar fill entry:** swing parity must follow the step index inside the part (`step & 1`). The timeline (`base_`/`baseIdx_`) is re-anchored only when `stepsPerBeat` changes.
   - `StepRec` records the part and step, so `globalStep()` (step in part), `trackStep()` and the new `part()` describe the step that **sounds**, not the one scheduled ahead.
   - Keep `setPattern`/`queuePattern` working: wrap the pattern as a style with only part A. The existing tests and the old JNI `drumPattern` must keep passing.
   - Styles are big (8 × about 8.3 KB). The sequencer must not hold several by value on the stack. Allocate in constructors and swap pointers.
   - `kQueue` must cover 16 tracks.
3. **`DrumMachine` integration:**
   - Consume `styleBox`:
     - `atBarEnd` = false: replace now, keeping part and position (an edit).
     - `atBarEnd` = true: pending until the next bar line of the current part, keeping the variation. Stopped: apply at once.
     - A "now" message while a bar-end switch is pending replaces the pending style.
   - Copy the message into an audio-side buffer (memcpy is fine) and swap at the bar.
   - `arranger(cmd)` forwards to `Arranger::command`.
   - `noteStart()`: if sync is armed and the drums are stopped, start now (same block) and disarm.
   - When the arranger returns stop (end of FINAL), stop the sequencer. The voices ring out.
   - `setPlaying(true)` starts through `Arranger::start()`.
   - `publish()` fills `[52..58]` (design 5.1), with `[58]` = serial of the style playing.
4. **Tests** (`test_arranger.cpp`, plus updates to the existing ones):
   - every rule above;
   - fill entry position and timing in samples;
   - FINAL stops the drums;
   - SYNC starts on the first `NoteOn` in the same block;
   - a bar-end rhythm switch keeps the variation;
   - an edit keeps the position;
   - the serial readback;
   - `test_alloc` with styles and commands;
   - the bench with 16 tracks and a full style, under 6 % of a core.
5. **`volt_render --ritmos <dir> <outdir>`** reads the `*.ritmo.txt` files written by K-CORE's export test. Each file has three lines:

   ```
   bpm <float>
   kit <258 floats>
   style <ints>
   ```

   For each file it writes `<outdir>/<id>.wav`, playing: intro armed → ▶ → after the intro, 2 bars of A → B (fill A→B) → 2 bars of B → A (fill B→A) → 1 bar → FINAL → until stopped. The render caps at 90 s.

   `tools/render-presets.ps1 -Ritmos` does four things:
   1. runs the Gradle export: `VOLT_RITMO_EXPORT=<build\render-ritmos\in>` with the test filter `*RitmoExportTest*`;
   2. builds;
   3. renders;
   4. writes `build\render-ritmos\index.html`, like `-Drums` does.

### E-MOD: models, articulation, percussion sounds, new kits

**Owns:**

- `engine/src/drums/models_perc.h`, `models.h`, `models_modal.h`, `models_fm.h`, `models_analog.h`, and `drum_voice.h` (only if needed);
- `engine/tests/test_drum_perc.cpp` (new), `test_drum_kits.cpp`, `test_drum_fm_modal.cpp`, `test_drum_analog.cpp`, `drumkit_file.h`;
- `app/src/main/assets/percussao.json` (new), `app/src/main/assets/drumkits/09-estudio.json` and `10-latino.json` (new);
- `app/src/main/kotlin/com/criapix/volt/drums/DrumModels.kt`;
- `app/src/test/kotlin/com/criapix/volt/drums/FactoryKitsTest.kt`.

**Build:**

1. **Pandeiro, Chocalho and Cuíca** in `models_perc.h`: real synthesis, no samples, design 6.1. Document the base pitch and p1..p8 in the `models.h` table, and mirror the labels in `DrumModels.kt`.
2. **Articulation** (`HitParams::artic`), design table 6.2:
   - ModalDrum: 0 open, 1 muted, 2 slap, 3 rim/"bacalhau";
   - FM: 0 low/open, 1 high/closed;
   - Pandeiro: 0 thumb, 1 slap, 2 jingles, 3 muted;
   - Chocalho: 0 forward, 1 back (shorter), 2 long scrape/guiro;
   - Cuíca: 0 high, 1 low;
   - Cowbell and Rim: 1 muted.

   Every model must stay allocation-free and cheap. The whole drum machine stays under 6 % on the bench.
3. **`percussao.json`**: `{"format": "volt-percussao", "version": 1, "sons": {"<name>": {"model": <int>, "level", "pan", "tune", "decay", "send", "era", "p1".."p8"}}}`.
   - Values are real, as in kit files.
   - Exactly the 26 names of design 6.3: `surdo`, `surdo-2`, `tamborim`, `caixa-samba`, `repique`, `pandeiro`, `agogo`, `ganza`, `caxixi`, `shaker`, `guiro`, `cuica`, `triangulo`, `zabumba`, `conga`, `conga-grave`, `bongo`, `timbal`, `timbales`, `clave`, `cowbell`, `cowbell-latino`, `pandeirola`, `maracas`, `chocalho-axe`, `atabaque`.
   - Add a comment-free top-level `"artic"` map, `name → [labels of artic 0..3]`, which the composers and the UI may use.
4. **Kits:** `09-estudio.json` ("Estúdio", Acústica: a dry pop studio kit) and `10-latino.json` ("Latino", Acústica: an open kit, latin percussion in P1..P6). Both must have every one of the 258 names.
5. **Tests:**
   - every recipe in `percussao.json` loads (reuse `drumkit_file.h`), sounds, and dies within its decay;
   - each articulation changes the sound measurably;
   - finite output at extremes;
   - the kits test passes with 10 kits.
   - `FactoryKitsTest.kt` is updated for 10 kits.

### K-CORE: Kotlin rhythms, state, migration, MIDI

**Owns:**

- `app/src/main/kotlin/com/criapix/volt/drums/`: `DrumState.kt`, `Ritmo.kt`, `DefaultBank.kt`, `DrumKit.kt`, `AssetDrumKits.kt`, and the new `RitmoText.kt`, `RitmoLibrary.kt`, `Percussion.kt`;
- `midi/MidiDispatch.kt`, and `MainActivity.kt` (wiring only);
- `app/src/test/kotlin/com/criapix/volt/drums/`: everything except `FactoryKitsTest.kt` and `DrumTablesTest.kt`, plus the new `RitmoTextTest`, `FactoryRitmosTest`, `RitmoLibraryTest`, `RitmoExportTest`, `MigrationTest`;
- `app/src/test/kotlin/com/criapix/volt/midi/`.

**Build:**

1. **`RitmoText`:** the parser for design 7.1 notation into `Ritmo`, plus `format(Ritmo)` back to text.
   - It applies the same rules as `tools/check-ritmos.py`.
   - Errors are in Portuguese and carry the line number.
   - A track that does not appear in a part is empty there. Track length = part length.
   - Symbols map to `Step` as in the design table: velocities 100/124/45; `X` sets accent; `f` sets flam; `2`/`3`/`4` set ratchet at velocity 96; `m`/`s`/`t` set artic 1/2/3 at 100, and the uppercase forms add accent at 124.
   - The part's `stepsPerBeat`/`swing` come from the header.
2. **`Percussion`:** loads `assets/percussao.json` (owned by E-MOD; until it exists, tests use a fixture). Applying a recipe to track `10 + i` writes those 15 params.
3. **`RitmoLibrary`:**
   - factory rhythms from `assets/ritmos/<folder>/*.txt`;
   - user rhythms in `files/ritmos/user/*.json` (`Ritmo` JSON);
   - list, read, create (with a unique "Nome (meu)" / "Nome (meu 2)" name), rename, delete, import (text), export (text).
4. **`DrumState`:** implement the spine contract.
   - The grid edit functions (`toggleStep`, `setStep`, lengths, swing, `clearPattern`…) edit `editPart` of the loaded rhythm.
   - **Copy-on-edit:** the first edit of a factory rhythm creates the user copy and selects it.
   - Edits post the style **now**. While a rhythm switch is pending, edits post at the bar end instead, until `view.serial` equals the queued serial (design 5; this replaces `switchQueued`).
   - `selectRitmo` loads the kit (unless locked), the percussion, BPM and swing, and posts at the bar end while playing.
   - **`playing` follows the engine:** after `poll()`, `playing` = `view.playing`, because the engine stops itself after FINAL and starts on SYNC.
   - `follow`: while playing, `editPart` = `view.part`.
   - REC writes into the part that sounds.
   - `previewRitmo` / `stopPreview`.
   - Pads: `pad(track, vel)` keeps working, with artic 0.
5. **Session** (`drums-session.json`):
   - It saves the rhythm id, the rhythm itself (with unsaved edits), variation, kit, kit lock, BPM, `editPart`, `follow` and `showPerc`.
   - Restore must still read old 1.2.0 session files.
6. **Migration** (design 9), on the first restore of an old session that has a `bank`:
   - Each pattern with some step on that differs from `DefaultBank.patterns()[i]` becomes a user rhythm "Padrão NN" (1-based slot), with only part A, `barSteps` = pattern length, the kit id of the session, and no percussion.
   - It runs once; mark it in the session.
   - The bank leaves the state API at the end. Keep `bank`/`selectPattern` compiling until the UI front stops using them (the integrator removes leftovers).
7. **MIDI:** check that `MidiDispatch` fires `Target.Action` for a Note, and for a CC above 63, and test the new actions.
8. **`RitmoExportTest`:**
   - When the env var `VOLT_RITMO_EXPORT` is set, it writes for every factory rhythm `<dir>/<id>.ritmo.txt` with three lines: `bpm`, `kit` (258 normalized floats: the rhythm's kit plus its percussion, through `DrumKitCodec` and `Percussion`), and `style` (`toStyleInts(1)`).
   - Without the variable it does nothing.
9. **`FactoryRitmosTest`:** every asset rhythm parses, has A and at least one fill, fills are 1 bar, and every perc name exists in `percussao.json` (skip that check while the file is absent). The count is at least 40 once the composers land; until then, at least 1.

### UI: screens

**Owns:**

- `app/src/main/kotlin/com/criapix/volt/ui/`: `BateriaScreen.kt`, `DrumWidgets.kt`, `DrumDialogs.kt`, `DrumUi.kt`, `PalcoScreen.kt`, `VoltScreen.kt`, `LearnUi.kt`, and the new `ArrangerBar.kt` and `RitmoPicker.kt`;
- UI tests under `app/src/test/kotlin/com/criapix/volt/ui/`.

**Build** (design 8; it uses only the `DrumState` API of the spine):

1. **BATERIA top row:** `RITMO <name> ▾` (opens the picker) · `KIT <name> 🔒` (tap the name: kit picker; tap 🔒: `setKitLock`) · BPM · SWING · PASSOS · ▶ · REC. The pattern ◀/▶ and the pattern dialog go away.
2. **`ArrangerBar`:** INTRO · A · B · VIRADA · FINAL · SYNC.
   - Lit means `view.part` / `view.variation`. Blinking means `view.pending` / `view.fillTarget`. A pulsing outline means armed (`view.introArmed` / `view.syncArmed`).
   - A part that is empty (`ritmo.has(p)` false) is dark and disabled.
   - Every button is wrapped in `LearnTarget(Target.Action(MidiAction.ARR_*))`. ▶/■ use `DRUM_PLAY`/`DRUM_STOP`.
3. **Part tabs:** INTRO · A · B · A→A · A→B · B→A · B→B · FINAL (`Parts.LABELS`), plus a "seguir" toggle. Empty parts are shown dimmed but are still selectable, so the user can write into them.
4. **BATERIA | PERCUSSÃO segment** (`showPerc`): the grid shows tracks 0..9 or 10..15, with labels P1..P6 plus the sound name. The pads follow.
5. **`RitmoPicker`** (dialog):
   - tabs from `RitmoCategories.ALL`, and cards (name, BPM, meter);
   - tap selects; long-press calls `previewRitmo` and release calls `stopPreview`;
   - Meus ritmos has rename, delete, export (share text through an Android share intent) and import (paste text).
6. **PALCO:** when a rhythm is loaded, a compact `ArrangerBar` strip sits between the portrait and the keyboard. It must fit the phone (832 dp wide, cutout) and the emulator.
7. **AJUSTAR KIT** (the existing piece editor) covers 16 tracks.
8. **The step detail dialog** gets an articulation selector (0..3), with labels from the recipe's `artic` map when available, else "Art. 1..3".

### C1–C4: rhythm composers (text only)

**Own:** `app/src/main/assets/ritmos/<folder>/*.txt` of their category.

| Front | Folder | Rhythms |
|---|---|---|
| C1 | `brasil` | 16: samba, samba-enredo, pagode, bossa-nova, samba-rock, baiao, forro, xote, xaxado, axe, frevo, ijexa, maracatu, sertanejo, sertanejo-universitario, mpb-balada |
| C2 | `rock-pop` | 10: rock (exists, may be refined), rock-pesado, hard-rock, punk, pop, pop-balada, power-ballad, shuffle, rock-6-8, country |
| C3 | `groove` | 8: funk, disco, soul-rnb, hip-hop, reggae, house, funk-carioca, gospel |
| C4 | `latino-jazz` | 6: salsa, bolero, cha-cha, tango, jazz-swing, jazz-valsa |

Rules:

- Notation per design 7.1. Validate with `python tools/check-ritmos.py app/src/main/assets/ritmos/<folder>` until it reports 0 problems.
- Every rhythm has all 8 parts. Intro and final are 1–4 bars, A and B 1–2 bars, and each of the 4 fills exactly 1 bar.
- Each rhythm must sound like its genre: idiomatic kick/snare/hat placement, the genre's typical percussion and articulations, B busier or more open than A, and fills that build into the next section.
- Choose bpm, swing (shuffle, jazz and hip hop use swing or `batida = 3`), meter and kit:
  - kit ids: `01-ritmo-808`, `02-ritmo-909`, `03-linn`, `04-dmx`, `05-ritmo-707`, `06-rock`, `07-jazz-baqueta`, `08-jazz-escovinha`, `09-estudio`, `10-latino`;
  - percussion names from design 6.3.
- Articulation symbols per sound (design 6.2):
  - surdo `m` = muted;
  - conga/bongo `m` = muted, `s` = slap;
  - pandeiro: `x` = thumb (0), `m` = slap (1), `s` = jingles (2), `t` = muted (3);
  - agogô: `x` = low, `m` = high;
  - cuíca: `x` = high, `m` = low;
  - triangle: `x` = open, `m` = closed;
  - zabumba: `x` = skin, `t` = bacalhau;
  - shaker/ganzá: `x` = forward, `m` = back.

## 3. Integration (me, after the fronts)

1. Review each report. Build clean: engine tests, bench, `assembleDebug`, `testDebugUnitTest`, `check-ritmos.py`, `render-presets.ps1 -Ritmos`.
2. Remove the leftovers: the pattern bank API and the old pattern dialog.
3. Test on the emulator with the phone geometry, then on the phone if connected:
   - pick rhythms;
   - INTRO → A → B fill → FINAL;
   - SYNC from the screen keyboard;
   - the kit lock;
   - copy-on-edit;
   - migration from a 1.2.0 session.
4. Update `NOTES.md`, `DEVICE-TEST.md` and `README.md`; bump the version to 1.3.0 (versionCode 130); commit.
