#pragma once

#include <cstdint>

#include <atomic>
#include <string>
#include <vector>
#include <optional>
#include <map>
#include <deque>
#include <array>

#include <mutex>
#include <set>

#include "world/terrain.hpp"
#include "world/pc_rules.hpp"

#include <idpool.hpp>

#include "world/entity_info.hpp"
#include "world/particle.hpp"
#include "world/resources.hpp"

#include "world/game/game_settings.hpp"
#include "world/entity.hpp"
#include "world/pc_ai.hpp"

#include "engine/audio.hpp"

namespace aoe {


class PlayerAchievements final {
public:
	// too lazy to check if smaller types will fit, this should be fine.
	uint32_t kills, losses, razings;
	size_t military_size;
	bool largest_army, largest_population, most_explored, most_conversions, all_objectives;
	unsigned team;
	uint32_t military_score;

	uint64_t food, wood, stone, gold;
	int64_t tribute;
	size_t villager_count, unit_count;
	size_t explored_tiles, explored_max;
	int32_t economy_score;

	uint32_t conversions, converted;
	uint32_t temples, ruins, artifacts;
	uint32_t religion_score;

	unsigned technologies;
	bool most_technologies;
	bool bronze_first, iron_first;
	uint32_t technology_score;

	unsigned wonders;
	unsigned char age;

	bool alive;
	int64_t score;

	int64_t recompute() noexcept;
	bool same_score_packet(const PlayerAchievements &) const noexcept;
};

class PlayerView;

static_assert(sizeof(pc::techs)/sizeof(pc::Tech)==unsigned(Upgrade::count));

constexpr EntityType lab_for(Upgrade u) {
	using U = Upgrade; using E = EntityType;
	if (u == U::short_sword) return E::barracks;
	if (u == U::massive_catapult) return E::siege;
	if (u == U::catapult_trireme) return E::dock;
	if (u <= U::tower || (u >= U::med_wall && u <= U::ballista_tower)) return E::granary;
	if (u <= U::wheel || (u >= U::artisanship && u <= U::siege_craft)) return E::market;
	if (u <= U::architecture || (u >= U::writing && u <= U::alchemy)) return E::government;
	if (u >= U::axeman && u <= U::legion) return E::barracks;
	if (u >= U::improved_bow && u <= U::heavy_horse_archer) return E::range;
	if (u >= U::scythe_chariot && u <= U::armored_elephant) return E::stable;
	if (u >= U::phalanx && u <= U::centurion) return E::academy;
	if (u >= U::heavy_catapult && u <= U::helepolis) return E::siege;
	if (u >= U::fishing_ship && u <= U::merchant_ship) return E::dock;
	if (u >= U::tool_working && u <= U::tower_shield) return E::storage_pit;
	return E::temple;
}

constexpr Upgrade prerequisite_upgrade(Upgrade u) {
	using U = Upgrade;
	switch (u) {
	case U::plow: return U::domestication;
	case U::irrigation: return U::plow;
	case U::med_wall: return U::wall;
	case U::fortified_wall: return U::med_wall;
	case U::sentry_tower: return U::tower;
	case U::guard_tower: return U::sentry_tower;
	case U::ballista_tower: return U::guard_tower;
	case U::artisanship: return U::wood;
	case U::craftsmanship: return U::artisanship;
	case U::coinage: return U::gold;
	case U::siege_craft: return U::stone;
	case U::short_sword: return U::axeman;
	case U::broad_sword: return U::short_sword;
	case U::long_sword: return U::broad_sword;
	case U::legion: return U::long_sword;
	case U::composite_bow: return U::improved_bow;
	case U::heavy_horse_archer: return U::arch_armor3;
	case U::scythe_chariot: return U::wheel;
	case U::massive_catapult: return U::heavy_catapult;
	case U::helepolis: return U::craftsmanship;
	case U::cataphract: return U::heavy_cavalry;
	case U::armored_elephant: return U::iron_shield;
	case U::centurion: return U::phalanx;
	case U::trireme: return U::war_galley;
	case U::catapult_trireme: return U::trireme;
	case U::juggernaught: return U::catapult_trireme;
	case U::metal_working: return U::tool_working;
	case U::metallurgy: return U::metal_working;
	case U::inf_armor2: return U::inf_armor1;
	case U::inf_armor3: return U::inf_armor2;
	case U::arch_armor2: return U::arch_armor1;
	case U::arch_armor3: return U::arch_armor2;
	case U::cav_armor2: return U::cav_armor1;
	case U::cav_armor3: return U::cav_armor2;
	case U::iron_shield: return U::bronze_shield;
	case U::tower_shield: return U::iron_shield;
	default: return U::count;
	}
}

// Trainable at the correct age only after the PC unlock effect's
// additional prerequisites (DAT techs 9, 59, 64, 68 and 118).
constexpr Upgrade training_technology(EntityType t) {
	if (t == EntityType::chariot || t == EntityType::chariot_archer) return Upgrade::wheel;
	if (t == EntityType::fire_galley) return Upgrade::war_galley;
	if (t == EntityType::catapult_trireme) return Upgrade::catapult_trireme;
	if (t == EntityType::swordsman) return Upgrade::short_sword;
	return Upgrade::count;
}

struct TechnologyJob {
	Upgrade upgrade = Upgrade::count;
	unsigned seconds = 0;
};

struct Development {
	TechMask completed{};
	Upgrade project=Upgrade::count;
	IdPoolRef lab=invalid_ref;
	// The old single slot still holds age/gear or a project from a legacy save.
	std::map<IdPoolRef, TechnologyJob> jobs;
	unsigned technology_remaining(Upgrade u) const {
		if (!is_upgrade(u)) return 0;
		if (project == u && seconds) return seconds;
		for (const auto &entry : jobs)
			if (entry.second.upgrade == u) return entry.second.seconds;
		return 0;
	}
	bool busy(IdPoolRef ref, EntityType type) const {
		if (jobs.count(ref)) return true;
		if (!seconds) return false;
		if (lab != invalid_ref) return lab == ref;
		// Legacy age/gear saves do not identify the source building.
		return project == Upgrade::count &&
		       type == (equipping ? EntityType::storage_pit : EntityType::town_center);
	}
	bool learned(Upgrade u) const {
		// Before Short Sword had its own bit, saved matches could already
		// have upgraded swordsmen. Keep their unlock and place in the chain.
		if (u == Upgrade::short_sword && (completed.has(Upgrade::broad_sword) ||
		    completed.has(Upgrade::long_sword) || completed.has(Upgrade::legion))) return true;
		return completed.has(u);
	}
	bool permits(EntityType t) const {
		if (t == EntityType::tower) return learned(Upgrade::tower);
		if (t == EntityType::wall || t == EntityType::gate) return learned(Upgrade::wall);
		const Upgrade pre = training_technology(t);
		return pre == Upgrade::count || learned(pre);
	}
	Upgrade missing_upgrade(Upgrade u) const {
		const Upgrade pre = prerequisite_upgrade(u);
		if (pre != Upgrade::count && !learned(pre)) return pre;
		if (u == Upgrade::ballista_tower && !learned(Upgrade::ballistics)) return Upgrade::ballistics;
		if (u == Upgrade::massive_catapult && !learned(Upgrade::siege_craft)) return Upgrade::siege_craft;
		if (u == Upgrade::juggernaught && !learned(Upgrade::engineering)) return Upgrade::engineering;
		if (u == Upgrade::centurion && !learned(Upgrade::aristocracy)) return Upgrade::aristocracy;
		if (u == Upgrade::legion && !learned(Upgrade::fanaticism)) return Upgrade::fanaticism;
		if (u == Upgrade::cataphract && !learned(Upgrade::metallurgy)) return Upgrade::metallurgy;
		if (u == Upgrade::scythe_chariot && !learned(Upgrade::nobility)) return Upgrade::nobility;
		return Upgrade::count;
	}
	bool can_learn(Upgrade u) const {
		return is_upgrade(u) && !learned(u) && age >= pc::techs[unsigned(u)].age &&
		       !technology_remaining(u) && missing_upgrade(u) == Upgrade::count;
	}
	Resources price(Upgrade u) const {
		const auto &t=pc::techs[unsigned(u)];
		return Resources(t.wood,t.food,t.gold,t.stone);
	}
	unsigned age = 1, gear = 0, seconds = 0;
	bool equipping = false;
	bool available(bool equipment) const {
		return !seconds && (equipment ? gear + 1 < age : age < 4);
	}
	Resources cost(bool equipment) const {
		if (equipment) return Resources(0, 0, 35 * (gear + 1), 20 * (gear + 1));
		if (!age || age >= 4) return {};
		const auto &next = pc::ages[age-1];
		return Resources(0, next.food, next.gold, 0);
	}
};

class Player final {
public:
	PlayerSetting init;
	Resources res;
	Development development;
	Resources yield_credit;
private:
	friend class World;
	friend class WorldView;
	friend class Server;
	PlayerAchievements achievements;
	std::set<IdPoolRef> entities;
public:
	uint64_t explored_max;
	bool alive;
	PlayerType type;
	// Local skirmish preferences only; relearn from the installed pack on resume.
	std::optional<pc_ai::Profile> ai_profile;

	static constexpr unsigned gaia = 0;

	Player(const PlayerSetting&, size_t explored_max);

	PlayerView view() const noexcept;

	PlayerAchievements get_score() noexcept;

	bool has_entities() const noexcept {
		return !entities.empty();
	}

	void killed_unit();
	void killed_building();
	void lost_entity(IdPoolRef, bool update_score=true);
	void new_entity(Entity&);

	void tick(WorldView&);
private:
	void tick_autotask(WorldView&);
};

class PlayerView final {
public:
	PlayerSetting init;
	Resources res;
	uint32_t military;
	int32_t economy = 0;
	uint32_t kills = 0, losses = 0, razings = 0, religion = 0, tech = 0;
	int64_t score;
	unsigned age;
	bool alive;

	PlayerView(const PlayerSetting &ps) : init(ps), res(ps.res), military(0), score(0), age(1), alive(true) {}
};

struct ProductionStatus {
	unsigned queued = 0, seconds = 0;
	std::deque<EntityType> units;
};

struct NetQueueEntry {
	IdPoolRef bld = invalid_ref;
	uint16_t seconds = 0;
	std::vector<EntityType> units;
};

struct NetHudState {
	Development dev{};
	std::array<uint8_t, 9> ages{1,1,1,1,1,1,1,1,1};
	std::array<TechMask, 9> techs{};
	uint8_t age_blds = 0, gamespeed = 4;
	uint8_t map_mode = 0, random_map = 3, random_size = 1, map_size = 50, difficulty = 1, pace = 1;
	uint16_t wonder_team = 0, wonder_sec = 0, objective_team = 0, objective_sec = 0;
	std::vector<NetQueueEntry> queues;
	std::map<IdPoolRef, UnitStance> stances;
	std::map<IdPoolRef, uint16_t> cargos;
	std::map<IdPoolRef, uint16_t> farms;
	std::string mission_brief;
	std::map<IdPoolRef, TradeStatus> trades;
	TradeStatus trade_status(IdPoolRef ref) const {
		auto it = trades.find(ref);
		return it != trades.end() ? it->second : TradeStatus{};
	}

	ProductionStatus production(IdPoolRef ref) const;
	UnitStance stance(IdPoolRef ref) const;
	unsigned cargo(IdPoolRef ref) const;
	unsigned farm(IdPoolRef ref) const;
};

class GameView;
struct NetPlayerScore;
class LocalClient;

enum class GameMod {
	terrain = 1 << 0,
	entities = 1 << 1,
	players = 1 << 2,
	particles = 1 << 3,
	hud = 1 << 4,
	fog = 1 << 5,
};

/**
 * Client side game state. Some vars are duplicated from World,
 * but may be slightly altered as the client has little control over their internal state.
 */
class Game final {
	std::mutex m;
	Terrain t;
	std::vector<PlayerView> players;
	// no IdPool as we have no control over IdPoolRefs: the server does
	std::set<Entity> entities;
	std::set<IdPoolRef> entities_spawned;
	std::vector<EntityView> entities_killed;
	std::vector<EntityView> entities_built; // construction finished
	std::vector<EntityView> entities_hurt;  // lost hit points
	// no IdPool as we have no control over IdPoolRefs: the server does
	std::set<Particle> particles;
	std::set<IdPoolRef> particles_spawned;
	NetHudState hud;
	std::vector<uint8_t> fog;
	unsigned modflags, ticks;
	unsigned team_won;
	friend GameView;
	friend LocalClient;
public:
	std::atomic<bool> running;

	Game();

	void tick(unsigned n);

	void resize(const ScenarioSettings &scn);
	void terrain_create();
	void terrain_set(const std::vector<uint16_t> &tiles, const std::vector<uint8_t> &hmap, unsigned x, unsigned y, unsigned w, unsigned h);

	void set_players(const std::vector<PlayerSetting>&);
	void set_player_score(unsigned idx, const NetPlayerScore&);
	void set_player_resources(unsigned idx, const Resources &res);
	void set_lobby_map(unsigned a, unsigned b);
	void set_hud(const NetHudState&);
	void set_fog(std::vector<uint8_t>&&);

	void player_died(unsigned);

	void entity_add(const EntityView &ev);
	void entity_spawn(const EntityView &ev);
	bool entity_kill(IdPoolRef);
	void entity_update(const EntityView &ev);

	void entities_set(std::set<Entity> &&ent);

	void particle_spawn(const Particle &p);

	void gameover(unsigned team) noexcept;
	unsigned winning_team() noexcept;

	std::optional<PlayerView> try_pv(unsigned);
	PlayerView pv(unsigned);
private:
	void imgtick(unsigned n);
};

class GameView final {
public:
	Terrain t;
	std::set<Entity> entities;
	std::set<IdPoolRef> entities_spawned;
	std::vector<EntityView> entities_killed;
	std::vector<EntityView> entities_built; // construction finished
	std::vector<EntityView> entities_hurt;  // lost hit points
	std::set<Particle> particles;
	std::set<IdPoolRef> particles_spawned;
	std::vector<PlayerView> players;
	std::vector<unsigned> players_died;
	NetHudState hud;
	std::vector<uint8_t> fog;

	GameView();

	bool try_read(Game&, bool reset=true);

	Entity *try_get(IdPoolRef) noexcept;
	Entity &get(IdPoolRef);
};

}
