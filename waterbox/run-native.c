/*
 * run-native: the core's adapter (odin-core.cpp) built for the host, with
 * waterbox/native-shim in front of miniBox's headers, driven through its
 * exports the way run-wbx drives core.wbx. The work dir holds what the
 * sandbox would have mounted: the game's set and the shared sets under
 * their names, "slots" and "settings". Nothing is drawn: the native build
 * has no GPU bridge.
 *
 *   run-native <workdir> [gate-harness.h's options]
 *
 * Released under the GNU GPL, version 3 or later (see LICENSE).
 */
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

#include "gate-harness.h"

extern int Init(void);
extern const char *GetLoadError(void);
extern void SetButton(int32_t index, int32_t value);
extern void SetAxis(int32_t index, int32_t value);
extern void FrameAdvance(uint64_t packed);
extern uint32_t *GetVideoBgra(void);
extern int GetVideoWidth(void);
extern int GetVideoHeight(void);
extern int16_t *GetAudio(void);
extern int GetAudioSampleCount(void);
extern int InputWasRead(void);
extern void SetRenderingEnabled(int on);
extern int GetMemoryDomainCount(void);
extern const char *GetMemoryDomainName(int which);
extern uint8_t *GetMemoryDomainPtr(int which);
extern int64_t GetMemoryDomainSize(int which);
extern uint64_t OdinBoardClock(void);
extern int32_t GetSaveDataFileCount(void);
extern const char *GetSaveDataFileName(int32_t i);
extern int64_t GetSaveDataFileSize(int32_t i);
extern const uint8_t *GetSaveDataFileBuffer(int32_t i);

static void frame(void) { FrameAdvance(0); }
static const uint32_t *video(int *w, int *h)
{
	*w = GetVideoWidth();
	*h = GetVideoHeight();
	return GetVideoBgra();
}
static const int16_t *audio(int *n)
{
	*n = GetAudioSampleCount();
	return GetAudio();
}
static const uint8_t *domain_ptr(int i) { return GetMemoryDomainPtr(i); }

int main(int argc, char **argv)
{
	if (argc < 2) {
		fprintf(stderr, "usage: run-native <workdir> [options]\n");
		return 2;
	}
	if (chdir(argv[1]) != 0) {
		perror(argv[1]);
		return 1;
	}
	struct gate_opts o;
	if (!gate_parse_opts(argc, argv, 2, &o))
		return 2;
	if (Init() != 1) {
		fprintf(stderr, "Init failed: %s\n", GetLoadError());
		return 1;
	}
	struct gate_core c = {
		.set_button = SetButton,
		.set_axis = SetAxis,
		.frame = frame,
		.video = video,
		.audio = audio,
		.input_was_read = InputWasRead,
		.domain_count = GetMemoryDomainCount,
		.domain_name = GetMemoryDomainName,
		.domain_ptr = domain_ptr,
		.domain_size = GetMemoryDomainSize,
		.board_clock = OdinBoardClock,
		.set_rendering = SetRenderingEnabled,
		.savedata_count = GetSaveDataFileCount,
		.savedata_name = GetSaveDataFileName,
		.savedata_size = GetSaveDataFileSize,
		.savedata_buffer = GetSaveDataFileBuffer,
		.pre_frame = NULL,
		.post_frame = NULL,
	};
	return gate_run(&c, &o);
}
