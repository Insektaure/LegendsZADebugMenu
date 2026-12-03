#include "trace.hpp"

#ifdef ZADEBUG_DIAG   // needs trace_targets.inc from tools/gen_trace.py

#include <atomic>
#include <cstring>
#include "lib.hpp"
#include "log.hpp"

#define ZA_STR_(x) #x
#define ZA_STR(x) ZA_STR_(x)

namespace za::trace {

    namespace {
        struct Target {
            uintptr_t offset;
            const char* name;
            uint8_t bytes[8];
        };

#define ZA_TRACE(off, name, ...) { off, name, __VA_ARGS__ },
        constexpr Target Targets[] = {
#include "trace_targets.inc"
        };
#undef ZA_TRACE
        constexpr size_t Count = sizeof(Targets) / sizeof(Targets[0]);
        static_assert(Count == ZA_TRACE_COUNT);

        struct Record {
            uint32_t seq;               // ring position + 1 once written
            uint32_t idx;
            uint32_t n;
            uint64_t a0, a1, a2, ra, tid;
            uint64_t bt[12];
        };
        constexpr uint32_t RingSize = 2048;   // power of two
        Record s_Ring[RingSize];
        uint32_t s_Head = 0;
        uint32_t s_Tail = 0;
        uint32_t s_Calls[Count];
        uintptr_t s_Base = 0;
    }

    extern "C" __attribute__((visibility("hidden"))) uintptr_t za_trace_tramp[ZA_TRACE_COUNT];
    uintptr_t za_trace_tramp[ZA_TRACE_COUNT];

    // general regs only: v0-v7 may hold live arguments
    extern "C" __attribute__((target("general-regs-only"), used, visibility("hidden"))) void za_trace_record(uint64_t idx, uint64_t a0,
                                                                                       uint64_t a1, uint64_t a2,
                                                                                       uint64_t ra, uint64_t fp) {
        if (idx >= Count) return;
        uint32_t n = __atomic_fetch_add(&s_Calls[idx], 1u, __ATOMIC_RELAXED);
        if (n >= 16 && (n & 1023) != 0) return;
        uint32_t pos = __atomic_fetch_add(&s_Head, 1u, __ATOMIC_RELAXED);
        Record& r = s_Ring[pos & (RingSize - 1)];
        __atomic_store_n(&r.seq, 0u, __ATOMIC_RELAXED);
        r.idx = static_cast<uint32_t>(idx);
        r.n = n;
        r.a0 = a0;
        r.a1 = a1;
        r.a2 = a2;
        r.ra = ra;
        uint64_t tid;
        asm volatile("mrs %0, tpidr_el0" : "=r"(tid));
        r.tid = tid;
        for (int i = 0; i < 12; i++) r.bt[i] = 0;
        if (n < 2) {
            for (int i = 0; i < 12 && fp; i++) {
                if (fp & 0xf) break;
                uint64_t next = reinterpret_cast<uint64_t*>(fp)[0];
                r.bt[i] = reinterpret_cast<uint64_t*>(fp)[1];
                if (next <= fp || next - fp > 0x100000) break;
                fp = next;
            }
        }
        __atomic_store_n(&r.seq, pos + 1, __ATOMIC_RELEASE);
    }

    // x17 = target index
    asm(R"(
        .section .text.za_trace, "ax", %progbits
        .global za_trace_common
        .hidden za_trace_common
        .type za_trace_common, %function
        .balign 16
    za_trace_common:
        sub sp, sp, #0xc0
        stp x0, x1, [sp, #0x00]
        stp x2, x3, [sp, #0x10]
        stp x4, x5, [sp, #0x20]
        stp x6, x7, [sp, #0x30]
        stp x8, x9, [sp, #0x40]
        stp x10, x11, [sp, #0x50]
        stp x12, x13, [sp, #0x60]
        stp x14, x15, [sp, #0x70]
        stp x16, x17, [sp, #0x80]
        mrs x9, nzcv
        stp x18, x9, [sp, #0x90]
        stp x29, x30, [sp, #0xa0]
        add x29, sp, #0xa0
        ldr x5, [sp, #0xa0]
        mov x4, x30
        mov x3, x2
        mov x2, x1
        mov x1, x0
        mov x0, x17
        bl za_trace_record
        ldp x18, x9, [sp, #0x90]
        msr nzcv, x9
        ldp x0, x1, [sp, #0x00]
        ldp x2, x3, [sp, #0x10]
        ldp x4, x5, [sp, #0x20]
        ldp x6, x7, [sp, #0x30]
        ldp x8, x9, [sp, #0x40]
        ldp x10, x11, [sp, #0x50]
        ldp x12, x13, [sp, #0x60]
        ldp x14, x15, [sp, #0x70]
        ldp x16, x17, [sp, #0x80]
        ldp x29, x30, [sp, #0xa0]
        add sp, sp, #0xc0
        adrp x16, za_trace_tramp
        add x16, x16, :lo12:za_trace_tramp
        ldr x16, [x16, x17, lsl #3]
        br x16

        .global za_trace_stubs
        .hidden za_trace_stubs
        .balign 16
    za_trace_stubs:
        .set zi, 0
        .rept )" ZA_STR(ZA_TRACE_COUNT) R"(
        mov x17, #zi
        b za_trace_common
        .set zi, zi + 1
        .endr
        .text
    )");

    extern "C" __attribute__((visibility("hidden"))) char za_trace_stubs[];

    int Check(uintptr_t base) {
        int bad = 0;
        for (const auto& t : Targets)
            if (std::memcmp(reinterpret_cast<const void*>(base + t.offset), t.bytes, sizeof(t.bytes)) != 0) {
                ZA_LOG("[trace] code check failed: %s @ %#lx", t.name, static_cast<unsigned long>(t.offset));
                bad++;
            }
        return bad;
    }

    void Install(uintptr_t base) {
        s_Base = base;
        for (size_t i = 0; i < Count; i++) {
            uintptr_t stub = reinterpret_cast<uintptr_t>(za_trace_stubs) + 8 * i;
            za_trace_tramp[i] = exl::hook::Hook(base + Targets[i].offset, stub, true);
        }
        ZA_LOG("[trace] %lu functions traced", static_cast<unsigned long>(Count));
    }

    void Drain() {
        uint32_t head = __atomic_load_n(&s_Head, __ATOMIC_ACQUIRE);
        if (head - s_Tail > RingSize) {
            ZA_LOG("[trace] %u records lost (ring overrun)", head - s_Tail - RingSize);
            s_Tail = head - RingSize;
        }
        while (s_Tail != head) {
            Record& r = s_Ring[s_Tail & (RingSize - 1)];
            if (__atomic_load_n(&r.seq, __ATOMIC_ACQUIRE) != s_Tail + 1) break;
            const Target& t = Targets[r.idx];
            uintptr_t ra = r.ra - s_Base;
            ZA_LOG("[t] %s#%u (%#lx) x0=%#lx x1=%#lx x2=%#lx from %#lx tid=%#lx", t.name, r.n,
                   static_cast<unsigned long>(t.offset), static_cast<unsigned long>(r.a0),
                   static_cast<unsigned long>(r.a1), static_cast<unsigned long>(r.a2),
                   static_cast<unsigned long>(ra), static_cast<unsigned long>(r.tid & 0xffffffff));
            if (r.bt[0]) {
                char line[256];
                int n = 0;
                for (int i = 0; i < 12 && r.bt[i]; i++) {
                    uint64_t a = r.bt[i] - s_Base;
                    n += __builtin_snprintf(line + n, sizeof(line) - n, " %#lx", static_cast<unsigned long>(a));
                    if (n >= static_cast<int>(sizeof(line))) break;
                }
                ZA_LOG("[t]   stack:%s", line);
            }
            s_Tail++;
        }
    }
}

#endif
