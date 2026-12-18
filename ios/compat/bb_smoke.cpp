#include "../../engine/game/src/localization.hpp"
#include "bb_ios.h"

#if !defined(__APPLE__)
#include "bb_gl.h"
#include <imgui_internal.h>
#include "../../engine/game/src/engine.hpp"
#include "../../engine/game/src/world/pc_rules.hpp"
#include "../../engine/game/src/world/pc_sounds.hpp"
#define MINIZ_HEADER_FILE_ONLY
#include <miniz.c>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <vector>

namespace aoe::ui {
class MobileSmoke {
public:
	static void provision() {
		eng->cfg.rich_start = true;
		// The scouting and fog checks need unexplored terrain; matches now default to a revealed map.
		eng->cfg.reveal_map = false;
		eng->cfg.fog_of_war = true;
	}
	static void largeMatch() {
		eng->cfg.map_size = 12; // Birth of Rome
		if (eng->cfg.map_tiles() != 250) throw std::runtime_error("Expected a 250x250 map");
		eng->cfg.civilization = 15;
		eng->cfg.player_color = 2;
		eng->cfg.team_mode = 5;
		eng->cfg.custom_teams[2] = 1;
		eng->cfg.custom_teams[3] = 3;
		eng->cfg.reveal_map = true;
		eng->cfg.fog_of_war = false;
		eng->cfg.opponents = 7;
		eng->cfg.difficulty = 2;
		eng->cfg.rich_start = true;
	}
	static void islandMatch() {
		largeMatch();
		eng->cfg.map_mode=1;
		eng->cfg.random_map=1;
		eng->cfg.random_size=3;
	}
	static void checkAgeChoices(int player, int ai = 0) {
		const auto &cfg = eng->cfg;
		IniParser ini(cfg.path.empty() ? "config.ini" : cfg.path.c_str());
		if (cfg.player_start_age != player || ini.get_or_default("match", "player_start_age", -1.) != player ||
		    (ai && (cfg.ai_start_age != ai || ini.get_or_default("match", "ai_start_age", 0.) != ai)))
			throw std::runtime_error("Independent starting age choices did not persist");
	}
	static unsigned startSector() {
		for (const auto &e : eng->gv.entities)
			if (e.type==EntityType::town_center && e.playerid==eng->cv.playerindex)
				return unsigned(e.x)/(eng->gv.t.w/3) + 3*(unsigned(e.y)/(eng->gv.t.h/3));
		throw std::runtime_error("Missing random map town center");
	}
	static unsigned terrainSignature() {
		auto &t=eng->gv.t;
		unsigned hash=2166136261u;
		for (unsigned y=0;y<t.h;++y) for (unsigned x=0;x<t.w;++x)
			hash=(hash^unsigned(Terrain::tile_type(t.tile_at(x,y))))*16777619u;
		return hash;
	}
	static void checkRestored(unsigned expected) {
		if (eng->bb_save_slot!=12 || eng->gv.players.size()!=3 || eng->gv.players.at(1).init.civ!=0 ||
		    terrainSignature()!=expected)
			throw std::runtime_error("Slot 12 did not restore the previous terrain, civilization and players");
		checkHouse();
	}
	static ImVec2 workerPoint() {
		auto &ui = eng->ui;
		auto size = ImGui::GetIO().DisplaySize;
		for (const auto &v : ui.entities) {
			const auto &unit = eng->gv.get(v.ref);
			if (unit.playerid != eng->cv.playerindex || !is_worker(unit.type)) continue;
			float x = v.x+v.w*.5f, y = v.y+v.h*.5f;
			if (y < .16f*size.y || y > .69f*size.y) continue;
			std::vector<IdPoolRef> hit;
			ui.collect(hit,x,y);
			if (hit.empty() || hit.front() == unit.ref) return ImVec2(x/size.x,y/size.y);
		}
		throw std::runtime_error("No villager to tap");
	}
	// A point on the town center's own artwork, clear of the HUD, that the tap resolver
	// gives to the town center itself.
	static ImVec2 centerPoint() {
		auto &ui = eng->ui;
		auto size = ImGui::GetIO().DisplaySize;
		for (const auto &v : ui.entities) {
			const auto &bld = eng->gv.get(v.ref);
			if (bld.playerid != eng->cv.playerindex || bld.type != EntityType::town_center) continue;
			for (float fy : {.5f, .4f, .6f, .3f, .7f}) for (float fx : {.5f, .4f, .6f, .3f, .7f}) {
				float x = v.x+v.w*fx, y = v.y+v.h*fy;
				if (y < .16f*size.y || y > .69f*size.y || x < .05f*size.x || x > .95f*size.x) continue;
				std::vector<IdPoolRef> hit;
				ui.collect(hit,x,y);
				if (!hit.empty() && hit.front() == bld.ref) return ImVec2(x/size.x,y/size.y);
			}
		}
		throw std::runtime_error("No town center to tap");
	}
	static void checkCenter() {
		const auto &sel = eng->ui.selected;
		if (sel.size()!=1 || eng->gv.get(sel.front()).type != EntityType::town_center)
			throw std::runtime_error("Tapping the town center with a villager selected did not switch the selection");
	}
	static void checkSingle() {
		const auto &sel = eng->ui.selected;
		if (sel.size()!=1 || !is_worker(eng->gv.get(sel.front()).type))
			throw std::runtime_error("Direct villager tap failed");
	}
	// Generate the tap from the exact black diamond artwork, independently
	// of the input resolver so the pre-fix code fails this smoke test.
	inline static IdPoolRef scout = invalid_ref;
	inline static int fog_x = 0, fog_y = 0;
	static ImVec2 fogPoint() {
		checkSingle();
		auto &ui = eng->ui;
		auto &map = eng->gv.t;
		scout = ui.selected.front();
		const auto &unit = eng->gv.get(scout);
		const auto size = ImGui::GetIO().DisplaySize;
		const auto &diamond = ui.imgtile(Terrain::tile_id(TileType::grass, 0));
		float best = 15.f * 15.f;
		ImVec2 tap;
		for (int y = std::max(1,int(unit.y)-15); y < std::min(int(map.h)-1,int(unit.y)+16); ++y)
			for (int x = std::max(1,int(unit.x)-15); x < std::min(int(map.w)-1,int(unit.x)+16); ++x) {
				if (ui.fog_at(x,y) != 0 || !is_dry_land(Terrain::tile_type(map.tile_at(x,y)))) continue;
				const float d = (x-unit.x)*(x-unit.x)+(y-unit.y)*(y-unit.y);
				if (d >= best) continue;
				auto pt = eng->tilepos(x,y,ui.left,ui.top,map.h_at(x,y));
				pt.x = std::round(pt.x)-diamond.hotspot_x+(diamond.bnds.w+1)*.5f;
				pt.y = std::round(pt.y)-diamond.hotspot_y+(diamond.bnds.h+1)*.5f;
				if (pt.x < .23f*size.x || pt.x > .95f*size.x || pt.y < .18f*size.y || pt.y > .69f*size.y) continue;
				std::vector<IdPoolRef> hit;
				ui.collect(hit,pt.x,pt.y);
				if (!hit.empty()) continue;
				bool blocked = false;
				for (const auto &ent : eng->gv.entities) {
					const float radius = ent.is_building() ? entity_info.at(unsigned(ent.type)).size*.5f + .5f : .65f;
					if (ent.is_alive() && std::abs(ent.x-x)<radius && std::abs(ent.y-y)<radius) { blocked=true; break; }
				}
				if (blocked) continue;
				best=d; fog_x=x; fog_y=y; tap=ImVec2(pt.x/size.x,pt.y/size.y);
			}
		if (!fog_x) throw std::runtime_error("No black terrain in range for the scouting smoke test");
		int picked_x, picked_y;
		if (!ui.tile_at(tap.x*size.x,tap.y*size.y,picked_x,picked_y,true) ||
		    picked_x!=fog_x || picked_y!=fog_y)
			throw std::runtime_error("The black diamond cannot be picked for movement");
		if (ui.tile_at(tap.x*size.x,tap.y*size.y,picked_x,picked_y))
			throw std::runtime_error("The black diamond is incorrectly eligible for construction");
		return tap;
	}
	static bool reachedFogPoint() {
		const auto *unit = eng->gv.try_get(scout);
		return unit && std::abs(unit->x-fog_x)<.9f && std::abs(unit->y-fog_y)<.9f && eng->ui.fog_at(fog_x,fog_y)==2;
	}
	static ImVec2 occupiedSite() {
		auto size = ImGui::GetIO().DisplaySize;
		for (const auto &unit : eng->gv.entities) {
			if (unit.playerid != eng->cv.playerindex || unit.type != EntityType::town_center) continue;
			for (const auto &tile : eng->ui.display_area)
				if (tile.tx == (int)unit.x && tile.ty == (int)unit.y)
					return ImVec2((tile.bnds.x+tile.bnds.w*.5f)/size.x,(tile.bnds.y+tile.bnds.h*.5f)/size.y);
		}
		throw std::runtime_error("No visible occupied site");
	}
	static void checkDrag(bool valid) {
		float x,y;
		int tx,ty;
		auto &ui=eng->ui;
		if (bb::building_preview(x,y)!=bb::house || !ui.tile_at(x,y,tx,ty) ||
		    ui.valid_site(EntityType::house,tx,ty)!=valid)
			throw std::runtime_error("Incorrect build preview or position");
	}
	static ImVec2 buildSite(bool tap = true) {
		auto &ui = eng->ui;
		if (tap && ui.place_type != (int)EntityType::house) throw std::runtime_error("House icon did not arm construction");
		auto size = ImGui::GetIO().DisplaySize;
		for (auto &tile : ui.display_area) {
			const float px = tile.bnds.x + tile.bnds.w * .5f;
			const float py = tile.bnds.y + tile.bnds.h * .5f;
			const float x = px/size.x, y = py/size.y;
			int tx, ty;
			// Check the tile the real tap resolver will find, not the iterated sprite bounds.
			if (x>.32f && x<.68f && y>.30f && y<.66f && ui.tile_at(px,py,tx,ty) &&
			    ui.valid_site(EntityType::house,tx,ty))
				return ImVec2(x,y);
		}
		throw std::runtime_error("No buildable tile");
	}
	static void checkHouse() {
		for (const Entity &u : eng->gv.entities)
			if (u.playerid == eng->cv.playerindex && u.type == EntityType::house) return;
		throw std::runtime_error("Touch placement never created a house");
	}
	static void checkMatch() {
		if (!Mix_PlayingMusic() || Mix_VolumeMusic(-1)<=0) throw std::runtime_error("Match soundtrack did not start");
		// PC sounds: base and Rise of Rome wavs from the archives, and the loose terrain files.
		unsigned drs_wavs = 0, loose_wavs = 0;
		for (unsigned i = 0; i < std::size(pc::sound_wavs); ++i)
			if (eng->sfx.has_wav(pc::wav_key(i))) ++(pc::sound_wavs[i].res >= 0 ? drs_wavs : loose_wavs);
		if (!eng->sfx.has_wav(5037) || !eng->sfx.has_wav(5263) || loose_wavs < 15)
			throw std::runtime_error("PC sounds missing");
		printf("[smoke] PC sounds: %u archive wavs, %u terrain files, warning channel %d\n", drs_wavs, loose_wavs,
		       eng->play_dat(pc::sound::attack_warning));
		auto *server = dynamic_cast<Server *>(eng->server.get());
		if (eng->cfg.pace != 1 || !server || server->match_speed() != 1.0)
			throw std::runtime_error("Match must default to 1x");
		printf("[smoke] Default speed %.2fx, %u simulation ticks/second\n", server->match_speed(),DEFAULT_TICKS_PER_SECOND);
		for (const auto &style : pc::buildings)
			for (const auto &era : style)
				for (const auto &model : era) {
					const auto &anim = eng->assets->anim_at((io::DrsId)model.base);
					if (anim.imgs.size() < (model.frame+1)*(anim.dynamic ? MAX_PLAYERS : 1))
						throw std::runtime_error("Missing PC building frame");
				}
		if (old_lang.civ_names.size()!=16 || eng->gv.players.at(1).init.civ!=eng->cfg.civilization)
			throw std::runtime_error("Civilization selection did not reach the match");
		if (eng->gv.t.w != eng->cfg.map_tiles() || eng->gv.players.size() != eng->cfg.opponents + 2u)
			throw std::runtime_error("Match configuration did not reach the client");
		for (unsigned i = 1; i < eng->gv.players.size(); ++i) {
			const unsigned choice = eng->cfg.player_start_age == 0 ? 1u :
			                        unsigned(i == 1 ? eng->cfg.player_start_age : eng->cfg.ai_start_age);
			const auto dev = server->development(i);
			const unsigned age = std::min(choice,4u);
			if (dev.age != age || eng->gv.hud.ages[i] != age || eng->gv.players.at(i).age != age ||
			    (choice == 5 && !dev.learned(Upgrade::tower)))
				throw std::runtime_error("Starting age and research did not reach simulation, HUD and score");
		}
		if (eng->cfg.team_mode==5) {
			if (eng->ui.display_color(1)!=2 || eng->ui.display_color(2)!=1)
				throw std::runtime_error("Color choice did not reach the match");
			for (unsigned i=1;i<=8;++i)
				if (eng->gv.players.at(i).init.team!=unsigned(eng->cfg.custom_teams[i-1]))
					throw std::runtime_error("Custom teams did not reach the match");
		}
	}
	static bool checkSlots() {
		auto &ui=eng->ui;
		for (unsigned i=1;i<=12;++i)
			if (bb::has_save_game(i)) return false; // Never overwrite existing saves.
		for (int i=0;i<12;++i) {
			if (ui.mobile_panel != bb::save_game) ui.bb_action(bb::save_game);
			ui.bb_action(bb::save_slot_1+i);
			if (!bb::has_save_game(i+1) || ui.mobile_panel!=0)
				throw std::runtime_error("Unable to create a distinct save in slot "+std::to_string(i+1));
		}
		ui.bb_action(bb::save_game);
		ui.bb_action(bb::save_slot_1+11);
		if (ui.confirm_slot!=12 || ui.mobile_panel!=bb::save_game)
			throw std::runtime_error("Missing overwrite confirmation");
		return true;
	}
	// at_start: the card row shows the first buildings; otherwise it has scrolled on.
	static void checkStrip(bool at_start) {
		if (eng->ui.mobile_panel!=bb::build_menu)
			throw std::runtime_error("Construction menu closed");
		const float s = eng->ui.build_scroll;
		if (at_start ? s >= 1 : s < 1)
			throw std::runtime_error(at_start ? "Construction row did not scroll back" : "Construction row did not scroll");
	}
	static void checkWorkers() {
		const auto &group = eng->ui.selected;
		if (group.size() != 3) throw std::runtime_error("Touch rectangle expected three villagers, got " + std::to_string(group.size()));
		for (auto ref : group) {
			const Entity &unit = eng->gv.get(ref);
			if (!is_worker(unit.type) || unit.playerid != eng->cv.playerindex)
				throw std::runtime_error("Selection included an invalid villager");
		}
	}
	static void checkResearch() {
		auto *host = dynamic_cast<Server *>(eng->server.get());
		if (!host) throw std::runtime_error("Missing local host");
		const auto pid = eng->cv.playerindex;
		const auto dev = host->development(pid);
		const auto have = host->age_buildings(pid);
		if (have < 2) {
			const std::string expected = aoe::tr("Cần 2 loại nhà khác nhau ở đời ") + std::to_string(dev.age);
			if (dev.seconds || eng->ui.feedback != expected)
				throw std::runtime_error("Age advancement must reject fewer than two distinct building types: " + eng->ui.feedback);
		} else if (!dev.seconds || dev.equipping || dev.project != Upgrade::count) {
			throw std::runtime_error("Age advancement button did not start the age research: " + eng->ui.feedback);
		}
	}
	static void checkOverview(bool open) {
		if ((eng->ui.mobile_panel == bb::overview) != open) throw std::runtime_error("Overview state mismatch");
		if (eng->gv.t.w != 250 || eng->gv.t.h != 250 || eng->gv.players.size() != 9)
			throw std::runtime_error("Expected Birth of Rome with eight players");
		for (unsigned y=0; y<250; ++y) for (unsigned x=0; x<250; ++x)
			if (Terrain::tile_type(eng->gv.t.tile_at(x,y)) == TileType::unexplored)
				throw std::runtime_error("Map transfer incomplete");
	}
	static void checkMenu(bool open) {
		if ((eng->ui.mobile_panel == bb::leave_menu) != open) throw std::runtime_error("Match menu state mismatch");
	}
	static void checkQueue() {
		auto *host = dynamic_cast<Server *>(eng->server.get());
		auto selected = eng->ui.first_selected_entity();
		if (!host || !selected || !host->production(selected->ref).queued)
			throw std::runtime_error("Selected building did not train");
	}
	static void checkMap() {
		if (eng->cam_x < (eng->gv.t.w-1)*eng->tw*.82f)
			throw std::runtime_error("Minimap did not move to the far corner");
	}
};
}

namespace bb {
namespace {
bool cursor_valid = false;
ImVec2 cursor;
int pending_button = 0;
}

void render_smoke_input() {
	// Inject after SDL's desktop pointer polling, just before ImGui::NewFrame().
	// Xvfb has no window manager, so its OS pointer cannot drive a touch UI reliably.
	if (!cursor_valid) return;
	ImGuiIO &io = ImGui::GetIO();
	io.AddMousePosEvent(cursor.x, cursor.y);
	if (pending_button) {
		io.AddMouseButtonEvent(0, pending_button == 1);
		pending_button = 0;
	}
}

bool render_smoke_frame(bool ready, const std::string &error, bool in_game) {
	const bool fog_only = std::getenv("DECHE_FOG_SMOKE") != nullptr;
	const char *output = std::getenv("DECHE_RENDER_SMOKE");
	if (!output) return false;
	static Uint32 started = SDL_GetTicks();
	static bool saved=false;
	static unsigned original=0, islands=0, sector=0;
	static int home_frames = 0, game_frames = 0, stage = 0, release_after = 0;
	if (!error.empty()) throw std::runtime_error(error);
	if (SDL_GetTicks() - started > 85000) throw std::runtime_error("Rendered game startup timed out");
	auto screenshot = [&](const char *name) {
		int w, h;
		SDL_GL_GetDrawableSize(SDL_GL_GetCurrentWindow(), &w, &h);
		std::vector<unsigned char> pixels((size_t)w * h * 4), row((size_t)w * 4);
		glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
		for (int y = 0; y < h / 2; ++y) {
			auto top = pixels.data() + (size_t)y * w * 4;
			auto bottom = pixels.data() + (size_t)(h - y - 1) * w * 4;
			memcpy(row.data(), top, row.size()); memcpy(top, bottom, row.size()); memcpy(bottom, row.data(), row.size());
		}
		size_t size = 0;
		void *png = tdefl_write_image_to_png_file_in_memory(pixels.data(), w, h, 4, &size);
		if (!png) throw std::runtime_error("Cannot encode render screenshot");
		std::filesystem::create_directories(output);
		auto path = std::filesystem::path(output) / name;
		FILE *file = fopen(path.string().c_str(), "wb");
		if (!file) { std::free(png); throw std::runtime_error("Cannot save render screenshot"); }
		fwrite(png, 1, size, file); fclose(file); std::free(png);
		printf("[smoke] saved %s\n", name);
	};
	ImGuiIO &io = ImGui::GetIO();
	auto click = [&](float x, float y) {
		cursor = ImVec2(x,y); cursor_valid = true; pending_button = 1; release_after = 2;
	};
	auto setup = []() {
		auto *p = ImGui::FindWindowByName("###deche-new-game");
		if (!p || !p->Active || p->ScrollMax.y > 2)
			throw std::runtime_error("Missing or overflowing New Game setup");
		return p;
	};
	auto launch = [&]() {
		auto *p = setup();
		const float u = io.DisplaySize.y / 600.f;
		click(p->Pos.x + p->Size.x - 112*u, p->Pos.y + p->Size.y - 39*u);
		++stage;
		game_frames = 0;
	};
	if (ready && !in_game && stage>=4 && stage%2==0) {
		using Smoke = aoe::ui::MobileSmoke;
		++home_frames;
		if (home_frames==1) SDL_SetWindowSize(SDL_GL_GetCurrentWindow(),1280,600);
		if (home_frames==9 && stage==4) {
			Smoke::islandMatch();
			click(640,298);
		}
		if (home_frames==17 && stage==4) {
			auto *p = setup();
			screenshot("island-settings.png");
			click(p->Pos.x + 110, p->Pos.y + p->Size.y - 39); // Back, not Start.
		}
		if (home_frames==26) {
			if (stage==8 && !saved) return true;
			if (stage==8) click(640,380);
			else {
				auto *p = ImGui::FindWindowByName("###deche-new-game");
				if (p && p->Active) throw std::runtime_error("Back did not dismiss New Game");
				click(640,298);
			}
		}
		if (stage==4 && home_frames==34) {
			auto *p = setup();
			click(p->Pos.x + p->Size.x - 160, p->Pos.y + 42); // Rules & starting ages
		}
		if (stage==4 && (home_frames==42 || home_frames==48 || home_frames==56)) {
			auto *p = setup();
			const bool human = home_frames != 56;
			const float left = p->Pos.x + 20 + 148 + 10;
			const float cell = (p->Size.x - 40 - 148 - 10) / (human ? 6 : 5);
			if (home_frames == 48) {
				Smoke::checkAgeChoices(0);
				screenshot("nomad-settings.png");
			}
			const float column = home_frames == 42 ? .5f : human ? 5.5f : 2.5f;
			click(left + column*cell, p->Pos.y + (human ? 98 : 150));
		}
		if (stage==4 && home_frames==64) {
			Smoke::checkAgeChoices(5,3);
			screenshot("starting-ages.png");
			launch();
		}
		if (stage==6 && home_frames==34) launch();
		if (stage==8 && home_frames==34) {
			auto *p=ImGui::FindWindowByName(aoe::tr("Chọn ô lưu trận##home"));
			if (!p || !p->Active) throw std::runtime_error("Cannot open load menu");
			screenshot("load-slots.png");
			click(p->Pos.x+p->Size.x*.5f, p->Pos.y+p->Size.y-82);
			++stage; game_frames=0;
		}
	}
	if (ready && !in_game && home_frames == 0 && (stage == 0 || stage == 2))
		SDL_SetWindowSize(SDL_GL_GetCurrentWindow(), stage == 0 ? 1280 : 800, 600);
	if (release_after && --release_after == 0) pending_button = 2;
	if (ready && !in_game && (stage == 0 || stage == 2)) ++home_frames;
	if (stage == 0 && home_frames == 7) click(io.DisplaySize.x/2, io.DisplaySize.y*.77f);
	if (stage == 0 && home_frames >= 15 && home_frames <= 33 && (home_frames-15)%6==0) {
		auto *p = ImGui::FindWindowByName("###deche-home-settings");
		if (!p || !p->Active) throw std::runtime_error("Settings did not open");
		const int tab = (home_frames-15)/6;
		const char *names[] = {"settings.png", "language.png", "about.png", "credits.png"};
		screenshot(names[tab]);
		const float u = io.DisplaySize.y / 600.f;
		if (tab < 3) {
			const float tw = (p->Size.x - (40+188)*u)/4;
			click(p->Pos.x + (20+188)*u + (tab+1.5f)*tw, p->Pos.y + 42*u);
		} else click(p->Pos.x + p->Size.x - 112*u, p->Pos.y + p->Size.y - 39*u);
	}
	if (ready && !in_game && (stage == 0 || stage == 2) && home_frames == 44) {
		screenshot(stage == 0 ? "home.png" : "returned-home.png");
		aoe::ui::MobileSmoke::provision();
		if (stage == 2) aoe::ui::MobileSmoke::largeMatch();
		click(io.DisplaySize.x / 2, io.DisplaySize.y * (0.44f + 34.0f / 600.0f));
	}
	if (ready && !in_game && (stage == 0 || stage == 2) && home_frames == 52) {
		screenshot(stage == 0 ? "new-game.png" : "new-game-tablet.png");
		launch();
	}
	if (in_game && stage%2==1) {
		++game_frames;
		auto finger = [](Uint32 type, float x, float y, SDL_FingerID id=1) {
			SDL_Event ev{};
			ev.type = type;
			ev.tfinger.fingerId = id;
			ev.tfinger.x = x;
			ev.tfinger.y = y;
			if (SDL_PushEvent(&ev) < 0) throw std::runtime_error("Touch injection failed");
		};
		auto tap = [&](float x, float y) { finger(SDL_FINGERDOWN,x,y); finger(SDL_FINGERUP,x,y); };
		// Press HUD controls by action, not by screen position, so layout changes keep working.
		auto center_of = [&](int lo, int hi) {
			float x, y;
			if (!target_center_range(lo, hi, x, y))
				throw std::runtime_error("Missing touch target " + std::to_string(lo));
			return ImVec2(x, y);
		};
		auto tap_action = [&](int action) { auto c = center_of(action, action + 1); tap(c.x, c.y); };
		auto tap_range = [&](int lo, int hi) { auto c = center_of(lo, hi); tap(c.x, c.y); };
		auto tap_map = [&](float fx, float fy) {
			float x, y;
			if (!map_point(fx, fy, x, y)) throw std::runtime_error("Missing minimap");
			tap(x, y);
		};
		if (stage>=5) {
			using Smoke = aoe::ui::MobileSmoke;
			if (game_frames==50) {
				if (stage==9) {
					Smoke::checkRestored(original);
					screenshot("restored.png");
					return true;
				}
				Smoke::checkMatch();
				tap_action(overview);
			}
			if (game_frames==57) {
				Smoke::checkOverview(true);
				unsigned hash=Smoke::terrainSignature();
				if (stage==7 && islands==hash) throw std::runtime_error("Random terrain repeated across matches");
				if (stage==7 && sector==Smoke::startSector()) throw std::runtime_error("Repeated player starting sector");
				sector=Smoke::startSector();
				islands=hash;
				screenshot(stage==5 ? "islands-a.png" : "islands-b.png");
				tap_action(overview);
			}
			if (game_frames==63) tap_action(leave_menu);
			if (game_frames==69) { tap_action(quit); ++stage; home_frames=0; }
			return false;
		}
		if (fog_only && stage == 1) {
			using Smoke = aoe::ui::MobileSmoke;
			static Uint32 issued = 0;
			if (game_frames == 43) {
				const auto worker = Smoke::workerPoint();
				tap(worker.x,worker.y);
			}
			if (game_frames == 49) {
				const auto target = Smoke::fogPoint();
				tap(target.x,target.y);
				issued = SDL_GetTicks();
			}
			if (issued && Smoke::reachedFogPoint()) {
				screenshot("villager-explored-black-fog.png");
				printf("[smoke] Villager reached and revealed the previously black tile\n");
				return true;
			}
			if (issued && SDL_GetTicks()-issued > 20000)
				throw std::runtime_error("Villager did not reach and reveal the tapped black tile");
			return false;
		}
		bool wide = stage == 1;
		if (game_frames == 43) {
			auto point = aoe::ui::MobileSmoke::workerPoint();
			tap(point.x,point.y);
		}
		if (game_frames == 49) {
			aoe::ui::MobileSmoke::checkSingle();
			screenshot(wide ? "single.png" : "single-tablet.png");
			// Tapping another of your own things switches to it without clearing first.
			auto point = aoe::ui::MobileSmoke::centerPoint();
			tap(point.x,point.y);
		}
		if (game_frames == 53) {
			aoe::ui::MobileSmoke::checkCenter();
			auto point = aoe::ui::MobileSmoke::workerPoint();
			tap(point.x,point.y);
		}
		if (game_frames == 57) {
			aoe::ui::MobileSmoke::checkSingle();
			printf("[smoke] Tap switched villager -> town center -> villager without clearing\n");
			tap_action(clear);
		}
		if (game_frames == 60) {
			aoe::ui::MobileSmoke::checkMatch();
			screenshot(wide ? "game.png" : "second-game.png");
			tap_action(box_workers);
		}
		if (game_frames == 65) {
			if (!selection_armed()) throw std::runtime_error("Touch button did not arm selection");
			finger(SDL_FINGERDOWN,.90f,.73f);
			finger(SDL_FINGERMOTION,.10f,.12f);
		}
		if (game_frames == 68) {
			screenshot(wide ? "box.png" : "box-tablet.png");
			finger(SDL_FINGERUP,.10f,.12f);
		}
		// Visual fade-out must not postpone selection until the overlay disappears.
		if (game_frames == 69) aoe::ui::MobileSmoke::checkWorkers();
		if (game_frames == 73) {
			aoe::ui::MobileSmoke::checkWorkers();
			screenshot(wide ? "workers.png" : "workers-tablet.png");
			tap_action(build_menu);
		}
		// The card row: "More" glides it on, a flick to the right brings it back.
		static ImVec2 swipe;
		if (game_frames == 76) {
			aoe::ui::MobileSmoke::checkStrip(true);
			if (wide) screenshot("construction-1.png");
			tap_action(more_buildings);
		}
		if (game_frames == 84) {
			aoe::ui::MobileSmoke::checkStrip(false);
			if (wide) screenshot("construction-2.png");
			swipe = center_of(market, market + 1);
			finger(SDL_FINGERDOWN, swipe.x, swipe.y, 7);
		}
		if (game_frames > 84 && game_frames <= 90)
			finger(SDL_FINGERMOTION, swipe.x + .1f * (game_frames - 84), swipe.y, 7);
		if (game_frames == 90) finger(SDL_FINGERUP, swipe.x + .6f, swipe.y, 7);
		if (game_frames == 96) {
			aoe::ui::MobileSmoke::checkStrip(true);
			screenshot(wide ? "build.png" : "build-tablet.png");
			if (wide) tap_action(house);
			else {
				{ auto c = center_of(house, house + 1); finger(SDL_FINGERDOWN,c.x,c.y); }
				auto blocked = aoe::ui::MobileSmoke::occupiedSite();
				finger(SDL_FINGERMOTION,blocked.x,blocked.y+.07f);
			}
		}
		static ImVec2 drop;
		if (!wide && game_frames == 99) {
			aoe::ui::MobileSmoke::checkDrag(false);
			screenshot("drag-blocked.png");
			{ auto c = center_of(house, house + 1); finger(SDL_FINGERUP,c.x,c.y); } // return to toolbar to cancel
		}
		if (!wide && game_frames == 102) {
			drop = aoe::ui::MobileSmoke::buildSite(false);
			{ auto c = center_of(house, house + 1); finger(SDL_FINGERDOWN,c.x,c.y); }
			finger(SDL_FINGERMOTION,drop.x,drop.y+.07f);
		}
		if (!wide && game_frames == 105) {
			aoe::ui::MobileSmoke::checkDrag(true);
			screenshot("drag-valid.png");
			finger(SDL_FINGERUP,drop.x,drop.y+.07f);
		}
		if (wide && game_frames == 101) {
			auto site = aoe::ui::MobileSmoke::buildSite();
			tap(site.x,site.y);
		}
		if (game_frames == 115) {
			aoe::ui::MobileSmoke::checkHouse();
			screenshot(wide ? "placed.png" : "placed-tablet.png");
			tap_action(home);
		}
		if (game_frames == 120) {
			screenshot(wide ? "tech.png" : "tech-tablet.png");
			tap_range(recruit, research_tech);
		}
		if (game_frames == 150) {
			aoe::ui::MobileSmoke::checkQueue();
			screenshot(wide ? "queue.png" : "queue-tablet.png");
			tap_action(advance);
		}
		if (game_frames == 180) {
			aoe::ui::MobileSmoke::checkResearch();
			tap_map(.97f, .5f); // far corner: the right tip of the minimap diamond
		}
		if (game_frames == 186) {
			aoe::ui::MobileSmoke::checkMap();
			if (stage == 3) {
				tap_action(clear); // clear town center
			} else tap_action(leave_menu);
		}
		if (stage == 3 && game_frames>186) {
			if (game_frames == 190) tap_action(find_barracks); // barracks shortcut
			if (game_frames == 195) tap_range(recruit, research_tech); // train
			if (game_frames == 225) {
				aoe::ui::MobileSmoke::checkQueue();
				screenshot("barracks.png");
				SDL_SetWindowSize(SDL_GL_GetCurrentWindow(),1920,900);
			}
			if (game_frames == 231) tap_action(clear);
			if (game_frames == 236) tap_action(home); // center on the town
			if (game_frames == 242) {
				screenshot("rome-base.png");
				tap_action(overview);
			}
			if (game_frames == 248) {
				aoe::ui::MobileSmoke::checkOverview(true);
				screenshot("rome-map.png");
				tap_action(overview);
			}
			if (game_frames == 254) {
				aoe::ui::MobileSmoke::checkOverview(false);
				finger(SDL_FINGERDOWN,.22f,.42f);
				finger(SDL_FINGERDOWN,.78f,.42f,2);
				finger(SDL_FINGERMOTION,.38f,.42f);
				finger(SDL_FINGERMOTION,.62f,.42f,2);
				finger(SDL_FINGERUP,.38f,.42f);
				finger(SDL_FINGERUP,.62f,.42f,2);
			}
			if (game_frames == 261) {
				if (io.DisplaySize.y < 1400) throw std::runtime_error("Pinch zoom failed");
				screenshot("rome-wide.png");
				tap_map(.5f, .5f); // center of minimap
			}
			if (game_frames == 268) {
				screenshot("rome-center.png");
				tap_action(leave_menu);
			}
			if (game_frames==274) {
				tap_action(quit);
				stage=4; home_frames=0;
			}
			return false;
		}
		if (game_frames == 189 && stage==1) tap_action(music_toggle);
		if (game_frames == 191) {
			if (Mix_PlayingMusic()) throw std::runtime_error("Mute button did not stop music");
			tap_action(music_toggle);
		}
		if (game_frames == 194) {
			if (!Mix_PlayingMusic()) throw std::runtime_error("Unmute button did not restart music");
			aoe::ui::MobileSmoke::checkMenu(true);
			screenshot("menu.png");
			original=aoe::ui::MobileSmoke::terrainSignature();
			tap_action(save_game);
		}
		if (game_frames == 199) {
			auto *slots = ImGui::FindWindowByName("##SaveSlotsOverlay");
			if (!slots || !slots->Active) throw std::runtime_error("Save slots did not open through the HUD");
			screenshot("save-sheet.png");
			saved = aoe::ui::MobileSmoke::checkSlots();
			tap_action(back);
		}
		if (game_frames == 204) {
			aoe::ui::MobileSmoke::checkMenu(false);
			tap_action(leave_menu);
		}
		if (game_frames == 209) {
			tap_action(quit);
			stage = 2;
			home_frames = 0;
		}
	}
	return false;
}
} // namespace bb
#endif
