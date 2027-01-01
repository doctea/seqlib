#pragma once

#include "shared_debug.h"
#include "module_rng.h"
#include "Euclidian.h"
#include "Pattern.h"

class EuclidianSequencer : public SimpleSequencer
    #ifdef ENABLE_STORAGE
        , virtual public SHDynamic<34, 13>
    #endif
    {

    enum MutateEveryRule {
        NEVER,
        EVERY_TICK,
        EVERY_STEP,
        EVERY_BEAT,
        EVERY_BAR,
        EVERY_PHRASE
    };

    int seed = 0;
    uint32_t seed_identity = 0;
    bool add_identity_to_seed = false;
    uint_fast8_t mutate_minimum_pattern = 0;
    uint_fast8_t mutation_count = DEFAULT_MUTATION_COUNT, effective_mutation_count = DEFAULT_MUTATION_COUNT;
    bool    reset_before_mutate = true, 
            // mutate_enabled = true, 
            fills_enabled = true, 
            add_phrase_to_seed = true;
    //float global_density = 0.6666f;

    EuclidianSequencer::MutateEveryRule mutate_every = EuclidianSequencer::EVERY_TICK;

    bool seed_locked = false;
    uint32_t last_locked_seed = 0;

    // Per-instance density arrays (not shared between sequencer instances)
    float *instance_density;
    float *effective_instance_density;
    uint8_t number_density_groups = NUM_GLOBAL_DENSITY_GROUPS;
    uint8_t number_shuffle_patterns = NUMBER_SHUFFLE_PATTERNS;

    // Master density knob position (0-1, centre = groups as set); see euclidian_master_density_factor().
    // It multiplies every group's density, keeping their proportions.
    float master_density = 0.5f;
    float effective_master_density = 0.5f;

    #ifdef ENABLE_PARAMETERS
        ParameterList *seq_parameters = nullptr;
    #endif

    public:
    
    // constructor that doesn't care about the default pattern label prefix
    // pass desired number_patterns so that we can generate them at the same time
    EuclidianSequencer(
        GenericList<BaseOutput*> *available_outputs, 
        uint8_t number_patterns = 20,    // number of patterns to create
        uint8_t number_density_groups = NUM_GLOBAL_DENSITY_GROUPS   // number of density groups for this set of patterns
    ) : EuclidianSequencer(
        available_outputs,
        this->default_pattern_label_prefix,
        number_patterns,
        number_density_groups
    ) {}

    // pass desired number_patterns so that we can generate them at the same time
    EuclidianSequencer(
        GenericList<BaseOutput*> *available_outputs, 
        const char *default_pattern_label_prefix,
        uint8_t number_patterns = 20,    // number of patterns to create
        uint8_t number_density_groups = NUM_GLOBAL_DENSITY_GROUPS,   // number of density groups for this set of patterns
        uint8_t number_shuffle_patterns = NUMBER_SHUFFLE_PATTERNS   // number of shuffle groups for this set of patterns
    ) : SimpleSequencer(available_outputs, default_pattern_label_prefix) {

        #ifdef ENABLE_STORAGE
             this->set_path_segment("EuclidianSequencer");
        #endif

        this->number_density_groups = number_density_groups;
        #ifdef ENABLE_SHUFFLE
            this->number_shuffle_patterns = number_shuffle_patterns;
        #endif
        this->instance_density = new float[number_density_groups];
        this->effective_instance_density = new float[number_density_groups];

        for (int_fast8_t i = 0; i < number_density_groups; i++) {
            instance_density[i] = DEFAULT_DENSITY;
            effective_instance_density[i] = DEFAULT_DENSITY;
        }

        for (int_fast8_t i = 0 ; i < number_patterns ; i++) {
            // if (this->debug && Serial) {
            //     Serial.printf("EuclidianSequencer constructor creating EuclidianPattern %i; available_outputs is @%p (size %i)\n", i, available_outputs, available_outputs->size()); 
            //     Serial.flush();
            // }

            uint8_t density_group = i / (number_patterns / number_density_groups);
            #ifdef ENABLE_SHUFFLE
                int8_t shuffle_track = i % number_shuffle_patterns;
            #endif

            EuclidianPattern *p = new EuclidianPattern(
                available_outputs, 
                density_group
                #ifdef ENABLE_SHUFFLE
                    , shuffle_track
                #endif
            );
            #ifdef ENABLE_STORAGE
                 p->set_path_segment_fmt("pattern_%i", i);
            #endif
            this->add_pattern(p);
            p->set_density_source(this->instance_density, this->effective_instance_density);
            p->set_master_density_source(&this->effective_master_density);

            #ifdef ENABLE_SHUFFLE
                // for testing shuffled, make every other pattern shuffled
                // todo: remove this, make configurable
                //if (i%2==0) {
                //    this->patterns[i]->set_shuffled(true);
                //}
            #endif

            //this->patterns[i]->global_density = &this->global_density;
            // if (this->debug) Serial_flush();
        }
        if (this->debug) Debug_println("Exiting EuclidianSequencer constructor.");
    }
    virtual ~EuclidianSequencer() {};

    // parameters and settings
    float get_density(int8_t channel) {
        return instance_density[channel % number_density_groups];
    }
    void set_density(int8_t channel, float v) {
        instance_density[channel % number_density_groups] = v;
    }

    bool is_mutate_enabled() {
        return this->get_mutate_every() != NEVER;
    }
    MutateEveryRule get_mutate_every() {
        return this->mutate_every;
    }
    void set_mutate_every(MutateEveryRule v = EuclidianSequencer::EVERY_TICK) {
        this->mutate_every = v;
    }
    bool toggle_mutate_enabled() {
        set_mutate_every(
            is_mutate_enabled() ? 
            EuclidianSequencer::NEVER : 
            EuclidianSequencer::EVERY_TICK
        );
        return is_mutate_enabled();
    }

    uint8_t get_mutate_maximum_pattern() {
        return this->patterns->size();
    }

    int_fast8_t get_effective_mutation_count() {
        return effective_mutation_count;
    }
    void set_mutation_count(int_fast8_t v) {
        this->mutation_count = v;
    }
    int_fast8_t get_mutation_count() {
        return this->mutation_count;
    }

    bool should_reset_before_mutate() {
        return this->reset_before_mutate;
    }
    void set_reset_before_mutate(bool v = true) {
        this->reset_before_mutate = v;
    }

    bool is_fills_enabled() {
        return this->fills_enabled;
    }
    void set_fills_enabled(bool v = true) {
        this->fills_enabled = v;
    }

    bool is_add_phrase_enabled() {
        return this->add_phrase_to_seed;
    }
    void set_add_phrase_enabled(bool v = true) {
        this->add_phrase_to_seed = v;
    }

    // The master multiplier as set (ignoring modulation), e.g. for showing it on knobs.
    float get_master_density_factor() const {
        return euclidian_master_density_factor(this->master_density);
    }

    bool is_euclidian_seed_lock() const {
        return this->seed_locked;
    }
    void set_euclidian_seed_lock(bool v = true) {
        if (!is_euclidian_seed_lock() && v)
            this->last_locked_seed = get_seed_phrase();
        this->seed_locked = v;
    }

    uint32_t get_seed_phrase() const {
        if (this->is_euclidian_seed_lock()) return last_locked_seed;

        return independent_progression
            ? get_progression_tick() / TICKS_PER_PHRASE 
            : (uint32_t)BPM_CURRENT_PHRASE;
    }
    
    void set_seed_identity(uint32_t identity) {
        this->seed_identity = identity;
    }
    bool is_add_identity_enabled() {
        return this->add_identity_to_seed;
    }
    void set_add_identity_enabled(bool enabled = true) {
        this->add_identity_to_seed = enabled;
    }

    int get_euclidian_seed() {
        return get_euclidian_seed_for(get_seed_phrase());
    }
    // the seed the mutations use for a given seed phrase
    int get_euclidian_seed_for(uint32_t seed_phrase) {
        return (uint32_t)seed + (is_add_phrase_enabled() ? seed_phrase : 0u)
            + (is_add_identity_enabled() ? seed_identity : 0u);
    }

    // The variation is the seed phrase the mutations come from: get_seed_phrase(). These bring a
    // stored one back (e.g. Session clips): apply_variation() replays its mutations now, and
    // set_locked_seed() keeps a seed-locked sequencer on it.
    void apply_variation(uint32_t seed_phrase) {
        mutate_from_seed_phrase(seed_phrase);
    }
    void set_locked_seed(uint32_t seed_phrase) {
        this->last_locked_seed = seed_phrase;
    }
    void set_euclidian_seed(int seed) {
        const uint32_t seed_phrase = get_seed_phrase();
        this->seed = (uint32_t)seed - (is_add_phrase_enabled() ? seed_phrase : 0u)
            - (is_add_identity_enabled() ? seed_identity : 0u);
    }
    
    // tell all patterns what their default arguments are
    void initialise_patterns();

    // reset all patterns to their default parameters, with optional force param to ignore locked status
    void reset_patterns(bool force = false) {
        //if (Serial) Serial.println("reset_patterns!");
        for (uint_fast8_t i = 0 ; i < this->get_number_patterns() ; i++) {
            reset_pattern(i, false);
        }
    }
    // reset pattern X to its default parameter 
    void reset_pattern(uint_fast8_t i, bool force = false) {
        EuclidianPattern *p = (EuclidianPattern*)this->get_pattern(i);
        if (force || !p->is_locked()) {
            p->restore_default_arguments();
            // Defer the recompute; pattern data will be updated from loop().
            p->mark_dirty();
        }
    }

    virtual void on_tick(int tick) override {

        #ifdef SEQLIB_MUTATE_EVERY_TICK
            bool should_mutate = 
                this->mutate_every == EVERY_TICK
                || (this->mutate_every == EVERY_STEP && is_bpm_on_sixteenth(tick, 1))
                || (this->mutate_every == EVERY_BEAT && is_bpm_on_beat(tick, 1))
                || (this->mutate_every == EVERY_BAR && is_bpm_on_bar(tick, 1))
                || (this->mutate_every == EVERY_PHRASE && is_bpm_on_phrase(tick, 1));

            if (should_mutate) {
                // uint_fast8_t tick_of_step = tick % TICKS_PER_STEP;
                // if (tick_of_step==(uint_fast8_t)(TICKS_PER_STEP-1)) {
                    for (uint_fast8_t i = 0 ; i < this->get_number_patterns() ; i++) {
                        if (!this->get_pattern(i)->is_locked()) {
                            //if (Serial) Serial.println("mutate every tick!");
                            // Mark dirty so make_euclid() runs in loop() rather than the ISR.
                            ((EuclidianPattern*)this->get_pattern(i))->mark_dirty();
                        }
                    }
                // }
            }
        #endif

        // call base on_tick to trigger the appropriate callbacks for the current tick, step, beat, bar, and phrase
        BaseSequencer::on_tick(tick);

        for (uint_fast8_t i = 0 ; i < this->get_number_patterns() ; i++) {
            this->get_pattern(i)->process_tick(tick);
        }
    };

    virtual void on_step(int step) override {
        //Serial.printf("EuclidianSequencer::do_step(%i)\n", step);

        // At bar/phrase boundaries, on_bar() and on_phrase() fire before on_step() within the same
        // ISR call (see BaseSequencer::on_tick).  Those callbacks call mutate()/do_bar_fill() which
        // only mark_dirty() rather than calling make_euclid() immediately (the deferral-to-loop()
        // optimisation).  Without this flush the first step of the new bar fires events against the
        // stale pattern, producing incorrect notes/kicks.
        //
        // We therefore flush any pending recomputes here at bar boundaries so patterns are up-to-date
        // before process_step() consults them.  The cost is identical to what was accepted before the
        // deferral was introduced: one make_euclid() per dirty pattern, once per bar.
        //
        // To revert to fully-deferred behaviour (never in ISR): remove this block and accept that
        // bar-boundary mutations will take effect one loop() iteration late.
        if (step % STEPS_PER_BAR == 0) {
            do_deferred_recomputes();
        }

        for (uint_fast8_t i = 0 ; i < this->get_number_patterns() ; i++) {
            #ifdef ENABLE_SHUFFLE
                if (!is_shuffle_enabled() || (is_shuffle_enabled() && !this->get_pattern(i)->is_shuffled())) {
                    // only process patterns that aren't shuffled
                    this->get_pattern(i)->process_step(step);
                }
            #else
                this->get_pattern(i)->process_step(step);
            #endif
        }
    };

    virtual void on_step_end(int step) override {
        //Serial.printf("EuclidianSequencer::do_step_end_dispatch(%i)\n", step);
        for (uint_fast8_t i = 0 ; i < this->get_number_patterns() ; i++) {
            #ifdef ENABLE_SHUFFLE
                if (!is_shuffle_enabled() || (is_shuffle_enabled() && !this->get_pattern(i)->is_shuffled())) {
                    // only process patterns that aren't shuffled
                    this->get_pattern(i)->process_step_end(step);
                }
            #else
                this->get_pattern(i)->process_step_end(step);
            #endif
        }
    }

    #ifdef ENABLE_SHUFFLE
        virtual void on_step_shuffled(int8_t track, int step) override {
            if (!is_shuffle_enabled()) return;

            for (uint_fast8_t i = 0 ; i < this->get_number_patterns() ; i++) {
                if (this->get_pattern(i)->is_shuffled() && this->get_pattern(i)->get_shuffle_track()==track) {
                    // only process patterns that are shuffled and match the shuffle track
                    this->get_pattern(i)->process_step_shuffled(step);
                }
            }
        };

        // virtual void on_step_end_shuffled(int8_t track, int step) override {
        //     if (!is_shuffle_enabled()) return;

        //     for (uint_fast8_t i = 0 ; i < this->get_number_patterns() ; i++) {
        //         if (this->get_pattern(i)->is_shuffled() && this->get_pattern(i)->get_shuffle_track()==track) {
        //             if (Serial && this->debug) Serial.printf("\t\tEuclidianSequencer at tick %i, received on_step_end_shuffled(%i, %i) callback for shuffled track %i\n", ticks, track, step, track);
        //             this->get_pattern(i)->process_step_end(step);
        //         }
        //     }
        // }
    #endif
    virtual void on_beat(int beat) override {

    };
    virtual void on_bar(int bar) override {
        if (fills_enabled && bar == BARS_PER_PHRASE - 1) {
            do_bar_fill(bar);
        }
        if (independent_progression) do_deferred_recomputes();
    };

    virtual void on_phrase(int phrase) override {
        do_phrase_mutations(phrase);
    };

    void do_phrase_mutations(int phrase) {
        (void)phrase;
        mutate_from_seed_phrase(get_seed_phrase());
    }

    enum RngLane : uint8_t { LANE_MUTATE_PATTERN, LANE_MUTATE_ROLL, LANE_FILL_ROTATE, LANE_FILL_PULSES };

    // This sequencer's random source for a seed phrase. Built afresh from the seed each time, so there
    // is no state to disturb. The identity picks a separate sequence rather than being added to the
    // seed: added, identity 2 would play what identity 1 plays a phrase later.
    ModuleRng get_rng_for(uint32_t seed_phrase) const {
        return ModuleRng(
            (uint32_t)seed + (add_phrase_to_seed ? seed_phrase : 0u),
            add_identity_to_seed ? seed_identity : 0u
        );
    }

    void mutate_from_seed_phrase(uint32_t seed_phrase) {
        if (!is_mutate_enabled()) return;
        if (reset_before_mutate)
            reset_patterns();
        const ModuleRng rng = get_rng_for(seed_phrase);

        uint_fast8_t effective_mutation_count = this->get_effective_mutation_count();

        uint8_t first_mutation_pattern = mutate_minimum_pattern % this->get_number_patterns();
        uint8_t last_mutation_pattern = constrain(
            this->get_mutate_maximum_pattern() + 1,
            (uint8_t)0, 
            this->get_number_patterns()
        );

        for (uint_fast8_t i = 0 ; i < effective_mutation_count ; i++) {

            // pick a random pattern within the mutation range, and how to mutate it
            uint_fast8_t ran = rng.range_at(i, first_mutation_pattern, last_mutation_pattern, LANE_MUTATE_PATTERN);

            if (!((EuclidianPattern*)this->get_pattern(ran))->is_locked()) {
                ((EuclidianPattern*)this->get_pattern(ran))->mutate(rng.range_at(i, 0, 100, LANE_MUTATE_ROLL));
            }
        }
    }

    void do_bar_fill(int bar) {
        const ModuleRng rng = get_rng_for(get_seed_phrase());
        uint_fast8_t effective_mutation_count = this->get_effective_mutation_count();

        uint8_t first_mutation_pattern = mutate_minimum_pattern % this->get_number_patterns();
        uint8_t last_mutation_pattern = constrain(
            this->get_mutate_maximum_pattern() + 1,
            (uint8_t)0, 
            this->get_number_patterns()
        );

        for (uint_fast8_t i = 0 ; i < effective_mutation_count ; i++) {

            uint_fast8_t ran = rng.range_at(i, first_mutation_pattern, last_mutation_pattern, LANE_FILL_ROTATE);
            EuclidianPattern *random_pattern = ( EuclidianPattern *)this->get_pattern(ran);

            // apply a rotation randomisation by adding 2 to the current rotation
            if (!random_pattern->is_locked()) {
                random_pattern->set_rotation(random_pattern->get_rotation() + 2);
                random_pattern->mark_dirty();
            }
        }

        for (uint_fast8_t i = 0 ; i < effective_mutation_count ; i++) {

            uint_fast8_t ran = rng.range_at(i, first_mutation_pattern, last_mutation_pattern, LANE_FILL_PULSES);
            EuclidianPattern *random_pattern = ( EuclidianPattern *)this->get_pattern(ran);

            // apply a pulses randomisation by rotating and attempting to double pulses
            // if the number of pulses exceeds the number of steps, reduce it by a factor of 8
            if (!random_pattern->is_locked()) {
                random_pattern->set_rotation(random_pattern->get_rotation() * 2);
                if (random_pattern->get_pulses() > random_pattern->get_steps())
                    random_pattern->set_pulses(random_pattern->get_pulses() / 8);
                random_pattern->mark_dirty();
            }
        }
    }

    
    #if defined(ENABLE_PARAMETERS)
        virtual ParameterList *getParameters() override;
    #endif

    // Call from loop() (never from ISR) to perform any pending make_euclid() recomputes.
    virtual void do_deferred_recomputes() override {
        for (uint_fast8_t i = 0; i < this->get_number_patterns(); i++) {
            ((EuclidianPattern*)this->get_pattern(i))->do_deferred_recompute();
        }
    }

    #if defined(ENABLE_SCREEN)
        // FLASHMEM
        // virtual void make_menu_items(Menu *menu) override {
        //     this->make_menu_items(menu, 0);
        // }
        //FLASHMEM
        virtual void make_menu_items(
            Menu *menu, 
            int combine_pages = 
                Euclidian::CombinePageOption::COMBINE_LOCKS_WITH_CIRCLE 
                | Euclidian::CombinePageOption::COMBINE_MODULATION_WITH_MUTATION 
                | Euclidian::CombinePageOption::COMBINE_PATTERN_MODULATION_WITH_PATTERN, 
            const char *group_name = "Euclidian"
        );
        // the page with the global density controls, for "Go to" jumps (e.g. Session's knob pages)
        page_t *densities_menu_page = nullptr;
        //FLASHMEM
        virtual void create_menu_euclidian_mutation(
            Euclidian::CombinePageOption combine_setting, 
            const char *group_name = "Euclidian"
        );
    #endif

    #ifdef ENABLE_STORAGE
        // The densities load (or a snapshot applies them) straight into instance_density and
        // master_density, but the patterns use the effective copies, which the ProxyParameters only
        // update later from loop(). Copy them across now and recompute the patterns, so the loaded
        // densities are heard straight away instead of at the next mutation (or never, while frozen).
        // Modulation is added back on top by the parameters' next update.
        virtual void on_after_load() override {
            SimpleSequencer::on_after_load();
            for (uint_fast8_t i = 0; i < this->number_density_groups; i++) {
                this->effective_instance_density[i] = this->instance_density[i];
            }
            this->effective_master_density = this->master_density;
            for (uint_fast8_t i = 0; i < this->get_number_patterns(); i++) {
                ((EuclidianPattern*)this->get_pattern(i))->on_after_load();
            }
        }

        virtual void setup_saveable_settings() override {
            // inherit parent's settings
            BaseSequencer::setup_saveable_settings();

            for (uint8_t i = 0 ; i < number_density_groups ; i++) {
                char label[32];
                snprintf(label, sizeof(label), "Global Density %d", i);
                register_setting(
                    new VarSetting<float>(label, "Euclidian", &this->instance_density[i]),
                    SL_SCOPE_SCENE | SL_SCOPE_CLIP | SL_SCOPE_PROJECT
                );
            }
            register_setting(
                new VarSetting<float>("Master Density", "Euclidian", &this->master_density),
                SL_SCOPE_SCENE | SL_SCOPE_CLIP | SL_SCOPE_PROJECT
            );
            // register_setting(
            //     new VarSetting<bool>("Mutate Enabled", "Euclidian", &this->mutate_enabled),
            //     SL_SCOPE_SCENE | SL_SCOPE_PROJECT  // allow mutate enabled state to be saved at scene or project level, since it's more of a preference setting than a performance setting
            // );
            register_setting(
                new VarSetting<MutateEveryRule>("Mutate Every", "Euclidian", &this->mutate_every),
                SL_SCOPE_SCENE | SL_SCOPE_CLIP | SL_SCOPE_PROJECT  // allow mutate every state to be saved at scene or project level, since it's more of a preference setting than a performance setting
            );
            register_setting(
                new VarSetting<bool>("Reset Before Mutate", "Euclidian", &this->reset_before_mutate),
                SL_SCOPE_SCENE | SL_SCOPE_CLIP | SL_SCOPE_PROJECT  // allow reset before mutate state to be saved at scene or project level, since it's more of a preference setting than a performance setting
            );
            register_setting(
                new VarSetting<bool>("Add Phrase To Seed", "Euclidian", &this->add_phrase_to_seed),
                SL_SCOPE_SCENE | SL_SCOPE_CLIP | SL_SCOPE_PROJECT  // allow add phrase to seed state to be saved at scene or project level, since it's more of a preference setting than a performance setting
            );
            register_setting(
                new VarSetting<bool>("Add Identity To Seed", "Euclidian", &this->add_identity_to_seed),
                SL_SCOPE_SCENE | SL_SCOPE_CLIP | SL_SCOPE_PROJECT
            );
            register_setting(
                new VarSetting<bool>("Fills Enabled", "Euclidian", &this->fills_enabled),
                SL_SCOPE_SCENE | SL_SCOPE_CLIP | SL_SCOPE_PROJECT  // allow fills enabled state to be saved at scene or project level, since it's more of a preference setting than a performance setting
            );
            register_setting(
                new VarSetting<int>("Seed", "Euclidian", &this->seed),
                SL_SCOPE_SCENE | SL_SCOPE_CLIP | SL_SCOPE_PROJECT  // allow seed state to be saved at scene or project level, since it's more of a preference setting than a performance setting
            );
            register_setting(
                new VarSetting<uint_fast8_t>("Mutation Count", "Euclidian", &this->mutation_count),
                SL_SCOPE_SCENE | SL_SCOPE_CLIP | SL_SCOPE_PROJECT  // allow mutation count state to be saved at scene or project level, since it's more of a preference setting than a performance setting
            );
        }
    #endif
};
