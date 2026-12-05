#!/bin/sh
# The upstream sources both builds of the core compile, relative to the
# repository: the Hikaru board and its chips, the game list and the ROM
# files, Odin's OpenGL renderer, and the libraries they need. What is left
# out is the desktop program (window, menu, SDL, sound and input devices),
# the Vulkan renderer and the Gaelco boards, which this core does not run.
#
#   sources.sh main      Odin's own C++ files
#   sources.sh deps      jansson, miniz and the 7z reader (C)
#   sources.sh embedded  the assembler files that put the shaders' texts
#                        in the binary
set -eu
o=extern/odin/src/odin

case "${1:-}" in
main)
	for f in \
		common/cabinet_settings.cpp common/wav_file.cpp \
		host/app/games.cpp host/app/rom_files.cpp host/app/user_files.cpp host/input/roles.cpp \
		machine/core/state_file.cpp machine/core/scheduler.cpp machine/core/worker.cpp \
		machine/core/host_code.cpp \
		machine/boards/hikaru/hikaru.cpp machine/boards/hikaru/hikaru_netbd.cpp \
		machine/boards/hikaru/hikaru_bus.cpp machine/boards/hikaru/hikaru_state.cpp \
		machine/boards/hikaru/rom_board.cpp machine/boards/hikaru/mie_board.cpp \
		machine/boards/hikaru/sound_board.cpp machine/boards/hikaru/hikaru_gpu.cpp \
		machine/chips/memctl.cpp machine/chips/eeprom_93c46.cpp machine/chips/x76f100.cpp \
		machine/chips/crypt_315_5881.cpp machine/chips/actel_m1.cpp machine/chips/mie.cpp \
		machine/chips/tmp90ph44.cpp machine/chips/d71054.cpp \
		machine/chips/card_reader.cpp machine/chips/von4_card.cpp \
		machine/chips/aica/aica.cpp machine/chips/aica/aica_dsp.cpp machine/chips/aica/aica_voice.cpp \
		machine/chips/antarctic/antarctic.cpp machine/chips/antarctic/antarctic_ops.cpp \
		machine/chips/antarctic/antarctic_mesh.cpp machine/chips/antarctic/antarctic_disasm.cpp \
		machine/chips/antarctic/antarctic_list.cpp machine/chips/antarctic/antarctic_io.cpp \
		machine/chips/eurasia/eurasia.cpp \
		machine/cpu/sh4/sh4.cpp machine/cpu/sh4/sh4_fsca.cpp machine/cpu/sh4/sh4_host.cpp \
		machine/cpu/sh4/sh4_translate.cpp machine/cpu/sh4/sh4_ops.cpp \
		machine/cpu/sh4/sh4_onchip.cpp machine/cpu/sh4/sh4_clock.cpp \
		machine/cpu/z80/z80.cpp machine/cpu/z80/z80_ops.cpp \
		machine/cpu/m68000/m68000.cpp machine/cpu/m68000/m68000_ops.cpp \
		machine/cpu/tlcs90/tlcs90.cpp \
		machine/cpu/arm7/arm7.cpp machine/cpu/arm7/arm7_ops.cpp machine/cpu/arm7/arm7_host.cpp \
		machine/cpu/arm7/arm7_translate.cpp \
		machine/cabinet/jvs.cpp machine/cabinet/io_837_13551_imitation.cpp \
		machine/cabinet/io_837_13741_imitation.cpp machine/cabinet/io_837_13551.cpp \
		machine/cabinet/io_837_13741.cpp machine/cabinet/drive_838_13366.cpp \
		machine/cabinet/netbd_837_13404.cpp machine/cabinet/netbd_ring.cpp \
		host/renderer/hikaru/renderer.cpp host/renderer/hikaru/renderer_scene.cpp \
		host/renderer/hikaru/renderer_translucent.cpp host/renderer/hikaru/renderer_programs.cpp \
		host/renderer/hikaru/renderer_textures.cpp host/renderer/hikaru/renderer_times.cpp \
		host/renderer/hikaru/renderer_layers.cpp host/renderer/hikaru/renderer_state.cpp \
		host/renderer/hikaru/renderer_debug.cpp \
		host/renderer/hikaru/gl/drawing_gl.cpp host/renderer/hikaru/gl/pmx_gl.cpp \
		host/renderer/hikaru/gl/gaelco3d_gl.cpp host/renderer/hikaru/gl/d3plus_gl.cpp \
		host/renderer/hikaru/gl/pictures_gl.cpp host/renderer/hikaru/gl/programs_gl.cpp \
		host/renderer/hikaru/gl/scene_gl.cpp host/renderer/hikaru/gl/translucent_gl.cpp \
		host/gfx/program_cache.cpp host/gfx/gl_common.cpp \
		host/video/picture_preset.cpp host/video/picture_filter_gl.cpp host/ui/loading_screen.cpp
	do
		echo "$o/$f"
	done
	;;
deps)
	j=extern/odin/3rdparty/jansson/src
	for f in dump.c error.c hashtable.c hashtable_seed.c load.c memory.c pack_unpack.c \
		strbuffer.c strconv.c utf.c value.c version.c dtoa.c; do
		echo "$j/$f"
	done
	l=extern/odin/src/lzma
	for f in 7zAlloc.c 7zArcIn.c 7zBuf.c 7zBuf2.c 7zCrc.c 7zCrcOpt.c 7zDec.c 7zFile.c 7zStream.c \
		Bcj2.c Bra.c Bra86.c BraIA64.c CpuArch.c Delta.c Lzma2Dec.c LzmaDec.c Ppmd7.c Ppmd7Dec.c; do
		echo "$l/$f"
	done
	echo extern/odin/src/miniz/miniz.c
	;;
embedded)
	echo "$o/host/gfx/glsl_texts.S"
	;;
*)
	echo "usage: sources.sh main|deps|embedded" >&2
	exit 2
	;;
esac
