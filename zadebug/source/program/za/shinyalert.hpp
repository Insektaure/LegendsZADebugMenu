#pragma once

#include <cstdint>

// Banner "A shiny X appeared!" when a shiny wild Pokémon is generated. Reads the spawn, changes nothing.
namespace za::shinyalert {
    extern bool g_Enabled;

    void Install();
    // UI thread, every frame
    void OnTick();
}
