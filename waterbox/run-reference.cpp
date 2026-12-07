/*
 * run-reference: Odin's own Hikaru board and its
 * OpenGL renderer, driven a frame at a time as the core drives them, with
 * no window, no sound device and no sandbox. It prints one line a frame:
 *
 *   frame <n> t=<board clock> mem=<hash> snd=<hash> pic=<hash> polls=<n>
 *
 * t is the board's clock in SH-4 cycles since the power-on; mem a hash of
 * every memory a state carries; snd of the frame's sound; pic of the
 * picture the renderer drew (0 without one); polls how many times the
 * board read the controls in the frame.
 *
 *   run-reference --roms <dir> [--bios <dir>] --game <set> --frames <n>
 *              [--render] [--seed <n>] [--save <frame>:<file>]...
 *              [--load <file>] [--rerecord] [--ppm <frame>:<file>]...
 *              [--clock-start <unix seconds>] [--state-hash <frame>]...
 *              [--test <from>:<to>]
 *
 * --render     draws with Odin's OpenGL renderer on an EGL context with no
 *              surface (Mesa's llvmpipe in a container without a card)
 * --seed       the controls: a pseudo-random pattern from this seed (0, the
 *              default: nothing pressed)
 * --save       a state of the board after that frame
 * --load       starts from a state (the frame count goes on from it)
 * --rerecord   saves and loads a state before every frame
 * --test       TEST of the I/O board held from frame a to frame b (a:b)
 * --press      a control held: <frame>:<count>:<control> (coin1, coin2, test,
 *              1start, 1service, 1up, 1down, 1left, 1right, 1push1 to 1push6,
 *              and the same with 2)
 * --axis       an analog channel held: <frame>:<count>:<channel>:<0 to 65535>
 * --play       the pattern of --seed from that frame on, without TEST and
 *              SERVICE (a game played, not its menus)
 * --card       the player's card in hand at the start (Virtual-On), or
 * --new-card   a new pilot's card of that name, as the game's terminal makes it;
 * --card-out   the card kept at the end, to a file; --press <f>:1:card is
 *              the Card button (odin-card.h)
 * --ppm        the picture of that frame as a PPM file
 * --state-hash a hash of the whole state (without the renderer's
 *              pictures) after that frame, as a line "state <n> <hash>"
 *
 * ODIN_SH4_TRANSLATE=0 and ODIN_ARM7_TRANSLATE=0 (Odin's own switches) run
 * the interpreters in place of the recompilers.
 *
 * Released under the GNU GPL, version 3 or later (see LICENSE).
 */

#include <GL/glew.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>

#include <jansson.h>

#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <unistd.h>

#include "odin/host/app/games.hpp"
#include "odin/host/app/rom_files.hpp"
#include "odin/host/app/user_files.hpp"
#include "odin/host/gfx/host_graphics.hpp"
#include "odin/host/renderer/hikaru/renderer.hpp"
#include "odin/machine/boards/hikaru/hikaru.hpp"
#include "odin/machine/boards/hikaru/hikaru_host.hpp"
#include "odin/machine/chips/aica/aica.hpp"
#include "odin/machine/core/state_file.hpp"
#include "odin-card.h"
#include "odin/machine/chips/von4_card.hpp"

extern "C" const char chimera_odin_games_json[];

using namespace odin;

namespace {

/* A 64-bit hash, fast enough for 100 MB a frame */
uint64_t
hash_bytes(const uint8_t *p, size_t n, uint64_t h = 0x9E3779B97F4A7C15ull)
{
	size_t i = 0;

	for (; i + 8 <= n; i += 8) {
		uint64_t w;

		std::memcpy(&w, p + i, 8);
		h = (h ^ w) * 0x100000001B3ull;
		h ^= h >> 29;
	}
	for (; i < n; i++)
		h = (h ^ p[i]) * 0x100000001B3ull;
	return h ^ (h >> 32);
}

/* The card the renderer draws with: only its drawing is asked for */
class NativeGraphics : public HostGraphics {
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
	std::string m_name = "native";
};

/* What the board tells its screen, to the renderer when there is one */
class Screen : public HikaruScreen {
public:
	std::unique_ptr<Renderer> renderer;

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
	bool save_pictures(StateFile &state) override
	{
		std::vector<uint8_t> pictures(Renderer::PICTURES * Renderer::PICTURE_SIZE);
		Renderer::Counters counters = {};

		if (renderer)
			renderer->save(pictures, counters);
		for (unsigned i = 0; i < Renderer::PICTURES; i++)
			if (!state.put(&pictures[i * Renderer::PICTURE_SIZE], static_cast<uint32_t>(Renderer::PICTURE_SIZE)))
				return false;
		return state.put(counters.num_lists) && state.put(counters.shown) && state.put(counters.next) &&
		       state.put(counters.launched);
	}
	bool load_pictures(StateFile &state) override
	{
		std::vector<uint8_t> pictures(Renderer::PICTURES * Renderer::PICTURE_SIZE);
		Renderer::Counters counters = {};

		for (unsigned i = 0; i < Renderer::PICTURES; i++)
			if (!state.get(&pictures[i * Renderer::PICTURE_SIZE], static_cast<uint32_t>(Renderer::PICTURE_SIZE)))
				return false;
		if (!state.get(counters.num_lists) || !state.get(counters.shown) || !state.get(counters.next) ||
		    !state.get(counters.launched))
			return false;
		if (renderer)
			renderer->load(pictures, counters);
		return true;
	}
};

/* The controls: held for the whole frame, the same at every read */
class Panel : public HikaruPanel {
public:
	CabinetInputs now{};
	unsigned polls = 0;
	bool coin_due[2] = { false, false };

	void read_inputs(CabinetInputs &inputs) override
	{
		polls++;
		inputs = now;
		for (unsigned i = 0; i < 2; i++) {
			inputs.jvs_coin[i] = coin_due[i] ? 1 : 0;
			coin_due[i] = false;
		}
	}
};

/* The pattern of --seed: a few changes a second, coins now and then. A
 * function of the seed and the frame alone, so that a run started from a
 * state presses what the run that saved it pressed. */
struct Pattern {
	uint64_t seed;
	unsigned play = 0;	/* --play: from this frame, without TEST and SERVICE */
	uint64_t state = 0;

	uint32_t next()
	{
		state = state * 6364136223846793005ull + 1442695040888963407ull;
		return static_cast<uint32_t>(state >> 33);
	}
	void frame(unsigned n, Panel &panel)
	{
		if (!seed || n < play)
			return;
		state = seed * 0x9E3779B97F4A7C15ull + (n / 7) * 0xBF58476D1CE4E5B9ull;
		next();
		{
			const uint32_t r = next();

			/* SERVICE now and then, and TEST of the I/O board more rarely:
			 * the BOOTROM's SYSTEM MENU moves with them */
			panel.now.jvs_player[0] = static_cast<uint16_t>((next() & 0xBFFF) | ((r & 3) == 0 && !play ? 0x4000 : 0));
			panel.now.jvs_player[1] = static_cast<uint16_t>(next() & 0xBFFF);
			panel.now.jvs_system = (r & 0x1C) == 0 && !play ? 0x80 : 0;
			for (uint16_t &a : panel.now.jvs_analog)
				a = static_cast<uint16_t>(next());
		}
		if (n % 241 == 120)
			panel.coin_due[0] = true;
	}
};

EGLDisplay egl_display = EGL_NO_DISPLAY;

bool
make_gl_context()
{
	auto get_display = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
	EGLint major, minor, count;
	EGLConfig config;
	const EGLint config_attribs[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
		                          EGL_NONE };
	const EGLint context_attribs[] = { EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 3,
		                           EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
		                           EGL_NONE };

	egl_display = get_display ? get_display(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr)
	                          : eglGetDisplay(EGL_DEFAULT_DISPLAY);
	if (egl_display == EGL_NO_DISPLAY || !eglInitialize(egl_display, &major, &minor)) {
		std::fprintf(stderr, "run-reference: no EGL display\n");
		return false;
	}
	if (!eglBindAPI(EGL_OPENGL_API) || !eglChooseConfig(egl_display, config_attribs, &config, 1, &count) || !count) {
		std::fprintf(stderr, "run-reference: no EGL config for OpenGL (EGL %d.%d, error 0x%04X, %s)\n", major, minor,
		             eglGetError(), eglQueryString(egl_display, EGL_CLIENT_APIS));
		return false;
	}
	/* A window's worth of default framebuffer, which the renderer binds
	 * between its own (a frontend's context has one) */
	const EGLint pbuffer_attribs[] = { EGL_WIDTH, 640, EGL_HEIGHT, 480, EGL_NONE };
	const EGLSurface surface = eglCreatePbufferSurface(egl_display, config, pbuffer_attribs);
	const EGLContext context = eglCreateContext(egl_display, config, EGL_NO_CONTEXT, context_attribs);
	if (context == EGL_NO_CONTEXT || !eglMakeCurrent(egl_display, surface, surface, context)) {
		std::fprintf(stderr, "run-reference: no OpenGL 4.3 core context\n");
		return false;
	}
	if (!glew_shim_load(reinterpret_cast<GLADloadfunc>(eglGetProcAddress))) {
		std::fprintf(stderr, "run-reference: glad could not load OpenGL\n");
		return false;
	}
	while (glGetError() != GL_NO_ERROR)
		;
	std::fprintf(stderr, "run-reference: %s, %s\n", reinterpret_cast<const char *>(glGetString(GL_RENDERER)),
	             reinterpret_cast<const char *>(glGetString(GL_VERSION)));
	return true;
}

/* The picture as RGBA, bottom line first */
std::vector<uint8_t>
read_picture(HostPicture picture)
{
	std::vector<uint8_t> pixels(static_cast<size_t>(picture.w) * picture.h * 4);

	if (!picture.id || pixels.empty())
		return {};
	glBindFramebuffer(GL_READ_FRAMEBUFFER, picture.id);
	glReadBuffer(GL_COLOR_ATTACHMENT0);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, static_cast<GLsizei>(picture.w), static_cast<GLsizei>(picture.h), GL_RGBA, GL_UNSIGNED_BYTE,
	             pixels.data());
	glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
	return pixels;
}

void
write_ppm(const std::string &path, const std::vector<uint8_t> &rgba, unsigned w, unsigned h)
{
	std::FILE *const f = std::fopen(path.c_str(), "wb");

	if (!f)
		return;
	std::fprintf(f, "P6\n%u %u\n255\n", w, h);
	for (unsigned y = 0; y < h; y++)
		for (unsigned x = 0; x < w; x++) {
			const uint8_t *const p = &rgba[(static_cast<size_t>(h - 1 - y) * w + x) * 4];

			std::fwrite(p, 1, 3, f);
		}
	std::fclose(f);
}

uint64_t
file_hash(const std::string &path)
{
	std::ifstream in(path, std::ios::binary);
	const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

	return hash_bytes(bytes.data(), bytes.size());
}

/* A control held for some frames (--press, --axis) */
struct Press {
	unsigned first = 0, count = 0;
	int player = -1;	/* 0, 1; -1: the cabinet's */
	uint16_t mask = 0;	/* the player's word, or 0x80 of the system byte (TEST) */
	int coin = -1;
	bool card = false;	/* the Card button: Virtual-On's card in or out */
	int analog = -1;
	uint16_t level = 0;
};

bool
control_of(const std::string &name, Press &pr)
{
	static const struct {
		const char *name;
		uint16_t mask;
	} player[] = { { "start", 0x8000 }, { "service", 0x4000 }, { "up", 0x2000 },	  { "down", 0x1000 },
		       { "left", 0x0800 },  { "right", 0x0400 },   { "push1", 0x0200 }, { "push2", 0x0100 },
		       { "push3", 0x0080 }, { "push4", 0x0040 },   { "push5", 0x0020 }, { "push6", 0x0010 } };

	if (name == "coin1" || name == "coin2") {
		pr.coin = name[4] - '1';
		return true;
	}
	if (name == "card") {
		pr.card = true;
		return true;
	}
	if (name == "test") {
		pr.mask = 0x80;
		return true;
	}
	/* The player first: 1start, 1push1, 2up */
	const char first = name.empty() ? 0 : name[0];
	if (first != '1' && first != '2')
		return false;
	const std::string base = name.substr(1);
	for (const auto &p : player)
		if (base == p.name) {
			pr.player = first - '1';
			pr.mask = p.mask;
			return true;
		}
	return false;
}

[[noreturn]] void
usage()
{
	std::fprintf(stderr, "usage: run-reference --roms <dir> [--bios <dir>] --game <set> --frames <n> [--render]\n"
	                     "       [--seed <n>] [--save <frame>:<file>]... [--load <file>] [--rerecord]\n"
	                     "       [--ppm <frame>:<file>]... [--clock-start <unix seconds>] [--state-hash <frame>]...\n"
	                     "       [--test <from>:<to>]\n");
	std::exit(2);
}

} /* namespace */

int
main(int argc, char **argv)
{
	std::string roms, bios, name, load;
	unsigned frames = 0;
	bool render = false, rerecord = false;
	uint64_t seed = 0;
	std::map<unsigned, std::string> saves, ppms;
	std::map<unsigned, bool> state_hashes;
	int64_t clock_start = 946684800;	/* 2000-01-01 00:00:00 UTC */
	unsigned test_from = 0, test_to = 0;
	std::vector<Press> presses;
	unsigned play = 0;
	bool domains = false;
	std::string card_in, card_out;	/* the player's card given, and kept at the end */
	std::string card_name;	/* --new-card: a new pilot's card in hand */

	for (int i = 1; i < argc; i++) {
		const std::string a = argv[i];
		const auto value = [&]() -> std::string {
			if (i + 1 >= argc)
				usage();
			return argv[++i];
		};
		const auto at = [&](std::map<unsigned, std::string> &into) {
			const std::string v = value();
			const size_t colon = v.find(':');

			if (colon == std::string::npos)
				usage();
			into[static_cast<unsigned>(std::stoul(v.substr(0, colon)))] = v.substr(colon + 1);
		};

		if (a == "--roms")
			roms = value();
		else if (a == "--bios")
			bios = value();
		else if (a == "--game")
			name = value();
		else if (a == "--frames")
			frames = static_cast<unsigned>(std::stoul(value()));
		else if (a == "--render")
			render = true;
		else if (a == "--seed")
			seed = std::stoull(value());
		else if (a == "--save")
			at(saves);
		else if (a == "--load")
			load = value();
		else if (a == "--rerecord")
			rerecord = true;
		else if (a == "--ppm")
			at(ppms);
		else if (a == "--clock-start")
			clock_start = std::stoll(value());
		else if (a == "--test") {
			const std::string v = value();
			const size_t colon = v.find(':');

			if (colon == std::string::npos)
				usage();
			test_from = static_cast<unsigned>(std::stoul(v.substr(0, colon)));
			test_to = static_cast<unsigned>(std::stoul(v.substr(colon + 1)));
		} else if (a == "--press") {
			/* --press <frame>:<count>:<control>: coin1, coin2, test, or a player's
			 * control with the player in front: 1start, 1service, 1up, 1down, 1left,
			 * 1right, 1push1 to 1push6 (and the same with 2) */
			const std::string v = value();
			char name[32] = "";
			Press pr{};

			if (std::sscanf(v.c_str(), "%u:%u:%31s", &pr.first, &pr.count, name) != 3 || !control_of(name, pr))
				usage();
			presses.push_back(pr);
		} else if (a == "--card") {
			card_in = value();
		} else if (a == "--new-card") {
			card_name = value();
		} else if (a == "--card-out") {
			card_out = value();
		} else if (a == "--domains") {
			domains = true;
		} else if (a == "--play") {
			play = static_cast<unsigned>(std::stoul(value()));
		} else if (a == "--axis") {
			/* --axis <frame>:<count>:<channel 0-7>:<value 0-65535> */
			const std::string v = value();
			Press pr{};
			unsigned channel = 0, level = 0;

			if (std::sscanf(v.c_str(), "%u:%u:%u:%u", &pr.first, &pr.count, &channel, &level) != 4 || channel > 7)
				usage();
			pr.analog = static_cast<int>(channel);
			pr.level = static_cast<uint16_t>(level);
			presses.push_back(pr);
		} else if (a == "--state-hash")
			state_hashes[static_cast<unsigned>(std::stoul(value()))] = true;
		else
			usage();
	}
	if (roms.empty() || name.empty() || !frames)
		usage();
	if (bios.empty())
		bios = roms;

	aica_clock_start = clock_start;
	json_object_seed(0x4F44494E);
	game_list_text = chimera_odin_games_json;
	GameList games;
	if (!games.load("odin-games.json"))
		return 1;
	RomFiles files(roms, bios);
	const std::optional<Game> game = games.load_game(files, name);
	if (!game) {
		for (const RomFiles::File &file : games.missing(files, name))
			std::fprintf(stderr, "run-reference: %s is missing (MAME keeps it in %s.zip)\n", file.name.c_str(),
			             file.set_of(name).c_str());
		return 1;
	}
	if (game->machine != "hikaru") {
		std::fprintf(stderr, "run-reference: %s is a %s game, not a Hikaru one\n", name.c_str(), game->machine.c_str());
		return 1;
	}

	NativeGraphics graphics;
	Screen screen;
	Panel panel;
	Pattern pattern{ seed, play };
	std::unique_ptr<Hikaru> board = Hikaru::make(*game, false);

	if (!board)
		return 1;
	if (render) {
		if (!make_gl_context())
			return 1;
		Renderer::Memory memory;
		Renderer::Options looks{};

		looks.log_frame = 0;
		looks.list_dump = -1;
		memory.fb = board->framebuffer_ram();
		memory.fb_writes = &board->framebuffer_writes();
		memory.texram[0] = board->texture_ram(0);
		memory.texram[1] = board->texture_ram(1);
		screen.renderer = std::make_unique<Renderer>(graphics, memory, looks);
		screen.renderer->set_gpu(&board->gpu());
	}
	board->set_screen(&screen);
	board->set_panel(&panel);
	board->keep_in(SaveFolder());
	/* Virtual-On's card kept in memory, as the core keeps it (patch 0006) */
	if (CardReader *const reader = board->card_reader()) {
		reader->keep_in_memory();
		if (!card_in.empty()) {
			std::ifstream in(card_in, std::ios::binary);
			const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

			if (!reader->set_kept(bytes)) {
				std::fprintf(stderr, "run-reference: '%s' is not a card\n", card_in.c_str());
				return 1;
			}
			reader->choose("card");
		} else if (!card_name.empty()) {
			const Von4Card maker(board->program());
			const auto card = maker.valid() ? maker.make(card_name) : std::nullopt;

			if (!card) {
				std::fprintf(stderr, "run-reference: no card for the pilot '%s'\n", card_name.c_str());
				return 1;
			}
			reader->set_kept(*card);
			reader->choose("card");
		}
	}
	board->reset();
	if (!load.empty() && !board->load_state(load)) {
		std::fprintf(stderr, "run-reference: the state '%s' did not load\n", load.c_str());
		return 1;
	}

	const std::string temp = "run-reference-" + std::to_string(getpid()) + ".state";
	const unsigned first = board->frame();

	for (unsigned n = first + 1; n <= first + frames; n++) {
		if (rerecord) {
			if (!board->save_state(temp) || !board->load_state(temp)) {
				std::fprintf(stderr, "run-reference: rerecord: the state did not go round at frame %u\n", n);
				return 1;
			}
		}
		/* Without a pattern, nothing is held but what --press and --test
		 * hold: the switches open, every analog channel in its middle (8000),
		 * as the core's axes at 0 give it */
		if (!seed || n < pattern.play) {
			const bool coins[2] = { panel.coin_due[0], panel.coin_due[1] };

			panel.now = CabinetInputs{};
			for (uint16_t &a : panel.now.jvs_analog)
				a = 0x8000;
			panel.coin_due[0] = coins[0];
			panel.coin_due[1] = coins[1];
		}
		pattern.frame(n, panel);
		for (const Press &pr : presses) {
			if (n < pr.first || n >= pr.first + pr.count)
				continue;
			if (pr.card) {
				if (n == pr.first && board->card_reader())
					std::fprintf(stderr, "run-reference: frame %u, Card: %s\n", n, odin_card_press(*board->card_reader()));
			} else if (pr.coin >= 0) {
				if (n == pr.first)
					panel.coin_due[pr.coin] = true;
			} else if (pr.analog >= 0) {
				panel.now.jvs_analog[pr.analog] = pr.level;
			} else if (pr.player >= 0) {
				panel.now.jvs_player[pr.player] |= pr.mask;
			} else {
				panel.now.jvs_system |= static_cast<uint8_t>(pr.mask);
			}
		}
		if (test_to) {
			if (n >= test_from && n <= test_to)
				panel.now.jvs_system |= 0x80;
			else if (!seed)
				panel.now.jvs_system &= static_cast<uint8_t>(~0x80);
		}
		panel.polls = 0;
		/* Without a renderer, what it does to the graphics chip's list of
		 * meshes each frame, or the lists pile up (odin-core.cpp) */
		if (screen.renderer)
			screen.renderer->begin_frame();
		else
			board->gpu().antarctic().begin_list();
		board->run_frame();
		if (!screen.renderer)
			board->gpu().antarctic().end_open_mesh();

		uint64_t pic = 0;
		std::vector<uint8_t> rgba;
		HostPicture picture;
		if (screen.renderer) {
			screen.renderer->take_frame(board->frame(), Renderer::WIDTH, Renderer::HEIGHT);
			screen.renderer->set_scale(1);
			screen.renderer->set_anisotropy(1);
			screen.renderer->draw_frame();
			picture = screen.renderer->frame_picture();
			rgba = read_picture(picture);
			pic = rgba.empty() ? 1 : hash_bytes(rgba.data(), rgba.size());
			if (const GLenum error = glGetError(); error != GL_NO_ERROR)
				std::fprintf(stderr, "run-reference: OpenGL error 0x%04X at frame %u\n", error, n);
		}

		uint64_t mem = 0x9E3779B97F4A7C15ull;
		for (const std::span<uint8_t> memory : board->chimera_memories())
			mem = hash_bytes(memory.data(), memory.size(), mem);
		const std::vector<int16_t> &sound = board->sound(false);
		const uint64_t snd = hash_bytes(reinterpret_cast<const uint8_t *>(sound.data()), sound.size() * 2);

		std::printf("frame %u t=%" PRIu64 " mem=%016" PRIx64 " snd=%016" PRIx64 " pic=%016" PRIx64
		            " polls=%u samples=%zu\n",
		            board->frame(), board->chimera_now(), mem, snd, pic, panel.polls, sound.size() / 2);
		/* --domains: each memory's own hash too, to say which one differs */
		if (domains) {
			unsigned d = 0;
			std::printf("domains %u", board->frame());
			for (const std::span<uint8_t> memory : board->chimera_memories())
				std::printf(" %s=%016" PRIx64, Hikaru::chimera_memory_names[d++],
				            hash_bytes(memory.data(), memory.size()));
			std::printf("\n");
		}
		std::fflush(stdout);

		if (const auto it = ppms.find(n); it != ppms.end() && !rgba.empty())
			write_ppm(it->second, rgba, picture.w, picture.h);
		if (const auto it = saves.find(n); it != saves.end() && !board->save_state(it->second)) {
			std::fprintf(stderr, "run-reference: the state of frame %u was not saved\n", n);
			return 1;
		}
		if (state_hashes.count(n)) {
			board->set_screen(nullptr);
			const bool ok = board->save_state(temp);
			board->set_screen(&screen);
			if (!ok)
				return 1;
			std::printf("state %u %016" PRIx64 "\n", n, file_hash(temp));
		}
	}
	std::remove(temp.c_str());
	if (!card_out.empty() && board->card_reader() && !board->card_reader()->kept().empty()) {
		const std::span<const uint8_t> kept = board->card_reader()->kept();
		std::FILE *const f = std::fopen(card_out.c_str(), "wb");

		if (!f || std::fwrite(kept.data(), 1, kept.size(), f) != kept.size())
			return 1;
		std::fclose(f);
	}
	return 0;
}
