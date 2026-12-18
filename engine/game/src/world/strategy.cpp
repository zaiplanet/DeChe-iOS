#include "classic_cheats.hpp"
#include "../localization.hpp"
#include "../server.hpp"
#include "pc_maps.hpp"
#include "pc_random_maps.hpp"
#include "techtree.hpp"
#include "campaign_goals.hpp"
#include "pc_clock.hpp"

#include <bitset>
#include <cmath>
#include <limits>
#include <string_view>

namespace aoe {

Entity *World::nearest_enemy(const Entity &unit, float radius, std::vector<Entity *> *targets) {
	Entity *nearest = nullptr;
	float best = radius < 0 ? std::numeric_limits<float>::max() : radius * radius;
	const WorldView view(*this);
	auto consider = [&](Entity &other) {
		if (!other.is_alive() || other.is_garrisoned() || other.playerid == Player::gaia || other.playerid == unit.playerid ||
		    other.type == EntityType::bird1 || is_resource(other.type) || is_objective(other.type)) return;
		if (view.is_allied(unit.playerid, other.playerid) || !view.campaign_auto_target(unit, other)) return;
		float dx = other.x - unit.x, dy = other.y - unit.y;
		float distance = dx * dx + dy * dy;
		if (distance >= best) return;
		unsigned rng = unit.attack_range(&other);
		if (!unit.is_building() && !is_boat(unit.type) && distance > float(rng * rng) &&
		    !WorldView(*this).reachable(unit.x,unit.y,other)) return;
		best=distance;
		nearest=&other;
	};
	// An offline scenario can have nearly 9,000 trees. Collect the non-Gaia
	// entries once per combat pass, in the same order as the full scan so
	// equal-distance targets tie exactly as before. Recheck live state on use.
	if (targets && match_mode == MatchMode::Offline && map_mode == 2 && campaign_loaded) {
		if (targets->empty()) {
			for (auto &kv : entities)
				if (kv.second.playerid != Player::gaia) targets->push_back(&kv.second);
		}
		for (auto *other : *targets) consider(*other);
	} else {
		for (auto &kv : entities) consider(kv.second);
	}
	return nearest;
}

bool World::ai_build(Entity &worker, EntityType type, int x, int y) {
	if (!players.at(worker.playerid).res.can_afford(players.at(worker.playerid).init.cost(type))) return false;
	for (int radius = 4; radius <= 14; ++radius) {
		for (int dy = -radius; dy <= radius; ++dy) {
			for (int dx = -radius; dx <= radius; ++dx) {
				if (std::abs(dx) != radius && std::abs(dy) != radius) continue;
				if (!can_place(type, x + dx, y + dy)) continue;
				if ((type == EntityType::town_center && nomad_start()) ||
				    (type == EntityType::wonder && campaign_kills.needs_wonder(worker.playerid))) {
					Entity footprint(invalid_ref, type, worker.playerid, float(x + dx), float(y + dy));
					if (!WorldView(*this).reachable(worker.x, worker.y, footprint)) continue;
				}
				task_build(worker, invalid_ref, type, x + dx, y + dy);
				return true;
			}
		}
	}
	return false;
}

Development World::development(unsigned pid) {
	std::lock_guard<std::mutex> lock(m);
	return pid < players.size() ? players[pid].development : Development{};
}

unsigned World::age_buildings(unsigned pid, unsigned current_age) const {
	using E = EntityType;
	// Original AoE manual, Advances in ages: distinct completed building
	// types are counted. Dock is a Stone Age building only.
	std::bitset<unsigned(E::max)> types;
	auto qualifies = [&](E t) {
		if (current_age == 1) return t == E::barracks || t == E::granary || t == E::storage_pit || t == E::dock;
		if (current_age == 2) return t == E::market || t == E::range || t == E::stable;
		if (current_age == 3) return t == E::temple || t == E::academy || t == E::siege || t == E::government;
		return false;
	};
	for (const auto &kv : entities) {
		const Entity &e = kv.second;
		if (e.playerid == pid && e.is_alive() && !e.is_constructing() && qualifies(e.type))
			types.set(unsigned(e.type));
	}
	return types.count();
}

bool World::can_advance(unsigned pid) const {
	if (pid >= players.size()) return false;
	const Development &dev = players[pid].development;
	if (!dev.available(false) || age_buildings(pid, dev.age) < 2) return false;
	for (const auto &kv : entities) {
		const auto &e = kv.second;
		if (e.type == EntityType::town_center && e.playerid == pid &&
		    e.is_alive() && !e.is_constructing())
			return true;
	}
	return false;
}

bool World::research(unsigned pid, bool gear, IdPoolRef ref) {
	Player &player = players.at(pid);
	Development &dev = player.development;
	prune_research(pid);
	if (ref != invalid_ref && dev.busy(ref, gear ? EntityType::storage_pit : EntityType::town_center)) return false;
	Resources cost = dev.cost(gear);
	if (!dev.available(gear) || (!gear && !can_advance(pid)) || !player.res.can_afford(cost)) return false;
	player.res -= cost;
	resources_out.emplace(pid);
	dev.equipping = gear;
	dev.lab = ref;
	dev.seconds = gear ? 15 : pc::ages[dev.age-1].seconds;
	return true;
}

void World::prune_research(unsigned pid) {
	Development &dev = players.at(pid).development;
	auto valid = [&](IdPoolRef ref, EntityType type) {
		const auto *e = entities.try_get(ref);
		return e && e->playerid == pid && e->is_alive() && !e->is_constructing() && e->type == type;
	};
	for (auto it = dev.jobs.begin(); it != dev.jobs.end(); ) {
		if (!valid(it->first, lab_for(it->second.upgrade))) it = dev.jobs.erase(it);
		else ++it;
	}
	auto type = is_upgrade(dev.project) ? lab_for(dev.project) :
	            (dev.equipping ? EntityType::storage_pit : EntityType::town_center);
	if (dev.seconds && (dev.lab != invalid_ref || is_upgrade(dev.project)) && !valid(dev.lab, type)) {
		dev.seconds = 0;
		dev.project = Upgrade::count;
		dev.lab = invalid_ref;
		dev.equipping = false;
	}
}

bool World::start_technology(const Entity &lab, Upgrade u) {
	if (!is_upgrade(u) || !lab.is_alive() || lab.is_constructing() || lab.type != lab_for(u)) return false;
	const auto pid = lab.playerid;
	auto &owner = players.at(pid);
	auto &dev = owner.development;
	prune_research(pid);
	if (dev.busy(lab.ref, lab.type) || !civ_allows_upgrade(owner.init.civilization(), u) || !dev.can_learn(u)) return false;
	const auto price = dev.price(u);
	if (!owner.res.can_afford(price)) return false;
	dev.jobs.emplace(lab.ref, TechnologyJob{u, pc::techs[unsigned(u)].seconds});
	owner.res -= price;
	resources_out.emplace(pid);
	return true;
}

void World::equip_unit(Entity &unit, unsigned levels) {
	if (!is_soldier(unit.type) || unit.type==EntityType::priest || is_boat(unit.type) || is_campaign_hero(unit.type)) return;
	unit.stats.attack += levels;
	unit.stats.attack_bld += levels;
	unit.stats.maxhp += 5 * levels;
	unit.stats.hp += 5 * levels;
}

// On these Standard missions each completed Wonder has its own clock. The
// otherwise-unused V4 work_credit on *that building* stores simulation ticks
// remaining. Replacements start from zero credit; repairs do not restart it.
void World::tick_standard_wonders(bool advance) {
	unsigned first = pc::wonder_duration + 1, lead = 0;
	bool tie = false;
	for (auto it = wonder_sites.begin(); it != wonder_sites.end();) {
		Entity *site = entities.try_get(*it);
		if (!site || site->type != EntityType::wonder || !site->is_alive()) {
			it = wonder_sites.erase(it);
			continue;
		}
		++it;
		if (site->is_constructing() || !site->playerid || site->playerid >= players.size()) continue;
		const auto &owner = players[site->playerid];
		if (!owner.alive) continue;
		const unsigned team = owner.init.team ? owner.init.team : site->playerid;
		auto &left = site->work_credit;
		// Foundation became complete in this tick's preceding entity phase:
		// do not also charge its first elapsed tick on that same update.
		if (!left) left = pc::wonder_duration;
		else if (advance) --left;
		if (left < first) { first = left; lead = team; tie = false; }
		else if (left == first && lead != team) tie = true;
	}
	wonder_team = tie ? 0 : lead;
	wonder_ticks = lead ? (first + DEFAULT_TICKS_PER_SECOND - 1) / DEFAULT_TICKS_PER_SECOND : 0;
	wonder_years = lead ? (first + pc::ticks_per_year - 1) / pc::ticks_per_year : 0;
	// No documented PC tie-break. A same-tick finish by opposing teams
	// draws rather than allowing entity order to pick the winner.
	if (advance && !first) {
		if (tie) drawn = true;
		stop(wonder_team);
	}
}

void World::update_objectives() {
	unsigned total_obj = 0, owner_team = 0;
	bool mixed_obj = false;
	unsigned wonder_t = 0;
	bool mixed_wonder = false;
	const bool skirmish = match_mode == MatchMode::Offline && (map_mode == 0 || map_mode == 1);
	bool has_pieces[MAX_PLAYERS]{};
	for (auto &kv : entities) {
		Entity &e = kv.second;
		if (!e.is_alive()) continue;
		if (e.type == EntityType::wonder && !e.is_constructing() && e.playerid >= first_player_idx) {
			unsigned tm = players.at(e.playerid).init.team;
			if (!wonder_t) wonder_t = tm;
			else if (wonder_t != tm) mixed_wonder = true;
		}
		if (e.type == EntityType::discovery_site || e.type == EntityType::syracuse_forum_flag) continue;
		if (!is_objective(e.type)) {
			if (skirmish && e.playerid < MAX_PLAYERS && !is_resource(e.type)) has_pieces[e.playerid] = true;
			continue;
		}
		unsigned cap_pid = 0;
		bool contested = false;
		if (!e.is_garrisoned()) for (const auto &ukv : entities) {
			const Entity &u = ukv.second;
			if (u.playerid < first_player_idx || !u.is_alive() || u.is_garrisoned() ||
			    u.is_building() || is_resource(u.type) || is_objective(u.type)) continue;
			if (std::hypot(u.x - e.x, u.y - e.y) > 2.4f) continue;
			unsigned tm = players.at(u.playerid).init.team;
			if (!cap_pid) cap_pid = u.playerid;
			else if (players.at(cap_pid).init.team != tm) { contested = true; break; }
		}
		if (!e.is_garrisoned() && !contested && cap_pid && cap_pid != e.playerid) {
			players[e.playerid].lost_entity(e.ref, false);
			e.playerid = cap_pid;
			players[cap_pid].new_entity(e);
			dirty_entities.emplace(e.ref);
		}
		++total_obj;
		if (e.playerid >= first_player_idx) {
			unsigned tm = players.at(e.playerid).init.team;
			if (!owner_team) owner_team = tm;
			else if (owner_team != tm) mixed_obj = true;
		} else {
			mixed_obj = true;
		}
	}
	// A captured relic alone cannot act or be attacked. Release it when its
	// owner is otherwise eliminated, but never interrupt an all-relic victory.
	if (skirmish && mixed_obj && owner_team) {
		for (auto &kv : entities) {
			Entity &e = kv.second;
			if (!is_objective(e.type) || !e.is_alive() || e.playerid == Player::gaia ||
			    e.playerid >= MAX_PLAYERS || has_pieces[e.playerid]) continue;
			players[e.playerid].lost_entity(e.ref, false);
			e.playerid = Player::gaia;
			players[Player::gaia].new_entity(e);
			dirty_entities.emplace(e.ref);
		}
	}
	// Both Score and Time Limit count these holdings as points, not as
	// separate countdown victories. Capture itself still occurs above.
	if (scored_skirmish()) {
		wonder_team = wonder_ticks = objective_team = objective_ticks = 0;
		return;
	}
	if (standard_wonders) {
		// None of these three original rosters contains artifacts or ruins.
		objective_team = objective_ticks = 0;
		return;
	}
	// Still capture objectives above, but neither a held relic nor a preplaced
	// Wonder can substitute for the scenario's own victory/loss conditions.
	if (const auto *rule = campaign::rule(map_index);
	    match_mode == MatchMode::Offline && map_mode == 2 && campaign_loaded &&
	    rule && rule->applies_to(campaign_briefing, !campaign_entity_ids.empty(), campaign_kills.map != 0)) {
		wonder_team = wonder_ticks = objective_team = objective_ticks = 0;
		return;
	}
	if (wonder_t && !mixed_wonder && players.size() > first_player_idx + 1u) {
		if (wonder_team != wonder_t) { wonder_team = wonder_t; wonder_ticks = 200; }
		else if (wonder_ticks > 0 && --wonder_ticks == 0) { stop(wonder_team); return; }
	} else {
		wonder_team = wonder_ticks = 0;
	}
	if (total_obj > 0 && owner_team && !mixed_obj && players.size() > first_player_idx + 1u) {
		if (objective_team != owner_team) { objective_team = owner_team; objective_ticks = 200; }
		else if (objective_ticks > 0 && --objective_ticks == 0) { stop(objective_team); return; }
	} else {
		objective_team = objective_ticks = 0;
	}
	if (map_mode == 2 && campaign_loaded && players.size() > first_player_idx) {
		// Legacy 15/16 saves retain their serialized seconds; the mere
		// mention of a Wonder in the original text must not bypass the timer.
		if (match_mode == MatchMode::Offline && campaign::standard_mission(map_index)) return;
		// Known solo scenarios have explicit goals in tick_players. In particular
		// Foraging mentions hunting and food costs, neither of which wins it.
		if (map_index == 0 || map_index == 1 || map_index == 3 || map_index == 59) return;
		std::string brief = campaign_briefing;
		if (map_index < pc_map_count) {
			brief += " ";
			brief += pc_maps[map_index].title;
		}
		for (char &ch : brief) if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
		unsigned p1_workers = 0, obj_total = 0, obj_p1 = 0;
		bool p1_wonder = false;
		for (const auto &kv : entities) {
			const Entity &e = kv.second;
			if (!e.is_alive()) continue;
			if (e.playerid == first_player_idx && is_worker(e.type)) ++p1_workers;
			if (e.playerid == first_player_idx && e.type == EntityType::wonder && !e.is_constructing()) p1_wonder = true;
			if (is_objective(e.type)) {
				++obj_total;
				if (e.playerid == first_player_idx) ++obj_p1;
			}
		}
		unsigned p1_team = players[first_player_idx].init.team ? players[first_player_idx].init.team : first_player_idx;
		auto win_if = [&](bool cond) { if (cond) stop(p1_team); };
		// Dawn's briefing also mentions "500 food": that is the cost of advancing,
		// not the victory condition. Resolve the known mission before scanning hints.
		if (map_index < pc_map_count && std::string_view(pc_maps[map_index].title) == "Dawn of a New Age") {
			win_if(players[first_player_idx].development.age >= 2);
		} else if (brief.find("7 villagers") != std::string::npos || brief.find("hunting") != std::string::npos) {
			win_if(p1_workers >= 7);
		} else if (brief.find("500 food") != std::string::npos || brief.find("foraging") != std::string::npos) {
			win_if(players[first_player_idx].res.food >= 500);
		} else if (brief.find("tool age") != std::string::npos || brief.find("homelands") != std::string::npos) {
			win_if(players[first_player_idx].development.age >= 2);
		} else if (brief.find("bronze age") != std::string::npos) {
			win_if(players[first_player_idx].development.age >= 3);
		} else if (brief.find("iron age") != std::string::npos) {
			win_if(players[first_player_idx].development.age >= 4);
		} else if (brief.find("wonder") != std::string::npos) {
			win_if(p1_wonder);
		} else if (brief.find("discoveries") != std::string::npos || brief.find("artifact") != std::string::npos ||
		           brief.find("ruins") != std::string::npos) {
			win_if(obj_total > 0 && obj_p1 == obj_total);
		}
	}
}

void World::tick_strategy() {
	if (standard_wonders) {
		if (gameover) return;
		tick_standard_wonders(true);
		if (gameover) return;
	}
	// Strategy runs once per game second, independently of the rendering frame rate:
	// objectives, research and ages for everyone on the second's first tick. Each player's
	// decisions run once a second too, but on a tick of its own, so one step never makes
	// every computer player think at once (that was a hitch of several frames each second).
	const unsigned slot = unsigned(++strategy_ticks % DEFAULT_TICKS_PER_SECOND);
	const bool second = slot == 0;
	auto think_slot = [](unsigned pid) { return 1u + (pid * 3u) % (DEFAULT_TICKS_PER_SECOND - 1u); };
	if (!second) {
		bool any = false;
		for (unsigned pid = first_player_idx; pid < players.size(); ++pid) any |= think_slot(pid) == slot;
		if (!any) return;
	} else {
		update_objectives();
		if (gameover) return;
	}
	unsigned previous_high = 0;
	for (unsigned pid = first_player_idx; pid < players.size(); ++pid)
		previous_high = std::max(previous_high, players[pid].development.age);
	for (unsigned pid = first_player_idx; pid < players.size(); ++pid) {
		if (!second && think_slot(pid) != slot) continue;
		Player &player = players[pid];
		if (!player.alive) continue;
		const bool cpu = player.type == PlayerType::cpu;
		const pc_ai::Profile *profile = nullptr;
		if (cpu && match_mode == MatchMode::Offline && map_mode <= 1) {
			if (!player.ai_profile)
				player.ai_profile = pc_ai::load(game_root, player.init.civilization(), pc_ai::naval_map(pc_tiles));
			if (!player.ai_profile->buildings.empty()) profile = &*player.ai_profile;
		}
		std::array<unsigned, unsigned(EntityType::max)> strength{};
		std::vector<IdPoolRef> workers, soldiers;
		std::map<EntityType,Entity*> buildings;
		unsigned farms=0;
		Entity *center = nullptr, *barracks = nullptr;
		bool house_pending = false, barracks_pending = false, storage = false, storage_pending = false;
		unsigned queued = 0;
		for (const auto &q : train_queues) {
			Entity *b = entities.try_get(q.first);
			if (b && b->playerid == pid) {
				queued += (unsigned)q.second.units.size();
				if (profile) for (auto type : q.second.units) ++strength.at(unsigned(type));
			}
		}
		for (auto &kv : entities) {
			Entity &e = kv.second;
			if (e.playerid != pid || !e.is_alive()) continue;
			if (profile) ++strength.at(unsigned(e.type));
			if (is_worker(e.type)) workers.push_back(e.ref);
			if (is_soldier(e.type) && e.type!=EntityType::priest) soldiers.push_back(e.ref);
			if (e.is_building()) {
				if (!buildings.count(e.type) || !e.is_constructing()) buildings[e.type]=&e;
				if (e.type==EntityType::farm) ++farms;
			}
			if (e.type == EntityType::town_center && !e.is_constructing()) center = &e;
			if (e.type == EntityType::barracks) {
				barracks_pending = e.is_constructing();
				if (!e.is_constructing()) barracks = &e;
			}
			if (e.type == EntityType::storage_pit) {
				if (e.is_constructing()) storage_pending = true;
				else storage = true;
			}
			if (e.type == EntityType::house && e.is_constructing()) house_pending = true;
		}
		Development &dev = player.development;
		if (second) {
			prune_research(pid);
			bool completed = false, upgraded = false;
			for (auto it = dev.jobs.begin(); it != dev.jobs.end(); ) {
				auto &job = it->second;
				if (cheat_steroids && job.seconds > 1) job.seconds = 1;
				if (--job.seconds) { ++it; continue; }
				dev.completed.set(job.upgrade);
				upgraded = completed = true;
				it = dev.jobs.erase(it);
			}
			if (cheat_steroids && dev.seconds > 1) dev.seconds = 1;
			if (dev.seconds && --dev.seconds == 0) {
				if (is_upgrade(dev.project)) {
					dev.completed.set(dev.project);
					upgraded = true;
				} else if (dev.equipping) {
					++dev.gear;
					for (IdPoolRef ref : soldiers) {
						equip_unit(entities.at(ref), 1);
						dirty_entities.emplace(ref);
					}
				} else ++dev.age;
				dev.project = Upgrade::count;
				dev.lab = invalid_ref;
				dev.equipping = false;
				completed = true;
			}
			if (upgraded) {
				for (auto &kv : entities) {
					auto &unit = kv.second;
					if (unit.playerid != pid || !unit.is_alive()) continue;
					unit.apply_upgrades(campaign_kills.keep_tier(unit, dev.completed));
					dirty_entities.emplace(unit.ref);
				}
			}
			if (completed) push_hud_sync();
		}
		if (second) continue;  // the decisions below run on this player's own tick
		// These destroy-Wonder missions do not preplace the required P3/P2
		// Wonder. Issue a normal paid order from the authored city workers;
		// subsequent passes can resume an abandoned foundation.
		if (cpu && campaign_kills.needs_wonder(pid)) {
			const auto project = buildings.find(EntityType::wonder);
			auto *site = project == buildings.end() ? nullptr : project->second;
			for (auto ref : workers) {
				if (site && !site->is_constructing()) break;
				auto &worker = entities.at(ref);
				if (worker.delivering() || worker.is_garrisoned()) continue;
				const auto *target = entities.try_get(worker.target_ref);
				if (target && worker.can_build(*target)) continue;
				if (!site) {
					if (!ai_build(worker, EntityType::wonder, int(worker.x), int(worker.y))) continue;
					site = entities.try_get(worker.target_ref);
					if (!site || site->type != EntityType::wonder) break;
				} else if (WorldView(*this).reachable(worker.x, worker.y, *site) && worker.task_attack(*site)) {
					dirty_entities.emplace(ref);
				}
			}
		}
		if (cpu && !center && !workers.empty() && nomad_start()) {
			auto site = buildings.find(EntityType::town_center);
			for (const auto ref : workers) {
				Entity &worker = entities.at(ref);
				if (site == buildings.end()) {
					if (ai_build(worker, EntityType::town_center, int(worker.x), int(worker.y))) break;
				} else if (worker.target_ref != site->second->ref && worker.task_attack(*site->second)) {
					dirty_entities.emplace(ref);
				}
			}
		}
		if (cpu && center && !workers.empty()) {
			Entity *builder = nullptr;
			for (IdPoolRef ref : workers) {
				Entity &worker = entities.at(ref);
				if (worker.delivering()) continue;
				Entity *target = entities.try_get(worker.target_ref);
				if (target && (worker.can_build(*target) || worker.can_farm(*target))) continue;
				builder = &worker;
				break;
			}
			unsigned cap = 0, pop = population(pid, &cap);
			if (builder && !house_pending && cap < scn.popcap && pop + queued >= cap)
				ai_build(*builder, EntityType::house, (int)center->x, (int)center->y);
			else if (builder && !barracks && !barracks_pending)
				ai_build(*builder, EntityType::barracks, (int)center->x, (int)center->y);
			else if (builder && !storage && !storage_pending)
				ai_build(*builder, EntityType::storage_pit, (int)center->x, (int)center->y);
			else if (builder && storage && (dev.age>=2 || !buildings.count(EntityType::granary)) && player.res.wood>=120) {
				using E=EntityType;
				auto plan=[&](E type) {
					if (buildings.count(type) || dev.age<unlock_age(type) || !civ_allows_unit(player.init.civilization(), type)) return false;
					auto need=prerequisite(type);
					if (need!=E::max && (!buildings.count(need) || buildings[need]->is_constructing())) return false;
					return ai_build(*builder,type,int(center->x),int(center->y));
				};
				auto profile_build = [&] {
					if (profile) for (const auto &step : profile->buildings)
						if (step.age <= dev.age && plan(step.type)) return true;
					return false;
				};
				if (!plan(E::granary) && dev.age>=2 && !plan(E::market) && buildings.count(E::market) &&
				    !buildings[E::market]->is_constructing()) {
					if (farms<2+ai_level && (!farms || !buildings[E::farm]->is_constructing()))
						ai_build(*builder,E::farm,int(center->x),int(center->y));
					else if (!profile_build() && !plan(E::range) && !plan(E::stable) && !plan(E::government)) {
						if (!plan(E::academy) && !plan(E::siege) && !plan(E::temple)) {
							if (!buildings.count(E::dock) && !pc_tiles.empty()) plan(E::dock);
							else if (dev.learned(Upgrade::tower) && !buildings.count(E::tower) && player.res.stone >= 150)
								ai_build(*builder, E::tower, int(center->x) + 3, int(center->y) + 3);
						}
					}
				}
			}
			// Keep jobs stable while a worker is walking. Never pull a builder
			// off an unfinished structure or interrupt a worker defending itself.
			std::sort(workers.begin(), workers.end());
			WorldView view(*this);
			const EntityType jobs[] = {EntityType::berries, EntityType::grass_tree1,
				EntityType::berries, EntityType::gold, EntityType::berries,
				EntityType::stone, EntityType::berries, EntityType::grass_tree1};
			// Tool Age costs only food. Once the first gear upgrade is covered,
			// put surplus miners on food until the age-up starts.
			const bool opening = match_mode == MatchMode::Offline && dev.age == 1 && !dev.seconds && dev.jobs.empty();
			const Resources gear_cost = dev.cost(true);
			const int gold_goal = opening ? gear_cost.gold : (dev.age >= 3 ? 900 : 240);
			const int stone_goal = opening ? gear_cost.stone : 200;
			unsigned slot = 0;
			for (IdPoolRef ref : workers) {
				EntityType job = jobs[slot++ % 8];
				Entity &worker = entities.at(ref);
				if (worker.delivering()) continue;
				Entity *target = entities.try_get(worker.target_ref);
				if (worker.is_attacking() && target && target->is_alive() && !is_resource(target->type)) continue;
				if ((job == EntityType::gold && player.res.gold >= gold_goal) ||
				    (job == EntityType::stone && player.res.stone >= stone_goal)) job = EntityType::berries;
				if (worker.is_attacking() && target && target->is_alive() && target->is_type(job)) continue;
				Entity *site = view.try_get_alive(worker.x, worker.y, job);
				if (job==EntityType::berries && (!site || std::hypot(site->x-worker.x,site->y-worker.y)>14)) {
					for (auto ht : {EntityType::dead_gazelle, EntityType::dead_elephant, EntityType::gazelle}) {
						auto *prey=view.try_get_alive(worker.x,worker.y,ht);
						if (prey && std::hypot(prey->x-worker.x,prey->y-worker.y)<14) { site=prey; break; }
					}
				}
				if (!site && worker.state == EntityState::alive)
					site = view.try_get_alive(worker.x, worker.y, job == EntityType::berries ? EntityType::grass_tree1 : EntityType::berries);
				if (site && worker.target_ref!=site->ref && worker.task_attack(*site)) dirty_entities.emplace(ref);
			}
			if (workers.size() >= (ai_level == 0 ? 5u : 4u) && !dev.seconds && dev.jobs.empty()) {
				if (dev.available(true)) {
					// Missing minerals or a destroyed storage pit must not block a legal age-up.
					const bool equipping = storage && research(pid, true, buildings.at(EntityType::storage_pit)->ref);
					if (!equipping && match_mode == MatchMode::Offline) research(pid, false, center->ref);
				} else if (!research(pid, false, center->ref)) {
					// Also research key economic & military PC upgrades when idle.
					const Upgrade priority[] = {
						Upgrade::wood, Upgrade::domestication, Upgrade::axeman, Upgrade::gold, Upgrade::stone,
						Upgrade::tool_working, Upgrade::inf_armor1, Upgrade::arch_armor1, Upgrade::tower, Upgrade::wheel,
						Upgrade::plow, Upgrade::improved_bow, Upgrade::short_sword, Upgrade::broad_sword, Upgrade::composite_bow,
						Upgrade::long_sword, Upgrade::heavy_cavalry, Upgrade::phalanx, Upgrade::nobility, Upgrade::bronze_shield
					};
					auto study = [&](Upgrade upg) {
						auto bit = buildings.find(lab_for(upg));
						return bit != buildings.end() && start_technology(*bit->second, upg);
					};
					if (profile) for (const auto &step : profile->research)
						if (step.age <= dev.age && study(step.tech)) break;
					if (dev.jobs.empty()) for (Upgrade upg : priority)
						if (study(upg)) break;
				}
			}
			// Reserve food for the next age once the economy and guard are established.
			bool saving = dev.available(false) && workers.size() >= 6 && soldiers.size() >= 2 &&
				player.res.food < dev.cost(false).food + 50;
			if (!saving && workers.size() < 8 + ai_level * 2 && train_queues[center->ref].units.empty()) {
				if (queue_unit(*center, EntityType::villager) && profile) ++queued;
			}

			// Fill the largest proportional shortage in this age's PC force,
			// including units already in production. Never mint a unit or a tier.
			bool ordered = false;
			if (profile && !saving && dev.age >= 2 && dev.age <= 4 && player.res.food > 150 && pop + queued < cap) {
				const pc_ai::Profile::Unit *best = nullptr;
				Entity *producer = nullptr;
				for (const auto &choice : profile->forces[dev.age - 1]) {
					const auto type = choice.type;
					const auto have = strength[unsigned(type)];
					if (have >= choice.weight || dev.age < unlock_age(type) || !dev.permits(type) ||
					    !civ_allows_unit(player.init.civilization(), type) || !player.res.can_afford(player.init.cost(type))) continue;
					auto found = buildings.find(producer_for(type));
					if (found == buildings.end() || found->second->is_constructing()) continue;
					const auto queue = train_queues.find(found->second->ref);
					if (queue != train_queues.end() && !queue->second.units.empty()) continue;
					if (!best || (have + 1) * best->weight < (strength[unsigned(best->type)] + 1) * choice.weight) {
						best = &choice;
						producer = found->second;
					}
				}
				if (best) ordered = queue_unit(*producer, best->type);
			}
			if (!ordered && !saving && barracks && workers.size() >= 6 && (dev.age >= 2 || soldiers.size()<2) && train_queues[barracks->ref].units.empty())
				queue_unit(*barracks, dev.age >= 3 && dev.permits(EntityType::swordsman) && civ_allows_unit(player.init.civilization(), EntityType::swordsman) && player.res.gold >= 30 ? EntityType::swordsman : EntityType::melee1);
			if (!ordered && !saving && dev.age>=2 && player.res.food>150 && pop+queued<cap) {
				const EntityType pool[] = {
					EntityType::swordsman, EntityType::chariot_archer, EntityType::horse_archer,
					EntityType::archer, EntityType::slinger, EntityType::war_elephant, EntityType::camel,
					dev.age>=3 ? EntityType::cavalry : EntityType::scout, EntityType::hoplite,
					EntityType::chariot, EntityType::catapult, EntityType::ballista,
					EntityType::warship, EntityType::transport_boat
				};
				unsigned pick_start = unsigned(strategy_ticks / DEFAULT_TICKS_PER_SECOND + pid) % (sizeof(pool) / sizeof(pool[0]));
				for (size_t k = 0; k < sizeof(pool) / sizeof(pool[0]); ++k) {
					EntityType type = pool[(pick_start + k) % (sizeof(pool) / sizeof(pool[0]))];
					if (dev.age < unlock_age(type) || !civ_allows_unit(player.init.civilization(), type)) continue;
					auto found=buildings.find(producer_for(type));
					if (found!=buildings.end() && !found->second->is_constructing() &&
					    train_queues[found->second->ref].units.empty() && queue_unit(*found->second,type)) break;
				}
			}
		}
		// Defend locally from the start. Scout unexplored ground, and raid/ferry when developed.
		unsigned travel = pc_tiles.empty() ? 0 :
			map_mode == 1 ? (100u - pc_random_maps[random_map % pc_random_map_count].land_pct) :
			pc_maps[map_index].water_percent;
		bool raid = cpu && dev.age >= 2 && soldiers.size() >= 4 - ai_level &&
			strategy_ticks >= ((ai_level == 0 ? 240 : ai_level == 1 ? 150 : 105) + travel) * DEFAULT_TICKS_PER_SECOND;
		Entity *scout_unit = nullptr;
		// Rebuild per player, after this player's possible construction orders.
		std::vector<Entity *> targets;
		for (IdPoolRef ref : soldiers) {
			Entity &soldier = entities.at(ref);
			if (soldier.state != EntityState::alive || soldier.is_garrisoned()) continue;
			Entity *enemy = nearest_enemy(soldier, raid ? -1.0f : 7.0f, &targets);
			if (enemy && soldier.task_attack(*enemy)) { dirty_entities.emplace(soldier.ref); continue; }
			if (cpu && dev.age >= 2 && !scout_unit && (soldier.type == EntityType::scout || !raid) &&
			    pid < player_fog.size() && t.w && t.h) {
				scout_unit = &soldier;
				int rx = int((strategy_ticks * 17u + pid * 53u) % t.w);
				int ry = int((strategy_ticks * 31u + pid * 97u) % t.h);
				if (player_fog[pid][size_t(ry) * t.w + rx] == 0 && WorldView(*this).walkable(rx, ry, is_boat(soldier.type), pid)) {
					if (soldier.task_move(float(rx), float(ry))) dirty_entities.emplace(soldier.ref);
				}
			}
		}
	}
	if (!second) return;
	// A configured starting age or reloaded position is not an advance.
	// Never break simultaneous completions by player ID.
	for (unsigned age = 3; age <= 4; ++age) {
		if (previous_high >= age) continue;
		unsigned first = 0;
		for (unsigned pid = first_player_idx; pid < players.size(); ++pid) {
			if (players[pid].development.age < age) continue;
			if (first) { first = 0; break; }
			first = pid;
		}
		if (!first) continue;
		auto &a = players[first].achievements;
		if (age == 3) a.bronze_first = true;
		else a.iron_first = true;
	}
	if (!scored_skirmish() || score_goal.mode == ScoreMode::time) refresh_scores();
}

bool WorldView::is_steroids() const {
	return w.cheat_steroids;
}

std::string World::apply_cheat(unsigned pid, const std::string &raw) {
	std::lock_guard<std::mutex> lock(m);
	if (match_mode == MatchMode::Online) return tr("Không thể dùng cheat khi chơi online");
	if (!scn.cheating) return tr("Trận này chưa bật mã cheat");
	if (pid < first_player_idx || pid >= players.size()) return tr("Lỗi người chơi");
	auto trim_lower = [](std::string in) {
		size_t a = 0, b = in.size();
		while (a < b && (unsigned char)in[a] <= ' ') ++a;
		while (b > a && (unsigned char)in[b - 1] <= ' ') --b;
		in = in.substr(a, b - a);
		for (char &ch : in) if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
		return in;
	};
	std::string code = trim_lower(raw);
	if (code.empty()) return tr("Hãy nhập hoặc chọn mã cheat");
	Player &player = players[pid];
	auto spawn_cheat_unit = [&](EntityType ut) -> Entity* {
		float cx = this->t.w * 0.5f, cy = this->t.h * 0.5f;
		for (const auto &kv : entities) {
			const Entity &e = kv.second;
			if (e.playerid == pid && e.is_alive()) {
				cx = e.x; cy = e.y;
				if (e.type == EntityType::town_center) break;
			}
		}
		WorldView view(*this);
		bool want_boat = is_boat(ut);
		for (int r = 2; r <= 10; ++r) {
			for (int dy = -r; dy <= r; ++dy) {
				for (int dx = -r; dx <= r; ++dx) {
					if (std::abs(dx) != r && std::abs(dy) != r) continue;
					int tx = int(std::round(cx)) + dx, ty = int(std::round(cy)) + dy;
					if (view.walkable(tx, ty, want_boat, pid)) {
						spawn_unit(ut, pid, float(tx), float(ty));
						return view.try_get_alive(float(tx), float(ty), ut);
					}
				}
			}
		}
		if (want_boat) {
			for (int ty = 2; ty < int(this->t.h) - 2; ++ty) {
				for (int tx = 2; tx < int(this->t.w) - 2; ++tx) {
					if (view.walkable(tx, ty, true, pid)) {
						spawn_unit(ut, pid, float(tx), float(ty));
						return view.try_get_alive(float(tx), float(ty), ut);
					}
				}
			}
		}
		return nullptr;
	};
	if (code == "pepperoni pizza") {
		player.res += Resources(0, 1000, 0, 0);
		resources_out.emplace(pid);
		return tr("Cheat OK: +1000 Thực");
	}
	if (code == "woodstock") {
		player.res += Resources(1000, 0, 0, 0);
		resources_out.emplace(pid);
		return tr("Cheat OK: +1000 Gỗ");
	}
	if (code == "coinage") {
		player.res += Resources(0, 0, 1000, 0);
		resources_out.emplace(pid);
		return tr("Cheat OK: +1000 Vàng");
	}
	if (code == "quarry") {
		player.res += Resources(0, 0, 0, 1000);
		resources_out.emplace(pid);
		return tr("Cheat OK: +1000 Đá");
	}
	if (code == "all res" || code == "ninjaclub" || code == "robin hood") {
		player.res += Resources(10000, 10000, 10000, 10000);
		resources_out.emplace(pid);
		return tr("Cheat OK: +10.000 Gỗ/Thực/Vàng/Đá");
	}
	if (code == "reveal map") {
		if (player_fog.size() != players.size())
			player_fog.assign(players.size(), std::vector<uint8_t>(size_t(t.w) * t.h, scn.explored ? 2 : 0));
		if (pid < player_fog.size())
			for (auto &v : player_fog[pid]) if (v == 0) v = 1;
		return tr("Cheat OK: Đã mở toàn bản đồ");
	}
	if (code == "no fog") {
		if (pid < 32) nofog_mask ^= (1u << pid);
		if (player_fog.size() != players.size())
			player_fog.assign(players.size(), std::vector<uint8_t>(size_t(t.w) * t.h, scn.explored ? 2 : 0));
		if (pid < player_fog.size() && (nofog_mask & (1u << pid)))
			for (auto &v : player_fog[pid]) if (v <= 1) v = 2;
		return (nofog_mask & (1u << pid)) ? tr("Cheat OK: Đã bật No Fog (xóa sương mù)") : tr("Cheat OK: Đã tắt No Fog");
	}
	if (code == "steroids") {
		cheat_steroids = !cheat_steroids;
		return cheat_steroids ? tr("Cheat OK: Bật Steroids (xây/luyện/nâng 1 nhịp)") : tr("Cheat OK: Đã tắt Steroids");
	}
	if (code == "hoyohoyo") {
		unsigned count = 0;
		for (auto &kv : entities) {
			Entity &e = kv.second;
			if (e.playerid == pid && e.is_alive() && e.type == EntityType::priest) {
				e.stats.maxhp = e.stats.hp = classic_cheats::hoyohoyo_hp;
				e.bonus_speed = classic_cheats::hoyohoyo_speed - entity_info.at((unsigned)e.type).speed;
				dirty_entities.emplace(e.ref);
				++count;
			}
		}
		return count ? tr("Cheat OK: Phù thủy 600 HP, tốc độ 6") : tr("Chưa có Phù thủy để tăng lực");
	}
	if (code == "dark rain") {
		unsigned count = 0;
		for (auto &kv : entities) {
			Entity &e = kv.second;
			if (e.playerid == pid && e.is_alive() && (e.type == EntityType::archer || e.type == EntityType::chariot_archer)) {
				e.stats.maxhp += 300;
				e.stats.hp = e.stats.maxhp;
				e.stats.attack += 5;
				dirty_entities.emplace(e.ref);
				++count;
			}
		}
		return count ? tr("Cheat OK: Cung thủ biến thành siêu xạ thủ!") : tr("Chưa có Cung thủ để nâng cấp");
	}
	if (code == "full tech" || code == "all tech" || code == "age4") {
		player.development.age = 4;
		if (code != "age4") {
			for (unsigned i = 0; i < unsigned(Upgrade::count); ++i)
				if (is_upgrade(Upgrade(i))) player.development.completed.set(Upgrade(i));
			for (auto &kv : entities) {
				Entity &e = kv.second;
				if (e.playerid == pid && e.is_alive()) {
					e.apply_upgrades(player.development.completed);
					dirty_entities.emplace(e.ref);
				}
			}
			push_hud_sync();
			return tr("Cheat OK: Đời IV + mở toàn bộ công nghệ thần!");
		}
		push_hud_sync();
		return tr("Cheat OK: Đã lên Đời IV!");
	}
	if (code == "bigdaddy" || code == "big daddy")
		return spawn_cheat_unit(EntityType::bigdaddy) ? tr("Cheat OK: Đã gọi Big Daddy!") : tr("Không đủ chỗ trống gần nhà");
	if (code == "big momma" || code == "bigmomma")
		return spawn_cheat_unit(EntityType::big_momma) ? tr("Cheat OK: Đã gọi Big Momma!") : tr("Không đủ chỗ trống gần nhà");
	if (code == "photon man")
		return spawn_cheat_unit(EntityType::photon_man) ? tr("Cheat OK: Đã gọi Photon Man!") : tr("Không đủ chỗ trống gần nhà");
	if (code == "e=mc2 trooper" || code == "emc2")
		return spawn_cheat_unit(EntityType::emc2) ? tr("Cheat OK: Đã gọi E=MC2 Trooper!") : tr("Không đủ chỗ trống gần nhà");
	if (code == "pow")
		return spawn_cheat_unit(EntityType::pow) ? tr("Cheat OK: Đã gọi Baby POW!") : tr("Không đủ chỗ trống gần nhà");
	if (code == "medusa")
		return spawn_cheat_unit(EntityType::medusa) ? tr("Cheat OK: Đã gọi Medusa!") : tr("Không đủ chỗ trống gần nhà");
	if (code == "stormbilly")
		return spawn_cheat_unit(EntityType::stormbilly) ? tr("Cheat OK: Đã gọi Robot Stormbilly!") : tr("Không đủ chỗ trống gần nhà");
	if (code == "convert this!" || code == "convert this") {
		if (Entity *pr = spawn_cheat_unit(EntityType::priest)) {
			pr->stats.maxhp = pr->stats.hp = 200;
			pr->bonus_speed = 0.8f;
			pr->bonus_range = 4;
			dirty_entities.emplace(pr->ref);
			return tr("Cheat OK: Đã gọi Saint Francis (Phù thủy sét)!");
		}
		return tr("Không đủ chỗ trống gần nhà");
	}
	if (code == "king arthur") {
		unsigned n = 0;
		for (auto &kv : entities) {
			Entity &e = kv.second;
			if (e.is_alive() && e.type == EntityType::bird1 && n < 4) {
				players[e.playerid].lost_entity(e.ref, false);
				e.playerid = pid;
				e.type = EntityType::horse_archer;
				e.civ_tag = player.init.civilization();
				e.stats.maxhp = e.stats.hp = 400;
				e.stats.attack = e.stats.attack_bld = 45;
				e.bonus_speed = 1.4f;
				players[pid].new_entity(e);
				dirty_entities.emplace(e.ref);
				++n;
			}
		}
		if (!n) {
			for (int k = 0; k < 2; ++k) {
				if (Entity *u = spawn_cheat_unit(EntityType::horse_archer)) {
					u->stats.maxhp = u->stats.hp = 400;
					u->stats.attack = u->stats.attack_bld = 45;
					u->bonus_speed = 1.4f;
					dirty_entities.emplace(u->ref);
					++n;
				}
			}
		}
		return n ? tr("Cheat OK: King Arthur (Kỵ sĩ Rồng)!") : tr("Không gọi được King Arthur");
	}
	if (code == "flying dutchman" || code == "flyingdutchman") {
		unsigned n = 0;
		for (auto &kv : entities) {
			Entity &e = kv.second;
			if (e.playerid == pid && e.is_alive() && (e.type == EntityType::warship || e.type == EntityType::fire_galley)) {
				e.stats.maxhp += 500;
				e.stats.hp = e.stats.maxhp;
				e.stats.attack += 80;
				e.stats.attack_bld += 80;
				e.bonus_speed = std::max(e.bonus_speed, 1.5f);
				dirty_entities.emplace(e.ref);
				++n;
			}
		}
		if (!n) {
			if (Entity *s = spawn_cheat_unit(EntityType::warship)) {
				s->stats.maxhp += 500;
				s->stats.hp = s->stats.maxhp;
				s->stats.attack += 80;
				s->stats.attack_bld += 80;
				s->bonus_speed = 1.5f;
				dirty_entities.emplace(s->ref);
				++n;
			}
		}
		return n ? tr("Cheat OK: Chiến thuyền ma Flying Dutchman!") : tr("Chưa có vùng nước cho Flying Dutchman");
	}
	if (code == "icbm") {
		unsigned n = 0;
		for (auto &kv : entities) {
			Entity &e = kv.second;
			if (e.playerid == pid && e.is_alive() && e.type == EntityType::ballista) {
				e.bonus_range = classic_cheats::icbm_range;
				dirty_entities.emplace(e.ref);
				++n;
			}
		}
		return n ? tr("Cheat OK: Pháo bẹt ICBM, tầm bắn 100") : tr("Chưa có Pháo bẹt (Ballista) để nâng ICBM");
	}
	if (code == "jack be nimble")
		return tr("Jack Be Nimble chỉ đổi hình đạn; hiệu ứng này chưa có trên iOS");
	if (code == "big bertha") {
		unsigned n = 0;
		for (auto &kv : entities) {
			Entity &e = kv.second;
			if (e.playerid == pid && e.is_alive() && e.type == EntityType::catapult) {
				e.bonus_range = classic_cheats::big_bertha_range;
				const auto injury = e.stats.maxhp - std::min(e.stats.maxhp, e.stats.hp);
				e.stats.maxhp = classic_cheats::big_bertha_hp;
				e.stats.hp = e.stats.maxhp - std::min(e.stats.maxhp - 1, injury);
				e.stats.attack = e.stats.attack_bld = classic_cheats::big_bertha_attack;
				dirty_entities.emplace(e.ref);
				++n;
			}
		}
		return n ? tr("Cheat OK: Big Bertha, tầm bắn 16, vùng nổ 10") : tr("Chưa có Cẩu đá để cường hóa");
	}
	if (code == "upsidflintmobile") {
		unsigned n = 0;
		for (auto &kv : entities) {
			Entity &e = kv.second;
			if (e.playerid == pid && e.is_alive() && (e.type == EntityType::chariot || e.type == EntityType::chariot_archer)) {
				e.bonus_speed = std::max(e.bonus_speed, 2.0f);
				dirty_entities.emplace(e.ref);
				++n;
			}
		}
		return n ? tr("Cheat OK: Ngựa R / Cung R chạy siêu tốc!") : tr("Chưa có Ngựa R / Cung R");
	}
	if (code == "black rider") {
		unsigned n = 0;
		for (auto &kv : entities) {
			Entity &e = kv.second;
			if (e.playerid == pid && e.is_alive() && e.type == EntityType::horse_archer) {
				e.stats.maxhp += 200;
				e.stats.hp = e.stats.maxhp;
				e.stats.attack += 30;
				dirty_entities.emplace(e.ref);
				++n;
			}
		}
		return n ? tr("Cheat OK: Kỵ xạ thủ Black Rider!") : tr("Chưa có Cung ngựa (Horse Archer)");
	}
	if (code == "grantlinkspence") {
		unsigned n = 0;
		for (auto &kv : entities) {
			Entity &e = kv.second;
			if (e.is_alive() && is_live_animal(e.type)) {
				e.stats.maxhp += 200;
				e.stats.hp = e.stats.maxhp;
				e.stats.attack += 150;
				dirty_entities.emplace(e.ref);
				++n;
			}
		}
		return n ? tr("Cheat OK: Quái thú Grantlinkspence!") : tr("Không tìm thấy thú hoang");
	}
	if (code == "gaia") {
		unsigned n = 0;
		for (auto &kv : entities) {
			Entity &e = kv.second;
			if (e.is_alive() && is_live_animal(e.type) && e.playerid == Player::gaia) {
				players[e.playerid].lost_entity(e.ref, false);
				e.playerid = pid;
				players[pid].new_entity(e);
				dirty_entities.emplace(e.ref);
				++n;
			}
		}
		return n ? tr("Cheat OK: Thu phục toàn bộ thú hoang!") : tr("Không còn thú hoang Gaia");
	}
	if ((code.size() == 5 || (code.size() == 6 && code[4] == ' ')) && code.compare(0, 4, "kill") == 0) {
		char last = code.back();
		if (last >= '1' && last <= '9') {
			unsigned target_pid = unsigned(last - '0');
			if (target_pid < players.size() && target_pid != pid) {
				for (auto &kv : entities) {
					Entity &e = kv.second;
					if (e.is_alive() && e.playerid == target_pid) {
						e.die();
						died_entities.emplace(e.ref);
						dirty_entities.emplace(e.ref);
					}
				}
				return std::string(tr("Cheat OK: Tiêu diệt Người chơi #")) + last;
			}
		}
	}
	if (code == "diediedie") {
		const WorldView view(*this);
		for (auto &kv : entities) {
			Entity &e = kv.second;
			if (!e.is_alive() || e.playerid < first_player_idx || e.playerid == pid) continue;
			if (view.is_allied(pid, e.playerid)) continue;
			e.die();
			died_entities.emplace(e.ref);
			dirty_entities.emplace(e.ref);
		}
		return tr("Cheat OK: Tiêu diệt toàn bộ đối thủ!");
	}
	if (code == "home run") {
		unsigned tm = player.init.team ? player.init.team : pid;
		stop(tm);
		return tr("Cheat OK: Chiến thắng tức thì!");
	}
	if (code == "resign" || code == "hari kari") {
		for (auto &kv : entities) {
			Entity &e = kv.second;
			if (e.is_alive() && e.playerid == pid) {
				e.die();
				died_entities.emplace(e.ref);
				dirty_entities.emplace(e.ref);
			}
		}
		return tr("Cheat OK: Đã tự đầu hàng!");
	}
	return tr("Không hiểu mã cheat (thử: pepperoni pizza, bigdaddy, full tech...)");
}

} // namespace aoe
