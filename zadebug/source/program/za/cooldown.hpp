#pragma once

// No move cooldowns for the player's Pokémon (entities on the PlayerPartnerTeam team).
namespace za::cooldown {
    extern bool g_Disabled;

    void Install();
}
