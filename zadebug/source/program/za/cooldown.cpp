#include "cooldown.hpp"

#include "game.hpp"
#include "team.hpp"
#include "lib.hpp"
#include "log.hpp"

namespace za::cooldown {

    bool g_Disabled = false;

    namespace {
        // Cooldown object: 4 float timers at +0x64 (counted down by dt, floored at 0); team: see team.hpp.
        bool Running(const float* t) { return t[0] > 0 || t[1] > 0 || t[2] > 0 || t[3] > 0; }

        // each object once, when one of its cooldowns starts, 16 at most
        void* s_Seen[16] = {};

        void LogOnce(void* obj, uint64_t team, bool mine, const float* t) {
            for (void*& s : s_Seen) {
                if (s == obj) return;
                if (s) continue;
                s = obj;
                ZA_LOG("[cooldown] obj %p: team %016lx%s, timers %.2f %.2f %.2f %.2f", obj, static_cast<unsigned long>(team),
                       mine ? " (yours, cleared)" : "", t[0], t[1], t[2], t[3]);
                return;
            }
        }
    }

    // 0xd18420 (vtable slot +0x260): returns at once unless a timer is > 0, then counts them down (0xd1843c)
    HOOK_DEFINE_TRAMPOLINE(Tick) {
        static void Callback(float dt, void* obj) {
            if (g_Disabled && obj) {
                float* t = reinterpret_cast<float*>(static_cast<uint8_t*>(obj) + 0x64);
                if (Running(t)) {
                    uint64_t team = team::Of(obj);
                    bool mine = team == team::PlayerPartnerTeam;
                    LogOnce(obj, team, mine, t);
                    if (mine) {
                        t[0] = t[1] = t[2] = t[3] = 0.0f;
                        return;
                    }
                }
            }
            Orig(dt, obj);
        }
    };

    void Install() { Tick::InstallAtOffset(off::Cooldown_Tick); }
}
