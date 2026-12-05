#pragma once

#include <cstdint>

// Shiny Stash: reads the game's stash (up to 10 shiny Pokémon kept with their spawn point) and places the game's
// own map pin on an entry's spawner. Pointer chain and spawner positions from Shiny Stash Live Map.
namespace za::stash {
    constexpr uint32_t MaxEntries = 10;

    void Install();

    // re-read the stash (UI thread); returns the entry count
    uint32_t Refresh();
    uint32_t Count();
    const char16_t* Name(uint32_t i);   // "Excadrill"
    const char16_t* Desc(uint32_t i);   // location and what On does
    bool Supported(uint32_t i);         // the pin can be placed (Lumiose City: the game has no pin elsewhere)

    int Pinned();                       // entry the game's pin is on, -1 if none
    bool Pin(uint32_t i);
    bool Unpin();
}
