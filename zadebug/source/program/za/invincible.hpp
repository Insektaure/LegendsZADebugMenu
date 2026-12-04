#pragma once

#include <cstdint>

// Battle HP hook (battle Pokémon "set HP" vtable slot): Invincible Pokémon and Damage Multiplier.
namespace za::invincible {
    extern bool g_Enabled;           // the player's side never loses HP
    extern uint32_t g_DamageLevel;   // HP lost by the other side is multiplied by 2^level (0 = off)

    void Install();
}
