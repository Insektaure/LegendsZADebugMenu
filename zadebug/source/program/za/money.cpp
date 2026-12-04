#include "money.hpp"

#include "game.hpp"
#include "log.hpp"

namespace za::money {

    uint32_t Max() { return game::Call<uint32_t>(off::Money_Max); }
    uint32_t Get() { return game::Call<uint32_t>(off::Money_Get); }

    void Set(uint32_t value) {
        uint32_t max = Max();
        if (!max) return;
        if (value > max) value = max;
        game::Call<void>(off::Money_Set, value);
        ZA_LOG("[money] set to %u", Get());
    }
}
