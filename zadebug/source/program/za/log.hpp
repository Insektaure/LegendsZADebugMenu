#pragma once

// sd:/config/LegendsZADebugMenu/zadebug.log
// fs isn't ready at module init, lines are buffered until Start().
namespace za::log {
    void Start();
    void Write(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
    // runs on the writer thread before each write
    void SetWriterHook(void (*hook)());
    // synchronous write (~20 ms), use before something that may crash
    void Flush();
}

#define ZA_LOG(...) ::za::log::Write(__VA_ARGS__)
