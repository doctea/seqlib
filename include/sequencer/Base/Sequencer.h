#pragma once

#include "shared_debug.h"
#include <Arduino.h>

#include "conductor.h"
#include <bpm.h>
#include <GenericList.h>

#if defined(ENABLE_PARAMETERS)
    #include "parameter_list.h"
#endif

#ifdef ENABLE_STORAGE
    #include "saveload_settings.h"
#endif

#include "../shuffle.h"    // everything in it but NUMBER_SHUFFLE_PATTERNS needs ENABLE_SHUFFLE


#define MAX_PATTERN_LABEL_PREFIX 16

class BasePattern;
class SimplePattern;
class BaseOutput;
class FloatParameter;
class Menu;

class BaseSequencer 
    #ifdef ENABLE_STORAGE
        : virtual public SHDynamic<20, 4>   // up to 16 pattern + parameter children; few own settings
    #endif
    {
    public:

    bool running = true;
    bool debug = false;
    bool shuffle_enabled = true;

    char default_pattern_label_prefix[MAX_PATTERN_LABEL_PREFIX] = "Pattern ";

    virtual SimplePattern *get_pattern(unsigned int pattern) = 0;
    virtual void add_pattern(BasePattern *pattern) = 0;
    virtual uint8_t get_number_patterns() = 0;

    BaseSequencer(const char *default_pattern_label_prefix = "Pattern ") {
        #ifdef ENABLE_STORAGE
            this->set_path_segment("BaseSequencer");
        #endif
        #ifdef ENABLE_TIME_SIGNATURE
            conductor->register_time_sig_change_callback(
                [this](time_sig_t time_sig) { this->notify_time_sig_changed(time_sig); }
            );
        #endif
        #ifdef ENABLE_SHUFFLE
            // register the shuffle callback for this sequencer
            // @@TODO: we probably want to make this optional so that the project can decide
            // whether to register the sequencer directly, or whether there is some other
            // wrapper (eg behaviour manager, or individual behaviours?) that will handle it.
            shuffle_pattern_wrapper.register_shuffle_callback(
                [this](uint32_t step, uint8_t track) { this->on_step_shuffled(track, step); }
            );
        #endif
    }
    virtual ~BaseSequencer() = default;

    virtual bool is_running() {
        return this->running;
    }
    virtual void set_playing(bool state = true) {
        this->running = state;
    }
    virtual void set_default_pattern_label_prefix(const char *prefix) {
        strncpy(this->default_pattern_label_prefix, prefix, MAX_PATTERN_LABEL_PREFIX);
        this->default_pattern_label_prefix[MAX_PATTERN_LABEL_PREFIX - 1] = '\0';
    }
    virtual const char *get_default_pattern_label_prefix() {
        return this->default_pattern_label_prefix;
    }

    virtual void release_outputs();

    bool independent_progression = false;
    bool progression_started = false;
    uint32_t progression_tick = 0;

    uint32_t get_progression_tick() const {
        return independent_progression ? progression_tick : ticks;
    }

    void restart_progression(uint32_t position = 0) {
        independent_progression = true;
        progression_tick = position;
        progression_started = false;
    }

    // called every tick, call the appropriate callbacks for the current tick, step, beat, bar, and phrase
    //virtual void on_tick(int tick) = 0;
    virtual void on_tick(int tick) {
        if (independent_progression) {
            if (progression_started) ++progression_tick;
            progression_started = true;
        }
        const uint32_t musical_tick = independent_progression ? progression_tick : (uint32_t)tick;
        if (is_bpm_on_phrase(musical_tick)) {
            this->on_phrase(independent_progression ? musical_tick / TICKS_PER_PHRASE : BPM_CURRENT_PHRASE);
        }
        if (is_bpm_on_bar(musical_tick)) {
            this->on_bar(independent_progression ? (musical_tick % TICKS_PER_PHRASE) / TICKS_PER_BAR
                : BPM_CURRENT_BAR_OF_PHRASE);
        }
        if (is_bpm_on_beat(tick)) {
            this->on_beat(BPM_CURRENT_BEAT_OF_BAR);
        }
        if (is_bpm_on_sixteenth(tick)) {
            this->on_step(tick / TICKS_PER_STEP);
        } else if (is_bpm_on_sixteenth(tick,1)) {
            // this re-enabled 2025-05-14 for Compulidean -- if usb_teensy_clocker/Microlidian start playing up then this might be the reason?
            this->on_step_end(tick / TICKS_PER_STEP);
        }
    }

    virtual void on_loop(int tick) { this->do_deferred_recomputes(); }
    virtual void on_beat(int beat) = 0;
    virtual void on_bar(int bar) = 0;
    virtual void on_phrase(int phrase) = 0;

    virtual void on_step(int step) = 0;
    virtual void on_step_end(int step) = 0;

    #ifdef ENABLE_TIME_SIGNATURE
        virtual void notify_time_sig_changed(time_sig_t time_sig) {
            // callback for when time signature changes; default implementation is a no-op, but sequencers that need to know about time signature changes can override this to be notified whenever the time signature changes
            // default implementation is a no-op; override in sequencers that need to know about time signature changes

            // loop over the patterns and notify them of the time signature change
            // eg if numerator has changed then proportionately alter the steps, pulses and rotation?
        }
    #endif
    
    #ifdef ENABLE_SHUFFLE
        virtual void on_step_shuffled(int8_t track, int step) = 0;
        // virtual void on_step_end_shuffled(int8_t track, int step) = 0;
        
        virtual bool is_shuffle_enabled() {
            return this->shuffle_enabled;
        }
        virtual void set_shuffle_enabled(bool state = true) {
            this->shuffle_enabled = state;
        }
    #endif

    virtual void configure_pattern_output(int index, BaseOutput *output);

    // Called from loop() to perform any pending pattern recomputes (e.g. make_euclid()) outside the ISR.
    // Base implementation is a no-op; override in concrete sequencers that have deferred work.
    virtual void do_deferred_recomputes() {}

    #if defined(ENABLE_PARAMETERS)
        virtual ParameterList *getParameters();
        virtual FloatParameter* getParameterByName(const char *name);
    #endif

    #if defined(ENABLE_SCREEN)
        virtual void make_menu_items(Menu *menu, int combine_pages, const char *group_name = "Sequencer");
    #endif

    #ifdef ENABLE_STORAGE
        virtual void setup_saveable_settings() override;
    #endif
};

class SimpleSequencer : public BaseSequencer {

    protected:
    GenericList<BaseOutput*> *available_outputs = nullptr;
    GenericList<BasePattern*> *patterns = new GenericList<BasePattern*>();

    public:
    SimpleSequencer(
        GenericList<BaseOutput*> *available_outputs, 
        const char *default_pattern_label_prefix = "Pattern "
    ) : BaseSequencer(default_pattern_label_prefix) {
        this->available_outputs = available_outputs;

        this->set_default_pattern_label_prefix(default_pattern_label_prefix);
    }

    virtual uint8_t get_number_patterns() override {
        return this->patterns->size();
    }

    virtual SimplePattern *get_pattern(unsigned int pattern) override {
        if (pattern >= this->get_number_patterns()) {
            Warn_printf("SimpleSequencer#get_pattern(%u) out of bounds (size=%u)\n", pattern, (unsigned)this->get_number_patterns());
            return nullptr;
        }
        return (SimplePattern*)this->patterns->get(pattern);
    }

    virtual void add_pattern(BasePattern *pattern) override {
        this->patterns->add(pattern);
    }

    virtual void on_tick(int tick) override;

    // super's on_loop() calls do_deferred_recomputes() at the appropriate time.
    // virtual void on_loop(int tick) override {};

    // these have no definition in super() so we need to give them a no-op here
    virtual void on_beat(int beat) override {};
    virtual void on_bar(int bar) override {};
    virtual void on_phrase(int phrase) override {};

    // todo: this on_step stuff copied from EuclidianSequencer, but maybe we want to move it back up to BaseSequencer at some point?
    virtual void on_step(int step) override;
    virtual void on_step_end(int step) override;

    #ifdef ENABLE_SHUFFLE
        virtual void on_step_shuffled(int8_t track, int step) override;
        // virtual void on_step_end_shuffled(int8_t track, int step) override;
    #endif
   
};