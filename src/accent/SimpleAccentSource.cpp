#ifdef ENABLE_ACCENTS

#include "accent/IAccentSource.h"

#ifdef ENABLE_SCREEN
    #include "mymenu/menuitems_seed.h"

    void SimpleAccentSource::make_menu_items() {
        menu->add_page("Accents", C_WHITE, true, "Sequencer");
        // no Restart: the accents follow the song position
        menu->add(create_seed_controls(this, false));
    }
#endif

#endif
