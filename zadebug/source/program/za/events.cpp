#include "events.hpp"

#include "game.hpp"
#include "items.hpp"
#include "log.hpp"

namespace za::events {

    namespace {
        struct Event {
            const char16_t* name;
            const char16_t* desc;
            const char* flags[2];
            uint16_t items[3];   // Mega Stones the gift came with, 0 = none
        };
        constexpr uint32_t MegaStonePouch = 7;

        // system flags from ik_event/bin/flag/system_flag.bin, read by the side mission and rift conditions
        constexpr Event Events[] = {
            { u"Diancie & Mewtwo",
              u"Receives the Diancie and Mewtwo Mystery Gift: Diancite, Mewtwonite X and Mewtwonite Y, and their side missions. The missions still follow the story. Can't be undone.",
              { "flag_Fushigina_Okurimono_sub_0119", "flag_Fushigina_Okurimono_sub_0120" }, { 764, 662, 663 } },
            { u"Mega Garchomp Z",
              u"Receives the Mega Garchomp Z Mystery Gift: its rift in the Mega Dimension. The rift still follows the Mega Dimension story. Can't be undone.",
              { "flag_Fushigina_Okurimono_dim_MgabuZ", nullptr }, {} },
        };
        constexpr uint32_t N = sizeof(Events) / sizeof(Events[0]);

        uintptr_t Manager() {
            uintptr_t fm = *reinterpret_cast<uintptr_t*>(game::Base() + off::FlagsPtr);
            if (!fm || !__atomic_load_n(reinterpret_cast<uint32_t*>(fm + 0x200), __ATOMIC_ACQUIRE)) return 0;
            return fm;
        }

        // System flag map: node list at +0x60, node {next, hash, key, bool value}. Every flag of
        // system_flag.bin has a node from boot; the save loader (0xbd2268) and writer (0xaa13c4) only
        // read and write the value, so we do the same and never add nodes.
        uint8_t* SystemFlag(uintptr_t fm, uint64_t key) {
            auto* node = *reinterpret_cast<uint64_t**>(fm + 0x60);
            for (uint32_t n = 0; node && n < 4096; n++, node = reinterpret_cast<uint64_t*>(node[0]))
                if (node[2] == key) return reinterpret_cast<uint8_t*>(&node[3]);
            return nullptr;
        }

        bool Get(uintptr_t fm, const char* flag) { return game::Call<uint64_t>(off::Flags_Get, fm, flag) & 1; }
    }

    uint32_t Count() { return N; }
    const char16_t* Name(uint32_t i) { return i < N ? Events[i].name : u""; }
    const char16_t* Desc(uint32_t i) { return i < N ? Events[i].desc : u""; }

    int Value(uint32_t i) {
        uintptr_t fm = Manager();
        if (i >= N || !fm) return -1;
        for (const char* f : Events[i].flags)
            if (f && !Get(fm, f)) return 0;
        return 1;
    }

    bool Enable(uint32_t i) {
        uintptr_t fm = Manager();
        if (i >= N || !fm) return false;
        uint8_t* slots[2] = {};
        for (int k = 0; k < 2; k++) {
            const char* f = Events[i].flags[k];
            if (!f) continue;
            slots[k] = SystemFlag(fm, game::Fnv1a64(f));
            if (!slots[k]) {
                ZA_LOG("[events] %s not found, nothing changed", f);
                return false;
            }
        }
        if (!items::Available()) {
            ZA_LOG("[events] bag not loaded, nothing changed");
            return false;
        }
        for (uint16_t id : Events[i].items)
            if (id && items::Count(id) == 0) {
                items::Set(id, 1, MegaStonePouch);
                ZA_LOG("[events] item %u added", id);
            }
        bool ok = true;
        for (int k = 0; k < 2; k++) {
            const char* f = Events[i].flags[k];
            if (!f) continue;
            *slots[k] = 1;
            bool set = Get(fm, f);
            ok = ok && set;
            ZA_LOG("[events] %s set, game reads %d", f, set ? 1 : 0);
        }
        return ok;
    }
}
