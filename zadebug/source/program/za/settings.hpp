#pragma once

// sd:/config/LegendsZADebugMenu/settings.ini, key=value per cheat.
namespace za::settings {
    // after log::Start (SD mounted); falls back to the pre-0.12 sd:/config/zadebug file
    void Load();
    // saved later by the log writer thread
    void MarkDirty();
    void SaveIfDirty();
}
