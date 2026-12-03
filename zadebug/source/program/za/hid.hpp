#pragma once

#include <cstdint>

namespace nn::hid {
    struct AnalogStickState { int32_t x, y; };

    struct NpadBaseState {
        int64_t samplingNumber;
        uint64_t buttons;
        AnalogStickState analogStickL;
        AnalogStickState analogStickR;
        uint32_t attributes;
        uint32_t reserved;
    };
    static_assert(sizeof(NpadBaseState) == 0x28);

    struct NpadFullKeyState : NpadBaseState {};
    struct NpadHandheldState : NpadBaseState {};
    struct NpadJoyDualState : NpadBaseState {};
    struct NpadJoyLeftState : NpadBaseState {};
    struct NpadJoyRightState : NpadBaseState {};

    void GetNpadState(NpadFullKeyState* out, const uint32_t& id);
    void GetNpadState(NpadHandheldState* out, const uint32_t& id);
    void GetNpadState(NpadJoyDualState* out, const uint32_t& id);
    void GetNpadState(NpadJoyLeftState* out, const uint32_t& id);
    void GetNpadState(NpadJoyRightState* out, const uint32_t& id);
    int GetNpadStates(NpadFullKeyState* out, int count, const uint32_t& id);
    int GetNpadStates(NpadHandheldState* out, int count, const uint32_t& id);
    int GetNpadStates(NpadJoyDualState* out, int count, const uint32_t& id);
    int GetNpadStates(NpadJoyLeftState* out, int count, const uint32_t& id);
    int GetNpadStates(NpadJoyRightState* out, int count, const uint32_t& id);
}

namespace za::hid {
    enum Button : uint64_t {
        A = 1ull << 0, B = 1ull << 1, X = 1ull << 2, Y = 1ull << 3,
        L = 1ull << 6, R = 1ull << 7, ZL = 1ull << 8, ZR = 1ull << 9, Plus = 1ull << 10, Minus = 1ull << 11,
    };

    using Handler = void (*)(uint64_t down, uint64_t held);

    using Tick = void (*)();

    // handler on button changes, tick on every read (any thread)
    void Install(Handler handler, Tick tick);

    uint64_t Held();
}
