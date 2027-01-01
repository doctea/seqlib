#pragma once

#ifndef DEFAULT_OUTPUT_TYPE
    #define DEFAULT_OUTPUT_TYPE OUTPUT_TYPE::DRUMS_MIDIMUSO
#endif

#include <Arduino.h>
#include <LinkedList.h>

#include "debug.h"

#ifdef USE_TINYUSB
    #include <Adafruit_TinyUSB.h>
#endif
#include "MIDI.h"
#include "Drums.h"
#include "bpm.h"

#include "sequencer/Base/Sequencer.h"
#include "outputs/base_outputs.h"

#include "midi_helpers.h"

#ifdef ENABLE_PARAMETERS
    #include "ParameterManager.h"
    //#include "parameters/MIDICCParameter.h"
    #include "parameters/ProxyParameter.h"
#endif

#include <atomic>

// for transpose mode; TODO: should actually probably move this to midihelpers library instead and add some 
// helper functions for processing notes
// moved to midi_helpers.h and renamed to NOTE_LIMIT_MODE

int8_t get_muso_note_for_drum(int8_t drum_note);

struct note_message_t {
    int8_t pitch;
    int8_t velocity;
    int8_t channel;
};
note_message_t convert_note_for_muso_drum(int8_t pitch, int8_t velocity, int8_t channel);

enum OUTPUT_TYPE : uint8_t {
    DRUMS,
    DRUMS_MIDIMUSO,
    PITCHED,
    MIN_OUTPUT_TYPE = DRUMS,
    MAX_OUTPUT_TYPE = PITCHED
};
OUTPUT_TYPE operator ++( OUTPUT_TYPE &id, int );
OUTPUT_TYPE operator --( OUTPUT_TYPE &id, int );

struct output_type_t {
    OUTPUT_TYPE type_id;
    const char *label = "n/a";
    note_message_t(*converter_func)(int8_t,int8_t,int8_t) = nullptr;
};
const output_type_t available_output_types[] = {
    { OUTPUT_TYPE::DRUMS,           "Normal",           nullptr },
    { OUTPUT_TYPE::DRUMS_MIDIMUSO,  "Drums->MidiMuso",  &convert_note_for_muso_drum },
    { OUTPUT_TYPE::PITCHED,         "Pitched",          nullptr }
};

// track basic monophonic MIDI output
class MIDIBaseOutput : public BaseOutput {
    public:
    
    int8_t note_number = NOTE_OFF, last_note_number = NOTE_OFF;
    // what the held note was asked for and its velocity, to work its pitch out again (requantise)
    int_fast8_t held_event_value_3 = 0;
    int_fast8_t held_velocity = 0;
    int_fast8_t channel = 1;
    int_fast8_t event_value_1 = 0;
    int_fast8_t event_value_2 = 0;
    int_fast8_t event_value_3 = 0;
    int_fast8_t event_value_4 = 0;
    // event_value_1 = send a note on
    // event_value_2 = send a note off
    // event_value_3 = note value (0-127)
    // event_value_4 = velocity value (0-127)

    bool slide_requested = false;   // see slide_next_note()

    IMIDINoteAndCCTarget *output_wrapper; // = nullptr;

    MIDIBaseOutput(const char *label, IMIDINoteAndCCTarget *output_wrapper, int_fast8_t note_number, int_fast8_t channel = 1) 
        : BaseOutput(label), note_number(note_number), channel(channel), output_wrapper(output_wrapper) {
        }

    virtual int_fast8_t get_note_number() override {
        return this->note_number;
    }
    virtual int_fast8_t get_last_note_number() {
        return this->last_note_number;
    }
    virtual void set_last_note_number(int_fast8_t note_number) {
        this->last_note_number = note_number;
    }
    virtual int_fast8_t get_channel() override {
        return this->channel;
    }
    // ends the held note first, as its note off has to go to the old channel
    virtual void set_channel(int_fast8_t channel) {
        if (channel == this->channel)
            return;
        this->stop();
        this->channel = channel;
    }

    virtual void stop() override {
        if(is_valid_note(last_note_number)) {
            output_wrapper->sendNoteOff(last_note_number, 0, this->get_channel());
            this->set_last_note_number(NOTE_OFF);
        }
    }

    // switching an output off ends its note, which would otherwise be left hanging
    virtual void set_enabled(bool state) override {
        if (this->enabled && !state)
            this->stop();
        BaseOutput::set_enabled(state);
    }

    virtual void slide_next_note() override {
        this->slide_requested = true;
    }

    // Move the held note to a new pitch. Legato starts the new note before ending the old one, and
    // leaves a repeated pitch sounding as one long note; otherwise the old note ends first.
    virtual void move_held_note(int8_t new_note, int8_t velocity, bool legato) {
        const int8_t old_note = this->get_last_note_number();
        if (legato && new_note == old_note)
            return;

        if (!legato)
            this->stop();
        this->output_wrapper->sendNoteOn(new_note, velocity, this->get_channel());
        if (legato && is_valid_note(old_note))
            this->output_wrapper->sendNoteOff(old_note, 0, this->get_channel());
        this->set_last_note_number(new_note);
    }

    virtual void process() override {
        BaseOutput::process();

        if (should_go_off()) {
            int8_t note_number = get_last_note_number();
            Debug_printf("\t\tgoes off note\t%i\t(%s), ", note_number, get_note_name_c(note_number));
            //Serial.printf("Sending note off for node %i on note_number %i chan %i\n", i, o->get_note_number(), o->get_channel());
            if (is_enabled() && is_valid_note(note_number)) {
                output_wrapper->sendNoteOff(note_number, 0, get_channel());
                set_last_note_number(NOTE_OFF);
                //this->went_off();
            }
        }
        if (this->is_enabled() && should_go_on()) {
            const bool legato = this->supports_legato()
                && (this->slide_requested || this->is_legato());
            if (!legato)
                this->stop();

            int8_t note_number = get_note_number();

            // limit note number to range of allowed notes

            //Serial.printf("Sending note on  for node %i on note_number %i chan %i\n", i, o->get_note_number(), o->get_channel());
            if (is_enabled() && is_valid_note(note_number)) {
                Debug_printf("\t\tMIDIBaseOutput#process: goes on note\t%i\t(%s) \n", note_number, get_note_name_c(note_number));
                this->held_event_value_3 = this->event_value_3;
                this->held_velocity = this->event_value_4;
                this->move_held_note(note_number, this->event_value_4, legato);
                this->has_gone_on = true;
            } else {
                this->stop();
            }
            //count += i;
        }
        this->reset();
    }

    virtual bool should_go_on() {
        if (this->event_value_1>0)
            return true;
        return false;
    }
    virtual bool should_go_off() {
        if (this->event_value_2>0)
            return true;
        return false;
    }
    virtual void went_on() {
        this->event_value_1 -= 1;
    }
    virtual void went_off() {
        this->event_value_2 -= 1;
    }

    // receive an event from a sequencer
    virtual void receive_event(int_fast8_t event_value_1, int_fast8_t event_value_2, int_fast8_t event_value_3, int_fast8_t event_value_4) override {
        this->event_value_1 += event_value_1;   // note ons?
        this->event_value_2 += event_value_2;   // note offs?
        this->event_value_3 = event_value_3;    // used for carrying note value
        this->event_value_4 = event_value_4;    // used for carrying velocity value
    }

    // forget the last message
    virtual void reset() {
        this->event_value_1 = this->event_value_2 = this->event_value_3 = this->event_value_4 = 0;
        this->slide_requested = false;
    }

    #ifdef ENABLE_STORAGE
        virtual void setup_saveable_settings() override {
            // inherit parent's settings
            BaseOutput::setup_saveable_settings();

            register_setting(
                new LSaveableSetting<int_fast8_t>(
                    "MIDI Channel",
                    "MIDIBaseOutput",
                    &this->channel,
                    [=](int_fast8_t value) -> void {
                        this->set_channel(value);
                    }, 
                    [=](void) -> int_fast8_t {
                        return this->channel;
                    }
                ), SL_SCOPE_PROJECT  // allow MIDI channel to be saved at scene or project level, since it's more of a preference setting than a performance setting
            );
        }
    #endif
};


// an output that tracks MIDI drum triggers
class MIDIDrumOutput : public MIDIBaseOutput {
    public:
    MIDIDrumOutput(const char *label, IMIDINoteAndCCTarget *output_wrapper, int_fast8_t note_number, int_fast8_t channel = GM_CHANNEL_DRUMS) 
        : MIDIBaseOutput(label, output_wrapper, note_number, channel) {
    }
};


#ifdef ENABLE_SCALES
    #include "scales.h"
    
    // class that outputs full notes based on what's passed in
    // todo: make this and MIDINoteTriggerCountOutput inherit from each other so that they can share the same
    // quantisation and scale settings
    class MIDINoteOutput : public MIDIBaseOutput {

        protected:

        int_fast8_t octave = 3;
        int_fast8_t scale_root = SCALE_GLOBAL_ROOT;
        scale_index_t scale_number = SCALE_GLOBAL;
        quantise_mode_t quantise_mode = QUANTISE_MODE_NONE;
        bool legato = false;

        NOTE_LIMIT_MODE lowest_note_mode = NOTE_LIMIT_MODE::IGNORE;
        NOTE_LIMIT_MODE highest_note_mode = NOTE_LIMIT_MODE::IGNORE;
        int8_t lowest_note = MIDI_MIN_NOTE;
        int8_t highest_note = MIDI_MAX_NOTE;
        int8_t effective_lowest_note = MIDI_MIN_NOTE;
        int8_t effective_highest_note = MIDI_MAX_NOTE;

        virtual int8_t get_effective_lowest_note() {
            return min(effective_lowest_note, effective_highest_note);
        }
        virtual int8_t get_effective_highest_note() {
            return max(effective_highest_note, effective_lowest_note);
        }

        public:
        // Note limits and octave: public so controls outside the menu (e.g. knob pages) can use them.

        virtual void setLowestNote(int8_t note) {
            // don't allow lowest note to be set higher than highest note
            if (note > this->getHighestNote())
                note = this->getHighestNote();
            if (!is_valid_note(note)) 
                note = MIDI_MIN_NOTE;

            this->lowest_note = note;
        }
        virtual int8_t getLowestNote() {
            return this->lowest_note;
        }
        virtual NOTE_LIMIT_MODE getLowestNoteMode() {
            return lowest_note_mode;
        }
        // mode from NOTE_LIMIT_MODE enum (IGNORE or TRANSPOSE)
        virtual void setLowestNoteMode(NOTE_LIMIT_MODE mode) {
            this->lowest_note_mode = mode;
        }

        virtual void setHighestNote(int8_t note) {
            // don't allow highest note to be set lower than lowest note
            if (note < this->getLowestNote())
                note = this->getLowestNote();
            if (!is_valid_note(note)) 
                note = MIDI_MAX_NOTE;
            this->highest_note = note;
        }
        virtual int8_t getHighestNote() {
            return this->highest_note;
        }
        virtual NOTE_LIMIT_MODE getHighestNoteMode() {
            return this->highest_note_mode;
        }
        // mode from NOTE_LIMIT_MODE enum (IGNORE or TRANSPOSE)
        virtual void setHighestNoteMode(NOTE_LIMIT_MODE mode) {
            this->highest_note_mode = mode;
        }

        virtual bool supports_legato() const override {
            return true;
        }
        virtual bool is_legato() const override {
            return this->legato && this->supports_legato();
        }
        virtual void set_legato(bool legato) {
            this->legato = legato;
        }

        virtual int_fast8_t get_octave() {
            return this->octave;
        }
        // octaves added to each note before the limits apply; 0-10, as in the menu
        virtual void set_octave(int_fast8_t octave) {
            if (octave < 0)
                octave = 0;
            else if (octave > 10)
                octave = 10;
            this->octave = octave;
        }

        protected:


        #ifdef ENABLE_PARAMETERS
            ParameterList *parameters = nullptr;
        #endif

        public:

            //MIDINoteOutput(const char *label, IMIDINoteAndCCTarget *output_wrapper, int_fast8_t channel = 1, int_fast8_t scale_root = SCALE_ROOT_A, scale_index_t scale_number = SCALE_MAJOR, int_fast8_t octave = 3) 
            MIDINoteOutput(
                const char *label, 
                IMIDINoteAndCCTarget *output_wrapper, 
                int_fast8_t channel = 1, 
                int_fast8_t scale_root = SCALE_GLOBAL_ROOT, 
                scale_index_t scale_number = SCALE_GLOBAL,
                int_fast8_t octave = 3
            ) : MIDIBaseOutput(label, output_wrapper, NOTE_OFF, channel) 
            {
                this->scale_root = scale_root;
                this->scale_number = scale_number;
                this->octave = octave;
            }

            virtual int8_t get_note_to_play() {
                return this->event_value_3;
            }

            // Projects that quantise notes downstream (eg per-connection in a routing matrix) can define
            // SEQLIB_EXTERNAL_NOTE_QUANTISE to bypass this output's own quantiser and hide its controls.
            // Outputs whose note generation is defined in terms of scale/chord (eg FlexiArp) override this.
            virtual bool uses_own_quantiser() const {
                #ifdef SEQLIB_EXTERNAL_NOTE_QUANTISE
                    return false;
                #else
                    return true;
                #endif
            }
            // true if get_note_to_play() derives pitches from this output's scale/root settings
            virtual bool uses_scale_for_generation() const {
                return false;
            }

            virtual bool should_quantise_to_chord() {
                // TODO: this should check if we are in (this->quantise_mode == QUANTISE_MODE_CHORD), and if so
                // then check if a valid chord is set (by checking global chord, for arranger)

                if (this->quantise_mode == QUANTISE_MODE_CHORD && get_global_chord_identity().is_valid_chord())
                    return true;
                return false;
            }

            virtual int_fast8_t get_note_number() override {

                int8_t note_to_play = this->get_note_to_play();

                if (!is_valid_note(note_to_play))
                    return NOTE_OFF;

                note_to_play += this->octave * 12;

                note_to_play = apply_note_limits(
                    note_to_play, 
                    lowest_note_mode, 
                    highest_note_mode, 
                    get_effective_lowest_note(), 
                    get_effective_highest_note()
                );

                if (!is_valid_note(note_to_play))
                    return NOTE_OFF;

                if (!this->uses_own_quantiser() || !this->is_quantise())
                    // not quantising, so just return the note to play
                    return note_to_play;

                return this->get_quantiser().apply(note_to_play, this->get_harmony());
            }

            #ifdef ENABLE_SCALES
                // Work the held note's pitch out again with the new key or chord, and move it if it changed.
                virtual void requantise_held_note() override {
                    if (!this->is_enabled())
                        return;
                    const int8_t old_note = this->get_last_note_number();
                    if (!is_valid_note(old_note))
                        return;
                    if (!this->uses_own_quantiser())
                        return;
                    if (
                        !this->is_quantise()
                        && !this->uses_scale_for_generation()
                    )
                        return;

                    const int_fast8_t event_value_3 = this->event_value_3;
                    this->event_value_3 = this->held_event_value_3;
                    const int8_t new_note = this->get_note_number();
                    this->event_value_3 = event_value_3;

                    if (
                        !is_valid_note(new_note)
                        || new_note == old_note
                    )
                        return;
                    this->move_held_note(new_note, this->held_velocity, this->is_legato());
                }
            #endif

            scale_index_t get_scale_number() {
                return scale_number;
            }
            void set_scale_number(scale_index_t scale_number) {
                this->scale_number = scale_number;
            }

            // this output's key (the global one, where it's set to that) with the global chord
            harmony_t get_harmony() {
                harmony_t harmony;
                harmony.scale.root_note = this->get_effective_scale_root();
                harmony.scale.scale_number = this->get_effective_scale_number();
                harmony.chord = get_global_harmony().chord;
                return harmony;
            }
            // Chord mode goes to the nearest chord tone within an octave, or to the scale when no chord is set.
            quantiser_t get_quantiser() {
                quantiser_t quantiser;
                quantiser.mode = this->quantise_mode;
                quantiser.chord_range = 12;
                quantiser.drop_out_of_range = false;
                return quantiser;
            }

            virtual int8_t get_effective_scale_root() {
                int8_t effective_root = ::get_effective_scale_root(this->scale_root);

                return effective_root;
            }
            virtual scale_index_t get_effective_scale_number() {
                scale_index_t effective_scale = ::get_effective_scale_type(this->scale_number);

                return effective_scale;
            }

            int get_scale_root() {
                return this->scale_root;
            }
            void set_scale_root(int scale_root) {
                this->scale_root = scale_root;
                //base_note = scale_root * octave;
            }

            void set_note_mode(NOTE_LIMIT_MODE mode) {
                //this->note_mode = mode;
                this->set_quantise(mode == NOTE_LIMIT_MODE::TRANSPOSE);
            }
            NOTE_LIMIT_MODE get_note_mode() {
                //return this->note_mode;
                return this->is_quantise() ? NOTE_LIMIT_MODE::TRANSPOSE : NOTE_LIMIT_MODE::IGNORE;
            }

            void set_quantise_mode(quantise_mode_t mode) {
                this->quantise_mode = mode;
            }
            quantise_mode_t get_quantise_mode() const {
                return this->quantise_mode;
            }
            void set_quantise(bool v) {
                // Legacy API: true means scale-quantise.
                this->set_quantise_mode(v ? QUANTISE_MODE_SCALE : QUANTISE_MODE_NONE);
            }
            bool is_quantise() {
                //return this->note_mode==1;
                return this->quantise_mode != QUANTISE_MODE_NONE;
            }

            #ifdef ENABLE_SCREEN
                //FLASHMEM
                virtual void make_menu_items(Menu *menu, int index, const char *group_name = "Output nodes") override;

                virtual const char* get_menu_type_name() const { return "Note"; }
                virtual bool is_menu_scrollable() const { return false; }

                #ifdef ENABLE_SCALES
                    virtual void add_scale_menu_items(Menu *menu);
                    virtual void add_status_menu_items(Menu *menu);
                #endif
                virtual void add_note_limit_menu_items(Menu *menu);
                virtual void add_midi_settings_menu_items(Menu *menu);
            #endif

            #ifdef ENABLE_PARAMETERS
                virtual ParameterList *get_parameters() override {
                    if (this->parameters!=nullptr)
                        return this->parameters;

                    ParameterList *parameters = MIDIBaseOutput::get_parameters();
                    if (parameters == nullptr) {
                        parameters = new ParameterList();
                    }
                    this->parameters = parameters;

                    parameters->add(new ProxyNoteParameter<int8_t>(
                        "Lowest note",
                        &this->lowest_note,
                        &this->effective_lowest_note,
                        MIDI_MIN_NOTE,
                        MIDI_MAX_NOTE
                    ));

                    parameters->add(new ProxyNoteParameter<int8_t>(
                        "Highest note",
                        &this->highest_note,
                        &this->effective_highest_note,
                        MIDI_MIN_NOTE,
                        MIDI_MAX_NOTE
                    ));

                    return parameters;
                }
            #endif

            #ifdef ENABLE_STORAGE
                virtual void add_note_limit_saveable_settings() {
                    register_setting(
                        new VarSetting<int8_t>(
                            "Lowest note",
                            "MIDINoteOutput",
                            &this->lowest_note
                        ), SL_SCOPE_SCENE | SL_SCOPE_CLIP
                    );

                    register_setting(
                        new VarSetting<int8_t>(
                            "Highest note",
                            "MIDINoteOutput",
                            &this->highest_note
                        ), SL_SCOPE_SCENE | SL_SCOPE_CLIP
                    );

                    register_setting(
                        new VarSetting<NOTE_LIMIT_MODE>(
                            "Lowest note mode",
                            "MIDINoteOutput",
                            &this->lowest_note_mode
                        ), SL_SCOPE_SCENE | SL_SCOPE_CLIP
                    );

                    register_setting(
                        new VarSetting<NOTE_LIMIT_MODE>(
                            "Highest note mode",
                            "MIDINoteOutput",
                            &this->highest_note_mode
                        ), SL_SCOPE_SCENE | SL_SCOPE_CLIP
                    );
                }

                virtual void setup_saveable_settings() override {
                    // inherit parent's settings
                    MIDIBaseOutput::setup_saveable_settings();

                    register_setting(
                        new LSaveableSetting<int8_t>(
                            "Quantise Mode",
                            "MIDINoteOutput",
                            nullptr,
                            [=](int8_t value) -> void {
                                this->set_quantise_mode((quantise_mode_t)constrain((int)value, (int)QUANTISE_MODE_NONE, (int)QUANTISE_MODE_CHORD));
                            },
                            [=](void) -> int8_t {
                                return (int8_t)this->get_quantise_mode();
                            }
                        ), SL_SCOPE_SCENE | SL_SCOPE_CLIP
                    );

                    register_setting(
                        new LSaveableSetting<bool>(
                            "Quantise",
                            "MIDINoteOutput",
                            nullptr,
                            [=](bool value) -> void {
                                // "Quantise Mode" is saved too: loading this mustn't turn a chord mode back into scale
                                if (value && this->get_quantise_mode() != QUANTISE_MODE_NONE)
                                    return;
                                this->set_quantise(value);
                            },
                            [=](void) -> bool {
                                return this->get_quantise_mode() != QUANTISE_MODE_NONE;
                            }
                        ), SL_SCOPE_SCENE | SL_SCOPE_CLIP  // allow quantise state to be saved at scene level, since it's more of a performance setting than a preference setting
                    );

                    register_setting(
                        new VarSetting<int_fast8_t>(
                            "Octave",
                            "MIDINoteOutput",
                            &this->octave
                        ), SL_SCOPE_SCENE | SL_SCOPE_CLIP  // allow octave to be saved at scene level, since it's more of a performance setting than a preference setting
                    );

                    register_setting(
                        new LSaveableSetting<int_fast8_t>(
                            "Scale Root",
                            "MIDINoteOutput",
                            &this->scale_root,
                            [=](int_fast8_t value) -> void {
                                this->set_scale_root(value);
                            },
                            [=](void) -> int_fast8_t {
                                return this->get_scale_root();
                            }
                        ), SL_SCOPE_SCENE | SL_SCOPE_CLIP  // allow scale root to be saved at scene level, since it's more of a performance setting than a preference setting
                    );

                    register_setting(
                        new LSaveableSetting<scale_index_t>(
                            "Scale",
                            "MIDINoteOutput",
                            &this->scale_number,
                            [=](scale_index_t value) -> void {
                                this->set_scale_number(value);
                            },
                            [=](void) -> scale_index_t {
                                return this->get_scale_number();
                            }
                        ), SL_SCOPE_SCENE | SL_SCOPE_CLIP  // allow scale to be saved at scene level, since it's more of a performance setting than a preference setting
                    );

                    if (this->supports_legato()) {
                        register_setting(
                            new VarSetting<bool>(
                                "Legato",
                                "MIDINoteOutput",
                                &this->legato
                            ), SL_SCOPE_SCENE | SL_SCOPE_CLIP
                        );
                    }

                    this->add_note_limit_saveable_settings();
                }
            #endif
    };

    // todo: class that can output scale degrees - for use multiple times, one output per scale degree; driven
    // individually from different step triggers, for eg polyphonic arpegiator-ish outputs

#endif

void setup_output_processor_parameters();

