#pragma once

#define MAX_OUTPUT_LABEL 40

#ifdef ENABLE_SCREEN
    class Menu;
    #include "menu.h"
#endif

#ifdef ENABLE_STORAGE
    #include "saveload_settings.h"
#endif

#ifdef ENABLE_SCALES
    #include "scales.h"
#endif
class ISequencerEventReceiver {
    public:
    virtual void receive_event(int_fast8_t event_value_1, int_fast8_t event_value_2, int_fast8_t event_value_3, int_fast8_t event_value_4) = 0;
};

#include "parameters/Parameter.h"
#include "parameter_list.h"

// class to receive triggers from a sequencer and return values to the owner Processor
class BaseOutput : public ISequencerEventReceiver
    #ifdef ENABLE_STORAGE
        , virtual public SHDynamic<2, 2> // parameter children; own settings
    #endif
    {
    public:
    bool enabled = true;
    bool has_gone_on = false;

    char label[MAX_OUTPUT_LABEL];
    BaseOutput (const char *label) {
        strncpy(this->label, label, MAX_OUTPUT_LABEL);
        this->label[MAX_OUTPUT_LABEL - 1] = '\0';

        #ifdef ENABLE_STORAGE
            this->set_path_segment(label);
        #endif
    }
    
    //virtual void receive_event(int_fast8_t event_value_1, int_fast8_t event_value_2, int_fast8_t event_value_3, int_fast8_t event_value_4) = 0;
    virtual void reset() = 0;
    // The save name counts too: to rename an output without breaking saved projects, give it the new label
    // and set_path_segment() to the old one.
    virtual bool matches_label(const char *compare) {
        if (strcmp(compare, this->label)==0)
            return true;
        #ifdef ENABLE_STORAGE
            return strcmp(compare, this->get_path_segment())==0;
        #else
            return false;
        #endif
    }

    virtual bool has_gone_on_this_time() {
        return this->has_gone_on;
    }
    virtual bool should_go_on() = 0;
    virtual bool should_go_off() = 0;

    // Legato: a new note starts before the held one ends, so the gate stays open between them.
    // True if this output can do that; if not, the calls below change nothing.
    virtual bool supports_legato() const {
        return false;
    }
    // The output's own setting: every note runs into the next one, whichever pattern plays it.
    virtual bool is_legato() const {
        return false;
    }
    // Play only the next note-on legato (eg a pattern with a slide on just this step).
    virtual void slide_next_note() {}

    virtual void stop() {};
    virtual void process() {
        this->has_gone_on = false;
    };

    virtual void loop() {};

    // called when the sequencer/song is restarted, so the output can reset itself if needed
    virtual void on_restart() {
        this->reset();
    }
    // called when a phrase is started, so the output can do anything if needed
    virtual void on_phrase(uint32_t phrase_number) {}
    // called when a bar is started, so the output can do anything if needed
    virtual void on_bar(uint32_t bar_number) {}

    virtual void set_enabled(bool state) {
        this->enabled = state;
        // todo: should probably ensure we go off?
    }
    virtual bool is_enabled() {
        return this->enabled;
    }

    #ifdef ENABLE_SCALES
        virtual void notify_harmony_changed(const scale_identity_t&scale, const chord_identity_t& chord) {
            // do something with the knowledge that harmony has changed
        }
        // The key or chord changed while a note may be held: move it to its new pitch. Only called
        // when the output processor's requantise_held_notes is on (see MIDIOutputProcessor).
        virtual void requantise_held_note() {
        }
    #endif

    // -1 means "not a MIDI-note-based output"; overridden by MIDIBaseOutput.
    // Declared here (rather than using dynamic_cast) since RTTI is disabled on some build targets.
    // This is here because of Compulidian needing to know the note number and channel of outputs for SysEx configuration - 
    // but we might want to change how we do this in future, since BaseOutputs shouldn't really need to know about this.
    virtual int_fast8_t get_note_number() {
        return -1;
    }
    virtual int_fast8_t get_channel() {
        return -1;
    }

    #ifdef ENABLE_SCREEN
        // first page this output's controls were put on, for "Go to" jumps (menu_jump.h);
        // set by MIDIOutputProcessor::create_menu_items()
        page_t *menu_page = nullptr;

        //FLASHMEM
        virtual void make_menu_items(Menu *menu, int index, const char *group_name = "Output nodes") {}
        //FLASHMEM
        #ifdef ENABLE_PARAMETERS
            //FLASHMEM
            virtual void make_parameter_menu_items(Menu *menu, int index, uint16_t colour = C_WHITE, bool combine_pages = false, const char *group_name = "Output nodes");
        #endif
    #endif

    #ifdef ENABLE_PARAMETERS
        virtual ParameterList *get_parameters() {
            return nullptr;
        }
    #endif

    #ifdef ENABLE_STORAGE
        virtual void setup_saveable_settings() override {
            // inherit parent's settings
            ISaveableSettingHost::setup_saveable_settings();

            register_setting(
                new LSaveableSetting<bool>(
                    "Enabled",
                    "BaseOutput",
                    &this->enabled,
                    [=](bool value) -> void {
                        this->set_enabled(value);
                    },
                    [=](void) -> bool {
                        return this->is_enabled();
                    }
                ), SL_SCOPE_SCENE | SL_SCOPE_CLIP | SL_SCOPE_PROJECT  // allow enabled state to be saved at scene or project level, since it's more of a preference setting than a performance setting
            );

            #ifdef ENABLE_PARAMETERS
                // register parameters for this output
                ParameterList *parameters = this->get_parameters();
                if (parameters!=nullptr) {
                    for (auto* param : *parameters) {
                        register_child(param);
                    }
                }
            #endif
        }
    #endif

};

// dummy output for using as a placeholder for 'None' or 'no output' when selecting outputs in the menu
class NullOutput : public BaseOutput {
    public:
    NullOutput(const char *label) : BaseOutput(label) {}

    virtual void receive_event(int_fast8_t event_value_1, int_fast8_t event_value_2, int_fast8_t event_value_3, int_fast8_t event_value_4) override {
        // do nothing
    }
    virtual void reset() override {
        // do nothing
    }
    virtual bool should_go_on() override {
        return false;
    }
    virtual bool should_go_off() override {
        return false;
    }
};