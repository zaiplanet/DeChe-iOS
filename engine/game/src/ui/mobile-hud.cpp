#include "../localization.hpp"
#include "../engine.hpp"
#include "../world/pc_rules.hpp"
#include "../world/pc_random_maps.hpp"
#include "bb_ios.h"
#include "mobile-choices.hpp"
#include "mobile-cheats.hpp"
#include <algorithm>
#include <cstdio>

namespace aoe { namespace ui {

void UICache::show_mobile_hud() {
	ImGuiIO &io = ImGui::GetIO();
	const float W = io.DisplaySize.x, H = io.DisplaySize.y, u = H / 600.0f;
	// Mobile-RTS layout: a slim resource strip on top; with nothing of ours selected
	// and no panel open, the bottom is only a floating minimap and a few shortcut
	// buttons, so the map takes the rest of the screen. A selection brings up a
	// compact command dock.
	const auto sel0 = first_selected_entity();
	const bool collapsed = mobile_panel == 0 && (!sel0 || sel0->playerid != player_index() || e->cv.gameover);
	const float top_h = 40 * u;
	const float dock_h = collapsed ? 0 : 124 * u, dock_y = H - dock_h;
	// Dock metrics: info line, command keys (two rows) and tall cards.
	const float info_h = 22 * u, key_h = 44 * u, key_pitch = 50 * u, card_h = 94 * u;
	const float name_y = 51 * u, sub_y = 72 * u, key2_y = dock_y + info_h + key_pitch;
	gmb_top = SDL_Rect{0, 0, (int)W, (int)top_h};
	gmb_bottom = SDL_Rect{0, (int)dock_y, (int)W, (int)dock_h};
	bb::begin_controls();
	bb::hud_rects(0, 0, W, top_h, 0, dock_y, W, dock_h);
	if (e->cv.playerindex >= e->gv.players.size()) return;
	PlayerView &p = e->gv.players[e->cv.playerindex];
	Assets &as = *e->assets.get();
	ImDrawList *dl = ImGui::GetBackgroundDrawList();
	ImFont *font = fnt.copper.fnt ? fnt.copper.fnt : ImGui::GetFont();
	// Same warm neutrals, teal selection and amber accents as Settings.
	constexpr ImU32 canvas = IM_COL32(18, 19, 20, 236);
	constexpr ImU32 panel = IM_COL32(29, 30, 31, 250);
	constexpr ImU32 card_bg = IM_COL32(43, 44, 44, 255);
	constexpr ImU32 edge = IM_COL32(91, 88, 80, 175);
	constexpr ImU32 selected_bg = IM_COL32(37, 79, 73, 255);
	constexpr ImU32 pressed_bg = IM_COL32(55, 106, 96, 255);
	constexpr ImU32 mint = IM_COL32(169, 232, 210, 255);
	constexpr ImU32 muted = IM_COL32(202, 199, 189, 255);
	constexpr ImU32 gold = IM_COL32(233, 194, 130, 255);
	constexpr ImU32 ivory = IM_COL32(248, 244, 235, 255);
	constexpr ImU32 warn = IM_COL32(255, 159, 145, 255);
	auto surface = [&](ImVec2 a, ImVec2 b, float radius, ImU32 fill) {
		dl->AddRectFilled(a, b, fill, radius);
		dl->AddRect(a, b, edge, radius, 0, 1.f*u);
	};
	// Settings > HUD text size: scales every label of the in-game HUD.
	static constexpr float text_scales[] = {.85f, 1.f, 1.15f, 1.3f, 1.45f};
	const float tscale = text_scales[std::clamp(e->cfg.hud_text, 0, 4)];
	auto label = [&](float x, float y, const char *s, float size, ImU32 color) {
		dl->AddText(font, size * u * tscale, ImVec2(x, y), color, s);
	};
	// Textured like the PC interface: its dark stone dialog background.
	const float tex_scale = .62f * u;
	constexpr ImU32 stone_shade = IM_COL32(8, 8, 8, 120);
	// The chrome is visual only; HUD bounds and every touch target stay unchanged.
	tiled_panel(dl, io::DrsId::img_dialog_stone, ImVec2(0, 0), ImVec2(W, top_h), tex_scale, stone_shade);
	dl->AddLine(ImVec2(0, top_h), ImVec2(W, top_h), IM_COL32(150, 124, 82, 210), 1.5f*u);
	const char *names[] = {tr("GỖ"), tr("THỰC"), tr("VÀNG"), tr("ĐÁ"), tr("DÂN")};
	const int values[] = {p.res.wood, p.res.food, p.res.gold, p.res.stone};
	auto *host = dynamic_cast<Server *>(e->server.get());
	// Per-frame readouts ask the host only between simulation steps; mid-step they use the
	// HUD snapshot (sent to local players too) so drawing never waits on the world lock.
	Server *live = host && !host->ticking() ? host : nullptr;
	Development dev = live ? live->development(player_index()) : e->gv.hud.dev;
	unsigned pop = 0, room = 0;
	for (const Entity &ent : e->gv.entities) {
		if (ent.playerid != e->cv.playerindex || !ent.is_alive() || is_resource(ent.type) || ent.type == EntityType::bird1 || is_objective(ent.type)) continue;
		if (is_building(ent.type)) { if (!ent.is_constructing()) room += ent.bld_info().pop; }
		else pop += population_halves_for(ent.type, dev.learned(Upgrade::logistics));
	}
	room = std::min(room, e->cv.scn.popcap);
	const float inset = W > 1.95f * H ? 66 * u : 12 * u;
	const float chip_w = (W - 2 * inset - 494 * u) / 6;
	constexpr ImU32 chip_accents[] = {
		IM_COL32(169, 214, 148, 255), IM_COL32(231, 163, 132, 255), gold,
		IM_COL32(177, 196, 210, 255), mint, IM_COL32(194, 180, 231, 255)
	};
	if (chip_w > 18*u) for (int i = 0; i < 6; ++i) {
		const float x = inset + i * chip_w;
		const float w = chip_w - 4*u;
		const bool at_limit = i == 4 && room && pop >= 2u*room;
		const ImU32 accent = at_limit ? warn : chip_accents[i];
		const auto a = ImVec2(x, 4*u), b = ImVec2(x+w, 36*u);
		dl->AddRectFilled(a, b, IM_COL32(14, 12, 10, 175), 7*u);
		dl->AddRect(a, b, IM_COL32(150, 124, 82, 150), 7*u, 0, u);
		// The PC menubar's own resource icons (wood, food, gold, stone), 67 px apart.
		bool icon = false;
		float text_x = x + 12*u;
		if (i < 4 && as.has_animation(io::DrsId::gif_menubar0)) {
			const ImageSet &bars = as.anim_at(io::DrsId::gif_menubar0);
			const gfx::ImageRef &bar = as.at(bars.imgs[0]);
			if (bar.bnds.w >= 240 && bar.bnds.h >= 20) {
				const float sx0 = 9.f + 67.f * i, sy0 = 1.f, sw = 23.f, sh = 19.f;
				const float fw = float(bar.bnds.w), fh = float(bar.bnds.h);
				const ImVec2 uv0(bar.s0 + (bar.s1 - bar.s0) * sx0 / fw, bar.t0 + (bar.t1 - bar.t0) * sy0 / fh);
				const ImVec2 uv1(bar.s0 + (bar.s1 - bar.s0) * (sx0 + sw) / fw, bar.t0 + (bar.t1 - bar.t0) * (sy0 + sh) / fh);
				const float ih = 24*u, iw = ih * sw / sh;
				dl->AddImage(e->image_texture(bar.ref), ImVec2(x + 5*u, 8*u), ImVec2(x + 5*u + iw, 8*u + ih), uv0, uv1);
				text_x = x + 9*u + iw;
				icon = true;
			}
		}
		if (!icon) dl->AddRectFilled(ImVec2(x+5*u, 9*u), ImVec2(x+8*u, 31*u), accent, 1.5f*u);
		auto fit = [&](float y, const char *text, float size, ImU32 color) {
			const float measured = font->CalcTextSizeA(size*u*tscale, 1e6f, 0, text).x;
			const float cap = std::max(4*u, x + w - 4*u - text_x);
			if (measured > cap) size *= cap / measured;
			label(text_x, y, text, size, color);
		};
		char value[48];
		if (i < 4) snprintf(value, sizeof value, "%d", values[i]);
		else if (i == 4) snprintf(value, sizeof value, "%u%s/%u", pop / 2u, pop % 2u ? ".5" : "", room);
		else snprintf(value, sizeof value, "%u", dev.age);
		if (icon) {
			const float fs = 19 * tscale;
			fit(20*u - fs*u*.5f, value, 19, ivory);
		} else {
			fit(5*u, i == 5 ? tr("ĐỜI") : names[i], 10, muted);
			fit(16*u, value, 17, at_limit ? warn : ivory);
		}
	}
	auto centered = [&](float x, float y, float w, float h, std::string s, float size, ImU32 color) {
		float fs = size * u * tscale;
		ImVec2 ts = font->CalcTextSizeA(fs, 1e6f, 0, s.c_str());
		if (ts.x > w - 8*u) {
			fs *= (w - 8*u) / ts.x;
			ts = font->CalcTextSizeA(fs, 1e6f, 0, s.c_str());
		}
		dl->AddText(font, fs, ImVec2(x + (w-ts.x)/2, y + (h-ts.y)/2), color, s.c_str());
	};
	auto button = [&](int action, float x, float y, float w, float h, const char *name, bool active=false) {
		bool pressed = bb::touch_target(action, x, y, w, h);
		ImVec2 a(x, y), b(x+w, y+h);
		const bool danger = action == bb::delete_ent || action == bb::quit;
		const ImU32 fill = danger ? (pressed ? IM_COL32(121, 59, 53, 255) : IM_COL32(72, 43, 40, 255))
		                         : (pressed ? pressed_bg : active ? selected_bg : card_bg);
		dl->AddRectFilled(a, b, fill, 10*u);
		if (active || pressed)
			dl->AddRect(a, b, danger ? warn : IM_COL32(113, 189, 167, 190), 10*u, 0, 1.25f*u);
		if (name && *name) centered(x,y,w,h,name,18,danger ? warn : active ? mint : ivory);
	};
	static bool cheats_seen = false;
	if (live) cheats_seen = live->cheats_enabled();
	const bool cheats_enabled = host && cheats_seen;
	if (mobile_panel == bb::cheat_menu && !cheats_enabled) mobile_panel = 0;
	if (mobile_panel == bb::cheat_menu) {
		// The entire modal is a touch surface; game buttons and the map receive no taps.
		bb::hud_rects(0,0,W,H,0,0,0,0);
		tiled_panel(dl, io::DrsId::img_dialog_stone, ImVec2(0,0), ImVec2(W,H), tex_scale, IM_COL32(8, 8, 8, 150));
		const float x = inset, y = 12*u, width = W-2*inset;
		const float touch = std::max(58*u, 44*bb::touch_logical_scale());
		const float gap = 9*u, status_h = 28*u;
		const float heading_y = y, entry_y = y+touch+gap;
		const float grid_y = entry_y+touch+gap+status_h;
		const float pager_y = H-y-touch;
		const float nav_w = std::max(touch, std::min(160*u,width*.28f));
		centered(x, heading_y, width-nav_w-gap, touch, tr("Bảng mã cheat"), 25, gold);
		button(bb::cheat_close, x+width-nav_w, heading_y, nav_w, touch, tr("Đóng"));
		const auto layout = cheat_grid(width, pager_y-grid_y-gap, u, touch, gap);
		const int per_page = layout.cols*layout.rows;
		const int pages = (cheat_choice_count+per_page-1)/per_page;
		cheat_page = std::clamp(cheat_page, 0, pages-1);
		for (int j=0; j<per_page; ++j) {
			const int i = cheat_page*per_page+j;
			if (i>=cheat_choice_count) break;
			const float bx = x+j%layout.cols*(layout.width+gap);
			const float by = grid_y+j/layout.cols*(touch+gap);
			const bool pressed = bb::touch_target(bb::cheat_choice_0+i, bx, by, layout.width, touch);
			surface({bx,by}, {bx+layout.width,by+touch}, 10*u, pressed ? pressed_bg : card_bg);
			centered(bx, by+3*u, layout.width, touch*.53f, tr(cheat_choices[i].label), 19, ivory);
			centered(bx, by+touch*.5f, layout.width, touch*.4f, cheat_choices[i].code, 15, muted);
		}
		const auto page_text = std::to_string(cheat_page+1)+"/"+std::to_string(pages);
		centered(x+nav_w, pager_y, width-2*nav_w, touch, page_text, 19, mint);
		if (cheat_page>0) button(bb::cheat_prev, x, pager_y, nav_w, touch, tr("Trang trước"));
		if (cheat_page+1<pages) button(bb::cheat_next, x+width-nav_w, pager_y, nav_w, touch, tr("Trang sau"));
		const float input_w = width-nav_w-gap;
		bb::touch_target(bb::cheat_focus, x, entry_y, input_w, touch);
		button(bb::cheat_run, x+input_w+gap, entry_y, nav_w, touch, tr("Chạy mã"));
		ImGui::SetNextWindowPos({x, entry_y});
		ImGui::SetNextWindowSize({input_w, touch});
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0,0});
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {12*u, std::max(2.f, (touch-ImGui::GetFontSize())/2)});
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8*u);
		ImGui::PushStyleColor(ImGuiCol_FrameBg, card_bg);
		if (ImGui::Begin("##CheatInput", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
		                 ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings)) {
			ImGui::SetNextItemWidth(input_w);
			if (cheat_focus_requested) ImGui::SetKeyboardFocusHere();
			cheat_focus_requested = false;
			const bool enter = ImGui::InputTextWithHint("##code", tr("Nhập mã hoặc chọn bên dưới"), cheat_buf,
								  sizeof(cheat_buf), ImGuiInputTextFlags_EnterReturnsTrue);
			if (enter || cheat_run_requested) {
				cheat_msg = host->apply_cheat(player_index(), cheat_buf);
				cheat_buf[0] = '\0';
			}
			cheat_run_requested = false;
		}
		ImGui::End();
		ImGui::PopStyleColor();
		ImGui::PopStyleVar(3);
		if (!cheat_msg.empty())
			centered(x, entry_y+touch+gap, width, status_h, cheat_msg, 18, ivory);
		return;
	}
	bool paused = e->client && !e->client->is_running();
	const bool expanded = mobile_panel == bb::overview;
	button(bb::build_menu, W-inset-490*u, 3*u, 88*u, 34*u, tr("Xây nhà"), mobile_panel == bb::build_menu);
	if (cheats_enabled) button(bb::cheat_menu, W-inset-396*u, 3*u, 74*u, 34*u, "Cheat", mobile_panel == bb::cheat_menu);
	button(bb::overview, W-inset-316*u, 3*u, 96*u, 34*u, expanded ? tr("Đóng") : tr("Bản đồ"), expanded);
	if (!e->cv.gameover) button(bb::pause, W-inset-212*u, 3*u, 113*u, 34*u, paused ? tr("Tiếp tục") : tr("Tạm dừng"), paused);
	button(bb::leave_menu, W-inset-91*u, 3*u, 91*u, 34*u, "Menu", mobile_panel == bb::leave_menu);
	const float mini = collapsed ? 112*u : dock_h-14*u;  // minimap side outside the overview
	if (!collapsed) {
		tiled_panel(dl, io::DrsId::img_dialog_stone, ImVec2(0,dock_y), ImVec2(W,H), tex_scale, stone_shade);
		dl->AddLine(ImVec2(0,dock_y), ImVec2(W,dock_y), IM_COL32(150, 124, 82, 210), 1.5f*u);
		// An inset tray gives the command cards and selection context a common home.
		dl->AddRectFilled(ImVec2(inset+mini+6*u, dock_y+4*u), ImVec2(W-inset+5*u, H-6*u), IM_COL32(12, 11, 10, 165), 13*u);
		dl->AddRect(ImVec2(inset+mini+6*u, dock_y+4*u), ImVec2(W-inset+5*u, H-6*u), IM_COL32(150, 124, 82, 140), 13*u, 0, u);
	}

	// The minimap is a diamond turned like the main view (as on the PC), so dragging
	// the map up moves the camera frame up here too. Independent of zoom and elevation.
	// Collapsed, it floats over the map's bottom-left corner.
	const float side = expanded ? std::min(502*u, W-2*inset-242*u) : mini;
	const float my = expanded ? top_h+18*u : collapsed ? H-mini-10*u : dock_y+7*u;
	const float mx = expanded ? (W-side-std::min(370*u,W-side-2*inset))/2 : inset;
	if (collapsed) bb::ui_rect(mx-4*u, my-4*u, side+8*u, side+8*u);
	// Toasts sit just above whatever occupies the bottom edge.
	const float bottom_edge = collapsed ? my-12*u : dock_y;
	if (expanded) {
		bb::hud_rects(0,0,W,H,0,0,0,0);
		tiled_panel(dl, io::DrsId::img_dialog_stone, ImVec2(0,top_h), ImVec2(W,H), tex_scale, IM_COL32(8, 8, 8, 150));
	}
	Terrain &map = e->gv.t;
	if (map.w > 1 && map.h > 1) {
		bb::map_target(mx, my, side, side);
		surface(ImVec2(mx-3*u, my-3*u), ImVec2(mx+side+3*u, my+side+3*u), 7*u, panel);
		dl->AddRectFilled(ImVec2(mx,my), ImVec2(mx+side,my+side), IM_COL32(14,13,11,255));
		const float mw = float(map.w-1), mh = float(map.h-1), span = mw + mh;
		// Tile (x, y) -> minimap point; the same turn as Engine::tilepos.
		auto mp = [&](float x, float y) { return ImVec2(mx + side*(x+y)/span, my + side*(x-y+mh)/span); };
		dl->PushClipRect(ImVec2(mx,my), ImVec2(mx+side,my+side),true);
		dl->AddQuadFilled(mp(0,0), mp(mw,0), mp(mw,mh), mp(0,mh), IM_COL32(60,78,45,255));
		// Batch runs of the same terrain to stay within the GLES draw list on large maps.
		auto terrain_color = [&](unsigned x, unsigned y) -> ImU32 {
			uint8_t vis = fog_at(int(x), int(y));
			if (vis == 0) return IM_COL32(10, 10, 12, 255);
			auto t = Terrain::tile_type(map.tile_at(x,y));
			auto dim = [&](uint8_t r, uint8_t g, uint8_t b) {
				return vis == 1 ? IM_COL32(r / 2, g / 2, b / 2, 255) : IM_COL32(r, g, b, 255);
			};
			if (t==TileType::deepwater) return dim(27, 60, 107);
			if (is_water(t)) return dim(42, 91, 128);
			if (t == TileType::water_desert) return dim(197, 170, 120);
			if (t == TileType::desert) return dim(165, 133, 86);
			return vis == 1 ? IM_COL32(30, 39, 23, 255) : 0;
		};
		unsigned step = expanded && map.w <= 144 ? 1 : 2;
		for (unsigned y=0; y<map.h; y+=step) {
			for (unsigned x=0; x<map.w;) {
				ImU32 color = terrain_color(x,y);
				unsigned end = x+step;
				while (end<map.w && terrain_color(end,y)==color) end+=step;
				if (color) dl->AddQuadFilled(mp(float(x),float(y)), mp(float(end),float(y)), mp(float(end),float(y+step)), mp(float(x),float(y+step)), color);
				x = end;
			}
		}
		for (const Entity &ent : e->gv.entities) {
			if (!ent.is_alive() || ent.is_garrisoned() || !is_resource(ent.type) || (!expanded && ent.type==EntityType::fish)) continue;
			uint8_t vis = fog_at(int(ent.x), int(ent.y));
			if (vis < (is_live_animal(ent.type) ? 2 : 1)) continue;
			const ImVec2 c = mp(ent.x, ent.y);
			const float r = (expanded ? 1.75f : .8f)*u;
			dl->AddRectFilled(ImVec2(c.x-r,c.y-r),ImVec2(c.x+r,c.y+r),
				is_tree(ent.type) ? IM_COL32(27,55,20,255) : ent.type==EntityType::gold ? gold :
				is_huntable(ent.type) ? IM_COL32(230,148,78,255) :
				ent.type==EntityType::fish ? IM_COL32(112,189,209,255) : IM_COL32(179,173,148,255));
		}
		const ImU32 colors[] = {0, IM_COL32(99,193,255,255), IM_COL32(255,95,72,255), IM_COL32(255,231,71,255),
			IM_COL32(196,136,255,255), IM_COL32(255,159,66,255), IM_COL32(68,234,178,255), IM_COL32(255,156,202,255), IM_COL32(245,245,245,255)};
		auto pal_color = [&](unsigned pid) -> unsigned {
			if (pid < e->gv.players.size()) {
				unsigned c = e->gv.players[pid].init.color;
				if (c >= 1 && c <= 8) return c;
			}
			return pid;
		};
		for (const Entity &ent : e->gv.entities) {
			if (!ent.is_alive() || ent.is_garrisoned() || !ent.playerid || is_resource(ent.type)) continue;
			if (ent.playerid != player_index() && fog_at(int(ent.x), int(ent.y)) < (is_building(ent.type) ? 1 : 2)) continue;
			ImVec2 pt = mp(ent.x, ent.y);
			if (expanded && ent.type == EntityType::town_center) {
				dl->AddCircleFilled(pt,10*u,IM_COL32(30,22,16,255),16);
				dl->AddCircle(pt,10*u,ivory,16,1.4f*u);
			}
			dl->AddCircleFilled(pt, (expanded && ent.type==EntityType::town_center ? 7 : ent.type == EntityType::town_center ? 4 : 2)*u, colors[pal_color(ent.playerid)%9], 8);
		}
		auto point = [&](float x, float y) {
			float sum = (x-left)/(e->tw/2), diff = (y-top)/(e->th/2);
			return mp((sum+diff)/2, (sum-diff)/2);
		};
		if (e->tw>1 && e->th>1) dl->AddQuad(point(0,top_h),point(W,top_h),point(W,dock_y),point(0,dock_y),ivory,1.5f*u);
		dl->PopClipRect();
		dl->AddRect(ImVec2(mx,my), ImVec2(mx+side,my+side), edge, 0, 0, u);
		if (expanded) {
			float x=mx+side+22*u, w=W-mx-x;
			const auto &hud = e->gv.hud;
			const char *map_title = hud.map_mode == 1 ?
				tr(pc_random_maps[hud.random_map % pc_random_map_count].title) :
				pc_maps[hud.map_size % pc_map_count].title;
			centered(x,my,w,40*u,map_title,26,ivory);
			centered(x,my+40*u,w,30*u,std::to_string(map.w)+" × "+std::to_string(map.h)+tr(" ô   ·   ")+
				std::to_string(e->gv.players.size()-1)+tr(" người chơi"),18,gold);
			for (unsigned i=1; i<e->gv.players.size() && i<MAX_PLAYERS; ++i) {
				const auto &player = e->gv.players[i];
				unsigned ci = pal_color(i) % 9;
				float y=my+(83+41*(i-1))*u;
				dl->AddRectFilled(ImVec2(x,y),ImVec2(x+w,y+36*u),card_bg,8*u);
				dl->AddCircleFilled(ImVec2(x+17*u,y+18*u),7*u,colors[ci],16);
				label(x+35*u,y+7*u,(player.init.civilization()+tr(" · Đ#")+std::to_string(player.init.team ? player.init.team : i)).c_str(),18,ivory);
				const std::string role = i==player_index() ? tr("Bạn") : "AI "+std::to_string(i-1);
				centered(x+w-66*u,y,62*u,36*u,role,17,colors[ci]);
			}
			centered(x,my+417*u,w,28*u,tr("Chạm bản đồ để chuyển góc nhìn"),16,gold);
			button(bb::back,x,my+452*u,w,50*u,tr("Trở lại trận"));
			return;
		}
	}

	const float start = inset + side + 12*u, width = W - inset - start;
	const float cell = (width+7*u)/5;
	auto key = [&](int col, int row, int action, const char *title, bool active=false) {
		button(action, start + cell*col, dock_y + info_h + key_pitch*row, cell-7*u, key_h, title, active);
	};
	std::string info = tr("Giữ rồi kéo để chọn nhóm");
	auto ent = first_selected_entity();
	if (selected.size() > 1) info = tr("Đang chọn ") + std::to_string(selected.size()) + tr(" đơn vị");
	else if (ent) {
		const char *name = is_worker(ent->type) ? tr("Dân") : tr("Đơn vị");
		switch (ent->type) {
		case EntityType::town_center: name=tr("Nhà chính"); break;
		case EntityType::barracks: name=tr("Nhà lính"); break;
		case EntityType::house: name=tr("Nhà ở"); break;
		case EntityType::granary: name=tr("Kho lương"); break;
		case EntityType::storage_pit: name=tr("Kho chứa"); break;

		case EntityType::berries: name=tr("Quả"); break;
		case EntityType::gold: name=tr("Vàng"); break;
		case EntityType::stone: name=tr("Đá"); break;
		case EntityType::hunter: name=tr("Thợ săn"); break;
		default:
			if (is_tree(ent->type)) name=tr("Cây");
			else if (!is_worker(ent->type)) name=unit_card_look(ent->type, ent->upgrades).name;
			break;
		}
		info = std::string(name) + "   " + std::to_string(ent->stats.hp) + "/" + std::to_string(ent->stats.maxhp);
		if (is_soldier(ent->type))
			info += tr(" · Công ") + std::to_string(ent->stats.attack) + tr(" · Giáp ") + std::to_string(ent->melee_armor()) + "/" + std::to_string(ent->pierce_armor());
		if (ent->playerid == player_index() && ent->type == EntityType::transport_boat)
			info += tr("   ·   Chở ") + std::to_string(live ? live->cargo_count(ent->ref) : e->gv.hud.cargo(ent->ref)) + (ent->has(Upgrade::heavy_transport) ? "/10" : "/5");
		if (ent->playerid == player_index() && is_building(ent->type)) {
			if (ent->type==EntityType::farm && !ent->is_constructing())
				info+=tr("   ·   Còn ")+std::to_string(live ? live->farm_supply(ent->ref) : e->gv.hud.farm(ent->ref))+tr(" thực");
			auto q = live ? live->production(ent->ref) : e->gv.hud.production(ent->ref);
			if (q.queued) info += tr("   ·   Hàng đợi ") + std::to_string(q.queued) +
				(q.seconds ? "   " + std::to_string(q.seconds) + "s" : tr("   Cần nhà ở"));
		}
	}
	if (p.init.civ >= 0 && (unsigned)p.init.civ < old_lang.civ_names.size())
		info = old_lang.civ_names[p.init.civ] + "   ·   " + info;
	if (dev.seconds) info += std::string(dev.project!=Upgrade::count ? tr("   ·   Nghiên cứu ") : dev.equipping ? tr("   ·   Trang bị ") : tr("   ·   Lên đời ")) + std::to_string(dev.seconds) + "s";
	if (!dev.jobs.empty())
		info += std::string(tr("   ·   Công nghệ đang nâng: ")) + std::to_string(dev.jobs.size());
	else info += tr("   ·   Trang bị ") + std::to_string(dev.gear);
	using ET = EntityType;
	const auto &models = pc::buildings[pc::architecture(p.init.civilization())][std::min(3u,dev.age-1)];
	auto portrait = [&](ET type, float x, float y, float w, float h, unsigned owner, const Entity *actual=nullptr) {
		unsigned pal = owner;
		if (owner < e->gv.players.size() && e->gv.players[owner].init.color >= 1 && e->gv.players[owner].init.color <= 8)
			pal = e->gv.players[owner].init.color;
		const auto &sheet = e->assets->anim_at(is_building(type) ? aoe::io::DrsId::gif_building_icons : aoe::io::DrsId::gif_unit_icons);
		const unsigned bidx = type == ET::gate ? unsigned(ET::wall) : unsigned(type);
		const TechMask learned = actual ? actual->upgrades : (owner == player_index() ? dev.completed : TechMask{});
		const unsigned frames = unsigned(sheet.imgs.size() / (sheet.dynamic ? MAX_PLAYERS : 1));
		unsigned index = is_building(type) ? models[bidx].icon : unit_card_look(type, learned).icon;
		// Older packs can have fewer portrait frames. Do not wrap to an unrelated unit.
		if (frames == 0) return;
		if (index >= frames) index = entity_info.at((unsigned)type).icon;
		if (index >= frames) return;
		const auto &img = e->assets->at(sheet.try_at(pal, index));
		float scale = std::min(w/img.bnds.w,h/img.bnds.h);
		float px=x+(w-img.bnds.w*scale)/2, py=y+(h-img.bnds.h*scale)/2;
		const auto pa = ImVec2(px,py), pb = ImVec2(px+img.bnds.w*scale,py+img.bnds.h*scale);
		dl->AddRectFilled(ImVec2(pa.x-2*u,pa.y-2*u), ImVec2(pb.x+2*u,pb.y+2*u),
			IM_COL32(21, 22, 23, 190), 5*u);
		image(img,px,py,scale);
	};
	const float row = dock_y+info_h;
	auto card = [&](int i,int action,ET type,std::string name,std::string sub,bool available=true) {
		float x=start+i*cell, w=cell-7*u;
		button(action,x,row,w,card_h,"",false);
		portrait(type,x,row+4*u,w-2*u,card_h-46*u,player_index());
		centered(x,row + name_y,w,20*u,name,16,ivory);
		centered(x,row + sub_y,w,19*u,sub,14,available ? muted : warn);
	};
	auto shortcut = [&]() {
		// Collapsed HUD: one row of compact shortcut buttons in the bottom-right corner.
		struct Shortcut { int action; ET type; const char *name; };
		static bool nomad_seen = false;
		if (live) nomad_seen = live->can_found_nomad_center(player_index());
		const bool nomad = host && nomad_seen;
		const Shortcut items[] = {
			{bb::idle, ET::villager, tr("Dân rảnh")},
			{bb::box_workers, ET::villager, tr("Khoanh dân")},
			{bb::army, ET::melee1, tr("Chọn quân")},
			{bb::home, nomad ? ET::villager : ET::town_center, nomad ? tr("Du mục") : tr("Nhà chính")},
			{bb::find_barracks, ET::barracks, tr("Nhà lính")},
		};
		const int n = int(sizeof items / sizeof items[0]);
		const float gap = 6*u, bh = 62*u;
		const float bw = std::min(84*u, (W - mx - side - 2*inset - (n-1)*gap) / n);
		const float y = H - bh - 10*u;
		for (int i = 0; i < n; ++i) {
			const float x = W - inset - (n-i)*bw - (n-1-i)*gap;
			const bool armed = items[i].action == bb::box_workers && bb::selection_armed();
			button(items[i].action, x, y, bw, bh, "", armed);
			if (items[i].action == bb::box_workers) {
				const float cx = x + bw*.5f;
				dl->AddRect(ImVec2(cx-17*u,y+6*u), ImVec2(cx+17*u,y+36*u), IM_COL32(145,232,165,255), 0, 0, 2*u);
				portrait(ET::villager, cx-11*u, y+10*u, 22*u, 22*u, player_index());
			} else portrait(items[i].type, x+4*u, y+4*u, bw-8*u, 34*u, player_index());
			centered(x, y+40*u, bw, 20*u, items[i].name, 14, armed ? mint : ivory);
		}
	};
	bool own = ent && ent->playerid == player_index();
	bool worker = false;
	for (auto r:selected) {
		const Entity *unit = e->gv.try_get(r);
		if (unit && unit->playerid == player_index() && is_worker(unit->type)) worker=true;
	}
	if (!worker && (mobile_panel == bb::gather_menu || mobile_panel == bb::repair)) {
		mobile_panel=0;
		place_type=-1;
	}
	if (mobile_panel) key(4,1,bb::back,tr("Quay lại"));
	switch (mobile_panel) {
	case bb::build_menu: {
		info = tr("Vuốt trái/phải để xem các nhà  ·  Kéo thẻ lên bản đồ để xây");
		if (!worker) info = tr("Không còn dân sống sót  ·  Xin dân từ Nhà chính để xây");
		// One row of every building, scrolled by swiping along the dock (columns 0-3).
		const float strip_x0 = start, strip_x1 = start + 4*cell - 7*u;
		const float strip_w = strip_x1 - strip_x0;
		const float max_scroll = std::max(0.f, choice_count*cell - 7*u - strip_w);
		{
			float dx, fling;
			bb::take_strip_scroll(dx, fling);
			const float dt = std::min(.05f, ImGui::GetIO().DeltaTime);
			if (dx != 0 || fling != 0) build_target = -1;
			if (build_next) {
				// "Show more": glide one screenful on, or back to the start at the end.
				const int first = int(std::floor((build_scroll + 1) / cell));
				build_target = build_scroll >= max_scroll - 1 ? 0 : first + 4;
				build_next = false;
			}
			build_scroll -= dx;
			if (fling != 0) build_fling = -fling;
			if (build_target >= 0) {
				const float goal = std::clamp(build_target*cell, 0.f, max_scroll);
				build_scroll += (goal - build_scroll) * std::min(1.f, dt*12);
				build_fling = 0;
				if (std::fabs(goal - build_scroll) < .5f) { build_scroll = goal; build_target = -1; }
			} else if (build_fling != 0) {
				build_scroll += build_fling*dt;
				build_fling *= std::exp(-dt*4.5f);
				if (std::fabs(build_fling) < 30*u) build_fling = 0;
			}
			if (build_scroll <= 0 || build_scroll >= max_scroll) build_fling = 0;
			build_scroll = std::clamp(build_scroll, 0.f, max_scroll);
		}
		const float row_y = dock_y + info_h;
		// A card only takes touches on its visible part, so a half-hidden card never
		// steals a press from the keys beside the row.
		auto strip_card = [&](int action, float x, float w, bool active) {
			const float vx0 = std::max(x, strip_x0), vx1 = std::min(x + w, strip_x1);
			const bool pressed = vx1 > vx0 && bb::touch_target(action, vx0, row_y, vx1 - vx0, card_h);
			dl->AddRectFilled(ImVec2(x,row_y), ImVec2(x+w,row_y+card_h), pressed ? pressed_bg : active ? selected_bg : card_bg, 10*u);
			if (active || pressed)
				dl->AddRect(ImVec2(x,row_y), ImVec2(x+w,row_y+card_h), IM_COL32(113, 189, 167, 190), 10*u, 0, 1.25f*u);
		};
		const ImageSet &icons = e->assets->anim_at(aoe::io::DrsId::gif_building_icons);
		for (unsigned i=0; i<choice_count; ++i) {
			const auto &choice = building_choices[i];
			auto need=build_requirement(choice.type,dev,player_index(),e->gv.entities,p.init.civilization(),
				host && choice.type == ET::town_center && host->can_found_nomad_center(player_index()));
			auto cost=p.init.cost(choice.type);
			const auto &data = models[choice.type == ET::gate ? unsigned(ET::wall) : unsigned(choice.type)];
			const auto &icon = e->assets->at(icons.try_at(display_color(player_index()), data.icon));
			float px,py;
			if (bb::building_preview(px,py) == choice.action) {
				int tx,ty;
				const bool hit = tile_at(px,py,tx,ty);
				const bool enough = need.empty() && p.res.can_afford(cost);
				const bool ok = hit && enough && !paused && valid_site(choice.type,tx,ty);
				info = paused ? tr("Bấm Tiếp tục để xây") : !need.empty() ? need : !enough ? tr("Chưa đủ tài nguyên") :
					ok ? tr("Thả tay để xây  ·  Kéo về thanh dưới để hủy") : tr("Không thể xây ở đây  ·  Kéo sang ô khác");
				if (hit) {
					auto at = e->tilepos(tx+1,ty,left,top,map.h_at(tx,ty));
					float radius=entity_info.at((unsigned)choice.type).size*.5f;
					if (radius==int(radius)) at.x-=e->tw*.5f;
					const float hw=e->tw*radius, hh=e->th*radius;
					ImVec2 a(at.x-hw,at.y), b(at.x,at.y-hh), c(at.x+hw,at.y), d(at.x,at.y+hh);
					dl->PushClipRect(ImVec2(0,top_h),ImVec2(W,dock_y),true);
					dl->AddQuadFilled(a,b,c,d,ok ? IM_COL32(50,220,95,88) : IM_COL32(246,56,40,112));
					for (unsigned layer : {data.base,data.color}) {
						auto id = (aoe::io::DrsId)layer;
						if (!e->assets->has_animation(id)) continue;
						const auto &sprite = e->assets->at(e->assets->anim_at(id).try_at(display_color(player_index()),data.frame));
						ImVec2 origin(at.x-sprite.hotspot_x,at.y-sprite.hotspot_y);
						dl->AddImage(e->image_texture(sprite.ref), origin, ImVec2(origin.x+sprite.bnds.w,origin.y+sprite.bnds.h),
							ImVec2(sprite.s0,sprite.t0),ImVec2(sprite.s1,sprite.t1),
							ok ? IM_COL32(240,255,241,195) : IM_COL32(255,105,95,190));
					}
					dl->AddQuad(a,b,c,d,ok ? IM_COL32(127,255,144,255) : IM_COL32(255,85,70,255),2.5f*u);
					dl->PopClipRect();
				}
			}
			const float x = strip_x0 + cell*i - build_scroll, y = row_y, w = cell - 7*u;
			if (x + w <= strip_x0 || x >= strip_x1) continue;
			bool active = place_type == (int)choice.type;
			dl->PushClipRect(ImVec2(strip_x0, row_y), ImVec2(strip_x1, row_y + card_h), true);
			strip_card(choice.action, x, w, active);
			float factor = std::min((card_h-46*u)/icon.bnds.h, (w-8*u)/icon.bnds.w);
			image(icon, x+(w-icon.bnds.w*factor)/2, y+5*u, factor);
			centered(x,y+name_y,w,20*u,tr(choice.name),16,ivory);
			centered(x,y+sub_y,w,19*u,need.empty() ? price_label(cost) : need,14,
				need.empty() && p.res.can_afford(cost) ? gold : IM_COL32(255,138,105,255));
			dl->PopClipRect();
		}
		if (max_scroll > 0) {
			// Arrows on an edge that hides more cards, and a thin scroll bar.
			auto chevron = [&](float x, bool right) {
				const float cy = row_y + card_h*.5f, h = 13*u, d = (right ? 1 : -1) * 7*u;
				dl->AddRectFilled(ImVec2(x - 11*u, cy - 20*u), ImVec2(x + 11*u, cy + 20*u), IM_COL32(8, 8, 8, 150), 8*u);
				dl->AddLine(ImVec2(x - d*.5f, cy - h), ImVec2(x + d*.5f, cy), ivory, 2.5f*u);
				dl->AddLine(ImVec2(x + d*.5f, cy), ImVec2(x - d*.5f, cy + h), ivory, 2.5f*u);
			};
			if (build_scroll > 1) chevron(strip_x0 + 12*u, false);
			if (build_scroll < max_scroll - 1) chevron(strip_x1 - 12*u, true);
			const float track_y = row_y + card_h + 2*u, knob_w = strip_w * strip_w / (strip_w + max_scroll);
			const float knob_x = strip_x0 + (strip_w - knob_w) * build_scroll / max_scroll;
			dl->AddRectFilled(ImVec2(strip_x0, track_y), ImVec2(strip_x1, track_y + 3*u), IM_COL32(255, 255, 255, 40), 2*u);
			dl->AddRectFilled(ImVec2(knob_x, track_y), ImVec2(knob_x + knob_w, track_y + 3*u), IM_COL32(255, 255, 255, 170), 2*u);
		}
		key(4,0,bb::more_buildings,build_scroll >= max_scroll - 1 ? tr("‹ Về đầu") : tr("Xem thêm ›"),true);
		break;
	}
	case bb::repair:
		centered(start,row,width,key_h,tr("Chạm nhà hoặc thuyền bị hỏng của bạn"),20,ivory);
		centered(start,row+key_pitch,4*cell,key_h,tr("Sửa sẽ tốn tài nguyên"),18,gold);
		break;
	case bb::gather_menu:
		key(0,0,bb::hunt,tr("Săn thú")); key(1,0,bb::repair,tr("Sửa chữa"));
		key(0,1,bb::wood,tr("Chặt gỗ")); key(1,1,bb::food,tr("Hái quả"));
		key(2,1,bb::gold,tr("Đào vàng")); key(3,1,bb::stone,tr("Đào đá"));
		centered(start+2*cell,row,width-2*cell,key_h,tr("Giao việc cho dân đã chọn"),20,ivory);
		break;
	case bb::diplomacy_menu: {
		info = tr("Ngoại giao, đồng minh & viện trợ tài nguyên");
		key(0,0,bb::play_taunt+0,tr("1. Đồng ý"));
		key(1,0,bb::play_taunt+2,tr("3. Cần thực"));
		key(2,0,bb::play_taunt+3,tr("4. Cần gỗ"));
		key(3,0,bb::play_taunt+4,tr("5. Cần vàng"));
		key(4,0,bb::play_taunt+13,tr("14. Bắt đầu"));
		auto build_rows = [&]() {
			if (host) return host->diplomacy_rows(player_index());
			std::vector<Server::DiplomacyRow> out;
			for (unsigned i = first_player_idx; i < e->gv.players.size(); ++i) {
				const auto &pv = e->gv.players[i];
				out.push_back({i, pv.init.team, pv.score, pv.alive, pv.init.name, pv.init.civilization(),
					pv.kills, pv.losses, pv.razings, pv.economy, pv.religion, pv.tech, pv.init.color});
			}
			return out;
		};
		if (!e->gv.players.empty()) {
			bb::hud_rects(0,0,W,H,0,0,0,0);
			float px = inset, py = top_h + 10*u, pw = W - 2*inset, ph = dock_y - 10*u - py;
			dl->AddRectFilled(ImVec2(px,py), ImVec2(px+pw,py+ph), panel, 8*u);
			dl->AddRect(ImVec2(px,py), ImVec2(px+pw,py+ph), edge, 8*u, 0, u);
			auto rows = build_rows();
			const bool directed = std::any_of(rows.begin(), rows.end(), [](const auto &r) { return r.stance.has_value(); });
			auto relation_name = [](CampaignStance stance) {
				return stance == CampaignStance::ally ? tr("Đồng minh") :
				       stance == CampaignStance::neutral ? tr("Trung lập") : tr("Kẻ thù");
			};
			centered(start,key2_y,4*cell-7*u,key_h, directed
				? tr("Chạm để đổi thái độ của bạn. Mỗi bên tự quyết định.")
				: tr("Chạm Đồng minh để liên kết · +100 để gửi tài nguyên (phí 25%)"),16,gold);
			unsigned my_team = e->gv.players[player_index()].init.team;
			if (!my_team) my_team = player_index();
			centered(px, py+4*u, pw, 28*u, tr("NGOẠI GIAO & VIỆN TRỢ   ·   Đội của bạn: #") + std::to_string(my_team), 20, ivory);
			int row_idx = 0;
			const char *rkinds[] = {tr("+100 Thực"), tr("+100 Gỗ"), tr("+100 Vàng"), tr("+100 Đá")};
			const ImU32 colors[] = {0, IM_COL32(99,193,255,255), IM_COL32(255,95,72,255), IM_COL32(255,231,71,255),
				IM_COL32(196,136,255,255), IM_COL32(255,159,66,255), IM_COL32(68,234,178,255), IM_COL32(255,156,202,255), IM_COL32(245,245,245,255)};
			for (const auto &r : rows) {
				if (r.pid == player_index()) continue;
				float ry = py + 36*u + row_idx * 47*u;
				if (ry + 43*u > py + ph) break;
				dl->AddRectFilled(ImVec2(px+10*u,ry), ImVec2(px+pw-10*u,ry+42*u), card_bg, 7*u);
				unsigned ci = (r.color >= 1 && r.color <= 8 ? r.color : r.pid) % 9;
				dl->AddCircleFilled(ImVec2(px+24*u,ry+21*u), 6*u, colors[ci], 12);
				unsigned rteam = r.team ? r.team : r.pid;
				const auto stance = r.stance.value_or(rteam == my_team ? CampaignStance::ally : CampaignStance::enemy);
				if (r.reciprocal && r.alive) {
					label(px+38*u, ry+3*u, ("#" + std::to_string(r.pid) + " " + r.civ).c_str(), 17, ivory);
					label(px+38*u, ry+22*u, (std::string(tr("Phía họ: ")) + relation_name(*r.reciprocal)).c_str(), 14, muted);
				} else {
					std::string lbl = r.civ + (r.alive ? (tr(" · Đ#") + std::to_string(rteam)) : tr(" · Đã bại"));
					label(px+38*u, ry+11*u, lbl.c_str(), 18, r.alive ? ivory : IM_COL32(150,140,125,255));
				}
				float ax = px + pw * 0.30f, aw = 108*u;
				button(bb::ally_toggle + int(r.pid), ax, ry+3*u, aw, 36*u, relation_name(stance), stance == CampaignStance::ally);
				float tx = ax + aw + 8*u, tw = (px + pw - 16*u - tx) / 4;
				if (r.alive) {
					for (int k=0; k<4; ++k)
						button(bb::tribute + int(r.pid)*4 + k, tx + k*tw, ry+3*u, tw-4*u, 36*u, rkinds[k]);
				}
				++row_idx;
			}
		}
		break;
	}
	case bb::scores_menu: {
		std::string brief = host ? host->mission_briefing() : e->gv.hud.mission_brief;
		info = brief.empty() ? tr("Bảng xếp hạng kinh tế, quân sự, tôn giáo & công nghệ") : brief;
		centered(start,key2_y,4*cell-7*u,key_h,brief.empty() ? tr("Điểm tổng hợp tất cả người chơi") : brief,17,gold);
		if (!e->gv.players.empty()) {
			bb::hud_rects(0,0,W,H,0,0,0,0);
			float px = inset, py = top_h + 10*u, pw = W - 2*inset, ph = dock_y - 10*u - py;
			dl->AddRectFilled(ImVec2(px,py), ImVec2(px+pw,py+ph), panel, 8*u);
			dl->AddRect(ImVec2(px,py), ImVec2(px+pw,py+ph), edge, 8*u, 0, u);
			const float cols_x[] = {0.02f, 0.28f, 0.37f, 0.51f, 0.66f, 0.78f, 0.90f};
			const char *hdrs[] = {tr("Người chơi"), tr("Đội"), tr("Kinh tế"), tr("Diệt/Mất"), tr("Tôn giáo"), tr("Công nghệ"), tr("Tổng")};
			for (int c=0; c<7; ++c) label(px + pw*cols_x[c], py+10*u, hdrs[c], 16, gold);
			std::vector<Server::DiplomacyRow> rows;
			if (host) rows = host->diplomacy_rows();
			else for (unsigned i = first_player_idx; i < e->gv.players.size(); ++i) {
				const auto &pv = e->gv.players[i];
				rows.push_back({i, pv.init.team, pv.score, pv.alive, pv.init.name, pv.init.civilization(),
					pv.kills, pv.losses, pv.razings, pv.economy, pv.religion, pv.tech, pv.init.color});
			}
			const ImU32 colors[] = {0, IM_COL32(99,193,255,255), IM_COL32(255,95,72,255), IM_COL32(255,231,71,255),
				IM_COL32(196,136,255,255), IM_COL32(255,159,66,255), IM_COL32(68,234,178,255), IM_COL32(255,156,202,255), IM_COL32(245,245,245,255)};
			for (size_t i=0; i<rows.size(); ++i) {
				const auto &r = rows[i];
				float ry = py + 36*u + float(i) * 41*u;
				if (ry + 38*u > py + ph) break;
				dl->AddRectFilled(ImVec2(px+10*u,ry), ImVec2(px+pw-10*u,ry+37*u),
					r.pid == player_index() ? selected_bg : card_bg, 7*u);
				unsigned ci = (r.color >= 1 && r.color <= 8 ? r.color : r.pid) % 9;
				dl->AddCircleFilled(ImVec2(px+pw*cols_x[0]+8*u, ry+18*u), 6*u, colors[ci], 12);
				std::string nm = r.civ + (r.pid == player_index() ? tr(" (Bạn)") : r.alive ? "" : tr(" (Bại)"));
				label(px+pw*cols_x[0]+20*u, ry+9*u, nm.c_str(), 17, r.alive ? ivory : IM_COL32(150,140,125,255));
				label(px+pw*cols_x[1], ry+9*u, std::to_string(r.team ? r.team : r.pid).c_str(), 17, gold);
				label(px+pw*cols_x[2], ry+9*u, std::to_string(r.economy).c_str(), 17, ivory);
				label(px+pw*cols_x[3], ry+9*u, (std::to_string(r.kills)+"/"+std::to_string(r.losses)).c_str(), 17, ivory);
				label(px+pw*cols_x[4], ry+9*u, std::to_string(r.religion).c_str(), 17, ivory);
				label(px+pw*cols_x[5], ry+9*u, std::to_string(r.tech).c_str(), 17, ivory);
				label(px+pw*cols_x[6], ry+9*u, std::to_string(r.score).c_str(), 18, gold);
			}
		}
		break;
	}
	case bb::leave_menu: {
		info = tr("Tùy chọn trận đấu, ngoại giao & lưu trận");
		char sp[32];
		double spd = host ? host->match_speed() : (e->gv.hud.gamespeed * World::gamespeed_step);
		snprintf(sp, sizeof sp, tr("Tốc độ %.2gx"), spd);
		key(0,0,bb::diplomacy_menu,tr("Ngoại giao"));
		key(1,0,bb::scores_menu,tr("Bảng điểm"));
		key(2,0,bb::cycle_speed,sp);
		button(bb::music_toggle,start+3*cell,row,cell-7*u,key_h,e->sfx.is_enabled_music() ? tr("Tắt nhạc") : tr("Bật nhạc"));
		key(4,0,bb::chat_menu,"Chat");
		button(bb::quit,start,key2_y,2*cell-7*u,key_h,tr("Về menu chính"),true);
		if (host) button(bb::save_game,start+2*cell,key2_y,2*cell-7*u,key_h,tr("Lưu trận"));
		break;
	}
	case bb::chat_menu: {
		info = tr("Trò chuyện & Tín hiệu giọng nói AoE (gửi cho đồng đội/cả phòng)");
		centered(start,key2_y,4*cell-7*u,key_h,tr("Chọn câu nhanh hoặc gõ tin nhắn · Gõ 1..20 để phát giọng nói"),16,gold);
		bb::hud_rects(0,0,W,H,0,0,0,0);
		float px = inset, py = top_h + 10*u, pw = W - 2*inset, ph = dock_y - 10*u - py;
		dl->AddRectFilled(ImVec2(px,py), ImVec2(px+pw,py+ph), panel, 8*u);
		dl->AddRect(ImVec2(px,py), ImVec2(px+pw,py+ph), edge, 8*u, 0, u);
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8*u);
		ImGui::SetNextWindowPos(ImVec2(px + 12*u, py + 10*u));
		ImGui::SetNextWindowSize(ImVec2(pw - 24*u, ph - 20*u));
		ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0,0,0,0));
		ImGui::PushStyleColor(ImGuiCol_Button, card_bg);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, selected_bg);
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, pressed_bg);
		ImGui::PushStyleColor(ImGuiCol_FrameBg, canvas);
		if (ImGui::Begin("##ChatOverlay", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings)) {
			ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(gold), tr("TRÒ CHUYỆN TRONG TRẬN"));
			float log_h = std::max(80.0f, ph - 165*u);
			if (ImGui::BeginChild("##ChatLog", ImVec2(-1, log_h), true)) {
				for (const std::string &line : e->chat)
					ImGui::TextWrapped("%s", line.c_str());
				if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 20.0f) ImGui::SetScrollHereY(1.0f);
			}
			ImGui::EndChild();
			ImGui::SetNextItemWidth(std::max(180.0f, pw - 190*u));
			bool enter = ImGui::InputText("##chat_input", chat_buf, sizeof(chat_buf), ImGuiInputTextFlags_EnterReturnsTrue);
			ImGui::SameLine();
			if ((ImGui::Button(tr("Gửi"), ImVec2(120*u, 36*u)) || enter) && chat_buf[0] && e->client) {
				e->client->send_chat_text(chat_buf);
				chat_buf[0] = '\0';
			}
			const char *quicks[] = {"1", "3", "4", "5", "11", "14", tr("Tấn công!"), tr("Phòng thủ!")};
			float qw = std::max(72.0f, (pw - 84*u) / 8.0f);
			for (int i = 0; i < 8; ++i) {
				if (i) ImGui::SameLine();
				if (ImGui::Button(quicks[i], ImVec2(qw, 32*u)) && e->client)
					e->client->send_chat_text(quicks[i]);
			}
		}
		ImGui::End();
		ImGui::PopStyleVar();
		ImGui::PopStyleColor(5);
		break;
	}
	case bb::save_game: {
		if (!host) { mobile_panel = 0; break; }
		const bool online = host->online();
		info = tr("Chọn 1 trong 12 ô để lưu trận đấu");
		centered(start,key2_y,4*cell-7*u,key_h,tr("Chạm vào Ô #1..#12 bên trên để lưu trạng thái trận"),16,gold);
		bb::hud_rects(0,0,W,H,0,0,0,0);
		float px = inset, py = top_h + 10*u, pw = W - 2*inset, ph = dock_y - 10*u - py;
		dl->AddRectFilled(ImVec2(px,py), ImVec2(px+pw,py+ph), panel, 8*u);
		dl->AddRect(ImVec2(px,py), ImVec2(px+pw,py+ph), edge, 8*u, 0, u);
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8*u);
		ImGui::SetNextWindowPos(ImVec2(px + 12*u, py + 10*u));
		ImGui::SetNextWindowSize(ImVec2(pw - 24*u, ph - 20*u));
		ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0,0,0,0));
		ImGui::PushStyleColor(ImGuiCol_Button, card_bg);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, selected_bg);
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, pressed_bg);
		if (ImGui::Begin("##SaveSlotsOverlay", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings)) {
			ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(gold), online ? tr("LƯU TRẬN ONLINE TRÊN MÁY CHỦ (12 Ô)") : tr("LƯU TRẬN ĐẤU (12 Ô LƯU)"));
			ImGui::Spacing();
			const float avail = ImGui::GetContentRegionAvail().x;
			const float gap = ImGui::GetStyle().ItemSpacing.x;
			const int columns = avail >= 570*u ? 3 : 2;
			const float cw = std::max(1.f, (avail-gap*(columns-1))/columns);
			for (int s = 1; s <= bb::max_save_slots; ++s) {
				if ((s - 1) % columns != 0) ImGui::SameLine();
				auto meta = online ? World::peek_save(bb::online_save_game_path(s), MatchMode::Online)
				                   : World::peek_save(bb::save_game_path(s, true));
				const std::string slot = tr("Ô #") + std::to_string(s);
				const char *map_title = meta.map_mode == 1
					? tr(pc_random_maps[meta.random_map % pc_random_map_count].title)
					: pc_maps[meta.map_index % pc_map_count].title;
				const std::string description = confirm_slot == unsigned(s) ? tr("Chạm lại để ghi đè") : meta.exists ?
					std::string(map_title) + "  ·  " + std::to_string(meta.width) + "×" + std::to_string(meta.height) :
					(!online && bb::has_save_game(s) ? tr("  ·  [Không đọc được]") : tr("[Trống]"));
				ImGui::PushID(s);
				const auto origin = ImGui::GetCursorScreenPos();
				ImGui::PushStyleColor(ImGuiCol_Button, meta.exists ? selected_bg : card_bg);
				const bool touched = ImGui::Button("##slot", ImVec2(cw, 54*u));
				ImGui::PopStyleColor();
				if (ImGui::IsItemVisible()) {
					auto *list = ImGui::GetWindowDrawList();
					ImVec2 right(origin.x+cw-9*u, origin.y+53*u);
					list->PushClipRect(origin, right, true);
					list->AddCircleFilled(ImVec2(origin.x+15*u,origin.y+17*u),3.5f*u,meta.exists ? mint : edge,10);
					list->AddText(font,17*u,ImVec2(origin.x+25*u,origin.y+7*u),ivory,slot.c_str());
					list->AddText(font,14*u,ImVec2(origin.x+12*u,origin.y+31*u),muted,description.c_str());
					list->PopClipRect();
				}
				if (touched) bb_action(bb::save_slot_1 + s - 1);
				ImGui::PopID();
			}
		}
		ImGui::End();
		ImGui::PopStyleVar();
		ImGui::PopStyleColor(4);
		break;
	}

	default:
		if (!own || e->cv.gameover) { shortcut(); break; }
		key(4,0,bb::clear,tr("Bỏ chọn"));
		if (is_building(ent->type)) {
			const bool town = ent->type == ET::town_center;
			const auto &civ = p.init.civilization();
			std::vector<ET> recruits;
			for (int j=int(ET::villager);j<int(ET::max);++j)
				if (producer_for(ET(j))==ent->type) recruits.push_back(ET(j));
			const bool producer = !recruits.empty();

			auto tech_name = [](Upgrade upg) -> const char* {
				using U = Upgrade;
				switch (upg) {
				case U::wall: return tr("Tường đá");
				case U::med_wall: return tr("Tường vừa");
				case U::fortified_wall: return tr("Tường kiên cố");
				case U::tower: return tr("Chòi canh");
				case U::sentry_tower: return tr("Chòi lính");
				case U::guard_tower: return tr("Chòi phòng");
				case U::ballista_tower: return tr("Chòi bắn đá");
				case U::domestication: return tr("Thuần hóa");
				case U::plow: return tr("Cày ruộng");
				case U::irrigation: return tr("Thủy lợi");
				case U::wood: return tr("Chặt gỗ");
				case U::artisanship: return tr("Thủ công");
				case U::craftsmanship: return tr("Tinh xảo");
				case U::gold: return tr("Đào vàng");
				case U::coinage: return tr("Đúc tiền");
				case U::stone: return tr("Đào đá");
				case U::siege_craft: return tr("Kỹ xảo đá");
				case U::wheel: return tr("Bánh xe");
				case U::nobility: return tr("Quý tộc");
				case U::engineering: return tr("Kỹ thuật");
				case U::architecture: return tr("Kiến trúc");
				case U::writing: return tr("Chữ viết");
				case U::logistics: return tr("Hậu cần");
				case U::aristocracy: return tr("Quân chủ");
				case U::ballistics: return tr("Đạn đạo");
				case U::alchemy: return tr("Giả kim");
				case U::axeman: return tr("Lính rìu");
				case U::short_sword: return tr("Kiếm ngắn");
				case U::broad_sword: return tr("Kiếm rộng");
				case U::long_sword: return tr("Kiếm dài");
				case U::legion: return tr("Quân đoàn");
				case U::improved_bow: return "Cung 2";
				case U::composite_bow: return "Cung 3";
				case U::heavy_horse_archer: return tr("Cung ngựa 2");
				case U::scythe_chariot: return tr("Ngựa R2");
				case U::heavy_cavalry: return tr("Ngựa chém 2");
				case U::cataphract: return tr("Ngựa giáp");
				case U::armored_elephant: return tr("Voi điên");
				case U::phalanx: return tr("Xiên 2");
				case U::centurion: return tr("Xiên thần");
				case U::heavy_catapult: return tr("Cẩu đá 2");
				case U::massive_catapult: return tr("Cẩu đá thần");
				case U::helepolis: return tr("Pháo thần");
				case U::fishing_ship: return tr("Thuyền cá 2");
				case U::war_galley: return tr("Thuyền 2");
				case U::trireme: return tr("Thuyền 3");
				case U::catapult_trireme: return tr("Thuyền cẩu đá");
				case U::juggernaught: return tr("Thuyền cẩu đá thần");
				case U::heavy_transport: return tr("Thuyền chở 2");
				case U::merchant_ship: return tr("Thuyền buôn 2");
				case U::tool_working: return tr("Công +2");
				case U::metal_working: return tr("Công +4");
				case U::metallurgy: return tr("Công +7");
				case U::inf_armor1: return tr("Giáp bộ 1");
				case U::inf_armor2: return tr("Giáp bộ 2");
				case U::inf_armor3: return tr("Giáp bộ 3");
				case U::arch_armor1: return tr("Giáp cung 1");
				case U::arch_armor2: return tr("Giáp cung 2");
				case U::arch_armor3: return tr("Giáp cung 3");
				case U::cav_armor1: return tr("Giáp ngựa 1");
				case U::cav_armor2: return tr("Giáp ngựa 2");
				case U::cav_armor3: return tr("Giáp ngựa 3");
				case U::bronze_shield: return tr("Khiên đồng");
				case U::iron_shield: return tr("Khiên sắt");
				case U::tower_shield: return tr("Khiên tháp");
				case U::astrology: return tr("Chiêm tinh");
				case U::mysticism: return tr("Thần bí");
				case U::polytheism: return tr("Đa thần");
				case U::afterlife: return tr("Kiếp sau");
				case U::monotheism: return tr("Độc thần");
				case U::fanaticism: return tr("Cuồng tín");
				case U::medicine: return tr("Y thuật");
				case U::jihad: return tr("Dân chiến");
				case U::martyrdom: return tr("Tuẫn đạo");
				default: return "";
				}
			};
			auto chain_next = [&](std::initializer_list<Upgrade> list) -> Upgrade {
				Upgrade last = *list.begin();
				for (Upgrade upg : list) {
					last = upg;
					if (!dev.learned(upg)) return upg;
				}
				return last;
			};
			std::vector<Upgrade> techs;
			switch (ent->type) {
			case ET::granary:
				techs = {chain_next({Upgrade::wall,Upgrade::med_wall,Upgrade::fortified_wall}),
				         chain_next({Upgrade::tower,Upgrade::sentry_tower,Upgrade::guard_tower,Upgrade::ballista_tower})};
				break;
			case ET::market:
				techs = {chain_next({Upgrade::domestication,Upgrade::plow,Upgrade::irrigation}),
				         chain_next({Upgrade::wood,Upgrade::artisanship,Upgrade::craftsmanship}),
				         chain_next({Upgrade::gold,Upgrade::coinage}),
				         chain_next({Upgrade::stone,Upgrade::siege_craft}),
				         Upgrade::wheel};
				break;
			case ET::government:
				techs = {Upgrade::nobility,Upgrade::architecture,Upgrade::engineering,Upgrade::writing,
				         Upgrade::logistics,Upgrade::aristocracy,Upgrade::ballistics,Upgrade::alchemy};
				break;
			case ET::temple:
				techs = {Upgrade::astrology,Upgrade::mysticism,Upgrade::polytheism,Upgrade::afterlife,
				         Upgrade::monotheism,Upgrade::fanaticism,Upgrade::medicine,Upgrade::jihad,Upgrade::martyrdom};
				break;
			case ET::storage_pit:
				techs = {chain_next({Upgrade::tool_working,Upgrade::metal_working,Upgrade::metallurgy}),
				         chain_next({Upgrade::inf_armor1,Upgrade::inf_armor2,Upgrade::inf_armor3}),
				         chain_next({Upgrade::arch_armor1,Upgrade::arch_armor2,Upgrade::arch_armor3}),
				         chain_next({Upgrade::cav_armor1,Upgrade::cav_armor2,Upgrade::cav_armor3}),
				         chain_next({Upgrade::bronze_shield,Upgrade::iron_shield,Upgrade::tower_shield})};
				break;
			case ET::barracks:
				techs = {Upgrade::axeman, chain_next({Upgrade::short_sword,Upgrade::broad_sword,Upgrade::long_sword,Upgrade::legion})};
				break;
			case ET::range:
				techs = {chain_next({Upgrade::improved_bow,Upgrade::composite_bow}), Upgrade::heavy_horse_archer};
				break;
			case ET::stable:
				techs = {Upgrade::scythe_chariot, chain_next({Upgrade::heavy_cavalry,Upgrade::cataphract}), Upgrade::armored_elephant};
				break;
			case ET::academy:
				techs = {chain_next({Upgrade::phalanx,Upgrade::centurion})};
				break;
			case ET::siege:
				techs = {chain_next({Upgrade::heavy_catapult,Upgrade::massive_catapult}), Upgrade::helepolis};
				break;
			case ET::dock:
				techs = {Upgrade::fishing_ship, chain_next({Upgrade::war_galley,Upgrade::trireme,
				                                          Upgrade::catapult_trireme,Upgrade::juggernaught}),
				         Upgrade::heavy_transport, Upgrade::merchant_ship};
				break;
			default: break;
			}
			auto missing_tech = [&](Upgrade u) -> std::string {
				Upgrade pre = dev.missing_upgrade(u);
				if (pre != Upgrade::count) return std::string(tr("Cần ")) + tech_name(pre);
				return {};
			};
			auto render_techs = [&](size_t tbegin, size_t tend, int start_col = 0) {
				int col = start_col;
				for (size_t idx = tbegin; idx < tend && col < 4; ++idx) {
					auto t = techs[idx];
					unsigned j = unsigned(t);
					const auto &rule = pc::techs[j];
					float x = start + cell * col++, w = cell - 7 * u;
					const auto remaining = dev.technology_remaining(t);
					button(bb::research_tech + int(j), x, row, w, card_h, "", remaining != 0);
					const auto &sheet = e->assets->anim_at(aoe::io::DrsId::gif_tech_icons);
					const auto &pic = e->assets->at(sheet.try_at(display_color(player_index()), rule.icon));
					float scale = std::min((card_h - 48 * u) / pic.bnds.h, (w - 8 * u) / pic.bnds.w);
					image(pic, x + (w - pic.bnds.w * scale) * .5f, row + 6 * u, scale);
					centered(x, row + name_y, w, 20 * u, tech_name(t), 16, ivory);
					bool civ_ok = civ_allows_upgrade(civ, t);
					std::string pre = missing_tech(t);
					std::string sub = !civ_ok ? tr("Văn minh khóa") : dev.learned(t) ? tr("Đã nâng") :
						remaining ? std::to_string(remaining) + "s" :
						dev.busy(ent->ref, ent->type) ? tr("Đang nghiên cứu") :
						dev.age < rule.age ? tr("Cần đời ") + std::to_string(rule.age) :
						!pre.empty() ? pre : price_label(dev.price(t));
					centered(x, row + sub_y, w, 19 * u, sub, 14,
						civ_ok && (dev.learned(t) || remaining ||
						(!dev.busy(ent->ref, ent->type) && dev.can_learn(t) && p.res.can_afford(dev.price(t)))) ?
						gold : IM_COL32(255, 138, 105, 255));
				}
			};
			if (ent->is_constructing()) {
				key(4,1,bb::idle,tr("Dân rảnh"));
				centered(start,row,4*cell,card_h,tr("Đang xây dựng"),22,gold);
				break;
			}
			if (producer) {
				unsigned unit_pages = std::max(1u, unsigned((recruits.size() + 1) / 2));
				unsigned tech_pages = unsigned((techs.size() + 3) / 4);
				unsigned total_pages = unit_pages + tech_pages;
				unsigned page = train_page % total_pages;
				if (total_pages > 1)
					key(4,1,bb::more_recruits, page + 1 < unit_pages ? tr("Quân khác") : (tech_pages && page + 1 == unit_pages ? tr("Nâng cấp") : tr("Xem tiếp")), true);
				else
					key(4,1,bb::idle,tr("Dân rảnh"));
				if (page < unit_pages) {
					int begin = int(page * 2), end = std::min(int(recruits.size()), begin + 2);
					for (int j=begin; j<end; ++j) {
						auto type=recruits[j];
						auto cost=p.init.cost(type);
						auto need = training_requirement(type, dev, civ);
						card(j-begin,bb::recruit+int(type),type,town ? tr("Xin dân") : unit_card_look(type, dev.completed).name,
							need.empty() ? price_label(cost) : need, need.empty() && p.res.can_afford(cost));
					}
					auto q = live ? live->production(ent->ref) : e->gv.hud.production(ent->ref);
					float x=start+2*cell,w=2*cell-8*u;
					centered(x,row+2*u,w,20*u,tr("Hàng đợi   ")+std::to_string(q.queued)+"/5",18,gold);
					float slot = std::min(w/5,46*u);
					for (unsigned i=0;i<5;++i) {
						float px=x+(w-slot*5)/2+slot*i;
						dl->AddRect(ImVec2(px,row+24*u),ImVec2(px+slot-4*u,row+20*u+slot),gold,3*u);
						if (i<q.queued) portrait(q.units.at(i),px+u,row+25*u,slot-6*u,slot-6*u,player_index());
					}
					if (q.queued) {
						float progress=1.f-float(q.seconds)/entity_info.at((unsigned)q.units.front()).time;
						dl->AddRectFilled(ImVec2(x,row+card_h-8*u),ImVec2(x+w,row+card_h-2*u),IM_COL32(96,77,55,255));
						dl->AddRectFilled(ImVec2(x,row+card_h-8*u),ImVec2(x+w*progress,row+card_h-2*u),IM_COL32(138,198,97,255));
					}
				} else {
					size_t tbegin = size_t(page - unit_pages) * 4;
					size_t tend = std::min(techs.size(), tbegin + 4);
					render_techs(tbegin, tend);
				}
			}
			if (town || ent->type == ET::storage_pit) {
				bool gear = !town;
				if (gear) {
					unsigned extra_pages = techs.size() > 3 ? unsigned((techs.size() - 3 + 3) / 4) : 0u;
					unsigned sp_pages = 1u + extra_pages;
					unsigned sp_page = tech_page % sp_pages;
					key(4,1,bb::more_techs, sp_page == 0 ? tr("Khiên & Ngựa") : tr("Về Công/Giáp"), true);
					if (sp_page == 0) {
						auto c = dev.cost(true);
						bool maxed = dev.gear+1>=dev.age;
						auto n=[](unsigned v){return std::to_string(v);};
						std::string cost = n(c.gold)+tr(" vàng ")+n(c.stone)+tr(" đá");
						const bool busy = dev.seconds || dev.busy(ent->ref, ent->type);
						std::string sub = busy ? tr("Đang nghiên cứu") : maxed ? tr("Đã tối đa") : cost;
						card(0,bb::equip,ET::melee1,tr("Trang bị"),sub,!busy && !maxed && p.res.can_afford(c));
						render_techs(0, std::min<size_t>(3, techs.size()), 1);
					} else {
						size_t tbegin = 3u + size_t(sp_page - 1) * 4;
						size_t tend = std::min(techs.size(), tbegin + 4);
						render_techs(tbegin, tend);
					}
				} else {
					auto c = dev.cost(false);
					bool maxed = dev.age>=4;
					unsigned have_bld = live ? live->age_buildings(player_index()) : unsigned(e->gv.hud.age_blds);
					bool enough_bld = have_bld >= 2;
					auto n=[](unsigned v){return std::to_string(v);};
					std::string cost = n(c.food)+tr(" thực")+(c.gold ? " "+n(c.gold)+tr(" vàng") : "");
					const bool busy = dev.seconds || dev.busy(ent->ref, ent->type);
					std::string sub = busy ? tr("Đang nghiên cứu") : maxed ? tr("Đã tối đa") :
						!enough_bld ? tr("Thiếu: ")+n(have_bld)+tr("/2 loại nhà đời ")+n(dev.age) : cost;
					if (!maxed) {
						const char *req_list = dev.age == 1 ? tr("Nhà lính, Kho lương, Kho chứa, Bến") :
							dev.age == 2 ? tr("Chợ, Nhà cung, Nhà ngựa") : tr("Đền, Học viện, Nhà pháo, Chính phủ");
						info += tr("  ·  Đời ") + n(dev.age + 1) + ": " + n(have_bld) + "/2 (" + req_list + ")";
					}
					card(1,bb::advance,ET::town_center,maxed ? tr("Đời IV") : tr("Lên đời ")+n(dev.age+1),
						sub, !busy && !maxed && enough_bld && p.res.can_afford(c));
				}
			} else if (!techs.empty() && !producer) {
				unsigned tpages = std::max(1u, unsigned((techs.size() + 3) / 4));
				unsigned tpage = tech_page % tpages;
				if (tpages > 1) key(4,1,bb::more_techs,tr("Xem tiếp"),true);
				else key(4,1,bb::idle,tr("Dân rảnh"));
				size_t tbegin = size_t(tpage) * 4, tend = std::min(techs.size(), tbegin + 4);
				render_techs(tbegin, tend);
				if (ent->type==ET::granary) centered(start+2*cell,row,2*cell,card_h,tr("Nhận quả và lúa"),19,gold);
			} else if (!producer) {
				key(4,1,bb::idle,tr("Dân rảnh"));
				if (ent->type == ET::house || ent->type == ET::farm || ent->type == ET::wall || ent->type == ET::gate || ent->type == ET::tower || ent->type == ET::wonder)
					key(3,1,bb::delete_ent,tr("Phá bỏ"));
				portrait(ent->type,start+cell,row+6*u,cell-7*u,card_h-12*u,player_index());
				centered(start+2*cell,row,2*cell,key_h,ent->type==ET::house ? tr("+4 chỗ ở") :
					ent->type==ET::farm ? tr("Chọn dân rồi chạm ruộng") :
					ent->type==ET::gate ? tr("Quân đồng minh đi qua được") :
					ent->type==ET::wonder ? tr("Giữ 200s để thắng!") :
					tr(entity_info.at((unsigned)ent->type).name.c_str()),19,gold);
			}
			break;
		}
		// Individual portraits select a member of a group and center the camera.
		if (portrait_start >= selected.size()) portrait_start=0;
		float slot = std::min(75*u,(3*cell-8*u)/5);
		for (size_t j=0; j<5 && j+portrait_start<selected.size(); ++j) {
			const Entity &unit = e->gv.get(selected[j+portrait_start]);
			float x=start+j*slot, w=slot-5*u;
			button(bb::portrait+int(j+portrait_start),x,row,w,key_h,"");
			portrait(unit.type,x,row+2*u,w,key_h-12*u,unit.playerid,&unit);
			dl->AddRectFilled(ImVec2(x+3*u,row+key_h-8*u),ImVec2(x+3*u+(w-6*u)*unit.stats.hp/std::max(1u,unit.stats.maxhp),row+key_h-3*u),IM_COL32(145,220,106,255));
		}
		if (selected.size()>5) key(3,0,bb::more_units,tr("Nhóm sau"));
		else key(3,0,bb::army,tr("Chọn quân"));
		if (!worker && ent->type == ET::trade_boat) {
			const auto trade = live ? live->trade_status(ent->ref) : e->gv.hud.trade_status(ent->ref);
			key(0,1,bb::trade_wood,tr("20 gỗ"),trade.good == TradeGood::wood);
			key(1,1,bb::trade_food,tr("20 thực"),trade.good == TradeGood::food);
			key(2,1,bb::trade_stone,tr("20 đá"),trade.good == TradeGood::stone);
			key(3,1,bb::delete_ent,tr("Xóa"));
			key(4,1,bb::home,tr("Nhà chính"));
			if (trade.gold) info += tr("   ·   Chở ") + std::to_string(trade.gold) + tr(" vàng");
			else info += std::string("   ·   ") + (p.res.can_afford(trade.price())
				? tr("Chọn hàng rồi chạm bến của người chơi khác") : tr("Chưa đủ tài nguyên"));
			break;
		}
		key(0,1,bb::idle,tr("Dân rảnh"));
		key(1,1,bb::box_workers,tr("Khoanh dân"),bb::selection_armed());
		if (worker) {
			// The first three portraits use <2 cells; larger groups also
			// have Repair in Gather, without covering portraits or paging.
			if (selected.size() <= 3) key(2,0,bb::repair,tr("Sửa chữa"));
			key(2,1,bb::build_menu,tr("Xây nhà")); key(3,1,bb::gather_menu,tr("Khai thác"));
		} else if (ent->type == ET::transport_boat) {
			unsigned cc = live ? live->cargo_count(ent->ref) : e->gv.hud.cargo(ent->ref);
			centered(start+2*cell,row+key_pitch,cell-7*u,key_h,tr("Chở ")+std::to_string(cc)+(ent->has(Upgrade::heavy_transport) ? "/10" : "/5"),17,ivory);
			key(3,1,bb::delete_ent,tr("Xóa"));
		} else {
			UnitStance st = live ? live->entity_stance(ent->ref) : e->gv.hud.stance(ent->ref);
			const char *slbl = st == UnitStance::defensive ? tr("Thế: Thủ") :
				st == UnitStance::stand_ground ? tr("Thế: Đứng") : tr("Thế: Công");
			key(2,1,bb::cycle_stance,slbl,st != UnitStance::aggressive);
			key(3,1,bb::delete_ent,tr("Xóa"));
		}
		key(4,1,bb::home,tr("Nhà chính"));
	}
	if (!collapsed) centered(start,dock_y,width,info_h,info,13,muted);
	std::string hint;
	if (bb::selection_armed()) hint = tr("Kéo một vùng để chọn dân");
	if (place_type >= 0) hint = tr("Chạm đất trống để đặt nhà");
	if (!feedback.empty() && (Sint32)(feedback_until-SDL_GetTicks()) > 0) hint = feedback;
	if (!hint.empty()) {
		float w = std::min(W-20*u, font->CalcTextSizeA(19*u,1e6f,0,hint.c_str()).x+40*u);
		surface(ImVec2((W-w)/2,top_h+9*u), ImVec2((W+w)/2,top_h+48*u), 12*u, panel);
		centered((W-w)/2,top_h+9*u,w,39*u,hint,18,ivory);
	}
	static ScoreStatus status_seen{};
	if (!host || host->online()) status_seen = ScoreStatus{};
	else if (live) status_seen = live->score_status(player_index());
	const auto status = status_seen;
	if (!e->cv.gameover) {
		auto cd = live ? live->countdown_status() :
			Server::CountdownStatus{e->gv.hud.wonder_team, e->gv.hud.wonder_sec, e->gv.hud.objective_team, e->gv.hud.objective_sec};
		std::string timer_txt;
		if (status.goal.mode != ScoreMode::standard && status.members) {
			char avg[40];
			snprintf(avg, sizeof avg, "%.1f", double(status.team_points) / status.members);
			timer_txt = tr("Điểm đội: ") + std::string(avg);
			if (status.goal.mode == ScoreMode::score) timer_txt += " / " + std::to_string(status.goal.target);
			else timer_txt += "   ·   " + std::to_string(status.remaining_years) + tr(" năm còn lại");
		}
		if (cd.wonder_years) {
			timer_txt = cd.wonder_team ? tr("Kỳ quan Đội ") + std::to_string(cd.wonder_team) : std::string(tr("Kỳ quan"));
			timer_txt += ": ";
			timer_txt += cd.wonder_years == 1 ? tr("1 năm còn lại") : std::to_string(cd.wonder_years) + tr(" năm còn lại");
		} else if (cd.wonder_team && cd.wonder_sec)
			timer_txt = tr("Kỳ quan Đội ") + std::to_string(cd.wonder_team) + ": " + std::to_string(cd.wonder_sec) + "s";
		if (cd.objective_team && cd.objective_sec) {
			if (!timer_txt.empty()) timer_txt += "   ·   ";
			timer_txt += tr("Di tích Đội ") + std::to_string(cd.objective_team) + ": " + std::to_string(cd.objective_sec) + "s";
		}
		if (!timer_txt.empty()) {
			float ty = top_h + (hint.empty() ? 9*u : 54*u);
			float tw = std::min(W-20*u, font->CalcTextSizeA(18*u,1e6f,0,timer_txt.c_str()).x+36*u);
			dl->AddRectFilled(ImVec2((W-tw)/2,ty), ImVec2((W+tw)/2,ty+36*u), panel,6*u);
			dl->AddRect(ImVec2((W-tw)/2,ty), ImVec2((W+tw)/2,ty+36*u), gold, 6*u);
			centered((W-tw)/2,ty,tw,36*u,timer_txt,18,gold);
		}
	}
	if (e->chat.size() > last_chat_seen) {
		last_chat_seen = e->chat.size();
		chat_toast = e->chat.back();
		chat_toast_until = SDL_GetTicks() + 4200;
	}
	if (!chat_toast.empty() && (Sint32)(chat_toast_until - SDL_GetTicks()) > 0 && mobile_panel != bb::chat_menu) {
		float cw = std::min(W * 0.55f, font->CalcTextSizeA(17*u, 1e6f, 0, chat_toast.c_str()).x + 32*u);
		dl->AddRectFilled(ImVec2(inset, bottom_edge - 40*u), ImVec2(inset + cw, bottom_edge - 8*u), panel, 6*u);
		dl->AddRect(ImVec2(inset, bottom_edge - 40*u), ImVec2(inset + cw, bottom_edge - 8*u), edge, 6*u);
		centered(inset, bottom_edge - 40*u, cw, 32*u, chat_toast, 17, ivory);
	}
	if (e->cv.gameover) str_scream(status.draw ? tr("HÒA") : e->cv.victory ? tr("CHIẾN THẮNG") : tr("THẤT BẠI"));
	else if (paused) str_scream(tr("TẠM DỪNG"));
}

} } // namespace aoe::ui
