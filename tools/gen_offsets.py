"""Generate zadebug/source/program/za/offsets.hpp: named offsets in main + 8-byte code checks read from the binary.

Usage: gen_offsets.py <main NSO> <out offsets.hpp>
Every hooked or called game function must be listed here, so a different game build is refused at boot.
"""
import sys

from nso import load_nso

BUILD_ID = 'B1F12FD919EAE86A'

# name, offset, what it is (2.0.2)
FUNCS = [
    ('XMenu_Update', 0xcf4cb0, 'X menu presenter per-frame update (vtable 0x3deead8 slot 23)'),
    ('XMenu_ChangeState', 0x40a748, 'X menu ChangeState(this, state); state at this+0x160'),
    ('XMenu_BuildGuide', 0x410400, 'X menu button guide (hints) builder'),
    ('XMenu_BindShortcuts', 0x413dc4, 'X menu: binds Shortcut_00..05 widgets to handlers'),
    ('View_Deactivate', 0x6b5434, 'UI view: disable input (before a sub-screen opens)'),
    ('View_Activate', 0x6bab24, 'UI view: enable input again'),
    ('XMenu_Ctor', 0xad0664, 'X menu presenter constructor'),
    ('XMenu_Dtor', 0x2c28b20, 'X menu presenter destructor body'),
    ('UiInput_Enable', 0xfedce0, 'UIKit input root: enable (flag +0x50 = 1)'),
    ('UiInput_Disable', 0xfede10, 'UIKit input root: disable (flag +0x50 = 0)'),
    ('XMenu_OnLButton', 0x2c2665c, 'X menu L shortcut handler: opens Help & Settings (OptionButtonCoroutine)'),
    ('Guide_AddEntry', 0x410fd0, 'guide: AddEntry(menu, entry, condition, int* counter)'),
    ('Guide_EntrySetText', 0x4109b0, 'guide entry text: x8 = &entry.text (sret), x0 = hstr* msgFile, x1 = hstr* label'),
    ('Guide_EntryInitFunctor', 0x410eb8, 'guide entry: empty callback functor (entry+0x10)'),
    ('Guide_EntryDestroy', 0x47ea98, 'guide entry destructor'),
    ('HashStr_Destroy', 0xfb600, 'hashed string {hash, char*, len, 0} destructor'),
    ('Msg_HasLabel', 0x93d21c, 'message table: HasLabel(table, hstr* label)'),
    ('Msg_GetText', 0x1035248, 'message table: GetText(table, hstr* label, string* out)'),
    ('Str16_Begin', 0x1036244, 'UTF-16 text buffer: begin'),
    ('Str16_Clear', 0x967850, 'UTF-16 text buffer: clear'),
    ('Str16_Push', 0x103630c, 'UTF-16 text buffer: append char, returns bool'),
    ('Str16_End', 0x1036370, 'UTF-16 text buffer: finalize'),
    ('Screen_OpenByName', 0x87ee54, 'open a registered UI screen by hashed name (e.g. "option_game" = Settings); 0 = not opened'),
    ('Screen_Find', 0x1efea0, 'screen registry lookup: x8 = &ref (sret, release via vtable+0x60), x0 = registry, x1 = hstr* name'),
    ('HelpSettings_Setup', 0x41695c, 'Help & Settings presenter setup on open (presenter): button texts, guides; before its first frame'),
    ('HelpSettings_SetLabel', 0x4173c0, 'Help & Settings button label (textView, slot, which: 0 tips, 1 controls, 2 settings, 3 none)'),
    ('HelpSettings_SetButton', 0x416fa0, 'Help & Settings button icon/state (layoutView, slot, which)'),
    ('Flags_Get', 0x391fc, 'event flag by name (flag manager, const char*) -> bool; FLAG_TIPS_ENABLE decides the Help & Settings slot mapping'),
    ('GS_Main', 0x2c7fc6c, 'GameSettingPage main build (page)'),
    ('GS_SetTabUi', 0x2c7e7f8, 'Settings tab bar selection (layoutView +0x130, tab)'),
    ('HelpSettings_OnDecide', 0x2c2fc3c, 'Help & Settings OnDecide(presenter, index): deactivates input, out transition, then dispatch'),
    ('HelpSettings_Dispatch', 0x2c307f8, 'Help & Settings button dispatch(capture{?, u32 index@+8}): 0 tips, 1 controls, 2 settings'),
    ('Text_SetPane', 0x2bcbe0, 'set a text pane to a message: (textView, hstr* pane path, hstr* msg file, hstr* label)'),
    ('GS_Ctor', 0x2c7fa0c, 'GameSettingPage ctor(this); model +0x118 (tab +0xb8, row +0xbc), views +0x120 layout, +0x128 text, +0x130 control'),
    ('GS_Dtor', 0x2c7fa58, 'GameSettingPage destructor (vtable slot 0)'),
    ('GS_RowCount', 0x2c7f778, 'rows for the current tab: (model) -> u32'),
    ('GS_GetRowInfo', 0x2c80230, 'row info (page, row) -> {x0: type | flag<<32, x1: value}; type 0 = 3 choices, 1 = 2 choices, 2 = slider (0..5, 0..10 if flag)'),
    ('GS_SetRowTexts', 0x2c83760, 'fill a row: (textView, hstr* rowPane, tab, row, value)'),
    ('GS_SetRowLabel', 0x2c83d04, 'row label: (textView, hstr* rowPane, hstr* label in "option")'),
    ('GS_SetRowChoices2', 0x2c83da4, '2 choices: (textView, hstr* rowPane, hstr* c0, hstr* c1)'),
    ('GS_SetRowChoices3', 0x2c83ef0, '3 choices: (textView, hstr* rowPane, hstr* c0, hstr* c1, hstr* c2)'),
    ('GS_SetSliderNumber', 0x2c840bc, 'slider number text: (textView, hstr* rowPane, u32 value)'),
    ('GS_SetValue', 0x2c806dc, 'value changed: (page, row, value); writes the model and the game config'),
    ('GS_InfoText', 0x2c83a94, 'bottom info text: (textView, tab, row)'),
    ('GS_SetInfoLabel', 0x2c84210, 'set the info text: (textView, hstr* label in "option")'),
    ('GS_Rebuild', 0x2c8059c, 'rebuild the list for the model tab: (page)'),
    ('GS_SetTabTexts', 0x2c8352c, 'Settings tab labels (textView): L_switchitem_%02d/T_tab_00 = msg_option_setting_tab_01..03'),
    ('GS_TabAnimNext', 0x2c7f1a0, 'tab bar switch animation, next (layoutView +0x120)'),
    ('GS_TabAnimPrev', 0x2c7f1ec, 'tab bar switch animation, previous (layoutView +0x120)'),
    ('GS_TabNext', 0x2c82450, 'R: next tab (capture)'),
    ('GS_TabPrev', 0x2c825dc, 'L: previous tab (capture)'),
    ('GS_SetRowWidget', 0x2c7e8a4, 'row widget (choices/slider) for a row: (layoutView +0x120, hstr* rowPane, info type|flag<<32, value)'),
    ('GS_RowRefresh', 0x2c80708, 'redraw a row after a change: (page, row, info type|flag<<32, value, direction)'),
    ('GS_SliderInc', 0x2c8063c, 'Right on a slider row (page) -> handled'),
    ('GS_SliderDec', 0x2c80884, 'Left on a slider row (page) -> handled'),
    ('GS_ChoiceNext', 0x2c807e0, 'Right on a choice row (page) -> handled; only types 0 / 1 move (row = model +0xbc)'),
    ('GS_ChoicePrev', 0x2c80910, 'Left on a choice row (page) -> handled'),
    ('GS_Back', 0x2c8219c, 'B: play the out animation and close (capture*)'),
    ('GS_RestoreDefaults', 0x2c80aa0, 'Restore Defaults dialog: (page, ctx)'),
    ('GS_SetupRestoreGuide', 0x2c7e1f0, 'Settings page: OptionGuide_00 (Y, "Restore Defaults"): text, key UI_SP_2 and action (controlView, functor, ctx)'),
    ('Layout_LockRef', 0xf65720, 'lock a view layout ref: (out{ref a, ref b, obj}, &view[+0x78], &view[+0x80], view[+0x88]); release b then a via vtable+0x18'),
    ('Layout_FindPane', 0x195bc, 'find a LayoutKit pane by path: (layout obj, hstr* path) -> nn::ui2d::Pane* (visible = bit 0 of +0x58)'),
    ('UikitRoot_Update', 0xfee1c8, 'UIKit input root per-frame update (root, ctx): runs in the UI update for every root, every frame'),
    ('View_FindWidget', 0x406a58, 'UIKit view: find widget by name (view, hstr* name) -> widget'),
    ('DialogSystem_Get', 0xa59c64, 'dialog system singleton getter (null = none); Restore Defaults calls it from 0x2c80acc'),
    ('UiScene_Build', 0x10ba720, 'UI page tree: build pages from a FlatBuffer (scene, root table, flag)'),
    ('Encounter_Species', 0xe3eb80, 'community encounter code anchor'),
    ('Money_Get', 0x2919b28, 'player money: () -> u32 (0 when the money component is missing)'),
    ('Money_Set', 0x2d6a5e0, 'player money: (u32), capped by the game at Money_Max (save writer 0x9c18d8 caps too)'),
    ('Money_Max', 0x2d6a634, 'player money cap: () -> u32 (9,999,999)'),
    ('Announce_Show', 0x9a9134, 'HUD announcement banner: (announcer, id); id indexes the label table at 0x3f28480 (5 = hud_announce_02_01, TBD placeholder never requested by the game)'),
    ('Sound_Play', 0x357cc0, 'play a sound event by name: (sound manager, hstr* event), e.g. PLAY_UI_HUD_DAYNIGHT_ANNOUNCE from 0x842354'),
    ('Mega_SetEnergy', 0x200454, 'Mega energy setter (s0 value, x0 owner): clamps to [0, +0x1ac], stores +0x1a8, HUD gauge refreshed when owner +0x148 is set'),
    ('Cooldown_Tick', 0xd18420, 'move cooldowns, vtable 0x3e2a438 slot +0x260: (s0 dt, x0 obj), 4 float timers at +0x64 counted down to 0; returns at once when none is > 0'),
    ('Cooldown_EntityTags', 0x1828c4, 'cooldown object (entity handle at +0x48) -> entity tag set (entity +0x130) or null'),
    ('Tags_Has', 0xdae30, 'entity tag set: (tags, u64* FNV-1a64 name) -> bit 0 set when the tag is present'),
    ('BattlePokemon_SetHp', 0x733448, 'battle Pokémon set HP (vtable BattlePokemonVtable +0x90): (obj, u32 hp) -> parameters at obj +0x50 -> 0x733450 (clamped to the max, written at PA9 0x8A)'),
    ('MapCtrl_Ctor', 0xabf990, 'map controller ctor (vtable 0x3df1d48, 0x620 bytes): +0x50 model, model +0x20 pin record {u8 flags (bit 1 = set), float2 pos at +8}'),
    ('MapCtrl_Dtor', 0x2c3f6b4, 'map controller dtor (vtable 0x3df1d48 slot 0)'),
    ('Nav_Get', 0x410300, 'navigation object (map pin target): (&NavStore) -> obj; +0x40 active, +0x44 float2 pin pos (map units), +0x58 target hash; pin set 0x2c3f910 / remove 0x2c3fbbc'),
    ('WildSpawn_SpecReady', 0x6562a4, 'wild spawn builder 0x656060 right after FixInitSpec (0x656298): x1 = InitialSpec (TID +0x18, PID +0x20, species +0x2a, form +0x2c)'),
]

# data (no code check)
DATA = [
    ('FlagsPtr', 0x3ec3328, 'pointer to the event flag manager (+0x200 ready), as used by Help & Settings for FLAG_TIPS_ENABLE'),
    ('BagPtr', 0x47db900, 'pointer to the bag block; item id entry at +0x18 + id*0x10 {u32 pouch, i32 count, u32 flags, u32 pad}'),
    ('UiGlobalsPtr', 0x3ec32c8, 'pointer to UI globals: +0x100 ready (u32), +0xa8 Help & Settings presenter (views +0xd8/+0xe0/+0xe8)'),
    ('ScreenRegistry', 0x60ffb00, 'global UI screen registry (bss), used by Screen_OpenByName'),
    ('ItemManagerPtr', 0x47db900, 'global item manager pointer (bss), community item codes anchor'),
    ('AnnouncerPtr', 0x610db78, 'HUD announcer object (null until the field HUD exists)'),
    ('AnnouncerReady', 0x610dc00, 'u32, nonzero once the announcer global is set up (checked by 0x9a901c)'),
    ('BattlePokemonVtable', 0x3e2a438, 'battle Pokémon vtable (ctors 0x823990, 0xb33630, 0xdf556c, 0x2d71d10): +0x80 current HP, +0x90 set HP, +0xa0 fainted, +0xa8 status, +0x260 cooldown tick'),
    ('StashPtr', 0x610a710, 'Shiny Stash: *(*(*(StashPtr) + 0x120) + 0x168) = 10 entries of 0x1F0 {u64 spawner hash, encrypted PA9} (chain from Shiny Stash Live Map)'),
    ('NavStore', 0x610d990, 'argument of Nav_Get'),
    ('NavReady', 0x610dac0, 'u32, nonzero once NavStore is set up'),
    ('PkmBlockTable', 0x3303ab0, 'PKX block shuffle table: block b of the decrypted data is at stored position table[sv * 4 + b]'),
    ('TeamListPtr', 0x3ec2920, 'pointer to the team list (+0x100 ready, +0x28 head, nodes {next, ?, u64 team tag hash}); 0x1ffcd0 caches an entity\'s team at entity +0x238'),
    ('SoundManagerPtr', 0x3ec5500, 'pointer to the sound manager passed to Sound_Play'),
    ('AnnounceTable_Pane', 0x33a1670, 'u32 per announcement: text pane index into 0x3f28468 (1 = T_announce_00, 2 = T_announce_01)'),
    ('AnnounceTable_Ptn', 0x33a16f0, 'u32 per announcement: frame of hud_announce_00_ptn (0 standard, 1 nothing visible, 2/3 Z-A Royale, 4 hyperspace, 5 Bonus Ball)'),
]

# X menu object layout
FIELDS = [
    ('XMenu_View', 0x128, 'UI view (UIKit widgets: Shortcut_xx, OptionGuide_xx)'),
    ('XMenu_State', 0x160, 'menu state (s32)'),
    ('XMenu_OptionPresenter', 0x148, 'MainMenuOptionPresenter* (Help & Settings; views +0xd8 layout, +0xe0 text, +0xe8 control; +0xf0 close request, set by its Close action 0x2c30700)'),
]


def main():
    src, out = sys.argv[1:]
    img, info = load_nso(src)
    assert info['build_id'].startswith(BUILD_ID), f'wrong build {info["build_id"][:16]}'
    lines = [
        '#pragma once',
        '',
        '/* Generated by tools/gen_offsets.py from Pokemon Legends Z-A 2.0.2 main. Do not edit by hand. */',
        '',
        '#include <cstddef>',
        '#include <cstdint>',
        '',
        f'#define ZA_BUILD_ID "{BUILD_ID}"',
        '',
        'namespace off {',
        '',
    ]
    for name, o, doc in FUNCS + DATA:
        lines.append(f'    constexpr uintptr_t {name} = {o:#x};  // {doc}')
    lines.append('')
    for name, o, doc in FIELDS:
        lines.append(f'    constexpr ptrdiff_t {name} = {o:#x};  // {doc}')
    lines += ['', '    struct CodeCheck {', '        const char* name;', '        uintptr_t offset;',
              '        uint8_t bytes[8];', '    };', '', '    constexpr CodeCheck CodeChecks[] = {']
    for name, o, _ in FUNCS:
        b = ', '.join(f'0x{x:02X}' for x in img[o:o + 8])
        lines.append(f'        {{ "{name}", {o:#x}, {{ {b} }} }},')
    lines += ['    };', '}', '']
    open(out, 'w').write('\n'.join(lines))
    print(f'{out}: {len(FUNCS)} functions, {len(DATA)} data')


if __name__ == '__main__':
    main()
