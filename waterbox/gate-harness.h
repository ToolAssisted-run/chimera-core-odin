/*
 * gate-harness.h: the half run-native.c and run-wbx.c share. One loop over
 * the core's exports, so that the native build and the sandboxed one run
 * the same frames with the same controls and print the same line a frame:
 *
 *   frame <n> t=<board clock> mem=<hash> snd=<hash> pic=<hash> polls=<0|1> samples=<n>
 *
 * mem hashes the thirteen memory domains in their order, snd the frame's
 * sound, pic the picture (0 when nothing drew it), polls says whether the
 * frame read the controls.
 *
 * Options (after the driver's own):
 *   --frames <n>       how many frames
 *   --seed <n>         the controls: a pattern from this seed (0: none)
 *   --test <a>:<b>     TEST of the I/O board held from frame a to frame b
 *   --press <f>:<n>:<i> button i held for n frames from frame f (repeatable)
 *   --axis <f>:<n>:<i>:<v> axis i held at v for n frames from frame f (repeatable)
 *   --no-draw          SetRenderingEnabled(0) for the whole run
 *   --play <f>         the pattern of --seed only from frame f on, with no TEST
 *                      and no SERVICE in it: a game played, not its menus
 *   --dump-domain <name> <file>  that memory domain after the last frame
 *   --savedata-out <dir>  every save data file after the last frame
 *
 * Released under the GNU GPL, version 3 or later (see LICENSE).
 */
#ifndef ODIN_GATE_HARNESS_H
#define ODIN_GATE_HARNESS_H

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "odin-core.h"

struct gate_core {
	void (*set_button)(int32_t index, int32_t value);
	void (*set_axis)(int32_t index, int32_t value);
	void (*frame)(void);
	const uint32_t *(*video)(int *w, int *h);
	const int16_t *(*audio)(int *n);
	int (*input_was_read)(void);
	int (*domain_count)(void);
	const char *(*domain_name)(int i);
	const uint8_t *(*domain_ptr)(int i);
	int64_t (*domain_size)(int i);
	uint64_t (*board_clock)(void);
	void (*set_rendering)(int on);
	int32_t (*savedata_count)(void);
	const char *(*savedata_name)(int32_t i);
	int64_t (*savedata_size)(int32_t i);
	const uint8_t *(*savedata_buffer)(int32_t i);
	/* before each frame (the driver's states); may be NULL */
	void (*pre_frame)(long frame);
	/* after each frame's line (the driver's states); may be NULL */
	void (*post_frame)(long frame);
};

#define GATE_MAX_PRESSES 32

struct gate_opts {
	long frames;
	uint64_t seed;
	long test_from, test_to;
	int no_draw;
	long first;	/* the number of the first frame, after a state loaded */
	long play;	/* --play: the pattern from this frame, without TEST and SERVICE */
	struct { long first, count; int index; } press[GATE_MAX_PRESSES];
	int presses;
	struct { long first, count; int index; int32_t value; } axis[GATE_MAX_PRESSES];
	int axis_holds;
	const char *dump_domain, *dump_path;
	const char *savedata_dir;
};

/* The same 64-bit hash as run-reference.cpp's, fast enough for 100 MB a
 * frame */
static uint64_t gate_hash(const uint8_t *p, size_t n, uint64_t h)
{
	size_t i = 0;

	for (; i + 8 <= n; i += 8) {
		uint64_t w;

		memcpy(&w, p + i, 8);
		h = (h ^ w) * 0x100000001B3ull;
		h ^= h >> 29;
	}
	for (; i < n; i++)
		h = (h ^ p[i]) * 0x100000001B3ull;
	return h ^ (h >> 32);
}

/* Takes the options it knows from argv[start..]; the rest are the
 * driver's. 0 on a bad one. */
static int gate_parse_opts(int argc, char **argv, int start, struct gate_opts *o)
{
	memset(o, 0, sizeof *o);
	o->frames = 600;
	for (int i = start; i < argc; i++) {
		const char *a = argv[i];
		if (!strcmp(a, "--frames") && i + 1 < argc)
			o->frames = atol(argv[++i]);
		else if (!strcmp(a, "--play") && i + 1 < argc)
			o->play = atol(argv[++i]);
		else if (!strcmp(a, "--seed") && i + 1 < argc)
			o->seed = strtoull(argv[++i], NULL, 10);
		else if (!strcmp(a, "--test") && i + 1 < argc) {
			if (sscanf(argv[++i], "%ld:%ld", &o->test_from, &o->test_to) != 2)
				return 0;
		} else if (!strcmp(a, "--press") && i + 1 < argc) {
			if (o->presses >= GATE_MAX_PRESSES)
				return 0;
			if (sscanf(argv[++i], "%ld:%ld:%d", &o->press[o->presses].first, &o->press[o->presses].count,
			           &o->press[o->presses].index) != 3)
				return 0;
			o->presses++;
		} else if (!strcmp(a, "--axis") && i + 1 < argc) {
			if (o->axis_holds >= GATE_MAX_PRESSES)
				return 0;
			if (sscanf(argv[++i], "%ld:%ld:%d:%" SCNd32, &o->axis[o->axis_holds].first, &o->axis[o->axis_holds].count,
			           &o->axis[o->axis_holds].index, &o->axis[o->axis_holds].value) != 4)
				return 0;
			o->axis_holds++;
		} else if (!strcmp(a, "--no-draw"))
			o->no_draw = 1;
		else if (!strcmp(a, "--savedata-out") && i + 1 < argc)
			o->savedata_dir = argv[++i];
		else if (!strcmp(a, "--dump-domain") && i + 2 < argc) {
			o->dump_domain = argv[++i];
			o->dump_path = argv[++i];
		}
	}
	return 1;
}

/* The controls of frame n: a function of the seed and the frame alone, so
 * a run started from a state presses what the run that saved it pressed.
 * Changes every 7 frames; SERVICE of player 1 now and then and TEST more
 * rarely, which walk the BOOTROM's SYSTEM MENU; a coin every 241 frames. */
static void gate_controls(const struct gate_core *c, const struct gate_opts *o, long n)
{
	int32_t buttons[ODIN_BUTTONS];
	int32_t axes[ODIN_AXES];

	memset(buttons, 0, sizeof buttons);
	for (int a = 0; a < ODIN_AXES; a++)
		axes[a] = 0;
	if (o->seed && n >= o->play) {
		uint64_t s = o->seed * 0x9E3779B97F4A7C15ull + (uint64_t)(n / 7) * 0xBF58476D1CE4E5B9ull;
#define GATE_NEXT() (s = s * 6364136223846793005ull + 1442695040888963407ull, (uint32_t)(s >> 33))
		(void)GATE_NEXT();
		const uint32_t r = GATE_NEXT();
		for (int p = 0; p < 2; p++) {
			const uint32_t bits = GATE_NEXT();
			for (int b = 0; b < ODIN_PLAYER_BUTTONS; b++)
				buttons[ODIN_BTN_P1 + p * ODIN_PLAYER_BUTTONS + b] = (bits >> b) & 1;
			/* SERVICE: player 1 a quarter of the time, player 2 never */
			buttons[ODIN_BTN_P1 + p * ODIN_PLAYER_BUTTONS + 1] = p == 0 && (r & 3) == 0 && !o->play;
		}
		buttons[ODIN_BTN_TEST] = (r & 0x1C) == 0 && !o->play;
		for (int a = 0; a < ODIN_AXES; a++)
			axes[a] = (int32_t)(GATE_NEXT() & 0xFFFF) - 32768;
#undef GATE_NEXT
		buttons[ODIN_BTN_COIN1] = n % 241 == 120;
	}
	if (o->test_to && n >= o->test_from && n <= o->test_to)
		buttons[ODIN_BTN_TEST] = 1;
	for (int i = 0; i < o->presses; i++)
		if (n >= o->press[i].first && n < o->press[i].first + o->press[i].count && o->press[i].index >= 0 &&
		    o->press[i].index < ODIN_BUTTONS)
			buttons[o->press[i].index] = 1;
	for (int i = 0; i < o->axis_holds; i++)
		if (n >= o->axis[i].first && n < o->axis[i].first + o->axis[i].count && o->axis[i].index >= 0 &&
		    o->axis[i].index < ODIN_AXES)
			axes[o->axis[i].index] = o->axis[i].value;
	for (int b = 0; b < ODIN_BUTTONS; b++)
		c->set_button(b, buttons[b]);
	for (int a = 0; a < ODIN_AXES; a++)
		c->set_axis(a, axes[a]);
}

static int gate_run(const struct gate_core *c, const struct gate_opts *o)
{
	if (o->no_draw && c->set_rendering)
		c->set_rendering(0);
	for (long n = o->first + 1; n <= o->first + o->frames; n++) {
		if (c->pre_frame)
			c->pre_frame(n);
		gate_controls(c, o, n);
		c->frame();

		uint64_t mem = 0x9E3779B97F4A7C15ull;
		const int domains = c->domain_count();
		for (int d = 0; d < domains; d++)
			mem = gate_hash(c->domain_ptr(d), (size_t)c->domain_size(d), mem);
		int pairs = 0;
		const int16_t *sound = c->audio(&pairs);
		const uint64_t snd = gate_hash((const uint8_t *)sound, (size_t)pairs * 4, 0x9E3779B97F4A7C15ull);
		uint64_t pic = 0;
		if (!o->no_draw) {
			int w = 0, h = 0;
			const uint32_t *video = c->video(&w, &h);
			pic = gate_hash((const uint8_t *)video, (size_t)w * h * 4, 0x9E3779B97F4A7C15ull);
		}
		printf("frame %ld t=%" PRIu64 " mem=%016" PRIx64 " snd=%016" PRIx64 " pic=%016" PRIx64 " polls=%d samples=%d\n",
		       n, c->board_clock(), mem, snd, pic, c->input_was_read() ? 1 : 0, pairs);
		fflush(stdout);
		if (c->post_frame)
			c->post_frame(n);
	}
	if (o->savedata_dir) {
		const int32_t n = c->savedata_count();
		for (int32_t i = 0; i < n; i++) {
			char path[4096];
			snprintf(path, sizeof path, "%s/%s", o->savedata_dir, c->savedata_name(i));
			FILE *f = fopen(path, "wb");
			const size_t size = (size_t)c->savedata_size(i);
			if (!f || fwrite(c->savedata_buffer(i), 1, size, f) != size) {
				fprintf(stderr, "could not write %s\n", path);
				return 1;
			}
			fclose(f);
		}
	}
	if (o->dump_domain) {
		for (int d = 0; d < c->domain_count(); d++) {
			if (strcmp(c->domain_name(d), o->dump_domain) != 0)
				continue;
			FILE *f = fopen(o->dump_path, "wb");
			if (!f || fwrite(c->domain_ptr(d), 1, (size_t)c->domain_size(d), f) != (size_t)c->domain_size(d)) {
				fprintf(stderr, "could not write %s\n", o->dump_path);
				return 1;
			}
			fclose(f);
			return 0;
		}
		fprintf(stderr, "no memory domain '%s'\n", o->dump_domain);
		return 1;
	}
	return 0;
}

#endif
