#include "text.hpp"

#include "game.hpp"
#include "log.hpp"

namespace za::text {

    namespace {
        struct Entry {
            uint64_t hash;
            const char16_t* text;
            bool pageOnly;
        };

        constexpr int MaxEntries = 192;   // about 100 used (cheats, events, stash slots, row slots, tabs, banner): an overflow drops labels
        Entry s_Entries[MaxEntries] = {
            { game::Fnv1a64(LabelDebugHint), u"Debug", false },
        };
        int s_Count = 1;
        bool s_PageActive = false;

        const Entry* Find(const game::HashStr* label) {
            if (!label) return nullptr;
            for (int i = 0; i < s_Count; i++) {
                const Entry& e = s_Entries[i];
                if (e.hash == label->hash && (!e.pageOnly || s_PageActive)) return &e;
            }
            return nullptr;
        }

        void Write(void* out, const char16_t* s) {
            game::Call<void>(off::Str16_Clear, out);
            for (; *s; s++)
                if (!game::Call<bool>(off::Str16_Push, out, static_cast<int16_t>(*s))) break;
            game::Call<void>(off::Str16_End, out);
        }
    }

    void Register(const char* label, const char16_t* text, bool pageOnly) {
        if (s_Count >= MaxEntries) { ZA_LOG("[text] too many labels, %s ignored", label); return; }
        s_Entries[s_Count++] = { game::Fnv1a64(label), text, pageOnly };
    }

    void SetPageActive(bool active) { s_PageActive = active; }

    HOOK_DEFINE_TRAMPOLINE(MsgHasLabel) {
        static bool Callback(void* table, const game::HashStr* label) {
            if (Find(label)) return true;
            return Orig(table, label);
        }
    };

    HOOK_DEFINE_TRAMPOLINE(MsgGetText) {
        static uint16_t Callback(void* table, const game::HashStr* label, void* out) {
            if (const Entry* e = Find(label)) {
                Write(out, e->text);
                return 0;
            }
            return Orig(table, label, out);
        }
    };

    void Install() {
        MsgHasLabel::InstallAtOffset(off::Msg_HasLabel);
        MsgGetText::InstallAtOffset(off::Msg_GetText);
    }
}
