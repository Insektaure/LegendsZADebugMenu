#pragma once

#include <atomic>
#include <cstdint>

// Time spent in hot hooks, logged every 10 s.
namespace za::perf {
    enum Slot { HidRead, MsgHasLabel, MsgGetText, SlotCount };

    inline uint64_t Ticks() { uint64_t t; asm volatile("mrs %0, cntpct_el0" : "=r"(t)); return t; }

    void Add(Slot slot, uint64_t ticks);

    struct Scope {
        Slot slot;
        uint64_t start;
        explicit Scope(Slot s) : slot(s), start(Ticks()) {}
        ~Scope() { Add(slot, Ticks() - start); }
    };
}
