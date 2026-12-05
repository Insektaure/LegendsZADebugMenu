# LegendsZADebugMenu: building and updating

LegendsZADebugMenu is an exlaunch module (`subsdk9`) for Pokémon Legends: Z-A 2.0.2 (main build ID `B1F12FD919EAE86A`).
On any other build the boot code checks fail and the mod doesn't hook anything.

## Layout
- `zadebug/`: the exlaunch project ([shadowninja108/exlaunch](https://github.com/shadowninja108/exlaunch)). The mod
  itself is in `zadebug/source/program/` (`main.cpp`, `za/*`); everything else is exlaunch.
  - `za/xmenu.cpp`: Y hint in the X menu, Debug menu (the game's Help & Settings with our three buttons).
  - `za/debugpage.cpp`: the Debug pages (a GameSettingPage with our rows): Items, Cheats, Force Encounter.
  - `za/items.cpp`, `za/cheats.cpp`, `za/events.cpp`, `za/encounters.cpp`, `za/settings.cpp`: bag access, code-patch
    cheats, Mystery Gift flags (system flag map of the flag manager), forced encounters, `settings.ini`.
  - `za/money.cpp`, `za/shinyalert.cpp`, `za/mega.cpp`, `za/cooldown.cpp`, `za/invincible.cpp`: Money row, and the
    cheats that hook a game function (or replace a vtable slot) instead of patching one instruction (Shiny Alert,
    Infinite Mega Energy, No Move Cooldowns, Invincible Pokémon). `za/team.cpp`: player-side check they share.
  - `za/stash.cpp`: Shiny Stash tab (stash reader, game map pin).
  - `za/text.cpp`, `za/ui.cpp`, `za/hid.cpp`, `za/log.cpp`: our UI texts, pane lookup, pad input, async SD log.
  - `za/trace.cpp`, `za/dump.cpp`, `za/perf.cpp`: diagnostics, only built with `-DZADEBUG_DIAG`.
- **Generated** files (don't edit by hand):
  - `za/offsets.hpp`: every hooked or called game function / global, with 8-byte code checks (`tools/gen_offsets.py`);
  - `za/items_data.inc`: bag pockets from PKHeX's `ItemStorage9ZA` (`tools/gen_items.py`);
  - `za/encounters_data.inc`: Force Encounter list from the community encounter codes (`tools/gen_encounters.py`);
  - `za/spawners_data.inc`: spawn point positions for the Shiny Stash tab, from Shiny Stash Live Map's
    `romfs/t1..t4_point_spawners.txt` (`tools/gen_spawners.py <romfs dir> <out .inc>`);
  - `za/trace_targets.inc`: diagnostics only, not in the repository: generate it with `tools/gen_trace.py` before a
    diagnostics build.
- `config.json`: npdm settings. It must keep the game's MMU flags (`disable_device_address_space_merge: true`,
  flags `0x37`): with the exlaunch default (`0x17`) the game runs badly.
- `tools/`: Python and Ghidra scripts (below).

## Build
With Docker (nothing to install on the machine):

```sh
cd zadebug
docker run --rm -u $(id -u):$(id -g) -v "$PWD":/src -w /src devkitpro/devkita64:20260219 make -j12
```

Or with a local [devkitPro](https://devkitpro.org) devkitA64: `cd zadebug && make -j12`.

Output: `zadebug/deploy/subsdk9` and `zadebug/deploy/main.npdm`. Copy them to
`atmosphere/contents/0100F43008C44000/exefs/` on the SD card (`zadebug/out/` holds that layout after a build).

Diagnostics build (call tracer, UI tree dumps): add `-DZADEBUG_DIAG` to `CXX_FLAGS` in `zadebug/config.mk`.

## Local data (not in this repository)
Put these next to the repository (they're ignored by git):
- your console keys (`prod.keys`), and dumps of the base game and the 2.0.2 update (NSP);
- `work/`: extracted files (`work/exefs/main` is the 2.0.2 `main` NSO; analysis output);
- `ref/`: third-party sources:
  ```sh
  git clone https://github.com/kwsch/PKHeX ref/PKHeX
  git clone https://github.com/entropiccode/legends_za_item_codes ref/legends_za_item_codes
  git clone https://github.com/Martmists-GH/switch-mods ref/switch-mods
  ```
- `.tools/`: a Python venv (`numpy`, `lz4`, `cryptography`, `capstone`), and for analysis JDK 25 and Ghidra 12.2
  (see `tools/ghidra-env.sh`). Keep them in the repository folder, not system-wide.

Keys are only read by the scripts in-process and are never printed or stored.

## New game update
1. Extract the update's ExeFS: `python3 tools/exefs.py <prod.keys> <upd.tik> <upd program.nca> work/exefs`.
2. Find the new offset of every entry of `tools/gen_offsets.py` (the analysis tools below help), update the list and
   `BUILD_ID`, then `python3 tools/gen_offsets.py work/exefs/main zadebug/source/program/za/offsets.hpp`.
3. Check the cheat instructions in `za/cheats.cpp` and `za/encounters.cpp` (offset and original instruction) against
   the new `main`, and the build ID string in `main.cpp`.
4. Items or encounter lists: `python3 tools/gen_items.py ref/PKHeX/.../ItemStorage9ZA.cs zadebug/source/program/za/items_data.inc`,
   `python3 tools/gen_encounters.py "ref/legends_za_item_codes/<version> codes/pokemon_encounter_codes.txt" zadebug/source/program/za/encounters_data.inc`.
5. Rebuild.

## Analysis tools
- `nso.py` (NSO loader), `exefs.py`, `romfs_patch.py` (base + update RomFS, compressed BKTR layer), `trinity.py`
  (the game's Trinity archive, Oodle via ooz), `sarc.py`, `bflyt.py` (UI layouts), `gfmsg.py` (message files),
  `fbdump.py` (FlatBuffers).
- `nso2elf.py`: `main` to an ELF for Ghidra. Ghidra project: `work/ghidra/za202`, imported headless with
  `ghidra/LightAnalysis.java` as pre-script (turns off the slow analyzers).
- `decomp.sh <out> <offset>...`: decompile functions in parallel (`ghidra/DecompileParallel.java`); `refs.sh`: references.
- `xref.py` (string / address xrefs), `callers.py` (BL/B callers and data pointers), `disasm.py`, `funcstart.py`,
  `vtable.py`, `hashfind.py` (FNV-1a path hashes).

## Runtime
Log: `sd:/config/LegendsZADebugMenu/zadebug.log`. Settings: `sd:/config/LegendsZADebugMenu/settings.ini`.
