#include "ui.hpp"

#include <cstring>
#include "game.hpp"
#include "lib.hpp"
#include "log.hpp"

namespace za::ui {

    namespace {
        bool Readable(uintptr_t p, size_t len) {
            if (!p || (p & 7)) return false;
            MemoryInfo mi{};
            u32 pi;
            if (svcQueryMemory(&mi, &pi, p) != 0 || !(mi.perm & 1) || mi.type == 0) return false;
            return p + len <= mi.addr + mi.size;
        }

        game::HashStr Hs(const char* s) { return { game::Fnv1a64(s), s, game::Len(s), 0 }; }
    }

    uintptr_t FindPane(void* textView, const char* path, const char* name) {
        auto tv = reinterpret_cast<uintptr_t>(textView);
        if (!Readable(tv, 0x90)) return 0;
        struct { uintptr_t a, b, obj; } ref{};
        uint64_t r78 = game::At<uint64_t>(textView, 0x78);
        uint64_t r80 = game::At<uint64_t>(textView, 0x80);
        game::Call<void>(off::Layout_LockRef, &ref, &r78, &r80, game::At<uint64_t>(textView, 0x88));
        uintptr_t found = 0;
        if (ref.a && ref.b && ref.obj) {
            auto hs = Hs(path);
            auto pane = game::Call<uintptr_t>(off::Layout_FindPane, ref.obj, &hs);
            size_t len = std::strlen(name) + 1;
            if (Readable(pane, 0x100))
                for (size_t o = 0; o + len <= 0x100 && !found; o++)
                    if (std::memcmp(reinterpret_cast<const void*>(pane + o), name, len) == 0) found = pane;
        }
        auto release = [](uintptr_t r) { if (r) (*reinterpret_cast<void (**)(uintptr_t)>(*reinterpret_cast<uintptr_t*>(r) + 0x18))(r); };
        release(ref.b);
        release(ref.a);
        return found;
    }

    bool SetPaneVisible(void* textView, const char* path, const char* name, bool visible) {
        auto tv = reinterpret_cast<uintptr_t>(textView);
        if (!Readable(tv, 0x90)) return false;
        struct { uintptr_t a, b, obj; } ref{};
        uint64_t r78 = game::At<uint64_t>(textView, 0x78);
        uint64_t r80 = game::At<uint64_t>(textView, 0x80);
        game::Call<void>(off::Layout_LockRef, &ref, &r78, &r80, game::At<uint64_t>(textView, 0x88));
        bool done = false;
        if (ref.a && ref.b && ref.obj) {
            auto hs = Hs(path);
            auto pane = game::Call<uintptr_t>(off::Layout_FindPane, ref.obj, &hs);
            size_t len = std::strlen(name) + 1;
            if (Readable(pane, 0x100)) {
                for (size_t o = 0; o + len <= 0x100; o++) {
                    if (std::memcmp(reinterpret_cast<const void*>(pane + o), name, len) != 0) continue;
                    uint8_t& flags = *reinterpret_cast<uint8_t*>(pane + 0x58);
                    flags = visible ? (flags | 1u) : (flags & ~1u);
                    done = true;
                    break;
                }
            }
        }
        auto release = [](uintptr_t r) { if (r) (*reinterpret_cast<void (**)(uintptr_t)>(*reinterpret_cast<uintptr_t*>(r) + 0x18))(r); };
        release(ref.b);
        release(ref.a);
        return done;
    }
}
