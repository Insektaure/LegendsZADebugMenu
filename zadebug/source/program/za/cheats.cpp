#include "cheats.hpp"

#include "cooldown.hpp"
#include "game.hpp"
#include "invincible.hpp"
#include "lib.hpp"
#include "log.hpp"
#include "mega.hpp"
#include "shinyalert.hpp"

namespace za::cheats {

    namespace {
        enum class Enc { Toggle, MovW8Pow2, CmpLsl, RollMaxDiv, Flag, Level };
        // Flag: no patch, a switch read by a hook. Level: no patch, a step read by a hook, shown as 2^step.

        struct Cheat {
            const char16_t* name;
            const char16_t* desc;
            const char* key;
            uint32_t offset;
            uint32_t orig;
            Enc enc;
            uint32_t on;
            uint32_t options;
            int partner;
            bool* flag = nullptr;
            uint32_t* level = nullptr;
        };

        constexpr Cheat Cheats[] = {
            // strb w8 -> strb wzr: autosave request flag
            { u"Disable Autosave", u"The game no longer saves on its own. Saving from the menu still works.", "disableAutosave", 0x92D0A8, 0x3903C268, Enc::Toggle, 0x3903C27F, 2, -1 },
            { u"100% Catch Rate", u"Every Poké Ball you throw catches the Pokémon.", "catchRate", 0x447448, 0x12001C08, Enc::Toggle, 0x52800028, 2, -1 },
            // ldrb w8, [x19, #0x28] (roll count) -> mov w8, #2^k
            { u"Shiny Rolls", u"Multiplies the shiny rolls of every new Pokémon. Results stay legal.", "shinyRolls", 0x65712C, 0x3940A268, Enc::MovW8Pow2, 0, 11, 3 },
            // cmp w20, w8 -> cmp w20, w8, lsl #k
            { u"Shiny Rolls (Shiny Charm)", u"Multiplies the extra shiny rolls of the Shiny Charm. Only one shiny cheat can be on.", "shinyRollsCharm", 0x657134, 0x6B08029F, Enc::CmpLsl, 0, 9, 2 },
            // wild spawn alpha roll (0x656594): alpha if rand(0, 100) < chance. Lowering the 100 multiplies the chance.
            { u"Alpha Chance", u"Multiplies the alpha chance of wild spawns. Max: every spawn that can be an alpha is one.", "alphaChance", 0x6565D0, 0x52A85908, Enc::RollMaxDiv, 0, 8, -1 },
            { u"50,000 Challenger Tickets", u"Gaining Challenger Tickets sets them to 50,000.", "challengerTickets", 0xD0B414, 0x0B160108, Enc::Toggle, 0x52986A08, 2, -1 },
            { u"Max Hyperspace Survey Points", u"Gaining Hyperspace survey points sets them to the maximum.", "maxSurveyPoints", 0x536294, 0x0B190019, Enc::Toggle, 0x12800019, 2, -1 },
            { u"Stop Time (Mega Dimension)", u"The Mega Dimension timer stops counting down.", "stopTime", 0x2D8AB4, 0x1F408500, Enc::Toggle, 0x1E604020, 2, -1 },
            // perception (0xda79a0) skips the player when it has the NoRegisterPerception tag; make the skip unconditional
            { u"Stealth (Wild Pok\u00e9mon)", u"Wild Pokémon never notice you or become aggressive.", "stealthWild", 0xDA7F2C, 0x3707EDF7, Enc::Toggle, 0x17FFFF6F, 2, -1 },
            // presence gauge (0x272781c) is clamped to 100 each frame; clamp to 0 instead
            { u"Stealth (Z-A Royale)", u"Z-A Royale trainers never notice you.", "stealthRoyale", 0x27286D0, 0x52A85908, Enc::Toggle, 0x52800008, 2, -1 },
            // text speed setter (0x129f20c) indexes its tables with the speed: 3 is the game's hidden instant speed (255 characters per step)
            { u"Instant Text", u"Text boxes appear at once, using the game's hidden fastest text speed. You still press A to continue.", "instantText", 0x129F218, 0x2A0103F4, Enc::Toggle, 0x52800074, 2, -1 },
            { u"Infinite Mega Energy", u"Your Mega gauge stays full: Mega Evolve whenever you want, for as long as you want.", "infiniteMegaEnergy", 0, 0, Enc::Flag, 0, 2, -1, &mega::g_Infinite },
            { u"Invincible Pokémon", u"Your Pokémon never lose HP. Only your Pokémon: wild and opposing Pokémon take damage normally.", "invinciblePokemon", 0, 0, Enc::Flag, 0, 2, -1, &invincible::g_Enabled },
            { u"Damage Multiplier", u"Multiplies the HP your opponents lose. Only wild and opposing Pokémon: your Pokémon take normal damage.", "damageMultiplier", 0, 0, Enc::Level, 0, 11, -1, nullptr, &invincible::g_DamageLevel },
            { u"No Move Cooldowns", u"Your Pokémon's moves are ready again right away. Only your Pokémon: wild and opposing Pokémon keep their cooldowns.", "noMoveCooldowns", 0, 0, Enc::Flag, 0, 2, -1, &cooldown::g_Disabled },
            { u"Shiny Alert", u"Shows a banner with the species and plays a sound when a shiny wild Pokémon spawns. Spawns are made a little ahead of you: look around.", "shinyAlert", 0, 0, Enc::Flag, 0, 2, -1, &shinyalert::g_Enabled },
        };
        constexpr uint32_t N = sizeof(Cheats) / sizeof(Cheats[0]);

        // last alpha step is x1024
        constexpr uint32_t AlphaMax = 7;
        uint32_t Exp(const Cheat& c, uint32_t v) { return c.enc == Enc::RollMaxDiv && v == AlphaMax ? 10 : v; }

        uint32_t Encode(const Cheat& c, uint32_t v) {
            if (v == 0) return c.orig;
            switch (c.enc) {
            case Enc::Toggle: return c.on;
            case Enc::Flag: case Enc::Level: return v;
            case Enc::MovW8Pow2: return 0x52800008u | ((1u << v) << 5);
            case Enc::CmpLsl: return c.orig | (v << 10);
            // 100.0f = 0x42C80000, dividing by 2^v only lowers the exponent
            case Enc::RollMaxDiv: return 0x52A00008u | ((0x42C8u - (Exp(c, v) << 7)) << 5);
            }
            return c.orig;
        }

        uint32_t Read(const Cheat& c) {
            if (c.enc == Enc::Flag) return *c.flag ? 1 : 0;
            if (c.enc == Enc::Level) return *c.level;
            return *reinterpret_cast<const uint32_t*>(game::Base() + c.offset);
        }
    }

    uint32_t Count() { return N; }
    const char16_t* Name(uint32_t i) { return i < N ? Cheats[i].name : u""; }
    const char16_t* Desc(uint32_t i) { return i < N ? Cheats[i].desc : u""; }
    const char* Key(uint32_t i) { return i < N ? Cheats[i].key : ""; }
    Kind KindOf(uint32_t i) { return i < N && Cheats[i].enc != Enc::Toggle && Cheats[i].enc != Enc::Flag ? Kind::Slider : Kind::Toggle; }
    uint32_t Options(uint32_t i) { return i < N ? Cheats[i].options : 0; }

    int Value(uint32_t i) {
        if (i >= N) return -1;
        uint32_t cur = Read(Cheats[i]);
        if (Cheats[i].enc == Enc::Flag || Cheats[i].enc == Enc::Level) return static_cast<int>(cur);
        for (uint32_t v = 0; v < Cheats[i].options; v++)
            if (Encode(Cheats[i], v) == cur) return static_cast<int>(v);
        return -1;
    }

    uint32_t Display(uint32_t i, uint32_t value) {
        if (i >= N || Cheats[i].enc == Enc::Toggle || Cheats[i].enc == Enc::Flag) return value;
        return 1u << Exp(Cheats[i], value);
    }

    namespace {
        bool Write(uint32_t i, uint32_t value) {
            const Cheat& c = Cheats[i];
            if (c.enc == Enc::Level) {
                *c.level = value;
                ZA_LOG("[cheats] %u set to %u", i, value);
                return true;
            }
            if (c.enc == Enc::Flag) {
                *c.flag = value != 0;
                ZA_LOG("[cheats] %u set to %u", i, value);
                return true;
            }
            if (Value(i) < 0) {
                ZA_LOG("[cheats] %u: unknown instruction %08x at %#x, not touching it", i, Read(c), c.offset);
                return false;
            }
            {
                exl::patch::CodePatcher p(c.offset);   // dtor flushes the caches
                p.Write<uint32_t>(Encode(c, value));
            }
            ZA_LOG("[cheats] %u set to %u (%08x)", i, value, Encode(c, value));
            return true;
        }
    }

    bool Set(uint32_t i, uint32_t value, int* reset) {
        if (reset) *reset = -1;
        if (i >= N || value >= Cheats[i].options) return false;
        const Cheat& c = Cheats[i];
        if (Value(i) < 0) {
            ZA_LOG("[cheats] %u: unknown instruction %08x at %#x, not touching it", i, Read(c), c.offset);
            return false;
        }
        if (value > 0 && c.partner >= 0 && Value(c.partner) > 0 && Write(c.partner, 0) && reset) *reset = c.partner;
        return Write(i, value);
    }
}
