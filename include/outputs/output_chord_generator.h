#pragma once

#include "output_midi.h"
#include "chord_player.h"
#include "notetracker.h"
#include "chord_modulation_parameters.h"

// Output that consumes note events and renders full chords.
#ifdef ENABLE_SCALES
class MIDIChordGeneratorOutput : public MIDINoteOutput {
    public:
    NoteTracker sent_notes;     // the chord's notes, and what each was sent as after the octave and limits
    bool chord_modulation_parameters_added = false;

    int8_t map_output_note(int8_t source_note) {
        if (!is_valid_note(source_note)) {
            return NOTE_OFF;
        }

        int8_t mapped_note = apply_note_limits(
            source_note,
            this->lowest_note_mode,
            this->highest_note_mode,
            this->get_effective_lowest_note(),
            this->get_effective_highest_note()
        );

        return is_valid_note(mapped_note) ? mapped_note : NOTE_OFF;
    }

    void emit_limited_note_off(int8_t source_note, uint8_t velocity) {

        source_note += this->octave * 12;

        if (!is_valid_note(source_note)) {
            return;
        }

        const int8_t finished_note = this->sent_notes.release(source_note);
        if (is_valid_note(finished_note))
            this->output_wrapper->sendNoteOff(finished_note, velocity, this->get_channel());
    }

    void emit_limited_note_on(int8_t source_note, uint8_t velocity) {

        source_note += this->octave * 12;

        if (!is_valid_note(source_note) || !this->enabled) {
            return;
        }

        // Ensure a re-trigger from the same source note cannot leak refcounts.
        this->emit_limited_note_off(source_note, 0);

        int8_t mapped_note = this->map_output_note(source_note);
        if (!is_valid_note(mapped_note)) {
            return;
        }

        if (!this->sent_notes.is_sounding(mapped_note))
            this->output_wrapper->sendNoteOn(mapped_note, velocity, this->get_channel());
        this->sent_notes.press(source_note, mapped_note);
    }

    ChordPlayer chord_player = ChordPlayer(
        [=](int8_t channel, int8_t note, int8_t velocity) -> void {
            this->emit_limited_note_on(note, velocity);
        },
        [=](int8_t channel, int8_t note, int8_t velocity) -> void {
            this->emit_limited_note_off(note, velocity);
        }
    );

    MIDIChordGeneratorOutput(const char *label, IMIDINoteAndCCTarget *output_wrapper, int_fast8_t channel = 1)
        : MIDINoteOutput(label, output_wrapper, channel) {
        this->chord_player.set_play_chords(true);
        this->chord_player.set_quantise(true);
        this->chord_player.set_selected_chord(CHORD::TRIAD);
    }

    virtual void set_enabled(bool state) override {
        if (this->enabled && !state) {
            this->chord_player.stop_all();
            this->sent_notes.clear_held();
        }
        BaseOutput::set_enabled(state);
    }

    // chords are built from the scale by the chord player, so harmony settings are intrinsic here
    virtual bool uses_own_quantiser() const override {
        return true;
    }

    // the chord player always ends one chord before starting the next
    virtual bool supports_legato() const override {
        return false;
    }

    virtual void process() override {
        BaseOutput::process();

        if (!this->enabled) {
            this->reset();
            return;
        }

        // todo: should probably move this logic into get_note_number?
        const int8_t note = is_valid_note(this->event_value_3) ? this->event_value_3 : conductor->get_chord_root();
        const int8_t velocity = constrain((int)this->event_value_4, 0, MIDI_MAX_VELOCITY);

        if (this->event_value_2 > 0) {
            this->chord_player.trigger_off_for_pitch_because_changed(note, velocity);
        }

        if (this->event_value_1 > 0 && is_valid_note(note)) {
            this->held_event_value_3 = this->event_value_3;
            this->held_velocity = velocity;
            this->chord_player.trigger_on_for_pitch(note, velocity, this->chord_player.get_selected_chord(), this->chord_player.get_inversion());
        }

        this->reset();
    }

    // The key or chord changed: move the held chord, keeping the notes it shares with the new one.
    virtual void requantise_held_note() override {
        if (!this->enabled)
            return;
        if (!is_valid_note(this->chord_player.current_note))
            return;

        int8_t pitch = conductor->get_chord_root();
        if (is_valid_note(this->held_event_value_3))
            pitch = this->held_event_value_3;
        if (!is_valid_note(pitch))
            return;
        if (!this->chord_player.is_playing_chord) {
            // a single note: play it again (trigger_on_for_pitch quantises it and stops the old one)
            this->chord_player.trigger_on_for_pitch(
                pitch,
                this->held_velocity,
                this->chord_player.get_selected_chord(),
                this->chord_player.get_inversion()
            );
            return;
        }
        if (this->chord_player.is_quantise())
            pitch = snap_pitch(pitch, this->chord_player.get_harmony().scale_tones());
        // in a scale without seven notes, that might not be a note that chords are built on
        pitch = snap_pitch(pitch, this->chord_player.get_harmony().chord_scale_tones());
        this->chord_player.change_chord_keeping_held_notes(
            pitch,
            this->chord_player.get_selected_chord(),
            this->chord_player.get_inversion(),
            this->held_velocity
        );
        this->chord_player.current_note = pitch;
    }

    #ifdef ENABLE_SCREEN
        virtual const char* get_menu_type_name() const override { return "Chord"; }
        virtual bool is_menu_scrollable() const override { return true; }
        virtual void add_scale_menu_items(Menu *menu) override {
            // 
            for (auto* label : {"Scale / Key", "Quantise / chords"}) {
                MenuItem *item = this->chord_player_menu_items->get_and_remove_by_label(label);
                if (item != nullptr) {
                    item->flags.show_header = false;
                    menu->add(item);
                }
            }
        }
        virtual void add_status_menu_items(Menu *menu) override { (void)menu; }

        MenuItemList *chord_player_menu_items = nullptr;
        virtual void make_menu_items(Menu *menu, int index, const char *group_name = "Output nodes") override {

            // get the chord player menu items first, so that we can re-insert them at the 
            // consistent positions via the add_XXX_menu_items() functions
            this->chord_player_menu_items = this->chord_player.make_menu_items();

            MIDINoteOutput::make_menu_items(menu, index, group_name);

            // anything that is left in the chord_player_menu_items list is not already added
            // and can be added to the menu now
            for (auto* item : *chord_player_menu_items) {
                menu->add(item);
            }
        }
    #endif

    #ifdef ENABLE_PARAMETERS
        virtual ParameterList *get_parameters() override {
            ParameterList *parameters = MIDINoteOutput::get_parameters();
            if (!this->chord_modulation_parameters_added && parameters != nullptr) {
                add_chord_modulation_parameters(parameters, &this->chord_player);
                this->chord_modulation_parameters_added = true;
            }
            return parameters;
        }
    #endif

    #ifdef ENABLE_STORAGE
        virtual void setup_saveable_settings() override {
            MIDINoteOutput::setup_saveable_settings();
            register_child(&chord_player);
        }
    #endif
};

using MIDIChordOutput = MIDIChordGeneratorOutput;
#endif
