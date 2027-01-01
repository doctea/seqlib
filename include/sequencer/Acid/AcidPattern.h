#pragma once

// TB-303 style pattern: notes, rests, accents, slides and ties, with a random pattern generator.
//
// The generator, and the slide and tie rules, are ported from Aciduino v2's mono track handler
// (https://github.com/midilab/aciduino, develop branch, handler_mono.cpp and seq_track_handler.cpp):
//
//   MIT License. Copyright (c) 2018 midilab, (c) 2026 Romulo Silva - contact@midilab.co
//
//   Permission is hereby granted, free of charge, to any person obtaining a copy of this software and
//   associated documentation files (the "Software"), to deal in the Software without restriction,
//   including without limitation the rights to use, copy, modify, merge, publish, distribute,
//   sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
//   furnished to do so, subject to the following conditions:
//
//   The above copyright notice and this permission notice shall be included in all copies or
//   substantial portions of the Software.
//
//   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT
//   NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
//   NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
//   DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
//   OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
//
// Slides use the shared legato support (SimplePattern::should_slide_from_step()). On an output that
// can't do legato, a slide is a full-length note, then a new one.

#include "../Base/Patterns.h"
#include "../Base/Sequencer.h"
#include "module_rng.h"
#include <bpm.h>
#include <midi_helpers.h>

#ifdef ENABLE_STORAGE
	#include "outputs/SeqlibSaveableSettings.h"
#endif

class AcidPattern : public SimplePattern {
public:
	static const int8_t NORMAL_VELOCITY = 70;
	static const int8_t ACCENT_VELOCITY = 127;

	enum StepFlag : uint8_t {
		SLIDE = 1 << 0,		// on a note: slide into the next note, across any rests between
		TIE = 1 << 1		// on a rest: hold the note before it through this step
	};

	// What generate() uses. Chances are percentages; the defaults are Aciduino's.
	struct GeneratorSettings {
		uint8_t fill = 80;
		uint8_t accent = 50;
		uint8_t slide = 30;
		uint8_t tie = 100;
		uint8_t tones = 5;			// roughly how many different pitches per octave, 1-12
		uint8_t lowest_note = 24;
		uint8_t range = 36;			// semitones above lowest_note
	};
	GeneratorSettings generator;

	AcidPattern(GenericList<BaseOutput*>* available_outputs);

	// This pattern's own random source; its position is how many patterns this seed has generated.
	ModuleRng rng;

	// Replace the whole pattern with the seed's next random one. Call from the main loop, not the clock
	// interrupt. Does nothing while the pattern is locked.
	void generate();

	// Go to a seed's first pattern. The same seed and generator settings always give the same patterns.
	// A locked pattern keeps its notes, and uses the seed once it is unlocked.
	// (Loading a saved seed uses rng.load_seed() instead, so it never replaces the loaded notes.)
	virtual void reseed(uint32_t seed) {
		this->rng.reseed(seed);
		this->generate();
	}

	// Edit single steps. `step` wraps at MAX_STEPS.
	void set_note(uint8_t step, int8_t note, bool accent = false, bool slide = false);
	void set_rest(uint8_t step, bool tie = false);
	void clear();

	bool is_slide(uint8_t step) const {
		return (this->flags[step % MAX_STEPS] & SLIDE) != 0;
	}
	bool is_tie(uint8_t step) const {
		return (this->flags[step % MAX_STEPS] & TIE) != 0;
	}

	virtual const char* get_summary() override {
		return "Acid";
	}
	virtual const char* get_parameter_label_prefix() override {
		return "Acid ";
	}

	virtual int8_t get_effective_steps() override;
	virtual void set_steps(int8_t steps) override;
	virtual void set_locked(bool v = true) override;
	virtual int8_t get_velocity() override;

	virtual void process_step(int step) override;
	virtual void trigger_on_for_step(int step) override;
	virtual bool should_slide_from_step(int step) override;

	#ifdef ENABLE_SCREEN
		virtual void create_menu_items(
			Menu* menu,
			int index,
			BaseSequencer* target_sequencer,
			int combine_pages = 0,
			const char* group_name = "Sequencer"
		) override;
	#endif

	#ifdef ENABLE_PARAMETERS
		virtual ParameterList* getParameters(unsigned int i) override;
	#endif

	#ifdef ENABLE_STORAGE
		virtual void recalculate_after_load() override;
		virtual void add_saveable_settings(int pattern_index) override;
	#endif

private:
	// Values that can be modulated: `base` is what's set and saved, `effective` includes modulation.
	struct PlaySettings {
		uint8_t steps = 16;
		int8_t gate = TICKS_PER_STEP / 2;		// ticks; half a step, as on the original
		int8_t transpose = 0;
	};
	int8_t gate = TICKS_PER_STEP / 2;
	int8_t transpose = 0;
	PlaySettings effective;

	// While frozen, playback holds the values it had when it froze.
	PlaySettings frozen;
	bool frozen_values_held = false;
	const PlaySettings& get_play_settings();

	enum RngLane : uint8_t { LANE_FILL, LANE_TIE, LANE_NOTE, LANE_ACCENT, LANE_SLIDE };

	uint8_t flags[MAX_STEPS] = {};

	uint8_t playing_step = 0;

	bool is_note(uint8_t step) const {
		return this->events[step].velocity > 0;
	}
	int8_t get_transposed_note(uint8_t step);
	uint8_t count_tied_steps(uint8_t step);
};
