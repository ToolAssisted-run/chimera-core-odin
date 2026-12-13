# PLAN - chimera-core-odin

The design log of this core: what was decided, why, and what was measured.
Dated entries, newest last. The core is Odin
(https://github.com/Tovarichtch/Odin), the Sega Hikaru emulator of Reda
Cherif-Touil, itself a hard fork of Stefano Teso's Valkyrie, built for
Chimera's sandbox (miniBox) for Chimera issue 651.

## 2026-12-05 - Where it starts

**The request.** Issue 651 asks for the Sega Hikaru and Gaelco's PowerVR
boards. The requester wants to make tool-assisted runs of four Hikaru games:
Brave Firefighters (`braveff`), Planet Harriers (`pharrier`), Star Wars
Racer Arcade (`swracer`) and Cyber Troopers Virtual-On Force (`von4`). The
owner chose Odin on 2026-12-05. This core runs the Hikaru only; Odin's
Gaelco boards (`atvtrack`, `smashdrv`, the Gaelco 3D and C82 boards) are
not built, and are left for later (their boards start threads of their own
that would have to become the scheduler's first).

**The upstream version.** Odin v0.1.2, commit a8b7f6b (2026-12-03),
GPL-3.0-or-later. It is a submodule, `extern/odin`, never edited in place:
every change is a numbered patch in `patches/`.

**What the feasibility check found**, from the source:

- Every chip runs on one cycle scheduler (`machine/core/scheduler.hpp`). A
  frame is the board's 528 lines of 818 dots at 25 947 290 dots a second,
  60.08 frames a second (`GetVsyncNumerator`/`Denominator`: 25947290 /
  431904).
- The SH-4 and ARM7 recompilers keep their own page tables and "code
  epochs" and take no faults, and both have interpreters
  (`ODIN_SH4_TRANSLATE=0`, `ODIN_ARM7_TRANSLATE=0`).
- The Hikaru board starts no thread. The threads in Odin are the desktop's
  display worker, the network board's ring (`ODIN_NETBD=ring`), the log
  copier, and the Gaelco boards'. None of them is built or reached here.
- The machine asks the host for the time in one place, the AICA's clock
  (`aica.cpp`, `rtc_of_host_clock`), at power-on.
- The picture is OpenGL 4.1 at least (4.3 for per-pixel translucency) or
  Vulkan, on a card; there is no software renderer. The renderer reads the
  board's framebuffer and texture memories and writes nothing back.

## 2026-12-05 - The native build and what it repeats

**The reference** (`waterbox/run-reference.cpp`) is Odin's board and its
OpenGL renderer driven directly, a frame at a time, as the libretro port
odin-libretro does with "Threaded Board: Disabled", but with no window: an
EGL context on Mesa's llvmpipe (chimera-dev has no card). It prints a line
a frame: the board's clock in SH-4 cycles, a hash of the thirteen memories
a state carries, of the frame's sound and of the picture, and how often the
board read the controls. Its controls are a pseudo-random pattern that is a
function of the seed and the frame alone; with TEST and SERVICE in it, it
walks the BOOTROM's SYSTEM MENU (JVS TEST, SYSTEM ASSIGNMENTS...).

**Content.** No Hikaru game is on jaffanator01. The BIOS sets are
(`~/firmware/retrobios/bios/Sega/Hikaru/hikaru.zip`, BOOTROM 0.96, and
`Arcade/Arcade/mie.zip`), so every measurement so far is of the BOOTROM
alone: Odin's `bootrom` entry, the board with no ROM board, which shows
ERROR 3 and, with TEST, its SYSTEM MENU. No game has been run.

**Patches so far.**

| Patch | What |
|---|---|
| 0001 | `Hikaru::chimera_memories()` and `chimera_now()`: the memories a state carries and the board's clock, for the test script and the memory domains |
| 0002 | `aica_clock_start`: the RTC starts from a date the project gives, in UTC, instead of the host's local time |
| 0003 | `game_list_text`: the game list read from the binary, not a file |
| 0004 | Under `CHIMERA_WATERBOX`: the recompilers take their memory where the sandbox puts it, and never write `vfmadd` (the code is in the states, which another computer may load; the results are the same, `fma_by_double`) |
| 0005 | `RomFiles`: the folder `.` is the sandbox's, whose files have no folder in front of their names |

`CHIMERA_WATERBOX` is set in both builds, so the reference is the same
machine as the core.

**Measured, 2026-12-05, `bootrom`, 1800 frames, seed 7, TEST held at
frames 400 to 420** (`waterbox/run-gate.sh`, part A):

| Test | Result |
|---|---|
| The same input twice: every frame's clock, memory, sound, picture and polls | identical |
| Drawn against not drawn (the renderer on and off) | the machine identical |
| The recompilers against the interpreters (SH-4 and ARM7) | identical, every frame |
| A state saved at frame 900 (Odin's own, with the renderer's pictures), loaded in another process, run to 1800 | identical, picture included |
| A state saved and loaded before every frame, 901 to 1200 | identical |
| Three states taken in a run against none taken | identical |
| The whole state at frames 20, 40, 60 twice | identical |

The run took 7 min 38 s for the seven tests on a loaded jaffanator01
(llvmpipe draws at about 20 frames a second).

**A test that failed, and why.** The first run of the state test failed at
frame 920: the harness's input pattern was a sequence that ran from frame 1,
so the run started from a state pressed other buttons. The pattern is now a
function of the seed and the frame. Nothing in Odin was wrong.

## 2026-12-05 - The core in the sandbox

**The adapter** (`waterbox/odin-core.cpp`) is the guest ABI over Odin's
board: `Init` reads the game list from the binary, the game from the slot
`romset` under its MAME name (`pharrier.zip`), the shared sets from the
firmware mounted under their names (`hikaru.zip`, `mie.zip`, and
`jvs13551.zip` when the I/O board runs its own program), and makes the
board. `FrameAdvance` runs one frame. The same file is built natively
(`run-native`, with `waterbox/native-shim`) and into `core.wbx`, and both
are driven by one loop (`waterbox/gate-harness.h`).

- **The controls** are the cabinet's wiring as the JVS I/O board reads it,
  the same for every game: TEST, the main board's Test and Service, two
  coins, each player's Start, Service, four directions and Push 1 to 6. A
  coin is a press that began this frame. The analog controls are eight
  axes named for what a control is (a stick, a lever, a sight, a wheel, a
  pedal), which the core puts on the channel each game reads (since
  2026-12-08, "The analog controls" below; before, the axes were the
  eight channels in order).
- **The settings that make the machine**: `clockStart` (the RTC's date at
  power-on, default 2000-01-01 00:00:00 UTC, patch 0002), `cpu`
  (recompilers or interpreters, Odin's `ODIN_SH4_TRANSLATE` and
  `ODIN_ARM7_TRANSLATE`, set before the board is made), `ioBoard` (Odin's
  imitation of the 837-13551, or its own program from jvs13551.zip), and
  `cabinet` (`Game::use_cabinet`, for Star Wars Racer's minideluxe). The
  picture's: `renderer` and `renderScale`.
- **The recompilers in the sandbox** take their 80 MB of code memory from
  the sandbox's mmap arena (patch 0004), so the code they wrote is in every
  state and comes back with it; they never write an instruction only some
  processors have.
- **The board's own states are not used.** A state of the core is
  miniBox's: the whole of the guest's memory.

**The picture.** Odin's OpenGL renderer through the GPU bridge, glad's
pointers filled with the bridge's wrappers (`chimera_gl_lookup`); Odin's
GLEW calls go to a small shim over glad (`waterbox/glew-shim`), in both
builds. Three things the bridge needed:

- The bridge's context has no framebuffer of its own (Chimera makes it with
  no surface), and Odin binds framebuffer 0 between its own and draws there
  now and then, as a window's: the first run stopped on "invalid framebuffer
  operation after a frame". Framebuffer 0 now stands for a 640 x 480
  framebuffer of the core's (glad's `glBindFramebuffer` wrapped).
- The renderer keeps five pictures from one frame to the next (its two 3D
  buffers, which the blender feeds back, and three on their way to the
  screen), on the card. `StateSaving` copies them into the core's memory
  (`Renderer::save`, at the board's 640 x 480), and after a load, when the
  bridge's context id has moved, the renderer is deleted, made again on the
  new context and given them back (`Renderer::load`).
- Turbo skips only the reading back: the renderer draws every frame
  (`video.drawEveryFrame`).

**Without a card** the machine runs and draws nothing (`renderer: none`, or
no bridge offered). Odin has no software renderer, and the Mesa a core can
carry inside the sandbox (softpipe) stops at OpenGL 3.3 where Odin needs
4.1. That is a question for the owner (below).

**Measured, 2026-12-05, `bootrom`** (the BIOS alone; no game is here):

| Test | Result |
|---|---|
| `run-native` against `run-wbx`, 1200 frames, seed 7: every frame's clock, memory, sound and polls | identical |
| The whole machine saved and loaded before every frame, 300 frames (miniBox's states) | identical |
| Saved at frame 600, loaded in a new process, run to 1200 | identical |
| The interpreters in the sandbox against the recompilers natively, 600 frames | identical |
| Chimera's contract tests (`test-packages`) on the package | all pass |
| `chimera-run --gpu` (Chimera's bridge on llvmpipe), 900 frames of a movie that enters the SYSTEM MENU with TEST and moves with SERVICE: the menu as drawn natively | yes |
| The same movie four ways: twice straight, with a greenzone and a rewind at 700, with a state every frame: Master, Slave, Sound 0 and Command RAM at the end, and the last picture | identical |
| `--settle-probe 800,40`: frames wrong after a load | 0 of 20; the control `CHIMERA_NO_STATE_SAVING=1`: 2 frames 3.26% wrong |

| `waterbox/tests/run-frontend.sh`: the package in Chimera's window (headless), 900 frames of the menu movie: Master RAM against run-native's | identical |
| The same with `cpu: interpreter` given as the project's setting | identical, and the core says it ran the interpreters |
| The package's keybinds as the window's, nobody having changed them | 29 bindings and 8 analog bindings adopted |

All of the picture results are llvmpipe's, a software OpenGL: nothing has
been shown on a real card yet.

**Tests that could not fail, found by `--teeth`.** Two tests compared only
the first 60 and 300 frames, which the BOOTROM spends starting up and
reading no control: given other controls, they still agreed. They now run
900 frames, past TEST at frame 400, and fail when the controls differ.
With that, `run-gate.sh --teeth` tells every one of its eleven comparisons
apart, and the frontend's comparison tells apart a run with one SERVICE
press more (and agrees with a run of the same presses).

## Open, as of 2026-12-05

- **No game has run.** The four games the request names, MAME's sets
  `braveff`, `pharrier`, `swracer` and `von4` (and `hikaru`, `mie`;
  `jvs13551` for the I/O board's own program), are not on the build machine.
  Every result above is the BOOTROM alone.
- ~~The language tables other than English are copies of the English one.~~
  Translated on 2026-12-06 (below).
- Not done yet: the save data a board keeps (EEPROMs, backup RAM, Virtual-On's card) as
  save data Chimera can export and give back, Windows, the CI workflow,
  a run on a real card.

## 2026-12-06 - Decided, and the second round

**Decided** (the owner, 2026-12-06): the picture goes through the GPU bridge
only, and with no card nothing is drawn. The scope of this core is the
Hikaru for now, the Gaelco boards later (chosen by the coordinator, after
the recommendation above).

**The submodule** was made again as a plain clone of Odin (the first was
made with `--reference` to a local clone and borrowed its objects).

**The board's save data.** What the board keeps without power - the main
board's 93C46 EEPROM (128 bytes), the ROM board's X76F100 (132 bytes), the
backup RAM (64 KB: the game's settings, records and bookkeeping) and the
MIE's 93C46 (128 bytes: the SYSTEM MENU's settings) - lives in the board, in
the machine's memory, so states carry it and a rewind takes it back
(Chimera's docs/save-data.md). The core exports the four as save data under
Odin's own names with ".bin" (`main_eeprom.bin`, `rombd_eeprom.bin`,
`nvram.bin`, `mie_eeprom.bin`; patch 0001 gives the adapter
`Hikaru::chimera_kept`), with miniBox's ready-made Export Save Data window,
and takes them back in the slot `savedata` before the power-on, one by one
or as the export's zip. A name the board does not keep, or a file of
another size, stops the machine with why. The RTC's battery ("clock" in
Odin's save folder) is not save data here: the clock's start is the
`clockStart` setting, and where a game set the clock is machine state.

**Virtual-On's card: planned, not built** (it needs the game to be tested).
Odin's card reader (`machine/chips/card_reader.cpp`) reads the player's card
from a file when it goes in (`insert`) and writes it back to the file on
every write and eject (`save_card`); the desktop's F6 key moves it
(`MenuSession::card_in_out`). A sandbox keeps no file the game writes, so:

- A patch (a hook): the reader's card file becomes a card held in memory -
  the 216 bytes of the player's card and whether there is one - read and
  written there instead of the file, so states carry it.
- A button "Card" on the cabinet's wire: a press does what F6 does (at the
  slot, the card comes back to the hand; in the hand, it goes in when the
  shutter is open), part of the movie like any other input.
- The card as save data: `card.bin` (216 bytes; 207, the tracks' data only,
  read too, as Odin does), exported with the board's files and given back in
  the same slot. No card given: the player starts with none, and the game's
  stocker gives a new one (`CMD_DISPENSE`), as at the cabinet.
- Tests: the reader attached with the game, a card written and ejected,
  exported, given back in a new process and read by the game; native against
  the sandbox.

**The language tables.** The 25 tables besides English are translations
now, in the register and with the words Flycast's tables use (a movie, the
board, the cabinet, save data), and the two fixed sentences ("It is part of
the machine, so a movie needs the same value." and "It changes the picture
only.") worded the same way every time in each language. File and set
names, setting values and the menu name Export Save Data stay as they are.
Every table has the English keys and placeholders (checked by a script).

## 2026-12-06 - The games

**Content.** The owner put MAME's sets on jaffanator01 (`~/roms/hikaru`,
read only): `braveff.zip`, `pharrier.zip`, `swracer.zip`, `von4.zip`, with
`hikaru.zip`, `mie.zip` and `jvs13551.zip`. Every file Odin's game list names
for the four games is there with its size and CRC (35, 29, 41 and 25 files,
counting the shared sets), and Python's `testzip` read every member of the
four archives without a CRC error. The archives are smaller than the ROMs
because they are compressed. Nothing of them is in this repository.

**Boot to play, natively (run-reference, drawn on llvmpipe).** All four reach
their attract mode with nothing pressed (frame 3600: Brave Firefighters'
attract, Planet Harriers' title, Star Wars Racer's best pilots, Virtual-On's
robot). Three coins at frames 2000, 2040 and 2080 and START at 2140, then
PUSH1 and START now and then: by frame 3700 each is in play - a fire on the
first floor with its timer running, a flight with the life gauge and the
score, a race on Tatooine with its lap time, a battle with both robots'
gauges. run-reference has `--press`, `--axis` and `--play` for this, and
gate-harness.h `--play`.

**The tests per game.** `run-gate.sh` runs a game for 3600 frames
(`ODIN_GAME_FRAMES`): its attract mode, the coins and START, then the
pattern without TEST and SERVICE from frame 2300 (`--play`), with the states
taken at frame 3000, in play. The sandbox's interpreter test covers the
first 600 frames only (its attract mode); the native one, all of them.
`run-frontend.sh` plays each game of `ODIN_GAMES` in Chimera's window the
same way and compares Master RAM with run-native's.

**A real card from chimera-dev: not now.** jaffanator01 has a GeForce GTX
1060 6GB, but its NVIDIA kernel module (580.178.04) and its user libraries
(580.196) are different versions ("Driver/library version mismatch"), so
nothing can use the card until the machine is restarted. And chimera-dev is
given the card for compute only: it has no NVIDIA EGL library (only Mesa's
in `/usr/share/glvnd/egl_vendor.d`), so Chimera's bridge there would still
find llvmpipe. Both are the owner's (a restart, and the container's
`NVIDIA_DRIVER_CAPABILITIES` with `graphics`).

**The sandbox's memory ran out, and why.** The first run of the games in
the sandbox stopped with `std::bad_alloc` (Planet Harriers at frame 932,
Star Wars Racer at 1755, Brave Firefighters at 1814), while Virtual-On
passed. With no renderer (`renderer: none`, or no GPU given) the adapter
grew from 450 MB after loading to 3.5 GB by frame 3262 of Star Wars Racer;
with Odin's renderer it stayed near 630 MB, and the interpreters made no
difference. The graphics chip decodes each display list into a list of
meshes for the renderer, and only the renderer started a new list each
frame (`Renderer::begin_frame` calls `Antarctic::begin_list`). With no
renderer every frame's meshes piled up. The adapter (and run-reference)
now does what the renderer does to the chip when there is none
(`begin_list` before the frame, `end_open_mesh` after it): 450 MB after
1500 frames of Star Wars Racer, and Planet Harriers runs past frame 1500
in the sandbox. The machine is the same either way (the "renderer" test).

**Odin's own states and Virtual-On.** A state of Odin's own (its
`save_state`, which the core does not use) saved at frame 3000 of
Virtual-On and loaded in another process gives a different Sound RAM 0 for
frames 3001 to 3017, then the same memory, sound and picture to frame
3600; the sound itself is the same on every frame. The other three games
and the BOOTROM come back exact. The core's states are miniBox's, the
whole machine, and Virtual-On's pass every test with them. This is a
finding for Odin upstream (its states leave out something the sound
board's ARM7 holds), not a fault of the core.

**Measured, 2026-12-07** (jaffanator01, chimera-dev, the four games from
`~/roms/hikaru`, each 3600 frames: attract mode, coins at 2000, 2040 and
2080, START at 2140, the pattern from 2300; states at frame 3000, in play):

| Test script | bootrom | braveff | pharrier | swracer | von4 |
|---|---|---|---|---|---|
| `run-gate.sh` | 14 ok | 14 ok | 14 ok | 14 ok | 12 ok, 2 failed |
| `run-gate.sh --teeth` (bootrom) | 13 told apart | | | | |
| `run-frontend.sh` (Chimera's window) | 3 ok | ok | ok | ok | ok |

What each game passed: the same input twice (memory, sound and picture,
every frame); drawn against not drawn; the recompilers against the
interpreters for the whole 3600 frames; Odin's own states; the RTC pinned;
states taken against none; native against the sandbox for 3600 frames;
miniBox's states before every frame from frame 3000 and in a new process;
the interpreters in the sandbox (the first 600 frames); the save data
exported natively and in the sandbox, given back, and a wrong name refused;
and in Chimera's window, 3600 frames coined up and played with Master RAM
equal to run-native's. Contract tests: all pass.

The two failures are Virtual-On's with Odin's own states (above): the core
does not use them, and with miniBox's states Virtual-On passes. They are
left failing, not hidden, until Odin's states carry what the ARM7 holds.

**Windows, 2026-12-07.** Windows 11 Home in a KVM VM on jaffanator01, with
no graphics card (so nothing is drawn: "no GPU was offered"), the package
of this round and Chimera's `chimera-run.exe` built from Chimera's main with
mingw-w64 (`-Dqt_ui=disabled`; the window needs Qt for Windows, which was
not built). Five runs: the BOOTROM menu movie (900 frames) straight twice,
with a greenzone and a rewind at frame 700, and with a state every frame,
and Star Wars Racer coined up and played (3600 frames). Master, Slave,
Sound 0 and Command RAM at the end, and the four save data files, are the
same bytes as the same runs on Linux, every run. 900 frames took 3 to 6
seconds and Star Wars Racer's 3600 took 26 seconds in the VM. The VM's disk
was checked before and after (C: begins with NTFS, `qemu-img check` found
no errors, Windows' own scan NoErrorsFound, no disk or file system errors
logged).

## 2026-12-07 - Virtual-On's card, and the known difference

**Decided** (the owner, 2026-12-07): build Virtual-On's card as planned;
mark the two tests of Odin's own states for von4 as a known difference of
Odin's, so the core's test script passes, keeping them running and
printing; hold the publishing until the card and a test on a real card are
done.

**The known difference.** `run-gate.sh` still runs both tests of Odin's own
states for every game. For a game in `ODIN_KNOWN_ODIN_STATE` (default
`von4`) a difference is printed as `known` with its reason, counted at the
end ("N known"), and does not fail the script. With `--teeth` the tests
judge as before. The core's own states (miniBox's) are not affected and
are tested in part B for every game.

**The card.** Odin keeps the player's card in a file, read when it goes
into the reader and written on every write and eject. A sandbox keeps no
file the game writes, so patch 0006 lets the reader keep the card in
memory instead (`CardReader::keep_in_memory`, `set_kept`, `kept`): the same
reads and writes, on one card held in the machine's memory, so states
carry it. The core always keeps it there.

- **The Card button** (the 30th control, `K` in a movie, F6 by default) does
  what the desktop's F6 does (`waterbox/odin-card.h`, shared with
  run-reference): at the slot, the card comes back to the player's hand;
  in the hand, it goes into the slot when the shutter is open.
- **A card to start with**: `card.bin` in the slot `savedata` (216 bytes,
  or the 207 of the tracks' data, as Odin reads them), the player's card in
  hand; or the setting `cardName`, a new pilot's card made as the game's
  terminal makes it (Odin's `Von4Card`, up to 8 characters of its
  keyboard). Neither: no card, as a cabinet's player without one.
- **card.bin is save data**: exported with the board's files once there is
  a card, the card as the game last wrote it.

**The card flow, played** (von4, a new card "ODIN", three coins and START,
the card in at frame 2250 at the VR select, a trigger, then nothing): the
game opens the shutter at 2270, reads the card at 2306 and writes it at
2424; the robot loses, and at game over the game reads the card at 14836,
writes it at 14877 and pushes it out at 14948 (Odin's card trace, the
reader's commands 33, 53 and 80). The Card button at 15100 takes it back,
and card.bin is no longer the new card it started as.

**The card's tests** (`run-gate.sh` part D, von4 only, `ODIN_PARTS` picks
parts): native against the sandbox for 15200 frames with the whole flow,
every frame and card.bin; the Card button's two presses and what they did;
the card written by the game; card.bin given back and exported as given;
the card the game wrote read by the game (the run differs from a new
card's from the frame it goes in); and a sandbox state at frame 14900, the
card in the reader, loaded in a new process and taken back at 15100.
`run-frontend.sh` plays the same flow through Chimera and compares
Chimera's export of card.bin with run-native's.

**Measured, 2026-12-07, round with the card** (jaffanator01, chimera-dev):

| Test script | Result |
|---|---|
| `run-gate.sh`, bootrom | 14 ok |
| `run-gate.sh`, braveff, pharrier, swracer | 14 ok each |
| `run-gate.sh`, von4 | 18 ok, 2 known (Odin's own states) |
| `run-gate.sh --teeth`, bootrom | all 13 told apart |
| `run-gate.sh --teeth`, von4 part D | all 6 card tests told apart |
| `run-frontend.sh`, four games and the card | 9 ok |
| Contract tests | all pass |

The card's tests found one test that could not fail ("given back", which
gave back the same card under `--teeth`); it now gives back the new card
under `--teeth` and fails as it should. A drawn run shows the game's "VO4
Pilot License Card Reader" with Pilot Name ODIN and "the player's and the
VR's data read" after the card goes in.

Windows, 2026-12-07, with this round's package, in the Windows 11 VM on
jaffanator01 (software drawing only, so nothing is drawn): the bootrom menu
movie run four ways (plain, again, with a rewind at frame 700, with a state
every frame) and swracer for 3600 frames all exit 0. All 39 files they
write (the memory dumps and the save data) are the same, byte for byte, as
the same runs on Linux. The card was not run on Windows. The VM's disk was
checked before and after (no errors), and C:\odin-test was emptied at the
start and at the end of the session.

## 2026-12-08 - The analog controls (Chimera issue 749)

**What was wrong.** Chimera issue 749: in Star Wars Racer Arcade, left and
right on the stick did nothing, up turned left and down turned right. The
core's eight axes were the I/O board's eight analog channels in order, and
the default bindings put them on the pads' sticks in order: channel 1 on
the first pad's left stick left and right, channel 2 on its up and down,
channels 3 and 4 on its right stick, 5 to 8 on the second pad. But each
game reads its own channels for its own controls (Odin's list,
`odin-games.json`, says which, and which way):

| Game | Channel 1 | Channel 2 | Channel 3 | Channel 4 |
|---|---|---|---|---|
| Star Wars Racer Arcade | left lever (0: pushed forward) | right lever (0: forward) | | |
| Planet Harriers | stick up and down (0: down) | stick left and right (0: left) | | |
| Brave Firefighters | player 1's sight, left and right (0: left) | its up and down (0: up) | player 2's sight, left and right | its up and down |
| Air Trix | yaw (0: left) | roll (0: left) | | |
| NASCAR Arcade | wheel (0: left; the Deluxe cabinet's 0: right) | gas (0: released) | brake (0: released) | |
| Virtual-On Force | (switches only) | | | |

The racer is steered with two thrust levers, one per hand, pushed unevenly.
With the old bindings the left stick's up and down was the right lever, so
up was the right lever forward (a left turn) and down a right turn. Planet
Harriers had its stick's two directions swapped, Brave Firefighters' second
player aimed with the first pad's right stick, Air Trix's roll was on the
left stick's up and down, and NASCAR's pedals rested half pressed (the
channel's middle, 8000, where a released pedal is 0).

MAME has nothing to compare with: its Hikaru driver (`sega/hikaru.cpp`)
gives every game the same inputs, the eight channels as unused ports. Odin's
list is the only source of what each game's controls are.

**Not Chimera.** Chimera's gamepad axes are SDL's, negative upwards
(`source/ui/viewmodel/src/gamepads.cpp`), and the reporter's project shows
it: the left stick's up recorded as Analog 2 at -32768. Odin's desktop
takes them the same way, so the channel each axis reached was wrong, not
its sign.

**What changed.** The eight axes are now named for what a control is, as
Odin's own pad bindings take a game's controls (`host/input/bindings.cpp`),
and the core puts each one on the channel the game's entry in Odin's list
names, turned over where its "low" is right, down or pressed
(`analog_routes` in `waterbox/odin-core.cpp`, as Odin's
`ControlPanel::channel`): P1 Stick X (a stick's or a sight's left and
right, or the wheel), P1 Stick Y (up and down, or a lever), P1 Stick 2 X
and Y (a second stick or lever), P2 Stick X and Y (player 2's sight), P1
Gas and P1 Brake (0 released to 65535). A channel no control of the game
takes rests at 8000, as Odin rests it; an axis the game has no control for
does nothing. The core's log says, at the start, which axis is which
control. The default bindings follow Odin's for a pad: Stick on the first
pad's left stick, Stick 2 on its right stick, Gas and Brake on its right
and left triggers, P2 Stick on the second pad's left stick. So in Star
Wars Racer the left stick's up and down is the left lever and the right
stick's the right lever, both forward when pushed up.

The movie's text keeps its shape (eight numbers, then the buttons). **A
movie made before this change plays differently** wherever it moved an
analog control: its numbers were channels, and are now these axes, in
the same places. A project made before still opens and runs (the
reporter's project of issue 749, 30 frames with `chimera-run --gpu`).

**The test** (`run-frontend.sh`, "sticks", `--sticks-only` to run it
alone): for each game, a movie that coins up and starts, then from frame
2300 to 3000 holds the first pad's left stick right and up, its right stick
left and down, and the second pad's left stick right and up, each on the
axis the package's default bindings put it on (`tests/stick-movie.py`),
played by `chimera-run --gpu`. Then what the game read: the BOOTROM's JVS
code keeps the high byte of each channel at Master RAM 0xD31 + 8 x channel
(found by holding the channels at 12, 34, 56, 78 in run-native: the four
games read them there; Planet Harriers keeps only three channels there),
and Star Wars Racer's own levers are floats at 0xEAFE20 and 0xEAFE24 (0.5
with the channel at 80, 0.1875 at 58, 0.0 at 12 and at 00, 1.0 at FF).
`tests/check-channels.py` compares them with what the cabinet gives.
`run-gate.sh` is unchanged: its axes are now the eight named ones, and it
compares the core natively with the core in the sandbox, which route them
the same way.

**Measured, 2026-12-08** (jaffanator01, chimera-dev, llvmpipe):

| Test | Result |
|---|---|
| `run-frontend.sh --sticks-only`, the package before this change (`STICK_PACKAGE`) | 4 failed: Star Wars Racer read 00 ff 80 80 80 80 80 80 wanted, ff 00 00 ff ff 00 80 80 got, levers 1.0 0.0 |
| The same, this change | 4 ok |
| The same, this change with the turning over taken out on purpose, Planet Harriers | failed (channel 1 read 00, not ff) |
| `run-gate.sh`, bootrom, braveff, pharrier, swracer | 14 ok each |
| `run-gate.sh`, von4 | 18 ok, 2 known (Odin's own states) |
| `run-frontend.sh`, four games, the sticks and the card | 13 ok |
| Contract tests | 28 pass |
| The reporter's project of issue 749 (made with the old axes), 30 frames | opens and runs |

Not tried: Air Trix and NASCAR Arcade (no sets on the build machine), so
their routes (Air Trix's roll on Stick 2 X, NASCAR's wheel and pedals) are
read from Odin's list and not seen in a game; a real gamepad; a real card.

## 2026-12-12 - The turbo states check, on the GPU bridge

Chimera's Turbo seek runs frames without reading the picture out and stores
states on the way. Such a state must be the same bytes as one stored after
the same frames read out, or TAStudio's state history check reports it as
bad. Chimera's owner decided that every core's test script checks this
(2026-12-10), and that a core drawing on the card keeps the GL context id out
of its states (2026-12-11). This core draws every frame
(`video.drawEveryFrame`) and its picture is fetched in `StateSaving` when
nobody read it, so the picture was never the problem. Two things were:

- `g_gl_context`, the id of the context the renderer's objects were made on.
  The bridge gives a new context with a new id after every load, so two
  loads of the same state left different ids in the states. It is now
  `ECL_INVISIBLE`. After a load it still holds the id from before the load,
  which is never the new one, and in a fresh process the id Init's renderer
  was made on: `check_context` makes the renderer again either way.
- The translucent polygons' counts buffer. With `GL_ARB_buffer_storage`,
  Odin maps it once for good (persistent and coherent) and keeps the pointer
  in the renderer. Through the bridge such a mapping is not shadowed: it is
  the driver's own memory, at an address that is new every time the renderer
  is made. Two runs that both drew every frame, each after a load of the same
  state, differed in those 8 bytes (a diagnostic build of the check, not
  kept). The glew shim now says the extension is not there
  (`waterbox/glew-shim/GL/glew.h`), and Odin reads the counts with
  `glGetBufferSubData` after the same fence. It is the extension's only use.

`run-frontend.sh` (`turbo-states`) runs `chimera-run --gpu
--check-turbo-states 500,700,900` on the BOOTROM's SYSTEM MENU movie. It
needs the Hikaru firmware, so it says SKIP on CI, as the rest of that script
does.

**Measured, 2026-12-12** (jaffanator01, chimera-dev, Chimera 99aae0d5, Mesa's
llvmpipe: software GL, no real card):

| Test | Result |
|---|---|
| The check, published package (8b22665) | differs at 500, 700, 900: `g_gl_context` (8 bytes) and 3 bytes of heap |
| The check, `g_gl_context` invisible | differs: the 3 bytes of heap (the mapped pointer) |
| The check, this change | the same at 500, 700, 900, about 47 s for its four runs |
| `run-frontend.sh` with the firmware | 5 ok (`turbo-states` among them) |
| `run-gate.sh` with the firmware, bootrom | 14 ok, 0 failed |
| Contract tests | 0 failed |
| Master RAM and the last picture after 900 frames: straight, with a state history every 300 frames, with one rewind to 600 | the same |
| A state of frame 750 loaded in a fresh process (`--state`), run to 900 | the same picture and the same Master RAM (corrected 2026-12-13: this row said 4 bytes of Master RAM differed, which came from a run one frame too long; see below) |
| A state at frame 750 | 89,116,688 bytes before, 89,116,696 after |

## 2026-12-13 - A state loaded in a fresh process: the 4 bytes were one frame too many

The table above said that a state of frame 750, loaded in a fresh process
and run to frame 900, left Master RAM 4 bytes apart from a straight run of
900 frames. That run played one frame too many. `chimera-run` counts frames
from 0, so `--save-state 750=<file>` stores the machine after 751 frames, and
150 frames more end at frame 901, not 900. With the state stored after 750
frames (`--save-state 749=<file>`), Master RAM after the load and 150 frames
is the same as the straight run's. Nothing in the core changed.

`--state` starts the movie again from its first line, so the input after
the load is the movie's first 150 lines. In this movie those lines and lines
751 to 900 are all idle (TEST is held at 400 to 420, SERVICE at 600 to 605
and 700 to 705), so both runs get the same input.

**Measured, 2026-12-13** on the published package (nightly-2026-12-12, built
from 61e19ee) with Chimera 414da0c9's `chimera-run`, on jaffanator01 in
chimera-dev, with `run-frontend.sh`'s SYSTEM MENU movie made 1000 lines
long. Each comparison is of the Master RAM dump (`--dump`) with the one of a
straight run of 900 frames:

| Run | Master RAM |
|---|---|
| Straight, 901 frames | 4 bytes differ (offsets 0xF008, 0xF070, 0xF071 and 0xF074, which the SYSTEM MENU changes from one frame to the next) |
| `--save-state 750`, loaded in a fresh process, `--frames 150` (901 frames in all) | the same 4 bytes differ: it is the straight run of 901 frames, byte for byte |
| `--save-state 749`, loaded in a fresh process, `--frames 150` (900 frames in all) | the same |
| Straight, 900 frames, storing those two states on the way | the same |

The same four results with `renderer: opengl-hw` and `--gpu` (Mesa's
llvmpipe: software GL, no real card) and with `renderer: none` without
`--gpu`. With opengl-hw the last picture after either load was the straight
run's too (`--final-screenshot`). Each run of 900 frames took 2 to 4 s.
