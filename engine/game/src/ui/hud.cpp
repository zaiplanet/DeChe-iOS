#include "../ui.hpp"

#include "../engine.hpp"
#include "../world/entity_info.hpp"
#include "../legacy/legacy.hpp"

#include <minmax.hpp>
#include "../world/pc_sounds.hpp"
#include "bb_ios.h"

#include <SDL2/SDL_timer.h>
#include <set>

#include <tracy/Tracy.hpp>

namespace aoe {

namespace ui {

void UICache::idle(Engine &e) {
	ZoneScoped;

	this->e = &e;
	ImGuiViewport *vp = ImGui::GetMainViewport();
	ImGuiIO &io = ImGui::GetIO();

	scale = std::max(1.0f, e.font_scaling ? io.DisplaySize.y / WINDOW_HEIGHT_MAX : 1.0f);
	left = std::round(vp->WorkPos.x + vp->WorkSize.x * 0.5f - e.cam_x);
	top = std::round(vp->WorkPos.y + vp->WorkSize.y * 0.5f - e.cam_y);

	bkg = ImGui::GetBackgroundDrawList();
	gui = &io;
	aoe::ui::vp = vp;
}

void UICache::idle_editor(Engine &e) {
	e.gv.try_read(scn_game);
}

void UICache::play_sfx(SfxId id, int loops) {
	e->sfx.play_sfx(id, loops);
}

// What the PC plays as the game goes: the owner hears a unit made, a building finished,
// research and ages done, a farm run out, and (at most every 20 s) the attack warning.
// Deaths are heard by anyone near the camera.
void UICache::play_events() {
	const unsigned me = player_index();
	const uint32_t now = SDL_GetTicks();
#ifdef BB_IOS
	const unsigned match = bb::match_serial();
#else
	const unsigned match = 0;
#endif
	if (match != sound_match) {  // a new or loaded match
		sound_match = match;
		sound_since = now;
		heard_age = 0;
		attack_alert = now;
		ambient_next = now + 4000;
	}
	// The match's own age and techs arrive with its first HUD updates: take them silently.
	const bool settling = now - sound_since < 3000;

	for (IdPoolRef ref : e->gv.entities_spawned) {
		const Entity *ent = e->gv.try_get(ref);
		if (ent && ent->playerid == me)
			e->play_dat(pc::sounds_of(ent->type).created, SfxPriority::medium);
	}
	e->gv.entities_spawned.clear();

	for (const EntityView &ev : e->gv.entities_killed) {
		if (ev.type == EntityType::farm && ev.playerid == me) {
			e->sfx.play_sfx(SfxId::farm_died);
			continue;
		}
		const int sound = pc::sounds_of(ev.type).dying;
		if (sound >= 0) e->play_dat_at(sound, ev.x, ev.y);
		else if (is_building(ev.type)) e->play_sfx_at(SfxId::bld_die_random, ev.x, ev.y);
	}
	e->gv.entities_killed.clear();

	for (const EntityView &ev : e->gv.entities_built)
		if (ev.playerid == me) e->play_dat(pc::sounds_of(ev.type).built);
	e->gv.entities_built.clear();

	for (const EntityView &ev : e->gv.entities_hurt) {
		if (ev.playerid != me || now - attack_alert < 20000) continue;
		attack_alert = now;
		e->play_dat(pc::sound::attack_warning);
	}
	e->gv.entities_hurt.clear();

	if (me < e->gv.hud.ages.size()) {
		const uint8_t age = e->gv.hud.ages[me];
		const TechMask techs = e->gv.hud.techs[me];
		const bool more = (techs.lo & ~heard_techs.lo) || (techs.hi & ~heard_techs.hi);
		if (settling || !heard_age) {}
		else if (age > heard_age) e->sfx.play_sfx(SfxId::age_done);
		else if (more) e->sfx.play_sfx(SfxId::research_done);
		heard_age = age;
		heard_techs = techs;
	}
}

// TRIBE_Screen_Game::handle_terrain_sound: every 20 s the kind of ground most seen on
// screen (grass, water, desert, or forest where trees stand) plays one of its sounds,
// cut after 6 s. Here it fades out over the last second.
void UICache::ambience() {
	const uint32_t now = SDL_GetTicks();
	if (ambient_ch >= 0 && now - ambient_start > 5000) {
		e->sfx.fade_out(ambient_ch, 1000);
		ambient_ch = -1;
	}
	if ((int32_t)(now - ambient_next) < 0 || !e->client || !e->client->is_running())
		return;
	ambient_next = now + 20000;

	Terrain &map = e->gv.t;
	if (!map.w || !map.h) return;
	std::set<std::pair<int, int>> trees;
	for (const Entity &ent : e->gv.entities)
		if (is_tree(ent.type)) trees.emplace(int(ent.x), int(ent.y));

	enum { grass, water, desert, forest, kinds };
	unsigned seen[kinds]{};
	const ImVec2 size = ImGui::GetIO().DisplaySize;
	for (int j = 1; j < 10; ++j)
		for (int i = 1; i < 16; ++i) {
			int tx, ty;
			if (!tile_at(size.x * i / 16, size.y * j / 10, tx, ty) || fog_at(tx, ty) == 0) continue;
			if (trees.count({tx, ty})) { ++seen[forest]; continue; }
			const TileType t = Terrain::tile_type(map.tile_at(tx, ty));
			++seen[is_water(t) ? water : t == TileType::desert ? desert : grass];
		}
	int best = -1;
	for (int k = 0; k < kinds; ++k)
		if (seen[k] && (best < 0 || seen[k] > seen[best])) best = k;
	if (best < 0) return;
	const int16_t sound[kinds] = {pc::sound::terrain_grass, pc::sound::terrain_water, pc::sound::terrain_desert, pc::sound::terrain_forest};
	ambient_ch = e->play_dat(sound[best], SfxPriority::low, .8f, 0.f, 6000);
	ambient_start = now;
}

void UICache::idle_game() {
	ZoneScoped;

	ImGuiViewport *vp = ImGui::GetMainViewport();
	ImGuiIO &io = ImGui::GetIO();

	scale = std::max(1.0f, e->font_scaling ? io.DisplaySize.y / WINDOW_HEIGHT_MAX : 1.0f);

	float old_left = left, old_top = top;

	left = std::round(vp->WorkPos.x + vp->WorkSize.x * 0.5f - e->cam_x);
	top = std::round(vp->WorkPos.y + vp->WorkSize.y * 0.5f - e->cam_y);

	// adjust selection area if the camera is moving
	float dx = left - old_left, dy = top - old_top;

	if (fabs(dx) > 0.5f || fabs(dy) > 0.5f) {
		start_x += dx;
		start_y += dy;
	}

	bkg = ImGui::GetBackgroundDrawList();

	play_events();
	ambience();

	for (unsigned pos : e->gv.players_died) {
		PlayerView &pv = e->gv.players[pos];
		e->add_chat_text(pv.init.name + " resigned");
		play_sfx(SfxId::player_resign);
	}
}

void UICache::try_kill_first_entity() {
	ZoneScoped;
	if (!selected.empty())
		e->client->entity_kill(*selected.begin());
}

void UICache::image(const gfx::ImageRef &ref, float x, float y, float scale) {
	bkg->AddImage(e->tex1, ImVec2(x, y), ImVec2(x + ref.bnds.w * scale, y + ref.bnds.h * scale), ImVec2(ref.s0, ref.t0), ImVec2(ref.s1, ref.t1));
}

std::optional<Entity> UICache::first_selected_entity() {
	ZoneScoped;
	if (selected.empty())
		return std::nullopt;

	IdPoolRef ref = *selected.begin();
	Entity *ent = e->gv.try_get(ref);
	return ent ? *ent : std::optional<Entity>(std::nullopt);
}

std::optional<Entity> UICache::first_selected_building() {
	ZoneScoped;
	if (selected.empty())
		return std::nullopt;

	for (const IdPoolRef &ref : selected) {
		Entity *ent = e->gv.try_get(ref);
		if (ent && is_building(ent->type))
			return *ent;
	}

	return std::nullopt;
}

std::optional<Entity> UICache::first_selected_worker() {
	ZoneScoped;
	if (selected.empty())
		return std::nullopt;

	for (const IdPoolRef &ref : selected) {
		Entity *ent = e->gv.try_get(ref);
		if (ent && is_worker(ent->type))
			return *ent;
	}

	return std::nullopt;
}

bool UICache::try_select(EntityType type, unsigned playerid) {
	for (VisualEntity &v : entities) {
		Entity *ent = e->gv.try_get(v.ref);
		if (!ent || ent->playerid != playerid || !ent->is_alive())
			continue;

		if (ent->is_type(type)) {
			selected.clear();
			selected.emplace_back(ent->ref);
			// TODO focus
			return true;
		}
	}

	return false;
}

bool UICache::find_idle_villager(unsigned playerid) {
	bool changed = false;

	for (VisualEntity &v : entities) {
		Entity *ent = e->gv.try_get(v.ref);
		if (!ent || ent->playerid != playerid || !is_worker(ent->type))
			continue;

		if (ent->state == EntityState::alive) {
			if (!changed) {
				changed = true;
				selected.clear();
			}
			selected.emplace_back(ent->ref);
		}
	}

	return changed;
}

void UICache::try_open_build_menu() {
	if (state != HudState::worker)
		return;

	std::optional<Entity> ent = first_selected_worker();
	if (!ent.has_value())
		return;

	play_sfx(SfxId::hud_click);
	build_menu = 0;
}

void UICache::show_hud_selection(float menubar_left, float top, float menubar_h) {
	ZoneScoped;
	state = HudState::start;

	std::optional<Entity> ent = first_selected_entity();
	if (!ent.has_value())
		return;

	// 5, 649 -> 5, 7
	bkg->AddRectFilled(ImVec2(menubar_left + 8 * scale, top + 7 * scale), ImVec2(menubar_left + 131 * scale, top + menubar_h - 7 * scale), IM_COL32_BLACK);

	// TODO determine description
	// 8, 650 -> 5, 8
	const EntityInfo &info = entity_info.at((unsigned)ent->type);

	unsigned icon = info.icon;
	const char *name = info.name.c_str();

	bkg->AddText(ImVec2(menubar_left + 10 * scale, top + 8 * scale), IM_COL32_WHITE, "Egyptian"); // TODO add civ
	// 664 -> 22
	bkg->AddText(ImVec2(menubar_left + 10 * scale, top + 22 * scale), IM_COL32_WHITE, name);

	Assets &a = *e->assets.get();
	const ImageSet &s_bld = a.anim_at(is_building(ent->type) ? io::DrsId::gif_building_icons : io::DrsId::gif_unit_icons);
	const gfx::ImageRef &img = a.at(s_bld.try_at(display_color(ent->playerid), icon));

	// 8,679 -> 8,37
	float x0 = menubar_left + 10 * scale, y0 = top + 37 * scale;
	bkg->AddImage(e->tex1, ImVec2(x0, y0), ImVec2(x0 + img.bnds.w * scale, y0 + img.bnds.h * scale), ImVec2(img.s0, img.t0), ImVec2(img.s1, img.t1));

	// HP
	// 8, 733 -> 8,91
	unsigned hp = 0;
	unsigned subimage = std::clamp(25u * (ent->stats.maxhp - ent->stats.hp) / ent->stats.maxhp, 0u, 25u);

	const ImageSet &s_hpbar = a.anim_at(io::DrsId::gif_hpbar);
	const gfx::ImageRef &hpimg = a.at(s_hpbar.try_at(subimage));

	x0 = menubar_left + 10 * scale, y0 = top + 91 * scale;
	bkg->AddImage(e->tex1, ImVec2(x0, y0), ImVec2(x0 + hpimg.bnds.w * scale, y0 + hpimg.bnds.h * scale), ImVec2(hpimg.s0, hpimg.t0), ImVec2(hpimg.s1, hpimg.t1));

	// 8, 744 -> 8,102
	char buf[32];

	snprintf(buf, sizeof buf, "%u/%u", ent->stats.hp, ent->stats.maxhp);
	bkg->AddText(ImVec2(menubar_left + 10 * scale, top + 102 * scale), IM_COL32_WHITE, buf);

	if (e->cv.playerindex != ent->playerid)
		return;
	
	if (is_building(info.type)) {
		const ImageSet &s_units = a.anim_at(io::DrsId::gif_unit_icons);

		x0 = menubar_left + 140 * scale;
		y0 = top + 10 * scale;

		BackgroundColors col = a.bkg_cols.at(io::DrsId::bkg_editor_menu);

		switch (info.type) {
			case EntityType::town_center: {
				const EntityInfo &i_vil = entity_info.at((unsigned)EntityType::villager);
				const gfx::ImageRef &img_vil = a.at(s_units.try_at(display_color(ent->playerid), i_vil.icon));

				if (frame_btn(col, "train 1", x0 - 2, y0 - 2, img_vil.bnds.w * scale + 4, img_vil.bnds.h * scale + 4, 1)) {
					play_sfx(SfxId::hud_click);
					e->client->entity_train(ent->ref, EntityType::villager);
				}

				image(img_vil, x0, y0, scale);
				break;
			}
			case EntityType::barracks: {
				// TODO determine image based on age
				const EntityInfo &i_melee = entity_info.at((unsigned)EntityType::melee1);
				const gfx::ImageRef &img_melee = a.at(s_units.try_at(display_color(ent->playerid), i_melee.icon));

				if (frame_btn(col, "train 1", x0 - 2, y0 - 2, img_melee.bnds.w * scale + 4, img_melee.bnds.h * scale + 4, 1)) {
					play_sfx(SfxId::hud_click);
					e->client->entity_train(ent->ref, EntityType::melee1);
				}

				image(img_melee, x0, y0, scale);
				break;
			}
		}
	} else if (is_worker(ent->type)) {
		state = HudState::worker;

		const ImageSet &s_task = a.anim_at(io::DrsId::gif_task_icons);
		const gfx::ImageRef &img_build = a.at(s_task.imgs[2]);

		BackgroundColors col = a.bkg_cols.at(io::DrsId::bkg_editor_menu);

		x0 = menubar_left + 140 * scale;
		y0 = top + 10 * scale;

		if (build_menu < 0) {
			if (frame_btn(col, "build 1", x0 - 2, y0 - 2, img_build.bnds.w * scale + 4, img_build.bnds.h * scale + 4, 1)) {
				play_sfx(SfxId::hud_click);
				build_menu = 0; // TODO open build menu
			}

			image(img_build, x0, y0, scale);
		} else {
			state = HudState::buildmenu;
			const ImageSet &s_bld = a.anim_at(io::DrsId::gif_building_icons);
			unsigned p = ent->playerid;

			struct Choice { io::BldIcon icon; EntityType type; const char *name; };
			static const Choice choices[] = {
				{io::BldIcon::house1, EntityType::house, "Nh\xC3\xA0"},
				{io::BldIcon::barracks1, EntityType::barracks, "Nh\xC3\xA0 l\xC3\xADnh"},
				{io::BldIcon::granary1, EntityType::granary, "Kho l\xC6\xB0\xC6\xA1ng"},
				{io::BldIcon::storage1, EntityType::storage_pit, "Kho"},
			};

			const gfx::ImageRef &first = a.at(s_bld.at(p, (unsigned)choices[0].icon));
			float margin = 4;
			float w = first.bnds.w * scale, h = first.bnds.h * scale;
			float ww = w + margin + 30 * scale;
			const PlayerView &pv = e->gv.players.at(e->cv.playerindex);

			for (unsigned i = 0; i < sizeof(choices) / sizeof(choices[0]); ++i) {
				const Choice &c = choices[i];
				const gfx::ImageRef &img = a.at(s_bld.at(p, (unsigned)c.icon));
				const EntityInfo &bi = entity_info.at((unsigned)c.type);
				char lbl[32];
				snprintf(lbl, sizeof lbl, "build %u", i);
				float bx = x0 + i * ww;

				if (frame_btn(col, lbl, bx - 2, y0 - 2, w + margin, h + margin, 1, place_type == (int)c.type)) {
					if (pv.res.can_afford(bi.cost)) {
						play_sfx(SfxId::hud_click);
						place_type = (int)c.type;
					} else {
						play_sfx(SfxId::invalid_select);
					}
				}

				image(img, bx, y0, scale);

				char cost[32];
				snprintf(cost, sizeof cost, "%d g\xE1\xBB\x97", bi.cost.wood);
				ImU32 col_txt = pv.res.can_afford(bi.cost) ? IM_COL32(255, 240, 200, 255) : IM_COL32(255, 120, 100, 255);
				ImVec2 t1(bx, y0 + h + 4 * scale), t2(bx, y0 + h + 4 * scale + ImGui::GetFontSize());
				bkg->AddText(ImVec2(t1.x + 1, t1.y + 1), IM_COL32(0, 0, 0, 255), c.name);
				bkg->AddText(t1, col_txt, c.name);
				bkg->AddText(ImVec2(t2.x + 1, t2.y + 1), IM_COL32(0, 0, 0, 255), cost);
				bkg->AddText(t2, col_txt, cost);
			}
		}
	}
}

}

}
