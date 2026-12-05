# AGENTS.md - Odin core for Chimera

This repository builds Odin (the Sega Hikaru) as a sandboxed guest for
Chimera, a frontend for tool-assisted speedruns. It produces one file,
`odin.chimeraCore`. The same sources are built natively, and the test script
holds the two identical frame by frame. `docs/BUILDING.md` is the recipe;
`docs/PLAN.md` is why.

## Layout

- `extern/odin` - upstream Odin, a pinned submodule (v0.1.2, a8b7f6b). Never edited in place.
- `patches/` - numbered patches to `extern/odin`, applied by `waterbox/apply-patches.sh` at configure time.
- `meson.build` - every build: `build/meson-native` (run-reference, run-native, run-wbx) and `build/meson-guest` (core.wbx).
- `waterbox/sources.sh` - the upstream files both builds compile.
- `waterbox/odin-core.cpp`, `odin-core.h` - the adapter: the guest ABI over Odin's board and renderer.
- `waterbox/run-reference.cpp` - Odin driven directly, with its renderer on EGL and its own states.
- `waterbox/run-native.c`, `run-wbx.c`, `gate-harness.h` - the adapter natively and core.wbx in the sandbox, one loop.
- `waterbox/glad/`, `waterbox/glew-shim/` - OpenGL through glad in both builds (Odin asks for GLEW).
- `waterbox/jansson/` - jansson's generated configuration, without its CMake.
- `waterbox/stubs/no-sockets.cpp` - the network board's sockets, answered as no network.
- `waterbox/run-gate.sh` - the test script.
- `waterbox/waterbox.config`, `file_slots.json`, `default_keybinds.json`, `package-licenses.json`, `languages/` - what the package declares.
- `waterbox/build-package.sh` - the package.

## Rules

- Upstream is patched, not edited. A patch is a build option or a hook. Make a
  patch with `diff -u` against a copy of the files as the series before it
  leaves them, never with `git diff` on a file two patches touch.
- No content in the repository: no BIOS, no game. The test script takes them
  from `ODIN_ROMS` and says SKIP without them.
- A new test is broken on purpose once and seen to fail (`run-gate.sh --teeth`).
- Both builds compile the same sources with the same definitions
  (`CHIMERA_WATERBOX` included).
- Commits: `type(scope): what changed`, with what ran and the numbers.
  Plain language (Chimera's AGENTS.md).
