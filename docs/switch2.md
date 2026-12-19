# MW2SW2: the native Switch 2 build

MW2SW2 is this repository's Multiplayer (and Campaign) built as native **Nintendo Switch 2** homebrew with
[ounce-devkit](https://github.com/ouncebrew/ounce-devkit): libounce in place of libnx, OunceVK in place of Mesa NVK.
The NRO carries the Switch 2 mark and starts from the Homebrew Menu under kaiHEN without the platform warning.

No game data is included. The data on the card is the same as for the Switch 1 build (your own disc, Title Update 6,
the shader libraries the setup script builds).

## Status (19 December 2026)

| | |
|---|---|
| Multiplayer | Boots to the main menu, split screen with bots, a full Team Deathmatch on Afghan. Frame rate not measured yet. |
| Campaign | Builds; not launched yet. |
| System Link | Works between a Switch 1 (MW2NX) and a Switch 2 on the same network, both ways round (19 Dec: [Switch 1 host](evidence/system-link-sw1-host-sw2-joined-scoreboard.jpg), [Switch 2 host](evidence/system-link-sw2-host-scoreboard.jpg)). Needs a fix in both builds: see below. |
| Campaign | Boots, menus work, S.S.D.D. plays at 60 FPS (six samples 59.9–60.6 while moving; [screenshot](evidence/campaign-ssdd-60fps.jpg)). |
| Frame rate | Multiplayer menus and play 60 FPS. Hosting a System Link match with 13 bots and a second console: mostly 60, dips to about 43. |

Screenshots: [main menu](evidence/mw2sw2-main-menu-bots-logo.jpg) ·
[Game Setup → BOTS](evidence/mw2sw2-game-setup-bots.jpg) · [bot count](evidence/mw2sw2-bots-count-popup.jpg) ·
[13 bots in split screen](evidence/mw2sw2-splitscreen-13-bots-scoreboard.jpg)


## System Link: one XUID per console

Every MW2NX console used to give its player the same XUID. The per-console id behind it (`user/console_id.txt`) is made
at random on first start, but `std::random_device` on the Switch (newlib) is not random: every console wrote
`5C22AE9EF6`. A System Link host then took the joining console for its own player 0 and shut its server down, so both
showed "Server Disconnected" right after the join (the host's log: `Client 0 connecting`, then
`Com_Error(1): EXE_SERVER_DISCONNECTED`). The id now comes from the system's random source (`randomGet64`), and a stored
`5C22AE9EF6` is replaced on the next start. Saves stay under the old storage XUID; only the offline rank file follows the
new XUID.

Diagnostics added on the way: `mw2mp_engine_log = true` writes the engine's console (Com_Printf) to the log, and
Com_Error is always logged; `net_system_link_trace = true` now also logs the first `net_system_link_trace_bytes` (64)
bytes of each System Link datagram.

## What is different on Switch 2

- **Memory.** kaiHEN lets homebrew use SVCs 0x01-0x29, 0x2C-0x2D, 0x32-0x36 and 0x80 only; any other SVC ends the process
  without an exception, and faults are not delivered. The Switch 1 build maps guest memory with SVCs 0x73-0x77 and uses
  page faults for its write watches, so on Switch 2 the guest's 4 GB space is a flat ~2.75 GB arena instead
  (`REX_ARENA_MEMORY`, `sdk/src/core/guest_memory_switch2.cpp`): the mirrored ranges (0x7F, 0x90, 0xA0, 0xC0, 0xE0) fold
  onto the physical range by address arithmetic (`rex_s2_fold_delta`, `sdk/include/rex/platform.h`), the same approach
  as [skate3-nx2](https://github.com/irolup/rexglue-skate3-nx2). The native renderer already finds written pages
  through write stamps, not faults.
- **Heap figures** come from libounce's heap (`threading_switch.cpp`); newlib's `mallinfo` reads 0 there.
- An SVC audit of the ELF (objdump, every `svc #imm`) leaves only `svcUnmapTransferMemory` in `tmemClose`, which is
  never reached (no transfer memory is mapped).

## Menus and bots (both builds)

- **Split screen with bots.** A split screen server has four clients; `tools/split_screen_clients.py` makes the three
  instructions that load 4 load 18 in the generated code, and `mw2mp_split_screen_clients.cpp` sets `sv_maxclients` as
  `SV_SpawnServer` starts (`mw2mp_splitscreen_clients`, 4 to 18, default 18). Same change as CoD Xe's
  `SetSplitscreenClientLimits`.
- **Game Setup → BOTS**: Number of Bots (Fill the Map, None, 1-14), Difficulty, Teams. They set Bot Warfare's dvars;
  `mods/bot_warfare/mp.cfg` gives the defaults (fill the map, Regular, mixed teams) and runs at the engine's start
  (`mw2mp_gsc.cpp`, after `Com_Init`).
- **Main menu**: Split Screen, System Link, Options. Xbox LIVE, Download Content and the Campaign entry are hidden. The
  logo reads MULTIPLAYER WITH BOTS under MODERN WARFARE.

The menus are rebuilt from **your own** `ui_mp.ff` and `patch_mp.ff` by `tools/menus/build_menus.py`, with the
fastfile editor of [mw2-ps5](https://github.com/brendongl/mw2-ps5) (`mapport`) and
`tools/menus/mw2-ps5-switch-menus.patch` applied to it. The rebuilt files are unsigned; `mw2mp_unsigned_fastfiles.cpp`
lets the loader take those two zones (`mw2mp_unsigned_zones`) and keeps the title's dirty-disc error for any other
unsigned file. The subtitle font is Michroma (SIL OFL 1.1, `tools/menus/Michroma-OFL.txt`).

```sh
python3 tools/menus/build_menus.py --mw2ps5 /path/to/mw2-ps5 \
  --game <sd>/atmosphere/contents/01F2D6C0A9E40000/game \
  --update <sd>/atmosphere/contents/01F2D6C0A9E40000/update --out menus-out
# then replace game/ui_mp.ff and update/patch_mp.ff with menus-out/*.ff (keep the originals)
```

The output is derived from your disc: never share it.

## Building

1. Build the ounce-devkit Docker image and copy its `/opt/devkitpro` out (default `/mnt/ws/recomp/devkitpro`, or set
   `DEVKITPRO`).
2. Generate the game's C++ as in [building.md](building.md) (steps 1-3). `tools/codegen_mw2mp.sh` also applies the split
   screen change.
3. `JOBS=5 bash mw2mp/build_switch2.sh` → `mw2mp/out/switch2/mw2mp.nro`; `bash mw2sp/build_switch2.sh` →
   `mw2sp/out/switch2/mw2sp.nro`. Each generated file wants 2-3 GB of RAM while compiling.

## Installing (development)

Run as NROs from the Homebrew Menu under kaiHEN: `sdmc:/switch/mw2mp/mw2mp.nro` with the game data beside it
(`game/`, `update/`, `mw2mp_shaders.spvpack` + `.spvidx`, `mods/bot_warfare/`), as in [building.md](building.md),
step 7. Open the Homebrew Menu with a full-memory title (hold R while starting a game), not the album, or the game will
run out of memory.

## Credits

[MW2NX](https://github.com/kyokoxdev/mw2nx) by kyokoxdev (everything this builds on) ·
[ounce-devkit](https://github.com/ouncebrew/ounce-devkit) by ouncebrew ·
[skate3-nx2](https://github.com/irolup/rexglue-skate3-nx2) by irolup (the flat-arena approach) ·
[CoD Xe](https://github.com/michaeloliverx/codxe) (split screen client limits, the unsigned fastfile gate) ·
[IW4 Bot Warfare](https://github.com/ineedbots/iw4_bot_warfare) (Xbox 360 port by CoD Xenon).

## Testing with a remote controller

`input_all_pads_player1 = true` makes every controller drive player 1, the signed-in profile, whatever slot the
system gives it. A remote or virtual controller (sys-hid style input) lands in slot 2 or later, and without this the
game takes it for an unsigned guest ("You must sign in" for System Link). Off by default: with it on, split screen has
one player.

