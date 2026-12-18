#pragma once

#include <array>
#include <atomic>
#include "localization.hpp"
#include "net/net.hpp"

#include "async.hpp"
#include "engine/audio.hpp"
#include "engine/sdl.hpp"
#include "game.hpp"
#include "world/pc_maps.hpp"
#include "server.hpp"
#include "ui.hpp"
#include "engine/keyctl.hpp"

#include "ctpl_stl.hpp"

#include "debug.hpp"
#include "engine/assets.hpp"
#include "engine/font.hpp"
#include "engine/ini.hpp"
#include "engine/menu.hpp"

#include <queue>
#include <deque>
#include <mutex>
#include <string>
#include <vector>
#include <condition_variable>

namespace aoe {

class Engine;

class Config final {
	Engine &e;
public:
	std::string path, game_dir, username;
	bool autostart;
	UiLanguage language = UiLanguage::Vietnamese;
	double music_volume, sfx_volume;
	int pace = 1, map_size = 11, opponents = 1, difficulty = 1, civilization = 0;
	int map_mode = 0, random_map = 3, random_size = 1, team_mode = 0, player_color = 0;
	int player_start_age = 1, ai_start_age = 1;
	int victory_mode = 0, score_target = 900, time_years = 9000;
	int brightness = 1;
	int hud_text = 1; // in-game HUD text size: 0..4 = 85%..145%
	bool sharp_pixels = true; // even, crisp magnification of the pixel art (imgui_impl_opengl3)
	unsigned last_sector = 0; // 1..8, zero before the first random match
	unsigned match_seed();
	std::array<unsigned, MAX_PLAYERS> match_teams(unsigned n, unsigned seed) const;
	int custom_teams[8] = {1, 2, 3, 4, 5, 6, 7, 8};
	bool rich_start = false, reveal_map = true, fog_of_war = false, full_light = false, death_match = false;
	unsigned map_tiles() const {
		static constexpr unsigned sizes[] = {72, 120, 168, 250};
		return map_mode == 1 ? sizes[unsigned(random_size) % 4] : pc_maps[unsigned(map_size) % pc_map_count].size;
	}

	static constexpr uint32_t magic = 0x06ce09f6;

	Config(Engine&);
	Config(Engine&, const std::string&);
	~Config();

	void reset();

	ipStatus load(const std::string&);
	void save(const std::string&);
};

enum class EngineAsyncTask {
	server_started = 1 << 0,
	client_connected = 1 << 1,
	game_stopped = 1 << 2,
	multiplayer_started = 1 << 3,
	set_username = 1 << 5,
	player_mod = 1 << 6,
	new_game_data = 1 << 7,
};

class EngineView;

extern MenuState next_menu_state;

// TODO make engine view that wraps eng and m_eng magic
// TODO split async?
// TODO split ui
class Engine final {
	Net net;

	bool show_demo, show_debug, font_scaling;
	int connection_mode;
	unsigned short connection_port;
	char connection_host[256]; // 253 according to https://web.archive.org/web/20190518124533/https://devblogs.microsoft.com/oldnewthing/?p=7873
	MenuState menu_state;

	// multiplayer_host
	bool multiplayer_ready;
	bool m_show_menubar;

	std::string chat_line;
	std::deque<std::string> chat;
	std::mutex m, m_async, m_ui;
	std::unique_ptr<IServer> server;
	std::unique_ptr<IClient> client;
	std::thread server_thread;
	std::condition_variable cv_server_start;
	ctpl::thread_pool tp;

	IdPool<UI_Task> ui_tasks;
	int ui_mod_id;
	std::queue<ui::Popup> popups, popups_async;
	IdPoolRef tsk_start_server;
	std::queue<std::string> chat_async;

	unsigned async_tasks;
	std::atomic<bool> running;

	bool scroll_to_bottom;

	std::string username;
	std::string username_async;

	NetPlayerControl playermod_async;

	ImGui::FileBrowser fd, fd2;
public:
	Audio sfx;
private:
	int music_id;
	bool music_on;
	float music_volume;
	bool sfx_on;
	float sfx_volume;

	std::string game_dir;

	Debug debug;
	Config cfg;

	SDL *sdl;
	bool is_fullscreen;
#if _WIN32
	bool is_clipped;
#endif
	std::unique_ptr<gfx::GL> m_gl;

	std::unique_ptr<Assets> assets;
	bool assets_good;
	// TODO move this to a game class or smth
	bool show_chat;
	bool m_show_achievements;
	bool show_timeline;
	bool show_diplomacy;

	GLuint vbo;
	int vsync_mode, vsync_idx;

	float cam_x, cam_y;
	static constexpr float cam_speed = 400.0f;

	GameView gv;
	int tw, th;
	ClientView cv;

	float player_tbl_y;
	ui::UICache ui;

	friend Debug;
	friend Config;
	friend EngineView;
	friend ui::UICache;
	friend class ui::MobileSmoke;
public:
	GLuint texture1, texture_world=0, texture_units=0, texture_units2=0;
	ImTextureID image_texture(IdPoolRef id) const {
		return (id.first & gfx::units2_sheet) ? (ImTextureID)texture_units2 :
			(id.first & gfx::units_sheet) ? (ImTextureID)texture_units :
			(id.first & gfx::world_sheet) ? (ImTextureID)texture_world : tex1;
	}
	ImTextureID tex1;
	Assets *assets_ptr() const { return assets.get(); }

	Engine();
	~Engine();

	int mainloop();

	gfx::GL &gl();
	Assets &gamedata() { return *assets.get(); }
private:
	static constexpr float frame_height = 0.9f, player_height = 0.55f, frame_margin = 0.075f;

	void cfg_init();

	void key_tapped(SDL &sdl, GameKey k);
	void eventloop(SDL&, gfx::GLprogram&, GLuint);

	void kbp_game(GameKey k);
	void kbp_down(GameKey k);

	void idle();
	void idle_async();
	void idle_game();

	void goto_menu(MenuState);

	void cam_reset();

	void verify_game_data(const std::string &path);
	void set_game_data();

	void display(gfx::GLprogram &prog, GLuint vao);
	void display_ui_tasks();
	void show_init();
	void show_mobile_home();
	bool mobile_home_active() const;
	void show_gameover();

	void show_singleplayer_host();

	void multiplayer_set_localhost();
	void show_multiplayer_menu();
	// TODO extract as HUD
	void show_multiplayer_host();
	void show_mph_cfg(ui::Frame&);
	void show_mph_chat(ui::Frame&);
	void show_chat_line(ui::Frame&);

	void quit_game(MenuState next);

	void show_multiplayer_achievements();
	void show_multiplayer_diplomacy();
	bool show_achievements(ui::Frame&, bool bkg=false);

	void show_general_settings();
	void show_menubar();

	void start_server(uint16_t port, MatchMode mode = MatchMode::Online, int save_slot = 0);
	void stop_server();
	void stop_server_now(IdPoolRef ref=invalid_ref);

	void start_singleplayer_game();
public:
	void bb_quick_game();
	void bb_load_game(int slot = 0);
	void bb_quick_tick();
private:
	int bb_quick_stage = 0;
	int bb_save_slot = 1;
	unsigned bb_quick_frames = 0;
	bool bb_loading_save = false, bb_load_failed = false, bb_quick_cheats = false;
	uint32_t bb_load_started = 0;
	std::atomic<bool> bb_loading_data{false};
	std::string bb_data_error;
	GLuint bb_menu_texture = 0;
	int bb_menu_width = 0, bb_menu_height = 0;

	void start_client(const char *host, uint16_t port);
	void start_client_now(const char *host, uint16_t port, UI_TaskInfo &info);

	void reserve_threads(int n);

public:
	void trigger_async_flags(unsigned f);
	void trigger_async_flags(EngineAsyncTask t) { trigger_async_flags((unsigned)t); }

	void open_help();
private:
	void goto_multiplayer_menu();
	void start_multiplayer_game();

	void set_background(io::DrsId);

	void draw_background_border();
	void guess_font_paths();

	bool locked_settings() const noexcept;
	bool capture_keys() const noexcept;

	ImVec2 tilepos(float x, float y, float left=0, float top=0, int h=0);
	// Plays a world sound at tile (x, y): full volume on screen, fading out within half a
	// screen past the edge, silent beyond, and panned by where it is on screen.
	void play_sfx_at(SfxId id, float x, float y);
	// PC sounds (empires.dat ids, see world/pc_sounds.hpp): one of the sound's wavs, picked
	// by its percentages as the PC does; the same sound is not restarted within 70 ms.
	int play_dat(int sound, SfxPriority prio=SfxPriority::high, float gain=1.f, float pan=0.f, int ms=-1);
	void play_dat_at(int sound, float x, float y, SfxPriority prio=SfxPriority::medium);
private:
	// gain and pan of a world sound at tile (x, y); false when it is too far to hear
	bool sound_place(float x, float y, float &gain, float &pan);
	std::array<std::atomic<uint32_t>, 256> dat_last{};
public:
	void push_error(const char *func, const std::string &msg);
	void push_error(const std::string &msg);
	void push_error(const char *func, SocketError &err);

	// API for asynchronous tasks
	UI_TaskInfo ui_async(const std::string &title, const std::string &desc, unsigned steps, TaskFlags flags=TaskFlags::all);
	bool ui_async_stop(IdPoolRef);
	bool ui_async_stop(UI_TaskInfo &tsk) { return ui_async_stop(tsk.get_ref()); }

	void ui_async_set_desc(UI_TaskInfo &info, const std::string &s);
	void ui_async_set_total(UI_TaskInfo &info, unsigned total);
	void ui_async_next(UI_TaskInfo &info);
	void ui_async_next(UI_TaskInfo &info, const std::string &s);

	void trigger_server_started();
	void trigger_client_connected();
	void trigger_multiplayer_stop();
	void trigger_username(const std::string&);
	void trigger_playermod(const NetPlayerControl&);

	bool is_hosting();

	void add_chat_text(const std::string &s);

	std::string txt(StrId id);
};

extern Engine *eng;
extern std::mutex m_eng;

class EngineView final {
	std::unique_lock<std::mutex> lk;
public:
	EngineView();

	void trigger_async_flags(EngineAsyncTask t);
	void goto_menu(MenuState ms);
	void play_sfx(SfxId id, int loops=0);
	void play_sfx_at(SfxId id, float x, float y);
	void play_dat_at(int sound, float x, float y);
};

}
