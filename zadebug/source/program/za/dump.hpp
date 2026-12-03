#pragma once

// Diag only: dumps the UI scene buffers read by 0x10ba720 to sd:/config/LegendsZADebugMenu/tree_N.bin.
namespace za::dump {
    void Install();
    // log writer thread
    void Flush();
}
