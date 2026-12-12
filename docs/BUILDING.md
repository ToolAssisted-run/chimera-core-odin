# Building chimera-core-odin

## Requirements

Ubuntu 24.04 (what the work was done on): `meson ninja-build build-essential
python3 pkg-config libegl-dev git`, and a Chimera checkout with its miniBox
submodule, which gives the guest toolchain, the host library and the GPU
bridge's generator.

```sh
chimera="$HOME/chimera"                        # a Chimera checkout
mb="$chimera/extern/chimera-common-minibox"    # miniBox, a submodule of it
git submodule update --init
git -C extern/odin submodule update --init --depth 1 3rdparty/jansson
meson setup "$mb/build/meson-linux" "$mb" && meson compile -C "$mb/build/meson-linux"
meson setup "$mb/build/meson-cpp" "$mb" -Dguest_cpp=true && meson compile -C "$mb/build/meson-cpp"
```

Only Odin's `3rdparty/jansson` submodule is needed: SDL, GLEW and the Vulkan
headers belong to Odin's desktop program, which this core does not build.

## The builds

The patches in `patches/` are applied by `meson.build` when a build is
configured (`waterbox/apply-patches.sh`, the whole series or none).

```sh
meson setup build/meson-native -Dminibox_dir="$mb"   # run-reference, run-native, run-wbx
ninja -C build/meson-native
sh waterbox/setup-guest.sh -m "$mb"                  # core.wbx
ninja -C build/meson-guest
```

- `run-reference` is Odin's board and OpenGL renderer driven directly, with
  an EGL context (Mesa's llvmpipe where there is no card) and Odin's own
  states. It measures Odin itself.
- `run-native` is the core's adapter (`waterbox/odin-core.cpp`) built for the
  host; `run-wbx` runs `core.wbx` through miniBox's host library. The test
  script compares the two line for line.

## The package

```sh
./waterbox/build-package.sh -m "$mb" -r "$chimera"
```

It writes `$chimera/build/Cores/odin.chimeraCore`.

## The test script

```sh
ODIN_ROMS=<folder with hikaru.zip and mie.zip> sh waterbox/run-gate.sh
ODIN_ROMS=<...> sh waterbox/run-gate.sh --teeth     # every comparison broken on purpose: each must FAIL
```

`ODIN_GAMES` names the sets to run (default `bootrom`, the BOOTROM alone,
which needs only the two shared sets; a game, `braveff pharrier swracer
von4`, needs its own set in `ODIN_ROMS` too and runs 3600 frames,
`ODIN_GAME_FRAMES`: its attract mode, three coins and START, then play).
Each game takes about 40 minutes on a busy jaffanator01; several can run at
once with their own `ODIN_WORK`. Without `ODIN_ROMS` every test that
runs the machine says SKIP. Part A measures Odin itself (run-reference):
the same input twice, the renderer on and off, the recompilers against the
interpreters, Odin's own states. Part B measures the core: native against
the sandbox, miniBox's states in the same process and in another, and the
interpreters in the sandbox.

## The frontend's test script

```sh
ODIN_ROMS=<...> ./waterbox/tests/run-frontend.sh --chimera-root "$chimera"
```

It needs Chimera built with its window (`tools/ci-chimera.sh` there), the
package installed (`build-package.sh -r "$chimera"`) and `run-native`. The
window runs headless. It makes a project of the BOOTROM alone with a movie
that opens the SYSTEM MENU, runs it in the window, and compares the board's
Master RAM with run-native's; then the same with `cpu: interpreter`; then
Chimera's turbo states check on the GPU bridge (`chimera-run --gpu
--check-turbo-states`, at frames 500, 700 and 900); then the package's
keybinds against the window's; then each game of
`ODIN_GAMES` coined up and played for 3600 frames, its Master RAM against
run-native's; then, for each of `braveff`, `pharrier`, `swracer` and
`von4`, the gamepads' sticks held through `chimera-run --gpu` on the axes
the default bindings give them, and the analog channels the game read
against its cabinet's controls ("sticks"). `--sticks-only` runs that test
alone, and `STICK_PACKAGE=<package>` runs it on another package (one made
before 2026-12-08 fails it).

## CI

`.github/workflows/chimera.yml` builds Chimera, miniBox, the native drivers
and the package, runs both test scripts (which say SKIP: a public runner has
no Hikaru firmware) and Chimera's contract tests, and publishes the package.
