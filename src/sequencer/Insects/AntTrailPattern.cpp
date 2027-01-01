#include "sequencer/Insects/AntTrailPattern.h"

#include "outputs/base_outputs.h"

#if defined(ENABLE_SCREEN)
    #include "menu.h"
    #include "mymenu/menuitems_sequencer.h"
    #include "mymenu/menuitems_outputselectorcontrol.h"
    #include "mymenu/menuitems_seed.h"

    void AntTrailPattern::create_menu_items(Menu *menu, int pattern_index, BaseSequencer *target_sequencer, int combine_setting, const char *group_name) {
        char label[MENU_C_MAX];
        snprintf(label, MENU_C_MAX, "Ants %i", pattern_index);
        menu->add_page(label, this->get_colour(), false, group_name);

        menu->add(new PatternDisplay(label, this, false, false));

        OutputSelectorControl<AntTrailPattern> *selector = new OutputSelectorControl<AntTrailPattern>(
            "Output",
            this,
            &AntTrailPattern::set_output,
            &AntTrailPattern::get_output,
            this->available_outputs,
            this->output
        );
        selector->flags.go_back_on_select = true;
        SubMenuItemBar *output_bar = new SubMenuItemBar("Output", true, false);
        output_bar->add(selector);
        menu->add(output_bar);

        menu->add(create_seed_controls(this));
    }
#endif
