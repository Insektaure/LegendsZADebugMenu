#include "encounters.hpp"

#include "game.hpp"
#include "lib.hpp"
#include "log.hpp"
#include "offsets.hpp"

namespace za::encounters {

    namespace {
        struct Mon {
            const char16_t* name;
            uint16_t species;
            uint8_t form;
        };

#define ZA_MON(name, species, form) { name, species, form },
#define ZA_GROUP(label, first, count)
        constexpr Mon s_Mons[] = {
#include "encounters_data.inc"
        };
#undef ZA_MON
#undef ZA_GROUP
#define ZA_MON(name, species, form)
#define ZA_GROUP(label, first, count) { label, first, count },
        constexpr Group s_Groups[] = {
#include "encounters_data.inc"
        };
#undef ZA_MON
#undef ZA_GROUP
        constexpr uint32_t N = sizeof(s_Mons) / sizeof(s_Mons[0]);
        constexpr uint32_t G = sizeof(s_Groups) / sizeof(s_Groups[0]);

        // ldr x0, [x19, #0x70] -> b 0x3163F7C. gen_encounters.py checks these against the code file.
        constexpr uintptr_t HookAt = off::Encounter_Species;
        constexpr uint32_t HookOrig = 0xF9403A60;
        constexpr uint32_t HookOn = 0x148C94FF;

        constexpr uintptr_t CaveAt = 0x3163F7C;
        constexpr uint32_t Cave[] = {
            0x18000161,   // ldr  w1, species
            0x34000041,   // cbz  w1, +8
            0x790067E1,   // strh w1, [sp, #0x32]
            0x18000121,   // ldr  w1, form
            0x79006BE1,   // strh w1, [sp, #0x34]
            0x18000101,   // ldr  w1, [0x3163FB0]
            0x79006FE1,   // strh w1, [sp, #0x36]
            0x180000E1,   // ldr  w1, [0x3163FB4]
            0x390103E1,   // strb w1, [sp, #0x40]
            0xF9403A60,   // ldr  x0, [x19, #0x70]
            0x17736AF8,   // b    0xE3EB84
        };
        constexpr uint32_t CaveWords = sizeof(Cave) / sizeof(Cave[0]);
        constexpr uintptr_t SpeciesAt = 0x3163FA8, FormAt = 0x3163FAC, Field36At = 0x3163FB0, Field40At = 0x3163FB4;
        constexpr uint32_t Field36 = 0, Field40 = 0xA;
        static_assert(CaveAt + CaveWords * 4 == SpeciesAt);
        // text padding: code ends at 0x3163F70
        static_assert(CaveAt >= 0x3163F70 && Field40At + 4 <= 0x3164000);

        uint32_t& Word(uintptr_t offset) { return *reinterpret_cast<uint32_t*>(game::Base() + offset); }

        // zeros, or our code from an earlier Select / dmnt
        bool CaveOk() {
            for (uint32_t i = 0; i < CaveWords; i++) {
                uint32_t w = Word(CaveAt + i * 4);
                if (w != 0 && w != Cave[i]) {
                    ZA_LOG("[enc] cave word %u is %08x, not touching it", i, w);
                    return false;
                }
            }
            return true;
        }

        bool CaveInstalled() {
            for (uint32_t i = 0; i < CaveWords; i++)
                if (Word(CaveAt + i * 4) != Cave[i]) return false;
            return Word(Field40At) == Field40 && Word(Field36At) == Field36;
        }
    }

    uint32_t Count() { return N; }
    const char16_t* Name(uint32_t i) { return i < N ? s_Mons[i].name : u""; }

    int Find(uint16_t species, uint16_t form) {
        int any = -1;
        for (uint32_t i = 0; i < N; i++) {
            if (s_Mons[i].species != species) continue;
            if (s_Mons[i].form == form) return static_cast<int>(i);
            if (any < 0) any = static_cast<int>(i);
        }
        return any;
    }
    uint32_t GroupCount() { return G; }
    const Group& GetGroup(uint32_t g) { return s_Groups[g < G ? g : 0]; }
    uint32_t GroupOf(uint32_t i) {
        for (uint32_t g = 0; g < G; g++)
            if (i >= s_Groups[g].first && i < s_Groups[g].first + s_Groups[g].count) return g;
        return 0;
    }

    int Selected() {
        if (Word(HookAt) != HookOn || !CaveInstalled()) return -1;
        uint32_t species = Word(SpeciesAt), form = Word(FormAt);
        for (uint32_t i = 0; i < N; i++)
            if (s_Mons[i].species == species && s_Mons[i].form == form) return static_cast<int>(i);
        return -1;
    }

    bool Select(int i) {
        uint32_t hook = Word(HookAt);
        if (hook != HookOrig && hook != HookOn) {
            ZA_LOG("[enc] hook site is %08x, not touching it", hook);
            return false;
        }
        if (i < 0 || static_cast<uint32_t>(i) >= N) {
            if (hook != HookOrig) {
                exl::patch::CodePatcher p(HookAt);
                p.Write<uint32_t>(HookOrig);
            }
            ZA_LOG("[enc] off");
            return true;
        }
        if (!CaveOk()) return false;
        const Mon& m = s_Mons[i];
        {
            exl::patch::CodePatcher p(CaveAt);
            for (uint32_t w : Cave) p.Write<uint32_t>(w);
            p.Write<uint32_t>(m.species);
            p.Write<uint32_t>(m.form);
            p.Write<uint32_t>(Field36);
            p.Write<uint32_t>(Field40);
        }
        if (hook != HookOn) {
            exl::patch::CodePatcher p(HookAt);
            p.Write<uint32_t>(HookOn);
        }
        ZA_LOG("[enc] forcing %u: species %u form %u", static_cast<unsigned>(i), m.species, m.form);
        return true;
    }
}
