#pragma once

#include "ui/imgui_user.hpp"

#include <idpool.hpp>

#include "legacy/strings.hpp"
#include "legacy/scenario.hpp"
#include "engine/assets.hpp"

#include "external/imfilebrowser.h"
#include "external/imgui_memory_editor.h"

#include "game.hpp"
#include "ui/fullscreenmenu.hpp"
#include "ui/align.hpp"

#include <SDL2/SDL_rect.h>

#include <cstdint>

#include <initializer_list>
#include <map>
#include <set>
#include <vector>

/**
 * Wrappers to make ImGui:: calls less tedious
 */

namespace aoe {

class Assets;
class Engine;

// routines for blitting graphics directly to background drawlist
void FillRect(float x0, float y0, float x1, float y1, SDL_Color col);
void DrawLine(float x0, float y0, float x1, float y1, SDL_Color col);
void DrawBorderInv(float x0, float y0, float x1, float y1, const BackgroundColors &bkgcol);
void DrawBorder(float x0, float y0, float x1, float y1, const BackgroundColors &bkgcol);

void DrawTextWrapped(const std::string&);

void DrawFullscreenMenu(ui::FullscreenMenu &mm, Audio &sfx, Assets &ass);
//void DrawFullscreenMenu(ui::FullscreenCustomMenu &mm, Audio &sfx, Assets &ass);

namespace ui {

bool chkbox(const char *s, bool &b);
bool combo(const char *label, int &idx, const std::vector<std::string> &lst, int popup_max_height_in_items=-1);

// undef from Win32 GDI
#undef DrawText
void DrawText(const SDL_Rect &bnds, const char *str, ImU32 col, TextHalign halign, bool vmiddle);
void DrawTextShadow(const SDL_Rect &bnds, const char *str, ImU32 col, TextHalign halign, bool vmiddle, int margin=2, ImU32 bgcol=IM_COL32_BLACK);

void str(const char*, TextHalign ha, bool wrap);

class Frame final {
	bool open, active;
public:
	Frame();
	~Frame();

	bool begin(const char *name, ImGuiWindowFlags flags=0);
	bool begin(const char *name, bool &p_open, ImGuiWindowFlags flags=0);
	void close();

	/** Like str but with a background color. */
	void str2(const std::string&, TextHalign ha=TextHalign::left, const ImVec4 &bg=ImVec4(0, 0, 0, 1), bool wrap=true);
	void str2(const char*, TextHalign ha=TextHalign::left, const ImVec4 &bg=ImVec4(0, 0, 0, 1), bool wrap=true);
	void txt2(StrId, TextHalign ha=TextHalign::left, const ImVec4 &bg=ImVec4(0, 0, 0, 1));

	void str(const std::string&);
	void str(const char*);
	void str(StrId);
	void fmt(const char*, ...);

	bool chkbox(const char*, bool&);
	bool btn(const char*, TextHalign ha=TextHalign::left, const ImVec2 &sz=ImVec2(0, 0));
	bool xbtn(const char*, TextHalign ha=TextHalign::left, const ImVec2 &sz=ImVec2(0, 0)); // like btn, but disabled
	bool xbtn(const char*, const char *tooltip, TextHalign ha=TextHalign::left, const ImVec2 &sz=ImVec2(0, 0)); // like btn, but disabled
	bool combo(const char *label, int &idx, const std::vector<std::string> &lst, int popup_max_height_in_items=-1);

	// typed input fields
	bool scalar(const char *label, int32_t &v, int32_t step=0);
	bool scalar(const char *label, uint32_t &v, uint32_t step=0);
	// like scalar but clamps the passed v
	bool scalar(const char *label, int32_t &v, int32_t step, int32_t min, int32_t max);
	bool scalar(const char *label, uint32_t &v, uint32_t step, uint32_t min, uint32_t max);
	bool text(const char *label, std::string &buf, ImGuiInputTextFlags flags=0);

	void sl(); // SameLine

	constexpr operator bool() const noexcept { return open; }
};

class Child final {
	bool open, active;
public:
	Child();
	~Child();

	bool begin(const char *str_id, const ImVec2 &size, bool border=false, ImGuiWindowFlags extra_flags=0);
	void close();

	constexpr operator bool() const noexcept { return open; }
};

class MenuBar final {
	bool open;
public:
	MenuBar();
	~MenuBar();

	void close();

	constexpr operator bool() const noexcept { return open; }
};

class Menu final {
	bool open;
public:
	Menu();
	~Menu();

	Menu(const Menu&) = delete;
	Menu(Menu&&) noexcept;

	bool begin(const char *str_id);
	void close();

	bool item(const char*);
	bool chkbox(const char*, bool&);
	bool btn(const char*, const ImVec2 &sz=ImVec2(0, 0));

	constexpr operator bool() const noexcept { return open; }
};

class Table final {
	bool open;
public:
	Table();
	~Table();

	bool begin(const char *str_id, int columns, ImGuiTableFlags flags=0);
	void close();

	void row(int id, std::initializer_list<const char*>);

	constexpr operator bool() const noexcept { return open; }
};

class Row final {
	int pos;
public:
	const int size, id;

	Row(int size, int id);
	~Row();

	void next();

	// similar to Frame's functions but these all automagically call next upon return
	void str(const std::string&);
	void str(const char*);
	void strs(std::initializer_list<const char*>);

	void fmt(const char*, ...);

	bool chkbox(const char*, bool&);

	// typed input fields
	bool scalar(const char *label, int32_t &v, int32_t step=0);
	bool scalar(const char *label, uint32_t &v, uint32_t step=0);
	bool text(const char *label, std::string &buf, ImGuiInputTextFlags flags=0);
};

class HSVcol {
	int i;
public:
	HSVcol(int i);
	~HSVcol();
};

enum class PopupType {
	error,
	warning,
	info,
};

class Popup final {
	bool active;
public:
	std::string title;
	std::string description;
	PopupType type;

	Popup(const std::string &description, PopupType type);

	bool show();
};

struct VisualEntity final {
	IdPoolRef ref, imgref;
	float x, y;
	int w, h;
	float s0, t0, s1, t1;
	float z; // used for drawing priority
	bool xflip;

	VisualEntity(IdPoolRef ref, IdPoolRef imgref, float x, float y, int w, int h, float s0, float t0, float s1, float t1, float z, bool xflip) : ref(ref), imgref(imgref), x(x), y(y), w(w), h(h), s0(s0), t0(t0), s1(s1), t1(t1), z(z), xflip(xflip) {}
};

#undef small

struct VisualTile final {
	int tx, ty;
	SDL_Rect bnds;
	bool unexplored;

	VisualTile(int tx, int ty, const SDL_Rect &bnds, bool unexplored)
		: tx(tx), ty(ty), bnds(bnds), unexplored(unexplored) {}
};

void show_player_game_table(ui::Frame &f);
void show_scenario_settings(ui::Frame &f, ScenarioSettings &scn);

enum class HudState {
	start,
	worker,
	buildmenu,
	trainmenu,
};

extern ImDrawList *bkg;
extern ImGuiIO *gui;
extern ImGuiViewport *vp;

// TODO refactor
#ifdef BB_IOS
// Fill [a, b) with a PC dialog texture (repeated), darkened by `shade` (alpha = strength).
void tiled_panel(ImDrawList *dl, io::DrsId id, ImVec2 a, ImVec2 b, float scale, ImU32 shade);
// Player colors used by the touch HUD (index = display color 1..8).
ImU32 hud_player_color(unsigned color);
#endif

class MobileSmoke;
class UICache final {
	friend class MobileSmoke;
	std::vector<std::string> civs;
	Engine *e;
	std::vector<VisualEntity> entities, entities_deceased;
	std::vector<VisualEntity> particles; // recycle for 'visual particle'
	std::vector<IdPoolRef> selected;
	std::vector<VisualTile> display_area;
	float left, top, scale;
	std::string btnsel;

	std::vector<ImageSet> t_imgs;
	ImGui::FileBrowser fd; // for scn or cpx
	ImGui::FileBrowser fd2; // for saving scn or cpx
	io::Scenario scn;
	ScenarioEditor scn_edit;
	Game scn_game;
	MemoryEditor mem;
	SDL_Rect gmb_top, gmb_bottom; // game menu bars
	bool select_started, multi_select, btn_left, cam_centered = false;
	int build_menu;
	int place_type = -1; // building chosen in the build menu, waiting for a tap on the map
	int mobile_panel = 0;
	unsigned confirm_slot = 0;
	size_t portrait_start = 0;
	// Build menu card row: scroll offset and glide speed (logical px), a card index to
	// glide to the left edge (-1: none) and a pending "show more" press.
	float build_scroll = 0, build_fling = 0;
	int build_target = -1;
	bool build_next = false;
	unsigned train_page = 0;
	unsigned tech_page = 0;
	unsigned dip_page = 0;
	std::string feedback, cheat_msg, chat_toast;
	char cheat_buf[96]{};
	int cheat_page = 0;
	bool cheat_focus_requested = false, cheat_run_requested = false;
	char chat_buf[160]{};
	size_t last_chat_seen = 0;
	unsigned feedback_until = 0, chat_toast_until = 0;
	std::vector<uint8_t> ui_fog;
	unsigned ui_fog_tick = 0;
	uint8_t fog_at(int x, int y) const;
	bool notify(const char *message, bool ok = false);
	float start_x, start_y;
public:
	HudState state;

	UICache();

	std::optional<Entity> first_selected_entity();
	std::optional<Entity> first_selected_building();
	std::optional<Entity> first_selected_worker();

	bool try_select(EntityType type, unsigned playerid);
	bool find_idle_villager(unsigned playerid);
	bool bb_action(int action);
	void focus_map(float x, float y);

	void load();

	void idle(Engine &e);
	void idle_game();
	void idle_editor(Engine &e);
	void show_multiplayer_game();

	void try_kill_first_entity();

	void show_world();

	void show_mph_tbl(Frame&);
	void show_editor_scenario();

	void show_hud_selection(float left, float top, float menubar_h);
	void show_mobile_hud();

	void str2(const ImVec2 &pos, const char *text, bool invert=false);
	void strnum(const ImVec2 &pos, int v);

	void str_scream(const char *txt);

	const gfx::ImageRef &imgtile(uint8_t v);

	void set_scn(io::Scenario&);

	void try_open_build_menu();

	void show_debug(bool &open);
private:
	void play_sfx(SfxId id, int loops=0);
	void draw_tile(uint8_t id, uint8_t h, int x, int y, const ImVec2 &size, ImU32 col, bool clickable = true);
	void show_terrain();
	/** Show user selected entities. */
	void show_selections();
	void show_entities();
	void show_particles();

	void load_entities();

	void game_mouse_process();
	void mouse_left_process();
	void select_at(float mx, float my, bool select_area);
	// Double tap: every own unit on screen of the tapped unit's kind.
	bool select_same_type(float mx, float my);
	void mouse_right_process();
	void command_at(float mx, float my);
	bool valid_site(EntityType type, int tx, int ty);
	bool tile_at(float mx, float my, int &tx, int &ty, bool allow_unexplored = false);
	void place_building(float mx, float my);
#ifdef BB_IOS
	// --- mobile orders (ui/mobile-orders.cpp) ---
	// Render-side smoothing: the simulation moves units 30 times a second, the
	// screen refreshes at 60-120 Hz. Draw units between their last two positions.
	struct Smooth { float px, py, tx, ty; unsigned t, dt, seen; };
	std::map<IdPoolRef, Smooth> smooth;
	unsigned smooth_frame = 0;
	ImVec2 smooth_pos(const Entity &ent);
	void smooth_prune();
	// Order feedback drawn on the ground: where units go, or what they act on.
	enum class MarkerKind { move, attack, work, rally };
	struct Marker { float x, y; unsigned t; MarkerKind kind; IdPoolRef target; };
	std::vector<Marker> markers;
	void add_marker(float tx, float ty, MarkerKind kind, IdPoolRef target = invalid_ref);
	void show_markers();
	// PC sounds for game events, and the terrain ambience (hud.cpp).
	void play_events();
	void ambience();
	unsigned sound_match = ~0u;
	unsigned host_ages_tick = 0;
	std::array<uint8_t, MAX_PLAYERS> host_ages{};
	uint32_t sound_since = 0, attack_alert = 0, ambient_next = 0, ambient_start = 0;
	int ambient_ch = -1;
	uint8_t heard_age = 0;
	TechMask heard_techs{};
	// Rally points: a building's flag, where its newly trained units walk to.
	struct Rally { float x, y; IdPoolRef target; };
	std::map<IdPoolRef, Rally> rally;
	std::set<IdPoolRef> known_units;
	bool known_ready = false;
	unsigned rally_ticks = ~0u; // bb::match_serial() of the match the rally state belongs to
	bool try_set_rally(float mx, float my, const Entity *hit);
	void apply_rally();
	void show_rally();
	// Selected units a drag can start from (touch "drag to command").
	void publish_order_sources();
	void show_order_drag();
#endif

	bool menu_btn(ImTextureID tex, const Assets &a, const char *lbl, float x, float scale, bool small);
	bool frame_btn(const BackgroundColors &col, const char *lbl, float x, float y, float w, float h, float scale, bool invert=false);

	void collect(std::vector<IdPoolRef> &refs, const SDL_Rect &area, bool filter=true);
	void collect(std::vector<IdPoolRef> &refs, float mx, float my, bool filter=true);
	IdPoolRef nearest_tap_target(float mx, float my, float radius) const;

	void image(const gfx::ImageRef &ref, float x, float y, float scale);

	unsigned player_index() const;
	unsigned display_color(unsigned pid) const;
};

}

}
