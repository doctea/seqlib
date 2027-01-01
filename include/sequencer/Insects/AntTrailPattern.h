// Ant Trail Probability Grid (Evolving Rhythm)

#pragma once

#ifndef FLASHMEM
    #define FLASHMEM
#endif

#include "shared_debug.h"
#include "debug.h"
#include "module_rng.h"
#include <LinkedList.h>
#include "../Base/Patterns.h"
#include "../Base/Sequencer.h"
#include <bpm.h>

#ifdef ENABLE_STORAGE
    #include "outputs/SeqlibSaveableSettings.h"
#endif

#define SEQUENCE_LENGTH_STEPS 16
//const int LEN = SEQUENCE_LENGTH_STEPS;

class AntTrailPattern : public SimplePattern {
    public:

    float reinforce_factor = 0.02;
    float evaporation_factor = 0.005;
    float probability_grid[MAX_STEPS];

    // this pattern's own random source; its position is the number of times round the loop
    ModuleRng rng;

    // Start again from an even grid: the same seed then grows the same sequence.
    virtual void reseed(uint32_t seed) {
        this->rng.reseed(seed);
        for (int i = 0 ; i < MAX_STEPS ; i++) {
            probability_grid[i] = 0.5f;
        }
    }

    AntTrailPattern(GenericList<BaseOutput*> *available_outputs) : SimplePattern(available_outputs) {
        for (int i = 0 ; i < MAX_STEPS ; i++) {
            probability_grid[i] = 0.5f;
        }
    }

    virtual const char *get_summary() override {
        return "Ant Trail";
    }

    virtual void recalculate_pattern() {
        Serial_printf("Recalculating AntTrailPattern..\n", ticks);

        this->rng.advance();
        for (int i = 0 ; i < this->get_steps() ; i++) {
            float r = this->rng.unit(i);
            if (r < probability_grid[i]) {
                // trigger and reinforce
                probability_grid[i] += reinforce_factor;
                this->set_event_for_tick(i * TICKS_PER_STEP, 60, 127, 0);
            } else {
                // evaporate
                probability_grid[i] -= evaporation_factor;
                this->unset_event_for_tick(i * TICKS_PER_STEP);
            }
            probability_grid[i] = constrain(probability_grid[i], evaporation_factor, 1.0f);
        }
    }

    #if defined(ENABLE_SCREEN)
        virtual void create_menu_items(Menu *menu, int index, BaseSequencer *target_sequencer, int combine_settings = 0, const char *group_name = "Ant Trail") override;
    #endif

    #ifdef ENABLE_STORAGE
        virtual void add_saveable_settings(int pattern_index) override {
            SimplePattern::add_saveable_settings(pattern_index);

            register_setting(new LSaveableSetting<uint32_t>(
                "Seed",
                "AntTrailPattern",
                nullptr,
                [=](uint32_t value) -> void { this->rng.load_seed(value); },
                [=]() -> uint32_t { return this->rng.get_seed(); }
            ), SL_SCOPE_SCENE | SL_SCOPE_CLIP | SL_SCOPE_PROJECT);
        }
    #endif

    virtual void process_step(int step) override {
        // recalculate the pattern on the first step
        if (step % get_effective_steps() == 0)
            this->recalculate_pattern();

        SimplePattern::process_step(step);
    }
};