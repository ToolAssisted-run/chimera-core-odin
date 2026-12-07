/*
 * run-wbx: drives core.wbx through miniBox's host as Chimera does, over the
 * same work dir and with the same controls as run-native, printing the same
 * line a frame, so the two builds compare line for line. Every regular
 * file of the work dir is mounted under its name, read only.
 *
 *   run-wbx <core.wbx> <workdir> [gate-harness.h's options]
 *           [--rerecord] [--save <frame>:<file>]... [--load <file>]
 *
 * --rerecord  saves the whole machine and loads it back before every frame
 * --save      the machine's state after that frame, to a file
 * --load      starts from a state another run saved (the frames are then
 *             numbered from the frame it was saved after: --first)
 *
 * No GPU bridge is offered: the core runs and draws nothing.
 *
 * Released under the GNU GPL, version 3 or later (see LICENSE).
 */
#include "minibox.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "gate-harness.h"

typedef struct { FILE *f; } freader;
static intptr_t file_read(uintptr_t ud, uint8_t *d, uintptr_t s) { return (intptr_t)fread(d, 1, s, ((freader *)ud)->f); }
static int32_t file_write(uintptr_t ud, const uint8_t *d, uintptr_t s)
{
	return fwrite(d, 1, s, ((freader *)ud)->f) == s ? 0 : -1;
}

typedef struct { uint8_t *b; size_t len, cap, pos; } membuf;
static int32_t mem_write(uintptr_t ud, const uint8_t *d, uintptr_t n)
{
	membuf *m = (membuf *)ud;
	if (m->len + n > m->cap) { m->cap = (m->len + n) * 2 + 64; m->b = realloc(m->b, m->cap); }
	memcpy(m->b + m->len, d, n); m->len += n; return 0;
}
static intptr_t mem_read(uintptr_t ud, uint8_t *d, uintptr_t n)
{
	membuf *m = (membuf *)ud;
	uintptr_t avail = m->len - m->pos; if (n > avail) n = avail;
	memcpy(d, m->b + m->pos, n); m->pos += n; return (intptr_t)n;
}

typedef int (MB_GUEST_ABI *intfn)(void);
typedef void (MB_GUEST_ABI *framefn)(uint64_t);
typedef void (MB_GUEST_ABI *setfn)(int32_t, int32_t);
typedef void (MB_GUEST_ABI *voidfn)(void);
typedef void (MB_GUEST_ABI *voidfn_i)(int);
typedef uintptr_t (MB_GUEST_ABI *ptrfn)(void);
typedef uintptr_t (MB_GUEST_ABI *ptrfn_i)(int);
typedef int64_t (MB_GUEST_ABI *i64fn_i)(int);
typedef uint64_t (MB_GUEST_ABI *u64fn)(void);

static mb_host *g_host;
static intfn g_Init;
static ptrfn g_GetLoadError;
static setfn g_SetButton, g_SetAxis;
static framefn g_FrameAdvance;
static ptrfn g_GetVideoBgra, g_GetAudio;
static intfn g_GetVideoWidth, g_GetVideoHeight, g_GetAudioSampleCount, g_InputWasRead, g_GetMemoryDomainCount;
static ptrfn_i g_GetMemoryDomainPtr, g_GetMemoryDomainName;
static i64fn_i g_GetMemoryDomainSize;
static voidfn_i g_SetRenderingEnabled;
static voidfn g_StateSaving, g_StateLoaded;
static u64fn g_OdinBoardClock;
typedef int32_t (MB_GUEST_ABI *i32fn)(void);
typedef uintptr_t (MB_GUEST_ABI *ptrfn_i32)(int32_t);
typedef int64_t (MB_GUEST_ABI *i64fn_i32)(int32_t);
static i32fn g_GetSaveDataFileCount;
static ptrfn_i32 g_GetSaveDataFileName, g_GetSaveDataFileBuffer;
static i64fn_i32 g_GetSaveDataFileSize;

static int g_rerecord;
static membuf g_state;
#define MAX_SAVES 16
static struct { long frame; const char *path; } g_saves[MAX_SAVES];
static int g_nsaves;

static uintptr_t proc(const char *n)
{
	mb_return r;
	wbx_get_proc_addr(g_host, n, &r);
	if (r.error_message[0]) { fprintf(stderr, "proc %s: %s\n", n, r.error_message); exit(2); }
	if (!r.data) { fprintf(stderr, "missing export %s\n", n); exit(2); }
	return r.data;
}

static void core_set_button(int32_t i, int32_t v) { g_SetButton(i, v); }
static void core_set_axis(int32_t i, int32_t v) { g_SetAxis(i, v); }
static void core_set_rendering(int on) { g_SetRenderingEnabled(on); }
/* A frame, and then whether the machine is still alive: a guest that died
 * answers every call with 0 and would print a dead machine's hashes */
static void core_frame(void)
{
	char why[1024];
	mb_return r;

	g_FrameAdvance(0);
	wbx_get_death(g_host, why, sizeof why, &r);
	if (r.data) {
		fprintf(stderr, "the machine died: %s\n", why[0] ? why : "(no reason given)");
		exit(3);
	}
}
static const uint32_t *core_video(int *w, int *h)
{
	*w = g_GetVideoWidth();
	*h = g_GetVideoHeight();
	return (const uint32_t *)g_GetVideoBgra();
}
static const int16_t *core_audio(int *n)
{
	*n = g_GetAudioSampleCount();
	return (const int16_t *)g_GetAudio();
}
static int core_input_was_read(void) { return g_InputWasRead(); }
static int core_domain_count(void) { return g_GetMemoryDomainCount(); }
static const char *core_domain_name(int i) { return (const char *)g_GetMemoryDomainName(i); }
static const uint8_t *core_domain_ptr(int i) { return (const uint8_t *)g_GetMemoryDomainPtr(i); }
static int64_t core_domain_size(int i) { return g_GetMemoryDomainSize(i); }
static uint64_t core_board_clock(void) { return g_OdinBoardClock(); }
static int32_t core_savedata_count(void) { return g_GetSaveDataFileCount(); }
static const char *core_savedata_name(int32_t i) { return (const char *)g_GetSaveDataFileName(i); }
static int64_t core_savedata_size(int32_t i) { return g_GetSaveDataFileSize(i); }
static const uint8_t *core_savedata_buffer(int32_t i) { return (const uint8_t *)g_GetSaveDataFileBuffer(i); }

static void save_to(const char *path)
{
	mb_return r;
	FILE *f = fopen(path, "wb");
	freader w = { f };

	if (!f) { perror(path); exit(1); }
	g_StateSaving();
	wbx_save_state(g_host, file_write, (uintptr_t)&w, &r);
	fclose(f);
	if (r.error_message[0]) { fprintf(stderr, "save_state: %s\n", r.error_message); exit(1); }
}

static void core_pre_frame(long frame)
{
	(void)frame;
	if (!g_rerecord)
		return;
	mb_return r;
	g_state.len = 0;
	g_StateSaving();
	wbx_save_state(g_host, mem_write, (uintptr_t)&g_state, &r);
	if (r.error_message[0]) { fprintf(stderr, "save_state: %s\n", r.error_message); exit(1); }
	g_state.pos = 0;
	wbx_load_state(g_host, mem_read, (uintptr_t)&g_state, &r);
	if (r.error_message[0]) { fprintf(stderr, "load_state: %s\n", r.error_message); exit(1); }
	g_StateLoaded();
}

static void core_post_frame(long frame)
{
	for (int i = 0; i < g_nsaves; i++)
		if (g_saves[i].frame == frame)
			save_to(g_saves[i].path);
}

int main(int argc, char **argv)
{
	if (argc < 3) {
		fprintf(stderr, "usage: run-wbx <core.wbx> <workdir> [options]\n");
		return 2;
	}
	const char *wbx_path = argv[1];
	const char *workdir = argv[2];
	const char *load = NULL;
	struct gate_opts o;

	if (!gate_parse_opts(argc, argv, 3, &o))
		return 2;
	for (int i = 3; i < argc; i++) {
		if (!strcmp(argv[i], "--rerecord"))
			g_rerecord = 1;
		else if (!strcmp(argv[i], "--load") && i + 1 < argc)
			load = argv[++i];
		else if (!strcmp(argv[i], "--first") && i + 1 < argc)
			o.first = atol(argv[++i]);
		else if (!strcmp(argv[i], "--save") && i + 1 < argc && g_nsaves < MAX_SAVES) {
			char *colon = strchr(argv[++i], ':');
			if (!colon) return 2;
			g_saves[g_nsaves].frame = atol(argv[i]);
			g_saves[g_nsaves].path = colon + 1;
			g_nsaves++;
		}
	}

	FILE *wf = fopen(wbx_path, "rb");
	if (!wf) { perror(wbx_path); return 1; }
	/* waterbox.config's memoryLayoutMiB: sbrk, sealed, invisible, plain,
	 * mmap. musl sends every large allocation to mmap: the board's
	 * memories, the game's ROMs (up to 290 MB) and the recompilers' code
	 * (80 MB). */
	mb_memory_layout_template layout = { 64u << 20, 16u << 20, 16u << 20, 16u << 20, 3072u << 20 };
	freader fr = { wf };
	mb_return r;
	wbx_create_host(&layout, "core.wbx", file_read, (uintptr_t)&fr, &r);
	fclose(wf);
	if (r.error_message[0]) { fprintf(stderr, "create: %s\n", r.error_message); return 1; }
	g_host = (mb_host *)r.data;

	DIR *d = opendir(workdir);
	if (!d) { perror(workdir); return 1; }
	struct dirent *de;
	while ((de = readdir(d)) != NULL) {
		char path[4096];
		struct stat st;
		snprintf(path, sizeof path, "%s/%s", workdir, de->d_name);
		if (stat(path, &st) != 0 || !S_ISREG(st.st_mode))
			continue;
		FILE *f = fopen(path, "rb");
		if (!f) { perror(path); return 1; }
		freader rd = { f };
		wbx_mount_file(g_host, de->d_name, file_read, (uintptr_t)&rd, false, &r);
		fclose(f);
		if (r.error_message[0]) { fprintf(stderr, "mount %s: %s\n", de->d_name, r.error_message); return 1; }
	}
	closedir(d);

	wbx_activate_host(g_host, &r);
	g_Init = (intfn)proc("Init");
	g_GetLoadError = (ptrfn)proc("GetLoadError");
	g_SetButton = (setfn)proc("SetButton");
	g_SetAxis = (setfn)proc("SetAxis");
	g_FrameAdvance = (framefn)proc("FrameAdvance");
	g_SetRenderingEnabled = (voidfn_i)proc("SetRenderingEnabled");
	g_GetVideoBgra = (ptrfn)proc("GetVideoBgra");
	g_GetVideoWidth = (intfn)proc("GetVideoWidth");
	g_GetVideoHeight = (intfn)proc("GetVideoHeight");
	g_GetAudio = (ptrfn)proc("GetAudio");
	g_GetAudioSampleCount = (intfn)proc("GetAudioSampleCount");
	g_InputWasRead = (intfn)proc("InputWasRead");
	g_GetMemoryDomainCount = (intfn)proc("GetMemoryDomainCount");
	g_GetMemoryDomainPtr = (ptrfn_i)proc("GetMemoryDomainPtr");
	g_GetMemoryDomainName = (ptrfn_i)proc("GetMemoryDomainName");
	g_GetMemoryDomainSize = (i64fn_i)proc("GetMemoryDomainSize");
	g_StateSaving = (voidfn)proc("StateSaving");
	g_StateLoaded = (voidfn)proc("StateLoaded");
	g_OdinBoardClock = (u64fn)proc("OdinBoardClock");
	g_GetSaveDataFileCount = (i32fn)proc("GetSaveDataFileCount");
	g_GetSaveDataFileName = (ptrfn_i32)proc("GetSaveDataFileName");
	g_GetSaveDataFileSize = (i64fn_i32)proc("GetSaveDataFileSize");
	g_GetSaveDataFileBuffer = (ptrfn_i32)proc("GetSaveDataFileBuffer");

	/* Init runs before the seal: the loaded machine is the sealed baseline */
	if (g_Init() != 1) {
		fprintf(stderr, "Init failed: %s\n", (const char *)g_GetLoadError());
		return 1;
	}
	wbx_deactivate_host(g_host, &r);
	wbx_seal(g_host, &r);
	if (r.error_message[0]) { fprintf(stderr, "seal: %s\n", r.error_message); return 1; }
	wbx_activate_host(g_host, &r);

	if (load) {
		FILE *f = fopen(load, "rb");
		freader rd = { f };
		if (!f) { perror(load); return 1; }
		wbx_load_state(g_host, file_read, (uintptr_t)&rd, &r);
		fclose(f);
		if (r.error_message[0]) { fprintf(stderr, "load_state: %s\n", r.error_message); return 1; }
		g_StateLoaded();
	}

	struct gate_core c = {
		.set_button = core_set_button,
		.set_axis = core_set_axis,
		.frame = core_frame,
		.video = core_video,
		.audio = core_audio,
		.input_was_read = core_input_was_read,
		.domain_count = core_domain_count,
		.domain_name = core_domain_name,
		.domain_ptr = core_domain_ptr,
		.domain_size = core_domain_size,
		.board_clock = core_board_clock,
		.set_rendering = core_set_rendering,
		.savedata_count = core_savedata_count,
		.savedata_name = core_savedata_name,
		.savedata_size = core_savedata_size,
		.savedata_buffer = core_savedata_buffer,
		.pre_frame = core_pre_frame,
		.post_frame = core_post_frame,
	};
	const int ret = gate_run(&c, &o);

	wbx_deactivate_host(g_host, &r);
	wbx_destroy_host(g_host, &r);
	free(g_state.b);
	return ret;
}
