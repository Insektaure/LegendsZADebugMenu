#pragma once

#include <cstdint>

// Bag = MyItem block behind main+0x47DB900 (PKHeX MyItem9a): entry for id at +0x18 + id*0x10.
namespace za::items {

    struct Pocket {
        const char16_t* label;
        uint32_t pouch;
        uint32_t max;
        const uint16_t* ids;
        uint32_t count;
    };

    const Pocket* Pockets();
    uint32_t PocketCount();

    // Mega Shard goes to 9999
    uint32_t MaxFor(const Pocket& p, uint16_t id);

    bool Available();
    uint32_t Count(uint16_t id);
    void Set(uint16_t id, uint32_t count, uint32_t pouch);
}
