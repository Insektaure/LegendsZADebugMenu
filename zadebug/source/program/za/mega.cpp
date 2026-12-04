#include "mega.hpp"

#include "game.hpp"
#include "lib.hpp"
#include "log.hpp"

namespace za::mega {

    bool g_Infinite = false;

    namespace {
        // owner: +0x148 linked to the HUD gauge (the player's; set by 0xdca75c right after its first setter call),
        // +0x1a8 energy, +0x1ac max. Logs each owner once unlinked and once linked (forced), 8 owners at most.
        struct Seen { void* owner; uint8_t logged; };
        Seen s_Seen[8] = {};

        void LogOnce(void* owner, float value, float max, bool hud) {
            uint8_t bit = hud ? 2 : 1;
            for (Seen& s : s_Seen) {
                if (s.owner && s.owner != owner) continue;
                if (s.logged & bit) return;
                s.owner = owner;
                s.logged |= bit;
                ZA_LOG("[mega] owner %p: hud %d, energy %.1f -> %.1f%s, max %.1f", owner, hud ? 1 : 0,
                       game::At<float>(owner, 0x1a8), value, hud && max > 0 ? " (forced to max)" : "", max);
                return;
            }
        }
    }

    HOOK_DEFINE_TRAMPOLINE(SetEnergy) {
        static void Callback(float value, void* owner) {
            if (g_Infinite && owner) {
                bool hud = game::At<uint8_t>(owner, 0x148) != 0;
                float max = game::At<float>(owner, 0x1ac);
                LogOnce(owner, value, max, hud);
                if (hud && max > 0) value = max;
            }
            Orig(value, owner);
        }
    };

    void Install() { SetEnergy::InstallAtOffset(off::Mega_SetEnergy); }
}
