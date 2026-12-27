#pragma once

// Shared by the host tests: records the notes an output sends, as text like "0+36/70 6-36 "
// (tick, + for on or - for off, note, /velocity).
#include <cstdio>
#include <cstdlib>
#include <string>

#include "outputs/output_midi.h"

// referenced by a table in output_midi.h, not used here
inline note_message_t convert_note_for_muso_drum(int8_t pitch, int8_t velocity, int8_t channel) {
	return { pitch, velocity, channel };
}

struct Recorder : public IMIDINoteAndCCTarget {
	std::string log;
	void sendNoteOn(uint8_t note, uint8_t velocity, uint8_t) override {
		log += std::to_string(ticks) + "+" + std::to_string(note) + "/" + std::to_string(velocity) + " ";
	}
	void sendNoteOff(uint8_t note, uint8_t, uint8_t) override {
		log += std::to_string(ticks) + "-" + std::to_string(note) + " ";
	}
};

inline void check(const char* name, const std::string& got, const std::string& expected) {
	if (got == expected) {
		printf("ok   %s\n", name);
		return;
	}
	printf("FAIL %s\n  expected: %s\n  got:      %s\n", name, expected.c_str(), got.c_str());
	exit(1);
}
