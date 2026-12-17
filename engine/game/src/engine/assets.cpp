#include "../world/cheat_sprites.hpp"
#include "assets.hpp"
#include "../world/pc_rules.hpp"
#ifdef BB_IOS
#include "bb_ios.h"
#define BB_DRS(dir, name, alt) bb::drs_path(dir, name, alt)
#else
#define BB_DRS(dir, name, alt) ((dir) + "/data/" name)
#endif

#include "../engine.hpp"

#include "../legacy/legacy.hpp"
#include "../legacy/strings.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "../world/pc_sounds.hpp"

#pragma clang diagnostic ignored "-Wmacro-redefined"

namespace aoe {

using namespace gfx;
using namespace io;

LanguageData old_lang;

class Background final {
public:
	io::DrsBkg drs;
	std::unique_ptr<SDL_Palette, decltype(&SDL_FreePalette)> pal;
	gfx::Image img;
	BackgroundColors cols;

	Background();

	void load(io::DRS&, io::DrsId);

	operator SDL_Surface*() { return img.surface.get(); }
};

Background::Background() : drs(), pal(nullptr, SDL_FreePalette), img(), cols() {}

void Background::load(DRS &drs, DrsId id) {
	this->drs = DrsBkg(drs.open_bkg(id));
	pal = drs.open_pal((DrsId)this->drs.pal_id);
#ifdef BB_IOS
	Slp slp;
	for (int k = 2; k >= 0; --k) {
		try {
			slp = drs.open_slp((DrsId)this->drs.bkg_id[k]);
			break;
		} catch (std::exception&) {
			if (k == 0)
				throw;
		}
	}
#else
	auto slp = drs.open_slp((DrsId)this->drs.bkg_id[2]);
#endif
	img.load(pal.get(), slp, 0, 0, id);

	for (unsigned i = 0; i < 6; ++i)
		cols.border[i] = pal->colors[this->drs.bevel_col[i]];
}

IdPoolRef ImageSet::at(unsigned color, unsigned index) const {
	assert(dynamic);
	assert(imgs.size() % MAX_PLAYERS == 0);

	size_t image_count = imgs.size() / MAX_PLAYERS;
	return imgs.at((color % MAX_PLAYERS) * image_count + index % image_count);
}

IdPoolRef ImageSet::try_at(unsigned index) const {
	return try_at(0, index);
}

IdPoolRef ImageSet::try_at(unsigned color, unsigned index) const {
	if (imgs.empty())
		return invalid_ref;
	if (!dynamic)
		return imgs[index % imgs.size()];

	size_t image_count = imgs.size() / MAX_PLAYERS;
	if (!image_count)
		return imgs[index % imgs.size()];
	return imgs[((color % MAX_PLAYERS) * image_count + index % image_count) % imgs.size()];
}

void Animation::load(io::DRS &drs, const SDL_Palette *pal, io::DrsId id) {
	Slp slp(drs.open_slp((DrsId)id));
	if (slp.frames.empty()) throw std::runtime_error("Empty animation "+std::to_string((unsigned)id));

	// Original water SLPs store glints in seven palette slots. The
	// default palette leaves them black. Bake the cycle once so scrolling
	// and animation need no texture uploads or per-pixel work at runtime.
	bool water=id==DrsId::trn_water || id==DrsId::trn_deepwater;
	bool shore=id==DrsId::trn_water_desert || id==DrsId::trn_water_overlay;
	if (water && slp.frames.size()<4) throw std::runtime_error("Missing flat water tiles");
	const auto compact_sheet = compact_cheat_sheet(static_cast<unsigned>(id));
	const bool compact = compact_sheet.frames && slp.frames.size() == compact_sheet.frames * compact_sheet.directions;
	const auto source_frame = [compact, compact_sheet](unsigned i) {
		return compact ? compact_cheat_source_frame(compact_sheet, i) : i;
	};
	const unsigned count = water ? 4*7 : compact ? 5*compact_sheet.frames : slp.frames.size();
	images.reset(new Image[all_count = image_count = count]);
	dynamic = false;

	for (unsigned i = 0; i < image_count; ++i) {
		if (images[i].load(pal, slp, water ? i%4 : source_frame(i), 0, id)) {
			dynamic = true;
			break;
		}
		if (water || shore) {
			auto *surface=images[i].surface.get();
			const unsigned char tones[]={23,22,21,20,21,22,23};
			for (int y=0;y<surface->h;++y) {
				auto *row=static_cast<unsigned char *>(surface->pixels)+y*surface->pitch;
				for (int x=0;x<surface->w;++x)
					if (row[x]>=248 && row[x]<=254)
						row[x]=tones[(row[x]-248+(water ? i/4 : 0))%7]+(id==DrsId::trn_deepwater ? 1 : 0);
			}
		}
	}

	if (!dynamic)
		return;

	// restart parsing as we need one for every player
	images.reset(new Image[all_count = image_count * MAX_PLAYERS]);

	for (unsigned p = 0; p < MAX_PLAYERS; ++p)
		for (unsigned i = 0; i < image_count; ++i)
			images[p * image_count + i].load(pal, slp, source_frame(i), p, id);
}

Image &Animation::subimage(unsigned index, unsigned player) {
	return dynamic ? images[(player % MAX_PLAYERS) * image_count + index % image_count] : images[index % image_count];
}

Assets::Assets(Engine &eng, const std::string &path)
	: drs_gifs(), path(path), drs_ids(), bkg_cols(), ts_ui(), gif_cursors()
{
	ZoneScoped;
	// TODO use engine view to prevent crash when closed while ctor is still running
	UI_TaskInfo info(eng.ui_async("Verifying game data", "Loading interface data", 7));

	eng.sfx.reset();

	load_gfx(eng, info);
	load_str(eng, info);
	load_audio(eng, info);
}

void Assets::load_gfx(Engine &eng, UI_TaskInfo &info) {
	ZoneScoped;

	DRS drs_ui(path + "/data/Interfac.drs");

	Background bkg_main, bkg_singleplayer, bkg_multiplayer, bkg_editor_menu, bkg_victory, bkg_defeat, bkg_mission, bkg_achievements;
	gfx::ImagePacker p;

	{
		ZoneScopedN("load backgrounds");
		bkg_main.load(drs_ui, DrsId::bkg_main_menu); bkg_cols[DrsId::bkg_main_menu] = bkg_main.cols;
		bkg_singleplayer.load(drs_ui, DrsId::bkg_singleplayer); bkg_cols[DrsId::bkg_singleplayer] = bkg_singleplayer.cols;
		bkg_multiplayer.load(drs_ui, DrsId::bkg_multiplayer); bkg_cols[DrsId::bkg_multiplayer] = bkg_multiplayer.cols;
		bkg_editor_menu.load(drs_ui, DrsId::bkg_editor_menu); bkg_cols[DrsId::bkg_editor_menu] = bkg_editor_menu.cols;
		bkg_victory.load(drs_ui, DrsId::bkg_victory); bkg_cols[DrsId::bkg_victory] = bkg_victory.cols;
		bkg_defeat.load(drs_ui, DrsId::bkg_defeat); bkg_cols[DrsId::bkg_defeat] = bkg_defeat.cols;
		bkg_mission.load(drs_ui, DrsId::bkg_mission); bkg_cols[DrsId::bkg_mission] = bkg_mission.cols;
		bkg_achievements.load(drs_ui, DrsId::bkg_achievements); bkg_cols[DrsId::bkg_achievements] = bkg_achievements.cols;

		// register images for packer
		drs_ids[DrsId::bkg_main_menu] = p.add_img(0, 0, bkg_main);
		drs_ids[DrsId::bkg_singleplayer] = p.add_img(0, 0, bkg_singleplayer);
		drs_ids[DrsId::bkg_multiplayer] = p.add_img(0, 0, bkg_multiplayer);
		drs_ids[DrsId::bkg_editor_menu] = p.add_img(0, 0, bkg_editor_menu);
		drs_ids[DrsId::bkg_victory] = p.add_img(0, 0, bkg_victory);
		drs_ids[DrsId::bkg_defeat] = p.add_img(0, 0, bkg_defeat);
		drs_ids[DrsId::bkg_mission] = p.add_img(0, 0, bkg_mission);
		drs_ids[DrsId::bkg_achievements] = p.add_img(0, 0, bkg_achievements);
	}

	Animation gif_tech_icons, gif_menu_btn_small0, gif_menu_btn_medium0, gif_menubar0, gif_building_icons, gif_task_icons, gif_unit_icons, gif_hpbar;
	Animation gif_moveto, gif_explode1, gif_explode2;
	Image img_dialog0, img_dialog_editor, img_dialog_stone, img_dialog_wood;
	auto pal = drs_ui.open_pal(DrsId::pal_default);
	{
		ZoneScopedN("Loading user interface");

		gif_menu_btn_small0.load(drs_ui, pal.get(), DrsId::gif_menu_btn_small0);
		gif_menu_btn_medium0.load(drs_ui, pal.get(), DrsId::gif_menu_btn_medium0);
		gif_menubar0.load(drs_ui, pal.get(), DrsId::gif_menubar0);
		auto slp = drs_ui.open_slp(DrsId::img_dialog0);
		img_dialog0.load(pal.get(), slp, 0, 0, DrsId::img_dialog0);
#ifdef BB_IOS
		// Textured panels for the touch HUD and menus (PC dialog backgrounds).
		try {
			auto stone = drs_ui.open_slp(DrsId::img_dialog_stone);
			img_dialog_stone.load(pal.get(), stone, 0, 0, DrsId::img_dialog_stone);
			auto wood = drs_ui.open_slp(DrsId::img_dialog_wood);
			img_dialog_wood.load(pal.get(), wood, 0, 0, DrsId::img_dialog_wood);
		} catch (std::exception&) {}
#endif
		gif_cursors.load(drs_ui, pal.get(), DrsId::gif_cursors);
#ifdef BB_IOS
		try {
			slp = drs_ui.open_slp(DrsId::img_editor);
		} catch (std::exception&) {
			slp = drs_ui.open_slp(DrsId::img_dialog0);
		}
#else
		slp = drs_ui.open_slp(DrsId::img_editor);
#endif
		img_dialog_editor.load(pal.get(), slp, 0, 0, DrsId::img_editor);

#define load_gif(id) id.load(drs_ui, pal.get(), DrsId::id)
		load_gif(gif_building_icons);
		load_gif(gif_tech_icons);
		load_gif(gif_task_icons);
		load_gif(gif_unit_icons);
		load_gif(gif_hpbar);
		load_gif(gif_moveto);
#undef load_gif
	}

	Animation trn_water_desert, trn_desert_overlay, trn_water_overlay;
	Animation trn_desert, trn_grass, trn_water, trn_deepwater;
	info.next("Loading terrain data");
	{
		ZoneScopedN("Loading terrain data");

		DRS drs_border(BB_DRS(path, "Border.drs", "graphic.drs"));

		trn_water_desert.load(drs_border, pal.get(), DrsId::trn_water_desert);
		trn_desert_overlay.load(drs_border, pal.get(), DrsId::trn_desert_overlay);
		trn_water_overlay.load(drs_border, pal.get(), DrsId::trn_water_overlay);

		DRS drs_terrain(BB_DRS(path, "Terrain.drs", "graphic.drs"));

		trn_desert.load(drs_terrain, pal.get(), DrsId::trn_desert);
		trn_grass.load(drs_terrain, pal.get(), DrsId::trn_grass);
		trn_water.load(drs_terrain, pal.get(), DrsId::trn_water);
		trn_deepwater.load(drs_terrain, pal.get(), DrsId::trn_deepwater);
	}

	std::map<DrsId, Animation> buildings, extra_units, extra_units2;
	Animation bld_construct2, bld_construct3;
	Animation gif_bld_fire1, gif_bld_fire2, gif_bld_fire3;
	Animation gif_bird1, gif_bird1_shadow, gif_bird1_glide, gif_bird1_glide_shadow;
	Animation gif_bird2, gif_bird2_shadow, gif_bird2_glide, gif_bird2_glide_shadow;
	Animation gif_villager_stand, gif_villager_move, gif_villager_attack, gif_villager_die1, gif_villager_die2, gif_villager_decay;
	Animation gif_worker_wood_stand, gif_worker_wood_move, gif_worker_wood_attack1, gif_worker_wood_attack2, gif_worker_wood_die, gif_worker_wood_decay;
	Animation gif_worker_miner_stand, gif_worker_miner_move, gif_worker_miner_attack, gif_worker_miner_die, gif_worker_miner_decay;
	Animation gif_worker_berries_attack;
	Animation gif_melee1_stand, gif_melee1_move, gif_melee1_attack, gif_melee1_die, gif_melee1_decay;
	Animation gif_priest_stand, gif_priest_move, gif_priest_attack, gif_priest_die, gif_priest_decay;
	Image img_berries, img_desert_tree1, img_desert_tree2, img_desert_tree3, img_desert_tree4;
	Image img_grass_tree1, img_grass_tree2, img_grass_tree3, img_grass_tree4, img_dead_tree1, img_dead_tree2, img_decay_tree;
	Animation gif_gold, gif_stone;
	Image img_bld_debris;

	info.next("Loading game entities data");
	{
		ZoneScopedN("Loading game entities data");

		DRS drs_graphics(BB_DRS(path, "graphics.drs", "graphic.drs")); // NOTE official installer uses lowercase g in graphics

		for (const auto &style : pc::buildings)
			for (const auto &era : style)
				for (const auto &b : era)
					for (unsigned key : {b.base, b.color}) {
						auto id = (DrsId)key;
						// Some expansion sprites already contain their player colors.
						if (!buildings.count(id) && drs_graphics.contains(id, DrsKind::slp))
							buildings[id].load(drs_graphics, pal.get(), id);
					}
		// Extra PC animation sheets share the asset cache across world, units, and units2 atlases.
		for (const auto &unit : entity_img_info) {
			if (unit.type < EntityType::builder || unit.type==EntityType::melee1 || unit.type==EntityType::priest) continue;
			bool in_units2 = unit.type == EntityType::campaign_legion || is_campaign_hero(unit.type) || is_cheat_unit(unit.type) || unit.type == EntityType::elephant_archer || unit.type == EntityType::fire_galley;
			bool in_extra = !in_units2 && (unit.type >= EntityType::horse_archer && unit.type <= EntityType::chariot);
			auto &target = in_units2 ? extra_units2 : in_extra ? extra_units : buildings;
			for (auto id : {unit.slp_die,unit.slp_decay,unit.slp_attack,unit.slp_moving,unit.slp_alive}) {
				if (id==DrsId::gif_villager_move || buildings.count(id) || extra_units.count(id) || extra_units2.count(id)) continue;
				// These four sheets are always loaded into the UI atlas with the standard priest.
				if (is_campaign_hero(unit.type) && (id == DrsId::gif_priest_stand || id == DrsId::gif_priest_move ||
				    id == DrsId::gif_priest_die || id == DrsId::gif_priest_decay)) continue;
				if (drs_graphics.contains(id, DrsKind::slp))
					target[id].load(drs_graphics,pal.get(),id);
			}
		}
		for (unsigned key : {217u,433u,673u,391u,222u,497u,680u,397u,626u,479u,478u,331u,392u,428u,667u,324u,386u,215u,458u,
		                     25u,44u,23u,42u,593u,236u,31u,50u,474u,648u,691u,693u,639u,640u,244u,246u,248u,250u,459u,460u})
			if (!buildings.count((DrsId)key) && !extra_units.count((DrsId)key) && !extra_units2.count((DrsId)key) &&
			    drs_graphics.contains((DrsId)key, DrsKind::slp))
				buildings[(DrsId)key].load(drs_graphics,pal.get(),(DrsId)key);
		for (unsigned key : {415u,654u,205u,311u,437u,678u,220u,334u,436u,677u,219u,333u,
		                     414u,653u,204u,309u,439u,681u,223u,337u,423u,662u,210u,319u,
		                     781u,794u,764u,771u,776u,789u,760u,768u,438u,679u,221u,335u,
		                     420u,659u,208u,316u,804u,805u,806u,807u,808u,584u,695u})
			if (!buildings.count((DrsId)key) && !extra_units.count((DrsId)key) && !extra_units2.count((DrsId)key) &&
			    drs_graphics.contains((DrsId)key, DrsKind::slp))
				extra_units2[(DrsId)key].load(drs_graphics,pal.get(),(DrsId)key);
		bld_construct2.load(drs_graphics, pal.get(), DrsId::bld_construct2);
		bld_construct3.load(drs_graphics, pal.get(), DrsId::bld_construct3);

#define load_gif(id) id.load(drs_graphics, pal.get(), DrsId::id)
		load_gif(gif_bld_fire1);
		load_gif(gif_bld_fire2);
		load_gif(gif_bld_fire3);

		// TODO shadow images are incorrectly parsed as dynamic, unknown command FE
		load_gif(gif_bird1);
		//load_gif(gif_bird1_shadow);
		load_gif(gif_bird1_glide);
		//load_gif(gif_bird1_glide_shadow);

		load_gif(gif_bird2);
		//load_gif(gif_bird2_shadow);
		load_gif(gif_bird2_glide);
		//load_gif(gif_bird2_glide_shadow);

		load_gif(gif_villager_stand);
		load_gif(gif_villager_move);
		load_gif(gif_villager_attack);
		load_gif(gif_villager_die1);
		load_gif(gif_villager_die2);
		load_gif(gif_villager_decay);

		load_gif(gif_worker_wood_stand);
		load_gif(gif_worker_wood_move);
		load_gif(gif_worker_wood_attack1);
		load_gif(gif_worker_wood_attack2);
		load_gif(gif_worker_wood_die);
		load_gif(gif_worker_wood_decay);

		load_gif(gif_worker_miner_stand);
		load_gif(gif_worker_miner_move);
		load_gif(gif_worker_miner_attack);
		load_gif(gif_worker_miner_die);
		load_gif(gif_worker_miner_decay);

		load_gif(gif_worker_berries_attack);

		load_gif(gif_melee1_stand);
		load_gif(gif_melee1_move);
		load_gif(gif_melee1_attack);
		load_gif(gif_melee1_die);
		load_gif(gif_melee1_decay);

		load_gif(gif_priest_stand);
		load_gif(gif_priest_move);
		load_gif(gif_priest_attack);
		load_gif(gif_priest_die);
		load_gif(gif_priest_decay);

		load_gif(gif_explode1);
		load_gif(gif_explode2);

#define load_ent(id) img_##id.load(pal.get(), drs_graphics.open_slp(DrsId::ent_##id), 0, 0, DrsId::ent_##id)
		load_ent(berries);
#undef load_ent

		load_gif(gif_gold);
		load_gif(gif_stone);

#define load_img(id) img_ ##id.load(pal.get(), drs_graphics.open_slp(DrsId::ent_ ##id), 0, 0, DrsId::ent_ ##id)

		load_img(desert_tree1);
		load_img(desert_tree2);
		load_img(desert_tree3);
		load_img(desert_tree4);

		load_img(grass_tree1);
		load_img(grass_tree2);
		load_img(grass_tree3);
		load_img(grass_tree4);

		img_bld_debris.load(pal.get(), drs_graphics.open_slp(DrsId::bld_debris), 0, 0, DrsId::bld_debris);
#undef load_gif
#define load_img(id) img_ ##id.load(pal.get(), drs_graphics.open_slp(DrsId::ent_ ##id), 0, 0, DrsId::ent_##id)
		load_img(dead_tree1);
		load_img(dead_tree2);
		load_img(decay_tree);
#undef load_img
	}

	info.next("Packing graphics");
	{
		ZoneScopedN("pack");

		drs_ids[DrsId::img_editor] = p.add_img(0, 0, img_dialog_editor.surface.get());

#define gif(id) add_gifs(p, id, DrsId::id)
		add_gifs(p, gif_cursors, DrsId::gif_cursors);
		add_gifs(p, gif_menu_btn_small0, DrsId::gif_menu_btn_small0);
		add_gifs(p, gif_menu_btn_medium0, DrsId::gif_menu_btn_medium0);
		add_gifs(p, gif_menubar0, DrsId::gif_menubar0);
		gif(gif_building_icons);
		gif(gif_tech_icons);
		gif(gif_task_icons);
		gif(gif_unit_icons);
		gif(gif_hpbar);

		add_gifs(p, trn_water_desert, DrsId::trn_water_desert);
		add_gifs(p, trn_desert_overlay, DrsId::trn_desert_overlay);
		add_gifs(p, trn_water_overlay, DrsId::trn_water_overlay);

		add_gifs(p, trn_desert, DrsId::trn_desert);
		add_gifs(p, trn_grass, DrsId::trn_grass);
		add_gifs(p, trn_water, DrsId::trn_water);
		add_gifs(p, trn_deepwater, DrsId::trn_deepwater);

		gfx::ImagePacker world(gfx::world_sheet), units_pack(gfx::units_sheet), units2_pack(gfx::units2_sheet);
		for (auto &kv : buildings) add_gifs(world, kv.second, kv.first);
		for (auto &kv : extra_units) add_gifs(units_pack, kv.second, kv.first);
		for (auto &kv : extra_units2) add_gifs(units2_pack, kv.second, kv.first);
		add_gifs(p, bld_construct2, DrsId::bld_construct2);
		add_gifs(p, bld_construct3, DrsId::bld_construct3);

		gif(gif_bld_fire1);
		gif(gif_bld_fire2);
		gif(gif_bld_fire3);

		add_gifs(p, gif_bird1, DrsId::gif_bird1);
		add_gifs(p, gif_bird1_glide, DrsId::gif_bird1_glide);
		add_gifs(p, gif_bird2, DrsId::gif_bird2);
		add_gifs(p, gif_bird2_glide, DrsId::gif_bird2_glide);

		add_gifs(p, gif_villager_stand, DrsId::gif_villager_stand);
		add_gifs(p, gif_villager_move, DrsId::gif_villager_move);
		add_gifs(p, gif_villager_attack, DrsId::gif_villager_attack);
		add_gifs(p, gif_villager_die1, DrsId::gif_villager_die1);
		add_gifs(p, gif_villager_die2, DrsId::gif_villager_die2);
		add_gifs(p, gif_villager_decay, DrsId::gif_villager_decay);

		gif(gif_worker_wood_stand);
		gif(gif_worker_wood_move);
		gif(gif_worker_wood_attack1);
		gif(gif_worker_wood_attack2);
		gif(gif_worker_wood_die);
		gif(gif_worker_wood_decay);

		gif(gif_worker_miner_stand);
		gif(gif_worker_miner_move);
		gif(gif_worker_miner_attack);
		gif(gif_worker_miner_die);
		gif(gif_worker_miner_decay);

		gif(gif_worker_berries_attack);

		add_gifs(p, gif_melee1_stand, DrsId::gif_melee1_stand);
		add_gifs(p, gif_melee1_move, DrsId::gif_melee1_move);
		add_gifs(p, gif_melee1_attack, DrsId::gif_melee1_attack);
		add_gifs(p, gif_melee1_die, DrsId::gif_melee1_die);
		add_gifs(p, gif_melee1_decay, DrsId::gif_melee1_decay);

		add_gifs(p, gif_priest_stand, DrsId::gif_priest_stand);
		add_gifs(p, gif_priest_move, DrsId::gif_priest_move);
		add_gifs(p, gif_priest_attack, DrsId::gif_priest_attack);
		add_gifs(p, gif_priest_die, DrsId::gif_priest_die);
		add_gifs(p, gif_priest_decay, DrsId::gif_priest_decay);

		gif(gif_moveto);
		gif(gif_explode1);
		gif(gif_explode2);

		drs_ids[DrsId::img_dialog0] = p.add_img(0, 0, img_dialog0.surface.get());
#ifdef BB_IOS
		if (img_dialog_stone.surface) drs_ids[DrsId::img_dialog_stone] = p.add_img(0, 0, img_dialog_stone.surface.get());
		if (img_dialog_wood.surface) drs_ids[DrsId::img_dialog_wood] = p.add_img(0, 0, img_dialog_wood.surface.get());
#endif
		drs_ids[DrsId::bld_debris] = p.add_img(img_bld_debris.hotspot_x, img_bld_debris.hotspot_y, img_bld_debris.surface.get(), img_bld_debris.mask);
#define img(id) drs_ids[DrsId::ent_ ##id] = p.add_img(img_ ##id .hotspot_x, img_ ##id .hotspot_y, img_ ##id .surface.get(), img_ ##id .mask)
		img(berries);

		gif(gif_gold);
		gif(gif_stone);

		img(desert_tree1);
		img(desert_tree2);
		img(desert_tree3);
		img(desert_tree4);
		img(grass_tree1);
		img(grass_tree2);
		img(grass_tree3);
		img(grass_tree4);

		img(dead_tree1);
		img(dead_tree2);
		img(decay_tree);
#undef img
#undef gif

		// pack images
		#ifdef BB_IOS
		GLint size = std::min(8192, eng.gl().max_texture_size);
#else
		GLint size = std::min(5120, eng.gl().max_texture_size);
#endif
		ts_world=world.collect(size,size);
		buildings.clear();
		ts_units=units_pack.collect(size,size);
		extra_units.clear();
		ts_units2=units2_pack.collect(size,size);
		extra_units2.clear();
		ts_ui = p.collect(size, size);
	}

#ifdef BB_IOS
	DRS bb_drs_snd(BB_DRS(path, "sounds.drs", "sound.drs"));
	auto bb_ui_wav = [&](DrsId id) { try { return drs_ui.open_wav(id); } catch (std::exception&) { return bb_drs_snd.open_wav(id); } };
#define sfx(id) eng.sfx.load_sfx(SfxId:: id, bb_ui_wav(DrsId:: sfx_ ## id))
#else
#define sfx(id) eng.sfx.load_sfx(SfxId:: id, drs_ui.open_wav(DrsId:: sfx_ ## id))
#endif
	sfx(ui_click);
	sfx(hud_click);
	sfx(chat);
	sfx(player_resign);
	sfx(gameover_victory);
	sfx(gameover_defeat);
	sfx(queue_error);
#undef sfx
	// Rise of Rome's interface sounds: optional, research falls back to the age sound.
	const std::pair<SfxId, DrsId> ui_sounds[] = {{SfxId::age_done, DrsId::sfx_age_done}, {SfxId::research_done, DrsId::sfx_research_done},
	                                             {SfxId::research_done, DrsId::sfx_age_done}, {SfxId::farm_died, DrsId::sfx_farm_died}};
	for (auto [id, drs] : ui_sounds) {
		if (eng.sfx.has_sfx(id)) continue;
		try {
#ifdef BB_IOS
			eng.sfx.load_sfx(id, bb_ui_wav(drs));
#else
			eng.sfx.load_sfx(id, drs_ui.open_wav(drs));
#endif
		} catch (std::exception&) {}
	}
}

void Assets::add_gifs(gfx::ImagePacker &p, Animation &a, DrsId id) {
	ImageSet gifs;

	for (unsigned i = 0; i < a.all_count; ++i) {
		Image &img = a.images[i];
		gifs.imgs.emplace_back(p.add_img(img.hotspot_x, img.hotspot_y, img.surface.get(), img.mask));
	}

	gifs.dynamic = a.dynamic;
	drs_gifs[id] = gifs;
}

void Assets::load_audio(Engine &eng, UI_TaskInfo &info) {
	ZoneScoped;
	info.next("Load chat audio");

	for (unsigned i = 0; i < (unsigned)TauntId::max; ++i) {
		char buf[8];
		snprintf(buf, sizeof buf, "%03d.wav", i + 1);

		std::string fname(path + "/sound/Taunt" + buf);

		// NOTE unix is case sensitive and some taunts have different casing...
#if __unix__
		if (i == 11 || i == 12 || i == 13)
			fname = path + "/sound/taunt" + buf;
		else if (i == 7 || i == 8 || i == 10 || i == 15 || i == 16 || i == 17)
			fname = path + "/sound/TAUNT" + buf;
#endif

#ifdef BB_IOS
		try {
			eng.sfx.load_taunt((TauntId)i, fname.c_str());
		} catch (std::exception&) {}
#else
		eng.sfx.load_taunt((TauntId)i, fname.c_str());
#endif
	}

	info.next("Load game audio");

	DRS drs_sounds(BB_DRS(path, "sounds.drs", "sound.drs"));

	eng.sfx.load_taunt(TauntId::max, drs_sounds.open_wav(DrsId::sfx_priest_convert2));

#define sfx(id) eng.sfx.load_sfx(SfxId:: id, drs_sounds.open_wav(DrsId:: sfx_ ## id))
	sfx(towncenter);
	sfx(barracks);
	sfx(bld_die1);
	sfx(bld_die2);
	sfx(bld_die3);

	sfx(villager1);
	sfx(villager2);
	sfx(villager3);
	sfx(villager4);
	sfx(villager5);
	sfx(villager6);
	sfx(villager7);

	sfx(villager_die1);
	sfx(villager_die2);
	sfx(villager_die3);
	sfx(villager_die4);
	sfx(villager_die5);
	sfx(villager_die6);
	sfx(villager_die7);
	sfx(villager_die8);
	sfx(villager_die9);
	sfx(villager_die10);

	sfx(villager_attack1);
	sfx(villager_attack2);
	sfx(villager_attack3);
	sfx(villager_spawn);
	sfx(worker_wood_attack);
	sfx(worker_miner_attack);
	sfx(worker_berries_attack);

	sfx(melee_spawn);

	sfx(priest);
	sfx(priest_attack1);
	sfx(priest_attack2);
#undef sfx

	// Every wav the PC sound table names (world/pc_sounds.hpp): kept as file bytes and
	// decoded the first time it plays. Terrain sounds are loose files in sound/.
	std::map<std::string, std::string> loose;
	std::error_code ec;
	for (const auto &f : std::filesystem::directory_iterator(path + "/sound", ec)) {
		std::string name = f.path().filename().string();
		std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return (char)std::tolower(c); });
		loose.emplace(name, f.path().string());
	}
	for (unsigned i = 0; i < std::size(pc::sound_wavs); ++i) {
		const pc::SoundWav &w = pc::sound_wavs[i];
		const int key = pc::wav_key(i);
		if (eng.sfx.has_wav(key)) continue;
		try {
			if (w.res >= 0) {
				eng.sfx.add_wav(key, drs_sounds.open_wav((DrsId)w.res));
			} else if (auto it = loose.find(w.file); it != loose.end()) {
				std::ifstream in(it->second, std::ios::binary);
				std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
				if (!data.empty()) eng.sfx.add_wav(key, std::move(data));
			}
		} catch (std::exception&) {}
	}
}

void Assets::load_str(Engine &eng, UI_TaskInfo &info) {
	ZoneScoped;
	info.next("Load localisation data");

	// TODO change to try read and fall back to default localisation data if not found
	io::PE pe(path + "/language.dll");//"/SETUPENU.DLL");

	if ((unsigned)pe.type() < (unsigned)PE_Type::peopt)
		throw std::runtime_error("Localisation data is not a proper DLL file");

	// load strings
	old_lang.load(pe);
#ifdef BB_IOS
	// Optional Rise of Rome language resources. Read the string table as data.
	try {
		io::PE expansion(path + "/languagex.dll");
		for (io::res_id id = 10246; id <= 10249; ++id) {
			auto name = expansion.load_string(id);
			if (!name.empty()) old_lang.civs.emplace(name, std::vector<std::string>{name});
		}
	} catch (const std::exception &error) {
		fprintf(stderr, "Expansion names unavailable: %s\n", error.what());
	}
	old_lang.collect_civs(old_lang.civ_names);
#endif
}

const ImageRef &Assets::at(DrsId id) const {
	ImageRef r(drs_ids.at(id), SDL_Rect{ 0, 0, 0, 0 }, NULL, 0, 0);

	auto it = ts_ui.imgs.find(r);

	if (it == ts_ui.imgs.end())
		throw std::runtime_error("bad id");

	return *it;
}

const ImageRef &Assets::at(IdPoolRef ref) const {
	ImageRef r(ref, SDL_Rect{ 0, 0, 0, 0 }, NULL, 0, 0);

	const auto &sheet=(ref.first & gfx::units2_sheet) ? ts_units2 :
		(ref.first & gfx::units_sheet) ? ts_units :
		(ref.first & gfx::world_sheet) ? ts_world : ts_ui;
	auto it = sheet.imgs.find(r);
	if (it == sheet.imgs.end())
		throw std::runtime_error("bad ref");

	return *it;
}

const ImageSet &Assets::anim_at(DrsId id) const {
	auto it = drs_gifs.find(id);

	if (it == drs_gifs.end())
		throw std::runtime_error("bad id");

	return it->second;
}

}
