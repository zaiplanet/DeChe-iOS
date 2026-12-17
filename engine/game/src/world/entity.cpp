#include "classic_cheats.hpp"
#include "../game.hpp"

#include <array>

#include <cmath>

#include "../debug.hpp"

#include "../server.hpp"
#include "repair.hpp"
#include "entity_info.hpp"
#include "carcass.hpp"
#include "pc_campaign_heroes.hpp"
#include "pc_sounds.hpp"

namespace aoe {

EntityView::EntityView() : ref(invalid_ref), type(EntityType::town_center), playerid(0), x(0), y(0), angle(0), subimage(0), state(EntityState::alive), xflip(false), stats(entity_info.at((unsigned)type)) {}

EntityView::EntityView(const Entity &e) : ref(e.ref), type(e.type), playerid(e.playerid), x(e.x), y(e.y), angle(e.angle), subimage(e.subimage), state(e.state), xflip(e.xflip), stats(e.stats) {}

Entity::Entity(IdPoolRef ref) : ref(ref), type(EntityType::town_center), playerid(0), x(0), y(0), angle(0), target_ref(invalid_ref), target_x(0), target_y(0), subimage(0), state(EntityState::alive), xflip(false), autotask(false), stats(entity_info.at((unsigned)type)) {}

Entity::Entity(IdPoolRef ref, EntityType type, unsigned playerid, float x, float y, float angle, EntityState state) : ref(ref), type(type), playerid(playerid), x(x), y(y), angle(angle), target_ref(invalid_ref), target_x(0), target_y(0), subimage(0), state(state), xflip(false), autotask(false), stats(entity_info.at((unsigned)type)) {}

Entity::Entity(IdPoolRef ref, EntityType type, float x, float y, unsigned subimage) : ref(ref), type(type), playerid(0), x(x), y(y), angle(0), target_ref(invalid_ref), target_x(0), target_y(0), subimage(subimage), state(EntityState::alive), xflip(false), autotask(false), stats(entity_info.at((unsigned)type)) {}

Entity::Entity(const EntityView &ev) : ref(ev.ref), type(ev.type), playerid(ev.playerid), x(ev.x), y(ev.y), angle(ev.angle), target_ref(invalid_ref), target_x(0), target_y(0), subimage(ev.subimage), state(ev.state), xflip(ev.xflip), autotask(false), stats(ev.stats) {}

bool Entity::die() noexcept {
	if (!is_alive())
		return false;

	stats.hp = 0;
	// prevent endless dying buildings
	set_state(is_building() ? EntityState::decaying : EntityState::dying);

	return true;
}

void Entity::decay() noexcept {
	set_state(EntityState::decaying);
}

void Entity::reset_anim() noexcept {
	subimage = 0;
	imgtick(0); // fix face depending on angle
}

bool Entity::set_state(EntityState s) noexcept {
	EntityState old = state;

	state = s;
	reset_anim();

	return old != s;
}

bool Entity::try_state(EntityState s) noexcept {
	if (state == s)
		return false;

	state = s;
	reset_anim();

	return true;
}

template<typename T> constexpr int signum(T v) {
	return v > 0 ? 1 : v < 0 ? -1 : 0;
}

float Entity::lookat(float x, float y) noexcept {
	float dx = x - this->x, dy = y - this->y;
	// compute angle and make sure it's always positive
	angle = fmodf(atan2(dy, dx) + 2 * M_PI, 2 * M_PI);
	return sqrt(dx * dx + dy * dy);
}

// Evaluate the target unit before applying civ multipliers. Flat increments
// after a multiplier would leave e.g. a trained Centurion with different HP
// from a Hoplite upgraded to the same tier.
unsigned Entity::tier_hp(const TechMask &tech) const {
	using E = EntityType;
	using U = Upgrade;
	unsigned hp = entity_info.at(unsigned(type)).hp;
	if (is_campaign_hero(type)) return hp;
	switch (type) {
	case E::melee1: if (tech.has(U::axeman)) hp = 50; break;
	case E::swordsman:
		if (tech.has(U::legion)) hp = 160;
		else if (tech.has(U::long_sword)) hp = 80;
		else if (tech.has(U::broad_sword)) hp = 70;
		if (civ_tag == "Choson" && (tech.has(U::long_sword) || tech.has(U::legion))) hp += 80;
		break;
	case E::archer:
		if (tech.has(U::composite_bow)) hp = 45;
		else if (tech.has(U::improved_bow)) hp = 40;
		break;
	case E::horse_archer: if (tech.has(U::heavy_horse_archer)) hp = 90; break;
	case E::chariot: if (tech.has(U::scythe_chariot)) hp = 120; break;
	case E::catapult: if (tech.has(U::massive_catapult)) hp = 150; break;
	case E::cavalry: if (tech.has(U::cataphract)) hp = 180; break;
	case E::hoplite: if (tech.has(U::centurion)) hp = 160; break;
	case E::fishing_boat: if (tech.has(U::fishing_ship)) hp = 75; break;
	case E::catapult_trireme: if (tech.has(U::juggernaught)) hp = pc::juggernaught.hp; break;
	case E::warship:
		if (tech.has(U::trireme)) hp = 200;
		else if (tech.has(U::war_galley)) hp = 160;
		break;
	case E::transport_boat: if (tech.has(U::heavy_transport)) hp = 200; break;
	case E::trade_boat: if (tech.has(U::merchant_ship)) hp = 250; break;
	default: break;
	}
	if (civ_tag == "Egyptian" && (type == E::chariot || type == E::chariot_archer)) hp = hp * 133 / 100;
	if (civ_tag == "Yamato" && is_boat(type)) hp = hp * (type == E::fishing_boat ? 133u : 130u) / 100;
	if (civ_tag == "Carthaginian" && (type == E::hoplite || type == E::war_elephant || type == E::elephant_archer))
		hp = hp * 125 / 100;
	if (civ_tag == "Hittite" && (type == E::catapult || type == E::ballista)) hp *= 2;
	if (is_mounted(type) && tech.has(U::nobility)) hp = hp * 115 / 100;
	return hp;
}

void Entity::apply_upgrades(const TechMask &learned) {
	if (is_campaign_hero(type)) { upgrades = learned; return; }
	if (type == EntityType::catapult && bonus_range == classic_cheats::big_bertha_range) {
		upgrades = learned;
		return; // Big Bertha is a separate PC unit, even though this port shares its entity type.
	}
	unsigned old=stats.maxhp;
	auto fresh=[&](Upgrade u){ return learned.has(u) && !has(u); };
	auto boost=[&](Upgrade u, unsigned hp_add, unsigned atk_add, unsigned bld_add = 9999u) {
		if (!fresh(u)) return;
		stats.maxhp += hp_add;
		stats.attack += atk_add;
		stats.attack_bld += (bld_add == 9999u ? atk_add : bld_add);
	};

	// Preserve wounds and equipment, whichever order research completed in.
	if (is_soldier(type) || is_boat(type)) {
		const unsigned before = tier_hp(upgrades), after = tier_hp(learned);
		if (after > before) stats.maxhp += after - before;
	}
	if (is_building() && fresh(Upgrade::architecture)) stats.maxhp = stats.maxhp * 120 / 100;

	// Unit line and fortification tier upgrades (matching Rise of Rome empires.dat)
	if (type == EntityType::melee1) boost(Upgrade::axeman, 0, 2);
	if (type == EntityType::swordsman) {
		boost(Upgrade::broad_sword, 0, 2);
		boost(Upgrade::long_sword, 0, 2);
		boost(Upgrade::legion, 0, 2);
	}
	if (type == EntityType::archer) {
		boost(Upgrade::improved_bow, 0, 1);
		boost(Upgrade::composite_bow, 0, 1);
	}
	if (type == EntityType::horse_archer) boost(Upgrade::heavy_horse_archer, 0, 1);
	if (type == EntityType::chariot) boost(Upgrade::scythe_chariot, 0, 2);
	if (type == EntityType::cavalry) {
		boost(Upgrade::heavy_cavalry, 0, 2);
		boost(Upgrade::cataphract, 0, 2);
	}
	if (type == EntityType::war_elephant) boost(Upgrade::armored_elephant, 0, 3);
	if (type == EntityType::hoplite) {
		boost(Upgrade::phalanx, 0, 3);
		boost(Upgrade::centurion, 0, 10);
	}
	if (type == EntityType::catapult) boost(Upgrade::heavy_catapult, 0, 10);
	if (type == EntityType::warship) {
		boost(Upgrade::war_galley, 0, 3);
		boost(Upgrade::trireme, 0, 4);
	}
	if (type == EntityType::wall || type == EntityType::gate) {
		boost(Upgrade::med_wall, 100, 0);
		boost(Upgrade::fortified_wall, 100, 0);
	}
	if (type == EntityType::tower) {
		boost(Upgrade::sentry_tower, 50, 1);
		boost(Upgrade::guard_tower, 50, 2);
		boost(Upgrade::ballista_tower, 0, 14);
	}
	if (type == EntityType::priest && fresh(Upgrade::mysticism) &&
	    bonus_speed != classic_cheats::hoyohoyo_speed - entity_info.at((unsigned)type).speed)
		stats.maxhp *= 2;
	if (is_worker(type) && fresh(Upgrade::jihad)) { stats.maxhp += 40; stats.attack += 2; }

	// Storage Pit attack upgrades (+2/+2/+3) and Siege Craft / Alchemy
	bool melee_or_cav = type == EntityType::melee1 || type == EntityType::swordsman || type == EntityType::campaign_legion ||
		type == EntityType::hoplite || type == EntityType::scout || type == EntityType::cavalry ||
		type == EntityType::camel || type == EntityType::chariot || type == EntityType::war_elephant;
	if (melee_or_cav) {
		boost(Upgrade::tool_working, 0, 2);
		boost(Upgrade::metal_working, 0, 2);
		boost(Upgrade::metallurgy, 0, 3);
	}
	if (is_ranged_unit(type) && type != EntityType::tower) {
		unsigned aadd = (type == EntityType::catapult || type == EntityType::warship) ? 2 : 1;
		boost(Upgrade::alchemy, 0, aadd);
	}
	// Rise of Rome effects 108/110 affect Slinger weapon damage;
	// catapults do not get a generic Siege Craft attack bonus.
	if (type == EntityType::slinger) {
		boost(Upgrade::stone, 0, 1);
		boost(Upgrade::siege_craft, 0, 1);
	}

	// Effect 121 replaces DAT 250 only, not the ordinary Trireme (21).
	// Keep the existing reference, wounds, orders and paid training queue.
	if (type == EntityType::catapult_trireme && learned.has(Upgrade::juggernaught))
		type = stats.type = EntityType::juggernaught;
	if (!is_constructing() && stats.maxhp > old) stats.hp += stats.maxhp - old;
	upgrades=learned;
}

unsigned Entity::melee_armor() const noexcept {
	if (const auto *h = campaign::hero(type)) return h->melee_armor;
	if (is_cheat_unit(type)) return (type == EntityType::photon_man || type == EntityType::medusa) ? 2u : type == EntityType::stormbilly ? 5u : 10u;
	unsigned arm = 0;
	if (type == EntityType::hoplite) arm += has(Upgrade::centurion) ? 8 : has(Upgrade::phalanx) ? 7 : 5;
	else if (type == EntityType::cavalry) arm += has(Upgrade::cataphract) ? 3 : has(Upgrade::heavy_cavalry) ? 1 : 0;
	else if (type == EntityType::chariot && has(Upgrade::scythe_chariot)) arm += 2;
	else if (type == EntityType::war_elephant && has(Upgrade::armored_elephant)) arm += 2;
	else if (type == EntityType::swordsman) arm += has(Upgrade::long_sword) || has(Upgrade::legion) ? 2 : 1;
	else if (type == EntityType::campaign_legion) arm += 2;
	bool inf = type == EntityType::melee1 || type == EntityType::swordsman || type == EntityType::campaign_legion || type == EntityType::hoplite;
	bool arch = type == EntityType::archer || type == EntityType::chariot_archer || type == EntityType::horse_archer || type == EntityType::elephant_archer;
	bool cav = (is_mounted(type) && !arch) || type == EntityType::war_elephant;
	if (inf) arm += 2u * (has(Upgrade::inf_armor1) + has(Upgrade::inf_armor2) + has(Upgrade::inf_armor3));
	if (arch) arm += 2u * (has(Upgrade::arch_armor1) + has(Upgrade::arch_armor2) + has(Upgrade::arch_armor3));
	if (cav) arm += 2u * (has(Upgrade::cav_armor1) + has(Upgrade::cav_armor2) + has(Upgrade::cav_armor3));
	return arm;
}

unsigned Entity::pierce_armor() const noexcept {
	if (const auto *h = campaign::hero(type)) return h->pierce_armor;
	if (is_cheat_unit(type)) return (type == EntityType::photon_man || type == EntityType::medusa) ? 2u : type == EntityType::stormbilly ? 5u : 10u;
	unsigned arm = 0;
	if (type == EntityType::slinger || type == EntityType::horse_archer) arm += 2;
	if (type == EntityType::hoplite && civ_tag == "Macedonian") arm += 2;
	if (type == EntityType::war_elephant && has(Upgrade::armored_elephant)) ++arm;
	if (type == EntityType::cavalry && (has(Upgrade::heavy_cavalry) || has(Upgrade::cataphract))) ++arm;
	if (type == EntityType::melee1 || type == EntityType::swordsman || type == EntityType::campaign_legion || type == EntityType::hoplite ||
	    type == EntityType::slinger)
		arm += has(Upgrade::bronze_shield) + has(Upgrade::iron_shield) + has(Upgrade::tower_shield);
	return arm;
}

unsigned Entity::attack_range(const Entity *target) const {
	// Monotheism grants permission, not ranged building conversion.
	if (is_conversion_unit(type) && target && target->is_building()) return 0;
	if (const auto *h = campaign::hero(type)) return h->range;
	if (type == EntityType::hunter)
		return (target && is_live_animal(target->type)) ? 4 : 0;
	if (type == EntityType::ballista && bonus_range == classic_cheats::icbm_range)
		return classic_cheats::icbm_range;
	if (type == EntityType::catapult && bonus_range == classic_cheats::big_bertha_range)
		return classic_cheats::big_bertha_range;
	unsigned range=entity_info.at((unsigned)type).range;
	if (type==EntityType::archer || type==EntityType::chariot_archer || type==EntityType::horse_archer ||
	    type==EntityType::elephant_archer || type==EntityType::warship || type==EntityType::tower) {
		if (has(Upgrade::wood)) ++range;
		if (has(Upgrade::artisanship)) ++range;
		if (has(Upgrade::craftsmanship)) ++range;
	}
	if (type==EntityType::archer) {
		if (has(Upgrade::improved_bow)) ++range;
		if (has(Upgrade::composite_bow)) ++range;
		if (civ_tag=="Minoan" && has(Upgrade::composite_bow)) range+=2;
	}
	if (type==EntityType::slinger && has(Upgrade::stone)) ++range;
	if (type==EntityType::slinger && has(Upgrade::siege_craft)) ++range;
	if (type==EntityType::tower) {
		if (has(Upgrade::sentry_tower)) ++range;
		if (has(Upgrade::guard_tower)) ++range;
		if (civ_tag=="Choson") range+=2;
	}
	if (type==EntityType::warship) {
		if (has(Upgrade::war_galley)) ++range;
		if (has(Upgrade::trireme)) ++range;
		if (civ_tag=="Hittite" && !has(Upgrade::trireme)) range+=4;
	}
	if ((type==EntityType::catapult || type==EntityType::ballista || is_catapult_ship(type)) && has(Upgrade::engineering)) range+=2;
	if (type==EntityType::catapult) {
		if (has(Upgrade::massive_catapult)) range += 3;
		else if (has(Upgrade::heavy_catapult)) range += 2;
	}
	if (type==EntityType::ballista && has(Upgrade::helepolis)) ++range;
	if (type==EntityType::priest) {
		if (civ_tag=="Egyptian") range+=3;
		if (has(Upgrade::afterlife)) range+=3;
	}
	range += bonus_range;
	return range;
}

unsigned Entity::reload_ms() const {
	using E = EntityType;
	if (is_catapult_ship(type) && civ_tag == "Phoenician") return 2900;
	if (type == E::warship) {
		if (has(Upgrade::trireme)) return civ_tag == "Persian" ? 1300 : 1800;
		if (has(Upgrade::war_galley)) return 1700;
	}
	if (type == E::ballista && has(Upgrade::helepolis)) return 1500;
	if ((type == E::catapult || type == E::ballista) && civ_tag == "Sumerian") return 3500;
	if ((type == E::archer || type == E::chariot_archer || type == E::horse_archer) && civ_tag == "Assyrian") return 1100;
	if ((type == E::swordsman || type == E::campaign_legion) && civ_tag == "Roman") return 1000;
	return entity_info.at(unsigned(type)).reload_ms;
}

float Entity::movement_speed() const {
	const float base_speed = entity_info.at((unsigned)type).speed;
	float speed = base_speed + bonus_speed;
	if (is_worker(type) && has(Upgrade::wheel)) speed+=.7f;
	if (is_worker(type) && has(Upgrade::jihad)) speed+=.3f;
	if (is_worker(type) && (civ_tag=="Assyrian" || civ_tag=="Yamato")) speed+=.2f;
	if (type==EntityType::hoplite) {
		if (civ_tag=="Greek") speed+=.3f;
		if (has(Upgrade::aristocracy)) speed+=0.25f;
	}
	if ((type==EntityType::warship || is_catapult_ship(type)) && civ_tag=="Greek") speed+=.3f;
	if (type==EntityType::fishing_boat && has(Upgrade::fishing_ship)) speed=2.0f;
	if (type==EntityType::transport_boat && has(Upgrade::heavy_transport)) speed=1.75f;
	if (type==EntityType::trade_boat && has(Upgrade::merchant_ship)) speed=2.5f;
	if (type==EntityType::horse_archer && has(Upgrade::heavy_horse_archer)) speed=2.5f;
	if (type == EntityType::priest) {
		if (bonus_speed == classic_cheats::hoyohoyo_speed - base_speed) speed = classic_cheats::hoyohoyo_speed;
		else if (has(Upgrade::polytheism)) speed *= 1.4f;
	}
	if ((type==EntityType::war_elephant || type==EntityType::elephant_archer) && civ_tag=="Persian") speed+=.5f;
	if (type==EntityType::transport_boat && civ_tag=="Carthaginian") speed+=has(Upgrade::heavy_transport) ? .75f : .35f;
	if (type==EntityType::camel && civ_tag=="Palmyran") speed*=1.25f;
	if (type==EntityType::artifact && playerid==Player::gaia) return 0.f;
	return speed;
}

bool Entity::move(WorldView &wv, const Entity *target) noexcept {
	float budget=movement_speed()/DEFAULT_TICKS_PER_SECOND;
	if (!wv.route(*this,target)) {
		if (!target && std::hypot(target_x - x, target_y - y) <= 1.8f) {
			set_state(EntityState::alive);
			return true;
		}
		return task_cancel(true);
	}
	while (!route.empty()) {
		auto [xx,yy]=route.back();
		float dx=xx-x, dy=yy-y;
		float distance=std::hypot(dx,dy);
		if (distance>0.0001f) lookat(xx,yy);
		if (distance>budget) {
			x+=dx*budget/distance;
			y+=dy*budget/distance;
			return true;
		}
		x=xx;
		y=yy;
		budget-=distance;
		route.pop_back();
	}
	if (!target) set_state(EntityState::alive);
	return true;
}

bool Entity::attack(WorldView &wv) noexcept {
	Entity *t = wv.try_get(target_ref);
	// Revalidate on every tick. In particular, a converted building must
	// not silently turn a previously friendly order into an attack.
	if (repair::ordered(*this)) {
		if (!t || !repair::eligible(*this, *t)) return task_cancel(true);
		if (repair::adjacent(x, y, *t)) {
			lookat(t->x, t->y);
			return try_state(EntityState::attack);
		}
		const bool changed = try_state(EntityState::attack_follow);
		target_x = t->x;
		target_y = t->y;
		return move(wv, t) || changed;
	}
	if (!t) {
		// cannot find target, just move there
		target_ref = invalid_ref;
		return set_state(EntityState::moving);
	}

	// A directed truce also stops an attack already in progress. The
	// priest below still needs to follow a wounded ally to heal them.
	if (!is_conversion_unit(type) && wv.campaign_stance(playerid, t->playerid) == CampaignStance::ally)
		return task_cancel(true);

	// Revalidate orders against the current owner, including after a capture or reload.
	const bool priest_ally = is_conversion_unit(type) && wv.is_allied(playerid, t->playerid);
	if (is_conversion_unit(type) && !can_board(*t) && !can_heal(*t, priest_ally) && !can_convert(*t, priest_ally))
		return task_cancel(true);

	// A hunted animal keeps its reference when it becomes food. Only a
	// worker may continue the order, even if another unit got the kill.
	if (is_carcass(t->type) && !is_worker(type)) return task_cancel();

	// Trade orders are handled separately and must never strike a dock.
	if (!t->is_alive() || t->is_garrisoned() || (t->playerid == playerid && !can_build(*t) && !can_farm(*t) && !can_board(*t) && !can_heal(*t))) {
		target_ref = invalid_ref;
		return set_state(EntityState::alive);
	}

	// determine if we have to follow the target to stay in range of attack
	if (in_range(*t, priest_ally)) {
		if (can_board(*t)) {
			wv.board_unit(*this, *t);
			return true;
		}
		lookat(t->x,t->y);
		return try_state(EntityState::attack);
	}
	if (stance == UnitStance::stand_ground) {
		target_ref = invalid_ref;
		return set_state(EntityState::alive);
	}
	if (stance == UnitStance::defensive && std::hypot(t->x - anchor_x, t->y - anchor_y) > 8.0f) {
		return task_move(anchor_x, anchor_y);
	}

	bool d = try_state(EntityState::attack_follow);
	target_x = t->x;
	target_y = t->y;
	return move(wv,t) || d;
}

// Rise of Rome DAT techs 107/32/110 each add 0.20 work rate and
// 2 carry to woodcutters; techs 109 and 111 each add 0.30 and 3 to miners of stone.
static unsigned woodwork_levels(const Entity &e) {
	return unsigned(e.has(Upgrade::wood)) + unsigned(e.has(Upgrade::artisanship)) +
	       unsigned(e.has(Upgrade::craftsmanship));
}

static unsigned stonework_levels(const Entity &e) {
	return unsigned(e.has(Upgrade::stone)) + unsigned(e.has(Upgrade::siege_craft));
}

bool Entity::gather_tick(EntityType resource) {
	// Carry fractional progress between ticks. Animation length never sets the yield.
	unsigned rate = is_carcass(resource) ? pc::hunt :
		(resource == EntityType::berries || resource == EntityType::farm || resource == EntityType::fish) ? pc::forage :
		resource == EntityType::gold ? pc::mine_gold :
		resource == EntityType::stone ? pc::mine_stone : pc::cut_wood;
	if (is_carcass(resource) && civ_tag == "Persian") rate = rate * 130 / 100;
	if (is_tree(resource)) rate += 20u * woodwork_levels(*this);
	if (resource==EntityType::gold && has(Upgrade::gold)) rate+=30;
	if (resource==EntityType::stone) rate += 30u * stonework_levels(*this);
	work_credit += rate;
	if (work_credit < 100 * DEFAULT_TICKS_PER_SECOND) return false;
	work_credit -= 100 * DEFAULT_TICKS_PER_SECOND;
	return true;
}

void Entity::load_cargo(WorldView &wv, const Resources &amount, bool exhausted) {
	cargo += amount;
	unsigned count = cargo.food + cargo.wood + cargo.gold + cargo.stone;
	unsigned capacity=pc::carry;
	if (type==EntityType::worker_wood2) capacity += 2u * woodwork_levels(*this);
	if (type==EntityType::worker_gold && has(Upgrade::gold)) capacity += 3u;
	if (type==EntityType::worker_stone) capacity += 3u * stonework_levels(*this);
	if (!exhausted && count < capacity) return;
	if (auto *site = wv.drop_site(*this)) drop = site->ref;
	else task_cancel(true);
}

bool Entity::tick(WorldView &wv) noexcept {
	// check we haven't become undead
	if (!stats.hp)
		return die();
	if (is_garrisoned())
		return false;

	if (type == EntityType::bird1) {
		// Birds cross water and buildings without occupying a land path.
		float dx=std::cos(angle)*1.5f/DEFAULT_TICKS_PER_SECOND, dy=std::sin(angle)*1.5f/DEFAULT_TICKS_PER_SECOND;
		if (!wv.inside(x+dx,y+dy)) { angle=std::fmod(angle+3.141593f,6.283185f); return true; }
		x+=dx; y+=dy;
		return true;
	}
	if (type == EntityType::trade_boat &&
	    (is_attacking() || (state == EntityState::alive && target_ref != invalid_ref)))
		return wv.trade_tick(*this);
	if (delivering()) {
		auto *site = wv.try_get(drop);
		if (!site || !site->is_alive() || site->playerid != playerid) {
			site = wv.drop_site(*this);
			drop = site ? site->ref : invalid_ref;
			if (!site) return task_cancel(true);
		}
		if (!in_range(*site)) {
			target_x = site->x;
			target_y = site->y;
			try_state(EntityState::attack_follow);
			return move(wv,site);
		}
		wv.collect(playerid, cargo);
		cargo = {};
		drop = invalid_ref;
		Entity *source = wv.try_get(target_ref);
		if (source && source->is_alive() && (is_resource(source->type) || can_farm(*source))) return task_attack(*source);
		target_ref = invalid_ref;
		return set_state(EntityState::alive);
	}

	switch (state) {
	case EntityState::moving: return move(wv);
	case EntityState::attack:
	case EntityState::attack_follow:
		return attack(wv);
	}

	return false;
}

void Entity::set_type(EntityType type, bool resethp) {
	if (this->type == type)
		return;

	const EntityStats next(entity_info.at((unsigned)type));

	if (resethp) {
		this->stats = next;
		this->upgrades = {};
		this->type = type;
	} else {
		unsigned hp = this->stats.hp;
		const unsigned worker_hp = is_worker(this->type) && is_worker(type) ? stats.maxhp : 0;
		TechMask saved = this->upgrades;

		this->type = type;
		this->stats = next;
		if (is_worker(type) && civ_tag == "Sumerian")
			this->stats.maxhp += 15;
		this->upgrades = {};
		if (saved.lo || saved.hi)
			apply_upgrades(saved);
		if (worker_hp) this->stats.maxhp = worker_hp;
		this->stats.hp = std::clamp(hp, 0u, this->stats.maxhp);
	}
}

unsigned Entity::get_atk(const EntityStats &stats) noexcept {
	return std::min(stats.hp, is_building() ? stats.attack_bld : stats.attack);
}

bool Entity::hit(WorldView &wv, Entity &aggressor) noexcept {
	ZoneScoped;
	if (type == EntityType::artifact) return false;

	// villagers finishing one of their own buildings
	if (aggressor.can_build(*this)) {
		const EntityInfo &info = entity_info.at((unsigned)type);
		unsigned ticks=std::max(1u,info.time*DEFAULT_TICKS_PER_SECOND);
		if (aggressor.has(Upgrade::architecture)) ticks=ticks*2/3;
		const unsigned previous = std::min(build_ticks, ticks);
		if (wv.is_steroids()) { build_ticks = ticks; stats.hp = stats.maxhp; }
		else build_ticks = std::min(ticks, previous + 1u); // One update per simulation tick, independent of animation.
		stats.hp=std::min(stats.maxhp,stats.hp + unsigned(uint64_t(build_ticks)*stats.maxhp/ticks -
			uint64_t(previous)*stats.maxhp/ticks));
		if (build_ticks >= ticks) {
			state = EntityState::alive;
			subimage = 0;
			wv.building_done(*this);
			if (type==EntityType::farm) {
				food_left=pc::farm_food+75*(has(Upgrade::domestication)+has(Upgrade::plow)+has(Upgrade::irrigation));
				if (civ_tag=="Sumerian") food_left+=pc::farm_food;
				aggressor.task_attack(*this);
			}
		}
		return true;
	}

	if (is_conversion_unit(aggressor.type) && aggressor.can_heal(*this, wv.is_allied(aggressor.playerid, playerid))) {
		if (!aggressor.in_range(*this, true)) return false;
		// Priest task 105, plus the Medicine bonus (resource 56).
		const unsigned heal = aggressor.has(Upgrade::medicine) ? 6u : 3u;
		stats.hp = std::min(stats.maxhp, stats.hp + heal);
		if (stats.hp >= stats.maxhp) aggressor.task_cancel();
		return true;
	}

	if (aggressor.can_farm(*this)) {
		--food_left;
		aggressor.load_cargo(wv,Resources(0,1,0,0),!food_left);
		if (!food_left) die();
		return true;
	}

	if (is_live_animal(type)) {
		unsigned atk = get_atk(aggressor.stats);
		if (stats.hp <= atk) {
			EntityType dead_t =
				type == EntityType::gazelle ? EntityType::dead_gazelle :
				type == EntityType::lion ? EntityType::dead_lion :
				type == EntityType::crocodile ? EntityType::dead_crocodile :
				EntityType::dead_elephant;
			set_type(dead_t, true);
			int rx = int(std::round(x)), ry = int(std::round(y));
			if (wv.walkable(rx, ry)) {
				x = float(rx);
				y = float(ry);
			}
			target_ref = invalid_ref;
			return set_state(EntityState::alive);
		}
		stats.hp -= atk;
		bool retaliates = type == EntityType::elephant || type == EntityType::lion || type == EntityType::crocodile;
		if (retaliates && target_ref == invalid_ref) {
			task_attack(aggressor);
		} else if (type == EntityType::gazelle && state == EntityState::alive) {
			float dx = x - aggressor.x, dy = y - aggressor.y;
			float len = std::hypot(dx, dy);
			if (len > 0.01f) {
				int fx = int(std::round(x + 2.0f * dx / len));
				int fy = int(std::round(y + 2.0f * dy / len));
				if (wv.walkable(fx, fy)) task_move(float(fx), float(fy));
			}
		}
		return true;
	}

	if (is_carcass(type)) {
		aggressor.load_cargo(wv, Resources(0, 1, 0, 0), stats.hp <= 1);
		if (stats.hp <= 1) return die();
		--stats.hp;
		return true;
	}

	unsigned atk = is_resource(type) && !is_tree(type) ? 1 : get_atk(aggressor.stats);
	if (aggressor.type == EntityType::camel && is_mounted(type))
		atk += 6;
	// Siege Craft activates the villagers' dedicated anti-fortification
	// attack (DAT effect 110, target armor class 10).
	if (is_worker(aggressor.type) && aggressor.has(Upgrade::siege_craft)) {
		if (type == EntityType::wall || type == EntityType::gate) atk += 80;
		else if (type == EntityType::tower) atk += 40;
	}
	if (aggressor.type == EntityType::slinger && (type == EntityType::archer || type == EntityType::chariot_archer || type == EntityType::horse_archer))
		atk += 2;
	if (!is_resource(type) && !is_objective(type) && !is_conversion_unit(aggressor.type) &&
	    aggressor.type != EntityType::catapult && !is_catapult_ship(aggressor.type)) {
		unsigned arm = is_ranged_unit(aggressor.type) ? pierce_armor() : melee_armor();
		atk = atk > arm ? atk - arm : 1u;
	}

	switch (aggressor.type) {
	case EntityType::hero_blind_priest:
	case EntityType::priest:
		if (wv.try_convert(*this, aggressor)) {
			aggressor.target_ref = invalid_ref;
			aggressor.set_state(EntityState::alive);
			return true;
		}

		return true;
	default:
		if (is_resource(type)) {
			switch (type) {
			case EntityType::fish:
			case EntityType::gazelle:
			case EntityType::berries:
				aggressor.load_cargo(wv, Resources(0, atk, 0, 0), stats.hp <= atk);
				break;
			case EntityType::gold:
				aggressor.load_cargo(wv, Resources(0, 0, atk, 0), stats.hp <= atk);
				break;
			case EntityType::stone:
				aggressor.load_cargo(wv, Resources(0, 0, 0, atk), stats.hp <= atk);
				break;
			case EntityType::dead_tree1:
			case EntityType::dead_tree2:
				// aggressor could be worker_wood1
				aggressor.set_type(EntityType::worker_wood2);

				atk = get_atk(aggressor.stats);
				aggressor.load_cargo(wv, Resources(atk, 0, 0, 0), stats.hp <= atk);

				break;
			}
		}

		if (stats.hp <= atk) {
			if (is_resource(type)) {
				if (aggressor.type == EntityType::worker_wood2) {
					set_type(EntityType::dead_tree1);
					return die();
				}

				switch (type) {
				case EntityType::desert_tree1:
				case EntityType::desert_tree2:
				case EntityType::desert_tree3:
				case EntityType::desert_tree4:
					aggressor.set_type(EntityType::worker_wood2);
					set_type(EntityType::dead_tree1, true);

					return set_state(EntityState::alive);
				case EntityType::grass_tree1:
				case EntityType::grass_tree2:
				case EntityType::grass_tree3:
				case EntityType::grass_tree4:
					aggressor.set_type(EntityType::worker_wood2);
					set_type(EntityType::dead_tree1, true);

					return set_state(EntityState::alive);
				}
			}

			return die();
		}

		stats.hp = std::max(stats.hp - atk, 0u);
		break;
	}

	// TODO do we need to recompute target_ref?

	// if we don't have a target ourselves, make this our target or if we are collecting resources and get attack by something else
	if ((target_ref == invalid_ref || (is_worker(type) && !is_resource(aggressor.type))) &&
	    wv.campaign_auto_target(*this, aggressor))
		task_attack(aggressor);

	return true;
}

bool Entity::task_repair(const Entity &site) noexcept {
	if (!repair::eligible(*this, site)) return false;
	route.clear();
	drop = invalid_ref;
	autotask = false;
	target_ref = site.ref;
	target_x = site.x;
	target_y = site.y;
	set_type(EntityType::builder); // PC repairer shares the builder's work graphic.
	build_ticks = repair::tag;
	lookat(site.x, site.y);
	set_state(repair::adjacent(x, y, site) ? EntityState::attack : EntityState::attack_follow);
	return true;
}

bool Entity::task_cancel(bool user) noexcept {
	if (!is_alive() || is_garrisoned())
		return false;

	if (repair::ordered(*this)) build_ticks = 0;
	bool b = try_state(EntityState::alive);

	if (b)
		this->target_ref = invalid_ref;

	// disable autotask if user initiated
	if (user) { drop = invalid_ref; autotask = false; }

	return b;
}

bool Entity::task_move(float x, float y) noexcept {
	if (type == EntityType::hero_blind_priest) return false;
	if (!is_alive() || is_garrisoned() || is_building() || (is_objective(type) && type != EntityType::artifact) || (is_resource(type) && !is_live_animal(type)))
		return false;
	unload_pending = false;
	if (repair::ordered(*this)) build_ticks = 0;

	route.clear();
	drop = invalid_ref;
	this->target_ref = invalid_ref;
	this->target_x = x;
	this->target_y = y;
	this->anchor_x = x;
	this->anchor_y = y;
	this->state = EntityState::moving;
	autotask = false;

	return true;
}

bool Entity::task_attack(Entity &e, bool allied) noexcept {
	if (type == EntityType::hero_archimedes || type == EntityType::discovery_site ||
	    type == EntityType::syracuse_forum_flag) return false;
	if (type == EntityType::hero_blind_priest && !in_range(e, allied)) return false;
	// no we cannot attack ourself :p
	if (e.ref == ref)
		return false;

	if (!is_alive() || is_garrisoned() || is_building() || (is_resource(type) && (!is_live_animal(type) || type==EntityType::gazelle)) ||
	    !e.is_alive() || e.is_garrisoned() || (playerid == e.playerid && !can_build(e) && !can_farm(e) && !can_board(e) && !can_heal(e) && type != EntityType::trade_boat))
		return false;

	if (e.type==EntityType::bird1 || e.type==EntityType::artifact || e.type==EntityType::discovery_site ||
	    e.type==EntityType::syracuse_forum_flag) return false;
	if (type==EntityType::artifact && !can_board(e)) return false;
	if ((e.type==EntityType::fish) != (type==EntityType::fishing_boat)) return false;
	if (type==EntityType::trade_boat) {
		// Our own dock can only accept a paid return.
		if (!can_trade(e) || (e.playerid == playerid && !cargo.gold)) return false;
		if (cargo.gold && e.playerid != playerid && is_attacking()) {
			drop = e.ref;
			return true;
		}
	} else if (is_conversion_unit(type)) {
		if (!can_board(e) && !can_heal(e, allied) && !can_convert(e, allied)) return false;
		if (target_ref != e.ref || !is_attacking()) convert_progress = 0;
	}
	if (type==EntityType::transport_boat) return false;
	if (repair::ordered(*this)) build_ticks = 0;
	route.clear();
	drop = type == EntityType::trade_boat && cargo.gold && e.playerid != playerid ? e.ref : invalid_ref;
	this->target_ref = e.ref;
	// also set target_x, target_y in case the entity cannot be found anymore
	this->target_x = e.x;
	this->target_y = e.y;

	lookat(e.x, e.y);

	// villagers will change type when interacting with (non-)resources
	if (is_worker(type) && !can_board(e)) {
		EntityType newtype = can_build(e) ? EntityType::builder : can_farm(e) ?
			EntityType::farmer : EntityType::villager;

		autotask = true;

		if (is_resource(e.type)) {
			switch (e.type) {
			case EntityType::gazelle:
			case EntityType::dead_gazelle:
			case EntityType::elephant:
			case EntityType::dead_elephant:
			case EntityType::lion:
			case EntityType::dead_lion:
			case EntityType::crocodile:
			case EntityType::dead_crocodile:
				newtype=EntityType::hunter;
				break;
			case EntityType::gold:
				newtype = EntityType::worker_gold;
				break;
			case EntityType::stone:
				newtype = EntityType::worker_stone;
				break;
			case EntityType::berries:
				newtype = EntityType::worker_berries;
				break;
			case EntityType::dead_tree1:
			case EntityType::dead_tree2:
				// prevent lumberjack collecting wood faster
				newtype = EntityType::worker_wood2;
				break;
			default:
				newtype = EntityType::worker_wood1;
				break;
			}
		}

		set_type(newtype);
	} else if (is_resource(e.type) && type != EntityType::fishing_boat &&
	           !(is_soldier(type) && is_live_animal(e.type))) {
		// Living animals can be fought, but soldiers cannot gather resources.
		return task_move(e.x, e.y);
	}

	set_state(in_range(e, allied) ? EntityState::attack : EntityState::attack_follow);

	return true;
}

bool Entity::task_train_unit(EntityType type) noexcept {
	if (state != EntityState::alive || !is_building() || is_resource(type))
		return false;

	return producer_for(type)==this->type;
}

const EntityBldInfo &Entity::bld_info() const {
	assert(is_building());
	return entity_bld_info.at((unsigned)type - (unsigned)entity_bld_info[0].type);
}

const EntityImgInfo &Entity::img_info() const {
	// Object IDs between ships and special units have no unit animation rows.
	const unsigned index = (is_cheat_unit(type) || is_campaign_hero(type) || is_catapult_ship(type) || type == EntityType::campaign_legion)
		? unsigned(EntityType::trade_boat) + 1 - unsigned(EntityType::bird1) + unsigned(type) - unsigned(EntityType::bigdaddy)
		: unsigned(type) - unsigned(EntityType::bird1);
	return entity_img_info.at(index);
}

// The sound of an attack or a stroke of work, at its impact frame: the PC attack or work
// graphic's sound (world/pc_sounds.hpp). -1 for none.
int Entity::sfxtick() const noexcept {
	if (state != EntityState::attack || (unsigned)type >= (unsigned)EntityType::max)
		return -1;
	return pc::unit_sounds[(unsigned)type].attack;
}

bool Entity::in_range(const Entity &e, bool allied) const noexcept {
	if (can_heal(e, allied)) return std::hypot(e.x-x, e.y-y) <= 1.01f;
	if (can_board(e)) return std::hypot(e.x-x, e.y-y)<=2.6f;
	if (is_worker(type) && is_carcass(e.type)) return within_meat_reach(e.x-x, e.y-y);
	float reach=attack_range(&e);
	if (e.is_building() || is_resource(e.type)) {
		int size = e.is_building() ? int(entity_info.at((unsigned)e.type).size) : 1;
		float left=e.x-size/2, top=e.y-size/2;
		float dx=std::max({left-x,x-left-size+1,0.f}), dy=std::max({top-y,y-top-size+1,0.f});
		float min_reach = can_trade(e) ? 1.85f : is_resource(e.type) ? 1.65f : 1.01f;
		return std::hypot(dx,dy)<=std::max(reach, min_reach);
	}
	return std::hypot(e.x-x,e.y-y)<=std::max(reach,0.78f);
}

bool Entity::imgtick(unsigned n) noexcept {
	bool more = true;
	unsigned mult;

	const std::array<unsigned, 8> faces{ 1, 2, 3, 4, 3, 2, 1, 0 };

	// note that we have 8 faces, so (2pi)/8 = pi/4. then we need (2pi)/(2*8) to correct for [-a,+a) range.
	float normface = fmodf(angle + M_PI / 8, 2 * M_PI) / (M_PI / 4);
	unsigned uface = (unsigned)normface % 8u;

	unsigned face = faces[uface];
	xflip = uface < 3;

	if ((type >= EntityType::bird1 && type <= EntityType::trade_boat) || is_cheat_unit(type) || is_campaign_hero(type) || is_catapult_ship(type) || type == EntityType::campaign_legion) {
		const EntityImgInfo &img = img_info();

		switch (state) {
		case EntityState::alive:
			mult = img.alive;
			subimage = fmodf(subimage + n * 0.1, mult) + face * mult;
			break;
		case EntityState::dying:
			mult = img.dying;
			more = (unsigned)fmodf(subimage, mult) != img.ii_dying;
			subimage = std::min<float>(fmodf(subimage, mult) + n, mult - 1) + face * mult;
			break;
		case EntityState::decaying:
			mult = img.decaying;
			more = fmodf(subimage, mult) < mult - 0.5;
			subimage = std::min<float>(fmodf(subimage, mult) + n * 0.002, mult - 1) + face * mult;
			break;
		case EntityState::attack: {
			mult = img.attack;
			unsigned ms = type==EntityType::builder ? 90 : type==EntityType::worker_wood2 ? pc::chop_ms :
				type==EntityType::villager || type==EntityType::archer ? 80 :
				type==EntityType::photon_man ? 50 : is_cheat_unit(type) ? 80 :
				type==EntityType::priest ? 150 : type==EntityType::hunter ? 100 : is_worker(type) ? 120 : 100;
			float step = n * 1000.f / (DEFAULT_TICKS_PER_SECOND * ms);
			float frame = fmodf(subimage, mult);
			// Crossing the impact frame once, even for fractional frame advances.
			more = !(frame <= img.ii_attack && frame + step > img.ii_attack);
			subimage = fmodf(frame + step, mult) + face * mult;
			break;
		}
		case EntityState::attack_follow:
		case EntityState::moving: {
			mult = state == EntityState::moving ? img.moving : img.attack_follow;
			unsigned ms = type == EntityType::villager ? 95 : 100;
			bool is_ranged_spd = type==EntityType::archer || type==EntityType::horse_archer || type==EntityType::chariot_archer;
			if (!is_worker(type)) ms=type==EntityType::catapult ? 120 : is_ranged_spd || type==EntityType::hoplite ? 90 : 100;
			float step = n * 1000.f / (DEFAULT_TICKS_PER_SECOND * ms);
			subimage = fmodf(subimage + step, mult) + face * mult;
			break;
		}
		}
	} else if (is_live_animal(type)) {
		// Each DRS sheet stores five directions. Keep the stride aligned with
		// the selected animation so a walking animal never cycles between facings.
		const bool walking = state == EntityState::moving || state == EntityState::attack_follow;
		if (type == EntityType::crocodile)
			mult = state == EntityState::attack ? 15 : walking ? 10 : 1;
		else if (type == EntityType::gazelle)
			mult = walking ? 10 : 12;
		else if (type == EntityType::lion)
			mult = walking ? 12 : 10;
		else
			mult = walking ? 8 : 10; // elephant
		float rate = walking ? 0.4f :
			state == EntityState::attack ? 0.5f : 0.1f;
		subimage = fmodf(subimage + n * rate, mult) + face * mult;
	} else if (is_building() && is_alive()) {
		mult = 20;
		more = true;
		float hper = (float)stats.hp / stats.maxhp;
		if (hper <= 0.75f)
			subimage = fmodf(subimage + n, mult);
	}

#if 0
	switch (type) {
	case EntityType::bird1: {
		// TODO birds have more angles
		// TODO still buggy
		const std::array<unsigned, 16> faces{ 1, 2, 3, 4, 5, 6, 5, 4, 3, 2, 1, 0 };
		const std::array<bool, 16> xflips{ true, true, true, true, true, true, true, false, false, false, false, false, false, false, false, false };

		// note that we have 16 faces, so (2pi)/16 = pi/8. then we need (2pi)/(2*16) to correct for [-a,+a) range.
		float normface = fmodf(angle + M_PI / 16, 2 * M_PI) / (M_PI / 8);
		unsigned uface = (unsigned)normface % 16u;

		unsigned face = faces[uface];
		xflip = xflips[uface];

		mult = 12;
		subimage = (subimage + n) % mult + face * mult;
		break;
	}
	}
#endif

	return more;
}

}
