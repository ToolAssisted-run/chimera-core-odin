# chimera-core-odin

The Sega Hikaru for [Chimera](https://github.com/ToolAssisted-run/chimera), a
frontend for tool-assisted speedruns: [Odin](https://github.com/Tovarichtch/Odin),
the Hikaru emulator of Reda Cherif-Touil (a fork of Stefano Teso's Valkyrie),
built to run inside Chimera's sandbox, miniBox. It makes one file,
`odin.chimeraCore`, which goes in Chimera's `Cores` folder.

The games are Odin's Hikaru games: Air Trix, Brave Firefighters, NASCAR
Arcade, Planet Harriers, Star Wars Racer Arcade and Cyber Troopers
Virtual-On Force. Odin's Gaelco boards are not in this core.

Brave Firefighters, Planet Harriers, Star Wars Racer Arcade and Virtual-On
Force have been run from their attract mode into play, the same natively,
in the sandbox and in Chimera's window (docs/PLAN.md); Air Trix and NASCAR
Arcade have not been tried.

What the board keeps without power (its EEPROMs and backup RAM) is save
data: Export Save Data writes it, and a project's Save data slot gives it
back. So is Virtual-On's card (card.bin), which the Card button (F6) puts
into the reader and takes back; the New card setting makes one for a new
pilot.

## The analog controls

The analog controls are named for what they are: P1 Stick X and Y (a
stick, a sight or a wheel), P1 Stick 2 X and Y (a second stick or lever),
P2 Stick X and Y (player 2's sight), P1 Gas and P1 Brake. The core puts
each on the input the game reads. By default Stick is the first gamepad's
left stick, Stick 2 its right stick, Gas and Brake its triggers, and P2
Stick the second gamepad's left stick. In Star Wars Racer Arcade the left
stick's up and down is the left thrust lever and the right stick's the
right one, pushed forward when the stick is pushed up; the racer turns
when one lever is further forward than the other. Movies
made before 2026-12-08 that moved an analog control play differently now
(docs/PLAN.md).

## What you bring

MAME's sets: the game's own (`pharrier.zip`...) under its MAME name, and the
shared sets `hikaru.zip` and `mie.zip`. `jvs13551.zip` too when the I/O
board setting is its own program. Nothing of them is in this repository or
in the package.

## The picture

Odin draws with OpenGL 4.1 or later on a graphics card. In Chimera the
renderer reaches the card through the GPU bridge. Without a card the
machine runs the same and draws nothing.

Not yet seen on a real card: every picture so far was drawn by Mesa's
llvmpipe, a software OpenGL (about 20 frames a second), as the machine it
was built on had no card it could use. How it looks and how fast it runs
on NVIDIA, AMD or Intel drivers is not known yet; please report what you
see.

## More

- [docs/BUILDING.md](docs/BUILDING.md): how to build and test it.
- [docs/PLAN.md](docs/PLAN.md): what was decided, and what was measured.
- [AGENTS.md](AGENTS.md): the same for someone working on it.
