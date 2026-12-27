// Runs the real SimplePattern, SimpleSequencer and MIDINoteOutput, tick by tick (6 ticks to a step),
// and checks the notes that come out with legato off and on.
#include "host_recorder.h"
#include "sequencer/Base/Patterns.h"
#include "sequencer/Base/Sequencer.h"

// Picks its own pitches, as FlexiArp does: 40, 41, 40, 41...
class AlternatingOutput : public MIDINoteOutput {
public:
	int played = 0;
	int notes_in_turn = 2;
	bool can_do_legato = true;
	using MIDINoteOutput::MIDINoteOutput;
	int8_t get_note_to_play() override {
		return 40 + (played++ % notes_in_turn);
	}
	bool supports_legato() const override {
		return can_do_legato;
	}
};

class TestPattern : public SimplePattern {
public:
	int slide_step = -1;
	int length = 4;
	using SimplePattern::SimplePattern;
	int8_t get_effective_steps() override { return length; }
	int8_t get_tick_duration() override { return 3; }
	int8_t get_velocity() override { return 100; }
	bool should_slide_from_step(int step) override {
		return SimplePattern::should_slide_from_step(step)
			|| step % length == slide_step;
	}
};

struct Rig {
	Recorder recorder;
	GenericList<BaseOutput*> outputs;
	SimpleSequencer sequencer{&outputs};
	AlternatingOutput* output = new AlternatingOutput("notes", &recorder);
	TestPattern* pattern;

	Rig() {
		output->set_octave(0);
		outputs.add(output);
		pattern = new TestPattern(&outputs);
		pattern->set_output(output);
		sequencer.add_pattern(pattern);
	}
	void add_note(int step) {
		pattern->set_event_for_tick(step * TICKS_PER_STEP);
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
		Rig rig;
		rig.add_note(0);
		rig.add_note(1);
		check("legato off: nothing changes", rig.run(0, 24), "0+40/100 3-40 6+41/100 9-41 ");
	}
	{
		Rig rig;
		rig.add_note(0);
		rig.add_note(1);
		rig.output->set_legato(true);
		check("legato output: each note runs into the next", rig.run(0, 31), "0+40/100 6+41/100 6-40 24+40/100 24-41 30+41/100 30-40 ");
	}
	{
		Rig rig;
		rig.add_note(0);
		rig.output->set_legato(true);
		check("legato output: a pattern's only note runs into itself", rig.run(0, 25), "0+40/100 24+41/100 24-40 ");
	}
	{
		Rig rig;
		rig.add_note(0);
		rig.output->notes_in_turn = 1;
		rig.output->set_legato(true);
		check("legato output: a repeated pitch is one long note", rig.run(0, 60), "0+40/100 ");
	}
	{
		Rig rig;
		rig.add_note(0);
		rig.add_note(2);
		rig.add_note(3);
		rig.pattern->slide_step = 0;
		check("one step slides, the rest don't", rig.run(0, 24), "0+40/100 12+41/100 12-40 15-41 18+40/100 21-40 ");
	}
	{
		Rig rig;
		rig.add_note(0);
		rig.add_note(1);
		rig.pattern->slide_step = 0;
		rig.output->can_do_legato = false;
		check("slide on an output without legato: full length, then retrigger", rig.run(0, 24), "0+40/100 6-40 6+41/100 9-41 ");
	}
	{
		Rig rig;
		rig.add_note(0);
		rig.add_note(3);
		rig.output->set_legato(true);
		rig.run(0, 5);
		rig.pattern->unset_event_for_tick(3 * TICKS_PER_STEP);
		rig.pattern->unset_event_for_tick(0);
		check("the next note never comes: the held one still ends", rig.run(5, 60), "23-40 ");
	}
	{
		Rig rig;
		rig.add_note(0);
		rig.output->set_legato(true);
		rig.run(0, 5);
		rig.recorder.log.clear();
		rig.output->set_enabled(false);
		check("switching the output off ends its note", rig.recorder.log, "4-40 ");
	}
	{
		Rig rig;
		rig.add_note(0);
		rig.output->set_legato(true);
		rig.run(0, 5);
		rig.recorder.log.clear();
		rig.sequencer.release_outputs();
		check("stopping the sequencer ends the note", rig.recorder.log, "4-40 ");
	}
	{
		Rig rig;
		rig.output->receive_event(1, 0, 0, 100);
		rig.output->process();
		rig.recorder.log.clear();
		rig.output->set_quantise(true);
		rig.output->requantise_held_note();
		check("key change, legato off: old note ends first", rig.recorder.log, "4-40 4+41/100 ");
		rig.output->set_legato(true);
		rig.recorder.log.clear();
		rig.output->requantise_held_note();
		check("key change, legato on: gate stays open", rig.recorder.log, "4+40/100 4-41 ");
	}
	{
		Rig rig;
		AlternatingOutput other("other", &rig.recorder);
		other.set_octave(0);
		rig.add_note(0);
		rig.output->set_legato(true);
		rig.run(0, 5);
		rig.recorder.log.clear();
		rig.pattern->set_output(rig.output);
		check("choosing the same output again changes nothing", rig.recorder.log, "");
		rig.pattern->set_output(&other);
		check("changing output ends the note on the old one", rig.recorder.log, "4-40 ");
		check("the new output then plays normally", rig.run(5, 60), "24+40/100 27-40 48+41/100 51-41 ");
	}
	{
		Rig rig;
		rig.add_note(0);
		rig.output->set_legato(true);
		rig.run(0, 5);
		rig.recorder.log.clear();
		rig.output->set_channel(1);
		check("choosing the same channel again changes nothing", rig.recorder.log, "");
		rig.output->set_channel(2);
		check("changing channel ends the held note", rig.recorder.log, "4-40 ");
	}
	return 0;
}
