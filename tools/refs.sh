#!/bin/bash
# Ghidra references to main offsets. Usage: tools/refs.sh <hex offset>...
P=$(cd "$(dirname "$0")/.." && pwd)
source "$P/tools/ghidra-env.sh"
"$GHIDRA/support/analyzeHeadless" "$P/work/ghidra" za202 -process main.elf -noanalysis -readOnly \
  -scriptPath "$P/tools/ghidra" -postScript Refs.java "$@" 2>&1 | grep "Refs.java>" | sed 's/.*Refs.java> //; s/ (GhidraScript).*//'
