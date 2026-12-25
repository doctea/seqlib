// seqlib: mutating Euclidean drums sent to any MIDI output.
//
// An output processor creates a drum kit (one output per drum), the sequencer creates one
// Euclidean pattern per output, and every clock tick the sequencer decides which drums fire.
// The output processor then sends the resulting notes to your MIDI target.
//
// This version prints the notes on Serial and runs its own 120 BPM clock, so it needs no MIDI
// hardware. In a real project, send the notes to USB/DIN MIDI and drive on_tick() from
// midihelpers' clock.
//
// Libraries: foundling, midihelpers, seqlib, Functional-Vlpp (doctea fork), LinkedList.

#include <Arduino.h>
#include "bpm.h"
#include "midi_helpers.h"
#include "sequencer/Euclidian/Sequencer.h"
#include "outputs/output_processor.h"

// Anything that accepts note on/off can be the target: wrap your MIDI library here.
class SerialMIDITarget : public IMIDINoteAndCCTarget {
    public:
    void sendNoteOn(uint8_t pitch, uint8_t velocity, uint8_t channel) override {
        Serial.printf("bar %lu step %2lu  on  %-10s vel %3u ch %u\n",
            (unsigned long)BPM_CURRENT_BAR, (unsigned long)BPM_CURRENT_STEP_OF_BAR,
            get_note_name_c(pitch), velocity, channel);
    }
    void sendNoteOff(uint8_t, uint8_t, uint8_t) override {}
};

SerialMIDITarget midi_target;
// seqlib provides the global `output_processor` (outputs/output_processor.h).
EuclidianSequencer *sequencer = nullptr;

void setup() {
    Serial.begin(115200);

    output_processor = new FullDrumKitMIDIOutputProcessor(&midi_target);
    sequencer = new EuclidianSequencer(output_processor->nodes, output_processor->nodes->size());
    output_processor->configure_sequencer(sequencer);
    sequencer->initialise_patterns();
    sequencer->reset_patterns();
}

void loop() {
    // 120 BPM: PPQN ticks per beat, two beats per second.
    static uint32_t last_tick = 0;
    const uint32_t now_tick = (uint32_t)(millis() * (PPQN * 2) / 1000);
    while (last_tick < now_tick) {
        ticks = ++last_tick;
        sequencer->on_tick(ticks);
        if (is_bpm_on_sixteenth(ticks))
            output_processor->process();
    }
}
