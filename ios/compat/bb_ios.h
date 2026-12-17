/* iOS glue for the Age of Empires remake: paths, fonts, UI scaling, touch. */
#pragma once

#include <string>
#include <vector>
#include <SDL2/SDL.h>

namespace bb {

struct LanRoom {
	std::string host_name, ip;
	uint16_t port = 0;
	unsigned players = 0, max_players = 0, map_mode = 0;
	uint64_t seen_ms = 0;
};
std::string local_ip();
void advertise_lan(bool active, const std::string &host_name, uint16_t port,
                   unsigned players, unsigned max_players, unsigned map_mode);
std::vector<LanRoom> poll_lan_rooms();

// Call first thing in main(): SDL hints, working directory, log file.
void init();

// Folder visible in the Files app ("On My iPhone > Đế Chế").
const std::string &documents();
static constexpr int max_save_slots = 12;
std::string save_game_path(int slot = 1, bool for_read = false);
std::string online_save_game_path(int slot);
bool has_save_game(int slot = 0);

// First folder under Documents that looks like an AoE / RoR install, or "".
std::string find_game_dir();
void import_game_data(bool force = false);
const std::string &data_import_status();
bool extract_game_zip(const std::string &input, const std::string &output, std::string &error);
bool render_smoke_frame(bool ready, const std::string &error, bool in_game);
void render_smoke_input();

// Path of a font: the player's copy of the original font if present
// (Documents/Fonts or the game folder), else a free font shipped in the app.
std::string font(const char *original, const char *fallback);

// After ImGui_ImplSDL2_NewFrame(): make the UI at least 600 logical px tall,
// like the original 800x600 game, and keep the touch mapping in sync.
void frame(SDL_Window *win);

// Touch handling. Returns true when the event was consumed (finger events);
// synthesized mouse events are pushed into SDL's queue.
bool event(SDL_Event &ev, SDL_Window *win);
void tick(SDL_Window *win);

// Called every frame while a game is shown: enables pinch zoom.
void game_frame();
void reset_game_controls();

// Draw the on-screen touch buttons (call while a game is shown, inside the ImGui frame).
void begin_controls();
float touch_logical_scale();
bool touch_target(int action, float x, float y, float w, float h);
void map_target(float x, float y, float width, float height);
bool take_map_position(float &x, float &y);
// A one-finger tap on the map. double_tap is set when it is the second tap
// of a quick pair on the same spot (select every unit of that type on screen).
bool take_tap(float &x, float &y, bool *double_tap = nullptr);
// Floating HUD pieces that should swallow touches (logical px, this frame only).
void ui_rect(float x, float y, float w, float h);
// Normalized centre of the touch target registered for action in the last frame.
bool target_center(int action, float &x, float &y);
// Drag to command: each frame the game publishes the screen boxes of the selected
// own units. A drag that starts on one of them and ends on the map is an order.
// Increases each time a match starts (new or loaded).
unsigned match_serial();
void clear_order_sources();
void order_source(float x, float y, float w, float h);
bool take_order(float &x, float &y);                          // drag released on the map
bool order_drag(float &x0, float &y0, float &x1, float &y1);  // drag in progress
// Same, for the first target whose action lies in [lo, hi).
bool target_center_range(int lo, int hi, float &x, float &y);
// Normalized screen point at fraction (fx, fy) of the minimap.
bool map_point(float fx, float fy, float &x, float &y);
int building_preview(float &x, float &y);
int take_build_drop(float &x, float &y);
void arm_selection(bool enabled);
bool selection_armed();
bool take_selection(SDL_Rect &area, bool &workers_only);
void overlay();

// Screen rectangles of the game's top and bottom bars (logical px), so a drag
// that starts on them is not taken as a camera pan.
void hud_rects(int tx, int ty, int tw, int th, int bx, int by, int bw, int bh);

enum Action {
	idle = 1, home, army, clear, pause, quit, center_camera, train_worker, train_soldier,
	house, barracks, wood, food, gold, stone, granary, storage, advance, equip,
	box_workers, build_menu, gather_menu, overview, leave_menu, back, find_barracks, more_units, more_buildings, music_toggle,
	market, farm, range, stable, temple, academy, siege, government, dock, tower, wall, extra_center, wonder, hunt, more_recruits, save_game, gate, more_techs,
	diplomacy_menu, scores_menu, cycle_speed, cycle_stance, delete_ent, cheat_menu, chat_menu, repair, deselect,
	build_page_0 = 60, save_slot_1 = 70, trade_wood = 85, trade_food, trade_stone,
	recruit = 100, research_tech = 200, ally_toggle = 300, tribute = 320, play_taunt = 360, portrait = 400,
	cheat_choice_0 = 900, cheat_prev = 940, cheat_next, cheat_close, cheat_focus, cheat_run
};
int take_action();
// Report whether an action could be carried out (7 is retried for a while).
void action_done(int action, bool ok);

// Camera pan requested by a one- or two-finger drag since the last call (logical px).
void take_pan(float &dx, float &dy);

// Horizontal swipe on the build-menu cards since the last call (logical px, finger
// direction), and the release speed in px/s when the finger has just flicked (else 0).
void take_strip_scroll(float &dx, float &fling);

void open_url(const char *url);

// <game>/data/<name> if it exists (any letter case), else <game>/data/<alt>.
// EGOPlay-style installs merge Border/Terrain/graphics into graphic.drs.
std::string drs_path(const std::string &game, const char *name, const char *alt);

}
