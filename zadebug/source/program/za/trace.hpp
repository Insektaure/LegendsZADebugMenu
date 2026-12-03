#pragma once

#include <cstdint>

// Diag only: entry hooks on trace_targets.inc. The stub keeps x0-x18/x29/x30/NZCV and the recorder is
// general-regs-only, so FP args and x8 (sret) reach the original untouched.
namespace za::trace {
    // returns the number of code check failures
    int Check(uintptr_t base);
    void Install(uintptr_t base);
    // log writer thread
    void Drain();
}
