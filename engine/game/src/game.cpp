#include "game.hpp"
#include "server.hpp"

#include "../engine.hpp"
#include "../net/protocol.hpp"

#include <tracy/Tracy.hpp>

namespace aoe {

Game::Game()
	: m(), t(), players(), entities(), entities_spawned(), entities_killed()
	, particles(), particles_spawned()
	, modflags((unsigned)-1), ticks(0), team_won(0), running(false) {}

void Game::resize(const ScenarioSettings &scn) {
	std::lock_guard<std::mutex> lk(m);
	// nuke entities
	entities.clear();
	entities_spawned.clear();
	entities_killed.clear();
	entities_built.clear();
	entities_hurt.clear();

	particles.clear();
	particles_spawned.clear();

	t.resize(scn.width, scn.height, scn.seed, scn.players.size(), scn.wrap, scn.type);
	hud = NetHudState{};
	fog.clear();
	modflags |= (unsigned)-1;
}

void Game::tick(unsigned n) {
	ZoneScoped;
	std::lock_guard<std::mutex> lk(m);
	running = true;
	ticks += n;
	imgtick(n);
}

void Game::gameover(unsigned team) noexcept {
	ZoneScoped;
	std::lock_guard<std::mutex> lk(m);
	running = false;
	team_won = team;
}

unsigned Game::winning_team() noexcept {
	ZoneScoped;
	std::lock_guard<std::mutex> lk(m);
	return team_won;
}

std::optional<PlayerView> Game::try_pv(unsigned idx) {
	ZoneScoped;
	std::lock_guard<std::mutex> lk(m);

	if (idx >= players.size())
		return std::nullopt;

	return players.at(idx);
}

PlayerView Game::pv(unsigned idx) {
	ZoneScoped;
	return try_pv(idx).value();
}

void Game::imgtick(unsigned n) {
	ZoneScoped;
	for (const Entity &e : entities) {
		Entity &ent = const_cast<Entity&>(e);
		if (!ent.imgtick(n)) {
			const bool priest = ent.type == EntityType::priest && ent.state == EntityState::attack;
			const int sound = ent.sfxtick();
			if (priest || sound >= 0) {
				EngineView ev;
				if (priest) ev.play_sfx_at(SfxId::priest_attack_random, ent.x, ent.y);
				else ev.play_dat_at(sound, ent.x, ent.y);
			}
		}
	}

	modflags |= (unsigned)GameMod::entities;

	bool changed = !particles.empty();

	for (auto it = particles.begin(); it != particles.end();) {
		Particle &part = const_cast<Particle&>(*it);

		if (!part.imgtick(n))
			it = particles.erase(it);
		else
			++it;
	}

	if (changed)
		modflags |= (unsigned)GameMod::particles;
}

void Game::terrain_create() {
	t.generate();
}

void Game::terrain_set(const std::vector<uint16_t> &tiles, const std::vector<uint8_t> &hmap, unsigned x, unsigned y, unsigned w, unsigned h) {
	std::lock_guard<std::mutex> lk(m);

	t.set(tiles, hmap, x, y, w, h);
	modflags |= (unsigned)GameMod::terrain;
}

void Game::entities_set(std::set<Entity> &&ent) {
	lock lk(m);
	entities = ent;
}

void Game::set_players(const std::vector<PlayerSetting> &lst) {
	std::lock_guard<std::mutex> lk(m);

	players.clear();

	for (const PlayerSetting &ps : lst)
		players.emplace_back(ps);

	modflags |= (unsigned)GameMod::players;
}

ProductionStatus NetHudState::production(IdPoolRef ref) const {
	for (const auto &q : queues) {
		if (q.bld != ref) continue;
		ProductionStatus out;
		out.queued = (unsigned)q.units.size();
		out.seconds = q.seconds;
		out.units.assign(q.units.begin(), q.units.end());
		return out;
	}
	return {};
}

UnitStance NetHudState::stance(IdPoolRef ref) const {
	auto it = stances.find(ref);
	return it != stances.end() ? it->second : UnitStance::aggressive;
}

unsigned NetHudState::cargo(IdPoolRef ref) const {
	auto it = cargos.find(ref);
	return it != cargos.end() ? it->second : 0u;
}

unsigned NetHudState::farm(IdPoolRef ref) const {
	auto it = farms.find(ref);
	return it != farms.end() ? it->second : 0u;
}

void Game::set_lobby_map(unsigned a, unsigned b) {
	std::lock_guard<std::mutex> lk(m);
	hud.map_mode = uint8_t(a);
	hud.random_map = uint8_t(a >> 8);
	hud.random_size = uint8_t(a >> 16);
	hud.map_size = uint8_t(b);
	hud.difficulty = uint8_t(b >> 8);
	hud.pace = uint8_t(b >> 16);
	modflags |= unsigned(GameMod::hud);
}

void Game::set_hud(const NetHudState &h) {
	std::lock_guard<std::mutex> lk(m);
	hud = h;
	for (const Entity &e : entities) {
		if (e.playerid < 9) const_cast<Entity&>(e).upgrades = hud.techs[e.playerid];
	}
	modflags |= (unsigned)GameMod::hud | (unsigned)GameMod::entities;
}

void Game::set_fog(std::vector<uint8_t> &&f) {
	std::lock_guard<std::mutex> lk(m);
	fog = std::move(f);
	modflags |= (unsigned)GameMod::fog;
}

void Game::set_player_score(unsigned idx, const NetPlayerScore &ps) {
	std::lock_guard<std::mutex> lk(m);

	if (idx < players.size()) {
		PlayerView &p = players[idx];

		p.score = ps.score;
		p.military = ps.military;
		p.economy = ps.economy;
		p.religion = ps.religion;
		p.tech = ps.technology;
		p.kills = ps.kills;
		p.losses = ps.losses;
		p.razings = ps.razings;
		if (ps.age) p.age = ps.age;
		if (ps.team) p.init.team = ps.team;
		p.alive = ps.alive;
	}

	modflags |= (unsigned)GameMod::players;
}

void Game::set_player_resources(unsigned idx, const Resources &res) {
	std::lock_guard<std::mutex> lk(m);

	PlayerView &p = players.at(idx);
	p.res = res;

	modflags |= (unsigned)GameMod::players;
}

void Game::player_died(unsigned pos) {
	std::lock_guard<std::mutex> lk(m);

	players.at(pos).alive = false;
	modflags |= (unsigned)GameMod::players;
}

void Game::entity_add(const EntityView &ev) {
	std::lock_guard<std::mutex> lk(m);

	auto p = entities.emplace(ev);
	if (ev.playerid < 9) const_cast<Entity&>(*p.first).upgrades = hud.techs[ev.playerid];
	modflags |= (unsigned)GameMod::entities;
}

void Game::entity_spawn(const EntityView &ev) {
	std::lock_guard<std::mutex> lk(m);

	auto p = entities.emplace(ev);
	if (ev.playerid < 9) const_cast<Entity&>(*p.first).upgrades = hud.techs[ev.playerid];
	entities_spawned.emplace(ev.ref);
	modflags |= (unsigned)GameMod::entities;
}

void Game::particle_spawn(const Particle &p) {
	std::lock_guard<std::mutex> lk(m);

	particles.emplace(p);
	particles_spawned.emplace(p.ref);
	modflags |= (unsigned)GameMod::particles;
}

void Game::entity_update(const EntityView &ev) {
	EntityView v(ev);
	std::lock_guard<std::mutex> lk(m);

	bool statechange = false;
	float frame = ev.subimage;
	auto it = entities.find(v);
	if (it != entities.end()) {
		// Sound events: a finished building, and an attack on a unit or building
		// (same type and owner, so a conversion or a worker changing job is not one).
		if (it->is_constructing() && ev.state != EntityState::constructing && ev.state != EntityState::dying &&
		    ev.state != EntityState::decaying && is_building(ev.type) && entities_built.size() < 32)
			entities_built.emplace_back(v);
		if (it->type == ev.type && it->playerid == ev.playerid && !it->is_constructing() && ev.type != EntityType::farm &&
		    ev.stats.hp < it->stats.hp && entities_hurt.size() < 64)
			entities_hurt.emplace_back(v);
		// Position updates can arrive on every tick. A 70 ms frame spans
		// multiple ticks, so never round the running animation to an integer.
		if (it->state == ev.state && it->type == ev.type) {
			frame = it->subimage;
			v.xflip = it->xflip;
		} else {
			statechange = true;
		}

		entities.erase(it);
	}

	switch (ev.state) {
	case EntityState::decaying:
		if (!is_building(ev.type))
			break;
		/* FALLTHROUGH */
	case EntityState::dying:
		if (statechange)
			entities_killed.emplace_back(v);
		break;
	}

	auto p = entities.emplace(v);
	// if the entity's state changed, its subimage is zero, which is usually wrong. force recomputing fixes that
	Entity &entity = const_cast<Entity&>(*p.first);
	entity.subimage = frame;
	if (v.playerid < 9) entity.upgrades = hud.techs[v.playerid];
	entity.imgtick(0);

	modflags |= (unsigned)GameMod::entities;
}

bool Game::entity_kill(IdPoolRef ref) {
	std::lock_guard<std::mutex> lk(m);

	auto it = entities.find(ref);
	if (it == entities.end())
		return false;

	//entities_killed.emplace_back(*it);
	entities.erase(it);

	modflags |= (unsigned)GameMod::entities;

	return true;
}

GameView::GameView()
	: t(), entities(), entities_spawned(), entities_killed()
	, particles(), particles_spawned()
	, players(), players_died() {}

bool GameView::try_read(Game &g, bool reset) {
	ZoneScoped;
	std::unique_lock lk(g.m, std::defer_lock);

	if (!lk.try_lock())
		return false;

	if (g.modflags & (unsigned)GameMod::terrain)
		t = g.t;

	// TODO only copy what has changed
	players_died.clear();

	std::vector<bool> players_alive;
	size_t size = players.size();

	for (PlayerView &pv : players)
		players_alive.emplace_back(pv.alive);

	players = g.players;

	for (unsigned i = 0; i < std::min(size, g.players.size()); ++i) {
		if (players_alive[i] != g.players[i].alive)
			players_died.emplace_back(i);

		players[i].alive = g.players[i].alive;
		players[i].military = g.players[i].military;
		players[i].score = g.players[i].score;
		players[i].res = g.players[i].res;
	}
	// end todo

	if (g.modflags & (unsigned)GameMod::entities) {
		entities = g.entities;
		entities_spawned = g.entities_spawned;
		entities_killed = g.entities_killed;
		entities_built = g.entities_built;
		entities_hurt = g.entities_hurt;

		if (reset) {
			g.entities_spawned.clear();
			g.entities_killed.clear();
			g.entities_built.clear();
			g.entities_hurt.clear();
		}
	}

	if (g.modflags & (unsigned)GameMod::particles) {
		particles = g.particles;
		particles_spawned = g.particles_spawned;

		if (reset)
			g.particles_spawned.clear();
	}

	if (g.modflags & (unsigned)GameMod::hud)
		hud = g.hud;

	if (g.modflags & (unsigned)GameMod::fog)
		fog = g.fog;

	if (reset)
		g.modflags = 0;

	return true;
}

Entity *GameView::try_get(IdPoolRef ref) noexcept {
	auto it = entities.find(ref);
	return it == entities.end() ? nullptr : (Entity*)&*it;
}

Entity &GameView::get(IdPoolRef ref) {
	auto it = entities.find(ref);
	assert(it != entities.end());
	return (Entity&)*it;
}

}
