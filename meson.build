# chimera-core-odin: Odin's Sega Hikaru in miniBox's sandbox, as a Chimera core.
#
#   guest (core.wbx)   sh waterbox/setup-guest.sh -m <miniBox>
#                      ninja -C build/meson-guest
#   native             meson setup build/meson-native -Dminibox_dir=<miniBox>
#                      ninja -C build/meson-native
#                      (run-native: the adapter on the host; run-reference:
#                      Odin's board driven directly, with its renderer;
#                      run-wbx: core.wbx through miniBox's host)
#
# Both builds compile the SAME curated source set (waterbox/sources.sh) with
# the SAME definitions; the core's test script compares them frame by frame.
project('chimera-core-odin', 'c', 'cpp',
  default_options: ['c_std=gnu11', 'cpp_std=c++20',
                    'optimization=2', 'debug=false', 'warning_level=0'])

odin = 'extern/odin'
sh = find_program('sh')
fs = import('fs')

mb = get_option('minibox_dir')
if mb == ''
  candidate = meson.current_source_dir() / '../chimera/extern/chimera-common-minibox'
  if fs.is_dir(candidate)
    mb = candidate
  else
    error('pass -Dminibox_dir=<miniBox checkout> (or keep a Chimera checkout beside this one)')
  endif
endif

# The submodule is upstream as it was released; the patches go on top
# (docs/PLAN.md). The script leaves an already patched tree alone.
run_command(files('waterbox/apply-patches.sh'), check: true)

defs = [
  # Upstream's own: no fused multiply-add the compiler makes up, so the
  # floating-point results are the same on every CPU (Odin's CMakeLists.txt).
  '-ffp-contract=off',
  '-fno-strict-aliasing',
  '-DUSE_EXTERNAL_MZCRC',
  # The places the patches answer for a sandbox (patches/): the recompilers'
  # memory and the code they write. Set in both builds, so that the
  # reference is the same machine as the core.
  '-DCHIMERA_WATERBOX',
]
add_project_arguments(defs, language: ['c', 'cpp'])

# The GPU bridge's contract, as a plain -I (meson refuses an absolute path
# into the source tree, which miniBox is in CI)
add_project_arguments('-I' + mb / 'source/gl', language: ['c', 'cpp'])

# waterbox/glew-shim stands in for GLEW over glad (waterbox/glad), in both builds
inc = include_directories(odin / 'src', odin / 'src/miniz', odin / 'src/lzma',
  odin / '3rdparty/jansson/src', 'waterbox/jansson', 'waterbox/glew-shim', 'waterbox/glad/include')

sources_sh = files('waterbox/sources.sh')
core_sources = files(run_command(sources_sh, 'main', check: true).stdout().strip().split('\n'))
dep_sources = files(run_command(sources_sh, 'deps', check: true).stdout().strip().split('\n'))
embedded = files(run_command(sources_sh, 'embedded', check: true).stdout().strip().split('\n'))

deps_lib = static_library('odin-deps', dep_sources + files('waterbox/glad/src/gl.c'), include_directories: inc,
  c_args: ['-DHAVE_CONFIG_H', '-DJANSSON_USING_CMAKE', '-w'])

# The shaders' texts and the game list, put in the binary by the assembler
embedded_lib = static_library('odin-embedded', embedded + files('waterbox/games-list.S', odin / 'src/odin/host/app/zip_crc.cpp'),
  include_directories: inc,
  c_args: ['-Wa,-I,' + meson.current_source_dir() / odin / 'src/odin/host/gfx',
           '-Wa,-I,' + meson.current_source_dir() / odin])


adapter = files('waterbox/odin-core.cpp', 'waterbox/stubs/no-sockets.cpp', 'waterbox/glew-shim/glew-shim.cpp')

if meson.is_cross_build()
  # ---- the guest: core.wbx ---------------------------------------------------
  mbdir = meson.get_external_property('minibox_dir')
  mbuild = meson.get_external_property('minibox_build')
  sr = meson.get_external_property('guest_sysroot')

  # The GPU bridge's guest half: a wrapper for each OpenGL function the
  # renderer calls (waterbox/gl-entry-points.txt), numbered by miniBox's
  # shared list, generated against glad's declarations
  gl_bridge = custom_target('gl-bridge-guest',
    output: ['gl-bridge-guest.cpp', 'gl-bridge-ops.h', 'gl-bridge-host.inc'],
    input: files('waterbox/gl-entry-points.txt'),
    command: [find_program('python3'), mbdir / 'source/gl/gen-gl-bridge.py',
      meson.current_source_dir() / 'waterbox/glad/include/glad/gl.h',
      mbdir / 'source/gl/gl-entry-points.txt', '@OUTDIR@', '--only', '@INPUT@'])

  no_page_size = ['-include', meson.current_source_dir() / 'waterbox/guest-no-page-size.h']
  executable('core', core_sources + adapter + [gl_bridge[0]],
    name_suffix: 'wbx',
    include_directories: inc,
    c_args: no_page_size, cpp_args: no_page_size,
    link_with: [deps_lib, embedded_lib],
    link_args: [
      '-static', '-no-pie',
      '-Wl,--eh-frame-hdr', '-Wl,-O2', '-Wl,--no-relax',
      '-Wl,-z,stack-size=8388608',
      '-T', mbdir / 'source/guest/linkscript.T',
      '-Wl,-u,pthread_once', '-Wl,-u,pthread_cond_wait',
      '-Wl,-u,pthread_cond_broadcast', '-Wl,-u,pthread_key_create',
      mbuild / 'source/guest/cxxglue.c.o',
      mbuild / 'source/guest/emulibc.c.o',
      '-L' + sr / 'lib', '-lstdc++', '-lgcc', '-lgcc_eh', '-lc'])
else
  # ---- the native builds ------------------------------------------------------
  threads = dependency('threads')
  egl = dependency('egl')
  mbinc = ['-I' + mb / 'source/guest/include', '-I' + mb / 'extern/jsmn']

  # Odin's board and renderer driven directly: what upstream does, measured
  executable('run-reference', core_sources + files('waterbox/run-reference.cpp',
      'waterbox/stubs/no-sockets.cpp', 'waterbox/glew-shim/glew-shim.cpp'),
    include_directories: inc,
    link_with: [deps_lib, embedded_lib],
    dependencies: [threads, egl])

  # The core's adapter on the host, with native-shim's emulibc.h first
  executable('run-native', core_sources + adapter + files('waterbox/run-native.c',
      'waterbox/native-shim/gl-bridge-native.cpp'),
    include_directories: [include_directories('waterbox/native-shim'), inc],
    c_args: mbinc, cpp_args: mbinc,
    link_with: [deps_lib, embedded_lib],
    dependencies: [threads])

  # core.wbx through miniBox's host library, as Chimera runs it
  mbhost = mb / 'build/meson-cpp/source/host'
  executable('run-wbx', files('waterbox/run-wbx.c'),
    include_directories: include_directories('waterbox'),
    c_args: ['-I' + mb / 'source/host'],
    link_args: [mbhost / 'libminiboxhost.so', '-Wl,-rpath,' + mbhost])
endif
