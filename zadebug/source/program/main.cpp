#include "lib.hpp"

#include <cstring>
#include "program/za/log.hpp"
#include "program/za/offsets.hpp"
#include "program/za/text.hpp"
#include "program/za/trace.hpp"
#include "program/za/dump.hpp"
#include "program/za/xmenu.hpp"
#include "program/za/debugpage.hpp"
#include "program/za/shinyalert.hpp"
#include "program/za/cooldown.hpp"
#include "program/za/invincible.hpp"
#include "program/za/mega.hpp"
#include "program/za/stash.hpp"
#include "program/za/settings.hpp"

#define ZADEBUG_VERSION "1.3.0"

extern "C" void exl_main(void* x0, void* x1) {
    ZA_LOG("LegendsZADebugMenu " ZADEBUG_VERSION " for Pokemon Legends Z-A 2.0.2 (build " ZA_BUILD_ID ")");

    // any other build: do nothing
    const auto base = exl::util::GetMainModuleInfo().m_Total.m_Start;
    int bad = 0;
    for (const auto& c : off::CodeChecks) {
        if (std::memcmp(reinterpret_cast<const void*>(base + c.offset), c.bytes, sizeof(c.bytes)) != 0) {
            ZA_LOG("[boot] code check failed: %s @ %#lx", c.name, static_cast<unsigned long>(c.offset));
            bad++;
        }
    }
#ifdef ZADEBUG_DIAG
    bad += za::trace::Check(base);
#endif
    if (bad) {
        ZA_LOG("[boot] %d checks failed: this isn't the game version ZADebug was built for, mod disabled", bad);
        return;
    }

    exl::hook::Initialize();
    za::text::Install();
    za::xmenu::Install();
    za::debugpage::Install();
    za::shinyalert::Install();
    za::mega::Install();
    za::cooldown::Install();
    za::invincible::Install();
    za::stash::Install();
#ifdef ZADEBUG_DIAG
    za::trace::Install(base);
    za::dump::Install();
    za::log::SetWriterHook([] { za::trace::Drain(); za::dump::Flush(); za::settings::SaveIfDirty(); });
#else
    za::log::SetWriterHook([] { za::settings::SaveIfDirty(); });
#endif
    ZA_LOG("[boot] hooks installed");
}

extern "C" NORETURN void exl_exception_entry() {
    EXL_ABORT("Default exception handler called!");
}
