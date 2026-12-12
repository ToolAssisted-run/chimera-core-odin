/*
 * odin-core.cpp: Odin's Sega Hikaru behind the guest ABI miniBox runs a
 * core through (Init, FrameAdvance, GetVideoBgra...). The same file is
 * built into core.wbx and, with waterbox/native-shim in front of miniBox's
 * headers, into the native run-native that the test script compares it
 * with.
 *
 * The machine: Odin's board (machine/boards/hikaru), a frame of it at
 * each FrameAdvance. Its controls are the cabinet's wiring as the JVS
 * I/O board reads it: two players' switches, the coins, TEST; and eight
 * axes named for what a game's analog control is (a stick, a sight, a
 * wheel, a lever, a pedal), which the game's entry in Odin's list puts on
 * the board's analog channels (analog_routes below). The picture: Odin's
 * OpenGL renderer, on the GPU outside the sandbox (the GPU bridge); it
 * reads the board's memories and never writes them, so the machine is the
 * same whether it draws or not (the test script's "renderer" test).
 *
 * Content: the game's MAME set in the slot "romset" (pharrier.zip...), and
 * the shared sets as firmware, mounted under their names: hikaru.zip,
 * mie.zip, and jvs13551.zip when the I/O board runs its own program.
 *
 * Released under the GNU GPL, version 3 or later (see LICENSE).
 */

#include <GL/glew.h>

#include <jansson.h>

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <emulibc.h>
#include <waterbox_settings.h>
#include <waterbox_slots.h>
/* The core's windows in Chimera's Emulator menu: miniBox's ready-made
 * Export Save Data, built on the save data exports below (Chimera issue
 * 610: Chimera has no tool of its own for a core) */
#define WBX_WINDOWS_IMPLEMENTATION
#include <waterbox_windows.h>

#include "odin/host/app/games.hpp"
#include "odin/host/app/rom_files.hpp"
#include "odin/host/app/user_files.hpp"
#include "odin/host/gfx/host_graphics.hpp"
#include "odin/host/renderer/hikaru/renderer.hpp"
#include "odin/machine/boards/hikaru/hikaru.hpp"
#include "odin/machine/boards/hikaru/hikaru_host.hpp"
#include "odin/machine/chips/aica/aica.hpp"
#include "odin/machine/chips/von4_card.hpp"

#include "gl-bridge.h"	/* miniBox source/gl: the GPU bridge's contract */
#include "odin-card.h"
#include "odin-core.h"

extern "C" const char chimera_odin_games_json[];

using namespace odin;

/* A text of the package's language tables, its arguments after this byte
 * (Chimera's docs/translations.md) */
#define TEXT_ARG "\x1f"

namespace {

/* ---- the wire: waterbox.config's buttons and axes, in this order ------ */

/* Each player's switches, in the order of the declaration, with their bit
 * in the player's word of CabinetInputs (hikaru_host.hpp: high byte START,
 * SERVICE, UP, DOWN, LEFT, RIGHT, PUSH1, PUSH2; low byte PUSH3 on) */
constexpr uint16_t PLAYER_BITS[ODIN_PLAYER_BUTTONS] = {
	0x8000, 0x4000, 0x2000, 0x1000, 0x0800, 0x0400, 0x0200, 0x0100, 0x0080, 0x0040, 0x0020, 0x0010,
};

/* ---- the card the renderer draws with ------------------------------------ */

/* Only its drawing is asked for: the rest of HostGraphics is the desktop's
 * window, bezels and menu */
class CoreGraphics : public HostGraphics {
public:
	const std::string &name() const override { return m_name; }
	bool vulkan() const override { return false; }
	const char *api() const override { return "OpenGL"; }
	void take_thread() override {}
	void leave_thread() override {}
	void clear_window(unsigned, unsigned) override {}
	void show_window() override {}
	bool set_waits(bool) override { return false; }
	void read(HostPicture, unsigned, unsigned, uint8_t *) override {}
	HostImage make_image(const SDL_Surface &, bool) override { return {}; }
	void forget_image(HostImage) override {}
	void draw_bezel(HostImage, unsigned, unsigned) override {}
	void draw_blurred_sides(HostPicture, PictureRect, unsigned, unsigned) override {}
	void draw_white_border(PictureRect, unsigned, unsigned, unsigned) override {}
	void blur_background(HostPicture) override {}
	void blur_window(unsigned, unsigned) override {}
	void draw_background(unsigned, unsigned, unsigned, unsigned, float) override {}
	void start_ui() override {}
	void draw_ui(ImDrawData *, unsigned, unsigned, const char *) override {}
	void stop_ui() override {}
	uint64_t ui_image(HostImage) const override { return 0; }
	void ui_blocks(ImDrawList *, bool) const override {}
	void ui_levels(ImDrawList *, bool) const override {}
	std::unique_ptr<Drawing> make_drawing() override { return Drawing::make_gl(); }

private:
	std::string m_name = "chimera";
};

/* What the board tells its screen, passed to the renderer when there is
 * one. The board's own states are not used: miniBox's are the machine's
 * memory, and the pictures the renderer keeps travel beside them
 * (StateSaving). */
class Screen : public HikaruScreen {
public:
	Renderer *renderer = nullptr;

	void list_launched() override
	{
		if (renderer)
			renderer->launch();
	}
	void before_texture_write(unsigned bank, uint32_t x, uint32_t y, uint32_t w, uint32_t h) override
	{
		if (renderer)
			renderer->invalidate_textures(bank, x, y, w, h);
	}
	void before_memory_changes() override {}
	void memory_changed() override
	{
		if (renderer)
			renderer->invalidate_textures(-1);
	}
	bool save_pictures(StateFile &) override { return false; }
	bool load_pictures(StateFile &) override { return false; }
};

/* The controls, held for the whole frame: the same at every read. A coin
 * is a press that began this frame, told once. */
class Panel : public HikaruPanel {
public:
	CabinetInputs now{};
	bool coin_due[2] = { false, false };
	unsigned polls = 0;
	void (*poll_callback)() = nullptr;

	void read_inputs(CabinetInputs &inputs) override
	{
		polls++;
		inputs = now;
		for (unsigned i = 0; i < 2; i++) {
			inputs.jvs_coin[i] = coin_due[i] ? 1 : 0;
			coin_due[i] = false;
		}
		if (poll_callback)
			poll_callback();
	}
};

/* ---- the core's state ---------------------------------------------------- */

/* Everything below is in the machine's memory, so a state carries it,
 * except what is marked ECL_INVISIBLE. */
char g_load_error[512];
GameList *g_games;
Game *g_game;
Hikaru *g_board;
Screen g_screen;
Panel g_panel;
CoreGraphics *g_graphics;
Renderer *g_renderer;
unsigned g_scale = 1;

int32_t g_buttons[ODIN_BUTTONS];
int32_t g_axes[ODIN_AXES];
/* Which axis drives each analog channel of the I/O board, and which way
 * (analog_routes); a channel no control of the game takes rests at 8000 */
struct AnalogRoute {
	uint8_t axis = ODIN_AXIS_NONE;
	bool over = false;	/* the channel's low end is the axis's high end */
};
AnalogRoute g_routes[8];
bool g_coin_was[2];
bool g_card_was;
std::vector<JvsSwitch> g_grounded;

/* The picture handed to the frontend, BGRA, top line first */
std::vector<uint32_t> g_video;
int g_video_w = 640, g_video_h = 480;
bool g_draw = true;
bool g_picture_fresh;	/* g_video holds the picture of the last frame run */

std::vector<int16_t> g_audio;
int g_audio_pairs;

/* The GPU bridge, offered before Init (SetGpuBridge): the host's, the same
 * in every session, so not in a state */
ECL_INVISIBLE chimera_gl_bridge_fn g_bridge;
/* The context the renderer's objects were made on (chimera_gl_context_id).
 * It is in no state (ECL_INVISIBLE): Chimera gives the core a new context,
 * with a new id, after every load, so a state holding the id was different
 * after each load of the same state, and Chimera's turbo states check,
 * which compares states stored after two loads, could not pass (Chimera's
 * owner, 2026-12-11). Out of the state, after a load it still holds the id
 * from before the load, which is never the new one, and in a fresh process
 * the id Init's renderer was made on: check_context makes the renderer
 * again either way. */
ECL_INVISIBLE uint64_t g_gl_context;
/* The pictures the renderer keeps from one frame to the next, copied out of
 * the card when a state is taken (StateSaving) and put back when the
 * renderer is made again after a load */
std::vector<uint8_t> g_kept_pictures;
Renderer::Counters g_kept_counters;
bool g_kept_valid;

/* The input poll callback (SetInputPollCallback): the frontend's, the same
 * in every session */
ECL_INVISIBLE uint64_t g_poll_fn;

void
call_poll_callback()
{
	if (g_poll_fn)
		reinterpret_cast<uintptr_t (*)(uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t)>(g_poll_fn)(
			0, 0, 0, 0, 0, 0);
}

void
fail(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

void
fail(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	std::vsnprintf(g_load_error, sizeof(g_load_error), fmt, ap);
	va_end(ap);
	std::fprintf(stderr, "odin: %s\n", g_load_error);
}

std::string
setting_text(const char *key, const char *fallback)
{
	char value[128];

	return wbx_setting_str(key, value, sizeof(value)) >= 0 ? std::string(value) : std::string(fallback);
}

/* The bridge's context has no framebuffer of its own (the frontend makes
 * it with no surface), and Odin's renderer binds framebuffer 0 between its
 * own, as it would a window's, and now and then draws or clears there. So
 * 0 stands for a framebuffer of the core's, the size of the board's screen:
 * glad's glBindFramebuffer is wrapped to bind it in place of 0. */
PFNGLBINDFRAMEBUFFERPROC g_bind_framebuffer;
GLuint g_default_fbo;

void GLAD_API_PTR
bind_framebuffer(GLenum target, GLuint framebuffer)
{
	g_bind_framebuffer(target, framebuffer ? framebuffer : g_default_fbo);
}

void
make_default_framebuffer()
{
	GLuint colour = 0, depth = 0;

	if (glad_glBindFramebuffer != bind_framebuffer) {
		g_bind_framebuffer = glad_glBindFramebuffer;
		glad_glBindFramebuffer = bind_framebuffer;
	}
	glGenFramebuffers(1, &g_default_fbo);
	glGenRenderbuffers(1, &colour);
	glGenRenderbuffers(1, &depth);
	glBindRenderbuffer(GL_RENDERBUFFER, colour);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, 640, 480);
	glBindRenderbuffer(GL_RENDERBUFFER, depth);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, 640, 480);
	glBindRenderbuffer(GL_RENDERBUFFER, 0);
	g_bind_framebuffer(GL_FRAMEBUFFER, g_default_fbo);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, colour);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);
	g_bind_framebuffer(GL_FRAMEBUFFER, g_default_fbo);
}

/* The renderer, made on the context the bridge has now; the pictures it
 * keeps put back from the last state when there are some */
void
make_renderer()
{
	Renderer::Memory memory;
	Renderer::Options looks{};

	looks.log_frame = 0;
	looks.list_dump = -1;
	memory.fb = g_board->framebuffer_ram();
	memory.fb_writes = &g_board->framebuffer_writes();
	memory.texram[0] = g_board->texture_ram(0);
	memory.texram[1] = g_board->texture_ram(1);
	g_renderer = new Renderer(*g_graphics, memory, looks);
	g_renderer->set_gpu(&g_board->gpu());
	g_renderer->set_scale(g_scale);
	g_screen.renderer = g_renderer;
	g_gl_context = chimera_gl_context_id();
	if (g_kept_valid)
		g_renderer->load(g_kept_pictures, g_kept_counters);
}

/* A load gave the renderer another context (chimera_gl_context_id moved):
 * its objects are gone with the old one. The renderer is made again, its
 * textures decoded again from the texture RAM, its kept pictures from the
 * state. The old one goes first, deleting its objects' names before the
 * new context hands out any (Chimera's docs/gpu-bridge.md: a stale delete
 * after that would delete a new object given the same name). */
void
check_context()
{
	if (!g_renderer)
		return;
	const uint64_t now = chimera_gl_context_id();

	if (now == 0 || now == g_gl_context)
		return;
	g_screen.renderer = nullptr;
	delete g_renderer;
	g_renderer = nullptr;
	make_default_framebuffer();
	make_renderer();
}

bool
start_renderer()
{
	if (!g_bridge) {
		std::fprintf(stderr, "odin: no GPU was offered: the machine runs and draws nothing\n");
		return false;
	}
	if (!chimera_gl_install(g_bridge)) {
		std::fprintf(stderr, "odin: the host's OpenGL entry points are older than this core: nothing is drawn\n");
		return false;
	}
	/* glad's pointers to the bridge's wrappers, and the version and the
	 * extensions read through them */
	if (!glew_shim_load(reinterpret_cast<GLADloadfunc>(chimera_gl_lookup))) {
		std::fprintf(stderr, "odin: OpenGL could not be loaded through the bridge: nothing is drawn\n");
		return false;
	}
	const char *const version = reinterpret_cast<const char *>(glGetString(GL_VERSION));
	int major = 0, minor = 0;

	if (!version || std::sscanf(version, "%d.%d", &major, &minor) != 2 || major * 10 + minor < 41) {
		std::fprintf(stderr, "odin: OpenGL %s: the renderer needs 4.1 or later; nothing is drawn\n",
		             version ? version : "(none)");
		return false;
	}
	std::fprintf(stderr, "odin: OpenGL %s (%s), on the GPU outside the sandbox\n", version,
	             reinterpret_cast<const char *>(glGetString(GL_RENDERER)));
	g_graphics = new CoreGraphics();
	make_default_framebuffer();
	make_renderer();
	return true;
}

/* ---- the analog controls of the game -------------------------------------- */

/* The axes' names, as waterbox.config declares them */
constexpr const char *ODIN_AXIS_NAMES[ODIN_AXES] = {
	"P1 Stick X", "P1 Stick Y", "P1 Stick 2 X", "P1 Stick 2 Y", "P2 Stick X", "P2 Stick Y", "P1 Gas", "P1 Brake",
};

/* The core's axis for an analog control of a game, by what it is (its
 * role in Odin's list) and whose it is: as Odin's own pad bindings take
 * them (host/input/bindings.cpp), a stick's or a sight's x and a wheel on
 * the left stick's x, its y on the left stick's y, a second stick on the
 * right stick, the gas and the brake on the triggers; player 2's on the
 * second pad. */
uint8_t
axis_of(const GameControl &control)
{
	const bool p2 = control.player != 0;

	switch (control.role) {
	case Role::STICK_X:
	case Role::GUN_X:
	case Role::STEER:
		return p2 ? ODIN_AXIS_P2_STICK_X : ODIN_AXIS_STICK_X;
	case Role::STICK_Y:
	case Role::GUN_Y:
		return p2 ? ODIN_AXIS_P2_STICK_Y : ODIN_AXIS_STICK_Y;
	case Role::STICK2_X:
		return p2 ? ODIN_AXIS_NONE : ODIN_AXIS_STICK2_X;
	case Role::STICK2_Y:
		return p2 ? ODIN_AXIS_NONE : ODIN_AXIS_STICK2_Y;
	case Role::ACCEL:
		return p2 ? ODIN_AXIS_NONE : ODIN_AXIS_GAS;
	case Role::BRAKE:
		return p2 ? ODIN_AXIS_NONE : ODIN_AXIS_BRAKE;
	default:
		return ODIN_AXIS_NONE;
	}
}

/* Each analog channel the game's cabinet uses, from its entry in Odin's
 * list (after the cabinet setting changed it): the axis that drives it,
 * and whether it is turned over. A channel's "low" is the way of the
 * control that gives it 0: left or up for a stick is the axis's negative
 * end (Chimera's, and SDL's, y axes are negative upwards), right or down
 * its positive end; a pedal is 0 released. As Odin's ControlPanel::channel
 * does it. Each route is said in the core's log. */
void
analog_routes()
{
	for (AnalogRoute &route : g_routes)
		route = AnalogRoute{};
	for (const GameControl &control : g_game->controls) {
		if (control.type != GameControl::Type::ANALOG || control.analog >= 8)
			continue;
		const uint8_t axis = axis_of(control);

		if (axis == ODIN_AXIS_NONE) {
			std::fprintf(stderr, "odin: %s: %s (channel %u) has no axis of the core; it rests\n",
			             g_game->title.c_str(), control.name.c_str(), control.analog + 1u);
			continue;
		}
		g_routes[control.analog] = { axis, GameControl::turned_over(control.low) };
		std::fprintf(stderr, "odin: %s: %s is %s (channel %u)%s\n", g_game->title.c_str(), ODIN_AXIS_NAMES[axis],
		             control.name.c_str(), control.analog + 1u, g_routes[control.analog].over ? ", turned over" : "");
	}
}

/* A channel's value from its axis: a stick's -32768 to 32767 around 8000,
 * a pedal's 0 to FFFF from 0; the other way when it is turned over */
uint16_t
channel_value(const AnalogRoute &route)
{
	if (route.axis == ODIN_AXIS_NONE)
		return 0x8000;
	const int v = g_axes[route.axis];

	if (route.axis == ODIN_AXIS_GAS || route.axis == ODIN_AXIS_BRAKE) {
		const int word = std::clamp(v, 0, 0xFFFF);
		return static_cast<uint16_t>(route.over ? 0xFFFF - word : word);
	}
	const int toward = std::clamp(v, -32768, 32767);
	return static_cast<uint16_t>(std::clamp(route.over ? 0x8000 - toward : 0x8000 + toward, 0, 0xFFFF));
}

/* The controls of the frame, from the wire */
void
apply_inputs()
{
	CabinetInputs in{};

	in.mainboard_test = g_buttons[ODIN_BTN_BOARD_TEST] ? 1 : 0;
	in.mainboard_service = g_buttons[ODIN_BTN_BOARD_SERVICE] ? 1 : 0;
	in.jvs_system = g_buttons[ODIN_BTN_TEST] ? 0x80 : 0;
	for (unsigned p = 0; p < 2; p++)
		for (unsigned b = 0; b < ODIN_PLAYER_BUTTONS; b++)
			if (g_buttons[ODIN_BTN_P1 + p * ODIN_PLAYER_BUTTONS + b])
				in.jvs_player[p] |= PLAYER_BITS[b];
	for (const JvsSwitch &sw : g_grounded)
		in.jvs_player[sw.player & 1] |= sw.mask;
	for (unsigned c = 0; c < 8; c++)
		in.jvs_analog[c] = channel_value(g_routes[c]);
	for (unsigned slot = 0; slot < 2; slot++) {
		const bool now = g_buttons[ODIN_BTN_COIN1 + slot] != 0;

		if (now && !g_coin_was[slot])
			g_panel.coin_due[slot] = true;
		g_coin_was[slot] = now;
	}
	g_panel.now = in;

	/* The Card button, at the press: the card in or out (odin-card.h) */
	const bool card = g_buttons[ODIN_BTN_CARD] != 0;
	if (card && !g_card_was) {
		if (CardReader *const reader = g_board->card_reader())
			std::fprintf(stderr, "odin: frame %u, Card: %s\n", g_board->frame() + 1, odin_card_press(*reader));
		else
			std::fprintf(stderr, "odin: frame %u, Card: this cabinet has no card reader\n", g_board->frame() + 1);
	}
	g_card_was = card;
}

/* The renderer's picture into g_video, BGRA and top line first */
void
fetch_picture()
{
	if (!g_renderer)
		return;
	const HostPicture picture = g_renderer->frame_picture();

	if (!picture.id || !picture.w || !picture.h)
		return;
	static std::vector<uint8_t> rgba;
	rgba.resize(static_cast<size_t>(picture.w) * picture.h * 4);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, picture.id);
	glReadBuffer(GL_COLOR_ATTACHMENT0);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, static_cast<GLsizei>(picture.w), static_cast<GLsizei>(picture.h), GL_RGBA, GL_UNSIGNED_BYTE,
	             rgba.data());
	glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
	g_video_w = static_cast<int>(picture.w);
	g_video_h = static_cast<int>(picture.h);
	g_video.resize(static_cast<size_t>(picture.w) * picture.h);
	for (unsigned y = 0; y < picture.h; y++) {
		const uint8_t *src = &rgba[static_cast<size_t>(picture.h - 1 - y) * picture.w * 4];
		uint32_t *dst = &g_video[static_cast<size_t>(y) * picture.w];

		for (unsigned x = 0; x < picture.w; x++, src += 4)
			dst[x] = 0xFF000000u | (uint32_t{src[0]} << 16) | (uint32_t{src[1]} << 8) | src[2];
	}
	g_picture_fresh = true;
}

/* ---- what the board keeps without power ------------------------------- */

/* The board's EEPROMs and backup RAM (Hikaru::chimera_kept: main_eeprom,
 * rombd_eeprom, nvram, mie_eeprom) live in the board, in the machine's
 * memory, so a state carries them and a rewind takes them back. They are
 * the core's save data, each a file of its own under its name and ".bin"
 * (Chimera's docs/save-data.md): exported as they are now, and given back
 * in the slot "savedata" before the machine starts. */
std::string
save_name(const char *kept)
{
	return std::string(kept) + ".bin";
}

/* The files of the slot "savedata" into the board, before the power-on;
 * a file it does not keep, or of another size, is refused */
bool
seed_save_data()
{
	const int count = wbx_slot_count("savedata");
	CardReader *const reader = g_board->card_reader();

	/* Virtual-On's card is kept in the machine's memory, not in a file */
	if (reader)
		reader->keep_in_memory();
	for (int i = 0; i < count; i++) {
		char name[512];

		if (!wbx_slot_name("savedata", i, name, sizeof(name)))
			continue;
		if (!std::strcmp(name, "card.bin") && reader) {
			std::FILE *const f = std::fopen(name, "rb");
			std::vector<uint8_t> data(CardReader::CARD_SIZE + 1);
			const size_t n = f ? std::fread(data.data(), 1, data.size(), f) : 0;
			if (f)
				std::fclose(f);
			data.resize(n);
			if (!reader->set_kept(data)) {
				fail("error.card" TEXT_ARG "%zu" TEXT_ARG "%u" TEXT_ARG "%u", n, CardReader::CARD_SIZE, CardReader::DATA_SIZE);
				return false;
			}
			/* the player's card, in their hand */
			reader->choose("card");
			std::fprintf(stderr, "odin: save data card.bin: the player's card, in hand\n");
			continue;
		}
		bool known = false;
		for (const auto &[kept, bytes] : g_board->chimera_kept()) {
			if (save_name(kept) != name)
				continue;
			known = true;
			std::FILE *const f = std::fopen(name, "rb");
			std::vector<uint8_t> data(bytes.size() + 1);
			const size_t n = f ? std::fread(data.data(), 1, data.size(), f) : 0;
			if (f)
				std::fclose(f);
			if (n != bytes.size()) {
				fail("error.save_size" TEXT_ARG "%s" TEXT_ARG "%zu" TEXT_ARG "%zu", name, n, bytes.size());
				return false;
			}
			std::memcpy(bytes.data(), data.data(), bytes.size());
			std::fprintf(stderr, "odin: save data %s given to the board\n", name);
		}
		if (!known) {
			std::string names;
			for (const auto &[kept, bytes] : g_board->chimera_kept())
				names += (names.empty() ? "" : ", ") + save_name(kept);
			if (reader)
				names += ", card.bin";
			fail("error.save_name" TEXT_ARG "%s" TEXT_ARG "%s", name, names.c_str());
			return false;
		}
	}
	/* No card given: a new pilot's card made as the game's terminal makes
	 * it (Odin's Von4Card), when the setting cardName names a pilot */
	const std::string pilot = setting_text("cardName", "");
	if (reader && reader->kept().empty() && !pilot.empty()) {
		const Von4Card maker(g_board->program());
		const std::optional<std::array<uint8_t, CardReader::CARD_SIZE>> card = maker.valid() ? maker.make(pilot) : std::nullopt;

		if (!card) {
			fail("error.card_name" TEXT_ARG "%s" TEXT_ARG "%s", pilot.c_str(), maker.valid() ? maker.keys().c_str() : "");
			return false;
		}
		reader->set_kept(*card);
		reader->choose("card");
		std::fprintf(stderr, "odin: a new card for the pilot '%s', in hand\n", pilot.c_str());
	}
	return true;
}

std::vector<std::pair<std::string, std::span<const uint8_t>>> g_save_list;

} /* namespace */

/* ---- the guest ABI -------------------------------------------------------- */

extern "C" {

ECL_EXPORT const char *GetLoadError(void) { return g_load_error; }

ECL_EXPORT void SetGpuBridge(uint64_t addr) { g_bridge = reinterpret_cast<chimera_gl_bridge_fn>(addr); }

ECL_EXPORT void SetInputPollCallback(uint64_t fn) { g_poll_fn = fn; }

ECL_EXPORT int Init(void)
{
	g_load_error[0] = 0;
	g_video.assign(640 * 480, 0xFF000000u);
	g_audio.assign(4096 * 2, 0);
	std::fill(std::begin(g_axes), std::end(g_axes), 0);

	/* The settings that make the machine */
	aica_clock_start = wbx_setting_long("clockStart", 946684800);	/* 2000-01-01 00:00:00 UTC */
	const bool interpret = setting_text("cpu", "recompiler") == "interpreter";
	/* Odin's own switches, read as the board is made */
	setenv("ODIN_SH4_TRANSLATE", interpret ? "0" : "1", 1);
	setenv("ODIN_ARM7_TRANSLATE", interpret ? "0" : "1", 1);
	const std::string renderer = setting_text("renderer", "opengl-hw");
	g_scale = static_cast<unsigned>(std::clamp(wbx_setting_long("renderScale", 1), 1L, 4L));

	/* The game list Odin comes with, read from the binary; its tables
	 * seeded the same in every run */
	json_object_seed(0x4F44494E);
	game_list_text = chimera_odin_games_json;
	g_games = new GameList();
	if (!g_games->load("odin-games.json")) {
		fail("error.game_list");
		return 0;
	}

	/* The game: the MAME set in the slot, known by its name */
	char file[512];
	if (!wbx_slot_first("romset", file, sizeof(file))) {
		fail("error.no_romset");
		return 0;
	}
	std::string name = file;
	if (const size_t dot = name.rfind('.'); dot != std::string::npos)
		name.resize(dot);
	std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	/* The BIOS set itself as the game: the board with no ROM board, its
	 * BOOTROM alone (ERROR 3, and its SYSTEM MENU with TEST): what the
	 * test script runs where no game may be had */
	const bool bios_alone = name == "hikaru";
	if (bios_alone)
		name = "bootrom";
	if (!g_games->has(name) || g_games->machine(name) != "hikaru") {
		std::string known;
		for (const auto &[set, title] : g_games->titles("hikaru"))
			if (set != "bootrom")
				known += (known.empty() ? "" : ", ") + set;
		fail("error.unknown_set" TEXT_ARG "%s" TEXT_ARG "%s", file, known.c_str());
		return 0;
	}
	/* The set's own archive is the slot's file under its own name; the
	 * shared sets are the firmware, mounted under theirs */
	if (!bios_alone && std::string(file) != name + ".zip" && std::string(file) != name + ".7z") {
		fail("error.set_name" TEXT_ARG "%s" TEXT_ARG "%s", file, name.c_str());
		return 0;
	}
	RomFiles files(".", ".");
	std::optional<Game> game = g_games->load_game(files, name);
	if (!game) {
		std::string missing;
		for (const RomFiles::File &f : g_games->missing(files, name))
			missing += (missing.empty() ? "" : ", ") + f.set_of(name) + ".zip: " + f.name;
		fail("error.missing_files" TEXT_ARG "%s", missing.c_str());
		return 0;
	}
	g_game = new Game(std::move(*game));
	/* The I/O board runs its own program when its ROM is there, which is
	 * when the project gave jvs13551.zip (the ioBoard setting) */
	const bool io_program = setting_text("ioBoard", "imitation") == "program";
	if (io_program && g_game->section("io_rom").empty()) {
		fail("error.no_io_rom");
		return 0;
	}
	const std::string cabinet = setting_text("cabinet", "standard");
	if (cabinet != "standard" && !g_game->use_cabinet(cabinet)) {
		fail("error.cabinet" TEXT_ARG "%s" TEXT_ARG "%s", cabinet.c_str(), name.c_str());
		return 0;
	}
	g_grounded = g_game->grounded;
	analog_routes();

	g_board = Hikaru::make(*g_game, false).release();
	if (!g_board) {
		fail("error.board" TEXT_ARG "%s", name.c_str());
		return 0;
	}
	g_panel.poll_callback = call_poll_callback;
	g_board->set_screen(&g_screen);
	g_board->set_panel(&g_panel);
	g_board->keep_in(SaveFolder());
	if (!seed_save_data())
		return 0;
	g_board->reset();

	if (renderer == "opengl-hw")
		start_renderer();
	std::fprintf(stderr, "odin: %s (%s), %s, the RTC from %lld\n", g_game->title.c_str(), name.c_str(),
	             interpret ? "interpreters" : "recompilers", static_cast<long long>(aica_clock_start));
	return 1;
}

ECL_EXPORT void SetButton(int32_t index, int32_t value)
{
	if (index >= 0 && index < ODIN_BUTTONS)
		g_buttons[index] = value;
}

ECL_EXPORT void SetAxis(int32_t index, int32_t value)
{
	if (index >= 0 && index < ODIN_AXES)
		g_axes[index] = value;
}

ECL_EXPORT void SetRenderingEnabled(int on) { g_draw = on != 0; }

ECL_EXPORT void FrameAdvance(uint64_t packed)
{
	if (!g_board)
		return;
	/* The first 64 buttons may come packed in the call; SetButton gives
	 * the rest, and any of them */
	for (int i = 0; i < 64 && i < ODIN_BUTTONS; i++)
		if ((packed >> i) & 1)
			g_buttons[i] = 1;
	check_context();
	apply_inputs();
	g_panel.polls = 0;
	g_picture_fresh = false;
	g_kept_valid = false;

	/* The graphics chip decodes the display lists into a list of meshes
	 * for the renderer, and the renderer starts a new one each frame
	 * (Renderer::begin_frame, take_frame). With no renderer the core does
	 * it, or the meshes of every frame pile up: 3.5 GB in 3300 frames of
	 * Star Wars Racer, and the sandbox's memory ran out. */
	if (g_renderer)
		g_renderer->begin_frame();
	else
		g_board->gpu().antarctic().begin_list();
	g_board->run_frame();
	if (!g_renderer)
		g_board->gpu().antarctic().end_open_mesh();
	if (g_renderer) {
		/* Drawn every frame: the renderer feeds its last 3D buffers back
		 * into the next frame. Only the reading back is skipped. */
		g_renderer->take_frame(g_board->frame(), Renderer::WIDTH, Renderer::HEIGHT);
		g_renderer->set_scale(g_scale);
		g_renderer->set_anisotropy(1);
		g_renderer->draw_frame();
		if (g_draw)
			fetch_picture();
	}

	const std::vector<int16_t> &sound = g_board->sound(false);
	const size_t pairs = std::min(sound.size() / 2, g_audio.size() / 2);
	std::memcpy(g_audio.data(), sound.data(), pairs * 4);
	g_audio_pairs = static_cast<int>(pairs);
	if (packed)
		for (int i = 0; i < 64 && i < ODIN_BUTTONS; i++)
			if ((packed >> i) & 1)
				g_buttons[i] = 0;
}

ECL_EXPORT uint32_t *GetVideoBgra(void)
{
	/* Not between a load and the next frame: the renderer's objects are
	 * then a context's that is gone, and g_video is the picture the state
	 * brought */
	if (g_renderer && !g_picture_fresh && g_draw && chimera_gl_context_id() == g_gl_context)
		fetch_picture();
	return g_video.data();
}
ECL_EXPORT int GetVideoWidth(void) { return g_video_w; }
ECL_EXPORT int GetVideoHeight(void) { return g_video_h; }

ECL_EXPORT int16_t *GetAudio(void) { return g_audio.data(); }
ECL_EXPORT int GetAudioSampleCount(void) { return g_audio_pairs; }

/* A frame is the board's 528 lines of 818 dots, at 25 947 290 dots a
 * second (hikaru.cpp, DOT_CLOCK, and the screen the BOOTROM sets) */
ECL_EXPORT int GetVsyncNumerator(void) { return 25947290; }
ECL_EXPORT int GetVsyncDenominator(void) { return 431904; }

ECL_EXPORT int InputWasRead(void) { return g_panel.polls != 0; }

/* Before a state is taken: the pictures the renderer keeps from one frame
 * to the next live on the card, which no state holds. They are copied into
 * the core's own memory (never the board's, which the game reads) and come
 * back when a load makes the renderer again. */
ECL_EXPORT void StateSaving(void)
{
	if (!g_renderer || chimera_gl_context_id() != g_gl_context)
		return;
	g_kept_pictures.resize(Renderer::PICTURES * Renderer::PICTURE_SIZE);
	g_renderer->save(g_kept_pictures, g_kept_counters);
	g_kept_valid = true;
	/* The picture of the last frame too, if nobody read it (in turbo too:
	 * it is the picture this state shows when it is loaded) */
	if (!g_picture_fresh)
		fetch_picture();
}

ECL_EXPORT void StateLoaded(void)
{
	/* The context is looked at before the next frame (check_context) */
}

/* The memories of the board, by the names of the patch's list */
ECL_EXPORT int GetMemoryDomainCount(void) { return g_board ? 13 : 0; }
ECL_EXPORT const char *GetMemoryDomainName(int which)
{
	return which >= 0 && which < 13 ? Hikaru::chimera_memory_names[which] : nullptr;
}
ECL_EXPORT uint8_t *GetMemoryDomainPtr(int which)
{
	return g_board && which >= 0 && which < 13 ? g_board->chimera_memories()[which].data() : nullptr;
}
ECL_EXPORT int64_t GetMemoryDomainSize(int which)
{
	return g_board && which >= 0 && which < 13 ? static_cast<int64_t>(g_board->chimera_memories()[which].size()) : 0;
}
ECL_EXPORT int GetMemoryDomainWritable(int which) { return which >= 0 && which < 13 ? 1 : 0; }

/* The save data: the board's EEPROMs and backup RAM as they are now */
ECL_EXPORT int32_t GetSaveDataFileCount(void)
{
	g_save_list.clear();
	if (g_board)
		for (const auto &[kept, bytes] : g_board->chimera_kept())
			g_save_list.emplace_back(save_name(kept), bytes);
	/* Virtual-On's card, the player's, once there is one */
	if (g_board && g_board->card_reader() && !g_board->card_reader()->kept().empty())
		g_save_list.emplace_back("card.bin", g_board->card_reader()->kept());
	return static_cast<int32_t>(g_save_list.size());
}
ECL_EXPORT const char *GetSaveDataFileName(int32_t i)
{
	return i >= 0 && i < static_cast<int32_t>(g_save_list.size()) ? g_save_list[i].first.c_str() : nullptr;
}
ECL_EXPORT int64_t GetSaveDataFileSize(int32_t i)
{
	return i >= 0 && i < static_cast<int32_t>(g_save_list.size()) ? static_cast<int64_t>(g_save_list[i].second.size()) : 0;
}
ECL_EXPORT const uint8_t *GetSaveDataFileBuffer(int32_t i)
{
	return i >= 0 && i < static_cast<int32_t>(g_save_list.size()) ? g_save_list[i].second.data() : nullptr;
}

/* For the test script: the board's clock, in SH-4 cycles since the
 * power-on */
ECL_EXPORT uint64_t OdinBoardClock(void) { return g_board ? g_board->chimera_now() : 0; }

} /* extern "C" */
