# Source me: keeps Ghidra/JDK self-contained in the repository's .tools/ (not committed)
P=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
export JAVA_HOME="$P/.tools/jdk-25.0.5.1+2"
export PATH="$JAVA_HOME/bin:$PATH"
export XDG_CONFIG_HOME="$P/.tools/ghidra-home/config"
export XDG_CACHE_HOME="$P/.tools/ghidra-home/cache"
export _JAVA_OPTIONS="-Duser.home=$P/.tools/ghidra-home"
GHIDRA="$P/.tools/ghidra_12.2_PUBLIC"
export GHIDRA_HEADLESS_MAXMEM=16G
