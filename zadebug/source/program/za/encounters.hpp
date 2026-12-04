#pragma once

#include <cstdint>

// Community "Always Encounter Pokemon" code: hook at main+0xE3EB80, cave at main+0x3163F7C
// writes species/form into the spawn. Off restores the hook; the cave is left in place.
namespace za::encounters {
    struct Group {
        const char16_t* label;
        uint32_t first;
        uint32_t count;
    };

    uint32_t Count();
    const char16_t* Name(uint32_t i);
    // exact species and form, else the first entry of the species, else -1
    int Find(uint16_t species, uint16_t form);
    uint32_t GroupCount();
    const Group& GetGroup(uint32_t g);
    uint32_t GroupOf(uint32_t i);

    // -1 when off
    int Selected();
    // i < 0 turns it off
    bool Select(int i);
}
