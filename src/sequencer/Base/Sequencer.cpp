#include "shared_debug.h"
#include "sequencer/Base/Sequencer.h"
#include "sequencer/Base/Patterns.h"
#include <debug.h>
#ifdef ENABLE_SCREEN
    #include "menu_messages.h"      // from mymenu, which is only a dependency when there is a screen
#endif

#ifdef ENABLE_SHUFFLE
    #include "sequencer/shuffle.h"
    ShufflePatternWrapperManager shuffle_pattern_wrapper(NUMBER_SHUFFLE_PATTERNS);
#endif

void SimpleSequencer::on_tick(int tick) {
    BaseSequencer::on_tick(tick);

    for (size_t i = 0 ; i < this->get_number_patterns() ; i++) {
        this->get_pattern(i)->process_tick(tick);
    }
};

void BaseSequencer::release_outputs() {
    for (uint16_t i = 0; i < get_number_patterns(); i++) {
        SimplePattern *pattern = get_pattern(i);
        if (pattern != nullptr && pattern->note_held) {
            pattern->trigger_off_for_step(-1);
            pattern->note_held = false;
        }
    }
}

void BaseSequencer::configure_pattern_output(int index, BaseOutput *output) {
    if (index >= (int)this->get_number_patterns()) {
        String message = String("Attempted to configure pattern with invalid index ") + String(index);
        #ifdef ENABLE_SCREEN
            messages_log_add(message);
        #endif
        Debug_printf("BaseSequencer::configure_pattern_output(%i, %p) gives %s\n", index, output, message.c_str());
        return;
    }
    SimplePattern *p = this->get_pattern(index);
    if (p!=nullptr)
        p->set_output(output);
}

#ifdef ENABLE_SCREEN
    #include "mymenu/menuitems_sequencer.h"
    void BaseSequencer::make_menu_items(Menu *menu, int combine_pages, const char *group_name) {
        menu->add_page(group_name, C_WHITE, true, group_name);
        for (size_t i = 0 ; i < this->get_number_patterns() ; i++) {
            char label[MENU_C_MAX];
            snprintf(label, MENU_C_MAX, "%s%i", this->get_default_pattern_label_prefix(), (int)i + SEQLIB_FIRST_PATTERN_NUMBER);
            menu->add(new PatternDisplay(label, this->get_pattern(i)));
            this->get_pattern(i)->set_colour(menu->get_next_colour());
        }

        for (size_t i = 0 ; i < this->get_number_patterns() ; i++) {
            //Serial.printf("adding controls for pattern %i..\n", i);
            BasePattern *p = (BasePattern *)this->get_pattern(i);

            const int pages_before = menu->get_number_pages();
            p->create_menu_items(menu, i, this, combine_pages, group_name);
            if (menu->get_number_pages() > pages_before)
                p->menu_page = menu->get_page(pages_before);
        }
    }
#endif

#ifdef ENABLE_PARAMETERS
    ParameterList* BaseSequencer::getParameters() {
        return nullptr;
    }
    // todo: is this necessary?
    FloatParameter* BaseSequencer::getParameterByName(const char *name) {
        ParameterList *params = this->getParameters();
        if (params==nullptr)
            return nullptr;
        for (auto* p : *params) {
            if (p!=nullptr && strcmp(p->label, name)==0)
                return p;
        }
        return nullptr;
    }
#endif

int freeRam();

#ifdef ENABLE_STORAGE
    void BaseSequencer::setup_saveable_settings() {
        ISaveableSettingHost::setup_saveable_settings();

        Serial_printf("\n=== BaseSequencer::setup_saveable_settings() for sequencer %p aka %s with %i patterns, free ram is %u ...\n", this, this->get_path_segment(), this->get_number_patterns(), freeRam()); Serial_flush();
        const size_t pattern_count = this->get_number_patterns();
        bool seen_unnamed = false;
        for (uint_fast8_t i = 0 ; i < pattern_count ; i++) {
            //if (Serial) Serial.printf("BaseSequencer::setup_saveable_settings() for pattern [%i/%i]...\n", i+1, pattern_count); Serial.flush();
            BasePattern *p = this->get_pattern(i);
            if (p==nullptr) {
                Serial_printf("\tWARN: pattern %i is nullptr!\n", i); Serial_flush();
                continue;
            }
            // if (Serial) Serial.printf("    register_child(pattern[%u]) before: %u\n", (unsigned)i, freeRam());
            // Patterns that haven't named themselves would all save under the same path. The first keeps
            // the empty name, so existing files still load; the rest are named by number.
            const char *segment = p->get_path_segment();
            if (segment == nullptr || segment[0] == '\0') {
                if (seen_unnamed) p->set_path_segment_fmt("pattern_%i", (int)i);
                seen_unnamed = true;
            }
            register_child(p);
            p->add_saveable_settings(i);
            // if (Serial) Serial.printf("    register_child(pattern[%u]) after: %u\n", (unsigned)i, freeRam());
        }
        Serial_printf("... BaseSequencer::setup_saveable_settings() done for sequencer %p, free ram is %u\n", this, freeRam()); Serial_flush();
        
        Serial_printf("... BaseSequencer::setup_saveable_settings() after doing settings, free ram is %u\n\n", freeRam()); Serial_flush();

        #ifdef ENABLE_PARAMETERS
            // register parameters for this output
            Serial_printf("BaseSequencer::setup_saveable_settings() registering parameters for sequencer %p, free ram is %u\n", this, freeRam()); Serial_flush();
            ParameterList *parameters = this->getParameters();
            if (parameters!=nullptr) {
                for (auto* param : *parameters) {
                    register_child(param);
                }
            }
            Serial_printf("... BaseSequencer::setup_saveable_settings() done registering parameters for sequencer %p, free ram is %u\n", this, freeRam()); Serial_flush();
        #endif
        
        Serial_printf("=== BaseSequencer::setup_saveable_settings() done for sequencer  %p, free ram is %u\n\n", this, freeRam()); Serial_flush();
        Serial_flush();
    }
#endif

void SimpleSequencer::on_step(int step) {
    for (auto* p : *this->patterns) {
        #ifdef ENABLE_SHUFFLE
            if (!is_shuffle_enabled() || !p->is_shuffled()) {
                p->process_step(step);
            }
        #else
            if (p!=nullptr)
                p->process_step(step);
        #endif
    }
};

void SimpleSequencer::on_step_end(int step) {
    for (auto* p : *this->patterns) {
        #ifdef ENABLE_SHUFFLE
            if (!is_shuffle_enabled() || !p->is_shuffled()) {
                if (p!=nullptr)
                    p->process_step_end(step);
            }
        #else
            if (p!=nullptr)
                p->process_step_end(step);
        #endif
    }
}

#ifdef ENABLE_SHUFFLE
    void SimpleSequencer::on_step_shuffled(int8_t track, int step) {
        if (!is_shuffle_enabled()) return;

        for (auto* p : *this->patterns) {
            if (p!=nullptr && p->is_shuffled() && p->get_shuffle_track()==track) {
                //if (Serial) Serial.printf("at tick %i, received on_step_shuffled(%i, %i) callback for shuffled track %i\n", ticks, track, step, track);
                ((SimplePattern*)p)->process_step_shuffled(step);
            }
        }
    };

    // void SimpleSequencer::on_step_end_shuffled(int8_t track, int step) {
    //     if (!is_shuffle_enabled()) return;

    //     for (auto* p : *this->patterns) {
    //         if (p!=nullptr && p->is_shuffled() && p->get_shuffle_track()==track) {
    //             p->process_step_end(step);
    //         }
    //     }
    // }
#endif