#pragma once

/*
 * Define network protocol application layer and low level server/client infrastructure.
 */

#include "../net/net.hpp"

#include <algorithm>
#include <iosfwd>
#include <atomic>
#include <mutex>
#include <deque>
#include <vector>
#include <cstdint>
#include <thread>
#include <variant>
#include <optional>
#include <condition_variable>

#include "game.hpp"
#include "world/campaign_kills.hpp"
#include "debug.hpp"

#include <idpool.hpp>

#if _WIN32
#include <wepoll.h>
#endif

#include "net/protocol.hpp"
#include "net/netpkg.hpp"

#include "net/clientinfo.hpp"

#include "world/world.hpp"
#include "world/pc_clock.hpp"

#include "async.hpp"

namespace aoe {

typedef std::lock_guard<std::mutex> lock; // easier to read

static_assert(sizeof(int) >= sizeof(int32_t));
/*
 * Simple wrapper to make peers uniquely identifiable without leaking the ip
 * address and using a fixed width identifier to reduce network bandwidth.
 */
class SocketRef final {
public:
	IdPoolRef ref;
	SOCKET sock;

	SocketRef(IdPoolRef ref, SOCKET sock) : ref(ref), sock(sock) {}
};

class WorldEvent final {
public:
	IdPoolRef src; /** ref to peer that created this event. invalid_ref if from the server itself. */
	WorldEventType type;
	std::variant<std::nullopt_t, IdPoolRef, Entity, EventCameraMove, EntityTask, NetGamespeedControl> data;

	template<class... Args> WorldEvent(IdPoolRef src, WorldEventType type, Args&&... data) : src(src), type(type), data(data...) {}
};

class World;

/* Used for entity to query world info. */
class WorldView final {
	World &w;
public:
	WorldView(World &w) : w(w) {}

	Entity &at(IdPoolRef);
	Entity *try_get(IdPoolRef);
	Entity *try_get_alive(float x, float y, EntityType);
	Entity *nearest_prey(float x, float y, unsigned pid, float radius);
	bool try_convert(Entity&, Entity &aggressor);
	bool board_unit(Entity &unit, Entity &ship);
	const std::string &civ_name(unsigned player) const;
	void collect(unsigned player, const Resources &res);
	Entity *drop_site(const Entity &worker);
	void building_done(Entity &bld);
	bool inside(float x,float y) const;
	bool walkable(int x, int y, bool boat=false, unsigned playerid=0);
	bool route(Entity &unit, const Entity *target);
	bool can_dock(const Entity &ship, const Entity &dock);
	bool reachable(float x, float y, const Entity &target);
	std::optional<CampaignStance> campaign_stance(unsigned from, unsigned to) const;
	bool is_allied(unsigned pid_a, unsigned pid_b) const;
	bool campaign_auto_target(const Entity &unit, const Entity &target) const;
	bool is_steroids() const;
	const Development *player_dev(unsigned pid) const;
	bool trade_tick(Entity &ship);
};

struct SaveSlotSummary final {
	bool exists = false;
	unsigned map_mode = 0, map_index = 0, random_map = 0, width = 0, height = 0, player_count = 0;
	int civ = 0;
};
struct TrainQueue final {
	std::deque<EntityType> units;
	unsigned ticks = 0;
};

class IServer;
class Server;

// Chosen by the server before listening, never negotiated with peers.
enum class MatchMode { Offline, Online };

// Private, offline skirmish settings. Not part of lobby or network commands.
enum class ScoreMode : uint8_t { standard, score, time };
struct ScoreGoal {
	ScoreMode mode = ScoreMode::standard;
	unsigned target = 0; // whole points or game years
	static constexpr unsigned max_points = 99999;
	constexpr bool valid() const {
		switch (mode) {
		case ScoreMode::standard: return target == 0;
		case ScoreMode::score: return target && target <= max_points;
		// Original language.dll, entries 9780 through 9786.
		case ScoreMode::time: return target >= 3000 && target <= 15000 && (target - 3000) % 2000 == 0;
		}
		return false;
	}
	constexpr uint64_t deadline() const { return uint64_t(target) * pc::ticks_per_year; }
};
struct ScoreStatus {
	ScoreGoal goal{};
	unsigned remaining_years = 0;
	int64_t team_points = 0;
	unsigned members = 0;
	bool draw = false;
};

class World final {
	const MatchMode match_mode;
	std::mutex m, m_events;
	Terrain t;
	IdPool<Entity> entities;
	std::set<IdPoolRef> dirty_entities, spawned_entities, died_entities, killed_entities;
	IdPool<Particle> particles;
	std::set<IdPoolRef> spawned_particles;
	std::vector<Player> players;
	std::vector<PlayerAchievements> player_achievements;
	std::deque<WorldEvent> events_in, events_out;
	std::map<IdPoolRef, NetCamSet> views; // display area for each peer
	std::set<unsigned> resources_out;
	std::map<IdPoolRef, TrainQueue> train_queues;
	uint64_t strategy_ticks = 0;
	std::vector<unsigned char> pc_tiles;
	std::vector<int> land_regions;
	std::vector<unsigned> gate_owners;
	std::vector<std::vector<uint8_t>> player_fog;
	// Direct observations only. Sharing this instead of already-combined
	// views prevents an ally of two enemies from relaying their positions.
	std::vector<std::vector<uint8_t>> campaign_sight;
	void set_gate(int x, int y, unsigned pid);
	unsigned fog_ticks = 0, hud_sync_ticks = 0;
	// Set while tick() runs. The render thread then reads its snapshot instead of
	// waiting on m, so a long simulation step never freezes the picture.
	std::atomic<bool> ticking{false};
	unsigned wonder_team = 0, wonder_ticks = 0, objective_team = 0, objective_ticks = 0;
	// Only verified, fresh offline Standard campaign rules opt in.
	bool standard_wonders = false;
	unsigned wonder_years = 0;
	std::set<IdPoolRef> wonder_sites;
	void tick_standard_wonders(bool advance);
	bool cheat_steroids = false;
	uint32_t nofog_mask = 0;
	Terrain::CampaignData campaign_data;
	campaign::Kills campaign_kills;
	std::map<uint32_t, IdPoolRef> campaign_entity_ids; // Offline authored campaign only.
	bool campaign_loaded = false;
	bool campaign_has_enemies = false;
	bool uses_campaign_stances() const noexcept {
		return match_mode == MatchMode::Offline && map_mode == 2 && campaign_loaded &&
		       campaign_data.diplomacy_complete;
	}
	bool read_campaign_stances(std::istream &in);
	bool read_save(std::istream &in, bool importing);
	std::string game_root, load_path, campaign_briefing;
	int quick_civ = -1;
	// Local host preferences only; never populated from network scenario settings.
	unsigned player_start_age = 1, ai_start_age = 1;
	unsigned ai_level = 1, map_index = 0, map_mode = 0, random_map = 3;
	void separate_units();
	IdPoolRef add_objective(EntityType t, unsigned player, float x, float y);
	void update_objectives();
	ScoreGoal score_goal{};
	bool drawn = false;
	bool scored_skirmish() const {
		return match_mode == MatchMode::Offline && map_mode <= 1 && score_goal.mode != ScoreMode::standard;
	}
	void evaluate_score_goal();
	friend class Server;
	IServer *s;
	bool gameover;
	friend WorldView;
	friend class GameplayTest;
public:
	ScenarioSettings scn;
	std::atomic<unsigned> logic_gamespeed;
	std::atomic<bool> running;

	static constexpr double gamespeed_max = 3.0;
	static constexpr double gamespeed_min = 0.5;
	static constexpr double gamespeed_step = 0.25;

	explicit World(MatchMode mode = MatchMode::Offline);
	ProductionStatus production(IdPoolRef building);
	Development development(unsigned player);
	std::string apply_cheat(unsigned pid, const std::string &raw);
	bool save_game(const std::string &path);
	bool load_game(const std::string &path);
	static bool valid_offline_save(const std::string &bytes);
	static SaveSlotSummary peek_save(const std::string &path, MatchMode mode = MatchMode::Offline);
	void update_fog();

	void load_scn(const ScenarioSettings &scn);
	void load_sp_players();

	NetTerrainMod fetch_terrain(int x, int y, unsigned &w, unsigned &h);

	void eventloop(IServer &s, UI_TaskInfo *info);

	template<class... Args> void add_event(IdPoolRef src, WorldEventType type, Args&&... data) {
		std::lock_guard<std::mutex> lk(m_events);
		events_in.emplace_back(src, type, data...);
	}

	int non_gaia_players() const noexcept {
		size_t count = !players.empty() ? players.size() : scn.players.size();
		return count > first_player_idx ? int(count - first_player_idx) : 0;
	}

	void create_terrain();
	void create_players();
	void create_entities();
private:
	void startup(UI_TaskInfo *info);
	void send_initial_player_data(unsigned i, PlayerSetting &p);
	void sanitize_player_settings(Server&);

	IdPoolRef add_building(EntityType t, unsigned player, int x, int y);
	void add_unit(EntityType t, unsigned player, float x, float y);
	IdPoolRef add_unit(EntityType t, unsigned player, float x, float y, float angle, EntityState state=EntityState::alive);
	void add_resource(EntityType t, float x, float y, unsigned subimage);
	void add_berries(float x, float y);
	void add_gold(float x, float y);
	void add_stone(float x, float y);

	void spawn_unit(EntityType t, unsigned player, float x, float y);
	void spawn_unit(EntityType t, unsigned player, float x, float y, float angle);
	void spawn_particle(ParticleType t, float x, float y);
	IdPoolRef spawn_building(EntityType t, unsigned player, int x, int y);

	bool can_place(EntityType t, int x, int y);
	unsigned population(unsigned player, unsigned *cap = nullptr);
	unsigned population_halves(unsigned player, unsigned *cap = nullptr);
	void tick_training();
	unsigned age_buildings(unsigned player, unsigned current_age) const;
	bool can_advance(unsigned player) const;
	bool nomad_start() const { return match_mode == MatchMode::Offline && map_mode <= 1 && scn.age == 0; }
	bool can_found_nomad_center(unsigned player) const;
	void unload_transport(Entity &ship);
	bool research(unsigned player, bool gear, IdPoolRef lab = invalid_ref);
	bool start_technology(const Entity &lab, Upgrade upgrade);
	void prune_research(unsigned player);
	void equip_unit(Entity &unit, unsigned levels);
	bool queue_unit(Entity &building, EntityType type);
	void tick_strategy();
	Entity *nearest_enemy(const Entity &unit, float radius, std::vector<Entity *> *targets = nullptr);
	bool ai_build(Entity &worker, EntityType type, int base_x, int base_y);
	void task_build(Entity &worker, IdPoolRef src, EntityType t, int x, int y);

	void tick();
	void tick_entities();
	void tick_particles();
	void tick_players();
	void pump_events();
	void push_events();

	void push_entities();
	void push_particles();
	void push_scores();
	void push_resources();
	void push_hud_sync();
	void push_fog_sync();

	void cam_move(WorldEvent&);

	unsigned set_gamespeed(int v);
	void gamespeed_control(WorldEvent&);
	void push_gamespeed_control(WorldEvent&);

	void send_gameticks(unsigned);

	bool single_team() const noexcept;

	void stop(unsigned);

	void entity_kill(WorldEvent &ev);
	void entity_task(WorldEvent &ev);

	void nuke_ref(IdPoolRef);

	bool controls_player(IdPoolRef src, unsigned pid);

	void refresh_scores(bool territory = true);
	void send_scores();

	void send_resources();

	void send_player(IdPoolRef ref, NetPkg &pkg);
	void send_player(unsigned i, NetPkg &pkg);

	std::optional<unsigned> ref2idx(IdPoolRef) const noexcept;
};

class IServer {
private:
	std::condition_variable cv_active;
	std::mutex lk_active;
	bool m_active;
public:
	IServer();
	virtual ~IServer() = default;

	bool active() noexcept;
	void set_active(bool v);
	void wait_active(bool exp);

	virtual bool is_running() const noexcept =0;
	virtual void close() =0;

	virtual void broadcast(NetPkg &pkg, bool include_host=true) =0;
};

class Server final : public ServerSocketController, public IServer {
	ServerSocket s;
	std::thread simulation_thread;
	std::atomic<bool> m_running, m_match_failed{false};
	std::mutex m_peers;
	uint16_t port, protocol;
	std::map<Peer, ClientInfo> peers;
	IdPool<SocketRef> refs;
	// TODO move these into a world class or smth
	World w;
	std::map<std::string, std::vector<std::string>> civs;
	std::vector<std::string> civnames;

	friend Debug;
	friend World;
	friend class GameplayTest;
public:
	static constexpr unsigned max_peers = 255; // could be more. it's just to prevent DoS
	explicit Server(MatchMode mode = MatchMode::Online);
	bool online() const noexcept { return w.match_mode == MatchMode::Online; }
	bool match_failed() const noexcept { return m_match_failed.load(); }
	struct DiplomacyRow {
		unsigned pid, team;
		int64_t score;
		bool alive;
		std::string name, civ;
		uint32_t kills, losses, razings;
		int32_t economy;
		uint32_t religion, tech;
		unsigned color = 0;
		std::optional<CampaignStance> stance{}, reciprocal{};
	};
	struct CountdownStatus {
		unsigned wonder_team = 0, wonder_sec = 0, objective_team = 0, objective_sec = 0;
		unsigned wonder_years = 0; // offline campaign HUD only; wire time remains seconds
	};
	void set_quick_civ(int civ) { w.quick_civ = civ; }
	bool can_found_nomad_center(unsigned player) {
		std::lock_guard<std::mutex> lk(w.m);
		return w.can_found_nomad_center(player);
	}
	// Called only before listening, after configure_match. A save carries its
	// own policy and cannot inherit the last New Game screen's choice.
	bool set_offline_score_goal(ScoreGoal goal) {
		if (online() || w.map_mode > 1 || !w.load_path.empty() || !goal.valid()) return false;
		w.score_goal = goal;
		return true;
	}
	ScoreStatus score_status(unsigned pid) {
		std::lock_guard<std::mutex> lock(w.m);
		ScoreStatus status;
		status.draw = w.drawn;
		if (!w.scored_skirmish()) return status;
		status.goal = w.score_goal;
		if (status.goal.mode == ScoreMode::time && w.strategy_ticks < status.goal.deadline()) {
			const uint64_t left = status.goal.deadline() - w.strategy_ticks;
			status.remaining_years = unsigned((left + pc::ticks_per_year - 1) / pc::ticks_per_year);
		}
		if (pid >= first_player_idx && pid < w.players.size()) {
			for (unsigned i = first_player_idx; i < w.players.size(); ++i) {
				if (w.players[i].init.team != w.players[pid].init.team) continue;
				status.team_points += w.players[i].get_score().score;
				++status.members;
			}
		}
		return status;
	}
	void set_offline_start_ages(int player, int ai) {
		if (online()) return;
		w.player_start_age = player == 0 ? 0u : unsigned(std::clamp(player, 1, 5));
		w.ai_start_age = unsigned(std::clamp(ai, 1, 5));
	}
	void configure_match(const std::string &root, unsigned level, unsigned map, int pace,
	                     unsigned mode = 0, unsigned rmap = 3, const std::string &save_in = "") {
		w.logic_gamespeed = pace == 0 ? 3 : pace == 1 ? 4 : 6;
		w.map_index = map;
		w.map_mode = mode;
		w.random_map = rmap;
		w.game_root = root;
		w.load_path = save_in;
		w.ai_level = std::min(2u, level);
	}
	void cycle_speed() {
		std::lock_guard<std::mutex> guard(w.m);
		unsigned cur = w.logic_gamespeed.load();
		unsigned next = cur <= 3 ? 4 : cur == 4 ? 6 : cur == 6 ? 8 : 3;
		w.logic_gamespeed = next;
		if (m_running) {
			NetPkg pkg;
			pkg.set_gamespeed(NetGamespeedType::increase, next);
			broadcast(pkg);
		}
	}
	void cycle_stance(IdPoolRef ref) {
		std::lock_guard<std::mutex> guard(w.m);
		auto *u = w.entities.try_get(ref);
		if (!u || !u->is_alive()) return;
		uint8_t s = (uint8_t(u->stance) + 1) % 3;
		u->stance = UnitStance(s);
		u->anchor_x = u->x;
		u->anchor_y = u->y;
	}
	UnitStance entity_stance(IdPoolRef ref) {
		std::lock_guard<std::mutex> guard(w.m);
		auto *u = w.entities.try_get(ref);
		return u ? u->stance : UnitStance::aggressive;
	}
	std::vector<DiplomacyRow> diplomacy_rows(unsigned perspective = 0) {
		std::lock_guard<std::mutex> guard(w.m);
		std::vector<DiplomacyRow> out;
		for (unsigned i = first_player_idx; i < w.players.size(); ++i) {
			Player &p = w.players[i];
			auto sc = p.get_score();
			out.push_back({i, p.init.team, sc.score, p.alive, p.init.name, p.init.civilization(),
				sc.kills, sc.losses, sc.razings, sc.economy_score,
				sc.religion_score, sc.technology_score, p.init.color,
				WorldView(w).campaign_stance(perspective, i), WorldView(w).campaign_stance(i, perspective)});
		}
		return out;
	}
	void toggle_ally(unsigned me_pid, unsigned other_pid) {
		std::lock_guard<std::mutex> guard(w.m);
		if (me_pid < first_player_idx || other_pid < first_player_idx ||
		    me_pid >= w.players.size() || other_pid >= w.players.size() || me_pid == other_pid) return;
		if (const auto stance = WorldView(w).campaign_stance(me_pid, other_pid)) {
			// A unilateral declaration cannot change the other side's stance,
			// group existing teams or make the scenario end immediately.
			const auto next = *stance == CampaignStance::ally ? CampaignStance::enemy :
			                  *stance == CampaignStance::enemy ? CampaignStance::neutral : CampaignStance::ally;
			w.campaign_data.players[me_pid - 1].diplomacy[other_pid - 1] = uint8_t(next);
			w.update_fog();
			return;
		}
		unsigned my_team = w.players[me_pid].init.team ? w.players[me_pid].init.team : me_pid;
		w.players[me_pid].init.team = my_team;
		if (me_pid < w.scn.players.size()) w.scn.players[me_pid].team = my_team;
		unsigned next_team = w.players[other_pid].init.team == my_team ? (other_pid + 10u) : my_team;
		w.players[other_pid].init.team = next_team;
		if (other_pid < w.scn.players.size()) w.scn.players[other_pid].team = next_team;
		w.update_fog();
	}
	bool tribute(unsigned from_pid, unsigned to_pid, unsigned kind, int amount) {
		std::lock_guard<std::mutex> guard(w.m);
		if (from_pid < first_player_idx || to_pid < first_player_idx || kind > 3 ||
		    from_pid >= w.players.size() || to_pid >= w.players.size() || from_pid == to_pid || amount <= 0) return false;
		Player &src = w.players[from_pid], &dst = w.players[to_pid];
		if (!dst.alive) return false;
		Resources cost(kind == 1 ? amount : 0, kind == 0 ? amount : 0, kind == 2 ? amount : 0, kind == 3 ? amount : 0);
		if (!src.res.can_afford(cost)) return false;
		src.res -= cost;
		bool no_fee = src.development.learned(Upgrade::coinage) || src.init.civilization() == "Palmyran";
		int recv = no_fee ? amount : amount * 3 / 4;
		dst.res += Resources(kind == 1 ? recv : 0, kind == 0 ? recv : 0, kind == 2 ? recv : 0, kind == 3 ? recv : 0);
		// Score only the transfer itself, not the resources lost to the fee.
		src.achievements.tribute += recv;
		dst.achievements.tribute -= recv;
		w.resources_out.emplace(from_pid);
		w.resources_out.emplace(to_pid);
		return true;
	}
	bool cheats_enabled() {
		std::lock_guard<std::mutex> lock(w.m);
		return !online() && w.scn.cheating;
	}
	std::string apply_cheat(unsigned pid, const std::string &code) { return w.apply_cheat(pid, code); }
	CountdownStatus countdown_status() {
		std::lock_guard<std::mutex> guard(w.m);
		return {w.wonder_team, w.wonder_ticks, w.objective_team, w.objective_ticks, w.wonder_years};
	}
	std::string mission_briefing() {
		std::lock_guard<std::mutex> guard(w.m);
		return w.campaign_briefing;
	}
	bool save_game(const std::string &path) { return w.save_game(path); }
	void fog_snapshot(unsigned player, std::vector<uint8_t> &out) {
		std::lock_guard<std::mutex> guard(w.m);
		bool fully_lit = w.scn.full_light || (w.scn.explored && !w.scn.fog_of_war) ||
			(player < 32 && (w.nofog_mask & (1u << player)));
		if (player >= w.player_fog.size()) { out.clear(); return; }
		if (fully_lit) { out.assign(w.player_fog[player].size(), 2); return; }
		out = w.player_fog[player];
	}
	double match_speed() const { return w.logic_gamespeed.load() * World::gamespeed_step; }
	IdPoolRef gather_site(float x,float y,EntityType type) {
		std::lock_guard<std::mutex> guard(w.m);
		auto *site=WorldView(w).try_get_alive(x,y,type);
		return site ? site->ref : invalid_ref;
	}
	IdPoolRef hunt_site(float x, float y, unsigned pid) {
		std::lock_guard<std::mutex> guard(w.m);
		auto *site = WorldView(w).nearest_prey(x,y,pid,32.f);
		return site ? site->ref : invalid_ref;
	}
	bool select_trade_good(unsigned pid, IdPoolRef ref, unsigned good) {
		std::lock_guard<std::mutex> guard(w.m);
		auto *ship = w.entities.try_get(ref);
		if (!pid || !ship || ship->playerid != pid || !ship->is_alive() ||
		    ship->type != EntityType::trade_boat || good > unsigned(TradeGood::stone)) return false;
		ship->trade_good = TradeGood(good);
		return true;
	}
	TradeStatus trade_status(IdPoolRef ref) {
		std::lock_guard<std::mutex> guard(w.m);
		auto *ship = w.entities.try_get(ref);
		return ship ? ship->trade_status() : TradeStatus{};
	}
	unsigned cargo_count(IdPoolRef ref) {
		std::lock_guard<std::mutex> guard(w.m);
		auto *ship = w.entities.try_get(ref);
		return ship ? (unsigned)ship->passengers.size() : 0;
	}
	unsigned age_buildings(unsigned player) {
		std::lock_guard<std::mutex> guard(w.m);
		if (player >= w.players.size()) return 0;
		return w.age_buildings(player, w.players[player].development.age);
	}
	unsigned farm_supply(IdPoolRef ref) {
		std::lock_guard<std::mutex> guard(w.m);
		auto *farm=w.entities.try_get(ref);
		return farm ? farm->food_left : 0;
	}
	bool valid_site(EntityType type, int x, int y) {
		std::lock_guard<std::mutex> guard(w.m);
		return w.can_place(type,x,y);
	}
	ProductionStatus production(IdPoolRef building) { return w.production(building); }
	Development development(unsigned player) { return w.development(player); }
	bool ticking() const noexcept { return w.ticking.load(std::memory_order_relaxed); }
	void upgrade(IdPoolRef peer, IdPoolRef lab, Upgrade u) {
		EntityTask task(EntityTaskType::upgrade,lab,invalid_ref);
		task.info_value=unsigned(u);
		w.add_event(peer,WorldEventType::entity_task,task);
	}
	void research(IdPoolRef peer, IdPoolRef center, bool equipment) {
		w.add_event(peer, WorldEventType::entity_task, EntityTask(equipment ? EntityTaskType::equip : EntityTaskType::advance, center, invalid_ref));
	}
	~Server() override;

	void stop();
	void started() override;
	void close() override; // this will block till everything is stopped

	int mainloop(uint16_t port, uint16_t protocol, bool testing=false);

	bool process(const Peer &p, NetPkg &pkg, std::deque<uint8_t> &out);

	bool incoming(ServerSocket &s, const Peer &p) override;
	void dropped(ServerSocket &s, const Peer &p) override;

	void stopped() override;

	int proper_packet(ServerSocket &s, const std::deque<uint8_t> &q) override;
	bool process_packet(ServerSocket &s, const Peer &p, std::deque<uint8_t> &in, std::deque<uint8_t> &out, int processed) override;

	bool is_running() const noexcept override { return m_running.load(); }
private:
	bool chk_protocol(const Peer &p, std::deque<uint8_t> &out, NetPkg &pkg);
	bool chk_username(const Peer &p, std::deque<uint8_t> &out, const std::string &name);

	void change_username(const Peer &p, std::deque<uint8_t> &out, const std::string &name);
	bool set_scn_vars(const Peer &p, ScenarioSettings &scn);

	bool process_clientinfo(const Peer &p, NetPkg &pkg);
	bool process_playermod(const Peer &p, NetPlayerControl &ctl, std::deque<uint8_t> &out);
	bool process_entity_mod(const Peer &p, NetEntityMod &em, std::deque<uint8_t> &out);
	bool process_match_cmd(const Peer &p, const NetMatchCmd &c);

	bool cam_set(const Peer &p, NetCamSet &cam);

	void gamespeed_control(const Peer &p, const NetGamespeedControl &control);

	void start_game(const Peer &p);

	const Peer *try_peer(IdPoolRef);
	ClientInfo &get_ci(IdPoolRef);

	void broadcast(NetPkg &pkg, bool include_host=true) override;
	void broadcast(NetPkg &pkg, const Peer &exclude);
	void send(const Peer &p, NetPkg &pkg);

	IdPoolRef peer2ref(const Peer&);
};

class ClientView;

enum class ClientModFlags {
	scn = 1 << 0,
	ref = 1 << 1,
	terrain = 1 << 2,
};

class IClient {
protected:
	std::mutex m;

	IdPoolRef me;
	ScenarioSettings scn;
	unsigned modflags;

	unsigned playerindex, team_me;
	bool victory;
	std::atomic<bool> gameover;
	std::atomic<bool> m_connected;

	friend ClientView;
public:
	Game g;

	IClient();
	virtual ~IClient() = default;

	virtual bool is_running() const noexcept =0;
	bool connected() const noexcept { return m_connected; }

	virtual void stop() =0;

	virtual void claim_player(unsigned) =0;
	virtual void cam_move(float x, float y, float w, float h) =0;
	virtual void send_gamespeed_control(NetGamespeedType type) =0;

	virtual void send_chat_text(const std::string&) =0;
	virtual void send_start_game() =0;
	virtual void send_ready(bool) =0;
	virtual void send_players_resize(unsigned n) =0;

	virtual void send_set_player_name(unsigned idx, const std::string&) =0;
	virtual void send_set_player_civ(unsigned idx, unsigned civ) =0;
	virtual void send_set_player_team(unsigned idx, unsigned team) =0;
	virtual void send_set_player_color(unsigned idx, unsigned color) {}

	virtual void send_scn_vars(const ScenarioSettings &scn) =0;
	virtual void send_username(const std::string&) =0;

	virtual void entity_move(IdPoolRef, float x, float y) =0;
	virtual void entity_infer(IdPoolRef, IdPoolRef) =0;
	virtual void entity_repair(IdPoolRef, IdPoolRef) =0;
	virtual void entity_train(IdPoolRef, EntityType) =0;
	virtual void entity_build(IdPoolRef, EntityType, unsigned x, unsigned y) =0;
	virtual void entity_kill(IdPoolRef) =0;
	virtual void entity_advance(IdPoolRef) {}
	virtual void entity_equip(IdPoolRef) {}
	virtual void entity_upgrade(IdPoolRef, Upgrade) {}
	virtual void send_match_cmd(const NetMatchCmd&) {}
};

class LocalClient final : public IClient, IServer {
public:
	World w;

	LocalClient();

	// IServer
	void close() override;
	void broadcast(NetPkg &pkg, bool include_host=true) override;

	// IClient

	bool is_running() const noexcept override { return m_connected; }
	void stop() override;

	void event_loop(const ScenarioSettings &scn, UI_TaskInfo &info);

	void send_chat_text(const std::string&) override;
	void send_start_game() override;
	void send_ready(bool) override;
	void send_players_resize(unsigned n) override;
	void send_set_player_name(unsigned idx, const std::string&) override;
	void send_set_player_civ(unsigned idx, unsigned civ) override;
	void send_set_player_team(unsigned idx, unsigned team) override;
	void send_set_player_color(unsigned idx, unsigned color) override;

	void send_scn_vars(const ScenarioSettings &scn) override;
	void send_username(const std::string&) override;

	void claim_player(unsigned) override;
	void cam_move(float x, float y, float w, float h) override;
	void send_gamespeed_control(NetGamespeedType type) override;

	void entity_move(IdPoolRef, float x, float y) override;
	void entity_infer(IdPoolRef, IdPoolRef) override;
	void entity_repair(IdPoolRef, IdPoolRef) override;
	void entity_train(IdPoolRef, EntityType) override;
	void entity_build(IdPoolRef, EntityType, unsigned x, unsigned y) override;

	/** Try to destroy entity. */
	void entity_kill(IdPoolRef) override;
private:
	void set_scn_vars(const ScenarioSettings &scn);
};

class Client final : public IClient {
	TcpSocket s;
	std::thread reader_thread;
	std::string host;
	uint16_t port;
	std::atomic<bool> starting;

	std::map<IdPoolRef, ClientInfo> peers;
	std::vector<uint8_t> sendbuf;
	std::string initial_username;
	uint8_t gamespeed;
	friend Debug;
public:
	Client(const std::string &username);
	~Client() override {
		stop();
	}

	bool is_running() const noexcept override { return g.running; }
	bool is_joined() { lock lk(m); return m_connected && me != invalid_ref; }

	void start(const char *host, uint16_t port, bool run=true);
	void stop() override;
private:
	void mainloop();

	void add_chat_text(IdPoolRef, const std::string &s);
	void start_game();
	void set_scn_vars(const ScenarioSettings &scn);
	void set_username(const std::string &s);
	void playermod(const NetPlayerControl&);
	void peermod(const NetPeerControl&);
	void terrainmod(const NetTerrainMod&);
	void entitymod(const NetEntityMod&);
	void particlemod(NetPkg&);
	void resource_ctl(NetPkg&);
	void gameticks(unsigned n);
	void gamespeed_control(const NetGamespeedControl&);

	void set_me(IdPoolRef);
public:
	template<typename T> void send(T *ptr, int len=1) {
		s.send_fully(ptr, len);
	}

	template<typename T> void recv(T *ptr, int len=1) {
		s.recv_fully(ptr, len);
	}

	void send(NetPkg&);
	NetPkg recv();

	// protocol api functions

	void send_protocol(uint16_t version);
	uint16_t recv_protocol();

	void send_chat_text(const std::string&) override;
	void send_start_game() override;
	void send_ready(bool) override;
	void send_players_resize(unsigned n) override;
	void send_set_player_name(unsigned idx, const std::string&) override;
	void send_set_player_civ(unsigned idx, unsigned civ) override;
	void send_set_player_team(unsigned idx, unsigned team) override;
	void send_set_player_color(unsigned idx, unsigned color) override;

	void send_scn_vars(const ScenarioSettings &scn) override;
	void send_username(const std::string&) override;

	void claim_player(unsigned) override;
	void cam_move(float x, float y, float w, float h) override;
	void send_gamespeed_control(NetGamespeedType type) override;

	void entity_move(IdPoolRef, float x, float y) override;
	void entity_infer(IdPoolRef, IdPoolRef) override;
	void entity_repair(IdPoolRef, IdPoolRef) override;
	void entity_train(IdPoolRef, EntityType) override;
	void entity_build(IdPoolRef, EntityType, unsigned x, unsigned y) override;

	/** Try to destroy entity. */
	void entity_kill(IdPoolRef) override;
	void entity_advance(IdPoolRef) override;
	void entity_equip(IdPoolRef) override;
	void entity_upgrade(IdPoolRef, Upgrade) override;
	void send_match_cmd(const NetMatchCmd&) override;
	std::map<IdPoolRef, ClientInfo> peers_snapshot() { std::lock_guard<std::mutex> lk(m); return peers; }
	unsigned ready_count() { std::lock_guard<std::mutex> lk(m); unsigned n = 0; for (auto &kv : peers) if (kv.second.flags & (unsigned)ClientInfoFlags::ready) ++n; return n; }
};

class ClientView final {
public:
	IdPoolRef me;
	ScenarioSettings scn;
	bool gameover, victory;
	unsigned playerindex;

	ClientView();

	bool try_read(IClient&);
};

/*
 * since i've made the mistake multiple times to forget to call set_hdr, we can use this wrapper to take care of that.
 */
class PkgWriter final {
public:
	NetPkg &pkg;
	const NetPkgType type;

	PkgWriter(NetPkg &pkg, NetPkgType t, size_t n=0) : pkg(pkg), type(t) {
		if (n)
			pkg.data.resize(n);
	}

	~PkgWriter() {
		pkg.set_hdr(type);
	}
};

}
