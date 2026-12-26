#pragma once

#define QUICKJUMP_NODES_THRESHOLD 4 // don't bother creating a QuickJump page if there are fewer than this many nodes

//#include "Config.h"

#include "output.h"
#include "envelopes.h"
#include <GenericList.h>

#ifdef ENABLE_SCALES
    #include "scales.h"
#endif

// holds individual output nodes and processes them (eg queries them for the pitch and sends note on/offs)
class BaseOutputProcessor 
    #ifdef ENABLE_STORAGE
        : virtual public SHDynamic<4, 6>  // 1-2 output children; 8+ settings
    #endif
    {
    bool enabled = true;

    public:
        virtual void process() = 0;

        virtual bool is_enabled() {
            return this->enabled;
        }
        virtual void set_enabled(bool v = true) {
            this->enabled = v;
        }

        #ifdef ENABLE_STORAGE
            virtual void setup_saveable_settings() {
                register_setting(new LSaveableSetting<bool>(
                        "Output enabled",
                        "BaseOutputProcessor",
                        &this->enabled,
                        [=](bool v) { this->set_enabled(v); },
                        [=]() -> bool { return this->is_enabled(); }
                    ), SL_SCOPE_SCENE | SL_SCOPE_CLIP | SL_SCOPE_PROJECT  // allow enabled state to be saved at scene or project level, since it's more of a preference setting than a performance setting
                );
            }
        #endif

        #ifdef ENABLE_SCALES
        virtual void notify_harmony_changed(const scale_identity_t&scale, const chord_identity_t& chord) = 0;
        #endif

        virtual BaseOutput *get_output_for_label(const char *label) = 0;
        virtual GenericList<BaseOutput*> *get_available_outputs() = 0;

        virtual void loop() = 0;
        virtual void on_bar(uint32_t bar_number) {};
        virtual void on_phrase(uint32_t phrase_number) {};
        virtual void on_restart() {}

         // configure target sequencer to use the output nodes held by this OutputProcessor
};

//#include "envelopes.h"

// handles MIDI output; 
// possibly todo: move MIDIOutputWrapper stuff out of usb_midi_clocker and into a library and use that here?
class MIDIOutputProcessor : public BaseOutputProcessor 
    #ifdef ENABLE_STORAGE
        , virtual public SHDynamic<26, 12>  // 26 output children; 8+ settings
    #endif
    {
    public:

    GenericList<BaseOutput*> *nodes = new GenericList<BaseOutput*>();
    IMIDINoteAndCCTarget *output_target = nullptr;

    MIDIOutputProcessor(IMIDINoteAndCCTarget *output_target) : BaseOutputProcessor(), output_target(output_target) {
        #ifdef ENABLE_STORAGE
            set_path_segment("MIDIOutputProcessor");
        #endif
    }
    virtual void addNode(BaseOutput* node) {
        this->nodes->add(node);
    }
    virtual void addDrumNode(const char *label, byte note_number) {
        this->addNode(new MIDIDrumOutput(label, this->output_target, note_number));
    }

    virtual BaseOutput *get_output_for_label(const char *label) override {
        for (auto* o : *this->nodes) {
            if (o->matches_label(label))
                return o;
        }
        return nullptr;
    }

    virtual GenericList<BaseOutput*> *get_available_outputs() override {
        return this->nodes;
    }

    #ifdef ENABLE_SCALES
        // Off by default. When on, a change of key or chord moves notes that are already held to
        // their new pitches, as Penfield's MIDI matrix does for the notes it routes. Leave it off
        // where something downstream already does that (Penfield). The move happens at the next
        // process(), and outputs that start or end a note that time are left alone.
        bool requantise_held_notes = false;
        bool requantise_due = false;

        void set_requantise_held_notes(bool requantise) {
            this->requantise_held_notes = requantise;
        }
        bool is_requantise_held_notes() {
            return this->requantise_held_notes;
        }

        void requantise_held_notes_if_due() {
            if (!this->requantise_due)
                return;
            this->requantise_due = false;
            for (auto* o : *this->nodes) {
                if (o == nullptr)
                    continue;
                if (
                    o->should_go_on()
                    || o->should_go_off()
                )
                    continue;
                o->requantise_held_note();
            }
        }
    #endif

    // ask all the nodes to do their thing; send the results out to our output device
    virtual void process() {
        Debug_println("process-->");
        #ifdef ENABLE_SCALES
            this->requantise_held_notes_if_due();
        #endif
        //static int count = 0;
        //midi->sendNoteOff(35 + count, 0, 1);
        /*for (int i = 0 ; i < this->nodes.size() ; i++) {
            BaseOutput *n = this->nodes.get(i);
            n->stop();
        }*/
        //count = 0;
        unsigned _i = 0;
        for (auto* o : *this->nodes) {
            Debug_printf("\tnode %i\n", _i);
            o->process();
            Debug_println();
            ++_i;
        }
        /*if (count>0) {
            Debug_printf("sending combo note %i\n", count);
            midi->sendNoteOn(35 + count, 127, 1);
            //count = 35;
        }*/

        for (auto* node : *this->nodes) {
            node->reset();
        }

        Debug_println(".end.");
    }

    virtual void loop() {
        for (auto* o : *this->nodes) {
            Debug_printf("\tnode\n");
            if (o!=nullptr)
                o->loop();
            Debug_println();
        }
    }

    virtual void on_bar(uint32_t bar_number) {
        for (auto* o : *this->nodes) {
            if (o!=nullptr)
                o->on_bar(bar_number);
        }
    };

    virtual void on_phrase(uint32_t phrase_number) {
        for (auto* o : *this->nodes) {
            if (o!=nullptr)
                o->on_phrase(phrase_number);
        }
    };

    virtual void on_restart() {
        for (auto* o : *this->nodes) {
            if (o!=nullptr)
                o->on_restart();
        }
    }

    #ifdef ENABLE_SCALES
        virtual void notify_harmony_changed(const scale_identity_t&scale, const chord_identity_t& chord) {
            for (auto* o : *this->nodes) {
                if (o!=nullptr)
                    o->notify_harmony_changed(scale, chord);
            }
            if (this->requantise_held_notes)
                this->requantise_due = true;
        }
    #endif

    // configure target sequencer to use the output nodes held by this OutputProcessor
    // requires patterns and nodes to have already been created?
    FLASHMEM
    virtual void configure_sequencer(BaseSequencer *sequencer) {
        #ifdef DEBUG_ENVELOPES
            sequencer->configure_pattern_output(11, this->nodes->get(11));
        #else
            unsigned _i = 0;
            for (auto* node : *this->nodes) {
                sequencer->configure_pattern_output(_i, node);
                ++_i;
            }
        #endif
    }

    #ifdef ENABLE_PARAMETERS
        FLASHMEM
        virtual void setup_parameters() {
            for (auto* node : *this->nodes) {
                //Serial.printf("MIDIOutputProcessor#setup_parameters processing item...\n");
                //Serial_flush();
                parameter_manager->addParameters(node->get_parameters());
            }
        }
    #endif

    #ifdef ENABLE_SCREEN
        //FLASHMEM
        virtual void create_menu_items(bool combine_pages = false, const char *page_name = "Enable outputs", const char *group_name = "Output nodes");
    #endif

    #ifdef ENABLE_STORAGE
        virtual void setup_saveable_settings() override {
            // inherit parent's settings
            BaseOutputProcessor::setup_saveable_settings();

            // register all of the output nodes
            for (auto* o : *this->nodes) {
                if (o==nullptr) continue;
                register_child(o);
            }
        }
    #endif
};


class HalfDrumKitMIDIOutputProcessor : public MIDIOutputProcessor {
    public:
        HalfDrumKitMIDIOutputProcessor(IMIDINoteAndCCTarget *output_target) : MIDIOutputProcessor(output_target) {
            this->addDrumNode("Kick",          GM_NOTE_ELECTRIC_BASS_DRUM);
            //this->addDrumNode("HiTom",         GM_NOTE_HIGH_TOM);
            //this->addDrumNode("LoTom",         GM_NOTE_LOW_TOM);
            this->addDrumNode("Stick",         GM_NOTE_SIDE_STICK);
            this->addDrumNode("Snare",         GM_NOTE_ELECTRIC_SNARE);
            this->addDrumNode("Cymbal 1",      GM_NOTE_CRASH_CYMBAL_1);
            //this->addDrumNode("Tamb",          GM_NOTE_TAMBOURINE);
            //this->addDrumNode("HiTom",         GM_NOTE_HIGH_TOM);
            //this->addDrumNode("LoTom",         GM_NOTE_LOW_TOM);
            this->addDrumNode("Clap",          GM_NOTE_HAND_CLAP);

            this->addDrumNode("PHH",           GM_NOTE_PEDAL_HI_HAT);
            this->addDrumNode("OHH",           GM_NOTE_OPEN_HI_HAT);
            this->addDrumNode("CHH",           GM_NOTE_CLOSED_HI_HAT);
            #ifdef ENABLE_ENVELOPES
                this->addNode(new EnvelopeOutput("Cymbal 2", output_target,    GM_NOTE_CRASH_CYMBAL_2, MUSO_CV_CHANNEL, MUSO_CC_CV_1));
                //this->addNode(new EnvelopeOutput("Splash", output_target,    GM_NOTE_SPLASH_CYMBAL,  MUSO_CV_CHANNEL, MUSO_CC_CV_2));
                //this->addNode(new EnvelopeOutput("Vibra", output_target,     GM_NOTE_VIBRA_SLAP,     MUSO_CV_CHANNEL, MUSO_CC_CV_3));
                //this->addNode(new EnvelopeOutput("Ride Bell", output_target, GM_NOTE_RIDE_BELL,      MUSO_CV_CHANNEL, MUSO_CC_CV_4));
                //this->addNode(new EnvelopeOutput("Ride Cymbal", output_target, GM_NOTE_RIDE_CYMBAL_1,MUSO_CV_CHANNEL, MUSO_CC_CV_5));*/
            #else
                this->addDrumNode("Cymbal 2",      GM_NOTE_CRASH_CYMBAL_2); // todo: turn these into something like an EnvelopeOutput?
                //this->addDrumNode("Splash",        GM_NOTE_SPLASH_CYMBAL);  // todo: turn these into something like an EnvelopeOutput?
                //this->addDrumNode("Vibra",         GM_NOTE_VIBRA_SLAP);     // todo: turn these into something like an EnvelopeOutput?
                //this->addDrumNode("Ride Bell",     GM_NOTE_RIDE_BELL);      // todo: turn these into something like an EnvelopeOutput?
                //this->addDrumNode("Ride Cymbal",   GM_NOTE_RIDE_CYMBAL_1);  // todo: turn these into something like an EnvelopeOutput?
            #endif
    
            #ifdef ENABLE_SCALES
                //this->addNode(new MIDINoteTriggerCountOutput("Bass", this->nodes, output_target));
                //this->nodes->get(this->nodes->size()-1)->disabled = false;
                //this->nodes->get(0)->is_ = false;
            #endif
        }
};


class FullDrumKitMIDIOutputProcessor : public MIDIOutputProcessor {
    public:
        FullDrumKitMIDIOutputProcessor(IMIDINoteAndCCTarget *output_target) : MIDIOutputProcessor(output_target) {
            this->addDrumNode("Kick",          GM_NOTE_ELECTRIC_BASS_DRUM);
            this->addDrumNode("Stick",         GM_NOTE_SIDE_STICK);
            this->addDrumNode("Clap",          GM_NOTE_HAND_CLAP);
            this->addDrumNode("Snare",         GM_NOTE_ELECTRIC_SNARE);
            this->addDrumNode("Cymbal 1",      GM_NOTE_CRASH_CYMBAL_1);
            this->addDrumNode("Tamb",          GM_NOTE_TAMBOURINE);
            this->addDrumNode("HiTom",         GM_NOTE_HIGH_TOM);
            this->addDrumNode("LoTom",         GM_NOTE_LOW_TOM);
            this->addDrumNode("PHH",           GM_NOTE_PEDAL_HI_HAT);
            this->addDrumNode("OHH",           GM_NOTE_OPEN_HI_HAT);
            this->addDrumNode("CHH",           GM_NOTE_CLOSED_HI_HAT);
            #ifdef ENABLE_ENVELOPES
                this->addNode(new EnvelopeOutput("Cymbal 2",    output_target, GM_NOTE_CRASH_CYMBAL_2, MUSO_CV_CHANNEL, MUSO_CC_CV_1));
                this->addNode(new EnvelopeOutput("Splash",      output_target, GM_NOTE_SPLASH_CYMBAL,  MUSO_CV_CHANNEL, MUSO_CC_CV_2));
                this->addNode(new EnvelopeOutput("Vibra",       output_target, GM_NOTE_VIBRA_SLAP,     MUSO_CV_CHANNEL, MUSO_CC_CV_3));
                this->addNode(new EnvelopeOutput("Ride Bell",   output_target, GM_NOTE_RIDE_BELL,      MUSO_CV_CHANNEL, MUSO_CC_CV_4));
                this->addNode(new EnvelopeOutput("Ride Cymbal", output_target, GM_NOTE_RIDE_CYMBAL_1,  MUSO_CV_CHANNEL, MUSO_CC_CV_5));
            #else
                this->addDrumNode("Cymbal 2",      GM_NOTE_CRASH_CYMBAL_2); // todo: turn these into something like an EnvelopeOutput?
                this->addDrumNode("Splash",        GM_NOTE_SPLASH_CYMBAL);  // todo: turn these into something like an EnvelopeOutput?
                this->addDrumNode("Vibra",         GM_NOTE_VIBRA_SLAP);     // todo: turn these into something like an EnvelopeOutput?
                this->addDrumNode("Ride Bell",     GM_NOTE_RIDE_BELL);      // todo: turn these into something like an EnvelopeOutput?
                this->addDrumNode("Ride Cymbal",   GM_NOTE_RIDE_CYMBAL_1);  // todo: turn these into something like an EnvelopeOutput?
            #endif 
        }
};

#ifdef ENABLE_SCALES
    #include "scales.h"
    class FullDrumKitAndBassMIDIOutputProcessor : public FullDrumKitMIDIOutputProcessor {
        public:
            FullDrumKitAndBassMIDIOutputProcessor(IMIDINoteAndCCTarget *output_target) : FullDrumKitMIDIOutputProcessor(output_target) {
                this->addNode(
                    new MIDINoteTriggerCountOutput(
                        "Bass", 
                        output_target, 
                        this->nodes,
                        3,      // midi channel
                        0,      // start_count_at 
                        -1,     // finish_count_at 
                        1       // octave shift of 1
                    )
                );
            }
    };

    class FullDrumKitAndBassAndChordsMIDIOutputProcessor : public FullDrumKitAndBassMIDIOutputProcessor {
        public:
            FullDrumKitAndBassAndChordsMIDIOutputProcessor(IMIDINoteAndCCTarget *output_target) : FullDrumKitAndBassMIDIOutputProcessor(output_target) {
                this->addNode(
                    new MIDINoteOutput(
                        "Melody",
                        output_target,
                        1
                    )
                );
                this->addNode(
                    new MIDIChordGeneratorOutput(
                        "Chords",
                        output_target,
                        2
                    )
                );
            }
    };

    class BassAndChordsAndMelodyMIDIOutputProcessor : public MIDIOutputProcessor {
        public:
            BassAndChordsAndMelodyMIDIOutputProcessor(IMIDINoteAndCCTarget *output_target) : MIDIOutputProcessor(output_target) {
                this->addNode(
                    new MIDINoteTriggerCountOutput(
                        "Bass", 
                        output_target, 
                        this->nodes,
                        1
                    )
                );
                this->addNode(
                    new MIDINoteOutput(
                        "Melody",
                        output_target,
                        2
                    )
                );
                this->addNode(
                    new MIDIChordGeneratorOutput(
                        "Chords",
                        output_target,
                        3
                    )
                );
            }
    };

#endif


void setup_output(IMIDINoteAndCCTarget *output_target, MIDIOutputProcessor *processor = nullptr);

//extern MIDIOutputWrapper *output_wrapper;
extern MIDIOutputProcessor *output_processor;

