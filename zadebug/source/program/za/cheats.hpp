#pragma once

#include <cstdint>

// One-instruction patches. State is read back from the code, so dmnt changes show up too.
// Writes are refused if the instruction isn't one we know.
namespace za::cheats {
    enum class Kind { Toggle, Slider };

    uint32_t Count();
    const char16_t* Name(uint32_t i);
    const char16_t* Desc(uint32_t i);
    const char* Key(uint32_t i);
    Kind KindOf(uint32_t i);
    uint32_t Options(uint32_t i);
    // -1 = unknown instruction
    int Value(uint32_t i);
    uint32_t Display(uint32_t i, uint32_t value);
    // turning a cheat on resets its partner (the two shiny patches); reset = partner index or -1
    bool Set(uint32_t i, uint32_t value, int* reset = nullptr);
}
