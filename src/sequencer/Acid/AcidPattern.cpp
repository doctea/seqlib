#include "sequencer/Acid/AcidPattern.h"

#include "outputs/base_outputs.h"

AcidPattern::AcidPattern(GenericList<BaseOutput*>* available_outputs) : SimplePattern(available_outputs) {
	this->set_steps(16);
	this->clear();
}

const AcidPattern::PlaySettings& AcidPattern::get_play_settings() {
	if (!this->is_frozen()) {
		this->frozen_values_held = false;
		return this->effective;
	}
	if (!this->frozen_values_held) {
		this->frozen = this->effective;
		this->frozen_values_held = true;
	}
	return this->frozen;
}

void AcidPattern::set_locked(bool v) {
	if (v != this->is_locked())
		this->frozen_values_held = false;
	SimplePattern::set_locked(v);
}

int8_t AcidPattern::get_effective_steps() {
	return constrain(this->get_play_settings().steps, 1, MAX_STEPS);
}

void AcidPattern::set_steps(int8_t steps) {
	this->steps = constrain(steps, 1, MAX_STEPS);
	this->effective.steps = this->steps;
}

int8_t AcidPattern::get_velocity() {
	return this->events[this->playing_step].velocity;
}

void AcidPattern::set_note(uint8_t step, int8_t note, bool accent, bool slide) {
	step %= MAX_STEPS;
	int8_t velocity = NORMAL_VELOCITY;
	if (accent)
		velocity = ACCENT_VELOCITY;
	uint8_t step_flags = 0;
	if (slide)
		step_flags = SLIDE;

	noInterrupts();
	this->events[step].note = note;
	this->events[step].velocity = velocity;
	this->flags[step] = step_flags;
	interrupts();
	this->last_updated_at = millis();
}

void AcidPattern::set_rest(uint8_t step, bool tie) {
	step %= MAX_STEPS;
	uint8_t step_flags = 0;
	if (tie)
		step_flags = TIE;

	noInterrupts();
	this->events[step].velocity = 0;
	this->flags[step] = step_flags;
	interrupts();
	this->last_updated_at = millis();
}

void AcidPattern::clear() {
	for (uint8_t step = 0; step < MAX_STEPS; ++step)
		this->set_rest(step);
}

// Fills every step the pattern can hold, so making it longer afterwards reveals more notes.
void AcidPattern::generate() {
	if (this->is_locked())
		return;

	const int lowest_note = constrain(this->generator.lowest_note, 0, MIDI_MAX_NOTE);
	const int highest_note = constrain(lowest_note + this->generator.range, lowest_note + 1, MIDI_MAX_NOTE + 1);
	const int tone_spacing = 12 / constrain(this->generator.tones, 1, 12);

	// Each step has its own position, so changing one setting leaves the other choices as they were.
	const uint32_t first_position = this->rng.get_position() << 8;
	const auto roll = [&](uint8_t step, RngLane lane, int low, int high) -> int {
		return this->rng.range_at(first_position + step, low, high, lane);
	};
	this->rng.advance();

	bool can_tie = false;		// true when the step before is a note, or a tie
	for (uint8_t step = 0; step < MAX_STEPS; ++step) {
		if (roll(step, LANE_FILL, 0, 100) >= this->generator.fill) {
			const bool tie = can_tie && roll(step, LANE_TIE, 0, 100) < this->generator.tie;
			this->set_rest(step, tie);
			can_tie = tie;
			continue;
		}

		int note = roll(step, LANE_NOTE, lowest_note, highest_note);
		note -= (note % 12) % tone_spacing;		// keep only every nth semitone, counted from C
		const bool accent = roll(step, LANE_ACCENT, 0, 100) < this->generator.accent;
		const bool slide = roll(step, LANE_SLIDE, 0, 100) < this->generator.slide;
		this->set_note(step, note, accent, slide);
		can_tie = true;
	}
}

int8_t AcidPattern::get_transposed_note(uint8_t step) {
	const int note = this->events[step].note + this->get_play_settings().transpose;
	if (note < 0 || note > MIDI_MAX_NOTE)
		return NOTE_OFF;
	return note;
}

uint8_t AcidPattern::count_tied_steps(uint8_t step) {
	const uint8_t length = this->get_effective_steps();
	uint8_t count = 0;
	for (uint8_t distance = 1; distance < length; ++distance) {
		const uint8_t next = (step + distance) % length;
		if (this->is_note(next) || !this->is_tie(next))
			break;
		++count;
	}
	return count;
}

bool AcidPattern::should_slide_from_step(int step) {
	if (SimplePattern::should_slide_from_step(step))
		return true;
	const int length = this->get_effective_steps();
	// a pattern's only note has nothing to slide to
	return this->is_slide(step % length)
		&& this->get_steps_to_next_note(step) < length;
}

// A full-step gate is still held when the next note is due. If it isn't sliding it ends here, or
// SimplePattern would skip the new note.
void AcidPattern::process_step(int step) {
	if (
		this->note_held
		&& !this->sliding
		&& this->query_note_on_for_step(step)
	)
		this->trigger_off_for_step(step);
	SimplePattern::process_step(step);
}

void AcidPattern::trigger_on_for_step(int step) {
	const uint8_t local_step = step % this->get_effective_steps();
	const int8_t note = this->get_transposed_note(local_step);
	if (this->output == nullptr || !is_valid_note(note))
		return;

	this->playing_step = local_step;
	this->triggered_on_step = step;
	this->triggered_on_tick = ticks;
	const int gate_ticks = constrain(this->get_play_settings().gate, 1, TICKS_PER_STEP);
	this->current_duration = gate_ticks + (this->count_tied_steps(local_step) * TICKS_PER_STEP);

	this->output->receive_event(1, 0, note, this->get_velocity());
	this->output->process();
	this->note_held = true;
}

#ifdef ENABLE_STORAGE
	void AcidPattern::recalculate_after_load() {
		this->set_steps(this->steps);
		this->effective.gate = this->gate;
		this->effective.transpose = this->transpose;
		this->last_updated_at = millis();
	}

	void AcidPattern::add_saveable_settings(int pattern_index) {
		SimplePattern::add_saveable_settings(pattern_index);

		const sl_scope_t scope = SL_SCOPE_SCENE | SL_SCOPE_CLIP;
		register_setting(new VarSetting<int8_t>("gate", "AcidPattern", &this->gate), scope);
		register_setting(new VarSetting<int8_t>("transpose", "AcidPattern", &this->transpose), scope);
		register_setting(new VarSetting<uint8_t>("gen_fill", "AcidPattern", &this->generator.fill), scope);
		register_setting(new VarSetting<uint8_t>("gen_accent", "AcidPattern", &this->generator.accent), scope);
		register_setting(new VarSetting<uint8_t>("gen_slide", "AcidPattern", &this->generator.slide), scope);
		register_setting(new VarSetting<uint8_t>("gen_tie", "AcidPattern", &this->generator.tie), scope);
		register_setting(new VarSetting<uint8_t>("gen_tones", "AcidPattern", &this->generator.tones), scope);
		register_setting(new VarSetting<uint8_t>("gen_lowest", "AcidPattern", &this->generator.lowest_note), scope);
		register_setting(new VarSetting<uint8_t>("gen_range", "AcidPattern", &this->generator.range), scope);

		register_setting(new LSaveableSetting<uint32_t>(
			"Seed",
			"AcidPattern",
			nullptr,
			[=](uint32_t value) -> void { this->rng.load_seed(value); },
			[=]() -> uint32_t { return this->rng.get_seed(); }
		), scope);

		register_setting(new SaveableMIDINoteArraySetting("events", "AcidPattern", this->events, MAX_STEPS), scope);
		register_setting(new SaveableByteArraySetting<uint8_t>("flags", "AcidPattern", this->flags, MAX_STEPS), scope);
	}
#endif

#ifdef ENABLE_SCREEN
	#include "menu.h"
	#include "submenuitem_bar.h"
	#include "menuitems_lambda.h"
	#include "mymenu_items/ParameterMenuItems_lowmemory.h"
	#include "mymenu/menuitems_sequencer.h"
	#include "mymenu/menuitems_outputselectorcontrol.h"
	#include "mymenu/menuitems_seed.h"

	static LambdaNumberControl<uint8_t>* make_generator_control(
		const char* label,
		uint8_t* target,
		uint8_t minimum,
		uint8_t maximum
	) {
		return new LambdaNumberControl<uint8_t>(
			label,
			[=](uint8_t value) -> void { *target = value; },
			[=]() -> uint8_t { return *target; },
			nullptr,
			minimum,
			maximum,
			true,
			true
		);
	}

	void AcidPattern::create_menu_items(
		Menu* menu,
		int pattern_index,
		BaseSequencer* target_sequencer,
		int combine_pages,
		const char* group_name
	) {
		char label[MENU_C_MAX];
		snprintf(label, MENU_C_MAX, "Acid %i", pattern_index + SEQLIB_FIRST_PATTERN_NUMBER);
		menu->add_page(label, this->get_colour(), false, group_name);

		menu->add(new PatternDisplay(label, this, false, false));

		OutputSelectorControl<AcidPattern>* selector = new OutputSelectorControl<AcidPattern>(
			"Output",
			this,
			&AcidPattern::set_output,
			&AcidPattern::get_output,
			this->available_outputs,
			this->output
		);
		selector->flags.go_back_on_select = true;
		SubMenuItemBar* output_bar = new SubMenuItemBar("Output", true, false);
		output_bar->add(selector);
		menu->add(output_bar);

		SubMenuItemBar* pattern_bar = new SubMenuItemBar("Pattern settings", true, false);
		pattern_bar->add(new LambdaActionItem(
			"Generate",
			[=]() -> void { this->generate(); }
		));
		pattern_bar->add(new LambdaToggleControl(
			"Lock pattern",
			[=](bool value) -> void { this->set_locked(value); },
			[=]() -> bool { return this->is_locked(); }
		));
		#if defined(ENABLE_SHUFFLE) && NUMBER_SHUFFLE_PATTERNS > 1
			pattern_bar->add(new LambdaNumberControl<int8_t>(
				"Shuffle #",
				[=](int8_t track) -> void { this->set_shuffle_track(track); },
				[=]() -> int8_t { return this->get_shuffle_track(); },
				nullptr,
				0,
				shuffle_pattern_wrapper.getCount() - 1,
				true,
				true
			));
		#endif
		menu->add(pattern_bar);

		// Generate moves on to the seed's next pattern; Restart goes back to its first
		menu->add(create_seed_controls(this));

		// used the next time a pattern is generated
		SubMenuItemBar* chance_bar = new SubMenuItemBar("Generator chances", true, false);
		chance_bar->add(make_generator_control("Fill %", &this->generator.fill, 0, 100));
		chance_bar->add(make_generator_control("Accent %", &this->generator.accent, 0, 100));
		chance_bar->add(make_generator_control("Slide %", &this->generator.slide, 0, 100));
		chance_bar->add(make_generator_control("Tie %", &this->generator.tie, 0, 100));
		menu->add(chance_bar);

		SubMenuItemBar* note_bar = new SubMenuItemBar("Generator notes", true, false);
		note_bar->add(make_generator_control("Tones", &this->generator.tones, 1, 12));
		note_bar->add(make_generator_control("Lowest", &this->generator.lowest_note, 0, MIDI_MAX_NOTE));
		note_bar->add(make_generator_control("Range", &this->generator.range, 1, 60));
		menu->add(note_bar);

		#ifdef ENABLE_PARAMETERS
			create_low_memory_parameter_controls(
				label,
				this->getParameters(pattern_index),
				this->get_colour()
			);
		#endif
	}
#endif

#ifdef ENABLE_PARAMETERS
	#include "ParameterManager.h"
	#include "parameters/ProxyParameter.h"

	ParameterList* AcidPattern::getParameters(unsigned int i) {
		if (this->parameters != nullptr)
			return this->parameters;

		SimplePattern::getParameters(i);

		this->parameters->add(new ProxyParameter<uint8_t>(
			this->make_parameter_label("steps", i),
			&this->steps,
			&this->effective.steps,
			1,
			MAX_STEPS
		));
		this->parameters->add(new ProxyParameter<int8_t>(
			this->make_parameter_label("gate", i),
			&this->gate,
			&this->effective.gate,
			1,
			TICKS_PER_STEP
		));
		this->parameters->add(new ProxyParameter<int8_t>(
			this->make_parameter_label("transpose", i),
			&this->transpose,
			&this->effective.transpose,
			-24,
			24
		));

		parameter_manager->addParameters(this->parameters);
		return this->parameters;
	}
#endif
