#include "xmenu.hpp"

#include <cstdio>

#include "game.hpp"
#include "hid.hpp"
#include "log.hpp"
#include "text.hpp"
#include "settings.hpp"
#include "debugpage.hpp"
#include "shinyalert.hpp"
#include "ui.hpp"

#include <new>

// Y on the left list (state 1) opens the Debug menu. In state 2 Y is the party swap shortcut.
// The presenter lives for the whole game; 0xcf4cb0 runs once per opening.
namespace za::xmenu {

    namespace {
        constexpr int StateLeftList = 1;

        void* s_Menu = nullptr;
        void* s_View = nullptr;
        void* s_Root = nullptr;         // +0x50 = has input
        bool s_CaptureRoot = false;
        uint64_t s_UiThread = 0;
        uint64_t s_PendingY = 0;        // tick of the press

        uint64_t Ticks() { uint64_t t; asm volatile("mrs %0, cntpct_el0" : "=r"(t)); return t; }
        constexpr uint64_t TickHz = 19200000;
        int s_PadLogs = 0;

        int State() { return s_Menu ? game::At<int>(s_Menu, off::XMenu_State) : -1; }
        bool HasInput() { return s_Root && game::At<uint8_t>(s_Root, 0x50) == 1; }

        void Capture(void* root, const char* how) {
            if (!s_CaptureRoot) return;
            s_CaptureRoot = false;
            if (root != s_Root) ZA_LOG("[xmenu] input root %p (%s)", root, how);
            s_Root = root;
        }

        bool CanOpen(bool log) {
            int st = State();
            bool input = HasInput();
            if (st != StateLeftList || !input) {
                if (log && input) ZA_LOG("[xmenu] Y ignored (state %d)", st);
                return false;
            }
            return true;
        }

        // input comes on other threads; act on it in UiTick
        void OnPad(uint64_t down, uint64_t held) {
            if (s_PadLogs < 10) {
                s_PadLogs++;
                ZA_LOG("[pad] held=%#lx down=%#lx thread=%#lx", static_cast<unsigned long>(held),
                       static_cast<unsigned long>(down), static_cast<unsigned long>(game::ThreadId()));
            }
            debugpage::OnPad(down);
            if ((down & hid::Y) && s_Menu && CanOpen(true))
                s_PendingY = Ticks();
        }

        // returns a ref through x8
        struct SretRef {
            void* p;
            SretRef(const SretRef&) = delete;
            ~SretRef() {}
        };

        [[maybe_unused]] bool ScreenRegistered(const game::HashStr* name) {
            using Fn = SretRef (*)(void*, const game::HashStr*);
            auto fn = reinterpret_cast<Fn>(game::Base() + off::Screen_Find);
            alignas(8) uint8_t slot[sizeof(SretRef)];
            auto* ref = ::new (static_cast<void*>(slot)) SretRef(fn(reinterpret_cast<void*>(game::Base() + off::ScreenRegistry), name));
            void* screen = ref->p;
            if (screen) {
                auto release = *reinterpret_cast<void (**)(void*)>(*reinterpret_cast<uintptr_t*>(screen) + 0x60);
                release(screen);
            }
            return screen != nullptr;
        }

        // Debug menu = Help & Settings opened through the game's L path, with our labels.
        // A real L press puts the original labels back.
        bool s_DebugMenu = false;

        [[maybe_unused]] void* HelpPresenter() {
            uintptr_t g = *reinterpret_cast<uintptr_t*>(game::Base() + off::UiGlobalsPtr);
            if (!g || !*reinterpret_cast<uint32_t*>(g + 0x100)) return nullptr;
            return *reinterpret_cast<void**>(g + 0xa8);
        }

        void* Help() { return s_Menu ? game::At<void*>(s_Menu, off::XMenu_OptionPresenter) : nullptr; }
        void* HelpText() { void* h = Help(); return h ? game::At<void*>(h, 0xe0) : nullptr; }

        // same test as 0x41695c: with tips the slots are tips/controls/settings, else controls/settings/none
        bool TipsEnabled() {
            uintptr_t fm = *reinterpret_cast<uintptr_t*>(game::Base() + off::FlagsPtr);
            if (!fm || !*reinterpret_cast<uint32_t*>(fm + 0x200)) return true;
            return game::Call<uint64_t>(off::Flags_Get, fm, "FLAG_TIPS_ENABLE") & 1;
        }

        game::HashStr Hs(const char* s) { return { game::Fnv1a64(s), s, game::Len(s), 0 }; }

        void ApplyHelpLabels(bool debug) {
            void* tv = HelpText();
            if (!tv) return;
            bool tips = TipsEnabled();
            for (int slot = 0; slot < 3; slot++) {
                char icon[48], big[48];
                std::snprintf(icon, sizeof(icon), "L_button_%02d/P_icon_00", slot);
                std::snprintf(big, sizeof(big), "L_button_%02d/P_icon_big_00", slot);
                if (debug) {
                    char path[48], label[24];
                    std::snprintf(path, sizeof(path), "L_button_%02d/T_option_top_00", slot);
                    std::snprintf(label, sizeof(label), "zadebug_cat_%d", slot);
                    auto pane = Hs(path), file = Hs("option_top"), name = Hs(label);
                    game::Call<void>(off::Text_SetPane, tv, &pane, &file, &name);
                } else {
                    game::Call<void>(off::HelpSettings_SetLabel, tv, slot, tips ? slot : slot + 1);
                }
                ui::SetPaneVisible(tv, icon, "P_icon_00", !debug);
                ui::SetPaneVisible(tv, big, "P_icon_big_00", !debug);
            }
            ui::SetPaneVisible(tv, "P_title_00", "P_title_00", !debug);
            ui::SetPaneVisible(tv, "P_icon_option_00", "P_icon_option_00", !debug);
        }

        void OpenDebug() {
            s_DebugMenu = true;   // before the L handler, its hook reads it
            bool ok = game::Call<uint64_t>(off::XMenu_OnLButton, s_Menu) & 1;
            if (!ok) { ZA_LOG("[xmenu] Y: L handler refused"); s_DebugMenu = false; return; }
            ZA_LOG("[xmenu] Y: Debug menu opening");
        }

        bool s_InTick = false;

        void UiTick() {
            if (s_InTick) return;
            s_InTick = true;
            debugpage::OnTick();
            shinyalert::OnTick();
            if (s_PendingY) {
                uint64_t age = Ticks() - s_PendingY;
                s_PendingY = 0;
                if (age > TickHz / 1000 * 300) ZA_LOG("[xmenu] Y expired");
                else if (s_Menu && CanOpen(false)) {
                    ZA_LOG("[xmenu] Y: opening, %lu us after the press", static_cast<unsigned long>(age / (TickHz / 1000000)));
                    OpenDebug();
                }
            }
            s_InTick = false;
        }


        struct GuideEntry {
            uint32_t icon;          // B=5, Y=7, ZR=9, L=10, R=11
            uint32_t button;        // hid bit
            void* text;
            uint8_t functor[0x40];
            game::HashStr extra;
        };
        static_assert(sizeof(GuideEntry) == 0x70);

        // Guide_EntrySetText returns by value through x8; a non-trivial return type makes the compiler pass &slot in x8.
        struct SretText {
            void* p;
            SretText(const SretText&) = delete;
            ~SretText() {}
        };
        static_assert(sizeof(SretText) == 8);

        void MakeEntryText(void** slot, const game::HashStr* file, const game::HashStr* label) {
            using Fn = SretText (*)(const game::HashStr*, const game::HashStr*);
            auto fn = reinterpret_cast<Fn>(game::Base() + off::Guide_EntrySetText);
            ::new (static_cast<void*>(slot)) SretText(fn(file, label));
        }

        alignas(16) GuideEntry s_Hint;
        bool s_HintLive = false;
        int s_BuildState = -1;

        void BuildHint(void* menu, int* counter, auto add) {
            s_Hint = {};
            s_Hint.icon = 7;
            s_Hint.button = 3;
            game::HashStr file = game::MakeHashStr("main_menu");
            game::HashStr label = game::MakeHashStr(text::LabelDebugHint);
            MakeEntryText(&s_Hint.text, &file, &label);
            game::Call<void>(off::Guide_EntryInitFunctor, s_Hint.functor);
            s_Hint.extra = { 0xCBF29CE484222645ull, "", 0, 0 };
            game::Call<void>(off::HashStr_Destroy, &label);
            game::Call<void>(off::HashStr_Destroy, &file);
            s_HintLive = true;
            add(menu, &s_Hint, counter);
        }
    }

    HOOK_DEFINE_TRAMPOLINE(XMenuCtor) {
        static void Callback(void* self) {
            log::Start();
            settings::Load();
            Orig(self);
            s_Menu = self;
            s_View = nullptr;
            s_Root = nullptr;
            ZA_LOG("[xmenu] ctor %p", self);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(XMenuDtor) {
        static void Callback(void* self) {
            ZA_LOG("[xmenu] dtor %p", self);
            if (self == s_Menu) { s_Menu = nullptr; s_View = nullptr; s_Root = nullptr; }
            Orig(self);
        }
    };

    // the next root enable after this is the menu's root
    HOOK_DEFINE_TRAMPOLINE(XMenuOpen) {
        static uint64_t Callback(void* self) {
            log::Start();
            uint64_t ret = Orig(self);
            s_Menu = self;
            s_View = game::At<void*>(self, off::XMenu_View);
            s_UiThread = game::ThreadId();
            s_CaptureRoot = true;
            ZA_LOG("[xmenu] open: state=%d thread=%#lx", State(), static_cast<unsigned long>(s_UiThread));
            return ret;
        }
    };

    HOOK_DEFINE_TRAMPOLINE(XMenuChangeState) {
        static void Callback(void* self, int state) {
            ZA_LOG("[xmenu] state %d -> %d (thread %#lx)", game::At<int>(self, off::XMenu_State), state,
                   static_cast<unsigned long>(game::ThreadId()));
            Orig(self, state);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(ViewDeactivate) {
        static void Callback(void* view) {
            bool ours = view && view == s_View;
            if (ours) s_CaptureRoot = true;
            Orig(view);
            if (ours) s_CaptureRoot = false;
        }
    };

    HOOK_DEFINE_TRAMPOLINE(ViewActivate) {
        static void Callback(void* view) {
            bool ours = view && view == s_View;
            if (ours) s_CaptureRoot = true;
            Orig(view);
            if (ours) {
                s_CaptureRoot = false;
                if (s_DebugMenu) { ZA_LOG("[xmenu] Debug menu closed"); s_DebugMenu = false; }
            }
        }
    };

    HOOK_DEFINE_TRAMPOLINE(UiInputEnable) {
        static void Callback(void* root) { Capture(root, "enable"); Orig(root); }
    };

    HOOK_DEFINE_TRAMPOLINE(UiInputDisable) {
        static void Callback(void* root) { Capture(root, "disable"); Orig(root); }
    };

    HOOK_DEFINE_TRAMPOLINE(GuideAddEntry) {
        static void Callback(void* menu, GuideEntry* entry, uint64_t cond, int* counter) {
            Orig(menu, entry, cond, counter);
            if (s_BuildState == StateLeftList && entry != &s_Hint && entry->icon == 5 && entry->button == 1 && !s_HintLive) {
                BuildHint(menu, counter, [](void* m, GuideEntry* e, int* c) { Orig(m, e, 0, c); });
                ZA_LOG("[xmenu] Y hint added");
            }
        }
    };

    HOOK_DEFINE_TRAMPOLINE(GuideBuild) {
        static void Callback(void* menu, int state) {
            s_BuildState = state;
            Orig(menu, state);
            s_BuildState = -1;
            if (s_HintLive) {
                game::Call<void>(off::Guide_EntryDestroy, &s_Hint);
                s_HintLive = false;
            }
        }
    };

    // sets the labels on first open, redo ours after it
    HOOK_DEFINE_TRAMPOLINE(HelpSetup) {
        static void Callback(void* presenter) {
            Orig(presenter);
            if (s_DebugMenu) ApplyHelpLabels(true);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(LButton) {
        static uint64_t Callback(void* menu) {
            ApplyHelpLabels(s_DebugMenu);
            return Orig(menu);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(HelpDecide) {
        static void Callback(void* presenter, uint32_t which) {
            if (s_DebugMenu && presenter == Help() && which <= 3) {
                int slot = TipsEnabled() ? static_cast<int>(which) : static_cast<int>(which) - 1;
                if (slot < 0 || slot > 2) slot = 0;
                ZA_LOG("[xmenu] Debug menu: category %d", slot);
                debugpage::Expect(slot);
                Orig(presenter, 2u);
                return;
            }
            Orig(presenter, which);
        }
    };

    // per-frame UIKit root update: UI calls are safe here
    HOOK_DEFINE_TRAMPOLINE(UikitRootUpdate) {
        static void Callback(void* root, void* ctx) {
            Orig(root, ctx);
            UiTick();
        }
    };

    void Install() {
        XMenuCtor::InstallAtOffset(off::XMenu_Ctor);
        XMenuDtor::InstallAtOffset(off::XMenu_Dtor);
        XMenuOpen::InstallAtOffset(off::XMenu_Update);
        XMenuChangeState::InstallAtOffset(off::XMenu_ChangeState);
        ViewDeactivate::InstallAtOffset(off::View_Deactivate);
        ViewActivate::InstallAtOffset(off::View_Activate);
        UiInputEnable::InstallAtOffset(off::UiInput_Enable);
        UiInputDisable::InstallAtOffset(off::UiInput_Disable);
        GuideAddEntry::InstallAtOffset(off::Guide_AddEntry);
        GuideBuild::InstallAtOffset(off::XMenu_BuildGuide);
        hid::Install(OnPad, nullptr);
        UikitRootUpdate::InstallAtOffset(off::UikitRoot_Update);
        HelpSetup::InstallAtOffset(off::HelpSettings_Setup);
        LButton::InstallAtOffset(off::XMenu_OnLButton);
        HelpDecide::InstallAtOffset(off::HelpSettings_OnDecide);
        text::Register("zadebug_cat_0", u"Items");
        text::Register("zadebug_cat_1", u"Cheats");
        text::Register("zadebug_cat_2", u"Force Encounter");
    }
}
