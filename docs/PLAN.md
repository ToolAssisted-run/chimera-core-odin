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
  coins, each player's Start, Service, four directions and Push 1 to 6,
  and the eight analog channels (an axis of -32768 to 32767, the channel's
  0 to FFFF). A coin is a press that began this frame. What a game makes of
  them is the game's.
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
- **The language tables** other than English are copies of the English one,
  so that the package opens; they are to be translated.
- Not done yet: the save data a board keeps (EEPROMs, backup RAM, Virtual-On's card) as
  save data Chimera can export and give back, Windows, the CI workflow,
  a run on a real card.
