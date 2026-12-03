#pragma once

#include <cstdint>

// Debug page = a GameSettingPage claimed right after Expect(), with our rows.
namespace za::debugpage {
    void Install();
    // 0 items, 1 cheats, 2 force encounter
    void Expect(int category);
    bool Active();
    void OnPad(uint64_t down);
    void OnTick();
}
