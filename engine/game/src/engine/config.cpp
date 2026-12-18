#include "../engine.hpp"
#include "../localization.hpp"

#include <cstdint>
#include <algorithm>
#include <random>

#include <iostream>
#include <fstream>
#include <string>

#include "ini.hpp"

#include "../debug.hpp"

#define DEFAULT_GAME_DIR "C:\\Program Files (x86)\\Microsoft Games\\Age of Empires"

namespace aoe {

Config::Config(Engine &e) : Config(e, "") {}

Config::Config(Engine &e, const std::string &s)
	: e(e), path(s),
#if _WIN32
	game_dir(DEFAULT_GAME_DIR),
#else
	game_dir(),
#endif
	username()
	, autostart(false), music_volume(0.3), sfx_volume(0.7)
{
}

Config::~Config() {
	if (!path.empty())
		save(path);
}

unsigned Config::match_seed() {
	unsigned seed = std::random_device{}() ^ unsigned(SDL_GetPerformanceCounter());
	if (map_mode == 1) {
		// Reproducible terrain; avoid starting twice in the same island sector.
		if (1u + seed%8u == last_sector) seed ^= 1u + (seed/8u)%7u;
		last_sector = 1u + seed%8u;
		save(path.empty() ? "config.ini" : path);
	}
	return seed;
}

std::array<unsigned, MAX_PLAYERS> Config::match_teams(unsigned n, unsigned seed) const {
	std::array<unsigned, MAX_PLAYERS> teams{};
	n = std::min(n, unsigned(teams.size()));
	for (unsigned i = 1; i < n; ++i) {
		if (team_mode == 5) teams[i] = unsigned(std::clamp(custom_teams[i-1], 1, 8));
		else if (team_mode == 4) teams[i] = 1 + (i-1)%std::min(3u, n-1);
		else if (team_mode >= 1 && team_mode <= 3) teams[i] = 1 + (i-1)%(team_mode+1);
		else teams[i] = i;
	}
	if (team_mode == 4 && n > 2)
		std::shuffle(teams.begin()+1, teams.begin()+n, std::mt19937(seed));
	return teams;
}

void Config::reset() {
	pace = 1;
	player_start_age = ai_start_age = 1;
	victory_mode = 0; score_target = 900; time_years = 9000;
	language = UiLanguage::Vietnamese;
	set_ui_language(language);
	path.clear();
	game_dir.clear();
	autostart = false;
	music_volume = sfx_volume = SDL_MIX_MAXVOLUME;
}

ipStatus Config::load(const std::string &path) {
	ZoneScoped;
	player_start_age = ai_start_age = 1;
	victory_mode = 0; score_target = 900; time_years = 9000;
	language = UiLanguage::Vietnamese;
	set_ui_language(language);
	IniParser ini(path.c_str());
	if (!ini.exists()) {
		perror(path.c_str());
		return ipStatus::not_found;
	}

	ini.try_get("legacy", "game_directory", game_dir);
#if _WIN32
	if (game_dir == "") {
		// try to autodetect
		game_dir = DEFAULT_GAME_DIR;
	}
#endif

	autostart = ini.get_or_default("", "autostart", false);
	std::string language_code;
	if (ini.try_get("", "ui_language", language_code) == ipStatus::ok)
		language = parse_ui_language(language_code);
	else if (ini.get_or_default("", "english_ui", false))
		language = UiLanguage::English;
	set_ui_language(language);
	ini.try_get("", "username", username);
	double choice = 0;
	if (ini.try_clamp("match", "pace", choice, 0, 2) == ipStatus::ok) pace = (int)choice;
	if (ini.try_clamp("match", "pc_map", choice, 0, pc_map_count-1) == ipStatus::ok) map_size = (int)choice;
	if (ini.try_clamp("match", "map_mode", choice, 0, 2) == ipStatus::ok) map_mode = (int)choice;
	if (ini.try_clamp("match", "random_map", choice, 0, 9) == ipStatus::ok) random_map = (int)choice;
	if (ini.try_clamp("match", "random_size", choice, 0, 3) == ipStatus::ok) random_size = (int)choice;
	if (ini.try_clamp("match", "team_mode", choice, 0, 5) == ipStatus::ok) team_mode = (int)choice;
	if (ini.try_clamp("match", "player_start_age", choice, 0, 5) == ipStatus::ok) player_start_age = int(choice);
	if (ini.try_clamp("match", "ai_start_age", choice, 1, 5) == ipStatus::ok) ai_start_age = int(choice);
	if (ini.try_clamp("match", "victory_mode", choice, 0, 2) == ipStatus::ok) victory_mode = int(choice);
	if (ini.try_clamp("match", "score_target", choice, 1, ScoreGoal::max_points) == ipStatus::ok) score_target = int(choice);
	if (ini.try_clamp("match", "time_years", choice, 3000, 15000) == ipStatus::ok &&
	    ScoreGoal{ScoreMode::time, unsigned(choice)}.valid()) time_years = int(choice);
	if (ini.try_clamp("match", "color", choice, 0, 8) == ipStatus::ok) player_color = (int)choice;
	if (ini.try_clamp("match", "last_sector", choice, 0, 8) == ipStatus::ok) last_sector = unsigned(choice);
	if (ini.try_clamp("match", "brightness", choice, 0, 2) == ipStatus::ok) brightness = int(choice);
	if (ini.try_clamp("match", "hud_text", choice, 0, 4) == ipStatus::ok) hud_text = int(choice);
	// v1.0.80 used team_0..7 and encoded Random/Custom as 2/3, not 4/5.
	const bool old_teams = ini.try_clamp("match", "team_0", choice, 1, 8) == ipStatus::ok &&
		ini.try_clamp("match", "team0", choice, 1, 8) != ipStatus::ok;
	if (old_teams && (team_mode == 2 || team_mode == 3)) team_mode += 2;
	for (int i = 0; i < 8; ++i) {
		const auto key = (old_teams ? "team_" : "team") + std::to_string(i);
		if (ini.try_clamp("match", key.c_str(), choice, 1, 8) == ipStatus::ok) custom_teams[i] = int(choice);
	}
	if (ini.try_clamp("match", "opponents", choice, 1, 7) == ipStatus::ok) opponents = (int)choice;
	if (ini.try_clamp("match", "difficulty", choice, 0, 2) == ipStatus::ok) difficulty = (int)choice;
	if (ini.try_clamp("match", "civ", choice, 0, 15) == ipStatus::ok) civilization = (int)choice;
	rich_start = ini.get_or_default("match", "rich_start", false);
	reveal_map = ini.get_or_default("match", "reveal_map", true);
	sharp_pixels = ini.get_or_default("match", "sharp_pixels", true);
	fog_of_war = ini.get_or_default("match", "fog_of_war", ini.get_or_default("match", "fog", false));
	// Matches now start with the whole map shown and no fog. Older configs saved the
	// previous defaults, so switch them once; the toggles still change it afterwards.
	if (!ini.get_or_default("match", "map_view_v2", false)) { reveal_map = true; fog_of_war = false; }
	full_light = ini.get_or_default("match", "full_light", false);
	death_match = ini.get_or_default("match", "death_match", false);


	const char *section = "audio";
	Audio &sfx = e.sfx;

	ini.try_get(section, "music_main_menu", sfx.jukebox[MusicId::menu]);
	ini.try_get(section, "music_victory", sfx.jukebox[MusicId::success]);
	ini.try_get(section, "music_defeat", sfx.jukebox[MusicId::fail]);
	ini.try_get(section, "music_gameplay", sfx.jukebox[MusicId::game]);

	sfx.load(ini);

	section = "font";

#define fnt_load(key, f) do {if (ini.try_clamp(section, key, v, pt_min, pt_max) == ipStatus::ok) fnt.f.pt = v; } while(0)

	double v;
	fnt_load("default_pt", arial);
	fnt_load("title_pt", copper2);
	fnt_load("heading_pt", copper);

	return ipStatus::ok;
}

void Config::save(const std::string &path) {
	ZoneScoped;
	IniParser ini(NULL);

	ini.add_cache("legacy", "game_directory", game_dir);
	ini.add_cache("", "autostart", autostart);
	ini.add_cache("", "ui_language", std::string(ui_language_code(language)));
	ini.add_cache("", "username", username);
	ini.add_cache("match", "pace", (double)pace);
	ini.add_cache("match", "civ", (double)civilization);
	ini.add_cache("match", "pc_map", (double)map_size);
	ini.add_cache("match", "map_mode", (double)map_mode);
	ini.add_cache("match", "random_map", (double)random_map);
	ini.add_cache("match", "random_size", (double)random_size);
	ini.add_cache("match", "team_mode", (double)team_mode);
	ini.add_cache("match", "player_start_age", double(player_start_age));
	ini.add_cache("match", "ai_start_age", double(ai_start_age));
	ini.add_cache("match", "victory_mode", double(victory_mode));
	ini.add_cache("match", "score_target", double(score_target));
	ini.add_cache("match", "time_years", double(time_years));
	ini.add_cache("match", "last_sector", double(last_sector));
	ini.add_cache("match", "brightness", double(brightness));
	ini.add_cache("match", "hud_text", double(hud_text));
	ini.add_cache("match", "color", (double)player_color);
	for (int i = 0; i < 8; ++i) {
		char key[8];
		snprintf(key, sizeof key, "team%d", i);
		ini.add_cache("match", key, (double)custom_teams[i]);
	}
	ini.add_cache("match", "opponents", (double)opponents);
	ini.add_cache("match", "rich_start", rich_start);
	ini.add_cache("match", "reveal_map", reveal_map);
	ini.add_cache("match", "sharp_pixels", sharp_pixels);
	ini.add_cache("match", "fog_of_war", fog_of_war);
	ini.add_cache("match", "map_view_v2", true);
	ini.add_cache("match", "full_light", full_light);
	ini.add_cache("match", "death_match", death_match);
	ini.add_cache("match", "difficulty", (double)difficulty);

	const char *section = "audio";
	Audio &sfx = e.sfx;

	ini.add_cache(section, "music_enabled", sfx.is_enabled_music());
	ini.add_cache(section, "sounds_enabled", sfx.is_enabled_sound());

	ini.add_cache(section, "music_volume", sfx.get_music_volume(), 2);
	ini.add_cache(section, "sounds_volume", sfx.get_sound_volume(), 2);

	ini.add_cache(section, "music_main_menu", sfx.jukebox[MusicId::menu]);
	ini.add_cache(section, "music_victory", sfx.jukebox[MusicId::success]);
	ini.add_cache(section, "music_defeat", sfx.jukebox[MusicId::fail]);
	ini.add_cache(section, "music_gameplay", sfx.jukebox[MusicId::game]);

	section = "font";

	ini.add_cache(section, "default_pt", fnt.arial.pt, 1);
	ini.add_cache(section, "default_path", fnt.arial.path);
	ini.add_cache(section, "title_pt", fnt.copper2.pt, 1);
	ini.add_cache(section, "title_path", fnt.copper2.path);
	ini.add_cache(section, "heading_pt", fnt.copper.pt, 1);
	ini.add_cache(section, "heading_path", fnt.copper.path);

	ini.write_file(path.c_str());
}

}
