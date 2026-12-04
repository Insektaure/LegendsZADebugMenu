#include "invincible.hpp"

#include "game.hpp"
#include "lib.hpp"
#include "log.hpp"
#include "team.hpp"

namespace za::invincible {

    bool g_Enabled = false;
    uint32_t g_DamageLevel = 0;

    namespace {
        // Battle Pokémon vtable (BattlePokemonVtable): +0x80 current HP, +0x90 set HP (BattlePokemon_SetHp,
        // obj -> parameters at +0x50 -> 0x733450, clamped to the max). Only that slot is replaced: no game code changes.
        constexpr uintptr_t SlotGetHp = 0x80, SlotSetHp = 0x90;
        bool s_Installed = false;
        int s_Logged = 0;

        uint32_t CurrentHp(void* obj) {
            auto vt = *reinterpret_cast<void***>(obj);
            return reinterpret_cast<uint32_t (*)(void*)>(vt[SlotGetHp / 8])(obj) & 0xffff;
        }

        void SetHp(void* obj, uint32_t hp) {
            uint32_t level = g_DamageLevel;
            if ((g_Enabled || level) && obj) {
                uint32_t cur = CurrentHp(obj);
                if (hp < cur) {
                    uint64_t team = team::Of(obj);
                    bool mine = team == team::PlayerPartnerTeam;
                    uint32_t out = hp;
                    if (mine && g_Enabled) out = cur;                     // Invincible Pokémon
                    else if (!mine && team && level && level < 16) {      // Damage Multiplier: known other team only
                        uint32_t lost = (cur - hp) << level;
                        out = lost >= cur ? 0 : cur - lost;
                    }
                    if (s_Logged < 16) {
                        s_Logged++;
                        ZA_LOG("[hp] obj %p: %s, hp %u -> %u%s", obj, mine ? "yours" : "other", cur, hp,
                               out == hp ? "" : out == cur ? " (kept)" : " (multiplied)");
                        if (out != hp && out != cur) ZA_LOG("[hp]   now %u (x%u)", out, 1u << level);
                    }
                    if (out == cur) return;
                    hp = out;
                }
            }
            game::Call<void>(off::BattlePokemon_SetHp, obj, hp);
        }
    }

    void Install() {
        // The vtable is in main's data segment, which is writable (CodePatcher only maps text + rodata).
        auto slot = reinterpret_cast<uintptr_t*>(game::Base() + off::BattlePokemonVtable + SlotSetHp);
        uintptr_t expected = game::Base() + off::BattlePokemon_SetHp;
        if (!__atomic_compare_exchange_n(slot, &expected, reinterpret_cast<uintptr_t>(&SetHp), false, __ATOMIC_ACQ_REL,
                                         __ATOMIC_ACQUIRE)) {
            ZA_LOG("[hp] vtable slot is %lx, not the expected set HP: not installed",
                   static_cast<unsigned long>(expected - game::Base()));
            return;
        }
        s_Installed = true;
    }
}
