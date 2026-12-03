#include "dump.hpp"

#include <atomic>
#include <cstdio>
#include <cstring>
#include "game.hpp"
#include "lib.hpp"
#include "log.hpp"
#include "nn/fs.hpp"

namespace nn::fs {
    Result DeleteFile(const char* path);
}

namespace za::dump {

    namespace {
        constexpr int MaxDumps = 6;
        constexpr uintptr_t Before = 0x4000;
        constexpr size_t BufSize = 0x40000;

        struct Slot {
            std::atomic<int> state{0};            // 0 free, 1 filled, 2 written
            uintptr_t start = 0, root = 0;
            size_t len = 0;
            alignas(16) uint8_t data[BufSize];
        };
        Slot s_Slots[2];
        int s_Count = 0;
        uintptr_t s_Seen[MaxDumps];
        int s_Written = 0;
    }

    HOOK_DEFINE_TRAMPOLINE(UiSceneBuild) {
        static void Callback(void* scene, int32_t* root, uint8_t flag) {
            if (s_Count < MaxDumps && root) {
                MemoryInfo mi{};
                u32 pi;
                uintptr_t r = reinterpret_cast<uintptr_t>(root);
                if (svcQueryMemory(&mi, &pi, r) == 0 && (mi.perm & 1)) {
                    uintptr_t lo = mi.addr, hi = mi.addr + mi.size;
                    uintptr_t start = r - Before > lo && r > Before ? r - Before : lo;
                    uintptr_t end = start + BufSize < hi ? start + BufSize : hi;
                    bool seen = false;
                    for (int i = 0; i < s_Count; i++) seen |= s_Seen[i] == start;
                    for (auto& s : s_Slots) {
                        int expected = 0;
                        if (seen || !s.state.compare_exchange_strong(expected, 3)) continue;
                        s.start = start;
                        s.root = r;
                        s.len = end - start;
                        std::memcpy(s.data, reinterpret_cast<const void*>(start), s.len);
                        s.state.store(1, std::memory_order_release);
                        s_Seen[s_Count++] = start;
                        ZA_LOG("[dump] tree %d: scene=%p root=%#lx (offset %#lx) region=[%#lx,+%#lx) from %#lx", s_Count,
                               scene, static_cast<unsigned long>(r), static_cast<unsigned long>(r - start),
                               static_cast<unsigned long>(mi.addr), static_cast<unsigned long>(mi.size),
                               static_cast<unsigned long>(reinterpret_cast<uintptr_t>(__builtin_return_address(0)) -
                                                          game::Base()));
                        break;
                    }
                }
            }
            Orig(scene, root, flag);
        }
    };

    void Install() { UiSceneBuild::InstallAtOffset(off::UiScene_Build); }

    void Flush() {
        for (auto& s : s_Slots) {
            if (s.state.load(std::memory_order_acquire) != 1) continue;
            char path[64];
            std::snprintf(path, sizeof(path), "sd:/config/LegendsZADebugMenu/tree_%d.bin", ++s_Written);
            nn::fs::DeleteFile(path);
            nn::fs::FileHandle f;
            if (nn::fs::CreateFile(path, s.len) == 0 && nn::fs::OpenFile(&f, path, nn::fs::OpenMode_Write) == 0) {
                auto opt = nn::fs::WriteOption::CreateOption(nn::fs::WriteOptionFlag_Flush);
                nn::fs::WriteFile(f, 0, s.data, s.len, opt);
                nn::fs::CloseFile(f);
                ZA_LOG("[dump] wrote %s (%#lx bytes, root at %#lx)", path, static_cast<unsigned long>(s.len),
                       static_cast<unsigned long>(s.root - s.start));
            }
            s.state.store(0, std::memory_order_release);
        }
    }
}
