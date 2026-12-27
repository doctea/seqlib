#include "shared_debug.h"
#include <Arduino.h>
//#include "Config.h"

#include <LinkedList.h>
#include "sequencer/Euclidian.h"

#include "outputs/base_outputs.h"

#ifdef ENABLE_EUCLIDIAN

    #ifdef ENABLE_SCREEN
        // need to be able to use CombinePageOption mask 
        using namespace Euclidian;

        namespace Euclidian {
            // helpful debug function to decode the combine page option bitmask into human-readable form
            void decode_combine_page_option(CombinePageOption option) {
                Serial_printf("combine page option bitmask: %i\n", option);
                if (option & COMBINE_CIRCLE_WITH_GRID) Serial_println("- combining circle with grid");
                if (option & COMBINE_LOCKS_WITH_CIRCLE) Serial_println("- combining locks with circle");
                if (option & COMBINE_MUTATION_WITH_LOCKS) Serial_println("- combining mutation with locks");
                if (option & COMBINE_MODULATION_WITH_MUTATION) Serial_println("- combining modulation with mutation");
                if (option & COMBINE_PATTERN_MODULATION_WITH_PATTERN) Serial_println("- combining pattern modulation with pattern");
                if (option & COMBINE_PATTERN_INCLUDE_SEPARATOR) Serial_println("- combining pattern include separator");
                if (option & COMBINE_ANOTHER_OPTION) Serial_println("- combining another option");
            }
        }
    #endif

    arguments_t initial_arguments[] = {
        //associated_label, steps, pulses, rotation, duration
        { "Kick",       LEN,    4, 1,   DEFAULT_DURATION }, //, TRIGGER_KICK },// get_trigger_for_pitch(GM_NOTE_ELECTRIC_BASS_DRUM) },    // kick
        { "Stick",      LEN,    5, 1,   DEFAULT_DURATION }, //, TRIGGER_SIDESTICK }, //get_trigger_for_pitch(GM_NOTE_SIDE_STICK) },    // stick
        { "Clap",       LEN,    2, 5,   DEFAULT_DURATION }, //, TRIGGER_CLAP }, //get_trigger_for_pitch(GM_NOTE_HAND_CLAP) },    // clap
        { "Snare",      LEN,    3, 5,   DEFAULT_DURATION }, //, TRIGGER_SNARE }, //get_trigger_for_pitch(GM_NOTE_ELECTRIC_SNARE) },   // snare
        { "Cymbal 1",   LEN*2,  1, 1,   DEFAULT_DURATION }, //, TRIGGER_CRASH_1 }, //get_trigger_for_pitch(GM_NOTE_CRASH_CYMBAL_1) },    // crash 1
        { "Tamb",       LEN,    7, 1,   DEFAULT_DURATION }, //, TRIGGER_TAMB }, //get_trigger_for_pitch(GM_NOTE_TAMBOURINE) },    // tamb
        { "HiTom",      LEN,    9, 1,   DEFAULT_DURATION }, //, TRIGGER_HITOM }, //get_trigger_for_pitch(GM_NOTE_HIGH_TOM) },    // hi tom!
        { "LoTom",      LEN/4,  2, 3,   DEFAULT_DURATION }, //, TRIGGER_LOTOM }, //get_trigger_for_pitch(GM_NOTE_LOW_TOM) },    // low tom
        { "PHH",        LEN/2,  2, 3,   DEFAULT_DURATION }, //, TRIGGER_PEDALHAT }, //get_trigger_for_pitch(GM_NOTE_PEDAL_HI_HAT) },    // pedal hat
        { "OHH",        LEN,    4, 3,   DEFAULT_DURATION }, //, TRIGGER_OPENHAT }, //get_trigger_for_pitch(GM_NOTE_OPEN_HI_HAT) },    // open hat
        { "CHH",        LEN,   16, 1,   DEFAULT_DURATION }, //, TRIGGER_CLOSEDHAT }, //get_trigger_for_pitch(GM_NOTE_CLOSED_HI_HAT) }, //DEFAULT_DURATION },   // closed hat
        { "Cymbal 2",   LEN*2,  1, 1,   DEFAULT_DURATION_ENVELOPES }, //, TRIGGER_CRASH_2 }, //get_trigger_for_pitch(GM_NOTE_CRASH_CYMBAL_2) },   // crash 2
        { "Splash",     LEN*2,  1, 5,   DEFAULT_DURATION_ENVELOPES }, //, TRIGGER_SPLASH }, //get_trigger_for_pitch(GM_NOTE_SPLASH_CYMBAL) },   // splash
        { "Vibra",      LEN*2,  1, 9,   DEFAULT_DURATION_ENVELOPES }, //, TRIGGER_VIBRA }, //get_trigger_for_pitch(GM_NOTE_VIBRA_SLAP) },    // vibra
        { "Ride Bell",  LEN*2,  1, 13,  DEFAULT_DURATION_ENVELOPES }, //, TRIGGER_RIDE_BELL }, //get_trigger_for_pitch(GM_NOTE_RIDE_BELL) },   // bell
        { "Ride Cymbal",LEN*2,  5, 13,  DEFAULT_DURATION_ENVELOPES }, //, TRIGGER_RIDE_CYM }, //get_trigger_for_pitch(GM_NOTE_RIDE_CYMBAL_1) },   // cymbal
        { "Bass",       LEN,    4, 3,   2 }, //, PATTERN_BASS, 6 },  // bass (neutron) offbeat with 6ie of 6
        { "Misc8",      LEN,    4, 3,   1 }, //, PATTERN_MELODY }, //NUM_TRIGGERS+NUM_ENVELOPES },  // melody as above
        { "Misc9",      LEN,    4, 1,   4 }, //, PATTERN_PAD_ROOT }, // root pad
        { "Misc1",      LEN,    4, 5,   4 } //,   PATTERN_PAD_PITCH); // root pad
    };

    const int num_initial_arguments = sizeof(initial_arguments)/sizeof(arguments_t);

    void EuclidianSequencer::initialise_patterns() {
        if (this->debug) Serial_printf("initialise_patterns() for %i patterns\n", this->get_number_patterns());
        for (uint_fast8_t i = 0 ; i < this->get_number_patterns() ; i++) {
            // assign appropriate default arguments to each pattern based on their labels in the initial_arguments array

            if (this->debug) Serial_printf("initialise_patterns for pattern[% 2i/% 2i]...\n", i+1, this->get_number_patterns());

            if (this->get_pattern(i)==nullptr) {
                if (this->debug) {
                    Serial_printf("\tWARNING: initialise_patterns for pattern[% 2i]: null pattern!\n", i);
                    Serial_flush();
                }
                continue;
            }
            BaseOutput *output = this->get_pattern(i)->get_output();
            if (output == nullptr) {
                Serial_printf("\tWARNING: initialise_patterns for pattern[% 2i]: no output assigned to pattern\n", i);
                Serial_flush();
                continue;
            }

            bool found_assignment = false;
            for (int args = 0 ; args < num_initial_arguments ; args++) {
                if (output->matches_label(initial_arguments[args].associated_label)) {
                    if (this->debug) {
                        Serial_printf("\tinitialise_patterns for pattern[% 2i]: found initial_arguments[% 2i] with label '%s' matched output label '%s'\n", i, args, initial_arguments[args].associated_label, output->label);
                        Serial_flush();
                    }
                    ((EuclidianPattern*)this->get_pattern(i))->set_default_arguments(&initial_arguments[args]);
                    found_assignment = true;
                    break;
                }
            }

            if (!found_assignment) {
                Serial_printf("WARNING: initialise_patterns for pattern[% 2i]: no matching label found in initial_arguments[]\n", i);
                // todo: maybe we should assign the corresponding default arguments to the pattern here?
                ((EuclidianPattern*)this->get_pattern(i))->set_default_arguments();
            }

            if (this->debug) Serial_flush();
            
            //this->patterns[i]->set_default_arguments(&initial_arguments[i]);  // original straight 1-to-1 assignment
        }

        if (this->debug) { 
            Serial_printf("Exiting initialise_patterns() for %i patterns\n", this->get_number_patterns());
            Serial_flush();
        }
    }
#endif

#if defined(ENABLE_PARAMETERS)
    #include "parameters/Parameter.h"
    #include "parameters/ProxyParameter.h"
    #include "ParameterManager.h"

    ParameterList *EuclidianSequencer::getParameters() {
        if (this->seq_parameters != nullptr)
            return this->seq_parameters;

        this->seq_parameters = new ParameterList();
        ParameterList *parameters = this->seq_parameters;

        // multiple global density parameters
        for (int i = 0  ; i < NUM_GLOBAL_DENSITY_GROUPS ; i++) {
            char label[32];
            snprintf(label, sizeof(label), "Global density %i", i);
            parameters->add(new ProxyParameter<float>(
                label,
                &this->instance_density[i],
                &this->effective_instance_density[i],
                MINIMUM_DENSITY,
                MAXIMUM_DENSITY
            ));
            // parameters->add(new LDataParameter<float>(
            //     (String("Global density ") + String(i)).c_str(),
            //     [=] (float v) { all_global_density[i] = v; },
            //     [=] () -> float { return all_global_density[i]; },                
            //     MINIMUM_DENSITY,
            //     MAXIMUM_DENSITY
            // ));
        }

        // scales all density groups together, keeping their proportions: centre = as set, left = x0, right = x1.5
        parameters->add(new ProxyParameter<float>(
            "Master density",
            &this->master_density,
            &this->effective_master_density,
            0.0f,
            1.0f
        ));

        parameters->add(new ProxyParameter<uint_fast8_t>(
            "Mutation amount",
            &this->mutation_count,
            &this->effective_mutation_count,
            MINIMUM_MUTATION_COUNT,
            MAXIMUM_MUTATION_COUNT
        ));

        for (unsigned int i = 0 ; i < this->get_number_patterns() ; i++) {
            EuclidianPattern *pattern = (EuclidianPattern *)this->get_pattern(i);
            //LinkedList<FloatParameter*> *pattern_parameters = 
            pattern->getParameters(i);
            //parameter_manager->addParameters(parameters);
            /*for (int i = 0 ; i < pattern_parameters->size() ; i++) {
                parameters->add(pattern_parameters->get(i));
            }*/
        }

        parameter_manager->addParameters(parameters);

        return parameters;
    }
#endif


#ifndef MENU_C_MAX
    #define MENU_C_MAX 32
#endif

#if defined(ENABLE_PARAMETERS)
    //#include "mymenu.h"
    //#include "mymenu/menuitems_pattern_euclidian.h"

    ParameterList *EuclidianPattern::getParameters(unsigned int i) {
        if (parameters!=nullptr)
            return parameters;

        BasePattern::getParameters(i);

        #ifndef SEQLIB_DISABLE_PATTERN_EUCLIDIAN_PARAMETERS
            parameters->add(
                new ProxyParameter<int_fast8_t>(
                    this->make_parameter_label("steps", i), 
                    &this->arguments.steps,
                    &this->used_arguments.steps,
                    1, 
                    this->maximum_steps
                ));

            parameters->add(
                new ProxyParameter<int_fast8_t>(
                    this->make_parameter_label("pulses", i),
                    &this->arguments.pulses,
                    &this->used_arguments.pulses,
                    0,
                    this->maximum_steps
                )
            );

            parameters->add(
                new ProxyParameter<int_fast8_t>(
                    this->make_parameter_label("rotation", i),
                    &this->arguments.rotation,
                    &this->used_arguments.rotation,
                    1,
                    this->maximum_steps
                )
            );

            parameters->add(
                new ProxyParameter<int_fast8_t>(
                    this->make_parameter_label("duration", i),
                    &this->arguments.duration,
                    &this->used_arguments.duration,
                    1,
                    PPQN * 4
                )
            );
        #endif

        parameter_manager->addParameters(parameters);

        return parameters;
    }

    #if defined(ENABLE_SCREEN) 
        #include "menu.h"
        #include "mymenu_items/ParameterMenuItems_lowmemory.h"
        #include "mymenu/menuitems_pattern_euclidian.h"

        void EuclidianPattern::create_menu_items(Menu *menu, int pattern_index, BaseSequencer *target_sequencer, int combine_setting, const char *group_name) {
            char label[MENU_C_MAX];
            snprintf(label, MENU_C_MAX, "%s%i", target_sequencer->get_default_pattern_label_prefix(), pattern_index + SEQLIB_FIRST_PATTERN_NUMBER);
            menu->add_page(label, this->get_colour(), false, group_name);

            EuclidianPatternControl *epc = new EuclidianPatternControl(label, this, target_sequencer);
            menu->add(epc);

            if (combine_setting & COMBINE_PATTERN_MODULATION_WITH_PATTERN) {
                if (combine_setting & COMBINE_PATTERN_INCLUDE_SEPARATOR) {
                    menu->add(new SeparatorMenuItem("Modulation"));
                }
            } else {
                snprintf(label, MENU_C_MAX, "%s%i mod", target_sequencer->get_default_pattern_label_prefix(), pattern_index + SEQLIB_FIRST_PATTERN_NUMBER);
                menu->add_page(label, this->get_colour(), false, group_name);
            }

            ParameterList *parameters = this->getParameters(pattern_index);
            
            create_low_memory_parameter_controls(label, parameters, this->get_colour());

            #ifdef SIMPLE_SELECTOR
                OutputSelectorControl<EuclidianPattern> *selector = new OutputSelectorControl<EuclidianPattern>(
                    "Output",
                    this,
                    &EuclidianPattern::set_output,
                    &EuclidianPattern::get_output,
                    this->available_outputs,
                    this->output
                );
                selector->flags.go_back_on_select = true;
                menu->add(selector);
            #endif
        }

        #include "mymenu.h"
        #include "submenuitem_bar.h"
        #include "mymenu/menuitems_sequencer.h"
        #include "mymenu/menuitems_sequencer_circle.h"
        #include "mymenu/menuitems_outputselectorcontrol.h"
        #include "menuitems_object_multitoggle.h"

        #ifdef ENABLE_SHUFFLE
            #include "mymenu/menuitems_shuffleeditor.h"
        #endif
        
        // todo: this should really be called create_menu_items, since it directly adds to menu
        // todo: do we really need to pass in menu here for some reason?
        void EuclidianSequencer::make_menu_items(
            Menu *menu, 
            int combine_setting, 
            const char *group_name
        ) {
            // add a page for the 'boxed' sequence display of all tracks
            menu->add_page(group_name, TFT_CYAN, true, group_name);
            for (unsigned int i = 0 ; i < this->get_number_patterns() ; i++) {
                char label[MENU_C_MAX];
                snprintf(label, MENU_C_MAX, "%s%i", this->get_default_pattern_label_prefix(), (int)i + SEQLIB_FIRST_PATTERN_NUMBER);
                menu->add(new PatternDisplay(label, this->get_pattern(i)));
                this->get_pattern(i)->set_colour(menu->get_next_colour());
            }

            /*#ifdef ENABLE_SHUFFLE
                // controls to enable+disable shuffle
                menu->add(new ObjectToggleControl<EuclidianSequencer>("Shuffle", this, &EuclidianSequencer::set_shuffle_enabled, &EuclidianSequencer::is_shuffle_enabled));
            #endif*/

            // add a page for the circle display that shows all tracks simultaneously
            const char *circle_page_label = "Circle";
           
            if (!(combine_setting & COMBINE_CIRCLE_WITH_GRID)) {
                if (combine_setting & COMBINE_LOCKS_WITH_CIRCLE) 
                    circle_page_label = "Circle & locks";
                menu->add_page(circle_page_label, C_WHITE, true, group_name);
            }

            menu->add(new CircleDisplay("Circle", this));

            // multitoggle to lock patterns
            if (!(combine_setting & COMBINE_LOCKS_WITH_CIRCLE)) {
                menu->add_page("Pattern locks", C_WHITE, false, group_name);
            }
            ObjectMultiToggleColumnControl *toggle = new ObjectMultiToggleColumnControl("Allow changes", true, 2, false);
            for (unsigned int i = 0 ; i < this->get_number_patterns() ; i++) {
                BasePattern *p = (BasePattern *)this->get_pattern(i);

                PatternMultiToggleItem *option = new PatternMultiToggleItem(
                    i,
                    //p->get_output_label(),  // todo: make class auto-update 
                    p,
                    &BasePattern::set_locked,
                    &BasePattern::is_locked,
                    true
                );
                toggle->addItem(option);
            }
            menu->add(toggle);

            Serial_printf("EuclidianSequencer::make_menu_items(): about to call create_menu_euclidian_mutation with bitmask = %i\n", combine_setting);
            this->create_menu_euclidian_mutation((CombinePageOption)combine_setting, group_name);

            // ask each pattern to add their menu pages
            for (unsigned int i = 0 ; i < this->get_number_patterns() ; i++) {
                BasePattern *p = (BasePattern *)this->get_pattern(i);
                
                Serial_printf("EuclidianSequencer::make_menu_items(): adding controls for pattern %i (@%p)..\n", i, p);
                Serial_flush();
                const int pages_before = menu->get_number_pages();
                p->create_menu_items(menu, i, this, combine_setting, group_name);
                if (menu->get_number_pages() > pages_before)
                    p->menu_page = menu->get_page(pages_before);
                Serial_printf("EuclidianSequencer::make_menu_items(): added controls for pattern %i\n", i);
                Serial_flush();
            }

            Serial_printf("EuclidianSequencer::make_menu_items(): finished adding pattern controls\n");
            Serial_flush();
        }

        #include "LinkedList.h"
        #include "parameters/Parameter.h"

        #include "menuitems_lambda.h"
        
        #include "mymenu_items/ParameterMenuItems_lowmemory.h"

        void EuclidianSequencer::create_menu_euclidian_mutation(CombinePageOption combine_setting, const char *group_name) {
            if (combine_setting & COMBINE_MUTATION_WITH_LOCKS) {
                // wtf why is this always combining even when the bit isn't set?!... is it something to do with the way the bitmask is being passed in or defined?
                Serial_printf("EuclidianSequencer::create_menu_euclidian_mutation(): NOT ADDING PAGE (combining) adding mutation controls to 'Pattern locks' page, combine_setting bitmask = %i\n", combine_setting);
                decode_combine_page_option(combine_setting);
            } else {
                Serial_printf("EuclidianSequencer::create_menu_euclidian_mutation(): ADDING PAGE (not combining) adding mutation controls to 'Pattern locks' page, combine_setting bitmask = %i\n", combine_setting);
                decode_combine_page_option(combine_setting);
                menu->add_page("Mutation", YELLOW, false, group_name);
            }
            menu->add(new SeparatorMenuItem("Euclidian Mutations"));

            // add controls for the 4 density channels
            SubMenuItemColumns *submenu_densities = new SubMenuItemColumns("Global densities", 4, true, true);
            //submenu->add(new ObjectNumberControl<EuclidianSequencer,float>("Density", this, &EuclidianSequencer::set_density,        &EuclidianSequencer::get_density, nullptr, MINIMUM_DENSITY, MAXIMUM_DENSITY));
            submenu_densities->add(new LambdaNumberControl<float>("Group 0", [this](float v) -> void { instance_density[0] = v; }, [this]() -> float { return instance_density[0]; }, nullptr, MINIMUM_DENSITY, MAXIMUM_DENSITY));
            submenu_densities->add(new LambdaNumberControl<float>("Group 1", [this](float v) -> void { instance_density[1] = v; }, [this]() -> float { return instance_density[1]; }, nullptr, MINIMUM_DENSITY, MAXIMUM_DENSITY));
            submenu_densities->add(new LambdaNumberControl<float>("Group 2", [this](float v) -> void { instance_density[2] = v; }, [this]() -> float { return instance_density[2]; }, nullptr, MINIMUM_DENSITY, MAXIMUM_DENSITY));
            submenu_densities->add(new LambdaNumberControl<float>("Group 3", [this](float v) -> void { instance_density[3] = v; }, [this]() -> float { return instance_density[3]; }, nullptr, MINIMUM_DENSITY, MAXIMUM_DENSITY));
            menu->add(submenu_densities);
            this->densities_menu_page = menu->get_selected_page();

            // add controls for the global euclidian mutation settings
            SubMenuItemColumns *submenu = new SubMenuItemColumns("Euclidian Mutations", 3, true, false);
            // todo: convert to LambdaNumberControl etc
            // submenu->add(new ObjectToggleControl<EuclidianSequencer>("Mutate", this, &EuclidianSequencer::set_mutate_every,       &EuclidianSequencer::is_mutate_enabled));
            ObjectSelectorControl<EuclidianSequencer, MutateEveryRule> *mutate_every_control 
                    = new ObjectSelectorControl<EuclidianSequencer, MutateEveryRule>
                (
                    "Mutate Every", 
                    this, 
                    &EuclidianSequencer::set_mutate_every, 
                    &EuclidianSequencer::get_mutate_every
                );
            mutate_every_control->add_available_value(NEVER,        "Never");
            mutate_every_control->add_available_value(EVERY_TICK,   "Tick");
            mutate_every_control->add_available_value(EVERY_STEP,   "Step");
            mutate_every_control->add_available_value(EVERY_BEAT,   "Beat");
            mutate_every_control->add_available_value(EVERY_BAR,    "Bar");
            mutate_every_control->add_available_value(EVERY_PHRASE, "Phrase");
            mutate_every_control->flags.go_back_on_select = true;
            submenu->add(mutate_every_control);

            submenu->add(new ObjectToggleControl<EuclidianSequencer>("Reset", this,  &EuclidianSequencer::set_reset_before_mutate,   &EuclidianSequencer::should_reset_before_mutate));
            submenu->add(new ObjectToggleControl<EuclidianSequencer>("Add phrase", this, &EuclidianSequencer::set_add_phrase_enabled,&EuclidianSequencer::is_add_phrase_enabled));
            submenu->add(new ObjectToggleControl<EuclidianSequencer>("Fills", this,  &EuclidianSequencer::set_fills_enabled,         &EuclidianSequencer::is_fills_enabled));
            submenu->add(new ObjectNumberControl<EuclidianSequencer,int>("Seed", this, &EuclidianSequencer::set_euclidian_seed,      &EuclidianSequencer::get_euclidian_seed, nullptr, 0, 16384, true, false));
            submenu->add(new ObjectNumberControl<EuclidianSequencer,int_fast8_t>("Mut.Amt", this, &EuclidianSequencer::set_mutation_count,       &EuclidianSequencer::get_mutation_count, nullptr, (int_fast8_t)MINIMUM_MUTATION_COUNT, (int_fast8_t)MAXIMUM_MUTATION_COUNT));
            menu->add(submenu);

            #ifdef ENABLE_PARAMETERS
                if (combine_setting & COMBINE_PATTERN_MODULATION_WITH_PATTERN) {
                    // Serial.printf("EuclidianSequencer::create_menu_euclidian_mutation(): adding separator for 'Modulation', combine_setting bitmask = %i\n", combine_setting);
                    if (combine_setting & COMBINE_PATTERN_INCLUDE_SEPARATOR) {
                        menu->add(new SeparatorMenuItem("Modulation"));
                    }
                } else {
                    // Serial.printf("EuclidianSequencer::create_menu_euclidian_mutation(): adding page 'Mutation modulation', combine_setting bitmask = %i\n", combine_setting);
                    menu->add_page("Mutation modulation", C_WHITE, false, group_name);
                }
                //menu->add(new SeparatorMenuItem("Mappable parameters"));
                // add the sequencer modulation controls to this page
                /*for (int i = 0 ; i < sequencer_parameters->size() ; i++) {
                    menu->add(sequencer_parameters->get(i)->makeControls());
                }*/
                // TODO: this crashes us in the new refactor_seqlib branch?
                //   isn't RAM, must be that sequencer isn't initialised yet
                //   TODO: i think this whole block of code (from add_page("Mutation") onwards) can be moved elsewhere anyway and run at a more appropriate time?
                //Serial.printf("about to call sequencer->getParameters(), freeRam is %i\n", freeRam()); Serial_flush();
                ParameterList *sequencer_parameters = this->getParameters();
                //Serial.printf("about to call create_low_memory_parameter_controls() for sequencer_parameters, freeRam is %i\n", freeRam()); Serial_flush();
                create_low_memory_parameter_controls("Mutation Parameters", sequencer_parameters);
            #endif

            menu->add(new LambdaActionItem("Re-initialise patterns", [=]() -> void { this->initialise_patterns(); }));
        }
    #endif
#endif

//#endif