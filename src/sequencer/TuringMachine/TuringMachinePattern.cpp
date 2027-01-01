#include "sequencer/TuringMachine/TuringMachinePattern.h"

#include "outputs/base_outputs.h"

void TuringMachinePattern::trigger_on_for_step(int step) {
    this->triggered_on_step = step;
    this->triggered_on_tick = ticks;
    this->current_duration = this->get_tick_duration();

    int8_t note_to_play = this->events[step%get_effective_steps()].note;

    if (is_valid_note(note_to_play)) {
        this->current_note_number = note_to_play;

        if (this->output!=nullptr) {
            //Serial.printf("TuringMachinePattern: triggering on for step %i\twith note %i\t (%s)\n", step % get_effective_steps(), this->events[step%get_effective_steps()].note, get_note_name_c(this->events[step%get_effective_steps()].note));
            this->output->receive_event(1,0,note_to_play,this->get_velocity());
            this->output->process();
            note_held = true;

            //this->last_note_number = this->events[step%get_effective_steps()].note;
        }
    }
}
void TuringMachinePattern::trigger_off_for_step(int step) {
    this->triggered_on_step = -1;
    this->triggered_on_tick = -1;
    if (this->output!=nullptr) {
        //Serial.printf("TuringMachinePattern: triggering off for step %i\twith note %i\t (%s)\n", step % get_effective_steps(), this->current_note_number, get_note_name_c(this->current_note_number));
        this->output->receive_event(0,1,this->current_note_number,this->get_velocity());
        this->output->process();
        note_held = false;
    }
};

#if defined(ENABLE_SCREEN) 
    #include "menu.h"
    #include "mymenu_items/ParameterMenuItems_lowmemory.h"
    #include "mymenu/menuitems_sequencer.h"
    #include "mymenu/menuitems_outputselectorcontrol.h"
    #include "mymenu/menuitems_seed.h"
    // #include "mymenu/menuitems_pattern_euclidian.h"

    #ifdef ENABLE_SCALES
        #include "mymenu/menuitems_scale.h"
    #endif

    void TuringMachinePattern::create_menu_items(Menu *menu, int pattern_index, BaseSequencer *target_sequencer, int combine_setting, const char *group_name) {
        char label[MENU_C_MAX];
        snprintf(label, MENU_C_MAX, "TM %i", pattern_index + SEQLIB_FIRST_PATTERN_NUMBER);
        menu->add_page(label, this->get_colour(), false, group_name);

        menu->add(new PatternDisplay(label, this, false, false));

        OutputSelectorControl<TuringMachinePattern> *selector = new OutputSelectorControl<TuringMachinePattern>(
            "Output",
            this,
            &TuringMachinePattern::set_output,
            &TuringMachinePattern::get_output,
            this->available_outputs,
            this->output
        );
        selector->flags.go_back_on_select = true;
        SubMenuItemBar *output_bar = new SubMenuItemBar("Output", true, false);
        output_bar->add(selector);
        menu->add(output_bar);

        SubMenuItemBar *pattern_bar = new SubMenuItemBar("Pattern settings", true, false);

        pattern_bar->add(new LambdaToggleControl(
            "Lock pattern",
            [=](bool value) { this->set_locked(value); },
            [=]() -> bool { return this->is_locked(); }
        ));

        pattern_bar->add(new LambdaNumberControl<int8_t> ("Steps",
            [=](int8_t v) -> void { this->set_steps(v); },
            [=]() -> int8_t { return this->get_steps(); },
            nullptr, 1, TIME_SIG_MAX_STEPS_PER_BAR, true, true
        ));

        #if defined(ENABLE_SHUFFLE) && NUMBER_SHUFFLE_PATTERNS > 1
            pattern_bar->add(new LambdaNumberControl<int8_t> (
                "Shuffle #", 
                [=](int8_t track) -> void { this->set_shuffle_track(track); }, 
                [=]() -> int8_t { return this->get_shuffle_track(); },
                nullptr, 0, shuffle_pattern_wrapper.getCount()-1, true, true
            ));
        #endif

        menu->add(pattern_bar);

        menu->add(create_seed_controls(this));

        #ifdef ENABLE_PARAMETERS
            // add parameter modulation controls -- we can choose to combine these on the same page as the main pattern controls, or put them on a separate page with a link from the main one
            if (combine_setting & COMBINE_PATTERN_MODULATION_WITH_PATTERN) { //COMBINE_MODULATION_WITH_MAIN) {
                if (combine_setting & COMBINE_PATTERN_INCLUDE_SEPARATOR) {
                    menu->add(new SeparatorMenuItem("Modulation"));
                }
            } else {
                snprintf(label, MENU_C_MAX, "%s%i mod", this->get_parameter_label_prefix(), pattern_index + SEQLIB_FIRST_PATTERN_NUMBER);
                menu->add_page(label, this->get_colour(), false, group_name);
            }
            ParameterList *parameters = this->getParameters(pattern_index);
            create_low_memory_parameter_controls(label, parameters, this->get_colour());
        #endif
    }

#endif

#if defined(ENABLE_PARAMETERS)

    #include "ParameterManager.h"
    #include "parameters/ProxyParameter.h"

    ParameterList *TuringMachinePattern::getParameters(unsigned int i) {
        if (parameters!=nullptr)
            return parameters;

        SimplePattern::getParameters(i);

        parameters->add(
            new ProxyParameter<float>(
                this->make_parameter_label("probability", i),
                &this->probability,
                &this->effective_probability,
                0.0f, 
                1.0f
            ));

        parameters->add(
            new ProxyParameter<uint8_t>(
                this->make_parameter_label("steps", i), 
                &this->steps,
                &this->effective_steps,
                1, 
                MAX_STEPS       // the size of the events and mutation_locks arrays
            ));

        parameters->add(
            new ProxyParameter<int>(
                this->make_parameter_label("duration", i), 
                &this->default_duration,
                &this->effective_duration,
                1, 
                PPQN    // /4
            ));

        parameters->add(
            new ProxyParameter<int>(
                this->make_parameter_label("mutlock amt", i),
                &this->mutation_lock_count,
                &this->mutation_lock_count,
                1,
                8
            ));
        parameters->add(
            new ProxyParameter<bool>(
                this->make_parameter_label("mutlock on", i),
                &this->mutation_lock_active,
                &this->mutation_lock_active,
                false,
                true
            ));

        parameter_manager->addParameters(parameters);

        return parameters;
    }
#endif