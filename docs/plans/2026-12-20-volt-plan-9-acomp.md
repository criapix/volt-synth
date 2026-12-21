# Volt plan 9: harmonic accompaniment, MANUAL / AUTO / SPLIT (implementation plan)

> **For Claude:** each front runs as a parallel Sonnet agent. Read [the design](2026-12-20-volt-acomp-design.md) first. It is in Portuguese and is the source of truth for behaviour. The arranger design ([2026-12-20-volt-arranger-design.md](2026-12-20-volt-arranger-design.md)) and plan 8 describe the code this builds on.

**Goal:** the rhythm arranger gains three tonal layers, BASS, CHORD and PAD. They play the rhythm's tonal tracks over a current chord, and the chord comes from one of three modes:

- **MANUAL**: no chord, so the layers are silent;
- **AUTO**: a harmonizer follows the melody;
- **SPLIT**: a recognizer reads the left hand below the split point.

The release is 1.4.0.

**Architecture:**

- The style format goes to v2, which adds 3 tonal tracks per part. The sequencer reports every step it starts as a `StepTick`.
- `accomp::Accompaniment` (pure logic) turns the keyboard, the ticks and the current chord into `LayerNote` events.
- The engine plays those events on three extra synth cores (the layers), each loaded with a preset of the Volt bank.
- Kotlin parses the BAI/ACO/PAD notation and keeps the accompaniment UI state (`AccompState`).

**Tech:** C++20 engine (`engine/`, tests on the PC), Kotlin/Compose app (`app/`), kotlinx.serialization.

---

## 0. The spine (done, commit "feat(acomp): spine")

Everything below already exists. The fronts build on it and do not rename it.

**Engine:**

- `drums/style.h/.cpp`:
  - `Layer` (`kLayerBass`, `kLayerChord`, `kLayerPad`);
  - `TonalKind`, `TonalStep {kind, velocity, degree}` and `TonalTrack {length, steps[64]}`;
  - `Style::tonal[8][3]`, `Style::changeMask`, `Style::sevenths`;
  - `StepTick`, which carries a pointer to the 3 tonal tracks of the part that plays;
  - **style v2 codec**: header of 6 ints; after each part's pattern, `t` (0 or 579) and the tonal ints. v1 still decodes. `encodeStyle` always writes v2.
- `drums/drum_machine.h`: `kMaxTicks = 8` and `int ticks(StepTick*, int) const` (a stub that returns 0).
- `accomp/chord.h`, **final**:
  - `ChordType` (21 types, with Kotlin `ChordTypes.SUFFIX` mirroring the order);
  - `kChords` (mask, third, fifth, seventh, sixth, ninth);
  - `Chord`;
  - `degreeSemis(type, degree)` for the bass degrees 1..9.
- `accomp/accomp.h`, the contract:
  - `Mode`, `AccCommand` and `LayerNote`;
  - the state layout `kAccStateInts = 12` (`kAs*`) and `kDefaultSplit = 54`;
  - `class Accompaniment`. `accomp.cpp` is a stub: it stores the mode, split, memory and key, and does nothing else.
- `event_queue.h`: `AccompCmd` (a = cmd | layer << 8, b = value), `LayerParam` (a = layer << 16 | id) and `LayerCommit` (a = layer).
- `engine.h/.cpp`:
  - `postLayerPatch()` is a stub that returns false;
  - `accompState()` reads `accState_` (atomics);
  - `accomp()` gives tests access;
  - `handle()` forwards `AccompCmd` to the accompaniment and ignores `LayerParam`/`LayerCommit`.
- JNI (`app/src/main/cpp/jni.cpp`): `accompCmd(cmd, layer, value)`, `layerPatch(layer, FloatArray)` and `accompState(IntArray)`.

**Kotlin:**

- `accomp/Accomp.kt`: `AccMode`, `Layers`, `AccCmd`, `ChordTypes`, `chordName()`, `keyName()`, `AccompView.of(ints)` and `AccompOut`.
- `accomp/AccompState.kt`: **API contract**. The mode/split/memory/key setters already send commands; the other bodies are placeholders. It also defines `LayerPresets`, `LayerPresetRef` and `LayerSlot`.
- `accomp/LibraryLayerPresets.kt`: `LayerPresets` over `PresetLibrary`. `heavy()` is not done yet.
- `drums/Harmony.kt`: `TStep`, `TonalTrack` and `Harmony`.
- `Ritmo`:
  - new fields `harmony`, `presets` (3 ids: bass, chord, pad), `changeBeats` and `sevenths`;
  - `harmonyOf`, `withHarmony` and `changeMask()`;
  - `toStyleInts` writes v2.
- `DrumState.onRitmoLoaded(r, chosen)` is called after every rhythm load.
- `MidiAction`: `ACC_MODE`, `ACC_MEMORY`, `ACC_KEYLOCK`, `ACC_LEARN_SPLIT`, wired in `MainActivity`.
- `MainActivity` builds `AccompState(NativeAccomp, LibraryLayerPresets(...), files/accomp-session.json)` and restores and persists it. `ScreenIo.accomp` exists, and `VoltScreen` calls `io.accomp?.poll()` every frame.

Baseline after the spine: 318 engine tests and 366 JVM tests green; `assembleDebug` OK.

## 1. Rules for every front

The rules of plan 8 section 1 apply unchanged:

- own only your files;
- do not commit and do not touch git state;
- build in your own build dir, `build\acc-<front>`;
- Gradle with `. .\tools\env.ps1`; retry on "Timeout waiting to lock" and on compile errors in files you do not own;
- no allocation, lock, I/O or exception on the audio path, and `test_alloc` stays green;
- comments in English and UI strings in Portuguese;
- the final report lists files, what is done, the commands with test counts, and what the integrator must do.

Engine build:

```powershell
Set-Location 'c:\Users\criap\OneDrive\Documentos\Github\volt-synth'
. .\tools\env.ps1
cmake -S engine -B build\acc-<front> -G Ninja -DCMAKE_BUILD_TYPE=Release -DVOLT_TESTS=ON
cmake --build build\acc-<front>
.\build\acc-<front>\volt_tests.exe
```

**New test files join the build by existence**, as `test_drum_perc.cpp` did. E-CORE owns `engine/CMakeLists.txt` and adds this block:

```cmake
foreach(f test_layers.cpp test_style_v2.cpp test_accomp_chords.cpp test_accomp_harmonizer.cpp test_accomp_player.cpp)
  if (EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/${f})
    target_sources(volt_tests PRIVATE tests/${f})
  endif()
endforeach()
```

Until E-CORE lands it, each front may add its own file locally in its build by passing `-DVOLT_EXTRA_TESTS=...`, or by temporarily adding the file in a copy. The simplest way is to ask in the report. **E-CORE: add that block first, before anything else.**

## 2. Fronts

### E-CORE: layers in the engine (C++)

**Owns:**

- `engine/src/engine.h`, `engine.cpp`, the new `engine/src/synth_core.h` and `synth_core.cpp`;
- `engine/src/event_queue.h` and `engine/src/governor.h`;
- `app/src/main/cpp/audio.cpp` and `audio.h` (the governor hookup only);
- `engine/CMakeLists.txt`;
- `engine/tests/test_engine.cpp`, `test_engine_fm.cpp`, `test_patch.cpp`, `test_alloc.cpp`, `test_governor.cpp` and `bench.cpp`, plus the new `test_layers.cpp`.

**Build:**

1. **CMake**: add the foreach block of section 1 first.
2. **`SynthCore`**: extract from `Engine` everything one synth needs:
   - the target/value/pending params with smoothing, the patch fade, the voices and filters, `FmBlock`, the mono stack and glide;
   - `noteOn`/`noteOff`, sustain, bend and wheel;
   - rendering one kBlock into stereo **without** effects.

   `Engine` keeps one core for the main synth (with the arp, the sustain pedal, the MIDI controllers and the voice limit) and adds three layer cores.

   **Every existing engine test must keep passing unchanged** (`Engine::value(id)` reads the main core).
3. **Layer API on `SynthCore`:**
   - a voice limit fixed per layer: bass 2, chord 6, pad 6;
   - `glide(from, to)`: the voice playing `from` moves to `to` with no new attack. Analog uses `retarget`; FM retriggers, because msfa cannot retarget;
   - `allOff()` releases every voice;
   - bend, wheel and sustain do not reach the layers.
4. **`postLayerPatch(layer, values, count)`**: all or nothing, like `postPatch`. It queues `LayerParam` + `LayerCommit`. The layer fades and applies the patch, as the main patch does.
   - Raise `EventQueue::kCapacity` to 4096: three layer patches (264 events each) plus a main patch must fit.
5. **Wiring in `Engine`:**
   - `handle(NoteOn)`:
     - if `accomp_->noteOn(note, vel)` returns true, the synth does not play the note and the drums do not start;
     - otherwise the note behaves as today, and in SPLIT mode (`accomp_->mode() == kSplit`) it **does not** call `drums_->noteStart()`, because there only the chord starts the drums;
     - `NoteOff`: if `accomp_->noteOff(note)` returns true, stop there; otherwise `keyUp`.
   - `handle(AccompCmd)`: `kAccLayerLevel`/`kAccLayerMute` set the layer gain and mute (default level 0.8); every command is also forwarded to `accomp_->command()`.
   - `AllNotesOff`: also `allOff()` every layer.
   - `renderBlock()`, in this order:
     1. render the drums (the existing `drumL_`/`drumR_`);
     2. take `drums_->ticks()`;
     3. call `accomp_->process(ticks, n, drums_->playing(), kBlock, ev, kMaxEvents)` and apply the events to the layers;
     4. if `accomp_->takeStart()`, call `drums_->noteStart()`. That starts the drums for the next block; one block (0.33 ms) late is fine;
     5. render the main core and run its `FxChain` exactly as today;
     6. render the layers and run their effects (below);
     7. mix: main synth (with its master volume and patch fade) + layers + drums, then tanh as today. The synth peak stays the main synth's alone.
   - Publish `accState_` every block: `accomp_->readState()` gives [0..5]; the engine fills [6..8] with the block peak of each layer × 1000.
6. **Layer effects (deviation from design 7.1, by CPU):** the layers do **not** run the sst `FxChain` (17 MB, expensive) and do not go through the main patch's chain (a lead's distortion would distort the bass). Instead:
   - each layer runs its own cheap `Distortion` and `Chorus` (`fx/distortion.h`, `fx/chorus.h`) when its patch has them on;
   - the three layers share one `drums::DrumBus` instance used as a room reverb: comp off, drive 0, size 0.5, decay from the pad patch's `fx.reverb.decay` clamped to 0.5..3 s;
   - each layer's send = `fx.reverb.mix` of its patch when `fx.reverb.on`, else 0.1;
   - phaser, flanger and delay are ignored on the layers.
7. **Governor:** `setVoiceLimit(n)` keeps its meaning for the main synth. Under load, the layer limits shrink first (`LoadGovernor` in `governor.h` and `audio.cpp`): pad 6 → 3, then chord 6 → 4, and only then the main synth. Give `Engine` a `setLayerVoiceCap(layer, n)` (atomic) for that.
8. **Tests** (`test_layers.cpp`):
   - a layer patch loads all-or-nothing;
   - `LayerNote` on/off/glide/allOff;
   - the voice limits;
   - mute and level;
   - routing: a note consumed by the accompaniment does not sound on the synth. Use a test double: a small `Accompaniment` subclass is not possible (no virtuals), so drive the real class through `AccompCmd` once E-ACC lands; until then test with mode MANUAL;
   - in SPLIT a right-hand note does not call `noteStart`;
   - `AllNotesOff` silences the layers;
   - the existing engine tests stay green;
   - `test_alloc`: render with three layers playing, a style with tonal tracks, and AccompCmd traffic.
9. **Bench** (`volt_bench`): a new case "synth 16 voices + drums Samba-like style + three layers full (bass 2, chord 6, pad 6 voices) with presets `011-baixo-redondo`, `071-piano-eletrico`, `050-cordas-suaves`", **under 25 % of a core**. Print the number.

### E-STY: steps to the accompaniment (C++)

**Owns:**

- `engine/src/drums/sequencer.h`, `sequencer.cpp`, `drum_machine.cpp` (and `drum_machine.h` only for the private `Impl` / tick buffer), `style.h` and `style.cpp` (fixes only; the format is final);
- `engine/tests/test_drum_seq.cpp`, `test_drum_machine.cpp`, `test_arranger.cpp`, `render.cpp`, and the new `test_style_v2.cpp`;
- `tools/render-presets.ps1`.

**Build:**

1. **The sequencer emits one `StepTick` per scheduled step.** The tick goes into its own small sorted queue at the step's nominal start plus swing (no micro-timing), and the `advance()` span that reaches that time reports it, with `offset` inside the span.
   - Fill in `part`, `step`, `run`, the part's `stepsPerBeat`, the style's `barSteps`, `changeMask` and `sevenths`, and `tonal = cur_->tonal[part]`.
   - Mute and solo do not affect ticks.
   - **Legacy single-pattern mode** (`setPattern`) also ticks, with silent tonal tracks.
   - The tonal pointer must point at the style that **sounds**. When a queued style swaps at a bar line, the ticks after the swap point into the new one.
   - Make sure a pointer handed out during a `render()` stays valid until the next `render()`. `cur_`/`next_` swap pointers, and a later `queueStyle` overwrites `next_`. Copy into the spare buffer only at the next bar line, or keep a third buffer. Document what you choose.
2. **`DrumMachine::ticks()`** returns the ticks of the last `render()` (at most `kMaxTicks`; at 16 samples a block there is at most one step).
3. **Tests:**
   - `test_style_v2.cpp`:
     - v2 round trip with tonal tracks;
     - v1 still decodes (tonal empty, changeMask 0);
     - a truncated tonal block is rejected;
     - `t` values other than 0 and 579 are rejected;
     - clamping of kind, velocity and degree;
     - a hand-written int array exactly as Kotlin's `Ritmo.toStyleInts` builds it (header 6; per part n, pattern, t, tonal) decodes to the expected steps.
   - Sequencer and drum machine:
     - one tick per step, at the right sample;
     - swing moves the odd ticks;
     - fills and FINAL tick with their part;
     - a bar-end style switch ticks the new style's tonal pointer;
     - pointer validity across `queueStyle` calls;
     - no allocation.
4. **`volt_render --ritmos`**: after the drums start, feed the accompaniment.
   - Post `AccompCmd kAccMode = kSplit` and play a left-hand progression below the split, one chord per bar section of the existing script: INTRO C; A C, Am; B F, G; FINAL C. Play it as `noteOn` of 3 notes (C3-E3-G3 and so on) held across the section.
   - Also set default layer patches: read the factory presets `011-baixo-redondo`, `071-piano-eletrico`, `050-cordas-suaves` from `VOLT_PRESETS_DIR`, the same way the render already loads presets, and send `postLayerPatch`.
   - Add **`volt_render --harmonizer <outdir>`**: mode AUTO, the drums playing the first style of the input dir (or a plain 4/4 style built in code). It plays the test melodies that E-ACC exposes in `engine/tests/melodies.h` (if the file is missing, skip with a message) and writes one WAV per melody.
   - `tools/render-presets.ps1 -Ritmos` keeps working. Add `-Harmonizador`.

### E-ACC: chords, harmonizer and players (C++, pure logic)

**Owns:**

- `engine/src/accomp/` (everything; `chord.h` is final: you may add helpers but not reorder the types);
- the new `engine/tests/test_accomp_chords.cpp`, `test_accomp_harmonizer.cpp`, `test_accomp_player.cpp` and `melodies.h`.

**Build** (design sections 4, 5 and 6; the contract is `accomp.h`). Split into headers as you like, for example `recognizer.h`, `keyfinder.h`, `harmonizer.h`, `voicing.h` and `player.h`, all allocation-free.

1. **Recognizer** (design 5):
   - one-finger shortcuts;
   - fingered chords in any inversion over the `kChords` masks (9th chords: the 5-note mask; also accept them without the fifth);
   - ambiguity: the lowest note as root wins, else the lower type index;
   - two notes are read as a shortcut, and a perfect fifth as major;
   - a 30 ms debounce, counted by the samples given to `process()`;
   - memory on or off;
   - learn split;
   - `noteOn` returns true for keys below the split in SPLIT, and for the learn key. `noteOff` returns true **only** for keys whose `noteOn` was consumed (track a 128-bit set), so a key pressed before a mode change is released correctly.
2. **Key finder** (design 6.1):
   - Krumhansl–Kessler profiles over a duration-weighted pitch-class histogram with an 8-bar window (decay by time; count the bar length from the ticks' `barSteps` and step durations);
   - hysteresis: the new key must win by a margin for 2 bars;
   - provisional key from the first note;
   - the lock (`kAccKey` ≥ 0).
3. **Harmonizer** (design 6.2 and 6.3):
   - the candidates;
   - the score with the five terms;
   - the transition matrix T;
   - change points from `changeMask`, or the default (beats 0 and 2 when the bar has 4 beats, else 0); a beat = `stepsPerBeat` steps;
   - the decision happens at the tick that starts a change point;
   - "full chord" override: 3 or more right-hand notes held → the recognizer decides;
   - silence keeps the chord;
   - the initial chord is the tonic.

   Tune the weights so that **every** melody in `melodies.h` gets ≥ 80 % of its change points right:
   - Asa Branca (first phrase, in C);
   - a pop I–V–vi–IV melody;
   - a ii–V–I line;
   - a 3/4 waltz.

   A melody is a list of {note, start beat, length beats} and the expected chord per change point. Write them yourself, simply. Report the per-melody score.

   Without ticks (drums stopped), AUTO keeps detecting the key but changes no chord. The layers are silent anyway.
4. **Players** (design 4), per layer, from the ticks' tonal tracks:
   - **bass**:
     - degrees via `degreeSemis`;
     - range E1–E3 (28–52) shifted by the octave command;
     - nearest-octave rule;
     - `8`/`9` above the last root;
     - approach notes need the next note step: look ahead in the same track (wrap at the track length), a semitone below or above it;
     - `g` = ghost root;
     - ties.
   - **chord**: close voicing of 3–4 notes in C3–C5 (48–72) with the minimal-movement inversion; drop the fifth in 5-note chords.
   - **pad**: 3 notes, open, in G3–G5 (55–79), minimal movement; `w` hold.
   - On a chord change: bass and chord re-attack at the next note step; a tie at the change re-attacks on the change step; the pad emits `kGlide` per voice to the nearest new note.
   - A track wraps at its own `length` with `run % length`.
   - A part with an empty layer track releases that layer.
   - Drums stop, or the mode turns MANUAL: emit `kAllOff` for every layer once.
   - Mode SPLIT/AUTO with no chord yet: the layers stay silent.
5. **`readState`** fills [0..5].
6. **Tests:**
   - recognizer: every type in every inversion and every root; the shortcuts; debounce (notes 0–25 ms apart give one chord; a 3rd note after 40 ms gives a change); memory; consumed note-offs;
   - transposition: every degree against every type;
   - bass range and no leap above a sixth in a I–IV–V–I loop;
   - voicing movement ≤ 4 semitones per voice for I–IV–V–I;
   - key finder: scales and arpeggios in all 24 keys, plus hysteresis;
   - the harmonizer melodies (≥ 80 %);
   - players: a hand-built `StepTick` stream through `process()` produces the expected `LayerNote` sequence;
   - no allocation (if `test_alloc` is not yours, add an allocation check in your own file with the same hook `test_alloc.cpp` uses; read it).

### K-ACC: Kotlin notation, state, session, MIDI

**Owns:**

- `app/src/main/kotlin/com/criapix/volt/accomp/` (`AccompState.kt`, `LibraryLayerPresets.kt`, and new files);
- `drums/RitmoText.kt`, `drums/Ritmo.kt`, `drums/Harmony.kt`, `drums/DrumState.kt`, `drums/RitmoLibrary.kt`;
- `tools/check-ritmos.py`;
- `midi/MidiDispatch.kt` and `MainActivity.kt` (wiring only);
- tests under `app/src/test/kotlin/com/criapix/volt/drums/` (except `FactoryKitsTest.kt` and `DrumTablesTest.kt`), `.../midi/`, and the new `.../accomp/`.

**Build:**

1. **`RitmoText`** (design 3, one character a step; keep `tools/check-ritmos.py` in step):
   - header keys `BAIXO`, `ACORDE`, `PAD` (preset stems or ids), `troca` (a comma list of 1-based beats) and `setima` (`sim`/`não`);
   - tracks `BAI` (symbols `.123456789^v-g`), `ACO` and `PAD` (symbols `.xXg-w`, with `w` only on PAD);
   - the same length rules as the drum tracks;
   - errors in Portuguese with the line number;
   - mapping: digit → `TStep(NOTE, 100, d)`; `g` → `TStep(NOTE, 45, 1)`; `^`/`v` → `APPROACH_UP`/`APPROACH_DOWN` (velocity 90); `-` → `TIE`; `x`/`X`/`g` on ACO/PAD → `NOTE` 100/124/45; `w` → `HOLD` 100;
   - `format()` writes them back;
   - a part whose drum lines are all empty but which has tonal lines is still an error ("nenhum passo ligado" stays about drums).
2. **`check-ritmos.py`** validates the same: symbols, sizes, header keys. Preset stems must exist in `app/src/main/assets/presets/factory`; `troca` beats must fit the bar (`passos / batida`).
3. **`AccompState`** (fill the spine contract):
   - `setLayerPreset` loads values through `LayerPresets.values` and sends `layerPatch`. A full engine queue (false) is retried on the next `poll()`.
   - Level, mute and octave send `AccCmd.LAYER_*`.
   - `onRitmo(r, chosen)`: when `chosen` and the timbre lock is open, apply `r.presets` (null entries keep the layer's sound).
   - `restore()`/`persist()` use `accomp-session.json`: mode, split, memory, locked key, the 3 slots and the timbre lock. A first start with no session uses MANUAL, split 54, memory on, and the presets of the first rhythm loaded (`onRitmo` with `chosen = true` arrives before `restore`, since `drums.restore()` runs first; make sure restore then overrides it when a session exists).
   - `reapply()` sends everything again.
   - `poll()` reads the state and keeps `view`.
4. **`LibraryLayerPresets.heavy`**: the factory stems over 12 % in the `-Stress` table of NOTES.md (`081-vento`, `032-pad-escuro`, `001-init`, `041-metais-salto`, `060-pluck-vidro`, `104-trompas`, `042-metais-lentos`).
5. **`DrumState` harmony editing**, for the HARMONIA grid, on `editPart` of the loaded rhythm with the same copy-on-edit and style posting as the drum edits:
   - `harmony: StateFlow<Harmony>` (the edit part's tracks; empty tracks have length = the part length);
   - `setTonalStep(layer, step, TStep)` and `cycleTonalStep(layer, step)`;
   - `setTonalLength(layer, length)` and `clearTonal(layer)`.

   Document them in KDoc; the UI front uses exactly these names.
6. **MIDI:** tests that the four `ACC_*` actions fire from a note and from a CC above 63.
7. **Session** (`drums-session.json`): it already serializes the `Ritmo`; make sure the new fields round-trip, and that old sessions without them load.
8. **Tests:**
   - `RitmoTextTest` (new symbols, errors, round trip);
   - `HarmonyEncodingTest`: `toStyleInts` layout, compared ints-by-ints with the C++ format in section 0;
   - `AccompStateTest` (with a fake `AccompOut` and `LayerPresets`): presets applied on choice, the timbre lock, retry on queue full, the session round trip, cycleMode, toggleKeyLock;
   - the `DrumState` harmony edits with copy-on-edit;
   - `FactoryRitmosTest` keeps passing, and also checks that every rhythm has a BAI line in A once the composers land: skip that check while fewer than 20 rhythms have one.

### UI: screens

**Owns:**

- `app/src/main/kotlin/com/criapix/volt/ui/`: `ArrangerBar.kt`, `BateriaScreen.kt`, `DrumWidgets.kt`, `DrumDialogs.kt`, `DrumUi.kt`, `PalcoScreen.kt`, `Keyboard.kt`, `VoltScreen.kt` and `LearnUi.kt`, and the new `AccompUi.kt` / `AccompScreen.kt`;
- UI tests under `app/src/test/kotlin/com/criapix/volt/ui/`.

**Build** (design 8; it uses only the `AccompState` API of the spine and the `DrumState` harmony API named in K-ACC item 5):

1. **`ArrangerBar`** (BATERIA and the compact PALCO strip):
   - a 3-way `ACOMP MANUAL | AUTO | SPLIT` segment;
   - a large chord readout, `view.chord`, dimmed in MANUAL;
   - in AUTO, `TOM <keyName> (auto)` with a 🔒 toggle (`toggleKeyLock`);
   - in SPLIT, `SPLIT <noteName>` (tap: `learnSplit`, and the label blinks while `view.learningSplit`) and a MEMÓRIA toggle;
   - each control wrapped in a `LearnTarget` with its `ACC_*` action.

   The PALCO strip must still fit 832 dp with the cutout: hide the key/split labels in the compact form if needed, but keep the mode and the chord.
2. **ACOMP tab** in BATERIA, next to the existing views: three rows, BAIXO, ACORDE and PAD. Each row has:
   - the preset name (tap opens a picker of `presetList()` grouped by category, with ⚠ on `isHeavy`);
   - a level knob or slider;
   - mute;
   - octave −/0/+;
   - a level glow from `view.levels`.

   Below the rows: the timbre lock 🔒, learn split, the split note and memory.
3. **The BATERIA | PERCUSSÃO segment** gains **HARMONIA**. It shows three rows, BAI, ACO and PAD, over the edit part's `harmony`.
   - A tap cycles a step: BAI through `. 1 3 5 7 8 ^ -`; ACO through `. x X -`; PAD through `. w x -`.
   - A long press opens a small dialog with every symbol: the BAI digits 1..9, `^`, `v`, `g`, `-`; for ACO/PAD `x`, `X`, `g`, `-`, `w`.
   - The cells show the symbol. The playhead follows as in the drum grid.
4. **Screen keyboard (PALCO):** in SPLIT the keys below `view.split` get another colour, the accent of the arranger bar.
5. **Tests:** the pure helpers, such as the label and cycle functions and the split colouring rule.

### C1–C4: accompaniment composers (text only)

**Own:** `app/src/main/assets/ritmos/<folder>/*.txt` of their category: C1 `brasil` (16), C2 `rock-pop` (10), C3 `groove` (8), C4 `latino-jazz` (6).

**Add to every rhythm** (do not change the drum lines):

- **Header:** `BAIXO`, `ACORDE` and `PAD` with factory stems (below), `troca` when the genre changes chords other than the default (e.g. `troca = 1` for samba in 2/4, bossa `troca = 1,3`), and `setima = sim` for jazz, bossa, soul, MPB and gospel.
- **A `BAI` line in every part**, including the fills: idiomatic bass written as degrees over CM7.
  - Examples: samba `1...5...|1...5...` with a surdo feel; baião `1..5..8.`; rock 8ths on `1`; reggae one-drop; walking bass in jazz swing using `1 3 5 ^`.
  - The INTRO and the FINAL resolve: the FINAL ends on a long `1`.
- **`ACO`**: the comping rhythm of the genre.
  - Examples: the bossa nova guitar pattern; reggae skank on the off-beats; samba "teleco-teco"; pop 8ths or pushes; funk stabs; waltz `.xx`.
  - Leave `ACO` out in parts where the genre lays out, such as some fills.
- **`PAD`**: sustained `w` at the start of the part, or of each bar, in genres that want it (ballads, pop, sertanejo, MPB, gospel, bolero, house). Leave it out (or very sparse) in punk, hard rock, funk carioca and frevo.
- **Every line has the same length as the drum lines of its part.** Validate with `python tools/check-ritmos.py app/src/main/assets/ritmos/<folder>` (K-ACC updates the checker; until it lands, check the lengths and symbols by hand: BAI `.123456789^v-g`, ACO `.xXg-`, PAD `.xXg-w`).

Preset stems (stick to these, measured as light):

- **bass**: `010-baixo-gordo`, `011-baixo-redondo`, `012-baixo-acido`, `013-baixo-sub`, `014-baixo-funk`, `015-baixo-pulso`, `092-baixo-distorcido`, `093-baixo-tres-osciladores`, `094-baixo-sync`, `095-baixo-elastico`;
- **chord**: `071-piano-eletrico`, `072-clavinete`, `073-orgao`, `074-cravo`, `075-vibrafone`, `061-marimba`, `062-harpa`, `063-pizzicato`, `043-stab-de-metais`, `108-kalimba`, `110-clavinete-com-phaser`;
- **pad**: `030-pad-analogico`, `031-pad-pwm`, `033-pad-vidro`, `034-pad-evolutivo`, `050-cordas-suaves`, `051-cordas-ensemble`, `100-pad-com-chorus`, `101-pad-varredura`, `102-pad-coral`, `105-cordas-altas`, `106-cordas-lentas`, `109-orgao-de-tubos`.

## 3. Integration (me, after the fronts)

1. Review each report. Build clean:
   - engine tests and bench (≤ 25 %);
   - `assembleDebug` and `testDebugUnitTest`;
   - `check-ritmos.py` on all four folders;
   - `render-presets.ps1 -Ritmos` and `-Harmonizador`.
2. Emulator with the phone geometry:
   - the ACOMP modes and the chord readout;
   - SPLIT with the screen keyboard;
   - AUTO with a melody;
   - the ACOMP tab presets;
   - the HARMONIA grid;
   - the PALCO strip fitting.
3. The phone through adb, if connected: install over 1.3.0, the engine load with three layers, 0 underruns.
4. Update `NOTES.md`, `DEVICE-TEST.md` and `README.md`; bump the version to 1.4.0 (versionCode 140); commit.
