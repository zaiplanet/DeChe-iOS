#include "../ui.hpp"

#include "../engine.hpp"
#include "../world/pc_rules.hpp"
#include "../world/carcass.hpp"
#include "../world/cheat_sprites.hpp"

#include <tracy/Tracy.hpp>

namespace aoe {

namespace ui {

static CheatPose cheat_pose(EntityState state) {
	switch (state) {
	case EntityState::moving:
	case EntityState::attack_follow: return CheatPose::moving;
	case EntityState::attack: return CheatPose::attack;
	case EntityState::dying: return CheatPose::dying;
	case EntityState::decaying: return CheatPose::dead;
	default: return CheatPose::idle;
	}
}

static io::DrsId unit_slp(const Entity &ent, EntityState state, const EntityImgInfo &info) {
	using ET = EntityType;
	using ST = EntityState;
	using U = Upgrade;
	auto pick = [&](unsigned die, unsigned atk, unsigned mov, unsigned alv) -> io::DrsId {
		if (state == ST::dying || state == ST::decaying) return (io::DrsId)die;
		if (state == ST::attack) return (io::DrsId)atk;
		if (state == ST::moving || state == ST::attack_follow) return (io::DrsId)mov;
		return (io::DrsId)alv;
	};
	const auto cheat_sheet = cheat_sprite_sheet(ent.type, cheat_pose(state));
	if (cheat_sheet.id) return (io::DrsId)cheat_sheet.id;
	if (state != ST::decaying) {
		if (ent.type == ET::photon_man) return pick(337, 223, 681, 439);
		if (ent.type == ET::emc2) return pick(316, 208, 659, 420);
		if (ent.type == ET::medusa) return pick(319, 210, 662, 423);
		if (ent.type == ET::melee1 && ent.has(U::axeman)) return pick(311, 205, 654, 415);
		if (ent.type == ET::swordsman) {
			if (ent.has(U::long_sword) || ent.has(U::legion)) return pick(333, 219, 677, 436);
			if (ent.has(U::broad_sword)) return pick(334, 220, 678, 437);
		}
		if (ent.type == ET::archer) {
			if (ent.has(U::composite_bow)) return pick(337, 223, 681, 439);
			if (ent.has(U::improved_bow)) return pick(309, 204, 653, 414);
		}
		if (ent.type == ET::cavalry && (ent.has(U::heavy_cavalry) || ent.has(U::cataphract))) return pick(319, 210, 662, 423);
		if (ent.type == ET::chariot && ent.has(U::scythe_chariot)) return pick(771, 764, 794, 781);
		if (ent.type == ET::war_elephant && ent.has(U::armored_elephant)) return pick(768, 760, 789, 776);
		if (ent.type == ET::hoplite && (ent.has(U::phalanx) || ent.has(U::centurion))) return pick(335, 221, 679, 438);
		if (ent.type == ET::catapult && ent.has(U::heavy_catapult)) return pick(316, 208, 659, 420);
		if (ent.type == ET::fishing_boat && ent.has(U::fishing_ship)) return (io::DrsId)(state == ST::dying ? 262 : 474);
		if (ent.type == ET::transport_boat && ent.has(U::heavy_transport)) return (io::DrsId)(state == ST::dying ? 262 : 648);
		if (ent.type == ET::trade_boat && ent.has(U::merchant_ship)) return (io::DrsId)(state == ST::dying ? 262 : 640);
		if (ent.type == ET::warship) {
			if (ent.has(U::trireme)) return (io::DrsId)(state == ST::dying ? 262 : 693);
			if (ent.has(U::war_galley)) return (io::DrsId)(state == ST::dying ? 262 : 691);
		}
	}
	switch (state) {
	case ST::dying: return info.slp_die;
	case ST::decaying: return info.slp_decay;
	case ST::attack: return info.slp_attack;
	case ST::attack_follow: return info.slp_attack_follow;
	case ST::moving: return info.slp_moving;
	default: return info.slp_alive;
	}
}

static unsigned safe_unit_frame(const ImageSet &set, const Entity &ent, const EntityImgInfo &info) {
	unsigned raw = unsigned(std::max(0.f, ent.subimage));
	size_t n = set.dynamic ? set.imgs.size() / MAX_PLAYERS : set.imgs.size();
	if (!n) return 0;
	unsigned info_mult = ent.state == EntityState::alive ? info.alive :
		ent.state == EntityState::dying ? info.dying :
		ent.state == EntityState::decaying ? info.decaying :
		ent.state == EntityState::attack ? info.attack : info.moving;
	if (info_mult == 0) info_mult = 1;
	if (uses_war4_hull(ent.type) && ent.state == EntityState::dying) return raw % info_mult;
	const auto cheat_sheet = cheat_sprite_sheet(ent.type, cheat_pose(ent.state));
	if (cheat_direction_step(cheat_sheet) > 1 && n == 5 * cheat_sheet.frames)
		return cheat_sheet_frame(cheat_sheet, raw, info_mult, true);
	if (cheat_sheet.id && n == cheat_sheet.frames * cheat_sheet.directions)
		return cheat_sheet_frame(cheat_sheet, raw, info_mult);
	if (!is_boat(ent.type) && n >= 5 && n % 5 == 0) {
		unsigned actual_mult = unsigned(n / 5);
		unsigned face = std::min(4u, raw / info_mult);
		unsigned local = raw % info_mult;
		return face * actual_mult + (local % actual_mult);
	}
	return raw % unsigned(n);
}

void UICache::load_entities() {
	ZoneScoped;
	
	ImGuiViewport *vp = ImGui::GetMainViewport();
	Assets &a = *e->assets.get();

	struct Style { unsigned architecture = 0, era = 0, color = 0; };
	Style styles[MAX_PLAYERS]{};
	auto *host = dynamic_cast<Server *>(e->server.get());
	// Ages pick the building art. Asking the host waits on the simulation's lock, so read
	// them four times a second rather than for every player on every frame.
	const unsigned now = SDL_GetTicks();
	if (host && (host_ages_tick == 0 || (now - host_ages_tick >= 250 && !host->ticking()))) {
		host_ages_tick = now ? now : 1;
		for (unsigned i = 1; i < MAX_PLAYERS && i < e->gv.players.size(); ++i)
			host_ages[i] = uint8_t(host->development(i).age);
	}
	for (unsigned i = 1; i < MAX_PLAYERS && i < e->gv.players.size(); ++i) {
		styles[i].architecture = pc::architecture(e->gv.players[i].init.civilization());
		unsigned age = host ? host_ages[i] : e->gv.hud.ages[i];
		styles[i].era = std::min(3u, std::max(1u, age) - 1);
		unsigned c = e->gv.players[i].init.color;
		styles[i].color = (c >= 1 && c <= 8) ? c : i;
	}
	auto pal_id = [&](unsigned pid) -> unsigned {
		return (pid >= 1 && pid < MAX_PLAYERS && styles[pid].color) ? styles[pid].color : pid;
	};

	// TODO collect dead entities first
	// TODO refactor this so we don't have to copy paste both for loops

	for (const Entity &ent : e->gv.entities) {
		if (!ent.is_alive() && is_building(ent.type)) {
			const EntityBldInfo &info = ent.bld_info();

			int x = ent.x, y = ent.y;
			uint8_t h = e->gv.t.h_at(x, y);

			ImVec2 tpos(e->tilepos(ent.x + 1, ent.y, left, top, h));
			float x0, y0;

			const gfx::ImageRef &tcp = a.at(info.slp_die);

			x0 = tpos.x - tcp.hotspot_x;
			y0 = tpos.y - tcp.hotspot_y;

			entities_deceased.emplace_back(ent.ref, tcp.ref, x0, y0, tcp.bnds.w, tcp.bnds.h, tcp.s0, tcp.t0, tcp.s1, tcp.t1, tpos.y + 0.1f, ent.xflip);
		} else if (ent.state != EntityState::decaying || is_cheat_car(ent.type)) {
			continue;
		} else if (is_objective(ent.type)) {
			float x = ent.x, y = ent.y;
			uint8_t h = e->gv.t.h_at((int)x, (int)y);
			ImVec2 tpos(e->tilepos(x + 1, y, left, top, h));
			io::DrsId gif = (io::DrsId)(ent.type == EntityType::artifact ? 244 : ent.type == EntityType::discovery_site ? 246 :
			                           ent.type == EntityType::syracuse_forum_flag ? 460 : 248);
			if (a.has_animation(gif)) {
				const ImageSet &s_tc = a.anim_at(gif);
				const gfx::ImageRef &tc = a.at(s_tc.try_at(pal_id(ent.playerid), 0));
				entities.emplace_back(ent.ref, tc.ref, tpos.x - tc.hotspot_x, tpos.y - tc.hotspot_y,
					tc.bnds.w, tc.bnds.h, tc.s0, tc.t0, tc.s1, tc.t1, tpos.y, false);
			}
		} else if (is_resource(ent.type)) {
			// resources cannot decay
			assert("decaying resource" == NULL);
		} else {
			// figure out orientation and animation
			float x = ent.x, y = ent.y;
			int ix = (int)x, iy = (int)y;
			uint8_t h = e->gv.t.h_at(ix, iy);
			ImVec2 tpos(e->tilepos(x + 1, y, left, top, h));

			assert(ent.state == EntityState::decaying);

			const EntityImgInfo &info = ent.img_info();
			io::DrsId gif = info.slp_decay;
			if (!a.has_animation(gif)) continue;

			const ImageSet &s_tc = a.anim_at(gif);
			if (s_tc.imgs.empty()) continue;
			IdPoolRef imgref = s_tc.try_at(pal_id(ent.playerid), safe_unit_frame(s_tc, ent, info));
			const gfx::ImageRef &tc = a.at(imgref);

			float x0 = tpos.x - tc.hotspot_x;
			float y0 = tpos.y - tc.hotspot_y;

			if (ent.xflip) {
				x0 = tpos.x - tc.bnds.w + tc.hotspot_x;
				entities_deceased.emplace_back(ent.ref, tc.ref, x0, y0, tc.bnds.w, tc.bnds.h, tc.s1, tc.t0, tc.s0, tc.t1, tpos.y, ent.xflip);
			} else {
				entities_deceased.emplace_back(ent.ref, tc.ref, x0, y0, tc.bnds.w, tc.bnds.h, tc.s0, tc.t0, tc.s1, tc.t1, tpos.y, ent.xflip);
			}
		}
	}

	for (const Entity &ent : e->gv.entities) {
		if (ent.state == EntityState::decaying || ent.is_garrisoned())
			continue;
		uint8_t vis = fog_at(int(ent.x), int(ent.y));
		if (ent.playerid != player_index()) {
			if (ent.playerid == Player::gaia) {
				bool dynamic_gaia = is_live_animal(ent.type) || ent.type == EntityType::bird1;
				if (vis < (dynamic_gaia ? 2 : 1)) continue;
			} else if (vis < (is_building(ent.type) ? 1 : 2)) {
				continue;
			}
		}
		ImVec2 origin = e->tilepos(ent.x+1, ent.y, left, top);
		if (origin.x < -240 || origin.y < -240 || origin.x > vp->WorkSize.x+240 ||
		    origin.y > vp->WorkSize.y+360) continue;

		if (is_building(ent.type)) {
			const EntityBldInfo &info = ent.bld_info();

			int x = ent.x, y = ent.y;
			uint8_t h = e->gv.t.h_at(x, y);

			ImVec2 tpos(e->tilepos(ent.x + 1, ent.y, left, top, h));
			if (int(entity_info.at((unsigned)ent.type).size)%2==0) tpos.x-=e->tw*.5f;
			float x0, y0;

			if (ent.state == EntityState::constructing) {
				// foundation stakes, more of them as the work progresses
				const EntityInfo &ei = entity_info.at((unsigned)ent.type);
				const ImageSet &s_c = a.anim_at(ei.size <= 2 ? io::DrsId::bld_construct2 : io::DrsId::bld_construct3);
				unsigned n = (unsigned)std::max<size_t>(1, s_c.dynamic ? s_c.imgs.size() / MAX_PLAYERS : s_c.imgs.size());
				unsigned frame = std::min<unsigned>(n - 1, (unsigned)(n * ent.stats.hp / std::max(1u, ent.stats.maxhp)));
				IdPoolRef imgref = s_c.try_at(pal_id(ent.playerid), frame);
				const gfx::ImageRef &img = a.at(imgref);

				x0 = tpos.x - img.hotspot_x;
				y0 = tpos.y - img.hotspot_y;
				entities.emplace_back(ent.ref, imgref, x0, y0, img.bnds.w, img.bnds.h, img.s0, img.t0, img.s1, img.t1, tpos.y, ent.xflip);
				continue;
			}

			const auto style = styles[ent.playerid % MAX_PLAYERS];
			unsigned bidx = unsigned(ent.type) < 17u ? unsigned(ent.type) : unsigned(EntityType::wall);
			const auto &model = pc::buildings[style.architecture][style.era][bidx];
			auto base = (io::DrsId)model.base, color = (io::DrsId)model.color;
			if (ent.type == EntityType::wall || ent.type == EntityType::gate) {
				if (ent.has(Upgrade::fortified_wall)) { base = (io::DrsId)23; color = (io::DrsId)42; }
				else if (ent.has(Upgrade::med_wall)) { base = (io::DrsId)25; color = (io::DrsId)44; }
			} else if (ent.type == EntityType::tower) {
				if (ent.has(Upgrade::guard_tower) || ent.has(Upgrade::ballista_tower)) { base = (io::DrsId)31; color = (io::DrsId)50; }
				else if (ent.has(Upgrade::sentry_tower)) { base = (io::DrsId)593; color = (io::DrsId)236; }
			}
			if (!a.has_animation(base)) { base = info.slp_base; color = info.slp_player; }
			if (!a.has_animation(color)) color = base;
			if (color != base) {
				const ImageSet &s_tc = a.anim_at(base);
				IdPoolRef imgref = s_tc.try_at(pal_id(ent.playerid), model.frame);
				const gfx::ImageRef &tc = a.at(imgref);

				x0 = tpos.x - tc.hotspot_x;
				y0 = tpos.y - tc.hotspot_y;

				entities.emplace_back(ent.ref, imgref, x0, y0, tc.bnds.w, tc.bnds.h, tc.s0, tc.t0, tc.s1, tc.t1, tpos.y, ent.xflip);
			}

			const ImageSet &s_tcp = a.anim_at(color);
			IdPoolRef imgref = s_tcp.try_at(pal_id(ent.playerid), model.frame);
			const gfx::ImageRef &tcp = a.at(imgref);

			x0 = tpos.x - tcp.hotspot_x;
			y0 = tpos.y - tcp.hotspot_y;

			entities.emplace_back(ent.ref, imgref, x0, y0, tcp.bnds.w, tcp.bnds.h, tcp.s0, tcp.t0, tcp.s1, tcp.t1, tpos.y + 0.1f, ent.xflip);

			// if building is damaged, add fire
			float hper = (float)ent.stats.hp / ent.stats.maxhp;

			if (hper <= 0.75f) {
				io::DrsId fid = io::DrsId::gif_bld_fire3;

				if (hper <= 0.25f)
					fid = io::DrsId::gif_bld_fire1;
				else if (hper <= 0.5f)
					fid = io::DrsId::gif_bld_fire2;

				const ImageSet &s_fire = a.anim_at(fid);
				const gfx::ImageRef &fimg = a.at(s_fire.try_at(ent.subimage));

				x0 = tpos.x - fimg.hotspot_x;
				y0 = tpos.y - fimg.hotspot_y;

				entities.emplace_back(ent.ref, fimg.ref, x0, y0, fimg.bnds.w, fimg.bnds.h, fimg.s0, fimg.t0, fimg.s1, fimg.t1, tpos.y + 0.2f, false);
			}
		} else if (is_objective(ent.type)) {
			float x = ent.x, y = ent.y;
			uint8_t h = e->gv.t.h_at((int)x, (int)y);
			ImVec2 tpos(e->tilepos(x + 1, y, left, top, h));
			io::DrsId gif = (io::DrsId)(ent.type == EntityType::artifact ? 244 : ent.type == EntityType::discovery_site ? 246 :
			                                   ent.type == EntityType::syracuse_forum_flag ? 460 : 248);
			if (a.has_animation(gif)) {
				const ImageSet &s_tc = a.anim_at(gif);
				const gfx::ImageRef &tc = a.at(s_tc.try_at(ent.type == EntityType::syracuse_forum_flag ? 3u : pal_id(ent.playerid), 0));
				entities.emplace_back(ent.ref, tc.ref, tpos.x - tc.hotspot_x, tpos.y - tc.hotspot_y,
					tc.bnds.w, tc.bnds.h, tc.s0, tc.t0, tc.s1, tc.t1, tpos.y, false);
			}
			if (ent.type == EntityType::discovery_site && a.has_animation((io::DrsId)459)) {
				const ImageSet &flags = a.anim_at((io::DrsId)459);
				unsigned placed = 0;
				for (unsigned pid = first_player_idx; pid < MAX_PLAYERS; ++pid) {
					if (!(unsigned(ent.subimage) & (1u << pid))) continue;
					const auto &flag = a.at(flags.try_at(pal_id(pid), 0));
					const float fx = tpos.x - flag.hotspot_x + 9.f + placed++ * 12.f;
					entities.emplace_back(ent.ref, flag.ref, fx, tpos.y - flag.hotspot_y,
						flag.bnds.w, flag.bnds.h, flag.s0, flag.t0, flag.s1, flag.t1, tpos.y + .01f, false);
				}
			}
		} else if (is_resource(ent.type)) {
			float x = ent.x, y = ent.y;
			int ix = (int)x, iy = (int)y;
			uint8_t h = e->gv.t.h_at(ix, iy);
			ImVec2 tpos(e->tilepos(x + 1, y, left, top, h));

			io::DrsId img = io::DrsId::ent_desert_tree1;

			switch (ent.type) {
				case EntityType::berries:
					img = io::DrsId::ent_berries;
					break;
				case EntityType::desert_tree1:
					img = io::DrsId::ent_desert_tree1;
					break;
				case EntityType::desert_tree2:
					img = io::DrsId::ent_desert_tree2;
					break;
				case EntityType::desert_tree3:
					img = io::DrsId::ent_desert_tree3;
					break;
				case EntityType::desert_tree4:
					img = io::DrsId::ent_desert_tree4;
					break;
				case EntityType::grass_tree1:
					img = io::DrsId::ent_grass_tree1;
					break;
				case EntityType::grass_tree2:
					img = io::DrsId::ent_grass_tree2;
					break;
				case EntityType::grass_tree3:
					img = io::DrsId::ent_grass_tree3;
					break;
				case EntityType::grass_tree4:
					img = io::DrsId::ent_grass_tree4;
					break;
				case EntityType::dead_tree1:
					img = ent.state == EntityState::decaying ? io::DrsId::ent_decay_tree : io::DrsId::ent_dead_tree1;
					break;
				case EntityType::dead_tree2:
					img = ent.state == EntityState::decaying ? io::DrsId::ent_decay_tree : io::DrsId::ent_dead_tree2;
					break;
				case EntityType::gazelle:
				case EntityType::dead_gazelle:
				case EntityType::elephant:
				case EntityType::dead_elephant:
				case EntityType::lion:
				case EntityType::dead_lion:
				case EntityType::crocodile:
				case EntityType::dead_crocodile:
				case EntityType::fish:
				case EntityType::gold:
				case EntityType::stone: {
					io::DrsId gif = ent.type == EntityType::gold ? io::DrsId::gif_gold : io::DrsId::gif_stone;
					unsigned frame = ent.subimage;
					if (ent.type == EntityType::fish) {
						gif = (io::DrsId)458;
						frame = 3 + (SDL_GetTicks() / 135 + unsigned(ent.x) * 3 + unsigned(ent.y) * 5) % 23;
					} else if (ent.type == EntityType::crocodile || ent.type == EntityType::lion) {
						bool gator=ent.type==EntityType::crocodile;
						gif=(io::DrsId)(ent.state==EntityState::attack ? (gator?217:222) :
							ent.state==EntityState::alive ? (gator?433:497) : (gator?673:680));
					} else if (is_carcass(ent.type)) {
						gif = (io::DrsId)(ent.type==EntityType::dead_crocodile ? 391 : ent.type==EntityType::dead_lion ? 397 : ent.type == EntityType::dead_gazelle ? 392 : 386);
						unsigned direction = 1 + unsigned(ent.x) % 3;
						frame = direction * 4;
					} else if (ent.type == EntityType::gazelle) {
						gif = (io::DrsId)(ent.state == EntityState::moving || ent.state == EntityState::attack_follow ? 478 : 479);
					} else if (ent.type == EntityType::elephant) {
						gif = (io::DrsId)(ent.state == EntityState::attack ? 215 :
							(ent.state == EntityState::moving || ent.state == EntityState::attack_follow) ? 667 : 428);
					}
					if (!a.has_animation(gif)) continue;
					const ImageSet &s_tc = a.anim_at(gif);
					if (s_tc.imgs.empty()) continue;
					IdPoolRef imgref = s_tc.try_at(frame % unsigned(s_tc.imgs.size()));
					const gfx::ImageRef &tc = a.at(imgref);

					float x0 = tpos.x - tc.hotspot_x;
					float y0 = tpos.y - tc.hotspot_y;

					if (ent.xflip) {
						x0 = tpos.x - tc.bnds.w + tc.hotspot_x;
						entities.emplace_back(ent.ref, tc.ref, x0, y0, tc.bnds.w, tc.bnds.h, tc.s1, tc.t0, tc.s0, tc.t1, tpos.y, ent.xflip);
					} else {
						entities.emplace_back(ent.ref, tc.ref, x0, y0, tc.bnds.w, tc.bnds.h, tc.s0, tc.t0, tc.s1, tc.t1, tpos.y, ent.xflip);
					}

					continue;
				}
			}

			const gfx::ImageRef &tc = a.at(img);

			float x0 = tpos.x - tc.hotspot_x;
			float y0 = tpos.y - tc.hotspot_y;

			entities.emplace_back(ent.ref, tc.ref, x0, y0, tc.bnds.w, tc.bnds.h, tc.s0, tc.t0, tc.s1, tc.t1, tpos.y, ent.xflip);
		} else {
			// figure out orientation and animation
#ifdef BB_IOS
			const ImVec2 drawn = smooth_pos(ent);
			float x = drawn.x, y = drawn.y;
#else
			float x = ent.x, y = ent.y;
#endif
			int ix = (int)x, iy = (int)y;
			uint8_t h = e->gv.t.h_at(ix, iy);
			ImVec2 tpos(e->tilepos(x + 1, y, left, top, h));

			io::DrsId gif = io::DrsId::gif_bird1;
			const EntityImgInfo &info = ent.img_info();

			// The PC DAT references three same-origin layers for the catapult ships and the barge.
			if (uses_war4_hull(ent.type) && ent.state != EntityState::dying) {
				const unsigned raw = unsigned(std::max(0.f, ent.subimage));
				const unsigned facing = std::min(4u, raw / 9u) * 2u;
				const unsigned indices[] = {facing, facing, facing * 9u + raw % 9u};
				const io::DrsId sheets[] = {(io::DrsId)693, (io::DrsId)695, (io::DrsId)584};
				for (unsigned i = 0; i < 3; ++i) {
					if (!a.has_animation(sheets[i])) continue;
					const ImageSet &layer = a.anim_at(sheets[i]);
					if (layer.imgs.empty()) continue;
					const auto &tc = a.at(layer.try_at(pal_id(ent.playerid), indices[i]));
					const float x0 = tpos.x - (ent.xflip ? tc.bnds.w - tc.hotspot_x : tc.hotspot_x);
					const float y0 = tpos.y - tc.hotspot_y;
					entities.emplace_back(ent.ref, tc.ref, x0, y0, tc.bnds.w, tc.bnds.h,
						ent.xflip ? tc.s1 : tc.s0, tc.t0, ent.xflip ? tc.s0 : tc.s1, tc.t1,
						tpos.y + float(i)*.01f, ent.xflip);
				}
				continue;
			}
			gif = unit_slp(ent, ent.state, info);
			if (ent.state == EntityState::attack && ent.type == EntityType::hunter) {
				for (const Entity &other : e->gv.entities) {
					// The client receives positions quantized to 1/127 tile on each axis.
					if (other.is_alive() && is_carcass(other.type) &&
					    within_meat_reach(other.x - ent.x, other.y - ent.y, .012f)) {
						gif = (io::DrsId)626;
						break;
					}
				}
			}
			if (!a.has_animation(gif)) {
				if (is_cheat_car(ent.type) && ent.state == EntityState::dying) continue;
				gif = info.slp_alive;
			}
			if (!a.has_animation(gif)) continue;

			const ImageSet &s_tc = a.anim_at(gif);
			if (s_tc.imgs.empty()) continue;
			unsigned color_idx = pal_id(ent.playerid);
			IdPoolRef imgref = s_tc.try_at(color_idx, safe_unit_frame(s_tc, ent, info));
			const gfx::ImageRef &tc = a.at(imgref);

			float x0 = tpos.x - tc.hotspot_x;
			float y0 = tpos.y - tc.hotspot_y;

			const bool xflip = ent.xflip && !(ent.state == EntityState::dying &&
				(uses_war4_hull(ent.type) || cheat_sprite_sheet(ent.type, CheatPose::dying).directions == 1));
			if (xflip) {
				x0 = tpos.x - tc.bnds.w + tc.hotspot_x;
				entities.emplace_back(ent.ref, tc.ref, x0, y0, tc.bnds.w, tc.bnds.h, tc.s1, tc.t0, tc.s0, tc.t1, tpos.y, xflip);
			} else {
				entities.emplace_back(ent.ref, tc.ref, x0, y0, tc.bnds.w, tc.bnds.h, tc.s0, tc.t0, tc.s1, tc.t1, tpos.y, xflip);
			}
		}
	}
}

}

}
