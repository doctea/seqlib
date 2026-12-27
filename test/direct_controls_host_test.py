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
#define constrain(value, low, high) std::min(std::max((int)(value), (int)(low)), (int)(high))
inline uint32_t millis() { return 1; }
inline long random(long, long) { return 0; }
''',
    "shared_debug.h": "#pragma once\n#define Serial_printf(...)\n#define Debug_printf(...)\n#define Debug_println(...)\n#define Warn_printf(...)\n",
    "debug.h": "#pragma once\n",
    "clock.h": r'''
#pragma once
#include <cstdint>
#define PPQN 24
#define TIME_SIG_MAX_STEPS_PER_BAR 64
#define STEPS_PER_BAR 16
#define TICKS_PER_STEP 6
static int ticks_per_bar = 96;
#define TICKS_PER_BAR ticks_per_bar
#define TICKS_PER_PHRASE 384
#define BPM_CURRENT_PHRASE 0
#define BPM_CURRENT_BAR_OF_PHRASE 0
#define BPM_CURRENT_BEAT_OF_BAR 0
#define BPM_CURRENT_STEP_OF_BAR 0
#define BPM_CURRENT_STEP_OF_SONG 0
#define BPM_GLOBAL_STEP_FROM_TICKS(value) ((value) / TICKS_PER_STEP)
static uint32_t ticks = 0;
inline bool is_bpm_on_phrase(unsigned) { return false; }
inline bool is_bpm_on_bar(unsigned) { return false; }
inline bool is_bpm_on_beat(unsigned) { return false; }
inline bool is_bpm_on_sixteenth(unsigned, unsigned = 0) { return false; }
''',
    "bpm.h": '#pragma once\n#include "clock.h"\n',
    "conductor.h": "#pragma once\n",
    "midi_helpers.h": "#pragma once\n#define MIDI_MAX_VELOCITY 127\nstruct midi_note_event_t { short note; short velocity; short channel; };\n",
    "GenericList.h": r'''
#pragma once
#include <vector>
template<typename Value> class GenericList {
    std::vector<Value> values;
public:
    void add(Value value) { values.push_back(value); }
    Value get(unsigned index) { return values.at(index); }
    unsigned size() const { return values.size(); }
};
''',
    "LinkedList.h": '#pragma once\n#include "GenericList.h"\ntemplate<typename Value> using LinkedList = GenericList<Value>;\n',
}

SOURCE = r'''
#include <cassert>
#include <cstdlib>
#include "sequencer/Euclidian/Pattern.h"

const char* BasePattern::get_output_label() { return "test"; }
BaseOutput* BasePattern::find_output_by_name(const char*) const { return nullptr; }
void BasePattern::set_output_by_name(const char*) {}
void SimplePattern::process_step(int) {}
bool SimplePattern::should_slide_from_step(int) { return false; }
void SimplePattern::set_output(BaseOutput* output) { BasePattern::set_output(output); }
void SimplePattern::trigger_on_for_step(int) {}
void SimplePattern::trigger_off_for_step(int) {}

int main() {
    EuclidianPattern pattern(nullptr, DENSITY_GROUP_NONE, 16, 4, 1, 2);
    DirectControlHost& host = pattern;
    assert(host.get_direct_control_count() == 4 && !host.get_direct_control(4));
    const DirectControl& steps = *host.find_direct_control("steps");
    const DirectControl& pulses = *host.find_direct_control("pulses");
    const DirectControl& rotation = *host.find_direct_control("rotation");
    const DirectControl& duration = *host.find_direct_control("duration");
    assert(&steps == host.get_direct_control(0) && &duration == host.get_direct_control(3));
    assert(std::strcmp(steps.label, "Steps") == 0 && steps.minimum(host) == 1 && steps.step(host) == 1);
    assert(steps.maximum(host) == TIME_SIG_MAX_STEPS_PER_BAR);
    assert(steps.set(host, 8));
    assert(steps.get(host) == 8 && pattern.arguments.steps == 8);
    assert(pattern.used_arguments.steps == 8 && pattern.last_arguments.steps == 16);
    assert(pattern.needs_recompute);
    pattern.do_deferred_recompute();
    assert(!pattern.needs_recompute && pattern.last_arguments.steps == 8);
    assert(!steps.set(host, 0) && !steps.set(host, 8.5));
    assert(!steps.set(host, 256) && steps.get(host) == 8);
    pattern.set_steps(7);
    assert(pattern.arguments.steps == 7 && steps.get(host) == 8);
    pattern.restore_default_arguments();
    assert(pattern.arguments.steps == 8 && pattern.used_arguments.steps == 8);

    assert(pulses.minimum(host) == 0 && pulses.set(host, 32));
    assert(pulses.get(host) == 32 && pattern.used_arguments.pulses == 32);
    pattern.do_deferred_recompute();
    assert(pattern.last_arguments.pulses == 32);
    for (unsigned index = 0; index < 8; ++index)
        assert(pattern.query_note_on_for_step(index));

    assert(!duration.set(host, MINIMUM_DURATION - 1));
    ticks_per_bar = 192;
    assert(duration.maximum(host) == INT8_MAX && !duration.set(host, 128));
    ticks_per_bar = 96;
    assert(duration.maximum(host) == TICKS_PER_BAR);
    assert(duration.set(host, TICKS_PER_BAR));
    assert(pattern.used_arguments.duration == TICKS_PER_BAR);
    assert(duration.get(host) == TICKS_PER_BAR);
    assert(rotation.set(host, 3));
    assert(pattern.default_arguments.rotation == 3 && pattern.used_arguments.rotation == 3);

    pattern.set_locked(true);
    assert(steps.set(host, 12));
    pattern.do_deferred_recompute();
    assert(pattern.needs_recompute && pattern.last_arguments.steps == 8);
    assert(pattern.get_effective_steps() == 8);
    pattern.set_locked(false);
    pattern.do_deferred_recompute();
    assert(!pattern.needs_recompute && pattern.last_arguments.steps == 12);
    assert(pattern.last_arguments.duration == TICKS_PER_BAR);
    pattern.default_arguments.steps = 10;
    assert(steps.get(host) == 10);
    assert(std::strcmp(host.get_direct_control_host_label(), "test") == 0);
    char text[16];
    duration.format_value(host, 12, text, sizeof(text));
    assert(std::strcmp(text, "12 ticks") == 0);
    steps.format_value(host, 12, text, sizeof(text));
    assert(std::strcmp(text, "12") == 0);
    std::free(pattern.events);
    std::puts("Euclidean base edit tests passed (real model, no Parameters/Session/screen/storage)");
}
'''


def main():
    library = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory(prefix="euclidean-controls-") as temporary:
        temporary = Path(temporary)
        for name, content in STUBS.items():
            (temporary / name).write_text(content, encoding="ascii")
        source = temporary / "test.cpp"
        binary = temporary / "test"
        source.write_text(SOURCE, encoding="ascii")
        subprocess.run([
            os.environ.get("CXX", "g++"), "-std=c++11", "-Wall", "-Wextra",
            "-Wno-unused-parameter", "-Wno-sign-compare", "-fno-exceptions", "-fno-rtti",
            "-fsanitize=undefined,float-cast-overflow", "-fno-sanitize-recover=all",
            "-I", str(temporary), "-I", str(library / "include"),
            "-I", str(library.parent / "foundling" / "include"),
            str(source), "-o", str(binary),
        ], check=True)
        subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
