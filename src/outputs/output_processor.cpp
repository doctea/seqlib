#ifdef ENABLE_SCREEN
    #include "outputs/output_processor.h"

    #include "mymenu.h"
    #include "menuitems_object_multitoggle.h"
    #include "menuitems_quickpage.h"

    #ifdef ENABLE_SCALES
        #include "scales.h"
        #include "mymenu/menuitems_scale.h"
        #include "mymenu/menuitems_harmony.h"
    #endif

    // enable/disable toggle that can also "Go to" the output's own page
    class OutputMultiToggleItem : public MultiToggleItemClass<BaseOutput> {
        public:
            using MultiToggleItemClass<BaseOutput>::MultiToggleItemClass;
            virtual page_t *get_jump_page() override {
                return this->target->menu_page;
            }
    };

    //FLASHMEM
    void MIDIOutputProcessor::create_menu_items(bool combine_pages, const char *page_name, const char *group_name) {

        CustomQuickPagesMenuItem *quickjump = nullptr;

        if (this->nodes->size() > QUICKJUMP_NODES_THRESHOLD) {
            // make a QuickJump page for the outputs
            char quickjump_label[32];
            snprintf(quickjump_label, sizeof(quickjump_label), "QuickJump to %s", page_name);
            menu->add_page(quickjump_label, C_WHITE);
            menu->remember_opened_page(menu->get_selected_page_index());
            quickjump = new CustomQuickPagesMenuItem(quickjump_label);
            menu->add(quickjump);
        }

        unsigned int i = 0;
        for (auto* node : *this->nodes) {
            const int pages_before = menu->get_number_pages();
            node->make_menu_items(menu, i, group_name);
            #ifdef ENABLE_PARAMETERS
                node->make_parameter_menu_items(menu, i, C_WHITE, combine_pages, group_name);
            #endif
            // the output's settings page, or its modulation page if it has no settings page
            if (menu->get_number_pages() > pages_before)
                node->menu_page = menu->get_page(pages_before);

            // add page to quickjump, so long as isn't itself
            if (quickjump) {
                // most outputs have two pages (eg settings and parameters) so add both to the quickjump list if not combining pages
                // todo: this needs to be improved
                if (!combine_pages) 
                    quickjump->add_page(menu->get_previous_page());
                quickjump->add_page(menu->get_selected_page());
            }
            ++i;
        }

        menu->add_page(page_name, C_WHITE, false, group_name);

        // outputs without a page of their own (eg MIDIDrumOutput) "Go to" their enable toggle
        for (auto* output : *this->nodes)
            if (output->menu_page == nullptr)
                output->menu_page = menu->get_selected_page();

        ObjectMultiToggleColumnControl *toggle = new ObjectMultiToggleColumnControl(page_name, true, 3, false);
        for (auto* output : *this->nodes) {
            OutputMultiToggleItem *option = new OutputMultiToggleItem (
                output->label,
                output,
                &BaseOutput::set_enabled,
                &BaseOutput::is_enabled
            );

            toggle->addItem(option);
        }
        menu->add(toggle);

        if (quickjump)
            quickjump->add_page(menu->get_selected_page());

        // todo: implement a CombinePageOptions-style mask, like we did with the sequencer menu items, 
        // to allow the programmer to choose whether to combine the scale/quantise stuff with the output toggles on the same page or not.
        
        // this now moved to the conductor menu, since it's more about global scale than about the output processor specifically
        // #ifdef ENABLE_SCALES
        //     menu->add_page("Global key and scale");

        //     menu->add(new LambdaScaleMenuItemBar(
        //         "Scale / Key", 
        //         [=](scale_index_t scale) -> void { get_global_scale_identity()->scale_number = scale; }, 
        //         [=]() -> scale_index_t { return get_global_scale_identity()->scale_number; },
        //         [=](int_fast8_t scale_root) -> void { get_global_scale_identity()->root_note = scale_root; },
        //         [=]() -> int_fast8_t { return get_global_scale_identity()->root_note; },
        //         false,  // don't allow global, cos this IS the setting for global!
        //         true,
        //         false                
        //     ));

        //     menu->add(new HarmonyDisplay(
        //         "Output", 
        //         get_global_scale_identity(),
        //         nullptr, 
        //         nullptr
        //     ));
        // #endif

    }
#endif