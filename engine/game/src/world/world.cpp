#include "classic_cheats.hpp"
#include "pc_campaign_heroes.hpp"
#include "../localization.hpp"
#include "../server.hpp"
#include "repair.hpp"
#ifdef BB_IOS
#include "bb_diagnostics.hpp"
#endif
#include "pc_random_maps.hpp"
#include "techtree.hpp"
#include "campaign_goals.hpp"
#include "campaign_identity.hpp"
#include "pc_clock.hpp"

#include "../legacy/legacy.hpp"

#include <array>
#include <climits>
#include <cfloat>
#include <chrono>
#include <random>
#include <algorithm>

#include <tracy/Tracy.hpp>

namespace aoe {

Entity &WorldView::at(IdPoolRef r) {
	return w.entities.at(r);
}

Entity *WorldView::try_get(IdPoolRef r) {
	return w.entities.try_get(r);
}

Entity *WorldView::try_get_alive(float x, float y, EntityType t) {
	Entity *closest = nullptr;
	double d = DBL_MAX;

	// special case for trees
	if (is_tree(t)) {
		for (auto it = w.entities.begin(); it != w.entities.end(); ++it) {
			Entity &e = it->second;
			if (e.is_alive() && is_tree(e.type)) {
				double dx = e.x - x, dy = e.y - y;
				double d2 = sqrt(dx * dx + dy * dy);

				if (d2 < d && reachable(x,y,e)) {
					d = d2;
					closest = &e;
				}
			}
		}

		return closest;
	}

	// find exact match
	for (auto it = w.entities.begin(); it != w.entities.end(); ++it) {
		Entity &e = it->second;

		if (e.is_alive() && e.type == t) {
			double dx = e.x - x, dy = e.y - y;
			double d2 = sqrt(dx * dx + dy * dy);

			if (d2 < d && reachable(x,y,e)) {
				d = d2;
				closest = &e;
			}
		}
	}

	return closest;
}

bool WorldView::inside(float x,float y) const {
	return x>=1 && y>=1 && x<w.t.w-1 && y<w.t.h-1;
}

Entity *WorldView::nearest_prey(float x, float y, unsigned pid, float radius) {
	Entity *best = nullptr;
	float limit = radius * radius;
	for (auto &kv : w.entities) {
		auto &a = kv.second;
		if (!a.is_alive() || !is_huntable(a.type)) continue;
		float dx=a.x-x, dy=a.y-y, d=dx*dx+dy*dy;
		if (d > limit || (best && d == limit && !is_carcass(a.type))) continue;
		if (!w.scn.full_light && (!w.scn.explored || w.scn.fog_of_war) && pid < w.player_fog.size()) {
			const auto &fog = w.player_fog[pid];
			auto pos = size_t(a.y)*w.t.w + size_t(a.x);
			if (pos >= fog.size() || fog[pos]!=2) continue;
		}
		if (reachable(x,y,a)) { limit=d; best=&a; }
	}
	return best;
}

World::World(MatchMode mode)
	: match_mode(mode), m(), m_events(), t(), entities(), dirty_entities(), spawned_entities()
	, particles(), spawned_particles()
	, players(), player_achievements(), events_in(), events_out(), views()
	, resources_out(), s(nullptr), gameover(false), scn(), logic_gamespeed((unsigned)(1.0 / World::gamespeed_step)), running(false) {}

void World::load_sp_players() {
	this->scn.players.clear();

	for (unsigned i = 0; i < sp_player_count; ++i)
		scn.players.emplace_back(sp_players.at(i));
}

void World::load_scn(const ScenarioSettings &scn) {
	ZoneScoped;

	// filter bogus settings
	this->scn.width = std::clamp(scn.width, Terrain::min_size, Terrain::max_size);
	this->scn.height = std::clamp(scn.height, Terrain::min_size, Terrain::max_size);
	this->scn.popcap = std::clamp(scn.popcap, min_popcap, max_popcap);
	this->scn.age = scn.age;
	this->scn.seed = scn.seed;
	this->scn.villagers = scn.villagers;

	this->scn.res = scn.res;
	this->scn.res.clamp();

	this->scn.fixed_start = scn.fixed_start;
	this->scn.explored = scn.explored;
	this->scn.fog_of_war = scn.fog_of_war;
	this->scn.full_light = scn.full_light;
	this->scn.all_technologies = scn.all_technologies;
	this->scn.cheating = match_mode == MatchMode::Offline && scn.cheating;
	this->scn.square = scn.square;
	this->scn.wrap = scn.wrap;
	this->scn.type = scn.type;
	cheat_steroids = false;
	nofog_mask = 0;

	t.resize(this->scn.width, this->scn.height, this->scn.seed, this->scn.players.size(), this->scn.wrap, this->scn.type);
}

void World::create_terrain() {
	land_regions.clear();
	ZoneScoped;
	this->t.resize(scn.width, scn.height, scn.seed, scn.players.size(), scn.wrap, scn.type);
	gate_owners.assign(size_t(t.w) * t.h, 0);
	campaign_loaded = false;
	campaign_briefing.clear();
	if (map_mode == 1 && t.random_map_pc(random_map, (unsigned)std::max(2, int(scn.players.size()) - int(first_player_idx)), pc_tiles)) {
		printf("[map] PC random map %u (%s) %u x %u\n", random_map, pc_random_maps[random_map].title, t.w, t.h);
	} else if (map_mode == 2) {
		campaign_loaded = t.campaign_scenario(game_root, map_index, pc_tiles, campaign_data,
		                                      match_mode == MatchMode::Offline);
		campaign_briefing = campaign_data.instructions;
		if (!campaign_loaded) t.generate();
		else printf("[map] PC campaign scenario %u x %u (%zu objects)\n", t.w, t.h, campaign_data.objects.size());
	} else if (!t.campaign_map(game_root, map_index, pc_tiles)) t.generate();
	else printf("[map] PC campaign terrain %u x %u\n", t.w,t.h);
}

NetTerrainMod World::fetch_terrain(int x, int y, unsigned &w, unsigned &h) {
	ZoneScoped;
	assert(x >= 0 && y >= 0);

	NetTerrainMod tm;
	t.fetch(tm.tiles, tm.hmap, x, y, w, h);

	tm.x = x; tm.y = y; tm.w = w; tm.h = h;

	return tm;
}

void World::set_gate(int x, int y, unsigned pid) {
	if (!t.w || !t.h || x < 0 || y < 0 || x >= int(t.w) || y >= int(t.h)) return;
	if (gate_owners.size() != size_t(t.w) * t.h) gate_owners.assign(size_t(t.w) * t.h, 0);
	gate_owners[size_t(y) * t.w + x] = pid;
}

bool WorldView::try_convert(Entity &e, Entity &aggressor) {
	if (aggressor.target_ref != e.ref || !aggressor.can_convert(e, is_allied(aggressor.playerid, e.playerid)) ||
	    !aggressor.in_range(e)) return false;

	// Deterministic approximation: three chants for ordinary units, with
	// resistance from the PC manuals. Progress belongs to this priest/order.
	unsigned need = 3;
	if (is_boat(e.type) || e.type == EntityType::chariot || e.type == EntityType::chariot_archer) need *= 2;
	if (!e.is_building() && e.civ_tag == "Macedonian") need *= 4;
	if (aggressor.has(Upgrade::astrology)) need = (need * 10 + 6) / 13;
	if (++aggressor.convert_progress < need) return false;
	aggressor.convert_progress = 0;
	aggressor.work_credit = 1000 * DEFAULT_TICKS_PER_SECOND;

	// Cancel the previous owner's orders. Passengers keep their own allegiance.
	const unsigned previous = e.playerid;
	w.players.at(previous).lost_entity(e.ref, false);
	if (e.is_building()) w.train_queues.erase(e.ref);
	else e.task_cancel(true);
	e.unload_pending = false;
	e.convert_progress = 0;
	const unsigned player = aggressor.playerid;
	e.playerid = player;
	if (e.is_building()) w.prune_research(previous);
	e.civ_tag = w.players.at(player).init.civilization();
	w.players.at(player).new_entity(e);
	++w.players.at(player).achievements.conversions;

	return true;
}

bool WorldView::board_unit(Entity &unit, Entity &ship) {
	unsigned cap = ship.has(Upgrade::heavy_transport) ? 10u : 5u;
	if (ship.type != EntityType::transport_boat || ship.passengers.size() >= cap || !unit.can_board(ship))
		return false;
	unit.state = EntityState::garrisoned;
	unit.target_ref = invalid_ref;
	unit.drop = invalid_ref;
	unit.autotask = false;
	unit.boarded_in = ship.ref;
	ship.passengers.push_back(unit.ref);
	w.dirty_entities.emplace(unit.ref);
	w.dirty_entities.emplace(ship.ref);
	return true;
}

static int sight_radius(const Entity &e) {
	int r = 4;
	if (const auto *hero = campaign::hero(e.type)) {
		r = int(hero->sight);
		if (!r) return 0;
	}
	else if (e.is_building()) {
		r = e.is_constructing() ? 3 :
			e.type == EntityType::town_center ? 7 :
			e.type == EntityType::tower ? (8 + (e.civ_tag == "Choson" ? 2 : 0)) : 5;
	} else {
		switch (e.type) {
		case EntityType::ballista: r = 9; break;
		case EntityType::catapult_trireme: case EntityType::juggernaught:
			r = (e.type == EntityType::juggernaught ? 13 : 12) + (e.has(Upgrade::engineering) ? 2 : 0);
			break;
		case EntityType::scout: case EntityType::horse_archer: case EntityType::chariot: case EntityType::chariot_archer: r = 7; break;
		case EntityType::slinger: r = 4 + int(e.has(Upgrade::stone)) + int(e.has(Upgrade::siege_craft)); break;
		case EntityType::warship: case EntityType::fire_galley: r = 7; break;
		case EntityType::fishing_boat: case EntityType::transport_boat: case EntityType::trade_boat: r = 6; break;
		case EntityType::archer: case EntityType::cavalry: case EntityType::camel:
		case EntityType::swordsman: case EntityType::elephant_archer: r = 5; break;
		case EntityType::bigdaddy: case EntityType::big_momma: case EntityType::photon_man:
		case EntityType::emc2: case EntityType::pow: case EntityType::medusa:
		case EntityType::stormbilly: r = 9; break;
		default: r = 4; break;
		}
	}
	// DAT bonus excludes naval combat class 22.
	if (e.civ_tag == "Macedonian" && !e.is_building() && !is_catapult_ship(e.type)) r += 2;
	return r;
}

std::optional<CampaignStance> WorldView::campaign_stance(unsigned from, unsigned to) const {
	if (!w.uses_campaign_stances() || !from || !to || from == to || from > 8 || to > 8 ||
	    from >= w.players.size() || to >= w.players.size()) return std::nullopt;
	return CampaignStance(w.campaign_data.players[from - 1].diplomacy[to - 1]);
}

// Original manual, Diplomacy: Neutral protects civilians, not nearby
// military or buildings. Scouts do not initiate attacks against enemies.
bool WorldView::campaign_auto_target(const Entity &unit, const Entity &target) const {
	const auto rel = campaign_stance(unit.playerid, target.playerid);
	if (!rel) return true;
	if (*rel == CampaignStance::ally) return false;
	if (*rel == CampaignStance::enemy) return unit.type != EntityType::scout;
	return (target.is_building() || is_soldier(target.type)) &&
	       std::hypot(unit.x - target.x, unit.y - target.y) <= sight_radius(unit);
}

bool WorldView::is_allied(unsigned pid_a, unsigned pid_b) const {
	if (const auto rel = campaign_stance(pid_a, pid_b)) return *rel == CampaignStance::ally;
	if (pid_a == pid_b) return true;
	if (pid_a >= w.players.size() || pid_b >= w.players.size()) return false;
	unsigned ta = w.players[pid_a].init.team, tb = w.players[pid_b].init.team;
	return ta != 0 && ta == tb;
}

const Development *WorldView::player_dev(unsigned pid) const {
	return pid < w.players.size() ? &w.players[pid].development : nullptr;
}

// The Trade lesson and the PC manual (Trading, pp. 33–34) describe a
// paid exchange at a foreign dock, then a deposit at one of our own.
// target_ref is the current destination; drop remembers the selected
// foreign dock on the homeward leg. A legacy drop alone is never payment.
bool WorldView::trade_tick(Entity &ship) {
	auto stop = [&]() {
		ship.target_ref = ship.drop = invalid_ref;
		ship.route.clear();
		return ship.try_state(EntityState::alive);
	};
	auto sail = [&](Entity &dock) {
		ship.target_ref = dock.ref;
		ship.target_x = dock.x;
		ship.target_y = dock.y;
		ship.route.clear();
		ship.try_state(EntityState::attack_follow);
		return true;
	};
	auto home = [&]() -> Entity * {
		Entity *best = nullptr;
		float nearest = FLT_MAX;
		for (auto &kv : w.entities) {
			Entity &d = kv.second;
			if (d.playerid != ship.playerid || !ship.can_trade(d)) continue;
			const float dist = std::hypot(d.x - ship.x, d.y - ship.y);
			if (dist < nearest && can_dock(ship, d)) { nearest = dist; best = &d; }
		}
		return best;
	};

	Entity *dock = try_get(ship.target_ref);
	const bool laden = ship.cargo.gold > 0;
	if (!dock || !ship.can_trade(*dock) || (dock->playerid == ship.playerid) != laden) {
		// A destroyed/converted home dock cannot receive gold. Keep the
		// already-paid cargo even if the player must later build another.
		if (laden) {
			if (auto *next = home()) return sail(*next);
		}
		return stop();
	}
	if (!ship.in_range(*dock)) {
		ship.try_state(EntityState::attack_follow);
		ship.target_x = dock->x;
		ship.target_y = dock->y;
		return ship.move(*this, dock);
	}

	auto &owner = w.players.at(ship.playerid);
	if (laden) {
		// Not mining: neither Coinage nor worker yield bonuses apply.
		const int before = owner.res.gold;
		owner.res.gold = std::min(owner.res.gold, max_resource_value - ship.cargo.gold) + ship.cargo.gold;
		owner.achievements.gold += std::max(0, owner.res.gold - before);
		w.resources_out.emplace(ship.playerid);
		ship.cargo = {};
		auto *next = try_get(ship.drop);
		ship.drop = invalid_ref;
		if (next && ship.can_trade(*next) && next->playerid != ship.playerid) return sail(*next);
		return stop();
	}

	const auto price = ship.trade_status().price();
	if (!owner.res.can_afford(price)) return ship.try_state(EntityState::alive); // wait at the foreign dock
	auto *next = home();
	if (!next) return stop(); // no reachable deposit site, no charge
	owner.res -= price;
	w.resources_out.emplace(ship.playerid);
	// Keep this port's base rates pending a verified PC distance curve.
	// Rise of Rome: Palmyrans earn double per trip, not a worker bonus.
	const int base = ship.has(Upgrade::merchant_ship) ? 32 : 24;
	ship.cargo.gold = base * (owner.init.civilization() == "Palmyran" ? 2 : 1);
	ship.drop = dock->ref;
	return sail(*next);
}

const std::string &WorldView::civ_name(unsigned player) const {
	static const std::string empty;
	return player < w.players.size() ? w.players[player].init.civilization() : empty;
}

void WorldView::building_done(Entity &bld) {
	w.dirty_entities.emplace(bld.ref);
	if (bld.type == EntityType::temple) ++w.players.at(bld.playerid).achievements.temples;
	if (bld.type == EntityType::gate) w.set_gate(int(std::round(bld.x)), int(std::round(bld.y)), bld.playerid);
}

Entity *WorldView::drop_site(const Entity &worker) {
	Entity *nearest = nullptr;
	float best = FLT_MAX;
	bool food_only = worker.cargo.food && !worker.cargo.wood && !worker.cargo.stone && !worker.cargo.gold;
	for (auto &kv : w.entities) {
		Entity &b = kv.second;
		if (b.playerid != worker.playerid || !b.is_alive() || b.is_constructing()) continue;
		bool accepts = worker.type==EntityType::fishing_boat ? b.type==EntityType::dock : b.type == EntityType::town_center ||
			(food_only && worker.type!=EntityType::hunter && b.type == EntityType::granary) ||
			((!worker.cargo.food || worker.type==EntityType::hunter) && b.type == EntityType::storage_pit);
		if (!accepts) continue;
		float dx=b.x-worker.x, dy=b.y-worker.y;
		float dist=dx*dx+dy*dy;
		if (dist < best && (is_boat(worker.type) ? can_dock(worker,b) : reachable(worker.x,worker.y,b))) { nearest=&b; best=dist; }
	}
	return nearest;
}

void WorldView::collect(unsigned player, const Resources &res) {
	Player &p = w.players.at(player);
	const int before = p.res.gold;
	p.res += res;
	// Accumulate fractional civilization bonuses across deliveries.
	const auto &civ = p.init.civilization();
	auto bonus = [&](int amount, int &credit, int &stock, bool specialty) {
		credit += amount * (specialty || civ == "Palmyran" ? 4 : 0);
		stock += credit / 20;
		credit %= 20;
	};
	bonus(res.wood, p.yield_credit.wood, p.res.wood, civ == "Phoenician");
	bonus(res.food, p.yield_credit.food, p.res.food, false);
	bonus(res.gold, p.yield_credit.gold, p.res.gold, civ == "Egyptian");
	bonus(res.stone, p.yield_credit.stone, p.res.stone, civ == "Babylonian");
	p.res.clamp();
	p.achievements.gold += std::max(0, p.res.gold - before);
	w.resources_out.emplace(player);
}

// Use the closest shore on sinking, not the artifact's old boarding
// tile. For normal orders, limit searches to the boat's current coast.
static bool find_landing(WorldView &wv, int ox, int oy, int radius, int &lx, int &ly) {
	auto land = [&](int dx, int dy) {
		if (!wv.walkable(ox + dx, oy + dy, false)) return false;
		lx = ox + dx;
		ly = oy + dy;
		return true;
	};
	if (land(0, 0)) return true;
	for (int r = 1; r <= radius; ++r) {
		for (int dx = -r; dx <= r; ++dx) if (land(dx, -r)) return true;
		for (int dy = 1 - r; dy < r; ++dy)
			if (land(-r, dy) || land(r, dy)) return true;
		for (int dx = -r; dx <= r; ++dx) if (land(dx, r)) return true;
	}
	return false;
}

static void place_passenger(Entity &u, int x, int y) {
	u.x = float(x);
	u.y = float(y);
	u.state = EntityState::alive;
	u.boarded_in = invalid_ref;
	u.target_ref = invalid_ref;
}

void World::unload_transport(Entity &ship) {
	WorldView wv(*this);
	const int x = int(std::round(ship.x)), y = int(std::round(ship.y));
	const int cx = int(std::round(ship.unload_x)), cy = int(std::round(ship.unload_y));
	int lx = cx, ly = cy;
	ship.unload_pending = false;
	// A blocked route or stale order cannot unload on a distant shore.
	if (std::hypot(ship.target_x - ship.x, ship.target_y - ship.y) > 1.8f) return;
	if ((!wv.walkable(cx, cy, false) || std::max(std::abs(cx - x), std::abs(cy - y)) > 6) &&
	    !find_landing(wv, x, y, 6, lx, ly)) return;
	for (IdPoolRef ref : ship.passengers) {
		Entity *u = entities.try_get(ref);
		if (!u || !u->is_alive() || u->boarded_in != ship.ref) continue;
		place_passenger(*u, lx, ly);
		dirty_entities.emplace(ref);
	}
	ship.passengers.clear();
}

void World::separate_units() {
	if (!t.w || !t.h) return;
	const int cell = 2;
	const int cols = (int(t.w) + cell - 1) / cell;
	const int rows = (int(t.h) + cell - 1) / cell;
	std::vector<int> head(size_t(cols) * rows, -1);
	struct Node { Entity *e; int next; };
	std::vector<Node> nodes;
	nodes.reserve(128);
	for (auto &kv : entities) {
		Entity &e = kv.second;
		if (!e.is_alive() || e.is_garrisoned() || e.is_building() || is_resource(e.type) ||
		    is_objective(e.type) || e.type == EntityType::bird1 || is_boat(e.type))
			continue;
		int cx = std::clamp(int(e.x) / cell, 0, cols - 1);
		int cy = std::clamp(int(e.y) / cell, 0, rows - 1);
		size_t b = size_t(cy) * cols + cx;
		nodes.push_back({&e, head[b]});
		head[b] = int(nodes.size()) - 1;
	}
	WorldView wv(*this);
	for (int i = 0; i < int(nodes.size()); ++i) {
		Entity &a = *nodes[i].e;
		int cx = std::clamp(int(a.x) / cell, 0, cols - 1);
		int cy = std::clamp(int(a.y) / cell, 0, rows - 1);
		for (int dy = -1; dy <= 1; ++dy) {
			int ny = cy + dy;
			if (ny < 0 || ny >= rows) continue;
			for (int dx = -1; dx <= 1; ++dx) {
				int nx = cx + dx;
				if (nx < 0 || nx >= cols) continue;
				for (int j = head[size_t(ny) * cols + nx]; j >= 0; j = nodes[j].next) {
					if (j <= i) continue;
					Entity &b = *nodes[j].e;
					float rx = a.x - b.x, ry = a.y - b.y;
					float d2 = rx * rx + ry * ry;
					if (d2 >= 0.30f) continue; // radius ~0.55 tile
					float d = std::sqrt(d2);
					float ux = d > 0.001f ? rx / d : ((i & 1) ? 0.7f : -0.7f);
					float uy = d > 0.001f ? ry / d : ((i & 2) ? 0.7f : -0.7f);
					float push = 0.03f;
					auto nudge = [&](Entity &u, float sx, float sy) {
						if (u.is_garrisoned() || u.state == EntityState::attack) return;
						// Never knock moving/working villagers off routes or resource spots.
						if (is_worker(u.type) && u.state != EntityState::alive) return;
						float tx = u.x + sx, ty = u.y + sy;
						if (wv.walkable(int(std::round(tx)), int(std::round(ty)), is_boat(u.type), u.playerid)) {
							u.x = tx;
							u.y = ty;
							dirty_entities.emplace(u.ref);
						}
					};
					nudge(a, ux * push, uy * push);
					nudge(b, -ux * push, -uy * push);
				}
			}
		}
	}
}

void World::tick_entities() {
	ZoneScoped;

	WorldView wv(*this);
	died_entities.clear();
	killed_entities.clear();
	// Credit only the transition from alive to dead caused by this attack.
	// Conversion, hiding, deletion, resource exhaustion and decay are not kills.
	auto credit = [&](unsigned attacker, const Entity &victim, bool complete) {
		if (victim.is_building()) players[attacker].killed_building();
		else players[attacker].killed_unit();
		if (!campaign_kills.map) return;
		const auto leader = campaign_entity_ids.find(2722);
		campaign_kills.record(attacker, victim, complete,
		                      leader != campaign_entity_ids.end() && leader->second == victim.ref);
	};

	// Only reused during this pass, before any dead entities are erased.
	std::vector<Entity *> targets;
	for (auto &kv : entities) {
		Entity &ent = kv.second;

		if (ent.type==EntityType::tower && ent.state==EntityState::alive) {
			if (ent.cooldown) { --ent.cooldown; continue; }
			Entity *enemy=nearest_enemy(ent, float(ent.attack_range()), &targets);
			unsigned cd = enemy ? pc::tower.reload_ms*DEFAULT_TICKS_PER_SECOND/1000 : DEFAULT_TICKS_PER_SECOND/2;
			if (enemy && (ent.civ_tag == "Roman" || ent.has(Upgrade::ballista_tower))) cd = std::max(1u, cd * 3 / 4);
			ent.cooldown = cd;
			if (enemy) {
				const bool complete = !enemy->is_constructing();
				enemy->hit(wv,ent);
				dirty_entities.emplace(enemy->ref);
				if (!enemy->is_alive()) {
					died_entities.emplace(enemy->ref);
					credit(ent.playerid, *enemy, complete);
				}
			}
			continue;
		}
		if (is_building(ent.type) || (is_resource(ent.type) && !is_live_animal(ent.type)) || ent.is_garrisoned()) continue;

		if ((ent.type == EntityType::lion || ent.type == EntityType::crocodile) &&
		    ent.is_alive() && ent.state == EntityState::alive && ent.target_ref == invalid_ref &&
		    (fog_ticks & 7) == (unsigned(ent.ref.first) & 7)) {
			Entity *prey = nullptr;
			float best_p = 3.5f * 3.5f;
			auto consider_prey = [&](Entity &u) {
				if (!u.is_alive() || u.is_garrisoned() || u.playerid < first_player_idx ||
				    u.is_building() || is_boat(u.type) || u.type == EntityType::bird1) return;
				float d2 = (u.x - ent.x) * (u.x - ent.x) + (u.y - ent.y) * (u.y - ent.y);
				if (d2 >= best_p) return;
				bool near_tc = false;
				for (const auto &tckv : entities) {
					const Entity &tc = tckv.second;
					if (tc.type == EntityType::town_center && tc.is_alive() &&
					    std::hypot(tc.x - u.x, tc.y - u.y) < 10.f) { near_tc = true; break; }
				}
				if (!near_tc) { best_p = d2; prey = &u; }
			};
			// Predators only chase player units, so the same ordered candidate
			// list is valid once the first tower or soldier has populated it.
			if (!targets.empty()) {
				for (auto *u : targets) consider_prey(*u);
			} else {
				for (auto &pkv : entities) consider_prey(pkv.second);
			}
			if (prey) ent.task_attack(*prey);
		}

		if (is_conversion_unit(ent.type) && ent.work_credit) {
			// PC resource 35 starts at 2 faith/s. The documented +50% and
			// +30% bonuses affect rejuvenation only, never healing or attack speed.
			const unsigned recovery = 20 + (ent.has(Upgrade::fanaticism) ? 10 : 0) +
			                          (ent.civ_tag == "Babylonian" ? 6 : 0);
			ent.work_credit -= std::min(ent.work_credit, recovery);
		}
		if (ent.cooldown) --ent.cooldown;
		bool alive = ent.is_alive();
		bool dirty = ent.tick(wv), tdirty = false;
		bool more = ent.imgtick(1);

		if (ent.type == EntityType::transport_boat && ent.unload_pending && ent.state == EntityState::alive) {
			unload_transport(ent);
			dirty = true;
		}

		if (alive && !ent.is_alive())
			died_entities.emplace(ent.ref);

		if (ent.is_alive() && ent.state == EntityState::alive && is_soldier(ent.type) && !is_boat(ent.type) &&
		    !is_conversion_unit(ent.type) && (fog_ticks & 3) == (unsigned(ent.ref.first) & 3)) {
			float rad = ent.stance == UnitStance::stand_ground ? float(ent.attack_range()) + 0.5f :
				ent.stance == UnitStance::defensive ? float(ent.attack_range()) + 3.0f : float(ent.attack_range()) + 6.0f;
			if (Entity *foe = nearest_enemy(ent, rad, &targets)) {
				if (ent.stance != UnitStance::stand_ground || ent.in_range(*foe)) {
					if (ent.task_attack(*foe)) dirty = true;
				}
			} else if (ent.stance == UnitStance::defensive &&
			           std::hypot(ent.x - ent.anchor_x, ent.y - ent.anchor_y) > 4.0f) {
				if (ent.task_move(ent.anchor_x, ent.anchor_y)) dirty = true;
			}
		}

		switch (ent.state) {
			case EntityState::dying:
				if (!more) {
					ent.decay();
					dirty = true;
				}
				break;
			case EntityState::attack: {
				Entity *t = entities.try_get(ent.target_ref);

				if (repair::ordered(ent)) {
					if (!t || !repair::eligible(ent, *t) || !repair::adjacent(ent.x, ent.y, *t)) {
						dirty |= ent.task_cancel(true);
						break;
					}
					auto &owner = players.at(ent.playerid);
					const auto step = repair::next(*t, owner.init.cost(t->type));
					if (!owner.res.can_afford(step.price)) {
						dirty |= ent.task_cancel(true);
						break;
					}
					t->build_ticks = step.credit;
					if (step.hp) {
						owner.res -= step.price;
						t->stats.hp += step.hp;
						dirty_entities.emplace(t->ref);
						if (step.price.wood || step.price.food || step.price.gold || step.price.stone)
							resources_out.emplace(ent.playerid);
						if (t->stats.hp == t->stats.maxhp) dirty |= ent.task_cancel(true);
					}
					break;
				}

				if (!t || !t->is_alive() || t->is_garrisoned()) {
					ent.task_cancel();
					dirty = true;
					break;
				}

				bool harvesting = ent.can_farm(*t) || ent.type==EntityType::fishing_boat || (is_worker(ent.type) && is_resource(t->type) &&
					!is_live_animal(t->type) && (!is_tree(t->type) || t->type==EntityType::dead_tree1 || t->type==EntityType::dead_tree2));
				bool building=ent.can_build(*t);
				bool healing=is_conversion_unit(ent.type) && ent.can_heal(*t, wv.is_allied(ent.playerid, t->playerid));
				bool combat=!building && !harvesting && !healing && (!is_resource(t->type) || is_live_animal(t->type));
				if (building || (harvesting ? ent.gather_tick(t->type) : (combat || healing) ? !ent.cooldown : !more)) {
					if (combat || healing) {
						const unsigned ms = ent.reload_ms();
						ent.cooldown=std::max(1u,ms*DEFAULT_TICKS_PER_SECOND/1000);
					}
					bool was_alive = t->is_alive();
					const bool complete = !t->is_constructing();
					if (was_alive) {
						dirty |= t->hit(wv, ent);
						dirty_entities.emplace(t->ref);
						const auto *hero = campaign::hero(ent.type);
						if (combat && ((hero && hero->splash > 0) || ent.type==EntityType::catapult || is_catapult_ship(ent.type) ||
						               ent.type==EntityType::war_elephant ||
						               ent.type==EntityType::bigdaddy || ent.type==EntityType::emc2) && !is_resource(t->type)) {
							if (ent.type!=EntityType::war_elephant && ent.type!=EntityType::hero_hannibal) spawn_particle(ParticleType::explode1, t->x, t->y);
							const bool big_bertha = match_mode == MatchMode::Offline && scn.cheating &&
							                        ent.type == EntityType::catapult &&
							                        ent.bonus_range == classic_cheats::big_bertha_range;
							float rad = hero && hero->splash > 0 ? hero->splash :
								ent.type==EntityType::catapult_trireme ? 1.f : ent.type==EntityType::juggernaught ? 1.5f :
								(ent.type==EntityType::bigdaddy || ent.type==EntityType::emc2) ? 2.0f :
								ent.type==EntityType::catapult ? (big_bertha ? classic_cheats::big_bertha_blast_radius : 1.6f) : 1.2f;
							unsigned splash = std::max(1u, ent.stats.attack / (ent.type==EntityType::war_elephant ? 3u : 2u));
							for (auto &skv : entities) {
								Entity &other = skv.second;
								if (other.ref==t->ref || !other.is_alive() || other.is_garrisoned() || other.playerid==Player::gaia ||
								    other.playerid==ent.playerid || is_resource(other.type)) continue;
								if (ent.type==EntityType::war_elephant && other.is_building()) continue;
								if (wv.is_allied(ent.playerid, other.playerid)) continue;
								if (std::hypot(other.x - t->x, other.y - t->y) <= rad) {
									const bool built = !other.is_constructing();
									other.stats.hp = other.stats.hp <= splash ? 0 : other.stats.hp - splash;
									if (!other.stats.hp) other.die();
									dirty_entities.emplace(other.ref);
									if (!other.is_alive()) {
										died_entities.emplace(other.ref);
										credit(ent.playerid, other, built);
									}
								}
							}
						}
					}

					if (!t->is_alive()) {
						if (is_building(t->type) && t->type!=EntityType::farm)
							spawn_particle(ParticleType::explode2, t->x, t->y);

						died_entities.emplace(t->ref);
						ent.task_cancel();
						dirty = true;
					}

					if (!t->is_alive() && was_alive) {
						if (is_resource(t->type)) {
							killed_entities.emplace(t->ref);
							ent.task_cancel();
							dirty = true;
						} else if (t->type==EntityType::farm && harvesting) {
							killed_entities.emplace(t->ref);
						} else if (t->playerid != Player::gaia && ent.playerid != Player::gaia) {
							credit(ent.playerid, *t, complete);
						}
					}
				}
				break;
			}
		}

		if (dirty)
			dirty_entities.emplace(ent.ref);
	}

	// now iterate all died entities
	for (IdPoolRef ref : died_entities) {
		Entity &ent = entities.at(ref);
		if (ent.type == EntityType::transport_boat && !ent.passengers.empty()) {
			int shore_x = 0, shore_y = 0;
			std::optional<bool> found_shore;
			for (IdPoolRef pref : ent.passengers) {
				if (Entity *pu = entities.try_get(pref); pu && pu->is_alive() && pu->boarded_in == ent.ref) {
					if (pu->type == EntityType::artifact) {
						int lx = int(std::round(pu->x)), ly = int(std::round(pu->y));
						// The authored PC briefing explicitly keeps artifacts
						// alive on the nearest shore when a ship sinks.
						if (!found_shore.has_value())
							found_shore = find_landing(wv, int(std::round(ent.x)), int(std::round(ent.y)),
							                           std::max(t.w, t.h), shore_x, shore_y);
						place_passenger(*pu, *found_shore ? shore_x : lx, *found_shore ? shore_y : ly);
						dirty_entities.emplace(pref);
						continue;
					}
					pu->boarded_in = invalid_ref;
					pu->die();
					players[pu->playerid].lost_entity(pref);
					dirty_entities.emplace(pref);
				}
			}
			ent.passengers.clear();
		}
		if (ent.is_building()) {
			land_regions.clear();
			t.add_building(ent.type,ent.x,ent.y,false);
			if (ent.type == EntityType::gate) set_gate(int(std::round(ent.x)), int(std::round(ent.y)), 0);
		}
		players[ent.playerid].lost_entity(ref, !ent.is_building());
	}

	// now iterate all killed entities
	for (IdPoolRef ref : killed_entities)
		nuke_ref(ref);

	if ((fog_ticks & 1) == 0) separate_units();
}

/** Iterate all particles and remove those whose animation has ended. */
void World::tick_particles() {
	ZoneScoped;

	for (auto it = particles.begin(); it != particles.end();) {
		Particle &p = it->second;
		if (!p.imgtick(1))
			// no need to tell clients as they should already be able to detect this
			it = particles.erase(it);
		else
			++it;
	}
}

void World::tick_players() {
	ZoneScoped;
	if (standard_wonders && gameover) return; // A Wonder already ended this simulation tick.

	// collect dead players, skip gaia cuz gaia is immortal
	for (unsigned i = first_player_idx; i < players.size(); ++i) {
		Player &p = players[i];

		// players may have additional rules to resign, but this always applies
		if (!p.alive || p.has_entities())
			continue;

		p.alive = false;
		NetPkg pkg;
		pkg.set_player_died(i);
		s->broadcast(pkg);
	}

	if (players.size() <= first_player_idx ||
	    (players.size() == first_player_idx + 1u && !(map_mode == 2 && campaign_loaded)))
		return; // A lone campaign player can still complete a scripted objective.

	std::set<unsigned> alive_teams;
	WorldView wv(*this);

	// collect surviving teams
	for (unsigned i = first_player_idx; i < players.size(); ++i) {
		Player &p = players[i];
		if (p.alive) {
			alive_teams.emplace(p.init.team);
			p.tick(wv);
		}
	}

	if (scored_skirmish()) {
		evaluate_score_goal();
		return;
	}

	// Scenario goals take priority over skirmish victory, even after an
	// opponent disappears. Ownership updates at the same one-second cadence.
	if (match_mode == MatchMode::Offline && map_mode == 2 && campaign_loaded) {
		// Xenophon's P5 has exactly one active record: four P1 villagers.
		// Its separate P1 object-to-object distance is not inferred here.
		if (campaign_kills.map == 37 && campaign_kills.winner() == 5) { stop(players[5].init.team); return; }
		if (const auto *rule = campaign::rule(map_index);
		    rule && rule->applies_to(campaign_briefing, !campaign_entity_ids.empty(), campaign_kills.map != 0)) {
			if (!players[1].alive) { stop(0); return; }
			if (map_index == 2) {
				for (auto &kv : entities) {
					auto &site = kv.second;
					if (site.type != EntityType::discovery_site) continue;
					unsigned mask = unsigned(site.subimage);
					const unsigned before = mask;
					for (const auto &other : entities) {
						const auto &u = other.second;
						if (u.playerid < first_player_idx || u.playerid >= players.size() ||
						    (mask & (1u << u.playerid)) || !u.is_alive() || u.is_garrisoned() ||
						    is_building(u.type) || is_resource(u.type) || is_objective(u.type) ||
						    is_boat(u.type) || u.type == EntityType::bird1) continue;
						if (std::abs(u.x - site.x) <= 1.f && std::abs(u.y - site.y) <= 1.f)
							mask |= 1u << u.playerid;
					}
					if (mask != before) {
						site.subimage = float(mask);
						dirty_entities.emplace(site.ref);
					}
				}
			}
			if (map_index == 2 || map_index == 14 || map_index == campaign::xenophon_map ||
			    campaign_kills.winner() || strategy_ticks % DEFAULT_TICKS_PER_SECOND == 0) {
				unsigned winner = rule->winner({entities, players, &campaign_entity_ids, &campaign_kills});
				if (winner == campaign::mission_lost) stop(0);
				else if (winner && winner < players.size()) stop(players[winner].init.team);
			}
			return;
		}
	}

	// Solo scenarios have no opposing team. Check the goals in the PC briefing.
	if (map_mode == 2 && campaign_loaded && players.size()>1 &&
	    (map_index==0 || map_index==1 || map_index==3 || map_index==59)) {
		if (!players[1].alive) { stop(0); return; }
		unsigned villagers=0;
		bool granary=false, pit=false, dock=false;
		for (auto &kv : entities) {
			auto *e=&kv.second;
			if (e->playerid!=1 || !e->is_alive() || e->is_constructing()) continue;
			villagers += is_worker(e->type);
			granary |= e->type==EntityType::granary;
			pit |= e->type==EntityType::storage_pit;
			dock |= e->type==EntityType::dock;
		}
		bool won = map_index==0 ? villagers>=7 : map_index==1 ? granary && pit && dock :
			players[1].development.age>=2;
		if (won) stop(players[1].init.team);
		return;
	}
	if (map_mode == 2 && campaign_loaded && !campaign_has_enemies) {
		if (first_player_idx < players.size() && !players[first_player_idx].alive)
			stop(0);
		return;
	}

	if (alive_teams.size() <= 1) {
		// game has ended. if no teams remain, gaia 'wins'. otherwise: remaining team
		stop(alive_teams.empty() ? 0 : *alive_teams.begin());
		return;
	}
}

// Original PC manual, "Choosing a victory condition": average *all*
// teammates, not just survivors. Cross-multiply instead of rounding a
// team's average. A player with a dead teammate cannot shed that score.
void World::evaluate_score_goal() {
	const bool timed = score_goal.mode == ScoreMode::time;
	if (timed && strategy_ticks < score_goal.deadline()) return;
	// In Score, check after each simulation update, including the tick that
	// crosses the threshold. Fog changes only on visibility updates.
	refresh_scores(timed || fog_ticks % 4 == 0 || strategy_ticks == 1);
	struct Team {
		int64_t points = 0;
		unsigned members = 0;
		bool competing = false;
	};
	std::map<unsigned, Team> teams;
	const campaign::State state{entities, players};
	for (unsigned pid = first_player_idx; pid < players.size(); ++pid) {
		auto &p = players[pid];
		auto &team = teams[p.init.team ? p.init.team : pid];
		team.points += p.get_score().score;
		++team.members;
		if (p.alive && (timed || state.conquest_survivor(pid))) team.competing = true;
	}
	unsigned surviving = 0, winner = 0;
	Team best{};
	bool tie = false;
	for (const auto &[id, team] : teams) {
		if (!team.competing) continue;
		++surviving;
		const auto comparison = team.points * best.members - best.points * team.members;
		if (!winner || comparison > 0) {
			best = team;
			winner = id;
			tie = false;
		} else if (!comparison) tie = true;
	}
	if (!timed && surviving > 1 && best.points < int64_t(score_goal.target) * best.members) return;
	// The published rules do not specify exact ties. Our local policy is
	// a draw, never an arbitrary win based on map order or player number.
	drawn = tie || !winner;
	stop(drawn ? 0 : winner);
}

void World::stop(unsigned team) {
	ZoneScoped;
	gameover = true;

	if (team)
		printf("gameover. winner: team %u\n", team);
	else
		puts("gameover. no winner");

	// Publish any offline score match team changes before the client
	// resolves victory; keep the existing network sequence elsewhere.
	if (scored_skirmish()) send_scores();
	NetPkg pkg;
	pkg.set_gameover(team);
	s->broadcast(pkg);
	if (!scored_skirmish()) send_scores();
}

void World::update_fog() {
	uint8_t base_v = (scn.full_light || (scn.explored && !scn.fog_of_war)) ? 2 : scn.explored ? 1 : 0;
	if (player_fog.size() != players.size()) {
		player_fog.assign(players.size(), std::vector<uint8_t>(size_t(t.w) * t.h, base_v));
	}
	if (!t.w || !t.h) return;
	if (base_v == 2) {
		for (auto &fog : player_fog) std::fill(fog.begin(), fog.end(), uint8_t(2));
		return;
	}
	const bool directed = uses_campaign_stances();
	if (directed && (campaign_sight.size() != players.size() || campaign_sight.front().size() != size_t(t.w) * t.h))
		campaign_sight.assign(players.size(), std::vector<uint8_t>(size_t(t.w) * t.h, base_v));
	if (scn.fog_of_war) {
		for (unsigned pid = first_player_idx; pid < players.size(); ++pid) {
			for (auto &v : player_fog[pid]) if (v == 2) v = 1;
			if (directed) for (auto &v : campaign_sight[pid]) if (v == 2) v = 1;
		}
	}
	for (const auto &kv : entities) {
		const Entity &e = kv.second;
		if (e.playerid < first_player_idx || e.playerid >= players.size() || !e.is_alive() || e.is_garrisoned()) continue;
		const int r = sight_radius(e);
		if (!r) continue;
		int cx = int(std::round(e.x)), cy = int(std::round(e.y));
		int y0 = std::max(0, cy - r), y1 = std::min(int(t.h) - 1, cy + r);
		int x0 = std::max(0, cx - r), x1 = std::min(int(t.w) - 1, cx + r);
		auto &fog = player_fog[e.playerid];
		for (int yy = y0; yy <= y1; ++yy) {
			for (int xx = x0; xx <= x1; ++xx) {
				int dx = xx - cx, dy = yy - cy;
				if (dx * dx + dy * dy <= r * r) {
					const auto idx = size_t(yy) * t.w + xx;
					fog[idx] = 2;
					if (directed) campaign_sight[e.playerid][idx] = 2;
				}
			}
		}
	}
	// Only mutual alliances share Writing. In a campaign A can be
	// allied to B and C while B and C fight. Read the pre-share views
	// so this does not reveal C to B through A, now or on a later tick.
	const auto &before = directed ? campaign_sight : player_fog;
	const WorldView view(*this);
	for (unsigned a = first_player_idx; a < players.size(); ++a) {
		if (!players[a].init.team || !players[a].development.learned(Upgrade::writing)) continue;
		for (unsigned b = first_player_idx; b < players.size(); ++b) {
			if (a == b || !view.is_allied(a, b) || !view.is_allied(b, a)) continue;
			auto &fa = player_fog[a];
			auto &fb = player_fog[b];
			const auto &src_a = before[a];
			const auto &src_b = before[b];
			for (size_t i = 0; i < fa.size(); ++i) {
				fa[i] = std::max(fa[i], src_b[i]);
				fb[i] = std::max(fb[i], src_a[i]);
			}
		}
	}
	for (unsigned pid = first_player_idx; pid < players.size() && pid < 32; ++pid) {
		if ((nofog_mask & (1u << pid)) == 0) continue;
		for (auto &v : player_fog[pid]) if (v == 1) v = 2;
	}
}

void World::tick() {
	ZoneScoped;
	struct Busy {
		std::atomic<bool> &flag;
		explicit Busy(std::atomic<bool> &f) : flag(f) { flag.store(true, std::memory_order_relaxed); }
		~Busy() { flag.store(false, std::memory_order_relaxed); }
	} busy(ticking);
	std::lock_guard<std::mutex> lk(m);
	tick_entities();
	tick_training();
	tick_strategy();
	tick_particles();
	if (scored_skirmish()) {
		if (++fog_ticks % 4 == 0) update_fog();
		tick_players();
	} else {
		tick_players();
		if (++fog_ticks % 4 == 0) update_fog();
	}
}

// Rebuild holdings on simulation steps, never on the UI render path.
// Only Score mode needs per-tick holdings to catch first crossings. Gold, tributes, completed temples, research firsts, conversions
// and combat are counted only at the successful simulation transition.
void World::refresh_scores(bool territory) {
	ZoneScoped;
	for (unsigned pid = first_player_idx; pid < players.size(); ++pid) {
		auto &p = players[pid];
		auto &a = p.achievements;
		a.military_size = a.villager_count = 0;
		a.ruins = a.artifacts = a.wonders = a.technologies = 0;
		for (unsigned id = 0; id < unsigned(Upgrade::count); ++id)
			if (is_upgrade(Upgrade(id)) && p.development.completed.has(Upgrade(id))) ++a.technologies;
		if (!territory) continue;
		a.explored_tiles = 0;
		a.explored_max = size_t(t.w) * t.h;
		if (pid < player_fog.size()) {
			const auto &fog = player_fog[pid];
			a.explored_tiles = fog.size() - std::count(fog.begin(), fog.end(), uint8_t(0));
		}
	}
	unsigned ruins = 0, artifacts = 0;
	for (const auto &kv : entities) {
		const auto &e = kv.second;
		if (!e.is_alive() || e.is_constructing()) continue;
		ruins += e.type == EntityType::ruins;
		artifacts += e.type == EntityType::artifact;
		if (e.playerid == Player::gaia) continue;
		auto &a = players.at(e.playerid).achievements;
		a.ruins += e.type == EntityType::ruins;
		a.artifacts += e.type == EntityType::artifact;
		a.wonders += e.type == EntityType::wonder;
		if (is_soldier(e.type) || e.type == EntityType::tower) ++a.military_size;
		else if (is_worker(e.type) || is_boat(e.type)) ++a.villager_count;
	}

	// A tied category has no clear individual leader. Do not award a
	// temporary bonus on the basis of player iteration order.
	auto leader = [&](auto field) {
		unsigned best_pid = 0;
		uint64_t best = 0;
		for (unsigned pid = first_player_idx; pid < players.size(); ++pid) {
			const uint64_t value = players[pid].achievements.*field;
			if (value > best) { best = value; best_pid = pid; }
			else if (value == best) best_pid = 0;
		}
		return best_pid;
	};
	using A = PlayerAchievements;
	const auto army = leader(&A::military_size), population = leader(&A::villager_count);
	const auto exploration = leader(&A::explored_tiles), religion = leader(&A::conversions);
	const auto research = leader(&A::technologies);
	for (unsigned pid = first_player_idx; pid < players.size(); ++pid) {
		auto &a = players[pid].achievements;
		a.largest_army = pid == army;
		a.largest_population = pid == population;
		a.most_explored = pid == exploration;
		a.most_conversions = pid == religion;
		a.most_technologies = pid == research;
		a.all_objectives = (ruins && a.ruins == ruins) || (artifacts && a.artifacts == artifacts);
		players[pid].get_score();
	}
}

/** Process all events sent from peers to us. */
void World::pump_events() {
	ZoneScoped;
	std::lock_guard<std::mutex> lk(m_events);

	for (WorldEvent &ev : events_in) {
		try {
			switch (ev.type) {
			case WorldEventType::entity_kill:
				if (running)
					entity_kill(ev);
				break;
			case WorldEventType::peer_cam_move:
				cam_move(ev);
				break;
			case WorldEventType::entity_task:
				if (running)
					entity_task(ev);
				break;
			case WorldEventType::gamespeed_control:
				gamespeed_control(ev);
				break;
			default:
				LOGF("%s: todo: process event: %u\n", __func__, (unsigned)ev.type);
				break;
			}
		} catch (const std::runtime_error &e) {
			fprintf(stderr, "%s: bad event: %u\n", __func__, (unsigned)ev.type);
		}
	}

	events_in.clear();
}

/** Send any new changes back to the peers. */
void World::push_events() {
	ZoneScoped;
	std::lock_guard<std::mutex> lk(m);

	NetPkg pkg;

	push_entities();
	push_particles();

	for (WorldEvent &ev : events_out) {
		switch (ev.type) {
		case WorldEventType::gamespeed_control:
			push_gamespeed_control(ev);
			break;
		}
	}

	events_out.clear();

	push_scores();
	push_resources();
	if ((++hud_sync_ticks % 6) == 0) push_hud_sync();
	if ((hud_sync_ticks % 12) == 0) push_fog_sync();
}

void World::push_hud_sync() {
	Server *ss = dynamic_cast<Server *>(this->s);
	if (!ss) return;
	for (unsigned pid = first_player_idx; pid < players.size(); ++pid) {
		if (players[pid].type != PlayerType::human) continue;
		NetHudState h;
		h.dev = players[pid].development;
		for (unsigned j = 0; j < players.size() && j < 9; ++j) {
			h.ages[j] = uint8_t(players[j].development.age);
			h.techs[j] = players[j].development.completed;
		}
		h.age_blds = uint8_t(std::min<unsigned>(255, age_buildings(pid, h.dev.age)));
		h.gamespeed = uint8_t(logic_gamespeed.load());
		h.map_mode = uint8_t(map_mode);
		h.random_map = uint8_t(random_map);
		h.map_size = uint8_t(map_index);
		h.difficulty = uint8_t(ai_level);
		h.wonder_team = uint16_t(wonder_team);
		h.wonder_sec = uint16_t(wonder_ticks);
		h.objective_team = uint16_t(objective_team);
		h.objective_sec = uint16_t(objective_ticks);
		h.mission_brief = campaign_briefing;
		for (const auto &qk : train_queues) {
			const Entity *b = entities.try_get(qk.first);
			if (!b || !b->is_alive() || b->playerid != pid || qk.second.units.empty()) continue;
			NetQueueEntry qe;
			qe.bld = qk.first;
			unsigned need = cheat_steroids ? 1u : entity_info.at((unsigned)qk.second.units.front()).time * DEFAULT_TICKS_PER_SECOND;
			qe.seconds = uint16_t((need - std::min(need, qk.second.ticks) + DEFAULT_TICKS_PER_SECOND - 1) / DEFAULT_TICKS_PER_SECOND);
			for (auto u : qk.second.units) qe.units.push_back(u);
			h.queues.push_back(std::move(qe));
		}
		for (const auto &kv : entities) {
			const Entity &e = kv.second;
			if (!e.is_alive()) continue;
			if (e.playerid == pid && !e.is_building() && e.stance != UnitStance::aggressive)
				h.stances[e.ref] = e.stance;
			if (e.playerid == pid && e.type == EntityType::transport_boat && !e.passengers.empty())
				h.cargos[e.ref] = uint16_t(e.passengers.size());
			if (e.playerid == pid && e.type == EntityType::trade_boat &&
			    (e.trade_good != TradeGood::wood || e.cargo.gold))
				h.trades[e.ref] = e.trade_status();
			if (e.playerid == pid && e.type == EntityType::farm)
				h.farms[e.ref] = uint16_t(e.food_left);
		}
		NetPkg pkg;
		pkg.set_hud_sync(h);
		send_player(pid, pkg);
	}
}

void World::push_fog_sync() {
	Server *ss = dynamic_cast<Server *>(this->s);
	bool full = scn.full_light || (scn.explored && !scn.fog_of_war);
	if (!ss || full) return;
	for (unsigned pid = first_player_idx; pid < players.size() && pid < player_fog.size(); ++pid) {
		if (players[pid].type != PlayerType::human) continue;
		NetPkg pkg;
		pkg.set_fog_sync(player_fog[pid]);
		send_player(pid, pkg);
	}
}

void World::push_entities() {
	ZoneScoped;
	NetPkg pkg;

	for (IdPoolRef ref : dirty_entities) {
		Entity *ent = entities.try_get(ref);
		if (!ent)
			continue;

		pkg.set_entity_update(*ent);
		s->broadcast(pkg);
	}

	dirty_entities.clear();

	for (IdPoolRef ref : spawned_entities) {
		Entity *ent = entities.try_get(ref);
		if (!ent)
			continue;

		pkg.set_entity_spawn(*ent);
		s->broadcast(pkg);
	}

	spawned_entities.clear();
}

void World::push_particles() {
	ZoneScoped;
	NetPkg pkg;

	for (IdPoolRef ref : spawned_particles) {
		Particle *p = particles.try_get(ref);
		if (!p)
			continue;

		pkg.particle_spawn(*p);
		s->broadcast(pkg);
	}

	spawned_particles.clear();
}

void World::push_scores() {
	ZoneScoped;
	NetPkg pkg;

	// Compare all fields to the last broadcast, not to the score immediately
	// before this tick. Losses, team changes or two offsetting categories
	// can leave the total unchanged.
	const bool initial = player_achievements.size() != players.size();
	if (initial) player_achievements.resize(players.size());
	for (unsigned i = first_player_idx; i < players.size(); ++i) {
		const auto pa = players[i].get_score();
		if (!initial && player_achievements[i].same_score_packet(pa)) continue;
		player_achievements[i] = pa;
		pkg.set_player_score(i, pa, pa.team);
		s->broadcast(pkg);
	}
}

void World::push_resources() {
	ZoneScoped;
	NetPkg pkg;

	for (unsigned idx : resources_out) {
		Player &p = players.at(idx);
		pkg.set_resources(p.res);
		send_player(idx, pkg);
	}

	resources_out.clear();
}

void World::send_scores() {
	refresh_scores();
	player_achievements.clear();
	push_scores();
}

void World::send_resources() {
	NetPkg pkg;

	for (unsigned i = first_player_idx; i < players.size(); ++i) {
		Player &p = players[i];

		pkg.set_resources(p.res);
		send_player(i, pkg);
	}
}

void World::push_gamespeed_control(WorldEvent &ev) {
	NetGamespeedControl ctl = std::get<NetGamespeedControl>(ev.data);
	uint8_t netspeed = (uint8_t)this->logic_gamespeed.load();
	NetPkg pkg;

	if (ctl.type == NetGamespeedType::toggle_pause && !running)
		pkg.set_gamespeed(NetGamespeedType::pause, 0);
	else
		pkg.set_gamespeed(ctl.type, netspeed);

	s->broadcast(pkg);
}

void World::cam_move(WorldEvent &ev) {
	ZoneScoped;
	EventCameraMove move(std::get<EventCameraMove>(ev.data));
	auto view = views.find(move.ref);
	if (view != views.end()) view->second = move.cam;
#ifdef BB_IOS
	bb::diag::record(view != views.end() ? bb::diag::first_camera : bb::diag::camera_missing);
#endif
}

unsigned World::set_gamespeed(int v) {
	int min = (int)std::floor(World::gamespeed_min / World::gamespeed_step);
	int max = (int)std::ceil(World::gamespeed_max / World::gamespeed_step);
	return this->logic_gamespeed = (unsigned)std::clamp(v, min, max);
}

void World::gamespeed_control(WorldEvent &ev) {
	ZoneScoped;
	NetGamespeedControl ctl(std::get<NetGamespeedControl>(ev.data));

	switch (ctl.type) {
	case NetGamespeedType::toggle_pause: {
		this->running = !this->running;
		uint8_t net_speed = (uint8_t)this->logic_gamespeed.load();
		ev.data.emplace<NetGamespeedControl>(ctl.type, net_speed);
		events_out.emplace_back(ev);
		break;
	}
	case NetGamespeedType::increase:
		// disallow changing gamespeed while paused
		if (this->running) {
			// only change gamespeed if player will raise its last known value
			unsigned old_speed = this->logic_gamespeed.load(), new_speed = ctl.speed;
			if (new_speed > old_speed) {
				uint8_t net_speed = set_gamespeed(new_speed);
				ev.data.emplace<NetGamespeedControl>(ctl.type, net_speed);
				events_out.emplace_back(ev);
			} else {
				NetPkg pkg;
				pkg.set_gamespeed(NetGamespeedType::increase, this->logic_gamespeed);
				send_player(ev.src, pkg);
			}
		}
		break;
	case NetGamespeedType::decrease:
		// disallow changing gamespeed while paused
		if (this->running) {
			// only change gamespeed if player will lower its last known value
			double old_speed = this->logic_gamespeed, new_speed = ctl.speed;
			if (new_speed < old_speed) {
				uint8_t net_speed = set_gamespeed(new_speed);
				ev.data.emplace<NetGamespeedControl>(ctl.type, net_speed);
				events_out.emplace_back(ev);
			} else {
				NetPkg pkg;
				pkg.set_gamespeed(NetGamespeedType::decrease, this->logic_gamespeed);
				send_player(ev.src, pkg);
			}
		}
		break;
	}
}

void World::entity_kill(WorldEvent &ev) {
	ZoneScoped;
	std::lock_guard<std::mutex> lk(m);
	IdPoolRef ref = std::get<IdPoolRef>(ev.data);

	// TODO move this to an entity_die function
	// entity_die is like it does its proper dying animation (opt. with particles)
	// entity_kill is like when it has to be removed completely (e.g. decaying ended, resource depleted)
	Entity *ent = entities.try_get(ref);
	// verify entity and check permissions
	if (!ent || !controls_player(ev.src, ent->playerid))
		return;

	if (is_resource(ent->type)) {
		nuke_ref(ref);
	} else if (ent->die()) {
		if (is_building(ent->type)) {
			land_regions.clear();
			t.add_building(ent->type,ent->x,ent->y,false);
			if (ent->type == EntityType::gate) set_gate(int(std::round(ent->x)), int(std::round(ent->y)), 0);
			spawn_particle(ParticleType::explode2, ent->x, ent->y);
		}

		players[ent->playerid].lost_entity(ref, !ent->is_building());
		dirty_entities.emplace(ent->ref);
	}
}

/** Completely remove entity with no death animation, no particles or anything. Resources are always nuked. */
void World::nuke_ref(IdPoolRef ref) {
	ZoneScoped;
	land_regions.clear();
	if (auto *e = entities.try_get(ref); e && e->type == EntityType::gate)
		set_gate(int(std::round(e->x)), int(std::round(e->y)), 0);
	if (auto *e = entities.try_get(ref); e && is_resource(e->type) && !is_huntable(e->type) && e->type != EntityType::fish)
		t.block_resource(e->x,e->y,false);
	if (!entities.try_invalidate(ref))
		return;

	for (Player &p : players)
		p.lost_entity(ref, false);

	// TODO add client info that sent kill command?
	NetPkg pkg;
	pkg.set_entity_kill(ref);
	s->broadcast(pkg);
}

bool World::controls_player(IdPoolRef src, unsigned pid) {
	ZoneScoped;
	// check if the event has been created by a peer. if true, check permissions
	auto idx = ref2idx(src);
	if (idx.has_value()) {
		// check permissions
		unsigned playerid = idx.value();

		if (pid != playerid)
			return false; // permission denied
	} else if (src != invalid_ref) {
		// peer is not the host, permission denied
		return false;
	}

	return true;
}

void World::entity_task(WorldEvent &ev) {
	ZoneScoped;
	std::lock_guard<std::mutex> lk(m);
	EntityTask task = std::get<EntityTask>(ev.data);

	Entity *ent = entities.try_get(task.ref1);
	// verify entity and check permissions
	if (!ent || !controls_player(ev.src, ent->playerid))
		return;

	switch (task.type) {
		case EntityTaskType::upgrade:
			if (task.info_value < unsigned(Upgrade::count))
				start_technology(*ent, Upgrade(task.info_value));
			break;
		case EntityTaskType::advance:
		case EntityTaskType::equip:
			if (ent->is_alive() && !ent->is_constructing() &&
			    ent->type == (task.type == EntityTaskType::equip ? EntityType::storage_pit : EntityType::town_center))
				research(ent->playerid, task.type == EntityTaskType::equip, ent->ref);
			break;
		case EntityTaskType::move: {
			if (ent->type == EntityType::transport_boat && !ent->passengers.empty()) {
				WorldView wv(*this);
				int tx = int(std::round(task.x)), ty = int(std::round(task.y));
				if (!wv.walkable(tx, ty, true) && wv.walkable(tx, ty, false)) {
					int wx = tx, wy = ty;
					bool found = false;
					for (int r = 1; r <= 6 && !found; ++r)
						for (int dy = -r; dy <= r && !found; ++dy)
							for (int dx = -r; dx <= r; ++dx)
								if (wv.walkable(tx + dx, ty + dy, true)) { wx = tx + dx; wy = ty + dy; found = true; break; }
					if (found && ent->task_move(float(wx), float(wy))) {
						ent->unload_pending = true;
						ent->unload_x = float(tx);
						ent->unload_y = float(ty);
						dirty_entities.emplace(ent->ref);
						spawn_particle(ParticleType::moveto, task.x, task.y);
						break;
					}
				}
			}
			if (ent->task_move(task.x, task.y)) {
				dirty_entities.emplace(ent->ref);
				// TODO keep track which player initiated this so we know which peers to send it to
				spawn_particle(ParticleType::moveto, task.x, task.y);
			}
			break;
		}
		case EntityTaskType::infer: {
			Entity *target = entities.try_get(task.ref2);
			if (!target)
				break;
			// Allow tapping the building as a movement order for the wagon.
			// A normal move to the occupied center cannot reach its footprint.
			if (match_mode == MatchMode::Offline && map_mode == 2 && campaign_loaded &&
			    map_index == campaign::xenophon_map && !campaign_entity_ids.empty() &&
			    ent->type == EntityType::artifact && ent->playerid == 1 && ent->is_alive() && !ent->is_garrisoned() &&
			    target->type == EntityType::government && target->playerid == 1 && target->is_alive() &&
			    !target->is_constructing()) {
				WorldView view(*this);
				if (const auto landing = campaign::footprint_approach(view, *ent, *target);
				    landing && ent->task_move(float(landing->first), float(landing->second)))
					dirty_entities.emplace(ent->ref);
				break;
			}
			if (is_conversion_unit(ent->type)) {
				const bool allied = WorldView(*this).is_allied(ent->playerid, target->playerid);
				if (ent->task_attack(*target, allied)) dirty_entities.emplace(ent->ref);
				break;
			}
			if (ent->type == EntityType::trade_boat) {
				if (!ent->can_trade(*target)) break; // foreign docks need not be allied
			} else if (target->playerid != ent->playerid && target->playerid != Player::gaia &&
			    WorldView(*this).is_allied(ent->playerid, target->playerid))
				break;

			if (ent->task_attack(*target))
				dirty_entities.emplace(ent->ref);
			break;
		}
		case EntityTaskType::repair: {
			Entity *site = entities.try_get(task.ref2);
			if (!site || !repair::eligible(*ent, *site)) break;
			const auto &owner = players.at(ent->playerid);
			if (owner.res.can_afford(repair::next(*site, owner.init.cost(site->type)).price) &&
			    ent->task_repair(*site)) dirty_entities.emplace(ent->ref);
			break;
		}
		case EntityTaskType::train_unit: {
			if (task.info_type == (unsigned)EntityIconType::unit)
				queue_unit(*ent, (EntityType)task.info_value);
			break;
		}
		case EntityTaskType::build:
			task_build(*ent, ev.src, (EntityType)task.info_value, (int)task.x, (int)task.y);
			break;
		default:
			fprintf(stderr, "%s: unknown entity task type %u\n", __func__, (unsigned)task.type);
			break;
	}
}

bool World::single_team() const noexcept {
	// skip gaia as gaia is not part of any team
	unsigned team = scn.players.at(first_player_idx).team;

	for (unsigned i = first_player_idx + 1; i < scn.players.size(); ++i)
		if (scn.players[i].team != team)
			return false;

	return true;
}

void World::send_player(IdPoolRef ref, NetPkg &pkg) {
	ZoneScoped;
	Server *ss = dynamic_cast<Server*>(this->s);
	if (!ss) {
		this->s->broadcast(pkg);
		return;
	}

	const Peer *p = ss->try_peer(ref);
	if (p)
		ss->send(*p, pkg);
}

void World::send_player(unsigned i, NetPkg &pkg) {
	ZoneScoped;

	Server *ss = dynamic_cast<Server*>(this->s);
	if (!ss)
		return;

	for (auto kv : scn.owners) {
		if (kv.second != i)
			continue;

		const Peer *p = ss->try_peer(kv.first);
		if (p)
			ss->send(*p, pkg);
	}
}

void World::send_initial_player_data(unsigned i, PlayerSetting &p) {
	NetPkg pkg;

	// TODO combine messages?
	pkg.set_player_name(i, p.name);
	s->broadcast(pkg);
	pkg.set_player_civ(i, p.civ);
	s->broadcast(pkg);
	pkg.set_player_team(i, p.team);
	s->broadcast(pkg);
	if (p.color) {
		pkg.set_player_color(i, p.color);
		s->broadcast(pkg);
	}
}

void World::sanitize_player_settings(Server &ss) {
	ZoneScoped;

	NetPkg pkg;
	bool one_team = single_team();

	std::unique_lock<std::mutex> lk{ ss.m_peers, std::defer_lock };

	// Apply the selected quick-match civilization before bonuses and player snapshots.
	// LAN lobbies and loaded games keep their own player settings.
	if (quick_civ>=0 && size_t(quick_civ)<ss.civnames.size() && scn.players.size()>1)
		scn.players[1].civ=quick_civ;
	// sanitize players: change team if one_team and check civ and name
	for (unsigned i = 0; i < scn.players.size(); ++i) {
		PlayerSetting &p = scn.players[i];

		if (one_team)
			// change team
			p.team = i;

		p.res = scn.res;

		unsigned owners = 0;
		std::string alias;
		for (auto kv : scn.owners) {
			if (kv.second == i) {
				++owners;
				if (!lk.owns_lock())
					lk.lock();
				alias = ss.get_ci(kv.first).username;
			}
		}
		if (i >= first_player_idx)
			p.type = owners > 0 ? PlayerType::human : PlayerType::cpu;

		// if player has no name, try find an owner that has one
		if (p.name.empty()) {
			if (owners >= 1) {
				p.name = alias;
			} else {
				p.name = "Oerkneus de Eerste";
				p.type = PlayerType::cpu;

				if (p.civ >= 0 && p.civ < ss.civs.size()) {
					auto &names = ss.civs[ss.civnames[p.civ]];
					if (!names.empty()) p.name = names[rand() % names.size()];
				}
			}
		}

		send_initial_player_data(i, p);
	}
}

void World::create_players() {
	ZoneScoped;

	// The PC files reserve eight player blocks even for a solo tutorial.
	// Keep original owner IDs (and empty interior slots), but size the roster
	// from the last player with placed objects, not the skirmish opponent slider.
	bool authored_roster = false;
	if (match_mode == MatchMode::Offline && map_mode == 2 &&
	    campaign_loaded && campaign_data.roster_complete) {
		unsigned count = first_player_idx + 1;
		bool has_human_slot = false;
		for (const auto &obj : campaign_data.objects) {
			// Rise of Rome DAT: flare (112), flag (162) and blue flag
			// (330) mark locations, not factions (e.g. Alesia's slot 6).
			if (obj.type == 112 || obj.type == 162 || obj.type == 330) continue;
			if (obj.player == first_player_idx) has_human_slot = true;
			if (obj.player < MAX_PLAYERS) count = std::max(count, obj.player + 1);
		}
		if (has_human_slot && std::all_of(scn.owners.begin(), scn.owners.end(),
		    [count](const auto &owner) { return owner.second < count; })) {
			const auto previous_count = scn.players.size();
			scn.players.resize(count);
			std::array<bool, MAX_PLAYERS> used_colors{};
			for (unsigned i = first_player_idx; i < std::min<size_t>(previous_count, count); ++i) {
				const auto color = scn.players[i].color;
				if (color < MAX_PLAYERS) used_colors[color] = true;
			}
			for (unsigned i = std::max<size_t>(first_player_idx + 1, previous_count); i < count; ++i) {
				auto &p = scn.players[i];
				p.type = PlayerType::cpu;
				p.team = i;
				for (unsigned color = 1; color < MAX_PLAYERS; ++color) {
					if (used_colors[color]) continue;
					p.color = color;
					used_colors[color] = true;
					break;
				}
			}
			// The game client needs the new roster before indexed player packets.
			NetPkg pkg;
			pkg.set_player_resize(count);
			s->broadcast(pkg);
			authored_roster = true;
		}
	}

	// force Gaia as special player
	PlayerSetting &gaia = scn.players.at(0);
	gaia.type = PlayerType::cpu;
	gaia.team = 0;

	Server *ss = dynamic_cast<Server*>(this->s);
	if (ss) {
		sanitize_player_settings(*ss);
	} else {
		NetPkg pkg;
		bool one_team = single_team();

		for (unsigned i = 0; i < scn.players.size(); ++i) {
			PlayerSetting &p = scn.players[i];

			if (one_team)
				// change team
				p.team = i;

			p.res = scn.res;

			send_initial_player_data(i, p);
		}
	}

	size_t size = (size_t)scn.width * scn.height;
	players.clear();
	for (const PlayerSetting &ps : scn.players)
		players.emplace_back(ps, size);

	// Local host choices, never a lobby/peer override. The existing saved
	// scenario age already carries Nomad (0). Per-player progress is saved
	// in Development, including research granted by a Post-Iron start (5).
	if (match_mode == MatchMode::Offline && map_mode <= 1 && load_path.empty()) {
		scn.age = int(player_start_age);
		for (unsigned i = first_player_idx; i < players.size(); ++i) {
			auto &p = players[i];
			const unsigned start = nomad_start() ? 1 : p.type == PlayerType::cpu ? ai_start_age : player_start_age;
			p.development.age = std::min(start, 4u);
			if (start == 5) {
				auto &dev = p.development;
				const auto &civ = p.init.civilization();
				bool progressed;
				// The technology table isn't ordered by dependencies.
				do {
					progressed = false;
					for (unsigned j = 0; j < unsigned(Upgrade::count); ++j) {
						const auto upg = Upgrade(j);
						if (civ_allows_unit(civ, lab_for(upg)) && civ_allows_upgrade(civ, upg) && dev.can_learn(upg)) {
							dev.completed.set(upg);
							progressed = true;
						}
					}
				} while (progressed);
			}
		}
	}

	uint8_t base_fog = (scn.full_light || (scn.explored && !scn.fog_of_war)) ? 2 : scn.explored ? 1 : 0;
	player_fog.assign(players.size(), std::vector<uint8_t>(size, base_fog));
	campaign_sight.clear();
	if (!authored_roster) campaign_data.diplomacy_complete = false;
	else t.players = unsigned(players.size()); // Terrain was loaded before the authored roster replaced the lobby.
	if (map_mode == 2 && campaign_loaded) {
		for (unsigned i = first_player_idx; i < players.size() && i - 1 < 8; ++i) {
			const auto &cp = campaign_data.players[i - 1];
			if (!cp.name.empty()) players[i].init.name = cp.name;
			players[i].res = Resources(cp.wood, cp.food, cp.gold, cp.stone);
			players[i].development.age = 1;
			// A skirmish team choice must not collide with an authored enemy's player ID.
			if (authored_roster && i == first_player_idx)
				players[i].init.team = scn.players[i].team = first_team_idx;
			// Keep the existing team projection for scores and victory.
			// Never partially apply an incomplete offline relation table.
			uint8_t rel = campaign_data.players[0].diplomacy[i - 1];
			if (i > 1 && (!authored_roster || campaign_data.diplomacy_complete)) {
				unsigned tm = rel == 0 ? players[1].init.team : i;
				players[i].init.team = tm;
				scn.players[i].team = tm;
			}
			if (authored_roster) {
				scn.players[i].name = players[i].init.name;
				send_initial_player_data(i, scn.players[i]);
			}
		}
	}
}

static void apply_civ_bonuses(Entity &e, const std::string &civ) {
	e.civ_tag = civ;
	if (civ == "Sumerian" && is_worker(e.type)) {
		e.stats.maxhp = e.stats.hp = 40;
	} else if (civ == "Babylonian" && (e.type == EntityType::wall || e.type == EntityType::gate || e.type == EntityType::tower)) {
		e.stats.maxhp = e.stats.hp = e.stats.maxhp * 150 / 100;
	} else if (civ == "Shang" && (e.type == EntityType::wall || e.type == EntityType::gate)) {
		e.stats.maxhp = e.stats.hp = e.stats.maxhp * 150 / 100;
	} else if (is_soldier(e.type) || is_boat(e.type)) {
		e.stats.maxhp = e.stats.hp = e.tier_hp(e.upgrades);
		if (civ == "Hittite" && (e.type == EntityType::archer || e.type == EntityType::horse_archer ||
		    e.type == EntityType::chariot_archer || e.type == EntityType::elephant_archer)) {
			++e.stats.attack; ++e.stats.attack_bld;
		}
		if (civ == "Carthaginian" && e.type == EntityType::fire_galley) {
			e.stats.attack += 6; e.stats.attack_bld += 6;
		}
	}
}

IdPoolRef World::add_building(EntityType t, unsigned player, int x, int y) {
	ZoneScoped;
	assert(is_building(t) && player < MAX_PLAYERS);

	land_regions.clear();
	this->t.add_building(t, x, y);

	auto p = entities.emplace(t, player, x, y);
	assert(p.second);
	if (t == EntityType::gate) set_gate(x, y, player);
	if (t == EntityType::farm) p.first->second.food_left = pc::farm_food;
	if (t == EntityType::wonder && match_mode == MatchMode::Offline && map_mode == 2 &&
	    (campaign::standard_mission(map_index) || map_index == 38)) {
		// Authored Wonders are complete before the first simulation tick.
		wonder_sites.insert(p.first->first);
		p.first->second.work_credit = pc::wonder_duration;
	}
	apply_civ_bonuses(p.first->second, players.at(player).init.civilization());
	p.first->second.apply_upgrades(players.at(player).development.completed);

	players.at(player).new_entity(p.first->second);
	return p.first->first;
}

IdPoolRef World::spawn_building(EntityType t, unsigned player, int x, int y) {
	land_regions.clear();
	this->t.add_building(t, x, y);

	auto p = entities.emplace(t, player, x, y, 0.0f, EntityState::constructing);
	assert(p.second);
	Entity &e = p.first->second;
	if (t == EntityType::wonder && standard_wonders) wonder_sites.insert(e.ref);
	apply_civ_bonuses(e, players.at(player).init.civilization());
	e.apply_upgrades(players.at(player).development.completed);
	e.stats.hp = 1;

	players.at(player).new_entity(e);
	spawned_entities.emplace(e.ref);
	return e.ref;
}

bool World::can_place(EntityType type, int x, int y) {
	const EntityInfo &info = entity_info.at((unsigned)type);
	int s = (int)info.size;
	int x0 = x - s / 2, y0 = y - s / 2, x1 = x0 + s, y1 = y0 + s;

	if (x0 < 1 || y0 < 1 || x1 >= (int)t.w || y1 >= (int)t.h) {
		return false;
	}

	bool land=false, water=false;
	for (int yy=y0; yy<y1; ++yy)
		for (int xx=x0; xx<x1; ++xx) {
			if (t.is_obstructed(xx,yy)) return false;
			if (!pc_tiles.empty() && (pc_tiles[yy*t.w+xx]==14 || pc_tiles[yy*t.w+xx]==16)) return false;
			auto tile=Terrain::tile_type(t.tile_at(xx,yy));
			land |= is_dry_land(tile);
			water |= is_water(tile);
			if (type!=EntityType::dock && !is_dry_land(tile)) return false;
		}
	if (type==EntityType::dock && (!land || !water)) return false;

	// keep resources and other buildings out of the way
	for (auto &kv : entities) {
		const Entity &e = kv.second;
		if (!e.is_alive() || e.type==EntityType::bird1)
			continue;
		if (std::round(e.x)>=x0 && std::round(e.x)<x1 && std::round(e.y)>=y0 && std::round(e.y)<y1) {
			return false;
		}
	}

	return true;
}

unsigned World::population(unsigned player, unsigned *cap) {
	return (population_halves(player, cap) + 1u) / 2u;
}

unsigned World::population_halves(unsigned player, unsigned *cap) {
	unsigned halves = 0, room = 0;
	bool logistics = player < players.size() && players[player].development.learned(Upgrade::logistics);

	for (auto &kv : entities) {
		const Entity &e = kv.second;
		if (e.playerid != player || !e.is_alive() || is_resource(e.type) || e.type == EntityType::bird1 || is_objective(e.type))
			continue;

		if (e.is_building()) {
			if (!e.is_constructing())
				room += e.bld_info().pop;
		} else {
			halves += population_halves_for(e.type, logistics);
		}
	}

	if (cap)
		*cap = std::min(room, scn.popcap);

	return halves;
}

ProductionStatus World::production(IdPoolRef building) {
	std::lock_guard<std::mutex> lock(m);
	auto it = train_queues.find(building);
	if (it == train_queues.end() || it->second.units.empty()) return {};
	const TrainQueue &q = it->second;
	unsigned duration = entity_info.at((unsigned)q.units.front()).time;
	return {(unsigned)q.units.size(), duration - std::min(duration, unsigned(q.ticks / DEFAULT_TICKS_PER_SECOND)), q.units};
}

bool World::queue_unit(Entity &building, EntityType type) {
	if ((unsigned)type >= entity_info.size() || !building.task_train_unit(type))
		return false;
	Player &owner = players.at(building.playerid);
	if (owner.development.age < unlock_age(type) || !owner.development.permits(type) ||
	    !civ_allows_unit(owner.init.civilization(), type)) return false;
	Resources cost = owner.init.cost(type);
	TrainQueue &q = train_queues[building.ref];
	if (q.units.size() >= 5 || !owner.res.can_afford(cost))
		return false;
	owner.res -= cost;
	resources_out.emplace(building.playerid);
	q.units.emplace_back(type);
	return true;
}

void World::tick_training() {
	for (auto it = train_queues.begin(); it != train_queues.end();) {
		Entity *b = entities.try_get(it->first);
		TrainQueue &q = it->second;

		if (!b || !b->is_alive() || q.units.empty()) {
			it = train_queues.erase(it);
			continue;
		}

		EntityType type = q.units.front();
		unsigned need = cheat_steroids ? 1u : entity_info.at((unsigned)type).time * DEFAULT_TICKS_PER_SECOND;

		if (q.ticks < need) ++q.ticks;
		if (q.ticks >= need) {
			unsigned cap = 0, pop = population_halves(b->playerid, &cap);
			const bool logistics = players.at(b->playerid).development.learned(Upgrade::logistics);

			if (pop + population_halves_for(type, logistics) <= 2u * cap) {
				WorldView view(*this);
				bool placed = false;
				for (int r=2; r<=5 && !placed; ++r)
					for (int dy=r; dy>=-r && !placed; --dy)
						for (int dx=r; dx>=-r; --dx) {
							int x=int(b->x)+dx, y=int(b->y)+dy;
							if ((std::abs(dx)!=r && std::abs(dy)!=r) || !view.walkable(x,y,is_boat(type))) continue;
							spawn_unit(type, b->playerid, x,y);
							placed = true;
							break;
						}
				if (!placed) { ++it; continue; }
				q.units.pop_front();
				q.ticks = 0;
			}
		}

		++it;
	}
}

bool World::can_found_nomad_center(unsigned player) const {
	if (!nomad_start() || player < first_player_idx || player >= players.size()) return false;
	return std::none_of(entities.begin(), entities.end(), [player](const auto &kv) {
		const auto &e = kv.second;
		return e.playerid == player && e.type == EntityType::town_center && e.is_alive();
	});
}

void World::task_build(Entity &worker, IdPoolRef src, EntityType type, int x, int y) {
	if (!is_worker(worker.type) || !worker.is_alive() || !is_building(type))
		return;

	// someone already placed this one: help building it
	for (auto &kv : entities) {
		Entity &e = kv.second;
		if (e.type == type && e.playerid == worker.playerid && e.is_constructing() && (int)e.x == x && (int)e.y == y) {
			if (worker.task_attack(e))
				dirty_entities.emplace(worker.ref);
			return;
		}
	}

	if (!can_place(type, x, y)) {
		fprintf(stderr, "build: cannot place %u at %d,%d\n", (unsigned)type, x, y);
		return;
	}

	Player &p = players.at(worker.playerid);
	const bool found_nomad_center = type == EntityType::town_center && can_found_nomad_center(worker.playerid);
	if (!p.development.permits(type) || (!found_nomad_center && p.development.age<unlock_age(type)) ||
	    !civ_allows_unit(p.init.civilization(), type)) return;
	EntityType need = found_nomad_center ? EntityType::max : prerequisite(type);
	if (need!=EntityType::max && std::none_of(entities.begin(),entities.end(),[&](const auto &kv){
		const auto &e=kv.second;
		return e.playerid==worker.playerid && e.type==need && e.state==EntityState::alive;
	})) return;
	Resources cost = p.init.cost(type);

	if (!p.res.can_afford(cost))
		return;

	p.res -= cost;
	resources_out.emplace(worker.playerid);

	IdPoolRef ref = spawn_building(type, worker.playerid, x, y);
	Entity *bld = entities.try_get(ref);
	if (bld && campaign_kills.map == 46 && worker.playerid == 2 && type == EntityType::wonder)
		bld->work_credit = campaign::Kills::nineveh_paid;

	if (bld && worker.task_attack(*bld))
		dirty_entities.emplace(worker.ref);
}

void World::add_unit(EntityType t, unsigned player, float x, float y) {
	add_unit(t, player, x, y, fmodf(rand(), 360));
}

IdPoolRef World::add_unit(EntityType t, unsigned player, float x, float y, float angle, EntityState state) {
	ZoneScoped;
	assert(!is_building(t) && !is_resource(t) && player < MAX_PLAYERS);

	auto p = entities.emplace(t, player, x, y, angle, state);
	assert(p.second);
	p.first->second.anchor_x = x;
	p.first->second.anchor_y = y;
	apply_civ_bonuses(p.first->second, players.at(player).init.civilization());
	p.first->second.apply_upgrades(players.at(player).development.completed);

	players.at(player).new_entity(p.first->second);
	return p.first->first;
}

IdPoolRef World::add_objective(EntityType t, unsigned player, float x, float y) {
	auto p = entities.emplace(t, player, x, y, 0.f, EntityState::alive);
	assert(p.second);
	players.at(player).new_entity(p.first->second);
	return p.first->first;
}

void World::add_resource(EntityType t, float x, float y, unsigned subimage) {
	ZoneScoped;
	assert(is_resource(t));
	// TODO add resource values
	entities.emplace(t, x, y, subimage);
	if (!is_huntable(t) && t != EntityType::fish) {
		land_regions.clear();
		this->t.block_resource(x,y,true);
	}
}

void World::add_berries(float x, float y) {
	add_resource(EntityType::berries, x, y, 0);
}

void World::add_gold(float x, float y) {
	add_resource(EntityType::gold, x, y, rand() % 7);
}

void World::add_stone(float x, float y) {
	add_resource(EntityType::stone, x, y, rand() % 7);
}

void World::spawn_unit(EntityType t, unsigned player, float x, float y) {
	spawn_unit(t, player, x, y, fmodf(rand(), 360));
}

void World::spawn_unit(EntityType t, unsigned player, float x, float y, float angle) {
	ZoneScoped;
	assert(!is_building(t) && !is_resource(t) && player < MAX_PLAYERS);

	auto p = entities.emplace(t, player, x, y, angle, EntityState::alive);
	assert(p.second);

	auto &ref = p.first;
	ref->second.anchor_x = x;
	ref->second.anchor_y = y;
	apply_civ_bonuses(ref->second, players.at(player).init.civilization());
	ref->second.apply_upgrades(players.at(player).development.completed);
	equip_unit(ref->second, players.at(player).development.gear);
	players.at(player).new_entity(ref->second);
	spawned_entities.emplace(ref->first);
}

void World::spawn_particle(ParticleType t, float x, float y)
{
	ZoneScoped;

	auto p = particles.emplace(t, x, y, 0);
	assert(p.second);

	IdPoolRef ref = p.first->first;
	spawned_particles.emplace(ref);
}

void World::create_entities() {
	ZoneScoped;
	campaign_entity_ids.clear();
	campaign_kills = {};
	entities.clear();
	train_queues.clear();
	strategy_ticks = 0;
	drawn = false;
	wonder_team = wonder_ticks = objective_team = objective_ticks = 0;
	standard_wonders = false;
	wonder_sites.clear();
	wonder_years = 0;
	campaign_has_enemies = false;
	gate_owners.assign(size_t(t.w) * t.h, 0);

	if (map_mode == 2 && campaign_loaded && !campaign_data.objects.empty()) {
		const bool authored = match_mode == MatchMode::Offline && campaign_data.roster_complete;
		const unsigned id_count = authored ? campaign::identity_count(map_index) : 0;
		bool valid_bindings = true;
		auto map_pc_unit = [this, authored](uint16_t id, EntityType &out, bool &is_res, bool &is_bld, bool &is_obj) -> bool {
			using E = EntityType;
			is_res = is_bld = is_obj = false;
			if (match_mode == MatchMode::Offline) {
				if (const auto *h = campaign::hero(id)) { out = h->type; return true; }
				if (map_index == 2 && id == 10) { out = E::discovery_site; is_obj = true; return true; }
				if (map_index == 14 && id == 282) { out = E::campaign_legion; return true; }
				if (map_index == 14 && id == 162) { out = E::syracuse_forum_flag; is_obj = true; return true; }
			}
			switch (id) {
			case 109: case 71: out = E::town_center; is_bld = true; return true;
			case 12: case 132: out = E::barracks; is_bld = true; return true;
			case 70: case 154: out = E::house; is_bld = true; return true;
			case 68: out = E::granary; is_bld = true; return true;
			case 103: case 105: out = E::storage_pit; is_bld = true; return true;
			case 84: case 116: out = E::market; is_bld = true; return true;
			case 50: out = E::farm; is_bld = true; return true;
			case 87: out = E::range; is_bld = true; return true;
			case 101: case 86: out = E::stable; is_bld = true; return true;
			case 104: out = E::temple; is_bld = true; return true;
			case 0: out = E::academy; is_bld = true; return true;
			case 49: out = E::siege; is_bld = true; return true;
			case 82: out = E::government; is_bld = true; return true;
			case 45: case 133: out = E::dock; is_bld = true; return true;
			case 79: case 199: case 69: case 278: case 236: case 380: case 383: out = E::tower; is_bld = true; return true;
			case 72: case 117: case 155: out = E::wall; is_bld = true; return true;
			case 276: out = E::wonder; is_bld = true; return true;
			case 83: case 119: case 120: case 122: case 123: case 124: case 251: case 293: out = E::villager; return true;
			case 73: case 74: out = E::melee1; return true;
			case 347: out = E::slinger; return true;
			case 75: case 76: case 77: case 282: out = E::swordsman; return true;
			case 4: case 5: case 6: out = E::archer; return true;
			case 41: out = E::chariot_archer; return true;
			case 25: out = E::elephant_archer; return true;
			case 39: case 281: case 237: out = E::horse_archer; return true;
			case 299: out = E::scout; return true;
			case 40: case 339: out = E::chariot; return true;
			case 37: case 38: case 283: case 62: case 233: case 375: case 376: case 381: out = E::cavalry; return true;
			case 338: out = E::camel; return true;
			case 46: case 345: out = E::war_elephant; return true;
			case 93: case 94: case 291: case 58: case 63: case 227: out = E::hoplite; return true;
			case 35: case 36: case 280: case 235: out = E::catapult; return true;
			case 11: case 279: out = E::ballista; return true;
			case 125: case 228: out = E::priest; return true;
			case 13: case 14: out = E::fishing_boat; return true;
			case 19: case 20: case 21: out = E::warship; return true;
			case 250: out = E::catapult_trireme; return true;
			case 277: out = E::juggernaught; return true;
			case 360: out = E::fire_galley; return true;
			case 17: case 18: out = E::transport_boat; return true;
			case 15: case 16: out = E::trade_boat; return true;
			case 59: out = E::berries; is_res = true; return true;
			case 66: out = E::gold; is_res = true; return true;
			case 102: out = E::stone; is_res = true; return true;
			case 65: case 384: case 262: out = E::gazelle; is_res = true; return true;
			case 48: case 90: out = E::elephant; is_res = true; return true;
			case 126: case 89: out = E::lion; is_res = true; return true;
			case 1: case 362: out = E::crocodile; is_res = true; return true;
			case 95: case 96: out = E::bird1; return true;
			case 52: case 53: case 260: case 263: case 370: out = E::fish; is_res = true; return true;
			case 159: case 10: out = E::artifact; is_obj = true; return true;
			case 158: case 163: out = E::ruins; is_obj = true; return true;
			// DAT class 14: four cacti and a dead-tree decoration carry no wood.
			case 164: case 165: case 166: case 169: case 343:
				if (authored) return false;
				out = desert_tree(id);
				is_res = true;
				return true;
			case 138: case 192:
				if (!authored) return false;
				[[fallthrough]];
			case 113: case 114: case 121: case 129: case 134: case 135: case 136: case 137: case 139: case 140:
			case 141: case 142: case 143: case 144: case 145: case 146: case 147: case 148: case 149: case 150:
			case 151: case 152: case 153: case 161: case 193: case 194:
			case 195: case 197: case 198: case 203: case 226: case 365: case 366: case 367: case 391:
			case 392: case 393: case 56:
				out = (id >= 365 || id <= 153) ? grass_tree(id) : desert_tree(id);
				is_res = true;
				return true;
			default: return false;
			}
		};
		unsigned age_cap_p1 = 4;
		{
			std::string low = campaign_briefing;
			for (char &ch : low) if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
			if (low.find("advance to the tool age") != std::string::npos ||
			    low.find("foraging") != std::string::npos ||
			    low.find("7 villagers") != std::string::npos)
				age_cap_p1 = 1;
			else if (low.find("advance to the bronze age") != std::string::npos)
				age_cap_p1 = 2;
			else if (low.find("advance to the iron age") != std::string::npos)
				age_cap_p1 = 3;
		}
		// One blocking resource per tile. Read the full PC forest, but place it
		// after play pieces so a tree never replaces a structure or traps a unit.
		std::vector<EntityType> forest;
		if (authored) forest.assign(size_t(t.w) * t.h, EntityType::max);
		size_t tree_count = 0;
		for (const auto &obj : campaign_data.objects) {
			if (obj.player >= players.size()) continue;
			EntityType et{};
			bool is_res = false, is_bld = false, is_obj = false;
			if (!map_pc_unit(obj.type, et, is_res, is_bld, is_obj)) continue;
			if (is_tree(et)) {
				if (authored) {
					forest[size_t(obj.y) * t.w + size_t(obj.x)] = et;
					continue;
				}
				if (++tree_count % std::max<size_t>(1, (t.w * t.h) / 5000) != 0) continue;
			}
			// A PC tile runs from n to n+1; our pathfinder centers it at n.
			// Keep building anchors unchanged for existing goal checks and saves.
			const int ix = authored && !is_bld ? int(obj.x) : std::clamp(int(std::round(obj.x)), 1, int(t.w) - 2);
			const int iy = authored && !is_bld ? int(obj.y) : std::clamp(int(std::round(obj.y)), 1, int(t.h) - 2);
			IdPoolRef placed = invalid_ref;
			if (is_res) {
				if (et == EntityType::fish && !is_water(Terrain::tile_type(t.tile_at(ix, iy)))) continue;
				if (et != EntityType::fish && t.is_obstructed(ix, iy)) continue;
				add_resource(et, float(ix), float(iy), et == EntityType::fish ? 12 : 0);
			} else if (is_obj) {
				if (et == EntityType::discovery_site || et == EntityType::syracuse_forum_flag)
					placed = add_objective(et, Player::gaia, obj.x, obj.y);
				else
					placed = add_objective(et, obj.player, float(ix), float(iy));
			} else if (is_bld) {
				if (can_place(et, ix, iy) || !t.is_obstructed(ix, iy)) {
					placed = add_building(et, obj.player, ix, iy);
					if (obj.player >= first_player_idx) {
						unsigned unlock = unlock_age(et);
						if (obj.player == 1) unlock = std::min(unlock, age_cap_p1);
						if (players[obj.player].development.age < unlock) players[obj.player].development.age = unlock;
					}
				}
			} else {
				placed = add_unit(et, obj.player,
				         authored ? std::max(0.f, obj.x - .5f) : obj.x,
				         authored ? std::max(0.f, obj.y - .5f) : obj.y, obj.angle);
				if (obj.player >= first_player_idx) {
					unsigned unlock = unlock_age(et);
					if (obj.player == 1) unlock = std::min(unlock, age_cap_p1);
					if (players[obj.player].development.age < unlock) players[obj.player].development.age = unlock;
				}
			}
			// Native 76 and 74 are individual Broad Swordsmen and Axemen.
			// Other troops of the same trainable line must not inherit their tier.
			if (authored && placed != invalid_ref &&
			    ((map_index == 47 && obj.player == 1 && obj.type == 76) ||
			     (map_index == 56 && obj.player == 2 && obj.type == 74))) {
				auto &actor = entities.at(placed);
				auto tier = actor.upgrades;
				tier.set(obj.type == 76 ? Upgrade::broad_sword : Upgrade::axeman);
				actor.apply_upgrades(tier);
			}
			if (id_count) {
				if (const auto *expected = campaign::identity_target(map_index, obj.uid)) {
					if (obj.type != expected->native_type || obj.player != expected->native_owner ||
					    et != expected->type || placed == invalid_ref ||
					    !campaign_entity_ids.emplace(obj.uid, placed).second) valid_bindings = false;
				}
			}
		}
		if (!valid_bindings || campaign_entity_ids.size() != id_count) campaign_entity_ids.clear();
		bool p1_alive = false;
		unsigned p1_team = first_player_idx < players.size() ? players[first_player_idx].init.team : 1u;
		for (const auto &kv : entities) {
			const Entity &ent = kv.second;
			if (ent.playerid == 1 && !is_objective(ent.type)) p1_alive = true;
			if (ent.playerid >= 2 && ent.playerid < players.size() && !is_objective(ent.type) &&
			    players[ent.playerid].init.team != p1_team)
				campaign_has_enemies = true;
		}
		if (p1_alive) {
			if (authored) {
				for (const auto &kv : entities) {
					const auto &e = kv.second;
					const auto x = unsigned(std::round(e.x)), y = unsigned(std::round(e.y));
					if (x < t.w && y < t.h) forest[y * t.w + x] = EntityType::max;
				}
				for (unsigned y = 0; y < t.h; ++y) for (unsigned x = 0; x < t.w; ++x) {
					const auto tree = forest[y * t.w + x];
					if (tree == EntityType::max || t.is_obstructed(x, y) ||
					    is_water(Terrain::tile_type(t.tile_at(x, y)))) continue;
					add_resource(tree, float(x), float(y), 0);
				}
			}
			if (authored && (!id_count || !campaign_entity_ids.empty())) {
				campaign::Kills start{uint8_t(map_index)};
				if (start.valid(map_index, players.size())) {
					campaign_kills = start;
					// PC scenario starting-age table: #38 P3 Post-Iron (4),
					// #46 P2 Iron (3). A building-only inference leaves #38
					// stuck in Bronze. No resources or technologies are granted.
					if (map_index == 38) players[3].development.age = 4;
					if (map_index == 46) players[2].development.age = 4;
				}
			}
			if (match_mode == MatchMode::Offline) {
				if (const auto *rule = campaign::rule(map_index); rule && rule->can_start({entities, players, &campaign_entity_ids, &campaign_kills})) {
					campaign_briefing = ui_language() == UiLanguage::Vietnamese ? rule->vi : rule->en;
					if (campaign::standard_mission(map_index) || campaign_kills.map == 38) standard_wonders = true;
				}
			}
			if (map_index==0) campaign_briefing="Săn thú · Phát triển làng đến 7 dân.";
			if (map_index==1) campaign_briefing="Hái quả · Xây kho chứa, kho lương và bến thuyền.";
			if (map_index==3 || map_index==59) campaign_briefing="Phát triển lên đời II.";

			for (unsigned i = first_player_idx; i < players.size(); ++i)
				if (!players[i].has_entities()) players[i].alive = false;
			update_fog();
			return;
		}
		campaign_entity_ids.clear();
		campaign_loaded = false;
		entities.clear();
		gate_owners.assign(size_t(t.w) * t.h, 0);
	}

	/*
	strategy:
	  place ellipsoid on map in centre that is enclosed completely by the map's dimensions, then scale to make it smaller
	  then place town centers along perimeter s.t. they are not too close to each other with random offset to make it look more organic
	*/

	double scale = 0.7;
	double eps_x = t.w * 0.5, eps_y = t.h * 0.5;
	long eps_hw = (long)(scale * t.w / 2), eps_hh = (long)(scale * t.h / 2);

	std::uniform_real_distribution<double> unif(0.0, 2.0 * M_PI);
	std::default_random_engine re(scn.seed);

	scale = 0.1;
	double angle_step = 2 * M_PI / std::max(1, non_gaia_players());
	double angle_jitter = angle_step * scale;
	double angle_offset = unif(re);

	scale = 0.1; // NOTE: this + ellipsoid position scale must be less than 1
	double x_jitter = scale * t.w, y_jitter = scale * t.h;

	std::uniform_real_distribution<double> unif_ang(-angle_jitter * 0.5, angle_jitter * 0.5);
	std::uniform_real_distribution<double> unif_jx(-x_jitter * 0.5, x_jitter * 0.5);
	std::uniform_real_distribution<double> unif_jy(-y_jitter * 0.5, y_jitter * 0.5);

	const double villager_radius = 4.0;
	std::vector<std::pair<int,int>> bases;
	const bool local_random = match_mode == MatchMode::Offline && map_mode == 1;
	bool changed_coast = false;

	std::array<unsigned,8> slots{0,1,2,3,4,5,6,7};
	std::vector<char> mainland; // PC terrain: largest connected dry landmass
	if (map_mode == 1) slots=starting_sectors(scn.seed,unsigned(non_gaia_players()));
	// create player stuff
	for (unsigned pid = first_player_idx; pid < this->players.size(); ++pid) {
		double angle = angle_offset + pid * angle_step + unif_ang(re);

		int t_x = (int)(eps_x + eps_hw * cos(angle) + unif_jx(re));
		int t_y = (int)(eps_y + eps_hh * sin(angle) + unif_jy(re));
		// Match terrain generation’s island assignment, even with fixed_start.
		if (map_mode == 0 && !pc_tiles.empty()) {
			// PC campaign terrain was authored for its own mission, not for these bases.
			// Keep every base on the largest landmass, so armies can walk to each other,
			// and spread the bases out instead of using fixed sectors.
			if (mainland.empty()) {
				mainland.assign(size_t(t.w) * t.h, 0);
				std::vector<int> comp(size_t(t.w) * t.h, -1);
				std::vector<unsigned> q;
				int main_id = -1;
				size_t main_n = 0;
				const int nb[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
				for (unsigned s = 0; s < t.w * t.h; ++s) {
					if (comp[s] >= 0 || !is_dry_land(Terrain::tile_type(t.tile_at(s % t.w, s / t.w)))) continue;
					comp[s] = int(s);
					q.assign(1, s);
					for (size_t i = 0; i < q.size(); ++i) {
						const int x = int(q[i] % t.w), y = int(q[i] / t.w);
						for (const auto &d : nb) {
							const int nx = x + d[0], ny = y + d[1];
							if (nx < 0 || ny < 0 || nx >= int(t.w) || ny >= int(t.h)) continue;
							const unsigned n = unsigned(ny) * t.w + unsigned(nx);
							if (comp[n] >= 0 || !is_dry_land(Terrain::tile_type(t.tile_at(nx, ny)))) continue;
							comp[n] = int(s);
							q.push_back(n);
						}
					}
					if (q.size() > main_n) { main_n = q.size(); main_id = int(s); }
				}
				for (size_t s = 0; s < comp.size(); ++s) mainland[s] = comp[s] == main_id;
			}
			// margin >= 8 keeps the 15x15 clearing test (-6..+8) inside the map.
			// Bases need room for a town center, barracks and their resources, so
			// demand a minimum spacing first and relax it only on cramped maps.
			const int margin = std::clamp(int(std::min(t.w, t.h)) / 10, 8, 14);
			long best = LONG_MIN;
			int best_x = t_x, best_y = t_y;
			for (int spacing : {18, 13, 9, 0}) {
				for (int y = margin; y < int(t.h) - margin; y += 2)
					for (int x = margin; x < int(t.w) - margin; x += 2) {
						if (!mainland[size_t(y) * t.w + x]) continue;
						int nearest = INT_MAX;
						for (const auto &b : bases) nearest = std::min(nearest, std::max(std::abs(b.first - x), std::abs(b.second - y)));
						if (nearest < spacing) continue;
						long score = 0;
						for (int yy = y-6; yy <= y+8; ++yy) for (int xx = x-6; xx <= x+8; ++xx) {
							if (!mainland[size_t(yy) * t.w + xx]) score -= 150;
							else if (t.h_at(xx, yy) != t.h_at(x, y)) score -= 4;
						}
						if (bases.empty()) score -= 3L * (std::abs(x - t_x) + std::abs(y - t_y));
						else score += 40L * nearest;
						if (score > best) { best = score; best_x = x; best_y = y; }
					}
				if (best != LONG_MIN) break;
			}
			t_x = best_x;
			t_y = best_y;
		} else if (!pc_tiles.empty() || non_gaia_players() > 4) {
			const auto &sector = map_sectors[slots.at(pid-first_player_idx)];
			int size = t.w/3, best = INT_MAX;
			// A 15x15 clearing fits even in the smallest sector. Search the
			// full interior rather than testing only its center on small maps.
			const int margin = std::clamp((size-2)/3,7,14);
			const int target_x = t_x, target_y = t_y;
			for (int y=sector[1]*size+margin; y<(sector[1]+1)*size-margin-1; y+=2)
				for (int x=sector[0]*size+margin; x<(sector[0]+1)*size-margin-1; x+=2) {
					int score = std::abs(x-target_x) + std::abs(y-target_y);
					int border=std::min({x,y,int(t.w)-1-x,int(t.h)-1-y});
					score+=30*std::max(0,17-border);
					for (int yy=y-6; yy<=y+8; ++yy) for (int xx=x-6; xx<=x+8; ++xx) {
						if (!is_dry_land(Terrain::tile_type(t.tile_at(xx,yy)))) score+=1000;
						if (t.h_at(xx,yy)!=t.h_at(x,y)) score+=4;
						if (!pc_tiles.empty() && pc_tiles[yy*t.w+xx]==10) score+=2;
					}
					if (score < best) { best=score; t_x=x; t_y=y; }
				}
		} else {
			t_x = std::clamp(t_x, 12, (int)t.w - 13);
			t_y = std::clamp(t_y, 12, (int)t.h - 13);
		}
		bases.emplace_back(t_x,t_y);
		// Leave one tile for shore transitions around every resource patch.
		for (int y=t_y-7; y<=t_y+9 && y<(int)t.h; ++y) for (int x=t_x-7; x<=t_x+9 && x<(int)t.w; ++x) {
			if (!pc_tiles.empty() && (pc_tiles[y*t.w+x]==14 || pc_tiles[y*t.w+x]==16))
				pc_tiles[y*t.w+x]=0;
			if (is_water(Terrain::tile_type(t.tile_at(x,y)))) {
				t.set({Terrain::tile_id(TileType::desert,(x*17+y*31)%9)}, {0}, x,y,1,1);
				changed_coast = true;
			}
		}

		if (!nomad_start()) add_building(EntityType::town_center, pid, t_x, t_y);

		// center t_x, t_y
		++t_x;
		++t_y;

		int mil_x = t_x - 5;
		int mil_y = t_y - 5;

		if (!nomad_start()) add_building(EntityType::barracks, pid, mil_x, mil_y);

		unsigned villagers = this->scn.villagers;
		double angle_villagers = 2 * M_PI / villagers;
		double angle_vilagers_offset = unif(re);

		double r = villager_radius;

		// place villagers around town center facing random directions
		for (unsigned j = 0; j < villagers; ++j) {
			angle = angle_vilagers_offset + j * angle_villagers;

			add_unit(
				EntityType::villager, pid,
				t_x + r * cos(angle), t_y + r * sin(angle),
				unif(re)
			);
		}

		// Give every base distinct gathering sites outside the starting buildings.
		// Vary which side has fruit without changing the distance to a first meal.
		int side = re()%2 ? 1 : -1;
		// The center is (t_x-1,t_y-1). Keep the local opening herd within
		// its radius-7 vision, clear of the villager ring and resource patches.
		for (int i=0; i<3; ++i) {
			if (local_random) add_resource(EntityType::gazelle, t_x+2+i, t_y+5-i, 0);
			else add_resource(EntityType::gazelle, t_x+3+i, t_y+6, 0);
		}
		add_unit(EntityType::bird1, Player::gaia, float(t_x + side * 4), float(t_y - 4), float(unif(re)));
		for (int i=0; i<6; ++i) add_berries(t_x+side*6+i%3-1, t_y+i/3);
		for (int i=0; i<4; ++i) {
			add_gold(t_x+i%2, t_y+side*6+i/2);
			add_stone(t_x-6*side+i%2, t_y+2+i/2);
		}
		for (int i=0; i<10; ++i) {
			add_resource(grass_tree(re()), t_x+4+i%4, t_y-6+i/4, 0);
			add_resource(grass_tree(re()), t_x-7+i%4, t_y+5+i/4, 0);
		}
	}

	if (changed_coast) t.refresh_shores();
	if (!pc_tiles.empty()) {
		for (unsigned y=0; y<t.h; ++y) for (unsigned x=0; x<t.w; ++x) {
			auto id = pc_tiles[y*t.w+x];
			if (id != 10 && id != 13 && id != 19 && id != 20) continue;
			if (!is_dry_land(Terrain::tile_type(t.tile_at(x,y)))) continue;
			// Sample dense forests to keep the simulation and initial network transfer bounded.
			if ((x*37+y*71+x*y*3)%std::max(1u,t.w*t.h/4500) != 0) continue;
			bool clearing = std::any_of(bases.begin(), bases.end(), [&](auto b) {
				return std::abs(b.first-(int)x)<9 && std::abs(b.second-(int)y)<9;
			});
			if (!clearing) add_resource((id == 10 || id==19) ? grass_tree(x+2*y) : desert_tree(x+2*y),x,y,0);
		}
	}
	// Fish and animals are passable; terrain obstruction alone cannot detect duplicates.
	std::vector<bool> fish_at(size_t(t.w)*t.h);
	for (unsigned i=0;i<t.w*t.h/90;++i) {
		unsigned x=2+re()%(t.w-4), y=2+re()%(t.h-4);
		if (is_water(Terrain::tile_type(t.tile_at(x,y))) && !t.is_obstructed(x,y) && !fish_at[y*t.w+x]) {
			add_resource(EntityType::fish,x,y,12);
			fish_at[y*t.w+x]=true;
		}
	}
	// Keep the three starting gazelles per base, but no extra herds or predators
	// inside the same ten-tile safe zone used by predator AI.
	auto near_base = [&](int x, int y) {
		return std::any_of(bases.begin(), bases.end(), [&](auto b) {
			int dx=b.first-x, dy=b.second-y;
			return dx*dx+dy*dy < 100;
		});
	};
	auto coast = [&](int x, int y) {
		auto tile = Terrain::tile_type(t.tile_at(x,y));
		return is_water(tile) || tile == TileType::water_desert;
	};
	unsigned reptiles=0;
	for (unsigned i=0;i<t.w*t.h/3 && reptiles<t.w/24;++i) {
		int x=2+re()%(t.w-4), y=2+re()%(t.h-4);
		if (!coast(x+1,y) && !coast(x-1,y) && !coast(x,y+1) && !coast(x,y-1)) continue;
		if (near_base(x,y) || !can_place(EntityType::wall,x,y)) continue; // One dry tile.
		add_resource(EntityType::crocodile,x,y,0);
		++reptiles;
	}
	// Scatter small, contested gathering sites and wildlife. can_place centers
	// a 2x2 footprint on its bottom-right tile, not its top-left tile.
	bool has_elephants = false;
	std::minstd_rand relocate(scn.seed ^ 0x5a17u);
	for (unsigned i = 0; i < t.w * t.h / 180; ++i) {
		int x = 3 + re() % (t.w - 6), y = 3 + re() % (t.h - 6);
		if (!can_place(EntityType::house, x+1, y+1)) continue;
		if (i%10 >= 6 && i%10 <= 8) {
			// The second elephant stands two tiles away. Retry blocked or unsafe
			// groups together, without shifting the RNG for subsequent resources.
			auto safe = [&] {
				if (near_base(x,y) || near_base(x+1,y) || near_base(x,y+1) || near_base(x+1,y+1)) return false;
				return i%10 != 7 || (!near_base(x+2,y) && can_place(EntityType::wall,x+2,y));
			};
			bool ok = safe();
			for (int attempt=0; !ok && attempt<8; ++attempt) {
				x = 3 + relocate() % (t.w - 6);
				y = 3 + relocate() % (t.h - 6);
				ok = can_place(EntityType::house,x+1,y+1) && safe();
			}
			if (!ok) continue;
		}
		if (i % 10 == 6) {
			for (int j = 0; j < 3; ++j)
				add_resource(EntityType::gazelle, float(x + j % 2), float(y + j / 2), 0);
			continue;
		}
		if (i % 10 == 7) {
			has_elephants = true;
			for (int j = 0; j < 2; ++j)
				add_resource(EntityType::elephant, float(x + j * 2), float(y), 0);
			continue;
		}
		if (i % 10 == 8) {
			add_resource(EntityType::lion, float(x), float(y), 0);
			if (i % 20 == 8) add_resource(EntityType::lion, float(x + 1), float(y + 1), 0);
			continue;
		}
		for (int j = 0; j < 4; ++j) {
			int px = x + j % 2, py = y + j / 2;
			switch (i % 10) {
			case 0: add_gold(px, py); break;
			case 1: add_stone(px, py); break;
			case 2: add_berries(px, py); break;
			default: add_resource(grass_tree(j), px, py, 0); break;
			}
		}
	}
	for (unsigned b = 0; b < std::max(4u, t.w / 18u); ++b) {
		float bx = float(4 + re() % (t.w - 8)), by = float(4 + re() % (t.h - 8));
		add_unit(EntityType::bird1, Player::gaia, bx, by, float(unif(re)));
	}
	// Place neutral artifacts and ruins on middle ground for Relic/Ruins victory.
	unsigned obj_placed = 0;
	for (unsigned k = 0; k < 24 && obj_placed < 4; ++k) {
		int ox = int(t.w / 4 + (re() % std::max(4u, t.w / 2)));
		int oy = int(t.h / 4 + (re() % std::max(4u, t.h / 2)));
		if (!can_place(EntityType::house, ox, oy)) continue;
		add_objective(obj_placed < 2 ? EntityType::artifact : EntityType::ruins, Player::gaia, float(ox), float(oy));
		++obj_placed;
	}
	// An initial water/forest roll can skip every elephant slot. Only
	// recover one pair when a clear strip exists, without consuming the
	// main RNG or forcing wildlife inside a base on small islands.
	if (local_random && !has_elephants) {
		for (int attempt = 0; attempt < 96; ++attempt) {
			int x = 3 + relocate() % (t.w - 6), y = 3 + relocate() % (t.h - 6);
			if (near_base(x,y) || near_base(x+2,y) || !can_place(EntityType::wall,x,y) ||
			    !can_place(EntityType::wall,x+1,y) || !can_place(EntityType::wall,x+2,y)) continue;
			add_resource(EntityType::elephant, x, y, 0);
			add_resource(EntityType::elephant, x+2, y, 0);
			break;
		}
	}
	update_fog();
}

void World::startup(UI_TaskInfo *info) {
	ZoneScoped;
	NetPkg pkg;

#ifdef BB_IOS
	if (!load_path.empty()) bb::diag::record(bb::diag::read_start);
#endif
	bool loaded = !load_path.empty() && load_game(load_path);
#ifdef BB_IOS
	if (!load_path.empty()) bb::diag::record(loaded ? bb::diag::read_ok : bb::diag::read_failed);
#endif
	if (!load_path.empty() && !loaded) {
		pkg.set_chat_text(invalid_ref, match_mode == MatchMode::Online ? tr("Không đọc được trận online. Hãy chọn ô khác hoặc tạo phòng mới.") : tr("Không đọc được trận đã lưu."));
		s->broadcast(pkg);
		throw std::runtime_error("Cannot load saved match");
	}

	// Camera views belong to this connection, not to saved player slots.
	// Continue skips create_players(), so set up live peers on both paths.
	views.clear();
	if (auto *host = dynamic_cast<Server *>(s)) {
		std::lock_guard<std::mutex> lk(host->m_peers);
		for (const auto &peer : host->peers)
			views.emplace(peer.second.ref, NetCamSet());
	}

	// announce server is starting
	pkg.set_start_game(NetStartGameType::announce);
	s->broadcast(pkg);

	pkg.set_scn_vars(scn);
	s->broadcast(pkg);

	if (loaded) {
		if (info) info->next("Loading saved game");
		// A resumed room uses today's seat claims, not disconnected peers from the save.
		if (match_mode == MatchMode::Online) {
			for (size_t i = first_player_idx; i < players.size(); ++i)
				players[i].type = scn.players[i].type = PlayerType::cpu;
		}
		for (auto kv : scn.owners) {
			if (kv.second >= first_player_idx && kv.second < players.size()) {
				players[kv.second].type = PlayerType::human;
				if (match_mode == MatchMode::Online) scn.players[kv.second].type = PlayerType::human;
			}
		}
		uint8_t base_fog = (scn.full_light || (scn.explored && !scn.fog_of_war)) ? 2 : scn.explored ? 1 : 0;
		if (player_fog.size() != players.size())
			player_fog.assign(players.size(), std::vector<uint8_t>(size_t(t.w) * t.h, base_fog));
		pkg.set_player_resize((uint16_t)scn.players.size());
		s->broadcast(pkg);
		for (unsigned i = 0; i < scn.players.size(); ++i)
			send_initial_player_data(i, scn.players[i]);
	} else {
		if (info) info->next("Creating terrain data");
		create_terrain();
		if (info) info->next("Creating players");
		create_players();
		if (info) info->next("Creating entities");
		create_entities();
	}

	// now send all entities to each client
	for (auto &kv : entities) {
		pkg.set_entity_add(kv.second);
		// TODO only send to clients that can see this entity
		s->broadcast(pkg);
	}

	// Send the full generated map, including partial chunks on the far edges.
	for (unsigned y = 0; y < t.h; y += Terrain::chunk_size) {
		for (unsigned x = 0; x < t.w; x += Terrain::chunk_size) {
			unsigned w = Terrain::chunk_size, h = Terrain::chunk_size;
			NetTerrainMod tm(fetch_terrain(x, y, w, h));

			pkg.set_terrain_mod(tm);
			s->broadcast(pkg);
		}
	}

	pkg.set_gamespeed(NetGamespeedType::increase, this->logic_gamespeed);
	s->broadcast(pkg);

	this->running = true;

	// start!
	if (info) info->next("Starting up");
	pkg.set_start_game(NetStartGameType::now);
	s->broadcast(pkg);

	send_resources();
	send_scores();
	push_hud_sync();
	push_fog_sync();
#ifdef BB_IOS
	bb::diag::record(bb::diag::first_hud);
#endif

	if (info) info->dispose();
}

void World::send_gameticks(unsigned n) {
	ZoneScoped;
	if (!n)
		return;

	NetPkg pkg;
	pkg.set_gameticks(n);
	s->broadcast(pkg);
}

std::optional<unsigned> World::ref2idx(IdPoolRef ref) const noexcept {
	for (auto kv : scn.owners)
		if (kv.first == ref)
			return kv.second;

	return std::nullopt;
}

void World::eventloop(IServer &s, UI_TaskInfo *info) {
	ZoneScoped;

	this->s = &s;
	startup(info);

	auto last = std::chrono::steady_clock::now();
	double dt = 0;

	while (s.is_running() && !gameover) {
		// recompute as logic_gamespeed may change
		double interval_inv = logic_gamespeed * World::gamespeed_step * DEFAULT_TICKS_PER_SECOND;
		double interval = 1 / std::max(0.01, interval_inv);

		auto now = std::chrono::steady_clock::now();
		std::chrono::duration<double> elapsed = now - last;
		last = now;
		dt += elapsed.count();

		size_t steps = (size_t)(dt * interval_inv);

		pump_events();

		if (running) {
			if (!gameover)
				send_gameticks(steps);

			// do steps
			for (; steps && !gameover; --steps)
				tick();
		}

		push_events();

		dt = fmod(dt, interval);
		unsigned us = !steps ? (unsigned)(interval * 1000 * 1000) : 0;

		if (us > 500)
			std::this_thread::sleep_for(std::chrono::microseconds(us));
	}
}

}
