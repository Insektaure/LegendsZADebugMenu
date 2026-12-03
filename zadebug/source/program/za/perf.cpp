#include "perf.hpp"

#include "log.hpp"

namespace za::perf {

    namespace {
        constexpr uint64_t TickHz = 19200000;
        constexpr uint64_t Period = TickHz * 10;
        constexpr const char* Names[SlotCount] = { "hid", "msg.has", "msg.get" };

        std::atomic<uint64_t> s_Calls[SlotCount];
        std::atomic<uint64_t> s_Ticks[SlotCount];
        std::atomic<uint64_t> s_Max[SlotCount];
        std::atomic<uint64_t> s_PeriodStart{0};
        std::atomic_flag s_Reporting = ATOMIC_FLAG_INIT;

        void Report(uint64_t now, uint64_t start) {
            char line[256];
            int n = 0;
            for (int i = 0; i < SlotCount; i++) {
                uint64_t c = s_Calls[i].exchange(0), t = s_Ticks[i].exchange(0), m = s_Max[i].exchange(0);
                n += __builtin_snprintf(line + n, sizeof(line) - n, " %s: %lu calls %lu us (max %lu us)", Names[i],
                                        static_cast<unsigned long>(c), static_cast<unsigned long>(t * 1000000 / TickHz),
                                        static_cast<unsigned long>(m * 1000000 / TickHz));
                if (n >= static_cast<int>(sizeof(line))) break;
            }
            ZA_LOG("[perf] last %lus:%s", static_cast<unsigned long>((now - start) / TickHz), line);
        }
    }

    void Add(Slot slot, uint64_t ticks) {
        s_Calls[slot].fetch_add(1, std::memory_order_relaxed);
        s_Ticks[slot].fetch_add(ticks, std::memory_order_relaxed);
        uint64_t m = s_Max[slot].load(std::memory_order_relaxed);
        while (ticks > m && !s_Max[slot].compare_exchange_weak(m, ticks, std::memory_order_relaxed)) {}

        uint64_t now = Ticks();
        uint64_t start = s_PeriodStart.load(std::memory_order_relaxed);
        if (start == 0) { s_PeriodStart.store(now, std::memory_order_relaxed); return; }
        if (now - start < Period) return;
        if (s_Reporting.test_and_set(std::memory_order_acquire)) return;
        s_PeriodStart.store(now, std::memory_order_relaxed);
        Report(now, start);
        s_Reporting.clear(std::memory_order_release);
    }
}
