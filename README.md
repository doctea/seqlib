# seqlib

Generative multi-track sequencing for Arduino-platform music devices: mutating Euclidean
rhythms, Turing Machine-style patterns, an evolving "ant trail" probability grid, shuffle, accents,
and an output layer that turns triggers into drums, bass lines, chords and arpeggios over MIDI.

Runs on Teensy 4.x and RP2040/RP2350. Used by [Microlidian](https://github.com/doctea/Microlidian),
[Penfield](https://github.com/doctea/usb_midi_clocker) and [Compulidian](https://github.com/doctea/Compulidian).

> **Status:** in active use in the projects above. APIs still change between versions; pin a
> version (tag) in your `platformio.ini`.

## How it fits together

```
Sequencer ──owns──▶ Patterns ──trigger──▶ Outputs ◀──manages── OutputProcessor ──▶ MIDI
 (timing,            (Euclidean,            (drum, note,           (a ready-made kit:
  mutation,           Turing, AntTrail)      arp, chord,            drums, bass, chords…)
  density)                                   envelope)
```

- A **sequencer** receives clock ticks and calls each pattern on every step, beat, bar and phrase.
- A **pattern** decides whether its step fires. Each pattern points at one output.
- An **output** decides what a trigger means musically: a fixed drum note, a note from the
  current scale or chord, the next note of an arpeggio, a chord, or an envelope.
- An **output processor** creates a sensible set of outputs, wires them to your MIDI target, and
  sends the resulting notes each tick.

See [docs/architecture.md](docs/architecture.md) for the full class map and data flow.

## Sequencers and patterns

| Type | What it does |
|---|---|
| `EuclidianSequencer` + `EuclidianPattern` | Euclidean rhythms that mutate each phrase from a seed. Density groups let one control (or CV) thin or fill several tracks together. Seed lock freezes the current variation. |
| `TuringMachinePattern` | Shift-register style random patterns with a probability control and per-step mutation locks |
| `AcidPattern` | TB-303 style notes, accents, slides and ties, with a random pattern generator ported from [Aciduino](https://github.com/midilab/aciduino) |
| `AntTrailPattern` | A probability grid that reinforces steps that fire and lets others evaporate, so rhythms evolve slowly |
| `MultiSequencer` | Runs several sequencers as one, flattening their patterns into a single list |
| `SimpleSequencer` / `SimplePattern` | Base classes for writing your own |

Supporting features:
- **Shuffle:** per-track shuffle templates, applied through uClock's shuffle callback (`ENABLE_SHUFFLE`)
- **Accents:** per-step velocity accents (`ENABLE_ACCENTS`)
- **Legato:** any pitched output can run each note into the next with its gate held open, whichever
  pattern plays it (`set_legato()`, or "Legato" in its menu). Patterns can also slide from single
  steps, by overriding `should_slide_from_step()`
- **Modulation:** pattern settings exposed as [parameters](https://github.com/doctea/parameters), so CV, LFOs or MIDI CC can drive them (`ENABLE_PARAMETERS`)
- **Save/load:** every sequencer, pattern and output saves through [saveloadlib](https://github.com/doctea/saveloadlib) (`ENABLE_STORAGE`)
- **Direct controls:** each `EuclidianPattern` exposes its steps, pulses, rotation and duration
  through foundling's `DirectControlHost`, so menus and hardware controllers can edit them
  through one path
- **Menus:** step displays, circular pattern views, a shuffle editor and output selectors for [mymenu](https://github.com/doctea/mymenu) (`ENABLE_SCREEN`)

### Identity-based Euclidean seeds

`EuclidianSequencer::set_seed_identity(uint32_t)` supplies a stable identity owned by the
application, without depending on any particular board or hardware API.
`set_add_identity_enabled(true)` adds it into the effective seed (off by default, so existing
patterns don't change). Devices that share a base seed and phrase then produce different but
repeatable mutations. For example, a Workshop System card can fold its 64-bit card ID into 32 bits
and supply that before playback.

Seed lock takes precedence over phrase and identity changes. Identity changes affect future
mutations only. With `ENABLE_STORAGE` the on/off flag is saved as **Add Identity To Seed**
(scene/project scope). The identity itself is not saved: the application supplies it at startup,
so loading a project never replaces the device's identity.

## Outputs

| Output | Plays |
|---|---|
| `MIDIDrumOutput` | A fixed drum note per pattern (GM drum map by default) |
| `MIDINoteOutput` | A pitched note, optionally quantised to the current scale (`ENABLE_SCALES`) |
| `FlexiArpOutput` | Steps through the notes of the current chord or scale each trigger: up, down, bounce up/down, random walk or random. Resets every bar, phrase, 2 phrases or 4 phrases. |
| `MIDIChordGeneratorOutput` | Chords built from the current key and chord |
| `MIDINoteTriggerCountOutput` | Picks a note from how many other tracks fired on this step |
| `EnvelopeOutput` | A drum trigger plus a MIDI CC envelope (`ENABLE_ENVELOPES`) |

Ready-made output processors: `HalfDrumKitMIDIOutputProcessor`, `FullDrumKitMIDIOutputProcessor`,
`FullDrumKitAndBassMIDIOutputProcessor`, `FullDrumKitAndBassAndChordsMIDIOutputProcessor`,
`BassAndChordsAndMelodyMIDIOutputProcessor`.

## Minimal setup

From [`examples/euclidean_drums`](examples/euclidean_drums), which prints the drums it plays and
runs its own clock, so it needs no MIDI hardware:

```cpp
#include "bpm.h"
#include "sequencer/Euclidian/Sequencer.h"
#include "outputs/output_processor.h"

class SerialMIDITarget : public IMIDINoteAndCCTarget {   // wrap your MIDI library here
    void sendNoteOn(uint8_t pitch, uint8_t velocity, uint8_t channel) override { /* ... */ }
    void sendNoteOff(uint8_t pitch, uint8_t velocity, uint8_t channel) override { /* ... */ }
} midi_target;

EuclidianSequencer *sequencer;

void setup() {
    output_processor = new FullDrumKitMIDIOutputProcessor(&midi_target);  // seqlib's global
    sequencer = new EuclidianSequencer(output_processor->nodes, output_processor->nodes->size());
    output_processor->configure_sequencer(sequencer);
    sequencer->initialise_patterns();
    sequencer->reset_patterns();
}

void on_clock_tick(uint32_t ticks) {          // PPQN times per beat, e.g. from midihelpers' clock
    sequencer->on_tick(ticks);
    if (is_bpm_on_sixteenth(ticks))
        output_processor->process();          // send this step's notes
}
```

Build with `-DENABLE_EUCLIDIAN`. The example has been built and run on the desktop (against the desktop-sim shim from Penfield) but not yet on hardware.

## Installing

```ini
lib_deps =
    https://github.com/doctea/foundling
    https://github.com/doctea/midihelpers
    https://github.com/doctea/seqlib
    https://github.com/doctea/Functional-Vlpp      ; patched fork required
    vortigont/LinkedList
    ; as needed:
    https://github.com/doctea/parameters            ; ENABLE_PARAMETERS
    https://github.com/doctea/saveloadlib           ; ENABLE_STORAGE
    https://github.com/doctea/mymenu                ; ENABLE_SCREEN
```

## Build flags

| Flag | Effect |
|---|---|
| `ENABLE_EUCLIDIAN` | `EuclidianSequencer` and its patterns. Needed for the Euclidean sequencer. |
| `ENABLE_SCALES` | Scale/chord-aware note outputs, FlexiArp, chord generator |
| `ENABLE_PARAMETERS` | Modulatable pattern and output settings |
| `ENABLE_STORAGE` | Save/load |
| `ENABLE_SCREEN` / `ENABLE_STEP_DISPLAYS` | Menu items and step displays |
| `ENABLE_SHUFFLE` | Shuffle templates |
| `ENABLE_ACCENTS` | Step accents |
| `ENABLE_ENVELOPES` | Envelope outputs |
| `ENABLE_TIME_SIGNATURE` | Follow midihelpers' time signature |
| `NUM_GLOBAL_DENSITY_GROUPS` | Number of density groups |
| `NUMBER_SHUFFLE_PATTERNS` | Number of shuffle templates (default 1) |
| `SEQLIB_EXTERNAL_NOTE_QUANTISE` | Note outputs skip their own quantiser, for projects that quantise elsewhere |
| `SEQLIB_FIRST_PATTERN_NUMBER` | The number of the first pattern: 0 (default) or 1. Also changes the names pattern parameters are saved under |
| `SEQLIB_DISABLE_PATTERN_EUCLIDIAN_PARAMETERS` | Don't create modulatable parameters for each Euclidean pattern, to save memory |

## Tests

`python test/direct_controls_host_test.py` checks the Euclidean direct controls against the real
pattern class. It expects [foundling](https://github.com/doctea/foundling) checked out next to
this repo.

`test/control_binding_host_test.py` tests a `set_base_argument()` API that isn't in the code yet,
so it doesn't build at the moment.

## Licence

Copyright (c) Tristan Rowley.

Licensed under the [Mozilla Public License 2.0](LICENSE). In short: you can use this library in
any project, open or closed, commercial or not. If you distribute a modified version of this
library's own files (for example in firmware for a product you sell), you must make those modified
files available under the same licence. Your own code that uses the library stays yours.
