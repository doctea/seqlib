"""Builds a small C++ test against the real seqlib code and midihelpers' real midi_helpers.h, with
stand-ins for the clock and the Arduino core. Needs midihelpers and foundling next to seqlib.
Used by the *_host_test.py scripts that import it."""
import os
from pathlib import Path
import subprocess
import tempfile


STUBS = {
    "Arduino.h": r'''
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
using std::max;
using std::min;
typedef uint8_t byte;
#define F(text) text
#define constrain(value, low, high) std::min(std::max((int)(value), (int)(low)), (int)(high))
inline uint32_t millis() { return 1; }
inline long random(long low, long high) { return high > low ? low + (rand() % (high - low)) : low; }
inline void noInterrupts() {}
inline void interrupts() {}
struct String { String(const char*) {} String(int) {} String operator+(const String&) const { return *this; } const char* c_str() const { return ""; } };
''',
    "clock.h": r'''
#pragma once
#include <cstdint>
#define PPQN 24
#define TIME_SIG_MAX_STEPS_PER_BAR 64
#define STEPS_PER_BEAT 4
#define STEPS_PER_BAR 16
#define TICKS_PER_STEP 6
#define TICKS_PER_BAR 96
#define TICKS_PER_PHRASE 384
#define BPM_CURRENT_PHRASE 0
#define BPM_CURRENT_BAR_OF_PHRASE 0
#define BPM_CURRENT_BEAT_OF_BAR 0
#define BPM_CURRENT_STEP_OF_SONG 0
#define BPM_GLOBAL_STEP_FROM_TICKS(value) ((value) / TICKS_PER_STEP)
extern uint32_t ticks;
inline bool is_bpm_on_phrase(uint32_t tick) { return tick % TICKS_PER_PHRASE == 0; }
inline bool is_bpm_on_bar(uint32_t tick) { return tick % TICKS_PER_BAR == 0; }
inline bool is_bpm_on_beat(uint32_t tick) { return tick % PPQN == 0; }
inline bool is_bpm_on_sixteenth(uint32_t tick, uint32_t offset = 0) { return tick % TICKS_PER_STEP == offset; }
''',
    "shared_debug.h": "#pragma once\n#define Serial_printf(...)\n#define Serial_flush()\n#define Debug_printf(...)\n#define Debug_println(...)\n#define Debug_print(...)\n#define Warn_printf(...)\n",
    "debug.h": "#pragma once\n",
    "bpm.h": '#pragma once\n#include "clock.h"\n',
    "conductor.h": "#pragma once\n",
    "MIDI.h": "#pragma once\n",
    "Drums.h": "#pragma once\n#define GM_CHANNEL_DRUMS 10\n",
    "menu_messages.h": "#pragma once\n",
    "parameters/Parameter.h": "#pragma once\nclass FloatParameter;\n",
    "parameter_list.h": "#pragma once\n",
    # quantising is off by default, so it's never reached
    "scales.h": r'''
#pragma once
#include "midi_helpers.h"
typedef int8_t scale_index_t;
#define SCALE_GLOBAL_ROOT -1
#define SCALE_GLOBAL -1
enum quantise_mode_t { QUANTISE_MODE_NONE, QUANTISE_MODE_SCALE, QUANTISE_MODE_CHORD };
struct scale_identity_t {};
struct chord_identity_t { bool is_valid_chord() const { return false; } };
inline chord_identity_t get_global_chord_identity() { return {}; }
inline int8_t get_effective_scale_root(int8_t root) { return root; }
inline scale_index_t get_effective_scale_type(scale_index_t scale) { return scale; }
inline int8_t quantise_pitch_to_scale(int8_t note, int8_t, scale_index_t) { return note; }
inline int8_t quantise_pitch_to_chord(int8_t note, int8_t, int8_t, scale_index_t, chord_identity_t) { return note; }
''',
    "GenericList.h": r'''
#pragma once
#include <vector>
template<typename Value> class GenericList {
    std::vector<Value> values;
public:
    void add(Value value) { values.push_back(value); }
    Value get(unsigned index) { return values.at(index); }
    unsigned size() const { return values.size(); }
    typename std::vector<Value>::iterator begin() { return values.begin(); }
    typename std::vector<Value>::iterator end() { return values.end(); }
};
''',
    "LinkedList.h": '#pragma once\n#include "GenericList.h"\ntemplate<typename Value> using LinkedList = GenericList<Value>;\n',
    "globals.cpp": r'''
#include "clock.h"
#include "midi_helpers.h"
uint32_t ticks = 0;
bool is_valid_note(int8_t note) { return note >= 0; }
const char* get_note_name_c(int, int, bool) { return ""; }
int8_t apply_note_limits(int8_t note, NOTE_LIMIT_MODE, NOTE_LIMIT_MODE, int8_t, int8_t) { return note; }
''',
}


def build_and_run(test, sources=()):
    """`test` is a file in this folder; `sources` are extra .cpp files, relative to seqlib/src."""
    library = Path(__file__).resolve().parents[1]
    midihelpers = library.parent / "midihelpers" / "include"
    sources = ["sequencer/Base/Patterns.cpp", "sequencer/Base/Sequencer.cpp", *sources]
    with tempfile.TemporaryDirectory(prefix="seqlib-test-") as temporary:
        temporary = Path(temporary)
        for name, content in STUBS.items():
            path = temporary / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(content, encoding="ascii")
        # copied, so its own includes find the stand-ins above and not its neighbours
        (temporary / "midi_helpers.h").write_bytes((midihelpers / "midi_helpers.h").read_bytes())
        module_rng = library.parent / "foundling" / "include" / "module_rng.h"
        (temporary / "module_rng.h").write_bytes(module_rng.read_bytes())
        binary = temporary / "test"
        subprocess.run([
            os.environ.get("CXX", "g++"), "-std=c++17", "-g", "-w", "-DENABLE_SCALES",
            "-fsanitize=undefined,address", "-fno-sanitize-recover=all",
            "-I", str(temporary), "-I", str(library / "include"), "-I", str(library / "test"),
            str(library / "test" / test),
            *[str(library / "src" / source) for source in sources],
            str(temporary / "globals.cpp"), "-o", str(binary),
        ], check=True)
        # patterns are never freed (as on the device), so leaks are expected
        subprocess.run([str(binary)], check=True, env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0"})
