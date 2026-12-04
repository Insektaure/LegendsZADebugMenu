#pragma once

#include <cstdint>

// Mystery Gift flags of past distributions. Turning one on does what receiving the gift did:
// the game keeps the flag and writes it with the next save. It can't be turned off.
namespace za::events {
    uint32_t Count();
    const char16_t* Name(uint32_t i);
    const char16_t* Desc(uint32_t i);
    // 1 when every flag of the event is set, -1 = flags not available yet
    int Value(uint32_t i);
    bool Enable(uint32_t i);
}
