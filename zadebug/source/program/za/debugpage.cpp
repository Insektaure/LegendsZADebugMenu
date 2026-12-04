#include "debugpage.hpp"

#include <cstdio>
#include <cstring>
#include "game.hpp"
#include "hid.hpp"
#include "items.hpp"
#include "cheats.hpp"
#include "encounters.hpp"
#include "events.hpp"
#include "settings.hpp"
#include "log.hpp"
#include "text.hpp"
#include "ui.hpp"

// Our pages run inside a GameSettingPage. Its settings model is never written.
namespace za::debugpage {

    namespace {
        constexpr uint64_t TickHz = 19200000;
        uint64_t Ticks() { uint64_t t; asm volatile("mrs %0, cntpct_el0" : "=r"(t)); return t; }

        enum Category { Items = 0, Cheats = 1, Pokemon = 2 };

        uint64_t s_Expect = 0;
        void* s_Page = nullptr;
        int s_Category = Items;
        uint32_t s_Pocket = 0;
        uint32_t s_Group = 0;
        uint32_t s_CheatTab = 0;        // 0 cheats, 1 events
        constexpr const char16_t* CheatTabs[] = { u"Cheats", u"Events" };
        constexpr uint32_t CheatTabCount = 2;
        uint16_t s_Order[512];          // row -> pocket index, owned items first
        uint32_t s_OrderCount = 0;

        char16_t s_Title[24] = u"";
        float* s_OpgSrt = nullptr;      // L_opg_00
        float* s_TitleSrt = nullptr;    // L_opg_00/T_option_00
        uintptr_t s_TitlePane = 0;
        float s_OpgStart = 0;
        int s_TitleWait = -1;           // ticks while hidden, -1 = shown
        char16_t s_Tab[3][32] = {};     // previous / current / next

        // Row panes are reused while scrolling: remember which row each one shows.
        constexpr uint32_t PaneSlots = 24;
        struct PaneSlot {
            game::HashStr pane;
            char path[96];      // the game's string is refcounted, keep a copy
            int row;
            char16_t name[48];  // text of zadebug_mon_<slot>
        };
        PaneSlot s_Slots[PaneSlots] = {};
        uint32_t s_NextSlot = 0;

        void ResetSlots() {
            for (auto& sl : s_Slots) { sl.pane = {}; sl.row = -1; sl.name[0] = 0; }
            s_NextSlot = 0;
        }

        int CacheRowPane(uint32_t r, const game::HashStr* row) {
            if (!row || !row->str || row->len >= sizeof(s_Slots[0].path)) return -1;
            int at = -1;
            for (uint32_t k = 0; k < PaneSlots && at < 0; k++)
                if (s_Slots[k].pane.str && s_Slots[k].pane.hash == row->hash) at = static_cast<int>(k);
            if (at < 0) {
                at = static_cast<int>(s_NextSlot);
                s_NextSlot = (s_NextSlot + 1) % PaneSlots;
                PaneSlot& sl = s_Slots[at];
                std::memcpy(sl.path, row->str, row->len);
                sl.path[row->len] = 0;
                sl.pane = { row->hash, sl.path, row->len, 0 };
            }
            for (auto& sl : s_Slots) if (sl.row == static_cast<int>(r)) sl.row = -1;
            s_Slots[at].row = static_cast<int>(r);
            return at;
        }

        int s_HoldDir = 0;
        uint64_t s_HoldStart = 0, s_LastStep = 0;

        game::HashStr Hs(const char* s) { return { game::Fnv1a64(s), s, game::Len(s), 0 }; }

        void* Model() { return game::At<void*>(s_Page, 0x118); }
        int CurrentRow() { return game::At<int>(Model(), 0xbc); }
        void* TextView() { return game::At<void*>(s_Page, 0x128); }
        void* LayoutView() { return game::At<void*>(s_Page, 0x120); }
        void* ControlView() { return game::At<void*>(s_Page, 0x130); }

        const items::Pocket& CurPocket() { return items::Pockets()[s_Pocket]; }

        void Copy(char16_t* dst, const char16_t* src, size_t n) {
            size_t i = 0;
            for (; i + 1 < n && src[i]; i++) dst[i] = src[i];
            dst[i] = 0;
        }

        void BuildOrder() {
            const auto& p = CurPocket();
            s_OrderCount = 0;
            for (int pass = 0; pass < 2; pass++)
                for (uint32_t i = 0; i < p.count && s_OrderCount < 512; i++)
                    if ((items::Count(p.ids[i]) > 0) == (pass == 0)) s_Order[s_OrderCount++] = static_cast<uint16_t>(i);
        }

        void SetTabTexts() {
            if (s_Category == Items) {
                uint32_t n = items::PocketCount();
                Copy(s_Tab[0], items::Pockets()[(s_Pocket + n - 1) % n].label, 32);
                Copy(s_Tab[1], items::Pockets()[s_Pocket].label, 32);
                Copy(s_Tab[2], items::Pockets()[(s_Pocket + 1) % n].label, 32);
            } else if (s_Category == Pokemon) {
                uint32_t n = encounters::GroupCount();
                Copy(s_Tab[0], encounters::GetGroup((s_Group + n - 1) % n).label, 32);
                Copy(s_Tab[1], encounters::GetGroup(s_Group).label, 32);
                Copy(s_Tab[2], encounters::GetGroup((s_Group + 1) % n).label, 32);
            } else {
                Copy(s_Tab[0], CheatTabs[(s_CheatTab + CheatTabCount - 1) % CheatTabCount], 32);
                Copy(s_Tab[1], CheatTabs[s_CheatTab], 32);
                Copy(s_Tab[2], CheatTabs[(s_CheatTab + 1) % CheatTabCount], 32);
            }
            game::Call<void>(off::GS_SetTabTexts, TextView());
        }

        bool ItemRow(uint32_t row, uint16_t& id, uint32_t& max) {
            if (s_Category != Items || row >= s_OrderCount) return false;
            const auto& p = CurPocket();
            id = p.ids[s_Order[row]];
            max = items::MaxFor(p, id);
            return true;
        }

        uint32_t SliderPos(uint32_t count, uint32_t max) {
            if (!count) return 0;
            uint32_t pos = static_cast<uint32_t>(static_cast<uint64_t>(count) * 10 / max);
            return pos ? pos : 1;
        }

        struct RowInfo { uint32_t type, flag, value; };   // type 1 = two choices, 2 = slider

        bool CheatRow(uint32_t row) { return s_Category == Cheats && s_CheatTab == 0 && row < cheats::Count(); }

        int EventRow(uint32_t row) {
            return s_Category == Cheats && s_CheatTab == 1 && row < events::Count() ? static_cast<int>(row) : -1;
        }

        int MonRow(uint32_t row) {
            if (s_Category != Pokemon) return -1;
            const auto& g = encounters::GetGroup(s_Group);
            return row < g.count ? static_cast<int>(g.first + row) : -1;
        }

        RowInfo Info(uint32_t row) {
            int mon = MonRow(row);
            if (mon >= 0) return { 1, 0, encounters::Selected() == mon ? 1u : 0u };
            int ev = EventRow(row);
            if (ev >= 0) return { 1, 0, events::Value(static_cast<uint32_t>(ev)) > 0 ? 1u : 0u };
            if (CheatRow(row)) {
                int v = cheats::Value(row);
                uint32_t u = v < 0 ? 0 : static_cast<uint32_t>(v);
                return cheats::KindOf(row) == cheats::Kind::Toggle ? RowInfo{ 1, 0, u } : RowInfo{ 2, 1, u };
            }
            uint16_t id; uint32_t max;
            if (!ItemRow(row, id, max)) return { 1, 0, 0 };
            uint32_t n = items::Count(id);
            if (max == 1) return { 1, 0, n > 0 ? 1u : 0u };
            return { 2, 1, SliderPos(n, max) };
        }

        uint64_t Packed(const RowInfo& i) { return i.type | (static_cast<uint64_t>(i.flag) << 32); }

        void SetChoices2(void* tv, const game::HashStr* row, const char* c0, const char* c1) {
            auto a = Hs(c0), b = Hs(c1);
            game::Call<void>(off::GS_SetRowChoices2, tv, row, &a, &b);
        }

        void FillRow(void* tv, const game::HashStr* row, uint32_t r, int slot) {
            int mon = MonRow(r);
            if (mon >= 0 && slot >= 0) {
                char label[24];
                std::snprintf(label, sizeof(label), "zadebug_mon_%d", slot);
                Copy(s_Slots[slot].name, encounters::Name(static_cast<uint32_t>(mon)), 48);
                auto l = Hs(label);
                game::Call<void>(off::GS_SetRowLabel, tv, row, &l);
                SetChoices2(tv, row, "msg_ui_option_common_02", "msg_ui_option_common_01");
                return;
            }
            if (CheatRow(r) || EventRow(r) >= 0) {
                char label[32];
                std::snprintf(label, sizeof(label), CheatRow(r) ? "zadebug_cheat_%u" : "zadebug_event_%u", r);
                auto l = Hs(label);
                game::Call<void>(off::GS_SetRowLabel, tv, row, &l);
                if (!CheatRow(r) || cheats::KindOf(r) == cheats::Kind::Toggle)
                    SetChoices2(tv, row, "msg_ui_option_common_02", "msg_ui_option_common_01");
                else {
                    int v = cheats::Value(r);
                    game::Call<void>(off::GS_SetSliderNumber, tv, row, cheats::Display(r, v < 0 ? 0 : static_cast<uint32_t>(v)));
                }
                return;
            }
            uint16_t id; uint32_t max;
            if (!ItemRow(r, id, max)) {
                auto l = Hs("zadebug_soon");
                game::Call<void>(off::GS_SetRowLabel, tv, row, &l);
                SetChoices2(tv, row, "zadebug_dash", "zadebug_dash");
                return;
            }
            char path[128], label[24];
            std::snprintf(path, sizeof(path), "%s/T_option_00", row->str);
            std::snprintf(label, sizeof(label), "ITEMNAME_%03u", id);
            auto pane = Hs(path), file = Hs("itemname"), name = Hs(label);
            game::Call<void>(off::Text_SetPane, tv, &pane, &file, &name);
            if (max == 1)
                SetChoices2(tv, row, "msg_ui_option_common_06", "msg_ui_option_common_05");
            else
                game::Call<void>(off::GS_SetSliderNumber, tv, row, items::Count(id));
        }

        void Rebuild() { game::Call<void>(off::GS_Rebuild, s_Page); }

        // same as the list's row callback (0x2c818c8)
        void RedrawRow(uint32_t row) {
            for (uint32_t k = 0; k < PaneSlots; k++) {
                if (s_Slots[k].row != static_cast<int>(row) || !s_Slots[k].pane.str) continue;
                RowInfo i = Info(row);
                FillRow(TextView(), &s_Slots[k].pane, row, static_cast<int>(k));
                game::Call<void>(off::GS_SetRowWidget, LayoutView(), &s_Slots[k].pane, Packed(i), i.value);
                return;
            }
        }

        const char16_t* TitleText() {
            switch (s_Category) {
            case Items: return u"ITEMS";
            case Cheats: return u"CHEATS";
            default: return u"FORCE ENCOUNTER";
            }
        }

        // SRT block {translate xyz, rotate xyz, scale xy, size wh} matched on its bflyt values from index `skip` on.
        float* FindSrt(uintptr_t pane, const float (&layout)[10], int skip) {
            if (!pane) return nullptr;
            for (int o = 0; o + 40 <= 0xb0; o += 4)
                if (std::memcmp(reinterpret_cast<const void*>(pane + o + skip * 4), layout + skip, (10 - skip) * 4) == 0)
                    return reinterpret_cast<float*>(pane + o);
            return nullptr;
        }

        // The guide row moves L_opg_00 to fit the text once it's visible: the title follows its x every tick and
        // stays hidden while the page opens, otherwise it shows up on the right for a frame.
        void PlaceTitle() {
            constexpr float AlignX = 861, AlignY = -485;   // A_alignment_00
            float x = -765.0f - AlignX - s_OpgSrt[0], y = 465.0f - AlignY;
            s_TitleSrt[0] = x;
            s_TitleSrt[1] = y;
        }

        void SetTitleVisible(bool visible) {
            uint8_t& flags = *reinterpret_cast<uint8_t*>(s_TitlePane + 0x58);
            flags = visible ? (flags | 1u) : (flags & ~1u);
        }

        // Description box: below our 6 rows and wide enough for one line of text.
        void PlaceInfo() {
            static const float Layout[10] = { 0, -224, 0, 0, 0, 0, 1, 1, 600, 92 };
            float* srt = FindSrt(ui::FindPane(TextView(), "T_explanation_00", "T_explanation_00"), Layout, 0);
            if (!srt) { ZA_LOG("[debug] info: T_explanation_00 not found"); return; }
            srt[1] = -362.0f;
            srt[8] = 1600.0f;
            srt[9] = 140.0f;
        }

        // Title: the text of the Restore Defaults guide part (transparent background, left aligned), moved up to
        // where the SETTINGS image was. T_explanation_00 keeps its place for the row descriptions.
        void SetupTitle() {
            void* tv = TextView();
            ui::SetPaneVisible(tv, "P_title_00", "P_title_00", false);
            ui::SetPaneVisible(tv, "L_opg_00/P_option_ds_00", "P_option_ds_00", false);
            static const float OpgLayout[10] = { 0, 0, 0, 0, 0, 0, 1, 1, 383, 104 };
            static const float TextLayout[10] = { 0, 0, 0, 0, 0, 0, 1, 1, 270, 40 };
            float* opg = FindSrt(ui::FindPane(tv, "L_opg_00", "L_opg_00"), OpgLayout, 1);   // x is set by the alignment pane
            uintptr_t txtPane = ui::FindPane(tv, "L_opg_00/T_option_00", "T_option_00");
            float* txt = FindSrt(txtPane, TextLayout, 0);
            if (!opg || !txt) { ZA_LOG("[debug] title: guide panes not found (%p %p)", opg, txt); return; }
            s_OpgSrt = opg;
            s_TitleSrt = txt;
            s_TitlePane = txtPane;
            s_OpgStart = opg[0];
            s_TitleWait = 0;
            SetTitleVisible(false);
            PlaceTitle();
            txt[6] = txt[7] = 1.7f;
            txt[8] = 500.0f;
            Copy(s_Title, TitleText(), 24);
            auto pane = Hs("L_opg_00/T_option_00"), file = Hs("option"), label = Hs("zadebug_title");
            game::Call<void>(off::Text_SetPane, tv, &pane, &file, &label);
        }

        // Description under the list: the game's own text for items, ours otherwise.
        void ShowInfo(void* tv, uint32_t row) {
            uint16_t id; uint32_t max;
            char label[32];
            if (ItemRow(row, id, max)) {
                std::snprintf(label, sizeof(label), "ITEMINFO_%03u", id);
                auto pane = Hs("T_explanation_00"), file = Hs("iteminfo"), name = Hs(label);
                game::Call<void>(off::Text_SetPane, tv, &pane, &file, &name);
                return;
            }
            if (CheatRow(row)) std::snprintf(label, sizeof(label), "zadebug_desc_cheat_%u", row);
            else if (EventRow(row) >= 0) std::snprintf(label, sizeof(label), "zadebug_desc_event_%u", row);
            else if (MonRow(row) >= 0) std::snprintf(label, sizeof(label), "zadebug_desc_enc");
            else std::snprintf(label, sizeof(label), "zadebug_empty");
            auto hs = Hs(label);
            game::Call<void>(off::GS_SetInfoLabel, tv, &hs);
        }

        // the carousel keeps the highlight on the middle tab
        void CenterTab() {
            game::At<int>(Model(), 0xb8) = 1;
            game::Call<void>(off::GS_SetTabUi, ControlView(), 1);
        }

        void SwitchTab(int dir) {
            if (s_Category == Items) {
                uint32_t n = items::PocketCount();
                s_Pocket = (s_Pocket + n + dir) % n;
                BuildOrder();
                ZA_LOG("[debug] pocket %u (%u items)", s_Pocket, s_OrderCount);
            } else if (s_Category == Pokemon) {
                uint32_t n = encounters::GroupCount();
                s_Group = (s_Group + n + dir) % n;
                ZA_LOG("[debug] encounter group %u", s_Group);
            } else {
                s_CheatTab = (s_CheatTab + CheatTabCount + dir) % CheatTabCount;
                ZA_LOG("[debug] cheats tab %u", s_CheatTab);
            }
            for (auto& sl : s_Slots) sl.row = -1;
            SetTabTexts();
            CenterTab();
            Rebuild();
            ShowInfo(TextView(), static_cast<uint32_t>(CurrentRow()));
            game::Call<void>(dir > 0 ? off::GS_TabAnimNext : off::GS_TabAnimPrev, LayoutView());
        }

        // held: steps of 10 after 1 s, 100 after 2.5 s
        bool StepCount(int dir) {
            uint32_t row = static_cast<uint32_t>(CurrentRow());
            if (CheatRow(row)) {
                if (cheats::KindOf(row) != cheats::Kind::Slider) return false;
                int v = cheats::Value(row);
                if (v < 0) return true;
                int next = v + dir;
                if (next < 0 || next >= static_cast<int>(cheats::Options(row))) return true;
                int reset = -1;
                if (cheats::Set(row, static_cast<uint32_t>(next), &reset)) {
                    settings::MarkDirty();
                    RowInfo i = Info(row);
                    game::Call<void>(off::GS_RowRefresh, s_Page, row, Packed(i), i.value, dir > 0 ? 1u : 0u);
                    if (reset >= 0) RedrawRow(static_cast<uint32_t>(reset));
                }
                return true;
            }
            uint16_t id; uint32_t max;
            if (!ItemRow(row, id, max) || max == 1) return false;
            uint64_t now = Ticks();
            if (dir != s_HoldDir || now - s_LastStep > TickHz / 4) s_HoldStart = now;
            s_HoldDir = dir;
            s_LastStep = now;
            uint64_t held = now - s_HoldStart;
            uint32_t step = held > TickHz * 5 / 2 ? 100 : held > TickHz ? 10 : 1;
            uint32_t n = items::Count(id);
            uint32_t next = dir > 0 ? (n + step > max ? max : n + step) : (n > step ? n - step : 0);
            if (next == n) return true;
            items::Set(id, next, CurPocket().pouch);
            RowInfo i = Info(row);
            game::Call<void>(off::GS_RowRefresh, s_Page, row, Packed(i), i.value, dir > 0 ? 1u : 0u);
            return true;
        }
    }

    // every hook checks the page is ours first

    HOOK_DEFINE_TRAMPOLINE(Ctor) {
        static void Callback(void* self) {
            Orig(self);
            if (s_Expect && Ticks() - s_Expect < TickHz * 5) {
                s_Expect = 0;
                s_Page = self;
                s_Pocket = 0;
                s_CheatTab = 0;
                int sel = encounters::Selected();
                s_Group = sel >= 0 ? encounters::GroupOf(static_cast<uint32_t>(sel)) : 0;
                s_Title[0] = 0;
                s_OpgSrt = s_TitleSrt = nullptr;
                s_TitlePane = 0;
                s_TitleWait = -1;
                ResetSlots();
                if (s_Category == Items) BuildOrder();
                text::SetPageActive(true);
                ZA_LOG("[debug] page %p is the Debug page, category %d (bag %s)", self, s_Category,
                       items::Available() ? "ready" : "not loaded");
            }
        }
    };

    HOOK_DEFINE_TRAMPOLINE(Dtor) {
        static void Callback(void* self) {
            if (self == s_Page) {
                ZA_LOG("[debug] Debug page closed");
                s_Page = nullptr;
                s_OpgSrt = s_TitleSrt = nullptr;
                s_TitlePane = 0;
                text::SetPageActive(false);
            }
            Orig(self);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(MainHook) {
        static uint64_t Callback(void* page) {
            uint64_t r = Orig(page);
            if (s_Page && page == s_Page) {
                SetupTitle();
                PlaceInfo();
                SetTabTexts();
                CenterTab();
                Rebuild();
                ShowInfo(TextView(), static_cast<uint32_t>(CurrentRow()));
            }
            return r;
        }
    };

    HOOK_DEFINE_TRAMPOLINE(RowCountHook) {
        static uint32_t Callback(void* model) {
            if (s_Page && model == Model()) {
                if (s_Category == Items) return s_OrderCount;
                if (s_Category == Cheats) return s_CheatTab ? events::Count() : cheats::Count();
                return encounters::GetGroup(s_Group).count;
            }
            return Orig(model);
        }
    };

    struct Pair { uint64_t a, b; };

    HOOK_DEFINE_TRAMPOLINE(GetRowInfo) {
        static Pair Callback(void* page, uint32_t row) {
            if (s_Page && page == s_Page) {
                RowInfo i = Info(row);
                return { Packed(i), i.value };
            }
            return Orig(page, row);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(SetRowTexts) {
        static void Callback(void* tv, const game::HashStr* row, int tab, uint32_t r, uint32_t value) {
            if (s_Page && tv == TextView()) {
                FillRow(tv, row, r, CacheRowPane(r, row));
                return;
            }
            Orig(tv, row, tab, r, value);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(SetValue) {
        static void Callback(void* page, uint32_t row, uint32_t value) {
            if (!(s_Page && page == s_Page)) { Orig(page, row, value); return; }
            int mon = MonRow(row);
            if (mon >= 0) {
                int prev = encounters::Selected();
                bool ok = value ? encounters::Select(mon) : (prev != mon || encounters::Select(-1));
                if (!ok) { RedrawRow(row); return; }
                if (value && prev >= 0 && prev != mon) {
                    const auto& g = encounters::GetGroup(s_Group);
                    if (static_cast<uint32_t>(prev) >= g.first && static_cast<uint32_t>(prev) < g.first + g.count)
                        RedrawRow(static_cast<uint32_t>(prev) - g.first);
                }
                return;
            }
            int ev = EventRow(row);
            if (ev >= 0) {
                // can't be turned off
                if (!value || !events::Enable(static_cast<uint32_t>(ev))) RedrawRow(row);
                return;
            }
            if (CheatRow(row)) {
                if (cheats::KindOf(row) != cheats::Kind::Toggle) return;
                if (cheats::Set(row, value ? 1 : 0)) settings::MarkDirty();
                else RedrawRow(row);
                return;
            }
            uint16_t id; uint32_t max;
            if (!ItemRow(row, id, max) || max != 1 || !items::Available()) return;
            items::Set(id, value ? 1 : 0, CurPocket().pouch);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(SliderInc) {
        static uint64_t Callback(void* page) {
            if (s_Page && page == s_Page) return StepCount(+1) ? 1 : 0;
            return Orig(page);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(SliderDec) {
        static uint64_t Callback(void* page) {
            if (s_Page && page == s_Page) return StepCount(-1) ? 1 : 0;
            return Orig(page);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(InfoText) {
        static void Callback(void* tv, int tab, int row) {
            if (!(s_Page && tv == TextView())) { Orig(tv, tab, row); return; }
            ShowInfo(tv, static_cast<uint32_t>(row));
        }
    };

    HOOK_DEFINE_TRAMPOLINE(TabNext) {
        static void Callback(void* capture) {
            if (!s_Page) { Orig(capture); return; }
            SwitchTab(+1);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(TabPrev) {
        static void Callback(void* capture) {
            if (!s_Page) { Orig(capture); return; }
            SwitchTab(-1);
        }
    };

    // no Restore Defaults on our page
    HOOK_DEFINE_TRAMPOLINE(SetupRestoreGuide) {
        static void Callback(void* control, void* functor, void* ctx) {
            if (s_Page && control == ControlView()) return;   // its text becomes our title
            Orig(control, functor, ctx);
        }
    };

    void Expect(int category) { s_Expect = Ticks(); s_Category = category; }
    bool Active() { return s_Page != nullptr; }
    void OnPad(uint64_t) {}
    void OnTick() {
        if (!(s_Page && s_OpgSrt && s_TitleSrt)) return;
        PlaceTitle();
        if (s_TitleWait >= 0 && (s_OpgSrt[0] != s_OpgStart || ++s_TitleWait > 60)) {
            s_TitleWait = -1;
            SetTitleVisible(true);
        }
    }

    void Install() {
        text::Register("zadebug_dash", u"—");
        text::Register("zadebug_soon", u"Coming soon");
        text::Register("zadebug_title", s_Title);
        text::Register("zadebug_empty", u"");
        text::Register("zadebug_desc_enc", u"Wild Pokémon that spawn from now on will be this one. Load another area to see it.");
        for (uint32_t i = 0; i < cheats::Count(); i++) {
            char label[32];
            std::snprintf(label, sizeof(label), "zadebug_desc_cheat_%u", i);
            text::Register(label, cheats::Desc(i));
        }
        for (uint32_t i = 0; i < events::Count(); i++) {
            char label[32];
            std::snprintf(label, sizeof(label), "zadebug_desc_event_%u", i);
            text::Register(label, events::Desc(i));
            std::snprintf(label, sizeof(label), "zadebug_event_%u", i);
            text::Register(label, events::Name(i));
        }
        for (uint32_t k = 0; k < PaneSlots; k++) {
            char label[24];
            std::snprintf(label, sizeof(label), "zadebug_mon_%u", k);
            text::Register(label, s_Slots[k].name, true);
        }
        for (uint32_t i = 0; i < cheats::Count(); i++) {
            char label[32];
            std::snprintf(label, sizeof(label), "zadebug_cheat_%u", i);
            text::Register(label, cheats::Name(i));
        }
        text::Register("msg_option_setting_tab_01", s_Tab[0], true);
        text::Register("msg_option_setting_tab_02", s_Tab[1], true);
        text::Register("msg_option_setting_tab_03", s_Tab[2], true);

        Ctor::InstallAtOffset(off::GS_Ctor);
        Dtor::InstallAtOffset(off::GS_Dtor);
        MainHook::InstallAtOffset(off::GS_Main);
        RowCountHook::InstallAtOffset(off::GS_RowCount);
        GetRowInfo::InstallAtOffset(off::GS_GetRowInfo);
        SetRowTexts::InstallAtOffset(off::GS_SetRowTexts);
        SetValue::InstallAtOffset(off::GS_SetValue);
        SliderInc::InstallAtOffset(off::GS_SliderInc);
        SliderDec::InstallAtOffset(off::GS_SliderDec);
        InfoText::InstallAtOffset(off::GS_InfoText);
        TabNext::InstallAtOffset(off::GS_TabNext);
        TabPrev::InstallAtOffset(off::GS_TabPrev);
        SetupRestoreGuide::InstallAtOffset(off::GS_SetupRestoreGuide);
    }
}
