#include "shinyalert.hpp"

#include <atomic>
#include "encounters.hpp"
#include "game.hpp"
#include "lib.hpp"
#include "log.hpp"
#include "text.hpp"

namespace za::shinyalert {

    bool g_Enabled = false;

    namespace {
        // Announcement 5 (hud_announce_02_01, "TBD") is never requested by the game. Its table entries make it draw
        // nothing (ptn frame 1); we give it the Z-A Royale banner (frame 2) with the standard text pane.
        constexpr uint32_t AnnounceId = 5;
        constexpr const char* AnnounceLabel = "hud_announce_02_01";
        constexpr uint32_t PaneOrig = 2, PaneOurs = 1;   // T_announce_01 -> T_announce_00
        constexpr uint32_t PtnOrig = 1, PtnOurs = 2;     // nothing visible -> Z-A Royale
        constexpr const char* Sound = "PLAY_UI_HUD_ROYAL_CARD_ACHIEVED";   // Z-A Royale bonus card, matches the banner
        bool s_Ready = false;
        uint64_t s_BusyUntil = 0;                        // one banner at a time

        std::atomic<uint32_t> s_Pending{0};   // 1 << 31 | form << 16 | species
        uint32_t s_Waiting = 0;               // pending value we are waiting to show
        uint64_t s_WaitStart = 0;
        constexpr uint64_t TickHz = 19200000;
        uint64_t Ticks() { uint64_t t; asm volatile("mrs %0, cntpct_el0" : "=r"(t)); return t; }
        char16_t s_Text[96] = u"";

        // same test as 0xe5d1e8
        bool IsShiny(uint32_t tid, uint32_t pid) {
            uint32_t x = tid ^ pid;
            return ((x & 0xfff0) ^ (x >> 16)) < 0x10;
        }

        void Append(char16_t*& out, const char16_t* end, const char16_t* s) {
            while (*s && out < end) *out++ = *s++;
        }

        void BuildText(uint16_t species, uint16_t form) {
            int i = encounters::Selected();   // Force Encounter replaces the species after this point
            if (i < 0) i = encounters::Find(species, form);
            char16_t* out = s_Text;
            const char16_t* end = s_Text + sizeof(s_Text) / sizeof(s_Text[0]) - 1;
            if (i >= 0) {
                Append(out, end, u"A shiny ");
                Append(out, end, encounters::Name(static_cast<uint32_t>(i)));
                Append(out, end, u" appeared!");
            } else {
                Append(out, end, u"A shiny Pokémon appeared!");
            }
            *out = 0;
        }
    }

    // wild spawns only: other Pokémon are fixed through SetupBySpec (0xe3eb64)
    HOOK_DEFINE_INLINE(SpecReady) {
        static void Callback(exl::hook::InlineCtx* ctx) {
            if (!g_Enabled) return;
            auto spec = reinterpret_cast<const uint8_t*>(ctx->X[1]);
            uint32_t tid = *reinterpret_cast<const uint32_t*>(spec + 0x18);
            uint32_t pid = *reinterpret_cast<const uint32_t*>(spec + 0x20);
            if (!IsShiny(tid, pid)) return;
            uint32_t species = *reinterpret_cast<const uint16_t*>(spec + 0x2a);
            uint32_t form = *reinterpret_cast<const uint16_t*>(spec + 0x2c) & 0x7fff;
            s_Pending.store(0x80000000u | form << 16 | species, std::memory_order_release);
        }
    };

    namespace {
        bool PatchTables() {
            uintptr_t paneOff = off::AnnounceTable_Pane + AnnounceId * 4, ptnOff = off::AnnounceTable_Ptn + AnnounceId * 4;
            uint32_t pane = *reinterpret_cast<const uint32_t*>(game::Base() + paneOff);
            uint32_t ptn = *reinterpret_cast<const uint32_t*>(game::Base() + ptnOff);
            if ((pane != PaneOrig && pane != PaneOurs) || (ptn != PtnOrig && ptn != PtnOurs)) {
                ZA_LOG("[shiny] announcement %u tables are %u/%u, not touching them: no banner", AnnounceId, pane, ptn);
                return false;
            }
            {
                exl::patch::CodePatcher p(paneOff);
                p.Write<uint32_t>(PaneOurs);
            }
            {
                exl::patch::CodePatcher p(ptnOff);
                p.Write<uint32_t>(PtnOurs);
            }
            return true;
        }
    }

    void Install() {
        text::Register(AnnounceLabel, s_Text);
        s_Ready = PatchTables();
        SpecReady::InstallAtOffset(off::WildSpawn_SpecReady);
    }

    // The banner only works once the field HUD is up (announcer +0x118): spawns made while an area loads wait for it.
    void OnTick() {
        uint64_t now = Ticks();
        uint32_t p = s_Pending.load(std::memory_order_acquire);
        if (!p || now < s_BusyUntil) return;
        if (p != s_Waiting) {
            s_Waiting = p;
            s_WaitStart = now;
            ZA_LOG("[shiny] species %u form %u spawned", p & 0xffff, (p >> 16) & 0x7fff);
        }
        uintptr_t base = game::Base();
        void* announcer = nullptr;
        if (__atomic_load_n(reinterpret_cast<uint32_t*>(base + off::AnnouncerReady), __ATOMIC_ACQUIRE))
            announcer = *reinterpret_cast<void**>(base + off::AnnouncerPtr);
        bool active = announcer && game::At<uint8_t>(announcer, 0x118) != 0;
        if (!active) {
            if (now - s_WaitStart > TickHz * 30) {
                s_Pending.compare_exchange_strong(p, 0);
                ZA_LOG("[shiny] HUD not ready for 30 s (announcer %p), alert dropped", announcer);
            }
            return;
        }
        if (!s_Pending.compare_exchange_strong(p, 0)) return;   // a newer one came in: next frame
        s_Waiting = 0;
        uint16_t species = p & 0xffff, form = (p >> 16) & 0x7fff;
        if (!s_Ready) return;
        BuildText(species, form);
        s_BusyUntil = now + TickHz * 4;
        game::Call<void>(off::Announce_Show, announcer, AnnounceId);
        if (void* sound = *reinterpret_cast<void**>(base + off::SoundManagerPtr)) {
            game::HashStr h = game::MakeHashStr(Sound);
            game::Call<void>(off::Sound_Play, sound, &h);
        }
        ZA_LOG("[shiny] banner requested after %lu ms, current announcement %d",
               static_cast<unsigned long>((now - s_WaitStart) / (TickHz / 1000)), game::At<int>(announcer, 0x48));
    }
}
