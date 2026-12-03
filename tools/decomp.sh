#!/bin/bash
# Decompile functions in parallel with the Ghidra project. Usage: tools/decomp.sh <out subdir> <hex offset>...
set -e
P=$(cd "$(dirname "$0")/.." && pwd)
source "$P/tools/ghidra-env.sh"
out="$P/work/dec/$1"; shift
list=$(mktemp -p "$P/work/dec" list.XXXX)
printf '%s\n' "$@" > "$list"
"$GHIDRA/support/analyzeHeadless" "$P/work/ghidra" za202 -process main.elf -noanalysis -readOnly \
  -scriptPath "$P/tools/ghidra" -postScript DecompileParallel.java "$list" "$out" 12 2>&1 \
  | grep -E "DecompileParallel.java>|ERROR" | sed 's/.*> //; s/ (GhidraScript).*//' | grep -v '^decompiled [0-9]*/' || true
rm -f "$list"
