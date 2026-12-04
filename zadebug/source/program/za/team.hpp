#pragma once

#include <cstdint>

// Team of a battle Pokémon object (vtable BattlePokemonVtable: entity handle at +0x48, Pokémon parameters at +0x50).
namespace za::team {
    constexpr uint64_t PlayerPartnerTeam = 0xe11a311ef3366f5b;   // FNV-1a64("PlayerPartnerTeam"): the player's side

    // team tag hash of the object's entity, 0 when unknown
    uint64_t Of(void* obj);

    inline bool IsPlayerSide(void* obj) { return Of(obj) == PlayerPartnerTeam; }
}
