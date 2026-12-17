#pragma once

#include <SDL2/SDL_mixer.h>

#include <cstddef>

#include <memory>
#include <map>
#include <string>
#include <mutex>
#include <optional>
#include <vector>

class IniParser;

namespace aoe {

enum class MusicId {
	menu,
	success,
	fail,
	game,
};

enum class TauntId {
	yes,
	no,
	food,
	wood,
	gold,
	stone,
	ehh,
	nice_try,
	yay,
	in_town,
	owaah,
	join,
	disagree,
	start,
	alpha,
	attack,
	haha,
	mercy,
	hahaha,
	satisfaction,
	nice,
	wtf,
	get_out,
	let_go, //???
	yeah,
	max,
};

enum class SfxPriority {
	high,
	medium,
	low,
};

enum class SfxId {
	ui_click,
	hud_click,
	chat,
	towncenter,
	barracks,
	bld_die_random,
	bld_die1,
	bld_die2,
	bld_die3,
	player_resign,
	gameover_defeat,
	gameover_victory,
	villager_random,
	villager1,
	villager2,
	villager3,
	villager4,
	villager5,
	villager6,
	villager7,
	villager_die_random,
	villager_die1,
	villager_die2,
	villager_die3,
	villager_die4,
	villager_die5,
	villager_die6,
	villager_die7,
	villager_die8,
	villager_die9,
	villager_die10,
	villager_attack_random,
	villager_attack1,
	villager_attack2,
	villager_attack3,
	villager_spawn,
	worker_wood_attack,
	worker_miner_attack,
	worker_berries_attack,
	melee_spawn,
	priest,
	priest_attack_random,
	priest_attack1,
	priest_attack2,
	queue_error,
	invalid_select,
	research_done,
	age_done,
	farm_died,
};

class Audio final {
	int freq, channels;
	Uint16 format;

	std::unique_ptr<Mix_Music, decltype(&Mix_FreeMusic)> music;
	bool enable_music, enable_sound;
	float music_vol, sfx_vol;
	std::string music_file;
	unsigned game_track = 0;
	std::string music_dir;

	std::mutex m_mix;
	std::map<TauntId, std::unique_ptr<Mix_Chunk, decltype(&Mix_FreeChunk)>> taunts;
	std::map<SfxId, std::unique_ptr<Mix_Chunk, decltype(&Mix_FreeChunk)>> sfx;
	// PC wavs by key: kept as file bytes, decoded the first time they play.
	std::map<int, std::vector<uint8_t>> wav_bytes;
	std::map<int, std::unique_ptr<Mix_Chunk, decltype(&Mix_FreeChunk)>> wavs;
	int play_chunk(Mix_Chunk *chunk, SfxPriority prio, float gain, float pan, int loops, int ms);
public:
	std::map<MusicId, std::string> jukebox;

	bool play_taunts;

	Audio();
	~Audio();

	constexpr bool is_open() const noexcept { return freq && format; }

	void open(int chunksz);
	void open(int freq, Uint16 format, int channels, int chunksz);
	void close();
	void load(IniParser&);

	/** Force stop all audio playing. */
	void panic();
	/** Force stop all audio playing and clear audio caches. */
	void reset();

	void play_music(const char *file, int loops=0);
	void play_music(MusicId id, int loops=0);

	void stop_music();
	void update_music();

	void set_enable_music(bool);
	void set_enable_sound(bool);

	void set_music_volume(double); // [0, 1]
	void set_sound_volume(double); // [0, 1]

	constexpr bool is_enabled_music() const noexcept { return enable_music; }
	constexpr bool is_enabled_sound() const noexcept { return enable_sound; }

	constexpr float get_music_volume() const noexcept { return music_vol; }
	constexpr float get_sound_volume() const noexcept { return sfx_vol; }

	void load_taunt(TauntId id, const char *file);
	void load_taunt(TauntId id, const std::vector<uint8_t> &data);
	void play_taunt(TauntId id);

	/** Check if text should trigger taunt sound effect. */
	std::optional<TauntId> is_taunt(const std::string&);

	void load_sfx(SfxId id, const std::vector<uint8_t> &data);
	bool has_sfx(SfxId id) const { return sfx.count(id) != 0; }
	// gain 0..1 and pan -1 (left) .. 1 (right) apply to this play only.
	void play_sfx(SfxId id, int loops=0, float gain=1.f, float pan=0.f);

	void add_wav(int key, std::vector<uint8_t> &&data);
	bool has_wav(int key) const { return wav_bytes.count(key) != 0; }
	/** Play a wav added with add_wav. ms > 0 cuts it after that long. Returns the channel, or -1. */
	int play_wav(int key, SfxPriority prio, float gain=1.f, float pan=0.f, int ms=-1);
	void fade_out(int channel, int ms);
	bool is_playing(int channel);
};

}
