#include "items.hpp"

#include "game.hpp"
#include "log.hpp"

namespace za::items {

    namespace {
#define ZA_POCKET(name, pouch, label, max, ...) constexpr uint16_t Ids##name[] = { __VA_ARGS__ };
#include "items_data.inc"
#undef ZA_POCKET

#define ZA_POCKET(name, pouch, label, max, ...) { label, pouch, max, Ids##name, sizeof(Ids##name) / sizeof(uint16_t) },
        constexpr Pocket s_Pockets[] = {
#include "items_data.inc"
        };
#undef ZA_POCKET

        constexpr uint32_t MaxId = 3000;               // 0xBB80 / 0x10
        constexpr uint32_t PouchNone = 0xFFFFFFFF;
        constexpr uint32_t DefaultFlags = 0b0'1101;    // PKHeX DefaultFlagValue

        struct Entry {
            uint32_t pouch;
            int32_t count;
            uint32_t flags;
            uint32_t pad;
        };
        static_assert(sizeof(Entry) == 0x10);

        Entry* At(uint16_t id) {
            if (id >= MaxId) return nullptr;
            uintptr_t bag = *reinterpret_cast<uintptr_t*>(game::Base() + off::BagPtr);
            if (!bag) return nullptr;
            return reinterpret_cast<Entry*>(bag + 0x18 + static_cast<uintptr_t>(id) * sizeof(Entry));
        }
    }

    const Pocket* Pockets() { return s_Pockets; }
    uint32_t PocketCount() { return sizeof(s_Pockets) / sizeof(s_Pockets[0]); }

    uint32_t MaxFor(const Pocket& p, uint16_t id) {
        constexpr uint16_t MegaShard = 2618;
        return id == MegaShard ? 9999 : p.max;
    }

    bool Available() { return *reinterpret_cast<uintptr_t*>(game::Base() + off::BagPtr) != 0; }

    uint32_t Count(uint16_t id) {
        Entry* e = At(id);
        if (!e || e->pouch == PouchNone || e->count < 0) return 0;
        return static_cast<uint32_t>(e->count);
    }

    void Set(uint16_t id, uint32_t count, uint32_t pouch) {
        Entry* e = At(id);
        if (!e) return;
        if (e->pouch == PouchNone) e->flags = DefaultFlags;
        e->pouch = pouch;
        e->count = static_cast<int32_t>(count);
        ZA_LOG("[items] item %u -> %u (pouch %u)", id, count, pouch);
    }
}
