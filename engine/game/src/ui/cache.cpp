#include "mobile-cheats.hpp"
#include "../localization.hpp"
#include "../ui.hpp"

#include "../debug.hpp"
#include "../engine.hpp"
#ifdef BB_IOS
#include "bb_ios.h"
#include "bb_diagnostics.hpp"
#include "mobile-choices.hpp"
#include "../world/repair.hpp"
#include "../world/campaign_identity.hpp"
#include "../world/pc_sounds.hpp"
#include "../world/techtree.hpp"
#endif

namespace aoe {

namespace ui {

ImDrawList *bkg = nullptr;
ImGuiIO *gui = nullptr;
ImGuiViewport *vp = nullptr;

UICache::UICache()
	: civs(), e(nullptr), entities(), entities_deceased(), particles(), selected(), display_area()
	, left(0), top(0), scale(1)
	, btnsel()
	, t_imgs()
	, fd(), fd2(ImGuiFileBrowserFlags_EnterNewFilename)
	, scn(), scn_edit(), scn_game(), mem(), gmb_top(), gmb_bottom()
	, select_started(false), multi_select(false), btn_left(false)
	, build_menu(-1), start_x(0), start_y(0), state(HudState::start) {}

static constexpr bool point_in_rect(float x, float y, const SDL_Rect &rect)
{
	return x >= rect.x && y >= rect.y && x < rect.x + rect.w && y < rect.y + rect.h;
}

unsigned UICache::player_index() const {
	return e->cv.playerindex;
}

unsigned UICache::display_color(unsigned pid) const {
	if (pid < e->gv.players.size()) {
		unsigned color = e->gv.players[pid].init.color;
		if (color >= 1 && color <= 8) return color;
	}
	return pid;
}

void UICache::mouse_left_process() {
	ZoneScoped;

	ImGuiIO &io = ImGui::GetIO();

	bool old = btn_left;
	btn_left = io.MouseDown[0];

	float dx = 0, dy = 0;

	if (select_started) {
		dx = start_x - io.MousePos.x;
		dy = start_y - io.MousePos.y;
	}

	if (fabs(dx) > 3 || fabs(dy) > 3)
		multi_select = true;

	// stop if not changed
	if (old == btn_left || io.MouseDownDuration[0] > 0.0f)
		return;

	// ignore selecting units when mouse is on bottom hud area
	if (point_in_rect(io.MousePos.x, io.MousePos.y, gmb_bottom) || point_in_rect(io.MousePos.x, io.MousePos.y, gmb_top)) {
		multi_select = select_started = false;
		return;
	}

	if (io.MouseDown[0]) {
		select_started = true;
		multi_select = false;
		start_x = io.MousePos.x;
		start_y = io.MousePos.y;
		return;
	}

	bool select_area = multi_select;
	multi_select = select_started = false;

	select_at(io.MousePos.x, io.MousePos.y, select_area);
}

void UICache::select_at(float mx, float my, bool select_area) {
#ifdef BB_IOS
	const bool explicit_repair = mobile_panel == bb::repair;
#endif
	if (place_type < 0) mobile_panel = 0;
	portrait_start = 0;
	train_page = 0;
	tech_page = 0;
	build_menu = -1;

	if (select_area) {
		SDL_Rect area;

		area.x = (int)std::min(start_x, mx);
		area.y = (int)std::min(start_y, my);
		area.w = (int)std::max(start_x, mx) - area.x;
		area.h = (int)std::max(start_y, my) - area.y;

		collect(this->selected, area);
	} else {
		if (place_type >= 0) {
			place_building(mx, my);
			return;
		}
#ifdef BB_IOS
		{
			std::vector<IdPoolRef> hit;
			collect(hit, mx, my);
			// Use a finger-sized target around the nearest friendly unit.
			// Keep direct and nearby resource/enemy/transport taps intact while issuing orders.
			const Entity *direct = hit.empty() ? nullptr : e->gv.try_get(hit.front());
			// A repair costs materials: require a direct hit, never infer one
			// from a near miss. Don't let an invalid explicit tap fall through
			// into boarding, combat or movement.
			bool sent_repair = false;
			if (direct) for (IdPoolRef r : selected) {
				const auto *u = e->gv.try_get(r);
				if (!u || !repair::tap(*u, *direct, player_index(), explicit_repair)) continue;
				if (!e->client || !e->client->is_running()) {
					notify(tr("Bấm Tiếp tục để ra lệnh"));
					return;
				}
				e->client->entity_repair(r, direct->ref);
				sent_repair = true;
			}
			if (sent_repair) {
				const auto &owner = e->gv.players.at(player_index());
				// Client snapshots omit any material already prepaid by the host.
				const bool shortfall = !owner.res.can_afford(repair::next(*direct, owner.init.cost(direct->type)).price);
				notify(shortfall ? tr("Thiếu tài nguyên có thể làm gián đoạn việc sửa") : tr("Đã gửi lệnh sửa"), true);
				return;
			}
			if (explicit_repair) {
				mobile_panel = bb::repair;
				notify(tr("Chạm nhà hoặc thuyền bị hỏng của bạn"));
				return;
			}
			float radius = 29.f * ImGui::GetIO().DisplaySize.y / 600.f;
			float tap_tol = 24.f * ImGui::GetIO().DisplaySize.y / 600.f;
			float best = radius * radius;
			const Entity *nearest = nullptr;
			bool own_units_selected = false, only_priests = !selected.empty(), has_land_unit = false;
			for (IdPoolRef r : this->selected) {
				Entity *se = e->gv.try_get(r);
				if (se && se->playerid == player_index() && se->is_alive() && !se->is_garrisoned() && !is_building(se->type) && !is_resource(se->type)) {
					own_units_selected = true;
					if (!is_conversion_unit(se->type)) only_priests = false;
					if (!is_boat(se->type)) has_land_unit = true;
				}
			}
			if (!own_units_selected) only_priests = false;
			bool board_tap = direct && own_units_selected && has_land_unit && direct->playerid == player_index() && direct->type == EntityType::transport_boat;
			bool heal_tap = direct && own_units_selected && only_priests && direct->playerid == player_index() &&
				!is_building(direct->type) && !is_boat(direct->type) && direct->stats.hp < direct->stats.maxhp;
			if (direct && !board_tap && !heal_tap && direct->playerid == player_index() && (is_worker(direct->type) || is_soldier(direct->type) || is_campaign_hero(direct->type) || is_boat(direct->type) || direct->type == EntityType::artifact)) {
				nearest = direct;
			} else if (!direct) {
				if (own_units_selected) {
					int tx, ty;
					if (tile_at(mx, my, tx, ty, true) && fog_at(tx, ty) == 0) {
						command_at(mx, my);
						return;
					}
					IdPoolRef near_target = nearest_tap_target(mx, my, tap_tol);
					if (near_target != invalid_ref && e->client && e->client->is_running()) {
						if (const Entity *nt = e->gv.try_get(near_target)) {
							const bool foe = nt->playerid != player_index() && nt->playerid != Player::gaia;
							add_marker(nt->x, nt->y, foe ? MarkerKind::attack : MarkerKind::work, near_target);
						}
						for (IdPoolRef r : selected) {
							Entity *ent = e->gv.try_get(r);
							if (ent && ent->playerid == player_index() && ent->is_alive() && !ent->is_garrisoned() && !is_building(ent->type))
								e->client->entity_infer(ent->ref, near_target);
						}
						return;
					}
				}
				// With a training building selected, an empty-ground tap plants its flag
				// rather than grabbing whichever unit stands nearby.
				if (!own_units_selected && try_set_rally(mx, my, nullptr)) return;
				for (const auto &v : entities) {
					float dx = mx - (v.x + v.w*.5f), dy = my - (v.y + v.h*.5f);
					float d = dx*dx + dy*dy;
					if (d >= best) continue;
					const Entity *unit = e->gv.try_get(v.ref);
					if (!unit || !unit->is_alive() || unit->is_garrisoned() || unit->playerid != player_index() ||
					    (!is_worker(unit->type) && !is_soldier(unit->type) && !is_campaign_hero(unit->type) && !is_boat(unit->type) && unit->type != EntityType::artifact)) continue;
					best = d;
					nearest = unit;
				}
			}
			if (nearest) {
				selected = {nearest->ref};
				feedback.clear();
				play_sfx(SfxId::hud_click);
				return;
			}
			Entity *he = hit.empty() ? nullptr : e->gv.try_get(hit.front());
			bool own_unit_hit = he && he->playerid == player_index() && !he->is_constructing() && !is_resource(he->type) && !board_tap && !heal_tap;
			if (own_unit_hit && he->type==EntityType::dock) {
				for (auto r : selected) {
					auto *u=e->gv.try_get(r);
					if (u && u->type==EntityType::trade_boat) own_unit_hit=false;
				}
			}
			if (own_unit_hit && he->type == EntityType::government && selected.size() == 1 &&
			    e->gv.hud.map_mode == 2 && e->gv.hud.map_size == campaign::xenophon_map) {
				const auto *u = e->gv.try_get(selected.front());
				if (u && u->type == EntityType::artifact) own_unit_hit = false;
			}
			if (own_unit_hit && he->type==EntityType::farm) {
				for (IdPoolRef r : selected) {
					auto *u=e->gv.try_get(r);
					if (u && is_worker(u->type)) own_unit_hit=false;
				}
			}
			if (own_units_selected && !own_unit_hit) {
				command_at(mx, my);
				return;
			}
			// A selected barracks, town center...: the tap plants its rally flag.
			if (!own_units_selected && try_set_rally(mx, my, he)) return;
		}
#endif
		collect(this->selected, mx, my);
	}

	if (this->selected.empty())
		return;

	if (select_area) {
		// filter all non controllable entities
		bool has_units = false, has_buildings = false;

		for (auto it = this->selected.begin(); it != this->selected.end();) {
			IdPoolRef ref = *it;
			Entity *ent = e->gv.try_get(ref);

			if (!ent || player_index() != ent->playerid) {
				it = this->selected.erase(it);
				continue;
			}

			if (is_building(ent->type))
				has_buildings = true;
			else if (!is_resource(ent->type))
				has_units = true;

			++it;
		}

		// prefer selecting units over buildings
		if (has_units) {
			for (auto it = this->selected.begin(); it != this->selected.end();) {
				IdPoolRef ref = *it;
				Entity *ent = e->gv.try_get(ref);

				if (is_building(ent->type))
					it = this->selected.erase(it);
				else
					++it;
			}
		} else if (has_buildings) {
			for (auto it = this->selected.begin(); it != this->selected.end();) {
				IdPoolRef ref = *it;
				Entity *ent = e->gv.try_get(ref);

				if (!is_building(ent->type))
					it = this->selected.erase(it);
				else
					++it;
			}
		}

		if (this->selected.empty())
			return;
	} else {
		this->selected.resize(1);
	}

	IdPoolRef ref = *this->selected.begin();
	Entity *ent = e->gv.try_get(ref);
	assert(ent);

	// The PC selection sound of the object, only for what we control.
	if (ent && player_index() == ent->playerid)
		e->play_dat(pc::sounds_of(ent->type).select);
}

// The PC acknowledges an order with the command sound of what the unit becomes for that
// target (a villager on a tree speaks as the lumberjack), else with its own.
static int order_sound(const Entity &u, const Entity *t, unsigned me) {
	if (t && is_worker(u.type)) {
		if (is_tree(t->type)) return pc::sound::wood;
		if (t->type == EntityType::gold || t->type == EntityType::stone) return pc::sound::mine;
		if (t->type == EntityType::berries) return pc::sound::forage;
		if (t->type == EntityType::farm) return pc::sound::farm;
		if (t->type == EntityType::fish) return pc::sound::fish;
		if (is_huntable(t->type) || is_carcass(t->type)) return pc::sound::hunt;
		if (t->playerid == me && is_building(t->type))
			return t->is_constructing() ? pc::sound::build : t->stats.hp < t->stats.maxhp ? pc::sound::repair : pc::sounds_of(u.type).command;
	}
	return pc::sounds_of(u.type).command;
}

bool UICache::notify(const char *message, bool ok) {
	feedback = message;
	feedback_until = SDL_GetTicks() + 2400;
	return ok;
}

#ifdef BB_IOS
void UICache::focus_map(float x, float y) {
	const Terrain &map = e->gv.t;
	if (!map.w || !map.h) return;
	// (x, y) is the touch inside the minimap square, which shows the map as a diamond
	// turned like the main view (see mobile-hud.cpp): undo that turn.
	const float mw = float(map.w - 1), mh = float(map.h - 1), span = mw + mh;
	const float sum = x * span, diff = y * span - mh;
	const float tx = std::clamp((sum + diff) * .5f, 0.f, mw), ty = std::clamp((sum - diff) * .5f, 0.f, mh);
	ImVec2 pos = e->tilepos(tx, ty);
	e->cam_x = pos.x;
	e->cam_y = pos.y;
}

bool UICache::bb_action(int action) {
	if ((action >= bb::cheat_choice_0 && action < bb::cheat_choice_0 + cheat_choice_count) ||
	    (action >= bb::cheat_prev && action <= bb::cheat_run)) {
		auto *host = dynamic_cast<Server *>(e->server.get());
		if (mobile_panel != bb::cheat_menu || !host || !host->cheats_enabled()) return false;
		if (action == bb::cheat_prev) cheat_page = std::max(0, cheat_page-1);
		else if (action == bb::cheat_next) ++cheat_page;
		else if (action == bb::cheat_close) mobile_panel = 0;
		else if (action == bb::cheat_focus) cheat_focus_requested = true;
		else if (action == bb::cheat_run) cheat_run_requested = true;
		else cheat_msg = host->apply_cheat(player_index(), cheat_choices[action-bb::cheat_choice_0].code);
		return true;
	}

	if (action >= bb::portrait) {
		size_t index = action - bb::portrait;
		if (index >= selected.size()) return false;
		const Entity *unit = e->gv.try_get(selected[index]);
		if (!unit || !unit->is_alive()) return false;
		selected = {unit->ref};
		ImVec2 pos = e->tilepos(unit->x, unit->y);
		e->cam_x = pos.x;
		e->cam_y = pos.y;
		feedback.clear();
		bb::arm_selection(false);
		portrait_start = 0;
		return true;
	}
	if (action==bb::music_toggle) {
		e->sfx.set_enable_music(!e->sfx.is_enabled_music());
		return true;
	}
	if (mobile_panel == bb::save_game && action>=bb::save_slot_1 && action<bb::save_slot_1+12) {
		auto *host = dynamic_cast<Server *>(e->server.get());
		if (!host) return notify(tr("Chỉ chủ trận có thể lưu"));
		unsigned slot = unsigned(action-bb::save_slot_1)+1;
		const auto file = host->online() ? bb::online_save_game_path(slot) : bb::save_game_path(slot, false);
		const bool occupied = host->online() ? World::peek_save(file, MatchMode::Online).exists : bb::has_save_game(slot);
		if (occupied && confirm_slot != slot) {
			confirm_slot=slot;
			return notify(tr("Chạm lại ô đã chọn để ghi đè"));
		}
		bb::diag::record(bb::diag::save_start, slot);
		const bool saved = host->save_game(file);
		bb::diag::record(saved ? bb::diag::save_ok : bb::diag::save_failed, slot);
		if (!saved) return notify(tr("Không lưu được trận đấu"));
		confirm_slot=0;
		mobile_panel=0;
		return notify((tr("Đã lưu vào Ô #")+std::to_string(slot)).c_str(), true);
	}
	if (action==bb::more_buildings) {
		place_type=-1;
		feedback.clear();
		build_next=true;  // the HUD knows the card width and glides one screen on
		return true;
	}
	if (action==bb::build_menu) { build_scroll=build_fling=0; build_target=-1; build_next=false; }
	if (action == bb::more_units) { portrait_start += 5; return true; }
	if (action == bb::more_recruits) { ++train_page; return true; }
	if (action == bb::more_techs) { ++tech_page; return true; }
	portrait_start = 0;
	if (action == bb::deselect) {
		// Two-finger tap: drop the selection but keep the camera and panels' state.
		if (selected.empty() && place_type < 0) return false;
		selected.clear();
		place_type = build_menu = -1;
		if (mobile_panel != bb::overview && mobile_panel != bb::cheat_menu) mobile_panel = 0;
		train_page = tech_page = 0;
		feedback.clear();
		bb::arm_selection(false);
		return true;
	}
	if (action == bb::clear) {
		selected.clear();
		place_type = build_menu = -1;
		mobile_panel = 0;
		train_page = 0;
		tech_page = 0;
		cam_centered = false;
		ui_fog.clear(); ui_fog_tick=0;
		cheat_msg.clear();
		chat_toast.clear();
		last_chat_seen = e ? e->chat.size() : 0;
		feedback.clear();
		btn_left = multi_select = select_started = false;
		bb::arm_selection(false);
		return true;
	}
	if (!e->client || player_index() >= e->gv.players.size()) return false;
	if (action == bb::cycle_speed) {
		auto *host = dynamic_cast<Server *>(e->server.get());
		if (host) {
			host->cycle_speed();
			char buf[48];
			snprintf(buf, sizeof buf, tr("Tốc độ game: %.2gx"), host->match_speed());
			e->sfx.play_sfx(SfxId::hud_click);
			return notify(buf, true);
		}
		if (!e->client) return false;
		NetMatchCmd mc;
		mc.cmd = MatchCmdType::cycle_speed;
		e->client->send_match_cmd(mc);
		e->sfx.play_sfx(SfxId::hud_click);
		return notify(tr("Đã yêu cầu đổi tốc độ"), true);
	}
	if (action >= bb::trade_wood && action <= bb::trade_stone) {
		if (e->cv.gameover || !e->client->is_running()) return false;
		auto *host = dynamic_cast<Server *>(e->server.get());
		const auto good = unsigned(action - bb::trade_wood);
		bool any = false;
		for (auto ref : selected) {
			const auto *ship = e->gv.try_get(ref);
			if (!ship || ship->playerid != player_index() || !ship->is_alive() || ship->type != EntityType::trade_boat) continue;
			if (host) {
				if (!host->select_trade_good(player_index(), ref, good)) continue;
			} else {
				NetMatchCmd mc;
				mc.cmd = MatchCmdType::trade_goods;
				mc.a = ref.first; mc.b = ref.second; mc.c = good;
				e->client->send_match_cmd(mc);
			}
			any = true;
		}
		if (any) {
			feedback.clear();
			e->sfx.play_sfx(SfxId::hud_click);
		}
		return any;
	}
	if (action == bb::cycle_stance) {
		auto *host = dynamic_cast<Server *>(e->server.get());
		if (selected.empty()) return false;
		if (!host) {
			bool any = false;
			UnitStance next_st = UnitStance::aggressive;
			for (IdPoolRef ref : selected) {
				const Entity *u = e->gv.try_get(ref);
				if (u && u->playerid == player_index() && u->is_alive() && !is_building(u->type)) {
					if (!any) { next_st = UnitStance((uint8_t(e->gv.hud.stance(ref)) + 1) % 3); any = true; }
					NetMatchCmd mc;
					mc.cmd = MatchCmdType::cycle_stance;
					mc.a = ref.first; mc.b = ref.second;
					e->client->send_match_cmd(mc);
				}
			}
			if (!any) return false;
			e->sfx.play_sfx(SfxId::hud_click);
			const char *lbl = next_st == UnitStance::defensive ? tr("Thế: Phòng thủ") :
				next_st == UnitStance::stand_ground ? tr("Thế: Đứng yên") : tr("Thế: Chủ động");
			return notify(lbl, true);
		}
		UnitStance target_stance = UnitStance::aggressive;
		bool any = false;
		for (IdPoolRef ref : selected) {
			const Entity *u = e->gv.try_get(ref);
			if (u && u->playerid == player_index() && u->is_alive() && !is_building(u->type)) {
				if (!any) {
					host->cycle_stance(ref);
					target_stance = host->entity_stance(ref);
					any = true;
				} else {
					while (host->entity_stance(ref) != target_stance)
						host->cycle_stance(ref);
				}
			}
		}
		if (!any) return false;
		e->sfx.play_sfx(SfxId::hud_click);
		const char *lbl = target_stance == UnitStance::defensive ? tr("Thế: Phòng thủ") :
			target_stance == UnitStance::stand_ground ? tr("Thế: Đứng yên") : tr("Thế: Chủ động");
		return notify(lbl, true);
	}
	if (action == bb::delete_ent) {
		if (!e->client || !e->client->is_running()) return notify(tr("Bấm Tiếp tục để ra lệnh"));
		if (selected.empty()) return notify(tr("Chưa chọn đơn vị để xóa"));
		bool any = false;
		for (IdPoolRef ref : selected) {
			const Entity *u = e->gv.try_get(ref);
			if (u && u->playerid == player_index() && u->is_alive()) {
				e->client->entity_kill(ref);
				any = true;
			}
		}
		if (!any) return false;
		selected.clear();
		mobile_panel = 0;
		e->sfx.play_sfx(SfxId::hud_click);
		return notify(tr("Đã xóa đơn vị đã chọn"), true);
	}
	if (action >= bb::ally_toggle && action < bb::ally_toggle + int(MAX_PLAYERS)) {
		auto *host = dynamic_cast<Server *>(e->server.get());
		unsigned target = unsigned(action - bb::ally_toggle);
		if (target == player_index() || target >= e->gv.players.size()) return false;
		if (host) {
			host->toggle_ally(player_index(), target);
		} else if (e->client) {
			NetMatchCmd mc;
			mc.cmd = MatchCmdType::toggle_ally;
			mc.a = target;
			e->client->send_match_cmd(mc);
		} else return false;
		e->sfx.play_sfx(SfxId::chat);
		return notify(tr("Đã cập nhật quan hệ ngoại giao"), true);
	}
	if (action >= bb::tribute && action < bb::tribute + int(MAX_PLAYERS) * 4) {
		auto *host = dynamic_cast<Server *>(e->server.get());
		unsigned code = unsigned(action - bb::tribute);
		unsigned target = code / 4, kind = code % 4;
		if (target == player_index() || target >= e->gv.players.size()) return false;
		if (host) {
			if (!host->tribute(player_index(), target, kind, 100)) {
				e->sfx.play_sfx(SfxId::queue_error);
				return notify(tr("Cần ít nhất 100 tài nguyên để viện trợ"));
			}
		} else if (e->client) {
			const Resources &r = e->gv.players[player_index()].res;
			int have = kind == 0 ? r.food : kind == 1 ? r.wood : kind == 2 ? r.gold : r.stone;
			if (have < 100) { e->sfx.play_sfx(SfxId::queue_error); return notify(tr("Cần ít nhất 100 tài nguyên để viện trợ")); }
			NetMatchCmd mc;
			mc.cmd = MatchCmdType::tribute;
			mc.a = target; mc.b = kind; mc.c = 100;
			e->client->send_match_cmd(mc);
		} else return false;
		e->sfx.play_sfx(SfxId::chat);
		return notify(tr("Đã gửi viện trợ 100 tài nguyên"), true);
	}
	if (action >= bb::play_taunt && action < bb::play_taunt + 50) {
		unsigned tid = unsigned(action - bb::play_taunt);
		e->sfx.play_taunt(TauntId(tid));
		return notify(tr("Đã phát tín hiệu giọng nói"), true);
	}
	if (action != bb::center_camera) {
		feedback.clear();
		place_type = build_menu = -1;
		bb::arm_selection(action == bb::box_workers && !bb::selection_armed());
		if (action == bb::box_workers || action == bb::back) { mobile_panel = 0; return true; }
		if (action == bb::build_menu) {
			if (mobile_panel != bb::build_menu) {
				bool has_worker = false;
				for (IdPoolRef ref : selected) {
					const Entity *u = e->gv.try_get(ref);
					if (u && u->playerid == player_index() && u->is_alive() && is_worker(u->type)) { has_worker = true; break; }
				}
				if (!has_worker) {
					IdPoolRef pick = invalid_ref;
					for (const Entity &u : e->gv.entities) {
						if (u.playerid == player_index() && u.is_alive() && is_worker(u.type)) {
							pick = u.ref;
							if (u.state == EntityState::alive) break;
						}
					}
					if (pick != invalid_ref) selected = {pick};
				}
				if (auto *host = dynamic_cast<Server *>(e->server.get());
				    host && host->can_found_nomad_center(player_index())) {
					for (unsigned i = 0; i < choice_count; ++i)
						if (building_choices[i].type == EntityType::town_center) build_target = int(i);
				}
				mobile_panel = bb::build_menu;
			} else {
				mobile_panel = 0;
			}
			return true;
		}
		if ((action >= bb::build_menu && action <= bb::leave_menu) ||
		    action == bb::repair || action == bb::diplomacy_menu || action == bb::scores_menu ||
		    action == bb::cheat_menu || action == bb::chat_menu || action == bb::save_game) {
			auto *host = dynamic_cast<Server *>(e->server.get());
			if (action == bb::save_game) confirm_slot = 0;
			if (action == bb::save_game && !host)
				return notify(tr("Chỉ chủ phòng được lưu trận"));
			if (action == bb::cheat_menu) {
				if (!host || host->online()) return notify(tr("Không thể dùng cheat khi chơi online"));
				if (!host->cheats_enabled()) return notify(tr("Trận này chưa bật mã cheat"));
				if (mobile_panel != bb::cheat_menu) {
					cheat_page = 0;
					cheat_buf[0] = '\0';
					cheat_msg.clear();
					cheat_run_requested = cheat_focus_requested = false;
				}
			}
			mobile_panel = mobile_panel == action ? 0 : action;
			return true;
		}
		mobile_panel = 0;
	}
	const auto &all = e->gv.entities;
	auto mine = [&](const Entity &u) { return u.playerid == player_index() && u.is_alive(); };
	if (action == bb::idle || action == bb::home || action == bb::army || action == bb::find_barracks || action == bb::center_camera) {
		std::vector<IdPoolRef> pick;
		for (const Entity &u : all) {
			if (!mine(u)) continue;
			if (action == bb::idle ? is_worker(u.type) && u.state == EntityState::alive :
			    action == bb::army ? is_soldier(u.type) :
			    action == bb::find_barracks ? u.type == EntityType::barracks && !u.is_constructing() : u.type == EntityType::town_center)
				pick.push_back(u.ref);
		}
		if (pick.empty() && (action == bb::center_camera || action == bb::home)) {
			if (auto *host = dynamic_cast<Server *>(e->server.get());
			    host && host->can_found_nomad_center(player_index())) {
				for (const Entity &u : all)
					if (mine(u) && !u.is_garrisoned() && is_worker(u.type)) { pick.push_back(u.ref); break; }
			}
		}
		if (pick.empty()) {
			if (action == bb::center_camera) return false;
			return notify(action == bb::idle ? tr("Không có dân rảnh") : action == bb::army ? tr("Chưa có quân") : action == bb::find_barracks ? tr("Cần nhà lính") : tr("Không còn nhà chính"));
		}
		if (action == bb::find_barracks || action == bb::home) pick.resize(1);
		const Entity &focus = e->gv.get(pick.front());
		ImVec2 pos = e->tilepos(focus.x, focus.y);
		e->cam_x = pos.x;
		e->cam_y = pos.y;
		if (action != bb::center_camera) selected = pick;
		return true;
	}
	const Resources &res = e->gv.players[player_index()].res;
	if (e->cv.gameover) return notify(tr("Trận đấu đã kết thúc"));
	if (!e->client->is_running()) return notify(tr("Bấm Tiếp tục để ra lệnh"));
	if (action>=bb::research_tech && action<bb::research_tech+int(Upgrade::count)) {
		auto u=Upgrade(action-bb::research_tech);
		auto *host=dynamic_cast<Server *>(e->server.get());
		auto *lab=selected.size()==1 ? e->gv.try_get(selected.front()) : nullptr;
		if (!lab || !mine(*lab) || lab->type!=lab_for(u) || lab->is_constructing()) return false;
		auto dev=host ? host->development(player_index()) : e->gv.hud.dev;
		if (dev.busy(lab->ref, lab->type) || dev.technology_remaining(u)) return notify(tr("Đang nghiên cứu"));
		if (dev.learned(u)) return notify(tr("Đã nâng cấp"));
		if (!civ_allows_upgrade(e->gv.players[player_index()].init.civilization(), u))
			return notify(tr("Văn minh này không hỗ trợ"));
		if (!dev.can_learn(u)) return notify(tr("Chưa đủ đời hoặc thiếu công nghệ trước"));
		if (!res.can_afford(dev.price(u))) return notify(tr("Chưa đủ tài nguyên"));
		if (host) host->upgrade(e->cv.me,lab->ref,u);
		else e->client->entity_upgrade(lab->ref, u);
		return notify(tr("Đã bắt đầu nghiên cứu"),true);
	}
	bool extra=action>=bb::recruit && action<bb::recruit+int(EntityType::max);
	if (extra || action == bb::train_worker || action == bb::train_soldier || action == bb::advance || action == bb::equip) {
		bool soldier = action == bb::train_soldier;
		EntityType train=extra ? EntityType(action-bb::recruit) : soldier ? EntityType::melee1 : EntityType::villager;
		EntityType producer = extra ? producer_for(train) : soldier ? EntityType::barracks :
			action == bb::equip ? EntityType::storage_pit : EntityType::town_center;
		const Entity *b = selected.size() == 1 ? e->gv.try_get(selected.front()) : nullptr;
		if (!b || !mine(*b) || b->type != producer || b->is_constructing())
			return notify(tr("Chọn đúng nhà đã xây xong"));
		auto *server = dynamic_cast<Server *>(e->server.get());
		Development dev = server ? server->development(player_index()) : e->gv.hud.dev;
		if (action == bb::advance || action == bb::equip) {
			bool gear = action == bb::equip;
			if (dev.seconds || dev.busy(b->ref, b->type)) return notify(tr("Đang nghiên cứu"));
			if (!dev.available(gear)) return notify(gear ? tr("Đã đạt giới hạn trang bị của đời này") : tr("Đã lên đời cao nhất"));
			unsigned have_blds = server ? server->age_buildings(player_index()) : unsigned(e->gv.hud.age_blds);
			if (!gear && have_blds < 2) {
				std::string msg = tr("Cần 2 loại nhà khác nhau ở đời ") + std::to_string(dev.age);
				return notify(msg.c_str());
			}
			if (!res.can_afford(dev.cost(gear))) return notify(tr("Chưa đủ tài nguyên để nghiên cứu"));
			if (server) server->research(e->cv.me, b->ref, gear);
			else if (gear) e->client->entity_equip(b->ref);
			else e->client->entity_advance(b->ref);
			return notify(gear ? tr("Đã yêu cầu nâng trang bị") : tr("Đã yêu cầu lên đời"), true);
		}
		const auto need = training_requirement(train, dev, e->gv.players[player_index()].init.civilization());
		if (!need.empty()) return notify(need.c_str());
		if (!res.can_afford(e->gv.players[player_index()].init.cost(train))) return notify(tr("Chưa đủ tài nguyên"));
		auto q = server ? server->production(b->ref) : e->gv.hud.production(b->ref);
		if (q.queued >= 5) return notify(tr("Hàng đợi đã đầy"));
		e->client->entity_train(b->ref, train);
		selected = {b->ref};
		return notify(train!=EntityType::villager ? tr("Đã gửi lệnh luyện lính") : tr("Đã gửi lệnh xin dân"), true);
	}
	std::vector<IdPoolRef> workers;
	for (IdPoolRef ref : selected) {
		Entity *u = e->gv.try_get(ref);
		if (u && mine(*u) && is_worker(u->type)) workers.push_back(ref);
	}
	if (workers.empty()) return notify(tr("Hãy chọn dân trước"));
	selected = workers;
	for (const auto &choice : building_choices) if (choice.action==action) {
		EntityType type=choice.type;
		mobile_panel=bb::build_menu;
		auto *host=dynamic_cast<Server *>(e->server.get());
		auto dev=host ? host->development(player_index()) : e->gv.hud.dev;
		auto need=build_requirement(type,dev,player_index(),all,e->gv.players[player_index()].init.civilization(),
			host && type == EntityType::town_center && host->can_found_nomad_center(player_index()));
		if (!need.empty()) return notify(need.c_str());
		if (!res.can_afford(e->gv.players[player_index()].init.cost(type))) return notify(tr("Chưa đủ tài nguyên để xây"));
		place_type = (int)type;
		return true;
	}
	if (action == bb::hunt) {
		for (IdPoolRef ref : workers) {
			const Entity &worker = e->gv.get(ref);
			if (auto *host = dynamic_cast<Server *>(e->server.get())) {
				auto site = host->hunt_site(worker.x, worker.y, player_index());
				if (site == invalid_ref) return notify(tr("Không có thú săn nào đi tới được"));
				e->client->entity_infer(ref, site);
				continue;
			}
			const Entity *nearest = nullptr;
			float best = 32.f*32.f;
			for (const Entity &u : all) {
				if (!u.is_alive() || !is_huntable(u.type) || fog_at(int(u.x),int(u.y)) != 2) continue;
				float dx = u.x - worker.x, dy = u.y - worker.y;
				if (dx * dx + dy * dy < best) { best = dx * dx + dy * dy; nearest = &u; }
			}
			if (!nearest) return notify(tr("Không còn thú săn trên bản đồ"));
			e->client->entity_infer(ref, nearest->ref);
		}
		return notify(tr("Đã cử dân đi săn thú"), true);
	}
	EntityType resource = action == bb::wood ? EntityType::grass_tree1 : action == bb::food ? EntityType::berries :
		action == bb::gold ? EntityType::gold : EntityType::stone;
	for (IdPoolRef ref : workers) {
		const Entity &worker = e->gv.get(ref);
		if (auto *host=dynamic_cast<Server *>(e->server.get())) {
			auto site=host->gather_site(worker.x,worker.y,resource);
			if (site==invalid_ref) return notify(tr("Không có bãi tài nguyên nào đi tới được"));
			e->client->entity_infer(ref,site);
			continue;
		}
		const Entity *nearest = nullptr;
		float best = 1e20f;
		for (const Entity &u : all) {
			if (!u.is_alive() || !u.is_type(resource)) continue;
			float dx = u.x - worker.x, dy = u.y - worker.y;
			if (dx * dx + dy * dy < best) { best = dx * dx + dy * dy; nearest = &u; }
		}
		if (!nearest) return notify(tr("Đã hết tài nguyên này"));
		e->client->entity_infer(ref, nearest->ref);
	}
	return notify(tr("Đã giao việc cho nhóm dân"), true);
}
#endif

bool UICache::tile_at(float mx, float my, int &tx, int &ty, bool allow_unexplored) {
	// pick the tile whose diamond is closest to the point (the overlay
	// images of mixed tiles have holes, so their masks are not reliable)
	float best = 1.15f;
	const VisualTile *picked = nullptr;

	for (const VisualTile &vt : display_area) {
		float hw = vt.bnds.w * 0.5f, hh = vt.bnds.h * 0.5f;
		if (hw < 1 || hh < 1)
			continue;
		float cx = vt.bnds.x + hw, cy = vt.bnds.y + hh;
		float d = fabsf(mx - cx) / hw + fabsf(my - cy) / hh;
		if (d < best) {
			best = d;
			picked = &vt;
		}
	}

	if (!picked || (picked->unexplored && !allow_unexplored)) return false;
	tx = picked->tx;
	ty = picked->ty;
	return true;
}

bool UICache::valid_site(EntityType type, int tx, int ty) {
#ifdef BB_IOS
	if (auto *host = dynamic_cast<Server *>(e->server.get())) return host->valid_site(type,tx,ty);
#endif
	const EntityInfo &bi = entity_info.at((unsigned)type);
	int s = (int)bi.size;
	int x0 = tx - s / 2, y0 = ty - s / 2, x1 = x0 + s, y1 = y0 + s;
	bool ok = x0 >= 1 && y0 >= 1 && x1 < (int)e->gv.t.w && y1 < (int)e->gv.t.h;

	bool land=false,water=false;
	for (int yy=y0;ok && yy<y1;++yy) for (int xx=x0;xx<x1;++xx) {
		auto tile=Terrain::tile_type(e->gv.t.tile_at(xx,yy));
		land |= is_dry_land(tile);
		water |= is_water(tile);
		if (type!=EntityType::dock && !is_dry_land(tile)) ok=false;
	}
	if (type==EntityType::dock && (!land || !water)) ok=false;

	for (const Entity &o : e->gv.entities) {
		if (!ok)
			break;
		if (!o.is_alive())
			continue;
		if (is_resource(o.type) && o.x >= x0 && o.x < x1 && o.y >= y0 && o.y < y1)
			ok = false;
		if (is_building(o.type)) {
			int os = (int)entity_info.at((unsigned)o.type).size;
			int ox0 = (int)o.x - os / 2, oy0 = (int)o.y - os / 2, ox1 = ox0 + os, oy1 = oy0 + os;
			if (x0 < ox1 && ox0 < x1 && y0 < oy1 && oy0 < y1)
				ok = false;
		}
	}
	return ok;
}

void UICache::place_building(float mx, float my) {
	if (!e->client || !e->client->is_running()) {
		notify(tr("Bấm Tiếp tục để xây"));
		return;
	}
	EntityType type = (EntityType)place_type;
	int tx, ty;

	if (!tile_at(mx, my, tx, ty)) {
		notify(tr("Chọn một ô trên bản đồ"));
		e->sfx.play_sfx(SfxId::invalid_select);
		return;
	}

	if (!valid_site(type,tx,ty)) {
		notify(tr("Vị trí bị chắn hoặc sát mép bản đồ"));
		e->sfx.play_sfx(SfxId::invalid_select);
		return;
	}

	bool sent = false;
	for (IdPoolRef r : selected) {
		Entity *w = e->gv.try_get(r);
		if (!w || !w->is_alive() || w->playerid != player_index() || !is_worker(w->type))
			continue;

		e->client->entity_build(w->ref, type, (unsigned)tx, (unsigned)ty);
		sent = true;
	}

	if (!sent) {
		notify(tr("Cần chọn dân để xây"));
		e->sfx.play_sfx(SfxId::invalid_select);
		return;
	}

	e->play_dat(pc::sound::build);  // the Builder's command sound, as on the PC
	notify(tr("Đã giao việc xây dựng"), true);
	mobile_panel = 0;
	place_type = -1;
	build_menu = -1;
}

void UICache::mouse_right_process() {
	ZoneScoped;

	ImGuiIO &io = ImGui::GetIO();

	if (!(io.MouseDown[1] && io.MouseDownDuration[1] <= 0.0f))
		return;

	command_at(io.MousePos.x, io.MousePos.y);
}

IdPoolRef UICache::nearest_tap_target(float mx, float my, float radius) const {
	IdPoolRef best_ref = invalid_ref;
	float best_score = radius * radius + 100.f;
	for (const VisualEntity &v : entities) {
		const Entity *ent = e->gv.try_get(v.ref);
		if (!ent || !ent->is_alive() || ent->is_garrisoned()) continue;
		if (ent->playerid == player_index() && !ent->is_constructing() &&
		    ent->type != EntityType::farm && ent->type != EntityType::transport_boat && ent->type != EntityType::dock) continue;
		float cx = std::clamp(mx, v.x, v.x + v.w);
		float cy = std::clamp(my, v.y, v.y + v.h);
		float dx = mx - cx, dy = my - cy;
		float d2 = dx * dx + dy * dy;
		if (d2 > radius * radius) continue;
		float score = d2 + (is_tree(ent->type) ? 40.f : 0.f);
		if (score < best_score) {
			best_score = score;
			best_ref = v.ref;
		}
	}
	return best_ref;
}

void UICache::command_at(float mx, float my) {
	if (selected.empty())
		return;

	if (!e->client || !e->client->is_running()) {
		notify(tr("Bấm Tiếp tục để ra lệnh"));
		return;
	}
	int x, y;
	const bool has_tile = tile_at(mx, my, x, y, true);
	// In black fog, issue a ground command. A nearby visible sprite must not
	// turn this into a gather/attack command via the forgiving tap radius.
	{
		const bool black = has_tile && fog_at(x, y) == 0;
		std::vector<IdPoolRef> targets;
		collect(targets, mx, my);
		IdPoolRef t = !targets.empty() ? targets.front() :
			black ? invalid_ref : nearest_tap_target(mx, my, 24.f * ImGui::GetIO().DisplaySize.y / 600.f);

		if (t != invalid_ref) {
			const Entity *tgt = e->gv.try_get(t);
			bool played = false;
#ifdef BB_IOS
			if (tgt) {
				const bool foe = tgt->playerid != player_index() && tgt->playerid != Player::gaia;
				add_marker(tgt->x, tgt->y, foe ? MarkerKind::attack :
				           (is_resource(tgt->type) || tgt->playerid == Player::gaia) ? MarkerKind::work : MarkerKind::move, t);
			}
#endif
			for (IdPoolRef r : selected) {
				Entity *ent = e->gv.try_get(r);
				if (ent && ent->playerid == player_index() && ent->is_alive() && !ent->is_garrisoned() && !is_building(ent->type)) {
					e->client->entity_infer(ent->ref, t);
					if (!played) {
						played = true;
						e->play_dat(order_sound(*ent, tgt, player_index()));
					}
				}
			}

			return;
		}
	}

	// Actual accessibility is still decided by the simulation.
	if (!has_tile) return;
	int move_sound = -2;  // the first unit's
	for (IdPoolRef ref : selected) {
		const Entity *unit = e->gv.try_get(ref);
		if (unit && unit->is_alive() && !unit->is_garrisoned() && unit->playerid == player_index() && !unit->is_building()) {
			e->client->entity_move(ref, x, y);
			if (move_sound == -2) move_sound = pc::sounds_of(unit->type).move;
		}
	}
	if (move_sound != -2) {
		e->play_dat(move_sound);
#ifdef BB_IOS
		add_marker(float(x), float(y), MarkerKind::move);
#endif
	}
}

}

}
