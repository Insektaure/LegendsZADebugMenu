#pragma once

#include <cstdint>

// Player money through the game's own getter and setter (the setter applies the game's cap).
namespace za::money {
    // 0 when the money component isn't loaded
    uint32_t Max();
    uint32_t Get();
    void Set(uint32_t value);
}
