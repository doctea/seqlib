// Runs the real AcidPattern, SimpleSequencer and MIDINoteOutput, tick by tick, and checks the
// notes that come out. Built and run by acid_pattern_host_test.py.
#include <cassert>

#include "host_recorder.h"
#include "sequencer/Acid/AcidPattern.h"

// An output that ignores slides, as the chord output does.
struct NoLegatoOutput : public MIDINoteOutput {
	using MIDINoteOutput::MIDINoteOutput;
	bool supports_legato() const override { return false; }
};

struct Rig {
	Recorder recorder;
	GenericList<BaseOutput*> outputs;
	SimpleSequencer sequencer{&outputs};
	AcidPattern* pattern;

	Rig(int steps, bool legato = true) {
		MIDINoteOutput* output;
		if (legato)
			output = new MIDINoteOutput("acid", &recorder);
		else
			output = new NoLegatoOutput("acid", &recorder);
		output->set_octave(0);
		outputs.add(output);
		pattern = new AcidPattern(&outputs);
		pattern->set_steps(steps);
		pattern->set_output(output);
		sequencer.add_pattern(pattern);
	}
	std::string run(uint32_t from, uint32_t to) {
		recorder.log.clear();
		for (uint32_t tick = from; tick < to; ++tick) {
			ticks = tick;
			sequencer.on_tick(tick);
		}
		return recorder.log;
	}
};

int main() {
	{
		Rig rig(4);
		rig.pattern->set_note(0, 36);
		rig.pattern->set_note(1, 48, true);
		check("plain and accented notes last half a step", rig.run(0, 24), "0+36/70 3-36 6+48/127 9-48 ");
	}
	{
		Rig rig(4);
		rig.pattern->set_note(0, 36, false, true);
		rig.pattern->set_note(1, 48);
		check("slide: new note starts before the old one ends", rig.run(0, 24), "0+36/70 6+48/70 6-36 9-48 ");
	}
	{
		Rig rig(4);
		rig.pattern->set_note(0, 36, false, true);
		rig.pattern->set_note(2, 48);
		check("slide across a rest", rig.run(0, 24), "0+36/70 12+48/70 12-36 15-48 ");
	}
	{
		Rig rig(4);
		rig.pattern->set_note(0, 36, false, true);
		rig.pattern->set_note(1, 36, true);
		check("slide to the same pitch is one long gate", rig.run(0, 24), "0+36/70 9-36 ");
	}
	{
		Rig rig(4);
		rig.pattern->set_note(0, 48);
		rig.pattern->set_note(3, 36, false, true);
		check("slide wraps from the last step to the first", rig.run(0, 30), "0+48/70 3-48 18+36/70 24+48/70 24-36 27-48 ");
	}
	{
		Rig rig(4);
		rig.pattern->set_note(0, 36, false, true);
		check("slide with no other note is a normal note", rig.run(0, 24), "0+36/70 3-36 ");
	}
	{
		Rig rig(4);
		rig.pattern->set_note(0, 36);
		rig.pattern->set_rest(1, true);
		rig.pattern->set_rest(2, true);
		rig.pattern->set_note(3, 48);
		check("ties hold the note", rig.run(0, 24), "0+36/70 15-36 18+48/70 21-48 ");
	}
	{
		Rig rig(4);
		rig.pattern->set_note(3, 36);
		rig.pattern->set_rest(0, true);
		check("tie wraps from the last step to the first", rig.run(0, 36), "18+36/70 27-36 ");
	}
	{
		Rig rig(4, false);
		rig.pattern->set_note(0, 36, false, true);
		rig.pattern->set_note(1, 48);
		check("output without legato: slide ends, then the next note starts", rig.run(0, 24), "0+36/70 6-36 6+48/70 9-48 ");
	}
	{
		Rig rig(4);
		rig.pattern->set_note(0, 36, false, true);
		rig.pattern->set_note(1, 48);
		rig.run(0, 4);
		rig.recorder.log.clear();
		rig.sequencer.release_outputs();
		check("stopping mid-slide releases the note", rig.recorder.log, "3-36 ");
	}
	{
		// Random patterns: never more than two notes at once (only within a slide), nothing left hanging,
		// and only pitches the generator is allowed to use.
		srand(303);
		for (int round = 0; round < 500; ++round) {
			Rig rig(1 + (rand() % MAX_STEPS));
			rig.pattern->generate();
			struct Counter : public IMIDINoteAndCCTarget {
				int held[128] = {}, total = 0, most = 0, notes = 0;
				void sendNoteOn(uint8_t note, uint8_t, uint8_t) override {
					++held[note]; ++total; ++notes;
					most = max(most, total);
					assert(held[note] == 1);
					assert(note >= 24 && note < 60);
					assert((note % 12) % 2 == 0);
				}
				void sendNoteOff(uint8_t note, uint8_t, uint8_t) override {
					--held[note]; --total;
					assert(held[note] == 0);
				}
				void sendControlChange(uint8_t, uint8_t, uint8_t) override {}
			} counter;
			static_cast<MIDINoteOutput*>(rig.pattern->get_output())->output_wrapper = &counter;
			for (uint32_t tick = 0; tick < 6 * MAX_STEPS * 3; ++tick) {
				ticks = tick;
				rig.sequencer.on_tick(tick);
				assert(counter.total <= 1);
				if (tick % 97 == 0)
					rig.pattern->generate();
				if (tick % 61 == 0)
					rig.pattern->set_steps(1 + (rand() % MAX_STEPS));
			}
			rig.sequencer.release_outputs();
			assert(counter.total == 0);
			assert(counter.most <= 2);
		}
		printf("ok   500 random patterns, regenerated and resized while playing\n");
	}
	{
		Rig rig(16);
		rig.pattern->generate();
		rig.run(0, 96);		// a note may be tied across the loop, so compare the second pass onwards
		const std::string before = rig.run(0, 96);
		rig.pattern->set_locked(true);
		rig.pattern->generate();
		check("generate does nothing while locked", rig.run(0, 96), before);
	}
	{
		// Same id, as when a project is loaded again: the seed decides everything.
		Rig a(16), b(16);
		a.pattern->rng.set_id(1);
		b.pattern->rng.set_id(1);
		const auto play = [](Rig& rig) {
			rig.run(0, 96);		// a note may be tied across the loop
			return rig.run(0, 96);
		};
		a.pattern->reseed(42);
		const std::string first = play(a);
		a.pattern->generate();
		const std::string second = play(a);
		assert(first != second);

		b.pattern->reseed(42);
		for (int i = 0; i < 10; ++i) random(0, 100);		// someone else using the global source
		check("same seed, same first pattern", play(b), first);
		b.pattern->generate();
		check("same seed, same second pattern", play(b), second);
		b.pattern->reseed(42);
		check("restart goes back to the first", play(b), first);

		b.pattern->reseed(43);
		assert(play(b) != first);
		b.pattern->rng.set_id(2);
		b.pattern->reseed(42);
		assert(play(b) != first);
		printf("ok   another seed or id gives another pattern\n");

		a.pattern->reseed(42);
		a.pattern->rng.load_seed(99);
		check("loading a seed keeps the notes", play(a), first);

		a.pattern->set_locked(true);
		a.pattern->reseed(43);
		check("reseeding while locked keeps the notes", play(a), first);
		a.pattern->set_locked(false);
		a.pattern->reseed(42);
		a.pattern->generator.accent = 0;
		a.pattern->reseed(42);
		std::string no_accents = play(a), expected = first;
		for (size_t at; (at = expected.find("/127")) != std::string::npos; )
			expected.replace(at, 4, "/70");
		check("changing the accent chance changes only accents", no_accents, expected);
	}
	return 0;
}
