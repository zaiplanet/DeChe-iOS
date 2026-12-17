#include "bb_ios.h"
#include "bb_diagnostics.hpp"
#include "../../engine/game/src/engine/font.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#define MINIZ_HEADER_FILE_ONLY
#include <miniz.c>   // implementation is compiled in legacy/scenario.cpp

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include <dirent.h>
#include <ifaddrs.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

namespace bb {

namespace {

std::string g_docs;
float g_lw = 0, g_lh = 0;           // logical UI size
float g_sx = 1, g_sy = 1;           // logical px per window point
float g_zoom = .82f;                 // pinch zoom while in a game (1 = 600 logical px tall)
// Phones show far less of the map than a PC monitor: allow a close view where
// units and buildings are large enough to read and tap (~270 logical px tall).
constexpr float kMaxZoom = 2.2f;
bool g_match_active = false;

bool is_dir(const std::string &p) {
	struct stat st;
	return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool is_file(const std::string &p) {
	struct stat st;
	return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

std::string lower(std::string s) {
	for (char &c : s) c = (char)tolower((unsigned char)c);
	return s;
}

// Case-insensitive lookup of one entry in a folder.
std::string child(const std::string &dir, const char *name) {
	DIR *d = opendir(dir.c_str());
	if (!d) return "";
	std::string want = lower(name), found;
	while (dirent *e = readdir(d)) {
		if (lower(e->d_name) == want) { found = dir + "/" + e->d_name; break; }
	}
	closedir(d);
	return found;
}

bool looks_like_game(const std::string &dir) {
	std::string data = child(dir, "data");
	return !data.empty() && is_dir(data) && !child(data, "interfac.drs").empty()
		&& (!child(data, "graphics.drs").empty() || !child(data, "graphic.drs").empty())
		&& !child(dir, "language.dll").empty();
}

const char *kReadme =
	"DE CHE (Age of Empires 1 / Rise of Rome) cho iPhone\n"
	"====================================================\n\n"
	"Chep thu muc game Age of Empires cua ban vao day (ngay trong thu muc nay),\n"
	"vi du: Tep > Tren iPhone > De Che > Age of Empires\n"
	"Hoac chep file .zip cua thu muc game vao day: app tu giai nen khi mo.\n\n"
	"Thu muc game can co:\n"
	"  - language.dll\n"
	"  - data/  (Interfac.drs, Border.drs, Terrain.drs, graphics.drs, sounds.drs, ...)\n"
	"  - sound/ (khong bat buoc)\n\n"
	"Font goc (khong bat buoc): chep COPRGTB.TTF, COPRGTL.TTF, ARIAL.TTF vao thu muc Fonts.\n"
	"Mo lai app sau khi chep xong. Log loi: log.txt\n";

} // namespace

const std::string &documents() { return g_docs; }
std::string save_game_path(int slot, bool for_read) {
	const std::string dir = g_docs.empty() ? "." : g_docs;
	if (for_read && slot == 0) {
		for (int s = 1; s <= max_save_slots; ++s) {
			auto file = save_game_path(s, true);
			if (is_file(file)) return file;
		}
		return {};
	}
	if (slot < 1 || slot > max_save_slots) return {};
	const auto file = dir + "/savegame_" + std::to_string(slot) + ".deche";
	if (for_read && !is_file(file)) {
		// v1.0.80 stored the first slot without a suffix, others with a dash.
		const auto legacy = dir + "/savegame" + (slot == 1 ? "" : "-" + std::to_string(slot)) + ".deche";
		if (is_file(legacy)) return legacy;
	}
	return file;
}
std::string online_save_game_path(int slot) {
	if (slot < 1 || slot > max_save_slots) return {};
	const std::string dir = g_docs.empty() ? "." : g_docs;
	return dir + "/online_savegame_" + std::to_string(slot) + ".deche";
}
bool has_save_game(int slot) {
	return is_file(save_game_path(slot, true));
}

void init() {
	const char *home = getenv("HOME");
#if defined(__APPLE__)
	g_docs = std::string(home ? home : ".") + "/Documents";
#else
	g_docs = std::string(home ? home : ".") + "/DeCheDocuments";  // Linux test build
#endif
	mkdir(g_docs.c_str(), 0755);
	mkdir((g_docs + "/Fonts").c_str(), 0755);
#ifdef BB_IOS_WINDOW
	diag::open(std::string(home ? home : ".") + "/Library", g_docs);
#else
	diag::open(g_docs, g_docs);
#endif
	chdir(g_docs.c_str());

	std::string log = g_docs + "/log.txt";
	freopen(log.c_str(), "w", stdout);
	freopen(log.c_str(), "a", stderr);
	setvbuf(stdout, nullptr, _IOLBF, 0);
	setvbuf(stderr, nullptr, _IONBF, 0);

	std::string readme = g_docs + "/HUONG DAN.txt";
	if (!is_file(readme)) {
		if (FILE *f = fopen(readme.c_str(), "w")) { fputs(kReadme, f); fclose(f); }
	}

	SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
	SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
	SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
	SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, "2");
	SDL_SetHint(SDL_HINT_IDLE_TIMER_DISABLED, "1");
	printf("[ios] documents: %s\n", g_docs.c_str());
}

std::string find_game_dir() {
	import_game_data();
	if (looks_like_game(g_docs)) return g_docs;
	std::vector<std::string> level = {g_docs};
	for (int depth = 0; depth < 2; ++depth) {
		std::vector<std::string> next;
		for (const std::string &dir : level) {
			DIR *d = opendir(dir.c_str());
			if (!d) continue;
			while (dirent *e = readdir(d)) {
				if (e->d_name[0] == '.') continue;
				std::string p = dir + "/" + e->d_name;
				if (!is_dir(p)) continue;
				if (looks_like_game(p)) { closedir(d); printf("[ios] game dir: %s\n", p.c_str()); return p; }
				next.push_back(p);
			}
			closedir(d);
		}
		level.swap(next);
	}
	printf("[ios] no game dir found under %s\n", g_docs.c_str());
	return "";
}

std::string font(const char *original, const char *fallback) {
	for (const std::string &dir : {g_docs + "/Fonts", g_docs}) {
		std::string p = child(dir, original);
		if (!p.empty()) return p;
	}
	std::string game = find_game_dir();
	if (!game.empty()) {
		std::string p = child(game, original);
		if (!p.empty()) return p;
	}
	char *base = SDL_GetBasePath();
	std::string path = std::string(base ? base : "./") + "fonts/" + fallback;
	SDL_free(base);
	return path;
}

void frame(SDL_Window *win) {
	int w = 0, h = 0, fw = 0, fh = 0;
	SDL_GetWindowSize(win, &w, &h);
	SDL_GL_GetDrawableSize(win, &fw, &fh);
	if (w <= 0 || h <= 0) return;
	static int last_w = -1, last_h = -1;
	if (w != last_w || h != last_h) {
		printf("[ios] window %dx%d points, %dx%d pixels\n", w, h, fw, fh);
		last_w = w; last_h = h;
	}
	bool in_game = g_match_active;
	if (!in_game) g_zoom = 1.0f;
	float target_h = in_game ? 600.0f / g_zoom : 600.0f;
	float scale = h < target_h || in_game ? target_h / h : 1.0f;
	g_lw = std::floor(w * scale);
	g_lh = std::floor(h * scale);
	g_sx = g_lw / w;
	g_sy = g_lh / h;
	ImGuiIO &io = ImGui::GetIO();
	static bool styled = false;
	if (!styled) {
		ImGuiStyle &st = ImGui::GetStyle();
		st.TouchExtraPadding = ImVec2(6, 6);
		st.ScrollbarSize = std::max(st.ScrollbarSize, 20.0f);
		st.GrabMinSize = std::max(st.GrabMinSize, 18.0f);
		st.FramePadding = ImVec2(std::max(st.FramePadding.x, 10.0f), std::max(st.FramePadding.y, 7.0f));
		st.ItemSpacing = ImVec2(std::max(st.ItemSpacing.x, 10.0f), std::max(st.ItemSpacing.y, 8.0f));
		st.FrameRounding = st.GrabRounding = 6.0f;
		st.WindowRounding = st.PopupRounding = st.ChildRounding = 8.0f;
		st.FrameBorderSize = 1.0f;
		// Bronze and gold, like the game's own art, with clear contrast for touch.
		ImVec4 *c = st.Colors;
		c[ImGuiCol_Button]           = ImVec4(0.44f, 0.29f, 0.11f, 0.95f);
		c[ImGuiCol_ButtonHovered]    = ImVec4(0.60f, 0.41f, 0.16f, 1.00f);
		c[ImGuiCol_ButtonActive]     = ImVec4(0.80f, 0.58f, 0.22f, 1.00f);
		c[ImGuiCol_FrameBg]          = ImVec4(0.18f, 0.12f, 0.06f, 0.90f);
		c[ImGuiCol_FrameBgHovered]   = ImVec4(0.28f, 0.19f, 0.09f, 0.95f);
		c[ImGuiCol_FrameBgActive]    = ImVec4(0.36f, 0.25f, 0.11f, 1.00f);
		c[ImGuiCol_Header]           = ImVec4(0.44f, 0.29f, 0.11f, 0.85f);
		c[ImGuiCol_HeaderHovered]    = ImVec4(0.60f, 0.41f, 0.16f, 0.95f);
		c[ImGuiCol_HeaderActive]     = ImVec4(0.80f, 0.58f, 0.22f, 1.00f);
		c[ImGuiCol_Border]           = ImVec4(0.90f, 0.75f, 0.45f, 0.55f);
		c[ImGuiCol_CheckMark]        = ImVec4(1.00f, 0.85f, 0.40f, 1.00f);
		c[ImGuiCol_SliderGrab]       = ImVec4(0.95f, 0.75f, 0.35f, 1.00f);
		c[ImGuiCol_SliderGrabActive] = ImVec4(1.00f, 0.88f, 0.50f, 1.00f);
		c[ImGuiCol_PopupBg]          = ImVec4(0.14f, 0.10f, 0.05f, 0.96f);
		c[ImGuiCol_Text]             = ImVec4(1.00f, 0.95f, 0.84f, 1.00f);
		styled = true;
	}
	// Show the on-screen keyboard while a text box is focused.
	if (io.WantTextInput && !SDL_IsTextInputActive()) SDL_StartTextInput();
	else if (!io.WantTextInput && SDL_IsTextInputActive()) SDL_StopTextInput();
	io.DisplaySize = ImVec2(g_lw, g_lh);
	if (fw > 0 && fh > 0)
		io.DisplayFramebufferScale = ImVec2(fw / g_lw, fh / g_lh);
}

// ------------------------------------------------------------------ touch
//
// Menus:  tap = click, drag = drag (sliders, lists), hold = right click.
// In a game (like a mobile RTS):
//   tap                  select a unit, or give the selected units an order
//   double tap a unit    select every own unit of that type on screen
//   drag one finger      scroll the map
//   drag a selected unit order it to where the finger lifts
//   hold, then drag      box-select several units
//   two fingers, hold    box between the two fingertips; lift to select
//   two-finger tap       clear the selection
//   two fingers, move    scroll; pinch to zoom
// Drags that start on the game's bars or on a window still act as a mouse drag.
namespace {

constexpr Uint32 kSynth = 0x5BB;     // 'which' of the mouse events we create
constexpr float kMove = 14.0f;       // logical px before a press becomes a drag
constexpr Uint32 kHoldMs = 380;      // hold this long for box select / right click
constexpr Uint32 kDoubleMs = 330;    // second tap within this time is a double tap
constexpr float kDoubleDist = 34.0f; // ...and within this distance (logical px at 600 tall)
constexpr Uint32 kTwoHoldMs = 200;   // two still fingertips this long start a box

// two: two fingers just landed (box, pan or tap?); box2: box between the fingertips;
// two_done: gesture finished, wait until every finger is up.
// order: a drag that began on a selected unit; releasing it on the map commands it.
// strip: a horizontal swipe that started on a build-menu card scrolls the card row.
enum class Mode { none, pending, drag, pan1, box, pan, held, button, building, minimap, two, box2, two_done, order, strip };

struct Finger { float x, y; };      // normalized 0..1
struct Rect { float x, y, w, h; bool has(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; } };

std::map<SDL_FingerID, Finger> g_fingers;
Mode g_mode = Mode::none;
bool g_on_ui = false;                // press started on a bar / window / button
float g_x0 = 0, g_y0 = 0;            // where the press started (logical)
float g_lx = 0, g_ly = 0;            // last position for one-finger pan
Uint32 g_t0 = 0;
float g_cx = 0, g_cy = 0;            // two-finger centroid (normalized)
float g_pinch_d0 = 0, g_zoom0 = 1;   // pinch start distance (window points) and zoom
std::mutex g_pan_lock;
float g_pan_x = 0, g_pan_y = 0;
std::vector<Rect> g_ui_rects;        // filled every game frame
Rect g_hud_top{}, g_hud_bottom{};
std::vector<int> g_actions;
Uint32 g_game_start = 0;
float g_box_x = -1, g_box_y = -1;    // hold indicator
bool g_select_workers = false, g_selection_pending = false, g_workers_only = false;
SDL_Rect g_selection{};

// Keep the animation separate from the raw touch coordinates and hit test.
struct BoxFeedback {
	Uint32 began = 0, released = 0;
	ImVec2 anchor, tip;
	float release_alpha = 0;
};
BoxFeedback g_box_feedback;

float smooth_step(float t) {
	t = std::clamp(t, 0.f, 1.f);
	return t * t * (3.f - 2.f * t);
}

float box_opacity(Uint32 now) {
	// Give immediate feedback, then settle at full strength over 70 ms.
	return .6f + .4f * smooth_step((now - g_box_feedback.began) / 70.f);
}

void begin_box() {
	g_box_x = g_lx = g_x0;
	g_box_y = g_ly = g_y0;
	g_box_feedback.began = SDL_GetTicks();
	g_mode = Mode::box;
}

struct Button { Rect r; int action; };
std::vector<Button> g_buttons;       // on-screen buttons of the last frame
int g_pressed = -1;
struct BuildDrag {
	int action = 0;
	float x = 0, y = 0;
	bool visible = false, dropped = false;
};
BuildDrag g_build;
unsigned g_match_serial = 0;
std::vector<Rect> g_order_src;       // selected units, refreshed every frame
bool g_order_armed = false, g_order_pending = false;
float g_order_x = 0, g_order_y = 0;
bool order_hit(float x, float y) {
	for (const Rect &r : g_order_src) if (r.has(x, y)) return true;
	return false;
}
bool build_icon(int action) {
	return action == house || action == barracks || action == granary || action == storage ||
		(action >= market && action <= wonder) || action == gate;
}
void move_build(float x, float y) {
	// Lift the footprint above the fingertip. Preview and release share this point.
	g_build.visible = x>=0 && x<g_lw && y>=g_hud_top.h && y<g_hud_bottom.y;
	g_build.x = x;
	g_build.y = std::max(g_hud_top.h + 1, y - .07f*g_lh);
}
Rect g_map{};
float g_map_x = 0, g_map_y = 0;
bool g_map_pending = false;
bool g_tap_pending = false, g_tap_double = false;
float g_tap_x = 0, g_tap_y = 0;
Uint32 g_last_tap_t = 0;             // previous map tap, for double taps
float g_last_tap_x = 0, g_last_tap_y = 0;
Uint32 g_t2 = 0;                     // when the second finger landed
float g_two_x[2] = {}, g_two_y[2] = {}; // where the two fingers landed (logical)
void map_position(float x, float y) {
	g_map_x = std::clamp((x - g_map.x) / g_map.w, 0.f, 1.f);
	g_map_y = std::clamp((y - g_map.y) / g_map.h, 0.f, 1.f);
	g_map_pending = true;
}

bool in_game() { return g_match_active; }

int button_at(float x, float y) {
	if (!in_game()) return -1;
	for (size_t i = 0; i < g_buttons.size(); ++i)
		if (g_buttons[i].r.has(x, y)) return g_buttons[i].action;
	return -1;
}

bool on_ui(float x, float y) {
	if (g_hud_top.has(x, y) || g_hud_bottom.has(x, y)) return true;
	for (const Rect &r : g_ui_rects)
		if (r.has(x, y)) return true;
	return false;
}

void push_motion(SDL_Window *win, float x, float y) {
	SDL_Event e{};
	e.type = SDL_MOUSEMOTION;
	e.motion.windowID = SDL_GetWindowID(win);
	e.motion.which = kSynth;
	e.motion.x = (Sint32)x;
	e.motion.y = (Sint32)y;
	SDL_PushEvent(&e);
}

void push_button(SDL_Window *win, Uint8 button, bool down, float x, float y) {
	SDL_Event e{};
	e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
	e.button.windowID = SDL_GetWindowID(win);
	e.button.which = kSynth;
	e.button.button = button;
	e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
	e.button.clicks = 1;
	e.button.x = (Sint32)x;
	e.button.y = (Sint32)y;
	SDL_PushEvent(&e);
}

void click(SDL_Window *win, Uint8 button, float x, float y) {
	push_motion(win, x, y);
	push_button(win, button, true, x, y);
	push_button(win, button, false, x, y);
}

void centroid(float &x, float &y) {
	x = y = 0;
	for (auto &kv : g_fingers) { x += kv.second.x; y += kv.second.y; }
	if (!g_fingers.empty()) { x /= g_fingers.size(); y /= g_fingers.size(); }
}

float spread(SDL_Window *win) {
	if (g_fingers.size() < 2) return 0;
	int w = 1, h = 1;
	SDL_GetWindowSize(win, &w, &h);
	auto a = g_fingers.begin(), b = std::next(a);
	return std::hypot((a->second.x - b->second.x) * w, (a->second.y - b->second.y) * h);
}

float g_strip_dx = 0, g_strip_fling = 0, g_strip_v = 0;  // swipe on the build cards
Uint32 g_strip_t = 0;

void add_pan(float dx, float dy) {
	std::lock_guard<std::mutex> lk(g_pan_lock);
	g_pan_x += dx; g_pan_y += dy;
}

// Logical positions of the first two fingers.
void two_points(float xs[2], float ys[2]) {
	auto it = g_fingers.begin();
	for (int i = 0; i < 2; ++i, ++it) {
		if (it == g_fingers.end()) { xs[i] = xs[0]; ys[i] = ys[0]; continue; }
		xs[i] = it->second.x * g_lw;
		ys[i] = it->second.y * g_lh;
	}
}

void start_pan() {
	g_mode = Mode::pan;
	centroid(g_cx, g_cy);
	g_zoom0 = g_zoom;
}

void commit_box(float x0, float y0, float x1, float y1) {
	g_selection = SDL_Rect{(int)std::min(x0, x1), (int)std::min(y0, y1),
		(int)std::abs(x1 - x0) + 1, (int)std::abs(y1 - y0) + 1};
	g_workers_only = g_select_workers;
	g_selection_pending = true;
	g_box_feedback.anchor = ImVec2(x0, y0);
	g_box_feedback.tip = ImVec2(x1, y1);
	g_box_feedback.released = SDL_GetTicks();
	g_box_feedback.release_alpha = box_opacity(g_box_feedback.released);
	g_select_workers = false;
	g_box_x = -1;
}

} // namespace

bool event(SDL_Event &ev, SDL_Window *win) {
	if (g_lw <= 0) frame(win);
#ifndef __APPLE__
	// Desktop test hook: BB_MOUSE_TOUCH=1 turns the left mouse button into a finger.
	static const bool mouse_touch = getenv("BB_MOUSE_TOUCH") != nullptr;
	static bool mouse_finger = false;
	if (mouse_touch && (ev.type == SDL_MOUSEBUTTONDOWN || ev.type == SDL_MOUSEBUTTONUP || ev.type == SDL_MOUSEMOTION) &&
	    ev.button.which != kSynth) {
		int w = 1, h = 1;
		SDL_GetWindowSize(win, &w, &h);
		SDL_Event f{};
		bool send = false;
		if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
			f.type = SDL_FINGERDOWN; mouse_finger = send = true;
			f.tfinger.x = (float)ev.button.x / w; f.tfinger.y = (float)ev.button.y / h;
		} else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT && mouse_finger) {
			f.type = SDL_FINGERUP; mouse_finger = false; send = true;
			f.tfinger.x = (float)ev.button.x / w; f.tfinger.y = (float)ev.button.y / h;
		} else if (ev.type == SDL_MOUSEMOTION && mouse_finger) {
			f.type = SDL_FINGERMOTION; send = true;
			f.tfinger.x = (float)ev.motion.x / w; f.tfinger.y = (float)ev.motion.y / h;
		}
		if (send) {
			f.tfinger.fingerId = 1;
			return event(f, win);
		}
		return true;
	}
#endif
	switch (ev.type) {
	case SDL_MOUSEMOTION:
		if (ev.motion.which != kSynth) {  // a real mouse/trackpad (iPad)
			ev.motion.x = (Sint32)(ev.motion.x * g_sx); ev.motion.y = (Sint32)(ev.motion.y * g_sy);
		}
		return false;
	case SDL_MOUSEBUTTONDOWN:
	case SDL_MOUSEBUTTONUP:
		if (ev.button.which != kSynth) {
			ev.button.x = (Sint32)(ev.button.x * g_sx); ev.button.y = (Sint32)(ev.button.y * g_sy);
			if (in_game() && g_map.has(ev.button.x, ev.button.y)) {
				if (ev.type == SDL_MOUSEBUTTONDOWN) map_position(ev.button.x, ev.button.y);
				g_pressed = -1;
				return true;
			}
			int b = button_at(ev.button.x, ev.button.y);
			if (b >= 0 && ev.button.button == SDL_BUTTON_LEFT) {
				if (ev.type == SDL_MOUSEBUTTONDOWN) g_pressed = b;
				else if (g_pressed == b) { g_actions.push_back(g_pressed); g_pressed = -1; }
				return true;
			}
			if (ev.type == SDL_MOUSEBUTTONUP) g_pressed = -1;
		}
		return false;
	case SDL_FINGERDOWN: {
		g_box_feedback.release_alpha = 0; // A new gesture supersedes the previous fade.
		float x = ev.tfinger.x * g_lw, y = ev.tfinger.y * g_lh;
		g_fingers[ev.tfinger.fingerId] = Finger{ev.tfinger.x, ev.tfinger.y};
		if (g_fingers.size() == 1 && in_game() && g_map.has(x, y)) {
			g_mode = Mode::minimap;
			map_position(x, y);
		} else if (g_fingers.size() == 1 && (g_pressed = button_at(x, y)) >= 0) {
			g_mode = Mode::button;
			g_x0 = g_lx = x; g_y0 = g_ly = y;
		} else if (g_fingers.size() == 1) {
			g_mode = Mode::pending; g_x0 = g_lx = x; g_y0 = g_ly = y; g_t0 = SDL_GetTicks();
			g_on_ui = !in_game() || on_ui(x, y);
			g_order_armed = !g_on_ui && order_hit(x, y);
			if (!g_on_ui && g_select_workers) {
				begin_box();
				return true;
			}
			push_motion(win, x, y);
		} else if (g_fingers.size() == 2 && g_mode == Mode::pending && !g_on_ui) {
			// Box, pan/pinch or a two-finger tap: decided by movement and time.
			g_mode = Mode::two;
			g_t2 = SDL_GetTicks();
			two_points(g_two_x, g_two_y);
			centroid(g_cx, g_cy);
			g_pinch_d0 = spread(win);
			g_zoom0 = g_zoom;
		} else if (g_fingers.size() == 2 && g_mode != Mode::button && g_mode != Mode::two_done) {
			if (g_mode == Mode::building) { g_build = {}; g_pressed = -1; }
			if (g_mode == Mode::drag) push_button(win, SDL_BUTTON_LEFT, false, g_lx, g_ly);
			g_box_x = -1;
			g_mode = Mode::pan;
			centroid(g_cx, g_cy);
			g_pinch_d0 = spread(win);
			g_zoom0 = g_zoom;
		}
		return true;
	}
	case SDL_FINGERMOTION: {
		auto it = g_fingers.find(ev.tfinger.fingerId);
		if (it == g_fingers.end()) return true;
		float x = ev.tfinger.x * g_lw, y = ev.tfinger.y * g_lh;
		it->second = Finger{ev.tfinger.x, ev.tfinger.y};
		if (g_mode == Mode::two_done) return true;
		if (g_mode == Mode::two || g_mode == Mode::box2) {
			float xs[2], ys[2];
			two_points(xs, ys);
			if (g_mode == Mode::box2) {
				g_box_x = xs[0]; g_box_y = ys[0];
				g_lx = xs[1]; g_ly = ys[1];
				return true;
			}
			const float lim = kMove * g_lh / 600;
			if (std::hypot(xs[0] - g_two_x[0], ys[0] - g_two_y[0]) <= lim &&
			    std::hypot(xs[1] - g_two_x[1], ys[1] - g_two_y[1]) <= lim)
				return true;
			start_pan();  // the fingers moved before the box began: scroll / pinch
		}
		if (g_mode == Mode::minimap) { map_position(x, y); return true; }
		if (g_mode == Mode::button && build_icon(g_pressed) && g_fingers.size()==1 && y>=g_hud_bottom.y &&
		    std::fabs(x - g_x0) > kMove * g_lh / 600 && std::fabs(x - g_x0) > std::fabs(y - g_y0)) {
			// Sideways along the dock: scroll the cards. Upwards onto the map: place.
			g_mode = Mode::strip;
			g_pressed = -1;
			g_strip_v = 0;
			g_strip_t = SDL_GetTicks();
			std::lock_guard<std::mutex> lk(g_pan_lock);
			g_strip_dx += x - g_x0;
			g_lx = x;
			return true;
		}
		if (g_mode == Mode::strip) {
			const Uint32 now = SDL_GetTicks();
			const float dx = x - g_lx;
			if (now > g_strip_t) g_strip_v = .6f * g_strip_v + .4f * dx * 1000.f / float(now - g_strip_t);
			g_strip_t = now;
			g_lx = x;
			std::lock_guard<std::mutex> lk(g_pan_lock);
			g_strip_dx += dx;
			return true;
		}
		if (g_mode == Mode::button && build_icon(g_pressed) && g_fingers.size()==1 && y<g_hud_bottom.y) {
			g_build = {};
			g_build.action = g_pressed;
			g_mode = Mode::building;
		}
		if (g_mode == Mode::building) {
			move_build(x,y);
			return true;
		}
		if (g_mode == Mode::pending && std::hypot(x - g_x0, y - g_y0) > kMove * g_lh / 600) {
			if (g_on_ui) {
				// Mouse drag: sliders, scroll bars, box select on menus.
				push_motion(win, g_x0, g_y0);
				push_button(win, SDL_BUTTON_LEFT, true, g_x0, g_y0);
				g_mode = Mode::drag;
			} else {
				// From a selected unit: aim an order. Elsewhere: scroll the map.
				g_mode = g_order_armed ? Mode::order : Mode::pan1;
			}
		}
		if (g_mode == Mode::box || g_mode == Mode::order) {
			g_lx = x; g_ly = y;
		} else if (g_mode == Mode::drag) {
			push_motion(win, x, y);
			g_lx = x; g_ly = y;
		} else if (g_mode == Mode::pan1) {
			add_pan(x - g_lx, y - g_ly);
			g_lx = x; g_ly = y;
		} else if (g_mode == Mode::pan && g_fingers.size() >= 2) {
			float cx, cy;
			centroid(cx, cy);
			add_pan((cx - g_cx) * g_lw, (cy - g_cy) * g_lh);
			g_cx = cx; g_cy = cy;
			// Pinch: spreading the fingers zooms in, pinching zooms out.
			float d = spread(win);
			if (g_pinch_d0 > 20 && d > 0)
				g_zoom = std::min(kMaxZoom, std::max(0.40f, g_zoom0 * d / g_pinch_d0));
		}
		return true;
	}
	case SDL_FINGERUP: {
		auto it = g_fingers.find(ev.tfinger.fingerId);
		float x = ev.tfinger.x * g_lw, y = ev.tfinger.y * g_lh;
		if (it == g_fingers.end()) return true;
		if (g_mode == Mode::box2) {
			// Lifting either finger ends the box where both fingertips were.
			commit_box(g_box_x, g_box_y, g_lx, g_ly);
			g_fingers.erase(it);
			g_mode = g_fingers.empty() ? Mode::none : Mode::two_done;
			return true;
		}
		g_fingers.erase(it);
		if (g_mode == Mode::two) {
			// Two fingertips that neither moved nor waited: clear the selection.
			g_actions.push_back(deselect);
			g_mode = g_fingers.empty() ? Mode::none : Mode::two_done;
			return true;
		}
		if (g_mode == Mode::two_done) {
			if (g_fingers.empty()) g_mode = Mode::none;
			return true;
		}
		if (g_mode == Mode::strip) {
			// A flick keeps the row gliding; a finger that stopped before lifting does not.
			if (g_fingers.empty()) {
				std::lock_guard<std::mutex> lk(g_pan_lock);
				g_strip_fling = SDL_GetTicks() - g_strip_t < 90 ? g_strip_v : 0;
				g_mode = Mode::none;
			}
			return true;
		}
		if (g_mode == Mode::building) {
			move_build(x,y);
			g_build.dropped = g_build.visible && g_fingers.empty();
			g_build.visible = false;
			g_mode = Mode::none;
			g_pressed = -1;
		} else if (g_mode == Mode::button) {
			if (g_fingers.empty() && g_pressed >= 0 && button_at(x, y) == g_pressed)
				g_actions.push_back(g_pressed);
			g_pressed = -1;
			if (g_fingers.empty()) g_mode = Mode::none;
		} else if (g_mode == Mode::pending) {
			if (g_on_ui) click(win, SDL_BUTTON_LEFT, g_x0, g_y0);
			else {
				const Uint32 now = SDL_GetTicks();
				g_tap_double = g_last_tap_t && now - g_last_tap_t <= kDoubleMs &&
					std::hypot(g_x0 - g_last_tap_x, g_y0 - g_last_tap_y) <= kDoubleDist * g_lh / 600;
				// A third quick tap starts a new pair instead of chaining doubles.
				g_last_tap_t = g_tap_double ? 0 : now;
				g_last_tap_x = g_x0;
				g_last_tap_y = g_y0;
				g_tap_x = g_x0;
				g_tap_y = g_y0;
				g_tap_pending = true;
			}
			g_mode = Mode::none;
		} else if (g_mode == Mode::box) {
			commit_box(g_box_x, g_box_y, x, y);
			g_mode = Mode::none;
		} else if (g_mode == Mode::order) {
			// Released over the HUD: cancel.
			if (g_fingers.empty() && !on_ui(x, y)) {
				g_order_pending = true;
				g_order_x = x;
				g_order_y = y;
			}
			g_mode = g_fingers.empty() ? Mode::none : Mode::two_done;
		} else if (g_mode == Mode::drag) {
			push_motion(win, x, y);
			push_button(win, SDL_BUTTON_LEFT, false, x, y);
			g_mode = Mode::none;
			g_box_x = -1;
		} else if (g_mode == Mode::pan) {
			if (g_fingers.empty()) g_mode = Mode::none;
			else if (g_fingers.size() == 1) {
				g_mode = Mode::pan1;
				g_lx = g_fingers.begin()->second.x * g_lw;
				g_ly = g_fingers.begin()->second.y * g_lh;
			} else { centroid(g_cx, g_cy); g_pinch_d0 = spread(win); g_zoom0 = g_zoom; }
		} else if (g_fingers.empty()) {
			g_mode = Mode::none;
		}
		return true;
	}
	case SDL_MULTIGESTURE:
	case SDL_DOLLARGESTURE:
	case SDL_DOLLARRECORD:
		return true;
	default:
		return false;
	}
}

void tick(SDL_Window *win) {
	if (g_mode == Mode::two && g_fingers.size() == 2 && SDL_GetTicks() - g_t2 >= kTwoHoldMs) {
		// Two fingertips held still: draw a box between them until one lifts.
		float xs[2], ys[2];
		two_points(xs, ys);
		g_box_x = xs[0]; g_box_y = ys[0];
		g_lx = xs[1]; g_ly = ys[1];
		g_box_feedback.began = SDL_GetTicks();
		g_box_feedback.release_alpha = 0;
		g_mode = Mode::box2;
	}
	if (g_mode == Mode::pending && g_fingers.size() == 1 && SDL_GetTicks() - g_t0 >= kHoldMs) {
		if (!g_on_ui) {
			// Long press on the map: start a selection box from here.
			begin_box();
		} else if (!in_game()) {
			click(win, SDL_BUTTON_RIGHT, g_x0, g_y0);
			g_mode = Mode::held;
		}
	}
}

void reset_game_controls() {
	g_select_workers = g_selection_pending = false;
	g_match_active = false;
	g_game_start = 0;
	g_map = g_hud_top = g_hud_bottom = Rect{};
	g_tap_pending = g_map_pending = g_tap_double = false;
	g_last_tap_t = 0;
	g_build = {};
	g_order_src.clear();
	g_order_armed = g_order_pending = false;
	g_zoom = 1.0f;
	g_fingers.clear();
	g_actions.clear();
	g_buttons.clear();
	g_ui_rects.clear();
	g_mode = Mode::none;
	g_pressed = -1;
	g_box_x = g_box_y = -1;
	g_box_feedback = {};
	std::lock_guard<std::mutex> lk(g_pan_lock);
	g_pan_x = g_pan_y = 0;
}

void game_frame() {
	Uint32 now = SDL_GetTicks();
	if (!in_game()) {
		// A new game: centre the camera on our town center.
		g_game_start = now;
		++g_match_serial;
		g_zoom = .82f;
		g_actions.clear();
		g_actions.push_back(center_camera);
	}
	g_match_active = true;
}

int take_action() {
	if (g_actions.empty()) return 0;
	int a = g_actions.front();
	g_actions.erase(g_actions.begin());
	return a;
}

void action_done(int action, bool ok) {
	if (action == center_camera && !ok && SDL_GetTicks() - g_game_start < 6000)
		g_actions.push_back(center_camera);
}

void hud_rects(int tx, int ty, int tw, int th, int bx, int by, int bw, int bh) {
	g_hud_top = Rect{(float)tx, (float)ty, (float)tw, (float)th};
	g_hud_bottom = Rect{(float)bx, (float)by, (float)bw, (float)bh};
}

float touch_logical_scale() { return std::max(g_sy, 1.f); }

void begin_controls() {
	g_buttons.clear();
	g_ui_rects.clear();
	g_map = Rect{};
}

void ui_rect(float x, float y, float w, float h) {
	if (w > 0 && h > 0) g_ui_rects.push_back(Rect{x, y, w, h});
}

unsigned match_serial() { return g_match_serial; }

void clear_order_sources() { g_order_src.clear(); }

void order_source(float x, float y, float w, float h) {
	if (w > 0 && h > 0) g_order_src.push_back(Rect{x, y, w, h});
}

bool take_order(float &x, float &y) {
	if (!g_order_pending) return false;
	g_order_pending = false;
	x = g_order_x;
	y = g_order_y;
	return true;
}

bool order_drag(float &x0, float &y0, float &x1, float &y1) {
	if (g_mode != Mode::order) return false;
	x0 = g_x0; y0 = g_y0; x1 = g_lx; y1 = g_ly;
	return true;
}

bool target_center_range(int lo, int hi, float &x, float &y) {
	if (g_lw <= 0 || g_lh <= 0) return false;
	for (const Button &b : g_buttons) {
		if (b.action < lo || b.action >= hi) continue;
		x = (b.r.x + b.r.w * .5f) / g_lw;
		y = (b.r.y + b.r.h * .5f) / g_lh;
		return true;
	}
	return false;
}

bool target_center(int action, float &x, float &y) {
	return target_center_range(action, action + 1, x, y);
}

bool map_point(float fx, float fy, float &x, float &y) {
	if (g_lw <= 0 || g_lh <= 0 || g_map.w <= 0) return false;
	x = (g_map.x + g_map.w * fx) / g_lw;
	y = (g_map.y + g_map.h * fy) / g_lh;
	return true;
}

bool touch_target(int action, float x, float y, float w, float h) {
	g_buttons.push_back(Button{Rect{x,y,w,h}, action});
	return g_pressed == action;
}

void map_target(float x, float y, float width, float height) {
	g_map = Rect{x, y, width, height};
}

bool take_map_position(float &x, float &y) {
	if (!g_map_pending) return false;
	x = g_map_x;
	y = g_map_y;
	g_map_pending = false;
	return true;
}

int building_preview(float &x, float &y) {
	if (!g_build.visible) return 0;
	x = g_build.x;
	y = g_build.y;
	return g_build.action;
}

int take_build_drop(float &x, float &y) {
	if (!g_build.dropped) return 0;
	x = g_build.x;
	y = g_build.y;
	g_build.dropped = false;
	return g_build.action;
}

bool take_tap(float &x, float &y, bool *double_tap) {
	if (!g_tap_pending) return false;
	g_tap_pending = false;
	if (double_tap) *double_tap = g_tap_double;
	g_tap_double = false;
	x = g_tap_x;
	y = g_tap_y;
	return true;
}

void arm_selection(bool enabled) { g_select_workers = enabled; }
bool selection_armed() { return g_select_workers; }
bool take_selection(SDL_Rect &area, bool &workers_only) {
	if (!g_selection_pending) return false;
	g_selection_pending = false;
	area = g_selection; workers_only = g_workers_only;
	return true;
}

void overlay() {
	const bool dragging = (g_mode == Mode::box || g_mode == Mode::box2) && g_box_x >= 0;
	if (!dragging && !g_box_feedback.release_alpha) return;

	const Uint32 now = SDL_GetTicks();
	float alpha = box_opacity(now);
	if (!dragging) {
		alpha = g_box_feedback.release_alpha * (1.f - smooth_step((now - g_box_feedback.released) / 125.f));
		if (alpha <= 0.f) {
			g_box_feedback.release_alpha = 0;
			return;
		}
	}
	const ImVec2 anchor = dragging ? ImVec2(g_box_x, g_box_y) : g_box_feedback.anchor;
	const ImVec2 tip = dragging ? ImVec2(g_lx, g_ly) : g_box_feedback.tip;
	const ImVec2 a(std::min(anchor.x, tip.x), std::min(anchor.y, tip.y));
	const ImVec2 b(std::max(anchor.x, tip.x), std::max(anchor.y, tip.y));
	const float u = g_lh / 600.f;
	const float side = std::min(b.x - a.x, b.y - a.y);
	auto tint = [alpha](int r, int g, int b, int strength) {
		return IM_COL32(r, g, b, int(strength * alpha + .5f));
	};

	ImDrawList *dl = ImGui::GetForegroundDrawList();
	const ImDrawListFlags flags = dl->Flags;
	dl->Flags |= ImDrawListFlags_AntiAliasedLines | ImDrawListFlags_AntiAliasedFill;
	dl->PushClipRect(ImVec2(0, g_hud_top.y + g_hud_top.h), ImVec2(g_lw, g_hud_bottom.y), true);
	if (side < 3.f * u) {
		// A long press starts at a point. Avoid an inverted or doubled-up rectangle.
		dl->AddLine(anchor, tip, tint(151, 239, 199, 197), 1.25f * u);
		dl->AddCircleFilled(anchor, 7.f * u, tint(35, 111, 87, 90));
		dl->AddCircle(anchor, 5.f * u, tint(207, 255, 223, 230), 0, 1.4f * u);
	} else {
		const float radius = std::min(9.f * u, side * .24f);
		dl->AddRectFilled(a, b, tint(65, 220, 161, 24), radius);
		// A narrow dark keyline keeps the mint edge legible on sand and grass.
		dl->AddRect(a, b, tint(8, 39, 30, 115), radius, 0, 3.f * u);
		dl->AddRect(a, b, tint(141, 238, 191, 188), radius, 0, 1.35f * u);
		if (side > 12.f * u) {
			const float arm = std::min(18.f * u, side * .37f);
			auto corner = [&](float x, float y, float sx, float sy, int arc, int end) {
				dl->PathLineTo(ImVec2(x + sx * arm, y));
				dl->PathArcToFast(ImVec2(x + sx * radius, y + sy * radius), radius, arc, end);
				dl->PathLineTo(ImVec2(x, y + sy * arm));
				dl->PathStroke(tint(210, 255, 224, 238), 0, 2.15f * u);
			};
			corner(a.x + .5f, a.y + .5f,  1,  1, 9, 6);
			corner(b.x - .5f, a.y + .5f, -1,  1, 9, 12);
			corner(b.x - .5f, b.y - .5f, -1, -1, 3, 0);
			corner(a.x + .5f, b.y - .5f,  1, -1, 3, 6);
		}
	}
	dl->PopClipRect();
	dl->Flags = flags;
}

void take_strip_scroll(float &dx, float &fling) {
	std::lock_guard<std::mutex> lk(g_pan_lock);
	dx = g_strip_dx; fling = g_strip_fling;
	g_strip_dx = g_strip_fling = 0;
}

void take_pan(float &dx, float &dy) {
	std::lock_guard<std::mutex> lk(g_pan_lock);
	dx = g_pan_x; dy = g_pan_y;
	g_pan_x = g_pan_y = 0;
}

std::string drs_path(const std::string &game, const char *name, const char *alt) {
	std::string data = child(game, "data");
	if (data.empty()) data = game + "/data";
	std::string p = child(data, name);
	if (p.empty()) p = child(data, alt);
	if (p.empty()) p = data + "/" + name;
	printf("[ios] %s -> %s\n", name, p.c_str());
	return p;
}

void open_url(const char *url) {
	SDL_OpenURL(url);
}

std::string local_ip() {
	std::string fallback = "127.0.0.1";
	struct ifaddrs *ifap = nullptr;
	if (getifaddrs(&ifap) != 0 || !ifap) return fallback;
	std::string best;
	for (struct ifaddrs *ifa = ifap; ifa; ifa = ifa->ifa_next) {
		if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) continue;
		auto *sa = reinterpret_cast<const sockaddr_in *>(ifa->ifa_addr);
		char buf[INET_ADDRSTRLEN]{};
		if (!inet_ntop(AF_INET, &sa->sin_addr, buf, sizeof buf)) continue;
		std::string ip(buf);
		if (ip == "127.0.0.1" || ip.rfind("169.254.", 0) == 0) continue;
		std::string name = ifa->ifa_name ? ifa->ifa_name : "";
		if (name == "en0" || name == "wlan0" || name == "eth0") { best = ip; break; }
		if (best.empty()) best = ip;
	}
	freeifaddrs(ifap);
	return best.empty() ? fallback : best;
}

namespace {
constexpr uint16_t kLanBeaconPort = 32769;
int g_lan_pub = -1;
int g_lan_sub = -1;
uint64_t g_last_adv = 0;
std::vector<LanRoom> g_lan_rooms;
} // namespace

void advertise_lan(bool active, const std::string &host_name, uint16_t port,
                   unsigned players, unsigned max_players, unsigned map_mode) {
	if (!active) {
		if (g_lan_pub >= 0) { close(g_lan_pub); g_lan_pub = -1; }
		return;
	}
	uint64_t now = SDL_GetTicks64();
	if (now - g_last_adv < 900) return;
	g_last_adv = now;
	if (g_lan_pub < 0) {
		g_lan_pub = socket(AF_INET, SOCK_DGRAM, 0);
		if (g_lan_pub < 0) return;
		int yes = 1;
		setsockopt(g_lan_pub, SOL_SOCKET, SO_BROADCAST, &yes, sizeof yes);
		fcntl(g_lan_pub, F_SETFL, O_NONBLOCK);
	}
	std::string safe = host_name.empty() ? "Host" : host_name;
	for (char &c : safe) if (c == '|' || c == '\n' || c == '\r') c = ' ';
	if (safe.size() > 36) safe.resize(36);
	char msg[160];
	int len = snprintf(msg, sizeof msg, "DECHE_LAN_V1|%u|%u|%u|%u|%s",
		unsigned(port), players, max_players, map_mode, safe.c_str());
	if (len <= 0) return;
	sockaddr_in dst{};
	dst.sin_family = AF_INET;
	dst.sin_port = htons(kLanBeaconPort);
	dst.sin_addr.s_addr = htonl(INADDR_BROADCAST);
	sendto(g_lan_pub, msg, size_t(len), 0, reinterpret_cast<sockaddr *>(&dst), sizeof dst);
}

std::vector<LanRoom> poll_lan_rooms() {
	if (g_lan_sub < 0) {
		g_lan_sub = socket(AF_INET, SOCK_DGRAM, 0);
		if (g_lan_sub >= 0) {
			int yes = 1;
			setsockopt(g_lan_sub, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
#ifdef SO_REUSEPORT
			setsockopt(g_lan_sub, SOL_SOCKET, SO_REUSEPORT, &yes, sizeof yes);
#endif
			fcntl(g_lan_sub, F_SETFL, O_NONBLOCK);
			sockaddr_in addr{};
			addr.sin_family = AF_INET;
			addr.sin_port = htons(kLanBeaconPort);
			addr.sin_addr.s_addr = htonl(INADDR_ANY);
			if (bind(g_lan_sub, reinterpret_cast<sockaddr *>(&addr), sizeof addr) != 0) {
				close(g_lan_sub);
				g_lan_sub = -1;
			}
		}
	}
	uint64_t now = SDL_GetTicks64();
	if (g_lan_sub >= 0) {
		char buf[256];
		sockaddr_in src{};
		socklen_t slen = sizeof src;
		for (int guard = 0; guard < 16; ++guard) {
			ssize_t n = recvfrom(g_lan_sub, buf, sizeof buf - 1, 0, reinterpret_cast<sockaddr *>(&src), &slen);
			if (n <= 0) break;
			buf[n] = '\0';
			char ip[INET_ADDRSTRLEN]{};
			if (!inet_ntop(AF_INET, &src.sin_addr, ip, sizeof ip)) continue;
			std::string pkt(buf);
			if (pkt.rfind("DECHE_LAN_V1|", 0) != 0) continue;
			std::vector<std::string> parts;
			size_t pos = 0;
			while (pos <= pkt.size()) {
				size_t sep = pkt.find('|', pos);
				if (sep == std::string::npos) { parts.push_back(pkt.substr(pos)); break; }
				parts.push_back(pkt.substr(pos, sep - pos));
				pos = sep + 1;
			}
			if (parts.size() < 6) continue;
			LanRoom r;
			r.port = uint16_t(atoi(parts[1].c_str()));
			r.players = unsigned(atoi(parts[2].c_str()));
			r.max_players = unsigned(atoi(parts[3].c_str()));
			r.map_mode = unsigned(atoi(parts[4].c_str()));
			r.host_name = parts[5];
			r.ip = ip;
			r.seen_ms = now;
			if (!r.port) continue;
			bool updated = false;
			for (auto &cur : g_lan_rooms) {
				if (cur.ip == r.ip && cur.port == r.port) { cur = r; updated = true; break; }
			}
			if (!updated) g_lan_rooms.push_back(r);
		}
	}
	g_lan_rooms.erase(std::remove_if(g_lan_rooms.begin(), g_lan_rooms.end(),
		[now](const LanRoom &r) { return now - r.seen_ms > 4000; }), g_lan_rooms.end());
	return g_lan_rooms;
}

} // namespace bb
