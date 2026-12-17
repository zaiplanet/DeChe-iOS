#pragma once

#include <cstdint>
#include <idpool.hpp>
#include <optional>

#include "../engine/audio.hpp"

#include "entity_info.hpp"

namespace aoe {

enum class EntityState {
	alive,
	dying,
	decaying,
	attack,
	attack_follow,
	moving,
	constructing, // building placed but not finished yet
	garrisoned,   // boarded inside a transport ship
};

enum class UnitStance : uint8_t {
	aggressive,
	defensive,
	stand_ground,
};

enum class EntityTaskType {
	move,
	infer, // use context to determine task
	attack,
	train_unit,
	build, // place a building (or help building one) with a villager
	advance, equip, upgrade,
	repair, // append only: keep existing task IDs on the wire
};

// PC Trade lesson: wood is the default; both DAT units 15/16 carry 20.
enum class TradeGood : uint8_t { wood, food, stone };
struct TradeStatus {
	TradeGood good = TradeGood::wood;
	uint16_t gold = 0; // in transit, not yet in the stockpile
	Resources price() const noexcept {
		switch (good) {
		case TradeGood::food: return {0,20,0,0};
		case TradeGood::stone: return {0,0,0,20};
		default: return {20,0,0,0};
		}
	}
};

class Entity;

class EntityView final {
public:
	IdPoolRef ref;
	EntityType type; // TODO remove this and use stats.type

	unsigned playerid;
	float x, y, angle;

	// TODO add ui info
	unsigned subimage;
	EntityState state;
	bool xflip;

	EntityStats stats;

	EntityView();
	EntityView(const Entity&);
};
class EntityTask final {
public:
	EntityTaskType type;
	IdPoolRef ref1, ref2;
	uint32_t x, y;
	unsigned info_type, info_value;

	// TODO use floating point number x,y
	// move to area
	EntityTask(IdPoolRef ref, uint32_t x, uint32_t y);
	EntityTask(EntityTaskType type, IdPoolRef ref1, IdPoolRef ref2);
	// train unit
	EntityTask(IdPoolRef ref, EntityType t);
	// place building t at tile x,y with villager ref
	EntityTask(IdPoolRef ref, EntityType t, uint32_t x, uint32_t y);
};

class WorldView;
enum class Upgrade : unsigned {
	wall,tower,domestication,plow,irrigation,wood,gold,stone,wheel,nobility,engineering,architecture,
	med_wall,fortified_wall,sentry_tower,guard_tower,ballista_tower,
	artisanship,craftsmanship,coinage,siege_craft,
	writing,logistics,aristocracy,ballistics,alchemy,
	axeman,broad_sword,long_sword,legion,
	improved_bow,composite_bow,heavy_horse_archer,
	scythe_chariot,heavy_cavalry,cataphract,armored_elephant,
	phalanx,centurion,
	heavy_catapult,helepolis,
	fishing_ship,war_galley,trireme,juggernaught,heavy_transport,merchant_ship,
	tool_working,metal_working,metallurgy,
	inf_armor1,inf_armor2,inf_armor3,
	arch_armor1,arch_armor2,arch_armor3,
	cav_armor1,cav_armor2,cav_armor3,
	bronze_shield,iron_shield,tower_shield,
	astrology,mysticism,polytheism,afterlife,monotheism,fanaticism,medicine,jihad,martyrdom,
	legacy_no_research, // v1.0.104 and older serialize 71 for no active project.
	short_sword,massive_catapult,catapult_trireme, // Append: preserve existing save and wire IDs.
	count
};
static_assert(unsigned(Upgrade::count) <= 128);
static_assert(unsigned(Upgrade::legacy_no_research) == 71);
constexpr bool is_upgrade(Upgrade u) { return u < Upgrade::count && u != Upgrade::legacy_no_research; }
constexpr unsigned research_id(Upgrade u) { return unsigned(is_upgrade(u) ? u : Upgrade::legacy_no_research); }
constexpr Upgrade research_from_id(unsigned id) { return is_upgrade(Upgrade(id)) ? Upgrade(id) : Upgrade::count; }

struct TechMask {
	uint64_t lo = 0, hi = 0;
	constexpr bool has(Upgrade u) const noexcept {
		unsigned k = unsigned(u);
		return k < 64 ? ((lo >> k) & 1ULL) != 0 : ((hi >> (k - 64)) & 1ULL) != 0;
	}
	constexpr void set(Upgrade u) noexcept {
		unsigned k = unsigned(u);
		if (k < 64) lo |= 1ULL << k;
		else if (k < 128) hi |= 1ULL << (k - 64);
	}
	constexpr bool operator==(const TechMask &b) const noexcept { return lo == b.lo && hi == b.hi; }
	constexpr bool operator!=(const TechMask &b) const noexcept { return lo != b.lo || hi != b.hi; }
};

class Entity final {
public:
	IdPoolRef ref;
	EntityType type;

	unsigned playerid;
	float x, y, angle;

	IdPoolRef target_ref; // if == invalid_ref, use target_x,target_y
	float target_x, target_y;

	float subimage;
	EntityState state;
	bool xflip, autotask;

	// Local simulation only. Clients receive positions and deposited balances.
	Resources cargo;
	TradeGood trade_good = TradeGood::wood;
	TradeStatus trade_status() const noexcept { return {trade_good, uint16_t(cargo.gold)}; }
	TechMask upgrades{};
	UnitStance stance = UnitStance::aggressive;
	float anchor_x = 0, anchor_y = 0;
	unsigned tier_hp(const TechMask &tech) const;
	unsigned reload_ms() const;
	float movement_speed() const;
	void apply_upgrades(const TechMask &learned);
	bool has(Upgrade u) const noexcept { return upgrades.has(u); }
	unsigned melee_armor() const noexcept;
	unsigned pierce_armor() const noexcept;
	unsigned attack_range(const Entity *target = nullptr) const;
	// V4 already saves work_credit. Gatherers accumulate work; priests instead
	// count down missing faith in tenths of a point * simulation ticks/sec.
	unsigned work_credit = 0, build_ticks = 0, food_left = 0, cooldown = 0;
	unsigned convert_progress = 0;
	uint8_t bonus_range = 0;
	float bonus_speed = 0.f;
	std::string civ_tag;
	std::vector<IdPoolRef> passengers;
	IdPoolRef boarded_in = invalid_ref;
	bool unload_pending = false;
	float unload_x = 0, unload_y = 0;
	bool can_farm(const Entity &site) const {
		return is_worker(type) && site.type==EntityType::farm && site.playerid==playerid &&
		       site.state==EntityState::alive && site.food_left;
	}
	bool can_board(const Entity &ship) const noexcept {
		return is_alive() && !is_garrisoned() && !is_building() && !is_resource(type) && !is_boat(type) &&
		       type!=EntityType::bird1 && (!is_objective(type) || (type==EntityType::artifact && playerid!=0)) &&
		       ship.type==EntityType::transport_boat &&
		       ship.playerid==playerid && ship.is_alive();
	}
	bool can_heal(const Entity &mate, bool allied = false) const noexcept {
		return is_conversion_unit(type) && mate.ref != ref && (mate.playerid == playerid || allied) &&
		       mate.playerid != 0 && mate.is_alive() && !mate.is_garrisoned() && !is_boat(mate.type) &&
		       (is_worker(mate.type) || is_soldier(mate.type)) && mate.stats.hp < mate.stats.maxhp;
	}
	bool can_convert(const Entity &other, bool allied) const noexcept {
		if (!is_conversion_unit(type) || work_credit || allied || !other.playerid || other.playerid == playerid ||
		    !other.is_alive() || other.is_garrisoned() || other.is_constructing()) return false;
		if (other.is_building()) {
			return has(Upgrade::monotheism) && other.type != EntityType::town_center &&
			       other.type != EntityType::wonder && other.type != EntityType::wall && other.type != EntityType::gate;
		}
		if (is_conversion_unit(other.type)) return has(Upgrade::monotheism);
		return is_worker(other.type) || is_soldier(other.type) || is_boat(other.type);
	}
	bool can_trade(const Entity &dock) const noexcept {
		return type==EntityType::trade_boat && playerid && dock.type==EntityType::dock &&
		       dock.playerid && dock.is_alive() && !dock.is_constructing();
	}
	IdPoolRef drop = invalid_ref;
	bool delivering() const { return type != EntityType::trade_boat && drop != invalid_ref; }
	bool gather_tick(EntityType resource);
	void load_cargo(WorldView&, const Resources &amount, bool exhausted);

	EntityStats stats;

	Entity(IdPoolRef ref);
	Entity(IdPoolRef ref, EntityType type, unsigned playerid, float x, float y, float angle=0.0f, EntityState state=EntityState::alive);
	// resource only
	Entity(IdPoolRef ref, EntityType type, float x, float y, unsigned subimage);

	Entity(const EntityView &ev);

	friend bool operator<(const Entity &lhs, const Entity &rhs) noexcept {
		return lhs.ref < rhs.ref;
	}

	friend bool operator==(const Entity &lhs, const EntityType type) noexcept {
		return lhs.is_type(type);
	}

	friend bool operator==(const Entity &lhs, unsigned playerid) noexcept {
		return lhs.playerid == playerid;
	}

	constexpr bool is_type(EntityType type) const noexcept {
		if (this->type == type)
			return true;

		if (is_resource(type)) {
			if (is_tree(type) && is_tree(this->type))
				return true;
		}

		return false;
	}

	bool is_building() const {
		return aoe::is_building(type);
	}

	constexpr bool is_constructing() const noexcept {
		return state == EntityState::constructing;
	}

	/** A villager of the same player helping to finish this building. */
	bool can_build(const Entity &bld) const noexcept {
		return is_worker(type) && aoe::is_building(bld.type) && bld.is_constructing() && bld.playerid == playerid;
	}

	bool die() noexcept;
	void decay() noexcept;

	bool tick(WorldView&) noexcept;
	bool hit(WorldView&, Entity &aggressor) noexcept;

	unsigned get_atk(const EntityStats &stats) noexcept;

	constexpr bool is_attacking() const noexcept {
		return state == EntityState::attack || state == EntityState::attack_follow;
	}

	constexpr bool is_garrisoned() const noexcept {
		return state == EntityState::garrisoned;
	}

	constexpr bool is_alive() const noexcept {
		return state != EntityState::dying && state != EntityState::decaying;
	}

	bool task_repair(const Entity&) noexcept;
	bool task_cancel(bool user=false) noexcept;

	bool task_move(float x, float y) noexcept;
	bool task_attack(Entity&, bool allied = false) noexcept;
	/** ensure specified type can be trained at this entity. */
	bool task_train_unit(EntityType) noexcept;

	int sfxtick() const noexcept;
	const EntityBldInfo &bld_info() const;
	const EntityImgInfo &img_info() const;

	bool imgtick(unsigned n) noexcept;
	bool in_range(const Entity&, bool allied = false) const noexcept;
private:
	void reset_anim() noexcept;
	bool set_state(EntityState) noexcept;
	bool try_state(EntityState) noexcept;
	friend class WorldView;
	std::vector<std::pair<int,int>> route;
	int goal_x = -1, goal_y = -1;
	bool move(WorldView&, const Entity *target = nullptr) noexcept;
	bool attack(WorldView&) noexcept;

	/* Compute facing angle and return euclidean distance. */
	float lookat(float x, float y) noexcept;

	void set_type(EntityType type, bool resethp=false);
};


}
