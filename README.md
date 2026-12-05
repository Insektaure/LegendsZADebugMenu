# LegendsZADebugMenu: debug menu for Pokémon Legends: Z-A (Nintendo Switch)

An in-game debug and cheat menu for Pokémon Legends: Z-A on Switch (Atmosphère).
Everything is built from the game's own UI: the main menu gets a **Debug** entry, and its pages are the game's own
Help & Settings and Settings screens with our content, so they have the same fonts, cursors, sounds and navigation.

- **Game:** Pokémon Legends: Z-A, title ID `0100F43008C44000`, update 2.0.2 (v393216, main build ID
  `B1F12FD919EAE86A`). On any other version the mod detects the mismatch at boot and stays inactive.
- **Tested on:** latest Atmosphère, FW 23.5.0

## Install
Copy `subsdk9` and `main.npdm` (from a release, or `zadebug/out/` after a build) to
`atmosphere/contents/0100F43008C44000/exefs/` on the SD card, then start the game.

## Opening the menu
Open the main menu with **X**: a **Y Debug** hint is shown in the bottom bar. Press **Y** to open the **Debug menu**,
which has three entries: **Items**, **Cheats** and **Force Encounter**. **B** goes back one level at a time, to the
X menu. The game's own Help & Settings (L in the X menu) is not changed.

On every page, the highlighted row's description is shown under the list (for items, the game's own item description).

<p>
  <img src="screenshots/01-x-menu-debug-hint.jpg" width="49%" alt="X menu with the Y Debug hint">
  <img src="screenshots/02-debug-menu.jpg" width="49%" alt="Debug menu">
</p>

## Items
Set the exact count of any item in your bag.

| Button | Action |
|---|---|
| L / R | previous / next pocket (Medicine, Poké Balls, Other Items, Treasures, Key Items, Berries, TMs, Mega Stones) |
| Up / Down | move between items: the ones you own come first |
| Left / Right | count -1 / +1. Hold to go faster: steps of 10 after 1 s, 100 after 2.5 s |

- Counts go from 0 to 999 (Mega Shards: 9999). Key items, TMs and Mega Stones are **No / Yes** rows.
- Changes are written to the bag immediately and are kept when you save.
- There is no "give everything" action on purpose.

<p>
  <img src="screenshots/03-items-medicine.jpg" width="32%" alt="Items: Medicine">
  <img src="screenshots/04-items-other.jpg" width="32%" alt="Items: Other Items">
  <img src="screenshots/05-items-key-items.jpg" width="32%" alt="Items: Key Items">
</p>

## Cheats
Three tabs, switched with **L / R**: **Cheats**, **Events** and **Shiny Stash**.

Each cheat patches one instruction of the game code. The current state is read from the code itself, so a cheat
turned on by an Atmosphère cheat code also shows up here. The values are saved in `settings.ini` and re-applied
every time the game starts.

<img src="screenshots/06-cheats.jpg" width="60%" alt="Cheats page">

| Cheat | Values | What it does |
|---|---|---|
| Disable Autosave | Off / On | The game never asks for an autosave. Saving manually from the menu still works. |
| 100% Catch Rate | Off / On | Every throw catches. |
| Shiny Rolls | x1 … x1024 | Multiplies the number of shiny rolls of every generated Pokémon (game odds, legal results). |
| Shiny Rolls (Shiny Charm) | x1 … x256 | Same for the Shiny Charm's extra rolls. Only one of the two shiny cheats can be on: setting one resets the other to x1. |
| Alpha Chance | x1 … x64, Max (1024) | Multiplies the alpha chance of every wild spawn that can be an alpha (see below). |
| 50,000 Challenger Tickets | Off / On | Challenger Tickets are set to 50,000. |
| Max Hyperspace Survey Points | Off / On | Hyperspace survey points are maxed. |
| Stop Time (Mega Dimension) | Off / On | The Mega Dimension timer stops. |
| Stealth (Wild Pokémon) | Off / On | Wild Pokémon never perceive you: they don't notice you or become aggressive. |
| Stealth (Z-A Royale) | Off / On | The Z-A Royale trainers' presence gauge stays empty. |
| Instant Text | Off / On | Text boxes appear at once: the game's own hidden fastest text speed. You still press A to continue. |
| Infinite Mega Energy | Off / On | Your Mega gauge stays full: every change to it (gain, use, drain while Mega Evolved) is replaced by the maximum. Only your gauge, the one on the HUD. |
| Invincible Pokémon | Off / On | Your Pokémon never lose HP: every HP drop is ignored, healing still works. Only your side (`PlayerPartnerTeam`): wild Pokémon and opposing trainers' Pokémon take damage normally. |
| Damage Multiplier | x1 … x1024 | Multiplies the HP that wild and opposing Pokémon lose (x1024 knocks out most Pokémon in one hit, even level 200 rogue Mega Pokémon go down fast). Your Pokémon take normal damage. |
| No Move Cooldowns | Off / On | Your Pokémon's moves are ready again right away. Only your side (the game's own `PlayerPartnerTeam`): wild Pokémon and opposing trainers' Pokémon keep their cooldowns. |
| Shiny Alert | Off / On | A Z-A Royale-style banner shows the species, with the bonus card sound, when a shiny wild Pokémon spawns. It only reads the spawn: nothing is changed. Spawns are made a little ahead of you, so look around. |
| Money | 0 … 9,999,999 | Your money, set through the game's own money functions. Left / Right: ±1,000; hold for ±10,000 after 1 s, ±100,000 after 2.5 s. Not stored in `settings.ini`. |

**Alpha Chance.** Every wild spawn entry has its own alpha chance (a percentage in the game data). The game draws a
random number between 0 and 100 and the Pokémon is an alpha if it falls under that chance. The cheat shrinks the
range of that draw, so every chance is multiplied (x2 = double the chance, and so on). Max makes every spawn that
can be an alpha (base chance of at least 0.1%) an alpha. Spawns that can never be alphas stay normal. The game itself
then makes the alpha (level bonus, size, moves, IVs), so the results are legal: alphas caught with it, shiny alphas
included, pass PKHeX's legality check.

**Shiny Alert.** The alert only reads each new wild spawn with the game's own shiny test; it doesn't change what is
generated. The banner is the game's announcement banner in the Z-A Royale style, and the name is taken from the Force
Encounter list (with Force Encounter on, the forced species).

<p>
  <img src="screenshots/09-shiny-alert-flabebe.jpg" width="49%" alt="Shiny Alert: A shiny Flabébé Red Flower appeared!">
  <img src="screenshots/10-shiny-alert-pancham.jpg" width="49%" alt="Shiny Alert: A shiny Pancham appeared!">
</p>

**Stealth (Wild Pokémon).** The game already has a "don't perceive the player" tag, used during events. The cheat makes
wild Pokémon behave as if you always had it.

### Events
Each row receives a Mystery Gift that can't be redeemed anymore.
Turning one On sets the game's own Mystery Gift flag and adds the Mega Stones the gift came with.

<img src="screenshots/08-events.jpg" width="60%" alt="Cheats page: Events tab">

| Event | What you get |
|---|---|
| Diancie & Mewtwo | Diancite, Mewtwonite X, Mewtwonite Y, and the Diancie and Mewtwo side missions |
| Mega Garchomp Z | The Mega Garchomp Z rift in the Mega Dimension |

Everything else is normal gameplay: the side missions and the rift appear when the game's own conditions are met (story
and Mega Dimension progress), and the Pokémon are obtained by playing them. The flags are saved with your next save and
can't be turned off: a gift already received in your save shows On. They aren't stored in `settings.ini`.

### Shiny Stash
Lists the shiny Pokémon kept in the game's Shiny Stash (up to 10), with the place each one spawned
(for example "Wild Zone 14 · Lumiose City").
Turning an entry On places the game's own map pin on its spawn point. You then see it on the map, on the minimap and in
the world with its distance, as if you had placed it yourself on the map. There is one pin: turning another entry On
moves it there, and Off removes it.

- The list is read again each time you open the tab. It shows the stash as of your last save: a shiny added since
  then appears after you save the game (or after an autosave).
- Pinning works in Lumiose City. Lysandre Labs and the Sewers have no map pin in the game, so their entries are
  listed with their location but show — instead of Off / On.
- Nothing is stored in `settings.ini`.

## Force Encounter
Choose the species (and form) of the wild Pokémon that spawn, from the 445 entries of the community encounter codes.

<img src="screenshots/07-force-encounter.jpg" width="60%" alt="Force Encounter page">

| Button | Action |
|---|---|
| L / R | alphabetical group (A – C, D – F, …) |
| Up / Down | move between Pokémon |
| Left / Right | Off / On |

- Only one Pokémon can be On: turning one On turns the previous one Off. Turning it Off restores normal spawns.
- Only new spawns are affected: load another area after choosing.
- This setting is not saved: it is always Off when the game starts.

## Files on the SD card
- `sd:/config/LegendsZADebugMenu/settings.ini`: the Cheats tab values. Plain `key=value` lines; toggles are `1` / `0`,
  the multiplier cheats use the number shown on the page. You can edit it by hand: invalid values are ignored.
- `sd:/config/LegendsZADebugMenu/zadebug.log`: log of the last session (boot, menu, changes). Useful for bug reports.

## Credits
- [exlaunch](https://github.com/shadowninja108/exlaunch) by shadowninja108 (code injection framework).
- Encounter codes for 2.0.2 by envyUK (entropiccodes): [entropiccode/legends_za_item_codes](https://github.com/entropiccode/legends_za_item_codes).
  Original Always Encounter code by [OblivionReign](https://gbatemp.net/members/oblivionreign.389168/), encounter
  modifier codes by [Patjenova](https://gbatemp.net/members/patjenova.459346/).
- [PKHeX](https://github.com/kwsch/PKHeX) by kwsch and contributors: bag pockets and item limits, legality checks.
- [Shiny Stash Live Map](https://github.com/Insektaure/Shiny-Stash-Live-Map): Shiny Stash location and spawn point
  positions.

Building and updating for a new game version: see [BUILD.md](BUILD.md).
