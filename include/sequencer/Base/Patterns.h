#pragma once

#include "shared_debug.h"
#include <Arduino.h>

//#include "Config.h"

#include <clock.h>
#include <midi_helpers.h>

#include "GenericList.h"

#ifndef CALLOC_FUNC
    #define CALLOC_FUNC calloc
#endif
#ifndef MALLOC_FUNC
    #define MALLOC_FUNC malloc
#endif

#ifdef ENABLE_SCREEN
    #include "menu.h"
#endif

#ifdef ENABLE_PARAMETERS
    #include "parameters/Parameter.h"
    #include "parameter_list.h"
#endif

#ifdef ENABLE_STORAGE
    #include "saveload_settings.h"
    #include "outputs/SeqlibSaveableSettings.h"
#endif

#ifdef ENABLE_ACCENTS
    #include "accent/IAccentSource.h"
#endif

#define DEFAULT_VELOCITY    MIDI_MAX_VELOCITY

#define MAX_STEPS TIME_SIG_MAX_STEPS_PER_BAR

// The number shown for the first pattern, in menus and parameter labels. Saved settings always count from 0.
#ifndef SEQLIB_FIRST_PATTERN_NUMBER
    #define SEQLIB_FIRST_PATTERN_NUMBER 0
#endif

class BaseOutput;
class BaseSequencer;

class BasePattern 
    #ifdef ENABLE_STORAGE
        : virtual public SHDynamic<4, 4> // parameter children; steps/locked/output/shuffle settings
    #endif
    {
    public:

    uint8_t steps = MAX_STEPS;
    bool note_held = false;
    bool locked = false;
    // When locked: false = "freeze" (no mutation, no modulation; the original meaning of lock),
    // true = "lock" (no mutation or edits, but modulation still changes the pattern).
    bool lock_allows_modulation = false;

    #ifdef ENABLE_SHUFFLE
        int8_t shuffle_track = 0;
    #endif

    BaseOutput *output = nullptr;
    GenericList<BaseOutput*> *available_outputs = nullptr;

    bool debug = false;
    
    BasePattern(
        GenericList<BaseOutput*> *available_outputs
        #ifdef ENABLE_SHUFFLE
            , int8_t shuffle_track = 0
        #endif
    ) {
        this->set_available_outputs(available_outputs);
        #ifdef ENABLE_SHUFFLE
            this->shuffle_track = shuffle_track;
        #endif
    }
    
    const char *default_parameter_label_prefix = "Pattern ";
    virtual const char *get_parameter_label_prefix() {
        return default_parameter_label_prefix;
    }
    virtual const char *make_parameter_label(const char *parameter_name, int parameter_index) {
        static char buffer[64];
        snprintf(buffer, sizeof(buffer), "%s%i %s", this->get_parameter_label_prefix(), parameter_index + SEQLIB_FIRST_PATTERN_NUMBER, parameter_name);
        return buffer;
    }

    #if defined(ENABLE_STORAGE) && defined(ENABLE_PARAMETERS)
        // Parameters are saved under their label. Save under the number counted from 0, whatever is shown,
        // so that changing SEQLIB_FIRST_PATTERN_NUMBER doesn't lose saved values.
        void set_parameter_save_name(FloatParameter *parameter, int pattern_index) {
            const char *shown_prefix = this->make_parameter_label("", pattern_index);
            const size_t shown_prefix_length = strlen(shown_prefix);
            if (strncmp(parameter->label, shown_prefix, shown_prefix_length) != 0)
                return;

            char save_name[MAX_PARAMETER_NAME_LENGTH];
            snprintf(
                save_name,
                sizeof(save_name),
                "%s%i %s",
                this->get_parameter_label_prefix(),
                pattern_index,
                parameter->label + shown_prefix_length
            );
            parameter->set_path_segment(save_name);
        }
    #endif

    virtual void set_available_outputs(GenericList<BaseOutput*> *available_outputs) {
        this->available_outputs = available_outputs;
    }

    BaseOutput* find_output_by_name(const char* output_name) const;
    virtual void set_output_by_name(const char *output_name);
    virtual void set_output(BaseOutput *output) {
        this->output = output;
    }
    virtual BaseOutput *get_output() {
        return this->output;
    }

    #ifdef ENABLE_SCREEN
        uint16_t colour = C_WHITE;
        inline uint16_t get_colour() {
            return colour;
        }
        inline void set_colour(uint16_t c) {
            this->colour = c;
        }
    #endif

    virtual const char *get_summary() {
        return "??";
    }
    virtual const char *get_output_label();

    #ifdef ENABLE_ACCENTS
        // ---------------------------------------------------------------------------
        // Accent source — controls per-step velocity scaling.
        // nullptr means "use global_accent_source"; if that is also nullptr, velocity
        // is returned unmodified (equivalent to a ConstantAccentSource(1.0)).
        // ---------------------------------------------------------------------------
        IAccentSource* accent_source = nullptr;

        IAccentSource* get_effective_accent_source() const {
            return accent_source ? accent_source : global_accent_source;
        }

        void set_accent_source(IAccentSource* src) {
            accent_source = src;
        }
    #endif

    // get the velocity for the note about to be played (current step)
    // 127 by default, but can be overridden by patterns with velocity control
    virtual int8_t get_velocity() {
        return DEFAULT_VELOCITY;
    }

    // todo: ability to pass in step, offset, and bar number, like we have for the current euclidian...?
    //          or, tbf, we can derive this from the 'tick'
    virtual bool query_note_on_for_tick(unsigned int tick) = 0;
    virtual bool query_note_off_for_tick(unsigned int tick) = 0;

    virtual void set_event_for_tick(unsigned int tick, short note = 0, short velocity = 127, short channel = 0) = 0;
    virtual void unset_event_for_tick(unsigned int tick) = 0;

    virtual void process_step(int step) = 0;
    virtual void process_step_end(int step) = 0;
    virtual void process_tick(int tick) = 0;

    //virtual bool query_note_on_for_step(int step) = 0;
    //virtual bool query_note_off_for_step(int step) = 0;

    virtual bool query_note_on_for_step(int step) {
        return this->query_note_on_for_tick(step * TICKS_PER_STEP);
    }
    virtual bool query_note_off_for_step(int step) {
        return this->query_note_off_for_tick(step * TICKS_PER_STEP);
    }

    // duration of the note about to be played
    virtual int8_t get_tick_duration() {
        return PPQN;
    }

    virtual void set_steps(int8_t steps) {
        this->steps = steps;
    }
    virtual int8_t get_steps() {
        return this->steps;
    }
    virtual int8_t get_effective_steps() {
        return this->get_steps();
    }

    // Return the number of MIDI channels/sources this pattern can output to.
    // Default is 1 (mono pattern). Override in subclasses for polyphonic/multi-channel patterns.
    virtual uint8_t get_source_count() {
        return 1;
    }

    virtual void set_locked(bool v = true) {
        this->locked = v;
    }
    virtual bool is_locked() {
        return this->locked;
    }
    virtual bool toggle_locked() {
        set_locked(!is_locked());
        return is_locked();
    }

    virtual void set_lock_allows_modulation(bool v) {
        this->lock_allows_modulation = v;
    }
    virtual bool get_lock_allows_modulation() {
        return this->lock_allows_modulation;
    }
    // Locked with modulation held as well: nothing about the pattern changes.
    virtual bool is_frozen() {
        return this->is_locked() && !this->lock_allows_modulation;
    }

    #ifdef ENABLE_SHUFFLE
        virtual void set_shuffle_track(uint8_t v) {
            this->shuffle_track = v;
        }
        virtual bool is_shuffled() {
            return uClock.isShuffled(this->get_shuffle_track());
        }
        virtual uint8_t get_shuffle_track() {
            return this->shuffle_track;
        }
        virtual int8_t get_shuffle_length() {
            if (this->is_shuffled())
                return uClock.getShuffleLength(this->get_shuffle_track());
            else
                return 0;
        }
        virtual int16_t get_shuffle_offset(int step) {
            if (this->is_shuffled()) {
                return uClock.getShuffleOffset(step, this->get_shuffle_track());
            }else
                return 0;
        }
    #endif

    #ifdef ENABLE_PARAMETERS
        ParameterList *parameters = nullptr;
        // instantiate parameters list if it doesn't exist, add it to parameter_manager, and return it
        virtual ParameterList *getParameters(unsigned int i);
    #endif

    #ifdef ENABLE_SCREEN
        // first page this pattern's controls were put on, for "Go to" jumps (menu_jump.h)
        page_t *menu_page = nullptr;
        virtual void create_menu_items(Menu *menu, int index, BaseSequencer *target_sequencer, int combine_pages = 0, const char *group_name = "Sequencer");
    #endif

    #ifdef ENABLE_STORAGE
        // Rebuild any derived state from the freshly-loaded settings.
        // Called from on_after_load() with the lock temporarily cleared, so implementations
        // can just do their normal recompute without needing to know about loading or locking.
        virtual void recalculate_after_load() {}

        virtual void on_after_load() override {
            // `locked` is itself a saved setting, so the pattern may already be locked (or have
            // just become locked) by the time the rest of its values have been loaded.  Drop the
            // lock for the duration of the recalculation so the loaded values actually get applied.
            const bool was_locked = this->is_locked();
            if (was_locked) this->set_locked(false);
            this->recalculate_after_load();
            if (was_locked) this->set_locked(true);
        }

        virtual void add_saveable_settings(int pattern_index) {

            register_setting(
                new VarSetting<uint8_t>("steps", "BasePattern", &this->steps), 
                SL_SCOPE_SCENE | SL_SCOPE_CLIP  // allow pattern length to be saved at scene level, since it's more of a performance setting than a preference setting
            );
            register_setting(
                new VarSetting<bool>("locked", "BasePattern", &this->locked),
                SL_SCOPE_SCENE  // allow locked state to be saved at scene level, since it's more of a performance setting than a preference setting
            );
            register_setting(
                new VarSetting<bool>("lock_allows_modulation", "BasePattern", &this->lock_allows_modulation),
                SL_SCOPE_SCENE
            );

            #ifdef ENABLE_SHUFFLE
                register_setting(
                    new VarSetting<int8_t>("shuffle_track", "BasePattern", &this->shuffle_track), 
                    SL_SCOPE_SCENE | SL_SCOPE_CLIP  // allow shuffle track to be saved at scene level, since it's more of a performance setting than a preference setting
                );
            #endif

            register_setting(
                new LOutputSaveableSetting(
                    "output",
                    "BasePattern",
                    [this](const char *output_label) -> void { this->set_output_by_name(output_label); },
                    [this]() -> const char * { return this->get_output_label(); },
                    [this](const char* value, SL_PreparedValue& prepared) -> bool {
                        BaseOutput* selected = this->find_output_by_name(value);
                        if (!selected && strcmp(value, "None") != 0) return false;
                        return prepared.set(selected);
                    },
                    [this](const SL_PreparedValue& prepared) -> void {
                        this->set_output(prepared.get<BaseOutput*>());
                    }
                ),
                SL_SCOPE_SCENE | SL_SCOPE_PROJECT // allow pattern output to be saved at scene level, since it's more of a performance setting than a preference setting
            );
            
            #ifdef ENABLE_PARAMETERS
                // register parameters for this pattern
                ParameterList *parameters = this->getParameters(pattern_index);
                if (parameters!=nullptr) {
                    for (auto* param : *parameters) {
                        this->set_parameter_save_name(param, pattern_index);
                        register_child(param);
                    }
                }
            #endif
        }
    #endif
};

class SimplePattern : public BasePattern {
    public:

    uint32_t triggered_on_step = -1;
    uint32_t triggered_on_tick = -1;
    int16_t current_duration = PPQN;
    #ifdef ENABLE_SHUFFLE
        bool shuffled_step_end_pending = false;
        uint32_t shuffled_step_started_at_tick = 0;
        int shuffled_step_end_step = 0;
    #endif

    // todo: can probably save some RAM if we allow subclassed patterns to choose their storage format
    // eg EuclidianPatterns only actually need to store on/off for each step so we could easily reduce memory usage by a third
    // and we could go even further and just store it as a bitfield, which would reduce it by a factor of 8 i think? 
    // would need to benchmark whether the extra bit-twiddling adds too much CPU overhead though
    // and the saveloadlib integration would need to be different for each struct type too
    midi_note_event_t *events = nullptr;

    uint32_t last_updated_at = 0;

    
    SimplePattern(
        GenericList<BaseOutput*> *available_outputs
        #ifdef ENABLE_SHUFFLE
            , int8_t shuffle_track = 0
        #endif
    ) : BasePattern(
        available_outputs
        #ifdef ENABLE_SHUFFLE
            , shuffle_track
        #endif
    ) {
        this->events = (midi_note_event_t*)CALLOC_FUNC(sizeof(midi_note_event_t), steps);
    }

    virtual uint32_t get_last_updated_at() {
        return last_updated_at;
    }

    // Changing output ends the note held on the old one, which nothing else would.
    virtual void set_output(BaseOutput *output) override;

    // Legato: true while the held note is waiting to run into the next one.
    bool sliding = false;

    // Whether the note on this step should be held until the next one. By default that's up to the
    // output's legato setting; patterns with slides on some steps can override it.
    virtual bool should_slide_from_step(int step);

    // How far ahead the next note is. A pattern's only note is followed by itself, a whole pattern
    // later. 0 if there are no notes.
    int get_steps_to_next_note(int step) {
        const int effective_steps = this->get_effective_steps();
        for (int distance = 1; distance <= effective_steps; ++distance) {
            if (this->query_note_on_for_step(step + distance))
                return distance;
        }
        return 0;
    }

    // Called just after a note starts.
    void hold_until_next_note_if_sliding(int step) {
        this->sliding = false;
        if (!this->note_held || !this->should_slide_from_step(step))
            return;
        const int distance = this->get_steps_to_next_note(step);
        if (distance == 0)
            return;
        // The next note ends this one. The almost-a-step extra covers it arriving late (shuffle), and
        // still ends this one if it never comes (eg the pattern changed).
        this->current_duration = ((distance + 1) * TICKS_PER_STEP) - 1;
        this->sliding = true;
    }

    // get the step number for this pattern for given tick number
    virtual unsigned int get_step_for_tick(unsigned int tick) {
        // get global step number for this tick, then mod by pattern length in steps to get the step number within this pattern
        return (tick / TICKS_PER_STEP) % this->get_effective_steps();

        // TODO: hm would this be enough for doing the 'polymeter reset' mode? lol no it seems not (every step thinks its triggering?)
        // return BPM_CURRENT_STEP_OF_PHRASE % this->get_effective_steps();
    }

    virtual void set_event_for_tick(unsigned int tick, short note = 0, short velocity = DEFAULT_VELOCITY, short channel = 0) override {
        short step = get_step_for_tick(tick);
        this->events[step].note = note;
        this->events[step].velocity = velocity;
        this->events[step].channel = channel;

        this->last_updated_at = millis();
    }
    virtual void unset_event_for_tick(unsigned int tick) override {
        short step = get_step_for_tick(tick);
        this->events[step].velocity = 0;
        //this->events[step].note = NOTE_OFF;
        //this->events[step].channel = channel;

        this->last_updated_at = millis();
    }

    virtual bool query_note_on_for_tick(unsigned int tick) override {
        short step = get_step_for_tick(tick);
        return (this->events[step].velocity>0);
    }
    virtual bool query_note_off_for_tick(unsigned int tick) override {
        short step = get_step_for_tick(tick);
        return (this->events[step].velocity==0);
    }

    virtual void process_step(int step) override;
    #ifdef ENABLE_SHUFFLE
        virtual void process_step_shuffled(int step) {
            if (this->shuffled_step_end_pending)
                this->process_step_end(this->shuffled_step_end_step);
            this->shuffled_step_end_pending = true;
            this->shuffled_step_started_at_tick = ticks;
            this->shuffled_step_end_step = step;
            this->process_step(step);
        }
    #endif
    virtual void process_step_end(int step) override {
        if (this->query_note_off_for_step((step+1) % this->get_effective_steps()) && this->note_held) {
            // only turn off if the duration has passed, otherwise we might cut off a note early
            if ((ticks >= triggered_on_tick + (this->current_duration-1) || ticks < triggered_on_tick)) {
                //Serial.printf("%i: actually doing note off for step %i!\n", step % get_effective_steps(), step);
                this->trigger_off_for_step(step);
            } else {
                //Serial.printf("%i: would turn off for step %i, but duration hasn't passed yet (ticks=%6u, triggered_on_tick=%6u, current_duration=%u)\n", step % get_effective_steps(), step, ticks, triggered_on_tick, current_duration);
            }
        }
    }
    virtual void process_tick(int ticks) override { 
        #ifdef ENABLE_SHUFFLE
            if (this->shuffled_step_end_pending && (uint32_t)ticks != this->shuffled_step_started_at_tick) {
                this->shuffled_step_end_pending = false;
                this->process_step_end(this->shuffled_step_end_step);
            }
        #endif

        // Early-out: most ticks have no note held — skip the modulo division entirely.
        if (!this->note_held) return;

        // check if note is held and duration has passed...
        int step = BPM_GLOBAL_STEP_FROM_TICKS(ticks) % STEPS_PER_BAR;

        if (this->debug) {
            Debug_printf("SimplePattern::process_tick for %s\n", this->get_output_label());
            Debug_printf("\tstep=%i, step_of_pattern=%i, ticks=%6u, triggered_on_tick=%6u, current_duration=%i, note_held=%i\n", BPM_CURRENT_STEP_OF_SONG % STEPS_PER_BAR, step, ticks, triggered_on_tick, current_duration, this->note_held);
        }
        // Serial.printf("\tticks=%i, step_of_song=%i, step_of_pattern=%i\n", ticks, BPM_GLOBAL_STEP_FROM_TICKS(ticks), step);

        if (this->note_held && ((uint32_t)ticks >= triggered_on_tick + (this->current_duration) || (uint32_t)ticks < triggered_on_tick)) {
            if (this->debug) {
                Debug_printf("\ttriggering trigger_off_for_step for step %i..\n", step);
            }
            this->trigger_off_for_step(step); // this->process_step_end(step);
            if (this->debug) {
                Debug_printf("finished trigger_off_for_step for step %i\n", step);
            }
        }
    }

    virtual void trigger_on_for_step(int step);
    virtual void trigger_off_for_step(int step);

    virtual void restore_default_arguments() {}
    virtual void store_current_arguments_as_default() {}

    /*#ifdef ENABLE_SCREEN
        virtual void create_menu_items(Menu *menu, int index) override;
    #endif*/

    // Override get_velocity() to apply accent scaling.
    virtual int8_t get_velocity() override {
        #ifdef ENABLE_ACCENTS
            IAccentSource* src = get_effective_accent_source();
            if (src) {
                float accent = src->get_accent(BPM_CURRENT_STEP_OF_SONG, BPM_CURRENT_STEP_OF_PHRASE);
                return (int8_t)constrain((int)((float)DEFAULT_VELOCITY * accent), 0, MIDI_MAX_VELOCITY);
            }
        #endif
        return DEFAULT_VELOCITY;
    }

};


#ifdef ENABLE_SCREEN
    #include "menuitems_object_multitoggle.h"
    
    class PatternMultiToggleItem : public MultiToggleColourItemClass<BasePattern> {
        public:
        PatternMultiToggleItem(
            unsigned int pattern_index, 
            BasePattern *target, 
            void(BasePattern::*setter)(bool), 
            bool(BasePattern::*getter)(), 
            bool invert_colours = false
        ) : MultiToggleColourItemClass<BasePattern>(
            "Pattern", 
            target, 
            setter, 
            getter, 
            invert_colours
        ), pattern_index((uint8_t)pattern_index) {}

        BasePattern *last_known_output = nullptr;
        uint8_t pattern_index = 0;
        char cached_label[MENU_C_MAX/2];
        virtual const char *get_label() override {
            if (last_known_output!=this->target) {
                snprintf(cached_label, MENU_C_MAX/2, "#%u: %s", this->pattern_index + SEQLIB_FIRST_PATTERN_NUMBER, this->target->get_output_label());
                //snprintf(cached_label, MENU_C_MAX/2, "%s", this->target->get_output_label()); // todo: hmm this seemed to be significantly faster to render - maybe because its twice the text to render?
                last_known_output = this->target;
            }
            //static const char label[MENU_C_MAX];
            //snprintf(label, MENU_C_MAX, "%s: %s", )
            //return (String(this->label) + ": " + this->target->get_output_label()).c_str();
            return cached_label;
        }

        virtual page_t *get_jump_page() override {
            return this->target->menu_page;
        }
    };
#endif