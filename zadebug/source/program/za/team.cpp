#include "team.hpp"

#include "game.hpp"
#include "lib.hpp"

namespace za::team {

    namespace {
        constexpr uint64_t NoHash = 0xcbf29ce484222645;   // FNV-1a64 offset basis = empty name
    }

    // Cooldown_EntityTags returns the entity's tag set (entity + 0x130). The entity's team is cached at +0x238
    // (NoHash while not computed yet); 0x1ffcd0 computes it as the first tag of the game's team list
    // (TeamListPtr: +0x100 ready, +0x28 head, nodes {next, ?, u64 hash}) that the entity has. Read only.
    uint64_t Of(void* obj) {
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
}
