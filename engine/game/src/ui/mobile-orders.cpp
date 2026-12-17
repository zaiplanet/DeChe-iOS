// Touch-RTS order feedback: smoothed unit drawing, ground markers for orders,
// building rally flags and drag-to-command. iOS only.
#include "../localization.hpp"
#include "../ui.hpp"
#include "../engine.hpp"

#ifdef BB_IOS
#include "bb_ios.h"

#include <algorithm>
#include <cmath>

namespace aoe {

namespace ui {

namespace {

constexpr unsigned kMoveMs = 850, kTargetMs = 700, kRallyMs = 900;

void iso_ring(ImDrawList *dl, ImVec2 c, float rx, ImU32 col, float thickness) {
	constexpr int n = 32;
	for (int i = 0; i < n; ++i) {
		const float a = 6.2831853f * i / n;
		dl->PathLineTo(ImVec2(c.x + std::cos(a) * rx, c.y + std::sin(a) * rx * .5f));
	}
	dl->PathStroke(col, ImDrawFlags_Closed, thickness);
}

void iso_disc(ImDrawList *dl, ImVec2 c, float rx, ImU32 col) {
	constexpr int n = 24;
	for (int i = 0; i < n; ++i) {
		const float a = 6.2831853f * i / n;
		dl->PathLineTo(ImVec2(c.x + std::cos(a) * rx, c.y + std::sin(a) * rx * .5f));
	}
	dl->PathFillConvex(col);
}

ImU32 with_alpha(ImU32 c, float a) {
	const unsigned alpha = unsigned(std::clamp(a, 0.f, 1.f) * ((c >> IM_COL32_A_SHIFT) & 0xff));
	return (c & ~IM_COL32_A_MASK) | (alpha << IM_COL32_A_SHIFT);
}

void dashed(ImDrawList *dl, ImVec2 a, ImVec2 b, ImU32 col, float thickness, float dash, float offset) {
	const float dx = b.x - a.x, dy = b.y - a.y, len = std::sqrt(dx * dx + dy * dy);
	if (len < 1) return;
	const float ux = dx / len, uy = dy / len;
	for (float s = -std::fmod(offset, 2 * dash); s < len; s += 2 * dash) {
		const float s0 = std::max(0.f, s), s1 = std::min(len, s + dash);
		if (s1 > s0) dl->AddLine(ImVec2(a.x + ux * s0, a.y + uy * s0), ImVec2(a.x + ux * s1, a.y + uy * s1), col, thickness);
	}
}

// A waving cloth flag on a pole, planted at `base` (its foot on the ground).
void draw_flag(ImDrawList *dl, ImVec2 base, float s, ImU32 cloth, float phase, float drop = 0) {
	base.y -= drop;
	iso_disc(dl, ImVec2(base.x, base.y + drop), 8 * s, IM_COL32(0, 0, 0, 90));
	const ImVec2 top(base.x, base.y - 36 * s);
	dl->AddLine(base, top, IM_COL32(58, 42, 27, 255), 2.6f * s);
	dl->AddLine(ImVec2(base.x - .7f * s, base.y), ImVec2(top.x - .7f * s, top.y), IM_COL32(150, 118, 76, 255), .9f * s);
	dl->AddCircleFilled(top, 2.2f * s, IM_COL32(222, 186, 98, 255));
	constexpr int seg = 7;
	const float w = 22 * s, h = 13 * s;
	auto wave = [&](int i) {
		const float k = float(i) / seg;
		return std::sin(phase + k * 3.2f) * 2.4f * s * k;
	};
	for (int i = 0; i < seg; ++i) {
		const float x0 = top.x + w * i / seg, x1 = top.x + w * (i + 1) / seg;
		const float y0 = top.y + 1.5f * s + wave(i), y1 = top.y + 1.5f * s + wave(i + 1);
		const float shade = .82f + .18f * std::sin(phase + i * .9f);
		const ImU32 r = (cloth >> IM_COL32_R_SHIFT) & 0xff, g = (cloth >> IM_COL32_G_SHIFT) & 0xff, b = (cloth >> IM_COL32_B_SHIFT) & 0xff;
		const ImU32 c = IM_COL32(unsigned(r * shade), unsigned(g * shade), unsigned(b * shade), 255);
		dl->AddQuadFilled(ImVec2(x0, y0), ImVec2(x1, y1), ImVec2(x1, y1 + h), ImVec2(x0, y0 + h), c);
	}
	// Edge lines read well over grass and sand alike.
	for (int i = 0; i < seg; ++i) {
		const float x0 = top.x + w * i / seg, x1 = top.x + w * (i + 1) / seg;
		const float y0 = top.y + 1.5f * s + wave(i), y1 = top.y + 1.5f * s + wave(i + 1);
		dl->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(20, 16, 12, 200), s);
		dl->AddLine(ImVec2(x0, y0 + h), ImVec2(x1, y1 + h), IM_COL32(20, 16, 12, 200), s);
	}
	dl->AddLine(ImVec2(top.x + w, top.y + 1.5f * s + wave(seg)), ImVec2(top.x + w, top.y + 1.5f * s + wave(seg) + h), IM_COL32(20, 16, 12, 200), s);
}

bool trains_units(EntityType t) {
	using E = EntityType;
	switch (t) {
	case E::town_center: case E::barracks: case E::range: case E::stable: case E::temple:
	case E::academy: case E::siege: case E::dock:
		return true;
	default:
		return false;
	}
}

} // namespace

ImU32 hud_player_color(unsigned c) {
	static const ImU32 colors[] = {IM_COL32(220, 220, 220, 255), IM_COL32(99, 193, 255, 255), IM_COL32(255, 95, 72, 255),
		IM_COL32(255, 231, 71, 255), IM_COL32(196, 136, 255, 255), IM_COL32(255, 159, 66, 255), IM_COL32(68, 234, 178, 255),
		IM_COL32(255, 156, 202, 255), IM_COL32(245, 245, 245, 255)};
	return colors[c <= 8 ? c : 0];
}

void tiled_panel(ImDrawList *dl, io::DrsId id, ImVec2 a, ImVec2 b, float scale, ImU32 shade) {
	if (!eng || !eng->assets_ptr() || b.x <= a.x || b.y <= a.y) return;
	Assets &as = *eng->assets_ptr();
	if (!as.drs_ids.count(id)) {
		dl->AddRectFilled(a, b, IM_COL32(28, 27, 26, 255));
		return;
	}
	const gfx::ImageRef &img = as.at(id);
	const float tw = std::max(8.f, img.bnds.w * scale), th = std::max(8.f, img.bnds.h * scale);
	const ImTextureID tex = eng->image_texture(img.ref);
	dl->PushClipRect(a, b, true);
	for (float y = a.y; y < b.y; y += th) {
		const float h = std::min(th, b.y - y);
		const float t1 = img.t0 + (img.t1 - img.t0) * h / th;
		for (float x = a.x; x < b.x; x += tw) {
			const float w = std::min(tw, b.x - x);
			const float s1 = img.s0 + (img.s1 - img.s0) * w / tw;
			dl->AddImage(tex, ImVec2(x, y), ImVec2(x + w, y + h), ImVec2(img.s0, img.t0), ImVec2(s1, t1));
		}
	}
	if (shade & IM_COL32_A_MASK) dl->AddRectFilled(a, b, shade);
	dl->PopClipRect();
}

// --- smoothing ---------------------------------------------------------------

ImVec2 UICache::smooth_pos(const Entity &ent) {
	const unsigned now = SDL_GetTicks();
	auto lerp = [now](const Smooth &s) {
		const float f = std::clamp(float(now - s.t) / float(std::max(1u, s.dt)), 0.f, 1.f);
		return ImVec2(s.px + (s.tx - s.px) * f, s.py + (s.ty - s.py) * f);
	};
	auto it = smooth.find(ent.ref);
	if (it == smooth.end()) {
		smooth.emplace(ent.ref, Smooth{ent.x, ent.y, ent.x, ent.y, now, 33, smooth_frame});
		return ImVec2(ent.x, ent.y);
	}
	Smooth &s = it->second;
	s.seen = smooth_frame;
	if (ent.x != s.tx || ent.y != s.ty) {
		const ImVec2 cur = lerp(s);
		const unsigned gap = now - s.t;
		// A unit that just started moving keeps the usual tick spacing.
		s.dt = gap > 140 ? 33u : std::clamp(gap, 12u, 90u);
		const bool teleport = std::hypot(ent.x - cur.x, ent.y - cur.y) > 1.6f;
		s.px = teleport ? ent.x : cur.x;
		s.py = teleport ? ent.y : cur.y;
		s.tx = ent.x;
		s.ty = ent.y;
		s.t = now;
	}
	return lerp(s);
}

void UICache::smooth_prune() {
	if (++smooth_frame % 240) return;
	for (auto it = smooth.begin(); it != smooth.end();)
		it = smooth_frame - it->second.seen > 120 ? smooth.erase(it) : std::next(it);
}

// --- order markers -----------------------------------------------------------

void UICache::add_marker(float tx, float ty, MarkerKind kind, IdPoolRef target) {
	markers.erase(std::remove_if(markers.begin(), markers.end(), [&](const Marker &m) {
		return m.kind == kind && kind != MarkerKind::rally;  // one fresh marker per order type
	}), markers.end());
	markers.push_back(Marker{tx, ty, SDL_GetTicks(), kind, target});
}

void UICache::show_markers() {
	const unsigned now = SDL_GetTicks();
	const float s = ImGui::GetIO().DisplaySize.y / 600.f;
	ImDrawList *dl = ImGui::GetBackgroundDrawList();
	Assets &a = *e->assets.get();
	for (auto it = markers.begin(); it != markers.end();) {
		const Marker &m = *it;
		const unsigned life = m.kind == MarkerKind::move ? kMoveMs : m.kind == MarkerKind::rally ? kRallyMs : kTargetMs;
		const unsigned age = now - m.t;
		if (age >= life) { it = markers.erase(it); continue; }
		const float k = float(age) / life;
		float x = m.x, y = m.y;
		if (m.target != invalid_ref) {
			const Entity *t = e->gv.try_get(m.target);
			if (t) {
				const ImVec2 p = is_building(t->type) || is_resource(t->type) ? ImVec2(t->x, t->y) : smooth_pos(*t);
				x = p.x; y = p.y;
			}
		}
		const uint8_t h = e->gv.t.h_at(int(x), int(y));
		const ImVec2 c(e->tilepos(x + 1, y, left, top, h));
		switch (m.kind) {
		case MarkerKind::move: {
			// The PC "move to" sprite, enlarged for a phone screen, over a closing ring.
			const float fade = 1 - std::max(0.f, (k - .6f) / .4f);
			iso_ring(dl, c, (24 - 14 * std::min(1.f, k * 1.6f)) * s, with_alpha(IM_COL32(140, 255, 160, 255), fade), 2.2f * s);
			iso_disc(dl, c, 3 * s, with_alpha(IM_COL32(140, 255, 160, 255), fade));
			if (a.has_animation(io::DrsId::gif_moveto)) {
				const ImageSet &set = a.anim_at(io::DrsId::gif_moveto);
				const unsigned frames = (unsigned)set.imgs.size();
				if (frames > 1) {
					const unsigned f = 1 + std::min(frames - 2, unsigned(k * (frames - 1)));
					const gfx::ImageRef &img = a.at(set.try_at(f));
					const float zs = 1.35f * s;
					const ImVec2 p0(c.x - img.hotspot_x * zs, c.y - img.hotspot_y * zs);
					dl->AddImage(e->image_texture(img.ref), p0, ImVec2(p0.x + img.bnds.w * zs, p0.y + img.bnds.h * zs),
					             ImVec2(img.s0, img.t0), ImVec2(img.s1, img.t1), with_alpha(IM_COL32_WHITE, fade));
				}
			}
			break;
		}
		case MarkerKind::attack:
		case MarkerKind::work: {
			// Like the PC, which flashes the object that was ordered on: blink the target's
			// own footprint (the shape of the selection outline) three times, no ring.
			const Entity *t = m.target != invalid_ref ? e->gv.try_get(m.target) : nullptr;
			if (!t || std::fmod(k * 3, 1.f) > .55f) break;
			const ImU32 col = m.kind == MarkerKind::attack ? IM_COL32(255, 86, 70, 235) : IM_COL32(255, 214, 92, 235);
			const float size = entity_info.at((unsigned)t->type).size;
			const float fx = x + 1, fy = y;
			ImVec2 l, b, r, tp;
			if (is_building(t->type)) {
				ImVec2 cc = e->tilepos(fx, fy, left, top, h);
				if (int(size) % 2 == 0) cc.x -= e->tw * .5f;
				const float hw = size * e->tw * .5f, hh = size * e->th * .5f;
				l = ImVec2(cc.x - hw, cc.y); b = ImVec2(cc.x, cc.y + hh);
				r = ImVec2(cc.x + hw, cc.y); tp = ImVec2(cc.x, cc.y - hh);
			} else {
				l = e->tilepos(fx, fy, left - 2 * size, top, h);
				b = e->tilepos(fx, fy, left, top + size, h);
				r = e->tilepos(fx, fy, left + 2 * size, top, h);
				tp = e->tilepos(fx, fy, left, top - size, h);
			}
			const ImVec2 pts[4] = {l, b, r, tp};
			dl->AddPolyline(pts, 4, col, ImDrawFlags_Closed, 2.f);
			break;
		}
		case MarkerKind::rally:
			iso_ring(dl, c, (10 + 18 * k) * s, with_alpha(IM_COL32(255, 240, 200, 255), 1 - k), 2 * s);
			break;
		}
		++it;
	}
}

// --- rally points ------------------------------------------------------------

bool UICache::try_set_rally(float mx, float my, const Entity *hit) {
	std::vector<IdPoolRef> trainers;
	for (IdPoolRef r : selected) {
		const Entity *b = e->gv.try_get(r);
		if (!b) continue;
		if (b->playerid != player_index() || !is_building(b->type)) return false;  // units or foreign: not ours to flag
		if (b->is_alive() && !b->is_constructing() && trains_units(b->type)) trainers.push_back(r);
	}
	if (trainers.empty()) return false;
	// Tapping another own building or unit selects it instead.
	if (hit && hit->playerid == player_index() && !is_resource(hit->type)) return false;
	int tx, ty;
	if (!tile_at(mx, my, tx, ty, true)) return false;
	const bool resource = hit && is_resource(hit->type);
	for (IdPoolRef r : trainers) {
		const Entity *b = e->gv.try_get(r);
		// New villagers start gathering a flagged resource straight away.
		const bool gather = resource && b && (b->type == EntityType::town_center || b->type == EntityType::dock);
		rally[r] = Rally{float(tx), float(ty), gather ? hit->ref : invalid_ref};
	}
	add_marker(float(tx), float(ty), MarkerKind::rally);
	play_sfx(SfxId::hud_click);
	notify(resource ? tr("Đã cắm cờ: lính mới sẽ ra khai thác") : tr("Đã cắm cờ tập kết"), true);
	return true;
}

void UICache::apply_rally() {
	if (bb::match_serial() != rally_ticks) {  // a new or loaded match
		rally.clear();
		known_units.clear();
		known_ready = false;
		markers.clear();
		smooth.clear();
	}
	rally_ticks = bb::match_serial();
	const bool can_order = e->client && e->client->is_running();
	std::vector<IdPoolRef> fresh;
	for (const Entity &ent : e->gv.entities) {
		if (ent.playerid != player_index() || !ent.is_alive() || ent.is_garrisoned() ||
		    is_building(ent.type) || is_resource(ent.type)) continue;
		if (known_units.insert(ent.ref).second && known_ready) fresh.push_back(ent.ref);
	}
	known_ready = true;
	if (smooth_frame % 600 == 0) {
		for (auto it = known_units.begin(); it != known_units.end();)
			it = e->gv.try_get(*it) ? std::next(it) : known_units.erase(it);
		for (auto it = rally.begin(); it != rally.end();) {
			const Entity *b = e->gv.try_get(it->first);
			it = b && b->is_alive() ? std::next(it) : rally.erase(it);
		}
	}
	if (rally.empty() || !can_order) return;
	for (IdPoolRef ref : fresh) {
		const Entity *u = e->gv.try_get(ref);
		if (!u) continue;
		// The trainer is the flagged building the unit appeared next to.
		const Rally *best = nullptr;
		float best_d = 1e9f;
		for (const auto &kv : rally) {
			const Entity *b = e->gv.try_get(kv.first);
			if (!b || !b->is_alive()) continue;
			const float reach = entity_info.at((unsigned)b->type).size * .5f + 3.5f;
			const float d = std::hypot(u->x - b->x, u->y - b->y);
			if (d <= reach && d < best_d) { best_d = d; best = &kv.second; }
		}
		if (!best) continue;
		const Entity *target = best->target != invalid_ref ? e->gv.try_get(best->target) : nullptr;
		if (target && target->is_alive() && is_worker(u->type)) e->client->entity_infer(ref, best->target);
		else e->client->entity_move(ref, best->x, best->y);
	}
}

void UICache::show_rally() {
	const float s = ImGui::GetIO().DisplaySize.y / 600.f;
	const float phase = SDL_GetTicks() * .006f;
	ImDrawList *dl = ImGui::GetBackgroundDrawList();
	for (IdPoolRef r : selected) {
		auto it = rally.find(r);
		const Entity *b = e->gv.try_get(r);
		if (it == rally.end() || !b) continue;
		float x = it->second.x, y = it->second.y;
		if (it->second.target != invalid_ref)
			if (const Entity *t = e->gv.try_get(it->second.target)) { x = t->x; y = t->y; }
		const ImVec2 flag(e->tilepos(x + 1, y, left, top, e->gv.t.h_at(int(x), int(y))));
		const ImVec2 from(e->tilepos(b->x + 1, b->y, left, top, e->gv.t.h_at(int(b->x), int(b->y))));
		dashed(dl, from, flag, IM_COL32(255, 248, 220, 150), 1.6f * s, 6 * s, SDL_GetTicks() * .02f * s);
		// Planting animation: the flag drops in over the first few hundred ms.
		float drop = 0;
		for (const Marker &m : markers)
			if (m.kind == MarkerKind::rally && m.x == it->second.x && m.y == it->second.y)
				drop = std::max(0.f, 1 - (SDL_GetTicks() - m.t) / 220.f) * 26 * s;
		draw_flag(dl, flag, s, hud_player_color(display_color(player_index())), phase, drop);
	}
}

// --- drag to command ---------------------------------------------------------

void UICache::publish_order_sources() {
	bb::clear_order_sources();
	const float pad = 10 * ImGui::GetIO().DisplaySize.y / 600.f;
	for (const VisualEntity &v : entities) {
		if (std::find(selected.begin(), selected.end(), v.ref) == selected.end()) continue;
		const Entity *u = e->gv.try_get(v.ref);
		if (!u || u->playerid != player_index() || !u->is_alive() || is_building(u->type) || is_resource(u->type)) continue;
		bb::order_source(v.x - pad, v.y - pad, v.w + 2 * pad, v.h + 2 * pad);
	}
}

void UICache::show_order_drag() {
	float x0, y0, x1, y1;
	if (!bb::order_drag(x0, y0, x1, y1)) return;
	const float s = ImGui::GetIO().DisplaySize.y / 600.f;
	ImDrawList *dl = ImGui::GetForegroundDrawList();
	// Colour the preview by what a release here would do.
	std::vector<IdPoolRef> hit;
	collect(hit, x1, y1);
	ImU32 col = IM_COL32(140, 255, 160, 255);
	if (!hit.empty())
		if (const Entity *t = e->gv.try_get(hit.front())) {
			if (is_resource(t->type) || t->playerid == Player::gaia) col = IM_COL32(255, 214, 92, 255);
			else if (t->playerid != player_index()) col = IM_COL32(255, 86, 70, 255);
		}
	dashed(dl, ImVec2(x0, y0), ImVec2(x1, y1), with_alpha(col, .9f), 3 * s, 9 * s, SDL_GetTicks() * .05f * s);
	// Arrow head at the fingertip.
	const float dx = x1 - x0, dy = y1 - y0, len = std::max(1.f, std::sqrt(dx * dx + dy * dy));
	const float ux = dx / len, uy = dy / len, hl = 14 * s;
	dl->AddTriangleFilled(ImVec2(x1, y1), ImVec2(x1 - ux * hl - uy * hl * .55f, y1 - uy * hl + ux * hl * .55f),
	                      ImVec2(x1 - ux * hl + uy * hl * .55f, y1 - uy * hl - ux * hl * .55f), col);
	iso_ring(dl, ImVec2(x1, y1 + 4 * s), (18 + 3 * std::sin(SDL_GetTicks() * .012f)) * s, col, 2.4f * s);
}

} // namespace ui

} // namespace aoe
#endif
