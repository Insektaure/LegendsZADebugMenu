#pragma once

#include <cstdint>

// Pane lookup like the game does at 0xfdee40. Visibility = bit 0 of pane+0x58 (see 0x9ba880).
namespace za::ui {
    // name is checked against the pane before it is returned
    uintptr_t FindPane(void* textView, const char* path, const char* name);

    bool SetPaneVisible(void* textView, const char* path, const char* name, bool visible);
}
