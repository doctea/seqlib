#pragma once

#include "shared_debug.h"
#include "Euclidian.h"
#include "direct_controls.h"
#include <cstdint>

#define DENSITY_GROUP_NONE -1

class EuclidianPattern : public SimplePattern, public DirectControlHost
    #ifdef ENABLE_STORAGE
        , virtual public SHDynamic<3, 10>
    #endif
    {
    public:

    bool initialised = false;
    volatile bool needs_recompute = false;
    // uint32_t last_mutation_at = 0;
    // virtual uint32_t get_last_mutation_at() { return last_mutation_at; }

    arguments_t arguments;
    arguments_t last_arguments;
    arguments_t default_arguments;
    arguments_t used_arguments;
    arguments_t last_post_arguments;
    int maximum_steps = TIME_SIG_MAX_STEPS_PER_BAR;

    int8_t global_density_group = DENSITY_GROUP_NONE;
    float *p_effective_density = nullptr;   // points to owning sequencer's per-instance effective density array
    float *p_effective_master_density = nullptr;    // owning sequencer's master multiplier for all groups

    void set_master_density_source(float *effective_master_density) {
        this->p_effective_master_density = effective_master_density;
    }

    void set_density_source(float *density, float *effective_density) {
        Debug_printf("EuclidianPattern::set_density_source() density=%p, effective_density=%p\n", density, effective_density);
        this->p_effective_density = effective_density;
    }

    EuclidianPattern(
            GenericList<BaseOutput*> *available_outputs, 
            int8_t global_density_group, 
            #ifdef ENABLE_SHUFFLE
                int8_t shuffle_track = 0, 
            #endif
            int steps = MAX_STEPS, 
            int pulses = 0, 
            int rotation = -1, 
            int duration = -1, 
            int tie_on = -1
        ) : SimplePattern(
            available_outputs
            #ifdef ENABLE_SHUFFLE
                , shuffle_track
            #endif
        ) {
            default_arguments.steps = steps;
            default_arguments.pulses = pulses;
            default_arguments.rotation = rotation;
            default_arguments.duration = duration;
            default_arguments.tie_on = tie_on;

            this->maximum_steps = steps > 0 ? steps : default_arguments.steps;

            this->set_global_density_group(global_density_group);
            set_arguments(&default_arguments);
            make_euclid();
        }
    virtual ~EuclidianPattern() {};

    virtual void restore_default_arguments() override {
        this->set_arguments(&this->default_arguments);
    }
    virtual void store_current_arguments_as_default() override {
        set_default_arguments(&this->arguments);
    }

    virtual void set_default_arguments(
        int_fast8_t steps = SEQUENCE_LENGTH_STEPS,
        int_fast8_t pulses = 0,
        int_fast8_t rotation = 1,
        int_fast8_t duration = 2,
        int_fast8_t tie_on = -1
    ) {
        default_arguments.steps = steps;
        default_arguments.pulses = pulses;
        default_arguments.rotation = rotation;
        default_arguments.duration = duration;
        default_arguments.tie_on = tie_on;

        set_default_arguments(&default_arguments);
    }
    virtual void set_default_arguments(arguments_t *default_arguments_to_use) {
        memcpy(&this->default_arguments, default_arguments_to_use, sizeof(arguments_t));
        set_arguments(&this->default_arguments);
    }
    virtual void set_arguments(arguments_t *arguments_to_use) {
        memcpy(&this->arguments, arguments_to_use, sizeof(arguments_t));
        memcpy(&this->used_arguments, arguments_to_use, sizeof(arguments_t));
    }

    virtual const char *get_summary() override {
        static char summary[32];
        snprintf(summary, 32, 
            "%-2i/%-2i+%-2i", // [%c]",
            last_arguments.steps, last_arguments.pulses, last_arguments.rotation
            //this->query_note_on_for_step(BPM_CURRENT_STEP_OF_BAR) ? 'X' : ' '
        );
        return summary;
    }

    virtual float get_global_density() {
        if (this->global_density_group == DENSITY_GROUP_NONE)
            return DEFAULT_DENSITY;
        if (this->p_effective_density == nullptr)
            return DEFAULT_DENSITY;
        float density = this->p_effective_density[this->global_density_group % NUM_GLOBAL_DENSITY_GROUPS];
        // the master multiplier scales every group, keeping their proportions
        if (this->p_effective_master_density != nullptr)
            density *= euclidian_master_density_factor(*this->p_effective_master_density);
        return density;
    }
    virtual int8_t get_global_density_group() {
        return this->global_density_group;
    }
    virtual void set_global_density_group(int8_t channel) {
        if (channel >= 0)
            this->global_density_group = channel % NUM_GLOBAL_DENSITY_GROUPS;
        else
            this->global_density_group = DENSITY_GROUP_NONE;
    }

    static constexpr size_t direct_control_count = 4;
    size_t get_direct_control_count() const override { return direct_control_count; }
    const DirectControl* get_direct_control(size_t index) const override;
    const char* get_direct_control_host_label() override { return this->get_output_label(); }

    // Mark this pattern as needing a make_euclid() call, to be serviced later from loop() rather than the ISR.
    void mark_dirty() {
        needs_recompute = true;
    }

    // Call from loop() (outside the ISR) to apply any pending make_euclid() recompute.
    // A frozen pattern holds its recompute until it is unlocked; a locked (not frozen) one still
    // recomputes, so modulation keeps applying on top of its locked base values.
    void do_deferred_recompute() {
        if (needs_recompute && !this->is_frozen()) {
            needs_recompute = false;
            make_euclid();
        }
    }

    // Set by direct edits made while locked: they only change the saved values until unlock.
    bool edited_while_locked = false;

    virtual void set_locked(bool v = true) override {
        const bool unlocking = this->is_locked() && !v;
        SimplePattern::set_locked(v);
        if (unlocking && this->edited_while_locked) {
            this->edited_while_locked = false;
            this->set_arguments(&this->default_arguments);
            this->mark_dirty();
        }
    }

    FLASHMEM
    virtual void make_euclid(bool force = false) {
        if (!force && this->is_frozen()) {
            //if (Serial) { Serial.println("pattern is locked, skipping make_euclid"); Serial.flush(); }
            return;
        }
        //if (Serial) Serial.println("make_euclid.."); Serial.flush();
        //Serial.printf("used_arguments is %p, global_density points to %p\n", &used_arguments, global_density);
        this->used_arguments.effective_euclidian_density = this->get_global_density();

        if (initialised && 0==memcmp(&this->used_arguments, &this->last_arguments, sizeof(arguments_t))) {
            Debug_println("nothing changed, don't do anything");
            // nothing changed, dont do anything
            return;
        }

        // todo: we actually need to store the post-density 'effective' values too so that the UI can display them?

        int_fast8_t original_pulses = this->used_arguments.pulses;
        float multiplier = 1.5f*(MINIMUM_DENSITY + this->used_arguments.effective_euclidian_density);
        int_fast8_t temp_pulses = 0.5f + (((float)original_pulses) * multiplier);
        //int_fast8_t temp_pulses = original_pulses;    // for disabling density for testing purposes

        if (used_arguments.steps > maximum_steps) {
            //messages_log_add(String("arguments.steps (") + String(arguments.steps) + String(") is more than maximum steps (") + String(maximum_steps) + String(")"));
            maximum_steps = used_arguments.steps;
        }

        this->last_post_arguments.steps = used_arguments.steps;
        this->last_post_arguments.pulses = temp_pulses;
        this->last_post_arguments.rotation = used_arguments.rotation;
        this->last_post_arguments.duration = used_arguments.duration;
        this->last_post_arguments.effective_euclidian_density = used_arguments.effective_euclidian_density;
        this->last_post_arguments.tie_on = used_arguments.tie_on;

        // limit the number of pulses to the current number of steps
        temp_pulses = constrain(temp_pulses, 0, this->used_arguments.steps);

        int bucket = 0;
        for (int_fast8_t i = 0 ; i < this->used_arguments.steps ; i++) {
            int_fast8_t rotation = this->used_arguments.rotation;
            //int new_i = ((used_arguments.steps - rotation) + i) % used_arguments.steps;
            int_fast8_t new_i = (rotation + i) % used_arguments.steps;
            bucket += temp_pulses;
            if (bucket >= this->used_arguments.steps) {
                bucket -= this->used_arguments.steps;
                this->set_event_for_tick(new_i * TICKS_PER_STEP);
            } else {
                this->unset_event_for_tick(new_i * TICKS_PER_STEP);
            }
        }

        memcpy(&this->last_arguments, &this->used_arguments, sizeof(arguments_t));

        // this->last_updated_at = millis();
    }

    // rotate the pattern around specifed number of steps -- 
    // this is done during make_euclid now, but perhaps this function will come in useful elsewhere
    /*void rotate_pattern(int rotate) {
        //unsigned long rotate_time = millis();
        bool temp_pattern[steps];
        int offset = steps - rotate;
        for (int i = 0 ; i < steps ; i++) {
            //stored[i] = p->stored[abs( (i + offset) % p->steps )];
            temp_pattern[i] = this->query_note_on_for_tick(
                (abs( (i + offset) % steps) * ticks_per_step)
            );
        }
        for (int i = 0 ; i < steps ; i++) {
            if (temp_pattern[i])
                this->set_event_for_tick(i * ticks_per_step);
            else 
                this->unset_event_for_tick(i * ticks_per_step);
        }
    }*/

    // roll: 0-99, chosen by the caller (the sequencer owns the random source)
    virtual void mutate(int r) {
        if (this->is_locked()) {
            //if (Serial) { Serial.println("pattern is locked, skipping mutate"); Serial.flush(); }
            return;
        }
        //if (Serial) Serial.println("mutate the pattern!");
        if (r > 50) {
            if (r > 75) {
                this->set_pulses(this->get_pulses() + 1);
            } else {
                this->set_pulses(this->get_pulses() - 1);
            }
        } else if (r < 25) {
            this->set_rotation(this->get_rotation() + 1);
        } else if (r > 25) {
            this->set_pulses(this->get_pulses() * 2);
        } else {
            this->set_pulses(this->get_pulses() / 2);
        }
        if (this->get_pulses() >= this->get_steps() || this->get_pulses() <= 0) {
            this->set_pulses(1);
        }
        //r = random(this->steps/2, this->maximum_steps);
        //this->arguments.steps = r;
        // Defer make_euclid() to loop() so it doesn't block the ISR.
        this->mark_dirty();
    }

    virtual int8_t get_effective_steps() override {
        // When frozen, return the step count that make_euclid() last actually computed,
        // not the (possibly modulation-modified) used_arguments.steps.
        return this->is_frozen() ? this->last_arguments.steps : this->used_arguments.steps;
        // TODO: i think this is where we want to hook in the 'polymeter reset' mode, so 
        // that the sequencer only modulos around the first X steps of the pattern, rather than the full length;
        // but so that make_euclid still computes the full pattern length.
        // maybe we want a separate 'effective_steps' variable that is set by the polymeter reset mode, and
        // is used by make_euclid.
        // further TODO: thought; maybe we want to have a 'start at' step for the polymeter reset mode, so
        // that we can have a 7/4 pattern that starts at step 2, for example, so that the first step of the bar 
        // is actually step 2 of the pattern.  effectively "windowing" the pattern to a subset of its steps, 
        // but still allowing the full pattern to be computed by make_euclid.
        //
        // do we actually need a three-way toggle? (or even 4-way?!)
        // - polymeter reset off (default) - use the full pattern length, as computed by make_euclid
        // - polymeter reset on, playback pattern length, as decided by get_step_for_tick which currently calls get_effective_steps
        // - use the global time signature length for make_euclid calculation
        // - use the global time signature length for playback pattern length
        // orrrr do we need like, two different length settings, set independently, with extra setting on each to tell them to mirror?
        // - so, eg, generate length = 8, playback length = 7
        //           effective generate length = [generate length|pattern length|global bar length]
        //           effective playback length = [playback length|pattern length|global bar length]
    }
    virtual int8_t get_steps() override {
        return this->arguments.steps;
    }
    virtual void set_steps(int8_t steps) override {
        this->arguments.steps = steps;
        this->used_arguments.steps = steps;
    }
    virtual int8_t get_pulses() {
        return this->arguments.pulses;
    }
    virtual void set_pulses(int8_t pulses) {
        this->arguments.pulses = pulses;
        this->used_arguments.pulses = pulses;
    }
    virtual int8_t get_rotation() {
        return this->arguments.rotation;
    }
    virtual void set_rotation(int8_t rotation) {
        this->arguments.rotation = rotation;
        this->used_arguments.rotation = rotation;
    }
    virtual int8_t get_duration() {
        return this->arguments.duration;
    }
    virtual void set_duration(int8_t duration) {
        this->arguments.duration = duration;
        this->used_arguments.duration = duration;
    }

    virtual int8_t get_tick_duration() override {
        // When frozen, use the duration that was last actually applied by make_euclid().
        const int8_t dur = this->is_frozen() ? this->last_arguments.duration : this->used_arguments.duration;
        if (dur<=0) {
            // @@TODO: solve this, as it still happens...
            //Serial.printf("EuclidianPattern::get_tick_duration got a negative duration!: dur=%i, locked is %i\n", dur, this->is_locked());
        }
        return max(dur, (int8_t)1);
    }

    // virtual int8_t get_velocity() override {
    //     //return this->query_note_on_for_step(BPM_CURRENT_STEP_OF_BAR) ? DEFAULT_VELOCITY : 0;
    //     // add some accenting based on where in the bar we are, to make it sound more interesting?
    //     // start with a simple version that just accents the first beat of the bar, then we can experiment with more complex accent patterns later if we want to
    //     int default_velocity = 96;

    //     if (is_bpm_on_phrase(ticks)) {
    //         return MIDI_MAX_VELOCITY; //127;
    //     } else if (is_bpm_on_half_phrase(ticks)) {
    //         return 115;
    //     } else if (is_bpm_on_beat(ticks) && BPM_CURRENT_BEAT_OF_BAR % 3 == 0) {
    //         return 110;
    //     } else {
    //         //return (int)((float)DEFAULT_VELOCITY * 0.75);
    //         return default_velocity + random(-8, 8);
    //     }
    // }

    #ifdef ENABLE_SCREEN
        //FLASHMEM
        virtual void create_menu_items(
            Menu *menu, 
            int index, 
            BaseSequencer *target_sequencer, 
            int combine_settings = (Euclidian::CombinePageOption::COMBINE_NONE), 
            const char *group_name = "Euclidian") override;
    #endif
    
    #if defined(ENABLE_PARAMETERS)
        virtual ParameterList *getParameters(unsigned int i) override;
    #endif

    #ifdef ENABLE_STORAGE

        // TODO: maybe we only want to do this if the pattern has actually had its values changed during the load..?
        void recalculate_after_load() override {
            // the load setters only write `arguments`; `used_arguments` is normally refreshed from it
            // by the ProxyParameters, so mirror it here to recompute from the values just loaded.
            memcpy(&this->used_arguments, &this->arguments, sizeof(arguments_t));
            this->needs_recompute = false;
            this->make_euclid();
        }

        virtual void add_saveable_settings(int pattern_index) override {
            SimplePattern::add_saveable_settings(pattern_index);

            // Setter lambdas keep default_arguments in sync with arguments on load, so the
            // menu controls (which now read/write default_arguments) show the correct values
            // after a project/scene is loaded.
            register_setting(new LSaveableSetting<int_fast8_t>("steps", "EuclidianPattern", &this->default_arguments.steps,
                [this](int_fast8_t v) { this->arguments.steps = v; this->default_arguments.steps = v; }
            ), SL_SCOPE_SCENE | SL_SCOPE_CLIP | SL_SCOPE_PROJECT, true);
            register_setting(new VarSetting<int8_t>("global_density_group", "EuclidianPattern", &this->global_density_group), SL_SCOPE_SCENE | SL_SCOPE_CLIP | SL_SCOPE_PROJECT);
            register_setting(new LSaveableSetting<int_fast8_t>("pulses", "EuclidianPattern", &this->default_arguments.pulses,
                [this](int_fast8_t v) { this->arguments.pulses = v; this->default_arguments.pulses = v; }
            ), SL_SCOPE_SCENE | SL_SCOPE_CLIP | SL_SCOPE_PROJECT);
            register_setting(new LSaveableSetting<int_fast8_t>("rotation", "EuclidianPattern", &this->default_arguments.rotation,
                [this](int_fast8_t v) { this->arguments.rotation = v; this->default_arguments.rotation = v; }
            ), SL_SCOPE_SCENE | SL_SCOPE_CLIP | SL_SCOPE_PROJECT);
            register_setting(new LSaveableSetting<int_fast8_t>("duration", "EuclidianPattern", &this->default_arguments.duration,
                [this](int_fast8_t v) { this->arguments.duration = v; this->default_arguments.duration = v; }
            ), SL_SCOPE_SCENE | SL_SCOPE_CLIP | SL_SCOPE_PROJECT);
            //register_setting(new LSaveableSetting<float>(String(prefix) + String("effective_euclidian_density"), "EuclidianPattern", &this->arguments.effective_euclidian_density));
            register_setting(new LSaveableSetting<int_fast8_t>("tie_on", "EuclidianPattern", &this->default_arguments.tie_on,
                [this](int_fast8_t v) { this->arguments.tie_on = v; this->default_arguments.tie_on = v; }
            ), SL_SCOPE_SCENE | SL_SCOPE_CLIP | SL_SCOPE_PROJECT);
        }
    #endif

};

// Edits the saved base argument; when pattern ProxyParameters exist they carry it into used_arguments.
class EuclidianArgumentControl : public TypedDirectControl<EuclidianPattern, int> {
public:
	int_fast8_t arguments_t::*member;
	int minimum_argument;

	EuclidianArgumentControl(
		const char* key,
		const char* label,
		int_fast8_t arguments_t::*member,
		int minimum_argument
	) : TypedDirectControl(key, label), member(member), minimum_argument(minimum_argument) {}

	int get_value(const EuclidianPattern& pattern) const override {
		return pattern.default_arguments.*member;
	}

	void set_value(EuclidianPattern& pattern, int value) const override {
		const int_fast8_t narrowed = static_cast<int_fast8_t>(value);
		pattern.default_arguments.*member = narrowed;
		// While locked (or frozen) only the saved value changes; it is applied when the pattern is unlocked.
		if (pattern.is_locked()) {
			pattern.edited_while_locked = true;
			return;
		}
		pattern.arguments.*member = narrowed;
		#if !defined(ENABLE_PARAMETERS) || defined(SEQLIB_DISABLE_PATTERN_EUCLIDIAN_PARAMETERS)
			pattern.used_arguments.*member = narrowed;
		#endif
		pattern.mark_dirty();
	}

	int minimum_value(const EuclidianPattern&) const override { return minimum_argument; }
	int maximum_value(const EuclidianPattern&) const override { return TIME_SIG_MAX_STEPS_PER_BAR; }
};

class EuclidianDurationControl : public EuclidianArgumentControl {
public:
	using EuclidianArgumentControl::EuclidianArgumentControl;

	int maximum_value(const EuclidianPattern&) const override {
		const int bar_ticks = TICKS_PER_BAR;
		if (bar_ticks < INT8_MAX)
			return bar_ticks;
		return INT8_MAX;
	}

	void format_value(const DirectControlHost&, double value, char* buffer, size_t capacity) const override {
		if (buffer != nullptr && capacity > 0)
			snprintf(buffer, capacity, "%d ticks", static_cast<int>(value));
	}
};

inline const DirectControl* EuclidianPattern::get_direct_control(size_t index) const {
	static const EuclidianArgumentControl steps("steps", "Steps", &arguments_t::steps, 1);
	static const EuclidianArgumentControl pulses("pulses", "Pulses", &arguments_t::pulses, 0);
	static const EuclidianArgumentControl rotation("rotation", "Rotation", &arguments_t::rotation, 1);
	static const EuclidianDurationControl duration(
		"duration", "Duration", &arguments_t::duration, MINIMUM_DURATION
	);
	static const DirectControl* const controls[direct_control_count] = {
		&steps, &pulses, &rotation, &duration
	};
	if (index >= direct_control_count)
		return nullptr;
	return controls[index];
}
