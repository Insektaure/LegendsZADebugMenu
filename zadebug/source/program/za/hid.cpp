#include "hid.hpp"

#include "lib.hpp"
#include "log.hpp"

// No polling of our own: hook the SDK reads and OR the last read of each (style, id).
namespace za::hid {

    namespace {
        constexpr int Styles = 5, Ids = 9;   // No1..No8 + Handheld (0x20)
        uint64_t s_Last[Styles][Ids];
        uint64_t s_Held = 0;
        Handler s_Handler = nullptr;
        Tick s_Tick = nullptr;
        uint32_t s_SeenMask = 0;

        int IdIndex(uint32_t id) { return id < 8 ? static_cast<int>(id) : (id == 0x20 ? 8 : -1); }

        void Observe(int style, bool plural, uint32_t id, const nn::hid::NpadBaseState& s) {
            uint32_t bit = 1u << (style * 2 + plural);
            if (!(s_SeenMask & bit)) {
                s_SeenMask |= bit;
                ZA_LOG("[hid] game reads style %d via %s (id %#x)", style, plural ? "GetNpadStates" : "GetNpadState", id);
            }
            int i = IdIndex(id);
            if (i < 0) return;
            s_Last[style][i] = (s.attributes & 1) ? s.buttons : 0;
            uint64_t held = 0;
            for (auto& st : s_Last)
                for (uint64_t b : st) held |= b;
            if (held != s_Held) {
                uint64_t down = held & ~s_Held;
                s_Held = held;
                if (s_Handler) s_Handler(down, held);
            }
            if (s_Tick) s_Tick();
        }
    }

#define ZA_NPAD_HOOKS(Style, idx)                                                                   \
    HOOK_DEFINE_TRAMPOLINE(GetOne##Style) {                                                        \
        static void Callback(nn::hid::Npad##Style##State* out, const uint32_t& id) {               \
            Orig(out, id);                                                                         \
            Observe(idx, false, id, *out);                                                         \
        }                                                                                          \
    };                                                                                             \
    HOOK_DEFINE_TRAMPOLINE(GetMany##Style) {                                                       \
        static int Callback(nn::hid::Npad##Style##State* out, int count, const uint32_t& id) {     \
            int n = Orig(out, count, id);                                                          \
            if (n > 0) Observe(idx, true, id, out[0]);                                             \
            return n;                                                                              \
        }                                                                                          \
    };

    ZA_NPAD_HOOKS(FullKey, 0)
    ZA_NPAD_HOOKS(Handheld, 1)
    ZA_NPAD_HOOKS(JoyDual, 2)
    ZA_NPAD_HOOKS(JoyLeft, 3)
    ZA_NPAD_HOOKS(JoyRight, 4)

#define ZA_NPAD_INSTALL(Style)                                                                                   \
    GetOne##Style::InstallAtFuncPtr(                                                                             \
        static_cast<void (*)(nn::hid::Npad##Style##State*, const uint32_t&)>(nn::hid::GetNpadState));            \
    GetMany##Style::InstallAtFuncPtr(                                                                            \
        static_cast<int (*)(nn::hid::Npad##Style##State*, int, const uint32_t&)>(nn::hid::GetNpadStates));

    void Install(Handler handler, Tick tick) {
        s_Handler = handler;
        s_Tick = tick;
        ZA_NPAD_INSTALL(FullKey)
        ZA_NPAD_INSTALL(Handheld)
        ZA_NPAD_INSTALL(JoyDual)
        ZA_NPAD_INSTALL(JoyLeft)
        ZA_NPAD_INSTALL(JoyRight)
    }

    uint64_t Held() { return s_Held; }
}
