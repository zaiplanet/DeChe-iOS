#pragma once

// Generated from Rise of Rome data2/empires.dat (1.0a): the sounds each object plays,
// by dat sound id, and the wavs each dat sound picks from. Do not edit by hand.

#include <cstdint>

#include "entity_info.hpp"

namespace aoe::pc {

struct SoundWav { int16_t res; uint8_t percent; const char *file; };
struct DatSound { int16_t id; uint16_t first; uint8_t count; };

/** select, created, dying, command, move, construction done, attack/work frame. -1 for none. */
struct UnitSounds { int16_t select, created, dying, command, move, built, attack; };

inline constexpr SoundWav sound_wavs[] = {
	{5002, 100, nullptr},
	{5003, 100, nullptr},
	{5008, 100, nullptr},
	{5009, 30, nullptr},
	{5010, 30, nullptr},
	{5011, 20, nullptr},
	{5012, 20, nullptr},
	{5014, 100, nullptr},
	{5017, 100, nullptr},
	{5016, 100, nullptr},
	{5018, 34, nullptr},
	{5019, 33, nullptr},
	{5021, 33, nullptr},
	{5022, 100, nullptr},
	{5111, 25, nullptr},
	{5112, 25, nullptr},
	{5116, 25, nullptr},
	{5190, 25, nullptr},
	{5111, 25, nullptr},
	{5112, 25, nullptr},
	{5116, 25, nullptr},
	{5190, 25, nullptr},
	{5105, 5, nullptr},
	{5106, 5, nullptr},
	{5190, 15, nullptr},
	{5191, 25, nullptr},
	{5193, 25, nullptr},
	{5214, 25, nullptr},
	{5105, 5, nullptr},
	{5106, 5, nullptr},
	{5116, 15, nullptr},
	{5191, 25, nullptr},
	{5193, 25, nullptr},
	{5214, 25, nullptr},
	{5029, 50, nullptr},
	{5177, 50, nullptr},
	{5030, 100, nullptr},
	{5108, 100, nullptr},
	{5041, 100, nullptr},
	{5038, 35, nullptr},
	{5039, 35, nullptr},
	{5040, 30, nullptr},
	{5065, 100, nullptr},
	{5037, 20, nullptr},
	{5053, 20, nullptr},
	{5158, 20, nullptr},
	{5171, 20, nullptr},
	{5206, 20, nullptr},
	{5005, 10, nullptr},
	{5006, 10, nullptr},
	{5054, 10, nullptr},
	{5075, 10, nullptr},
	{5118, 10, nullptr},
	{5143, 20, nullptr},
	{5167, 10, nullptr},
	{5180, 10, nullptr},
	{5217, 10, nullptr},
	{5055, 10, nullptr},
	{5056, 10, nullptr},
	{5057, 10, nullptr},
	{5058, 10, nullptr},
	{5059, 10, nullptr},
	{5060, 10, nullptr},
	{5061, 10, nullptr},
	{5062, 10, nullptr},
	{5063, 10, nullptr},
	{5064, 10, nullptr},
	{-1, 25, "desert1.wav"},
	{-1, 25, "desert2.wav"},
	{-1, 25, "desert3.wav"},
	{-1, 25, "desert4.wav"},
	{5071, 100, nullptr},
	{5070, 100, nullptr},
	{5074, 100, nullptr},
	{5077, 33, nullptr},
	{5078, 34, nullptr},
	{5079, 33, nullptr},
	{5080, 100, nullptr},
	{5000, 33, nullptr},
	{5081, 33, nullptr},
	{5082, 34, nullptr},
	{5085, 100, nullptr},
	{-1, 20, "forest1.wav"},
	{-1, 20, "forest2.wav"},
	{-1, 20, "forest3.wav"},
	{-1, 20, "forest4.wav"},
	{-1, 20, "owl.wav"},
	{5093, 100, nullptr},
	{5096, 100, nullptr},
	{-1, 10, "bird.wav"},
	{-1, 15, "birds1.wav"},
	{-1, 15, "forest4.wav"},
	{-1, 15, "grass2.wav"},
	{-1, 15, "grass3.wav"},
	{-1, 15, "wind1.wav"},
	{-1, 15, "wind2.wav"},
	{5107, 100, nullptr},
	{5026, 100, nullptr},
	{5123, 100, nullptr},
	{5122, 100, nullptr},
	{5125, 100, nullptr},
	{5126, 100, nullptr},
	{5166, 100, nullptr},
	{5129, 100, nullptr},
	{5132, 50, nullptr},
	{5133, 50, nullptr},
	{5027, 100, nullptr},
	{5105, 25, nullptr},
	{5138, 25, nullptr},
	{5139, 25, nullptr},
	{5140, 25, nullptr},
	{5142, 100, nullptr},
	{5162, 50, nullptr},
	{5173, 50, nullptr},
	{5075, 15, nullptr},
	{5076, 25, nullptr},
	{5128, 25, nullptr},
	{5143, 10, nullptr},
	{5164, 15, nullptr},
	{5180, 10, nullptr},
	{5144, 100, nullptr},
	{5148, 100, nullptr},
	{5043, 100, nullptr},
	{5009, 100, nullptr},
	{5048, 100, nullptr},
	{-1, 100, "ocean2.wav"},
	{-1, 15, "lake1.wav"},
	{-1, 15, "ocean1.wav"},
	{-1, 15, "ocean2.wav"},
	{-1, 15, "ocean3.wav"},
	{-1, 15, "ocean4.wav"},
	{-1, 25, "ocean5.wav"},
	{5180, 100, nullptr},
	{5159, 100, nullptr},
	{5122, 50, nullptr},
	{5123, 50, nullptr},
	{5092, 100, nullptr},
	{5165, 100, nullptr},
	{5176, 100, nullptr},
	{5186, 100, nullptr},
	{5196, 100, nullptr},
	{5201, 100, nullptr},
	{5044, 100, nullptr},
	{5207, 100, nullptr},
	{5208, 100, nullptr},
	{5216, 100, nullptr},
	{5118, 100, nullptr},
	{5054, 100, nullptr},
	{5217, 100, nullptr},
	{5005, 100, nullptr},
	{5143, 100, nullptr},
	{5006, 100, nullptr},
	{5180, 100, nullptr},
	{5075, 100, nullptr},
	{5239, 100, nullptr},
	{5240, 100, nullptr},
	{5241, 100, nullptr},
	{5242, 50, nullptr},
	{5243, 50, nullptr},
	{5244, 100, nullptr},
	{5263, 33, nullptr},
	{5264, 33, nullptr},
	{5265, 33, nullptr},
	{5245, 50, nullptr},
	{5246, 50, nullptr},
	{5261, 50, nullptr},
	{5262, 50, nullptr},
	{5251, 20, nullptr},
	{5252, 20, nullptr},
	{5253, 20, nullptr},
	{5254, 20, nullptr},
	{5255, 20, nullptr},
	{5248, 25, nullptr},
	{5271, 25, nullptr},
	{5272, 25, nullptr},
	{5273, 25, nullptr},
	{5268, 8, nullptr},
	{5269, 7, nullptr},
	{5270, 85, nullptr},
	{5282, 45, nullptr},
	{5283, 45, nullptr},
	{5284, 5, nullptr},
	{5277, 100, nullptr},
	{5280, 80, nullptr},
	{5281, 20, nullptr},
	{5285, 100, nullptr},
	{5278, 50, nullptr},
	{5279, 50, nullptr},
};

inline constexpr DatSound dat_sounds[] = {
	{0, 0, 1},
	{5, 1, 1},
	{8, 2, 1},
	{9, 3, 4},
	{10, 7, 1},
	{11, 8, 1},
	{12, 9, 1},
	{13, 10, 3},
	{15, 13, 1},
	{23, 14, 4},
	{24, 18, 4},
	{26, 22, 6},
	{28, 28, 6},
	{35, 34, 2},
	{36, 36, 1},
	{41, 37, 1},
	{43, 38, 1},
	{44, 39, 3},
	{45, 42, 1},
	{47, 43, 5},
	{48, 48, 9},
	{52, 57, 10},
	{62, 67, 4},
	{64, 71, 1},
	{65, 72, 1},
	{67, 73, 1},
	{70, 74, 3},
	{71, 77, 1},
	{72, 78, 3},
	{75, 81, 1},
	{80, 82, 5},
	{82, 87, 1},
	{92, 88, 1},
	{95, 89, 7},
	{96, 96, 1},
	{97, 97, 1},
	{104, 98, 1},
	{105, 99, 1},
	{110, 100, 1},
	{113, 101, 1},
	{114, 102, 1},
	{116, 103, 1},
	{118, 104, 2},
	{120, 106, 1},
	{121, 107, 4},
	{123, 111, 1},
	{126, 112, 2},
	{127, 114, 6},
	{128, 120, 1},
	{133, 121, 1},
	{135, 122, 1},
	{136, 123, 1},
	{137, 124, 1},
	{138, 125, 1},
	{142, 126, 6},
	{144, 132, 1},
	{148, 133, 1},
	{151, 134, 2},
	{156, 136, 1},
	{158, 137, 1},
	{167, 138, 1},
	{170, 139, 1},
	{175, 140, 1},
	{183, 141, 1},
	{185, 142, 1},
	{189, 143, 1},
	{190, 144, 1},
	{200, 145, 1},
	{201, 146, 1},
	{202, 147, 1},
	{203, 148, 1},
	{204, 149, 1},
	{205, 150, 1},
	{206, 151, 1},
	{207, 152, 1},
	{208, 153, 1},
	{209, 154, 1},
	{210, 155, 1},
	{211, 156, 1},
	{212, 157, 2},
	{213, 159, 1},
	{215, 160, 3},
	{216, 163, 2},
	{217, 165, 2},
	{221, 167, 5},
	{224, 172, 4},
	{226, 176, 3},
	{228, 179, 3},
	{229, 182, 1},
	{230, 183, 2},
	{231, 185, 1},
	{232, 186, 2},
};

inline constexpr UnitSounds unit_sounds[] = {
	{185, -1, 70, -1, -1, 185, -1}, // town_center (109)
	{15, -1, 70, -1, -1, 15, -1}, // barracks (12)
	{113, -1, 70, -1, -1, 113, -1}, // house (70)
	{92, -1, 70, -1, -1, 92, -1}, // granary (68)
	{170, -1, 70, -1, -1, 170, -1}, // storage_pit (103)
	{123, -1, 70, -1, -1, 123, -1}, // market (84)
	{167, -1, -1, -1, -1, 167, -1}, // farm (50)
	{8, -1, 70, -1, -1, 8, -1}, // range (87)
	{104, -1, 70, -1, -1, 104, -1}, // stable (101)
	{175, -1, 70, -1, -1, 175, -1}, // temple (104)
	{0, -1, 70, -1, -1, 0, -1}, // academy (0)
	{67, -1, 70, -1, -1, 67, -1}, // siege (49)
	{116, -1, 70, -1, -1, 116, -1}, // government (82)
	{120, -1, 72, -1, -1, 120, -1}, // dock (45)
	{183, -1, 70, -1, -1, 183, 9}, // tower (79)
	{189, -1, -1, -1, -1, 189, -1}, // wall (72)
	{133, -1, 70, -1, -1, 133, -1}, // wonder (276)
	{189, -1, -1, -1, -1, 189, -1}, // gate (72)
	{-1, -1, -1, -1, -1, -1, -1}, // bird1
	{47, 114, 52, 206, 206, -1, 121}, // villager (83)
	{47, 97, 52, 207, 206, -1, 137}, // worker_wood1 (123)
	{47, 97, 52, 207, 206, -1, 137}, // worker_wood2 (123)
	{47, 97, 52, 208, 206, -1, 148}, // worker_gold (251)
	{47, 97, 52, 208, 206, -1, 148}, // worker_stone (124)
	{47, 97, 52, 203, 206, -1, 75}, // worker_berries (120)
	{47, 144, 52, 201, 206, -1, 96}, // builder (118)
	{47, 97, 52, 48, 48, -1, 71}, // farmer (259)
	{47, 97, 52, 204, 206, -1, 110}, // hunter (122)
	{126, 128, 52, 127, 127, -1, 121}, // melee1 (73)
	{47, 158, 52, 48, 48, -1, -1}, // priest (125)
	{126, 128, 52, 127, 127, -1, 9}, // archer (4)
	{126, 128, 105, 156, 156, -1, 121}, // scout (299)
	{151, 128, 41, 156, 156, -1, 23}, // cavalry (37)
	{126, 128, 52, 127, 127, -1, 26}, // hoplite (93)
	{43, 43, 12, 135, 135, -1, 44}, // catapult (35)
	{151, 128, 41, 156, 156, -1, 9}, // horse_archer (39)
	{212, 212, 216, 213, 213, -1, 28}, // camel (338)
	{64, 128, 64, 200, 200, -1, 65}, // war_elephant (46)
	{11, 11, 12, 135, 135, -1, 13}, // ballista (11)
	{126, 128, 52, 127, 127, -1, 215}, // slinger (347)
	{126, 128, 52, 127, 127, -1, 28}, // swordsman (75)
	{151, 128, 45, 156, 156, -1, 136}, // chariot_archer (41)
	{64, 128, 64, 200, 200, -1, 13}, // elephant_archer (25)
	{151, 128, 45, 156, 156, -1, 121}, // chariot (40)
	{120, 36, 35, 138, 138, -1, -1}, // fishing_boat (13)
	{190, 190, 35, 138, 138, -1, 13}, // warship (19)
	{120, 36, 35, 138, 138, -1, -1}, // transport_boat (17)
	{190, 190, 35, 138, 138, -1, 224}, // fire_galley (360)
	{120, 36, 35, 138, 138, -1, -1}, // trade_boat (15)
	{-1, -1, 209, -1, -1, -1, -1}, // gazelle (65)
	{-1, -1, -1, -1, -1, -1, -1}, // dead_gazelle
	{-1, -1, 64, -1, -1, -1, 65}, // elephant (48)
	{-1, -1, -1, -1, -1, -1, -1}, // dead_elephant
	{-1, -1, 209, -1, -1, -1, 118}, // lion (126)
	{-1, -1, -1, -1, -1, -1, -1}, // dead_lion
	{-1, -1, 5, -1, -1, -1, 82}, // crocodile (1)
	{-1, -1, -1, -1, -1, -1, -1}, // dead_crocodile
	{-1, -1, -1, -1, -1, -1, -1}, // fish
	{-1, -1, -1, -1, -1, -1, -1}, // berries
	{-1, -1, -1, -1, -1, -1, -1}, // gold
	{-1, -1, -1, -1, -1, -1, -1}, // stone
	{-1, -1, -1, -1, -1, -1, -1}, // desert_tree1
	{-1, -1, -1, -1, -1, -1, -1}, // desert_tree2
	{-1, -1, -1, -1, -1, -1, -1}, // desert_tree3
	{-1, -1, -1, -1, -1, -1, -1}, // desert_tree4
	{-1, -1, -1, -1, -1, -1, -1}, // grass_tree1
	{-1, -1, -1, -1, -1, -1, -1}, // grass_tree2
	{-1, -1, -1, -1, -1, -1, -1}, // grass_tree3
	{-1, -1, -1, -1, -1, -1, -1}, // grass_tree4
	{-1, -1, -1, -1, -1, -1, -1}, // dead_tree1
	{-1, -1, -1, -1, -1, -1, -1}, // dead_tree2
	{-1, -1, -1, -1, -1, -1, -1}, // artifact
	{-1, -1, -1, -1, -1, -1, -1}, // ruins
	{210, 210, 70, 211, 211, -1, 13}, // bigdaddy (372)
	{-1, -1, -1, -1, -1, -1, -1}, // photon_man (274)
	{-1, -1, -1, -1, -1, -1, -1}, // emc2 (248)
	{231, 229, 232, 230, 230, -1, 228}, // pow (398)
	{47, 114, 52, 206, 206, -1, 121}, // medusa (298)
	{210, 210, 70, 211, 211, -1, -1}, // big_momma (397)
	{221, -1, 70, 221, 221, -1, 217}, // stormbilly (386)
	{126, 128, 52, 127, 127, -1, 9}, // hero_perseus (58)
	{151, 128, 41, 156, 156, -1, 24}, // hero_alexander (62)
	{126, 128, 52, 127, 127, -1, 28}, // hero_xerxes (63)
	{126, 128, 52, 127, 127, -1, -1}, // hero_jason (227)
	{47, 158, 52, 48, 48, -1, -1}, // hero_blind_priest (228)
	{151, 128, 52, 156, 156, -1, -1}, // hero_invisible_demon (229)
	{151, 128, 41, 156, 156, -1, 24}, // hero_hector (233)
	{151, 128, 41, 156, 156, -1, 24}, // hero_12 (239)
	{64, 128, 64, 200, 200, -1, 226}, // hero_hannibal (375)
	{151, 128, 41, 156, 156, -1, 24}, // hero_caesar (376)
	{190, 190, 35, 138, 138, -1, 44}, // hero_cleopatra (377)
	{151, 128, 41, 156, 156, -1, 24}, // hero_vercingetorix (381)
	{47, 158, 52, 48, 48, -1, -1}, // hero_archimedes (382)
	{190, 190, 35, 138, 138, -1, 44}, // catapult_trireme (250)
	{190, 190, 35, 138, 138, -1, 44}, // juggernaught (277)
	{126, 128, 52, 127, 127, -1, 28}, // campaign_legion (282)
	{-1, -1, -1, -1, -1, -1, -1}, // discovery_site
	{-1, -1, -1, -1, -1, -1, -1}, // syracuse_forum_flag
};
static_assert(sizeof(unit_sounds) / sizeof(unit_sounds[0]) == (unsigned)EntityType::max);

/** Audio key of sound_wavs[i]: its DRS resource id, or 100000 + i for a loose sound/ file. */
constexpr int wav_key(unsigned i) { return sound_wavs[i].res >= 0 ? sound_wavs[i].res : 100000 + int(i); }

inline const UnitSounds &sounds_of(EntityType type) {
	static constexpr UnitSounds none{-1, -1, -1, -1, -1, -1, -1};
	return (unsigned)type < (unsigned)EntityType::max ? unit_sounds[(unsigned)type] : none;
}

namespace sound {
inline constexpr int16_t build = 201;
inline constexpr int16_t repair = 205;
inline constexpr int16_t wood = 207;
inline constexpr int16_t mine = 208;
inline constexpr int16_t forage = 203;
inline constexpr int16_t hunt = 204;
inline constexpr int16_t farm = 48;
inline constexpr int16_t fish = 202;
inline constexpr int16_t attack_warning = 10;
inline constexpr int16_t terrain_grass = 95;
inline constexpr int16_t terrain_water = 142;
inline constexpr int16_t terrain_desert = 62;
inline constexpr int16_t terrain_forest = 80;
}

}
