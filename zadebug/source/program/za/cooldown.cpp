#include "cooldown.hpp"

#include "game.hpp"
#include "lib.hpp"
#include "log.hpp"

namespace za::cooldown {

    bool g_Disabled = false;

    namespace {
        // Cooldown object: 4 float timers at +0x64 (counted down by dt, floored at 0), entity handle at +0x48.
        // Cooldown_EntityTags returns the entity's tag set (entity + 0x130). The entity's team is cached at +0x238
        // (FNV-1a64 offset basis while not computed yet); 0x1ffcd0 computes it as the first tag of the game's team
        // list (TeamListPtr: +0x100 ready, +0x28 head, nodes {next, ?, u64 hash}) that the entity has.
        constexpr uint64_t PlayerPartnerTeam = 0xe11a311ef3366f5b;   // FNV-1a64("PlayerPartnerTeam")
        constexpr uint64_t NoHash = 0xcbf29ce484222645;              // FNV-1a64 offset basis = empty name

        uint64_t Team(void* obj) {
            auto tags = game::Call<uint8_t*>(off::Cooldown_EntityTags, obj);
            if (!tags) return 0;
            uint64_t team = game::At<uint64_t>(tags - 0x130, 0x238);
            if (team != NoHash) return team;
            auto list = *reinterpret_cast<uint8_t**>(game::Base() + off::TeamListPtr);
            if (!list || __atomic_load_n(reinterpret_cast<uint32_t*>(list + 0x100), __ATOMIC_ACQUIRE) == 0) return 0;
            int guard = 0;
            for (auto n = game::At<uint8_t*>(list, 0x28); n && guard < 256; n = game::At<uint8_t*>(n, 0), guard++) {
                auto h = reinterpret_cast<uint64_t*>(n + 0x10);
                if (game::Call<uint64_t>(off::Tags_Has, tags, h) & 1) return *h;
            }
            return 0;
        }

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
                    uint64_t team = Team(obj);
                    bool mine = team == PlayerPartnerTeam;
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
