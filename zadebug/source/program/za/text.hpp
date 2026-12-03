#pragma once

#include <cstdint>

// Extra message labels through the game's HasLabel/GetText, no RomFS changes.
namespace za::text {
    constexpr const char* LabelDebugHint = "zadebug_menu_01";

    // text is not copied; pageOnly entries only apply while the Debug page is open
    void Register(const char* label, const char16_t* text, bool pageOnly = false);
    void SetPageActive(bool active);

    void Install();
}
