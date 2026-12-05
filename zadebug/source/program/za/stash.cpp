#include "stash.hpp"

#include <atomic>
#include <cmath>
#include <cstring>
#include "encounters.hpp"
#include "game.hpp"
#include "lib.hpp"
#include "log.hpp"

namespace za::stash {

    namespace {
        // ---- spawner table (tools/gen_spawners.py) ----
        constexpr const char16_t* Locations[] = {
#define ZA_LOC(name) name,
#include "spawners_data.inc"
#undef ZA_LOC
        };
        struct Spawner { uint64_t hash; float x, z; uint8_t map; uint8_t loc; };
        constexpr Spawner Spawners[] = {
#define ZA_SPN(h, x, z, m, l) { h, x, z, m, l },
#include "spawners_data.inc"
#undef ZA_SPN
        };
        constexpr uint32_t SpawnerCount = sizeof(Spawners) / sizeof(Spawners[0]);
        constexpr const char16_t* MapNames[] = { u"Lumiose City", u"Lysandre Labs", u"The Sewers", u"The Sewers B" };

        const Spawner* FindSpawner(uint64_t h) {
            uint32_t lo = 0, hi = SpawnerCount;
            while (lo < hi) {
                uint32_t mid = (lo + hi) / 2;
                if (Spawners[mid].hash < h) lo = mid + 1;
                else hi = mid;
            }
            return lo < SpawnerCount && Spawners[lo].hash == h ? &Spawners[lo] : nullptr;
        }

        // ---- stash block: *(*(*(StashPtr) + 0x120) + 0x168) = 10 entries of 0x1F0 {u64 spawner hash, PA9 (0x148)} ----
        constexpr size_t EntrySize = 0x1F0, Pa9Off = 8, Pa9Stored = 0x148;
        constexpr uint64_t NoHash = 0xcbf29ce484222645;

        bool Readable(uintptr_t a, size_t n) {
            if (!a || (a & 7)) return false;
            MemoryInfo mi{};
            u32 pi;
            return svcQueryMemory(&mi, &pi, a) == 0 && (mi.perm & 1) && a + n <= mi.addr + mi.size;
        }

        uintptr_t Deref(uintptr_t a) { return Readable(a, 8) ? *reinterpret_cast<uintptr_t*>(a) : 0; }

        uintptr_t StashBlock() {
            uintptr_t p = Deref(game::Base() + off::StashPtr);
            p = p ? Deref(p + 0x120) : 0;
            p = p ? Deref(p + 0x168) : 0;
            return p && Readable(p, EntrySize * MaxEntries) ? p : 0;
        }

        // PKX: words from +8 are XORed with an LCRNG seeded with the encryption constant; block b of the decrypted data
        // sits at stored position BlockTable[sv * 4 + b] (the game's own table, see 0xe48600)
        void Decrypt(const uint8_t* src, uint16_t& species, uint16_t& form) {
            uint8_t d[Pa9Stored];
            std::memcpy(d, src, Pa9Stored);
            uint32_t ec;
            std::memcpy(&ec, d, 4);
            uint32_t seed = ec;
            for (size_t o = 8; o + 1 < Pa9Stored; o += 2) {
                seed = seed * 0x41C64E6Du + 0x6073u;
                uint16_t w;
                std::memcpy(&w, d + o, 2);
                w ^= static_cast<uint16_t>(seed >> 16);
                std::memcpy(d + o, &w, 2);
            }
            uint32_t sv = (ec >> 13) & 31;
            auto table = reinterpret_cast<const uint8_t*>(game::Base() + off::PkmBlockTable);
            const uint8_t* a = d + 8 + table[sv * 4] * 0x50;   // block A
            std::memcpy(&species, a + 0x00, 2);                // PA9 0x08
            std::memcpy(&form, a + 0x1C, 2);                   // PA9 0x24
        }

        struct Entry { uint64_t hash; uint16_t species, form; const Spawner* sp; };
        Entry s_Entries[MaxEntries];
        uint32_t s_Count = 0;
        char16_t s_Names[MaxEntries][48];
        char16_t s_Descs[MaxEntries][128];

        void Append(char16_t*& o, const char16_t* end, const char16_t* s) { while (*s && o < end) *o++ = *s++; }
        void AppendNum(char16_t*& o, const char16_t* end, uint32_t n) {
            char16_t t[12];
            int k = 0;
            do { t[k++] = static_cast<char16_t>(u'0' + n % 10); n /= 10; } while (n);
            while (k && o < end) *o++ = t[--k];
        }

        void Describe(uint32_t i) {
            const Entry& e = s_Entries[i];
            char16_t* o = s_Names[i];
            const char16_t* end = s_Names[i] + 47;
            int mon = encounters::Find(e.species, e.form);
            if (mon >= 0) Append(o, end, encounters::Name(static_cast<uint32_t>(mon)));
            else { Append(o, end, u"Pokémon #"); AppendNum(o, end, e.species); }
            *o = 0;
            o = s_Descs[i];
            end = s_Descs[i] + 127;
            if (!e.sp) {
                Append(o, end, u"Unknown spawn point: the pin can't be placed.");
            } else {
                Append(o, end, Locations[e.sp->loc]);
                Append(o, end, u" · ");
                Append(o, end, MapNames[e.sp->map < 4 ? e.sp->map : 0]);
                Append(o, end, e.sp->map == 0 ? u". On: places the map pin on its spawn point."
                                              : u". The game has no map pin here, so it can't be pinned.");
            }
            *o = 0;
        }

        // ---- the game's pin ----
        // Map controller (vtable 0x3df1d48, 0xabf990 / 0x2c3f6b4): +0x50 model, model +0x20 pin record {u8 flags (bit 1 set,
        // bit 7 ?), pad, float2 pos}. Navigation object (Nav_Get(&NavStore), NavReady): +0x40 active, +0x44 float2 pos,
        // +0x58 target hash, +0x61. Same writes as 0x2c3f910 (set) / 0x2c3fbbc (remove).
        std::atomic<uintptr_t> s_Ctrl{0};

        // Lumiose City map: pin = (3.94 (x + 500), -3.94 (z + 500)), checked against a hand-placed pin (2.5 map pixels)
        // Lysandre Labs and the Sewers have no map pin in the game
        bool PinPos(const Spawner* sp, float& px, float& pz) {
            if (!sp || sp->map != 0) return false;
            px = 3.94f * (sp->x + 500.0f);
            pz = -3.94f * (sp->z + 500.0f);
            return true;
        }

        uintptr_t Nav() {
            uintptr_t base = game::Base();
            if (__atomic_load_n(reinterpret_cast<uint32_t*>(base + off::NavReady), __ATOMIC_ACQUIRE) == 0) return 0;
            uintptr_t nav = game::Call<uintptr_t>(off::Nav_Get, base + off::NavStore);
            return nav && Readable(nav, 0x68) ? nav : 0;
        }

        uint8_t* Record() {
            uintptr_t c = s_Ctrl.load();
            uintptr_t m = c ? Deref(c + 0x50) : 0;
            uintptr_t r = m ? Deref(m + 0x20) : 0;
            return r && Readable(r, 0x10) ? reinterpret_cast<uint8_t*>(r) : nullptr;
        }

        bool WritePin(bool on, float px, float pz) {
            uintptr_t nav = Nav();
            if (!nav) return false;
            uint8_t* rec = Record();
            bool active = on;
            if (rec) {
                if (on) {
                    rec[0] |= 2;
                    std::memcpy(rec + 8, &px, 4);
                    std::memcpy(rec + 12, &pz, 4);
                } else {
                    rec[0] &= static_cast<uint8_t>(~2);
                }
                active = (rec[0] & 0x82) == 2;
            }
            if (on) {
                std::memcpy(reinterpret_cast<void*>(nav + 0x44), &px, 4);
                std::memcpy(reinterpret_cast<void*>(nav + 0x48), &pz, 4);
                *reinterpret_cast<uint64_t*>(nav + 0x58) = NoHash;
                *reinterpret_cast<uint8_t*>(nav + 0x61) = 0;
            }
            *reinterpret_cast<uint8_t*>(nav + 0x40) = active ? 1 : 0;
            ZA_LOG("[stash] pin %s (%.3f, %.3f): map record %s, nav %#lx active %d", on ? "set" : "removed", px, pz,
                   rec ? "written" : "not available", static_cast<unsigned long>(nav - game::Base()), active ? 1 : 0);
            return true;
        }
    }

    HOOK_DEFINE_TRAMPOLINE(CtrlCtor) {
        static void Callback(void* self) {
            Orig(self);
            s_Ctrl.store(reinterpret_cast<uintptr_t>(self));
        }
    };

    HOOK_DEFINE_TRAMPOLINE(CtrlDtor) {
        static void Callback(void* self) {
            uintptr_t c = reinterpret_cast<uintptr_t>(self);
            s_Ctrl.compare_exchange_strong(c, 0);
            Orig(self);
        }
    };

    void Install() {
        CtrlCtor::InstallAtOffset(off::MapCtrl_Ctor);
        CtrlDtor::InstallAtOffset(off::MapCtrl_Dtor);
    }

    uint32_t Refresh() {
        s_Count = 0;
        uintptr_t block = StashBlock();
        if (!block) {
            ZA_LOG("[stash] stash not available");
            return 0;
        }
        // every slot is checked: an empty slot (hash 0 or the FNV basis) doesn't end the list
        char raw[MaxEntries * 17 + 1];
        char* r = raw;
        for (uint32_t i = 0; i < MaxEntries; i++) {
            auto p = reinterpret_cast<const uint8_t*>(block + i * EntrySize);
            uint64_t h;
            std::memcpy(&h, p, 8);
            static const char hex[] = "0123456789abcdef";
            for (int k = 15; k >= 0; k--) *r++ = hex[(h >> (k * 4)) & 15];
            *r++ = ' ';
            if (h == 0 || h == NoHash) continue;
            Entry& e = s_Entries[s_Count];
            e.hash = h;
            Decrypt(p + Pa9Off, e.species, e.form);
            e.form &= 0x7fff;
            e.sp = FindSpawner(h);
            Describe(s_Count);
            s_Count++;
        }
        *r = 0;
        ZA_LOG("[stash] %u entries (ctrl %s), slots: %s", s_Count, s_Ctrl.load() ? "ready" : "not created", raw);
        for (uint32_t i = 0; i < s_Count; i++)
            ZA_LOG("[stash]   %u: %016lx species %u form %u, spawner %s", i, static_cast<unsigned long>(s_Entries[i].hash),
                   s_Entries[i].species, s_Entries[i].form, s_Entries[i].sp ? "found" : "unknown");
        return s_Count;
    }

    uint32_t Count() { return s_Count; }
    const char16_t* Name(uint32_t i) { return i < MaxEntries ? s_Names[i] : u""; }
    const char16_t* Desc(uint32_t i) { return i < MaxEntries ? s_Descs[i] : u""; }
    bool Supported(uint32_t i) { float x, z; return i < s_Count && PinPos(s_Entries[i].sp, x, z); }

    int Pinned() {
        uintptr_t nav = Nav();
        if (!nav || *reinterpret_cast<uint8_t*>(nav + 0x40) == 0) return -1;
        float nx, nz;
        std::memcpy(&nx, reinterpret_cast<void*>(nav + 0x44), 4);
        std::memcpy(&nz, reinterpret_cast<void*>(nav + 0x48), 4);
        for (uint32_t i = 0; i < s_Count; i++) {
            float px, pz;
            if (PinPos(s_Entries[i].sp, px, pz) && std::fabs(px - nx) < 0.5f && std::fabs(pz - nz) < 0.5f)
                return static_cast<int>(i);
        }
        return -1;
    }

    bool Pin(uint32_t i) {
        float px, pz;
        if (i >= s_Count || !PinPos(s_Entries[i].sp, px, pz)) return false;
        return WritePin(true, px, pz);
    }

    bool Unpin() { return WritePin(false, 0, 0); }
}
