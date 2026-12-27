//#include "Config.h"

#include "shared_debug.h"
#include "sequencer/Base/Patterns.h"
#include "outputs/base_outputs.h"

BaseOutput* BasePattern::find_output_by_name(const char* output_name) const {
    if (available_outputs)
        for (auto* candidate : *available_outputs)
            if (candidate->matches_label(output_name)) return candidate;
    return nullptr;
}

void BasePattern::set_output_by_name(const char *output_name) {
    if (auto* selected = find_output_by_name(output_name)) set_output(selected);
}

const char *BasePattern::get_output_label() {        
    if (this->output!=nullptr)
        return this->output->label;
    return "None";
}


void SimplePattern::set_output(BaseOutput *output) {
    BaseOutput *previous_output = this->output;
    const bool release_previous = this->note_held && previous_output != nullptr && previous_output != output;

    // The clock interrupt may start a note at any point here, so forget the held note first.
    if (release_previous) {
        this->note_held = false;
        this->sliding = false;
    }
    BasePattern::set_output(output);
    if (release_previous)
        previous_output->stop();
}

bool SimplePattern::should_slide_from_step(int step) {
    return this->output != nullptr && this->output->is_legato();
}

void SimplePattern::process_step(int step) {
    if (this->query_note_on_for_step(step)) {
        if (this->debug)
            Debug_printf("\tprocess_step: %s doing trigger_on_for_step for step %u! (ticks=%6u, note_held=%i)\n", this->get_output_label(), step%STEPS_PER_BAR, ticks, this->note_held);
        if (this->note_held && this->sliding && this->output != nullptr)
            this->output->slide_next_note();
        if (!this->note_held || this->sliding) {
            this->trigger_on_for_step(step);
            this->hold_until_next_note_if_sliding(step);
        }
    }
    //if (debug) Serial.println();
    //debug = false;
}

void SimplePattern::trigger_on_for_step(int step) {
    this->triggered_on_step = step;
    this->triggered_on_tick = ticks;
    if (this->debug)
        Debug_printf("SimplePattern::trigger_on_for_step: output=%s, step=%i, ticks=%6u, previous_duration=%i\n", this->get_output_label(), step, ticks, this->current_duration);
    this->current_duration = this->get_tick_duration();
    #ifdef ENABLE_SHUFFLE
        if (this->is_shuffled()) {
            const int effective_steps = this->get_effective_steps();
            for (int steps_to_next_onset = 1; steps_to_next_onset <= effective_steps; steps_to_next_onset++) {
                if (!this->query_note_on_for_step(step + steps_to_next_onset))
                    continue;

                const int32_t output_ppqn = (int32_t)uClock.getOutputPPQN();
                const int32_t output_ticks_per_step = output_ppqn / STEPS_PER_BEAT;
                const int32_t current_offset = uClock.getShuffleOffset(step, this->get_shuffle_track());
                const int32_t next_offset = uClock.getShuffleOffset(
                    step + steps_to_next_onset, this->get_shuffle_track());
                const int32_t next_onset_ticks =
                    steps_to_next_onset * output_ticks_per_step + next_offset - current_offset;
                const int32_t ticks_before_next_onset = (next_onset_ticks * PPQN) / output_ppqn;
                const int16_t maximum_duration = max((int32_t)1, ticks_before_next_onset - 1);
                this->current_duration = min(this->current_duration, maximum_duration);
                break;
            }
        }
    #endif
    if (this->debug)
        Debug_printf("SimplePattern::trigger_on_for_step: current_duration=%i\n", this->current_duration);

    if (this->output!=nullptr) {
        this->output->receive_event(1,0,-1,this->get_velocity());
        this->output->process();
        note_held = true;
    }
}
void SimplePattern::trigger_off_for_step(int step) {
    this->triggered_on_step = -1;
    this->triggered_on_tick = -1;
    if (this->output!=nullptr) {
        this->output->receive_event(0,1,-1,this->get_velocity());
        this->output->process();
        note_held = false;
    }
};

#ifdef ENABLE_PARAMETERS
    #include "parameters/Parameter.h"

    ParameterList *BasePattern::getParameters(unsigned int i) {
        if (this->parameters==nullptr) {
            this->parameters = new ParameterList();

            // @@TODO: set up the default steps parameter

            // set up the default locked parameter
            this->parameters->add(new LToggleDataParameter<>(
                this->make_parameter_label("locked", i), 
                [=](bool value) -> void { this->set_locked(value); },
                [=]() -> bool { return this->is_locked(); }
            ));
        }
        return this->parameters;
    }
#endif

#ifdef ENABLE_SCREEN
    void BasePattern::create_menu_items(Menu *menu, int pattern_index, BaseSequencer *, int combine_patterns, const char *group_name) {
        // nothing to be done for base pattern case
        //pattern_index += 1;
    }
#endif

/*void SimplePattern::create_menu_items(Menu *menu, int pattern_index) {
    // nothing to be done for simple pattern case
}
*/
