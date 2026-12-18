#include "gfx.hpp"
#ifdef BB_IOS
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#endif

#include <climits>
#include <string>

#define STB_RECT_PACK_IMPLEMENTATION
#include "stb_rect_pack.h"

#include <tracy/Tracy.hpp>

namespace aoe {
namespace gfx {

ImageRef::ImageRef(IdPoolRef ref, const SDL_Rect &bnds, SDL_Surface *surf, int hotspot_x, int hotspot_y) : ImageRef(ref, bnds, surf, hotspot_x, hotspot_y, 0.0f, 1.0f, 0.0f, 1.0f) {}

ImageRef::ImageRef(IdPoolRef ref, const SDL_Rect &bnds, SDL_Surface *surf, const std::vector<std::pair<int, int>> &mask, int hotspot_x, int hotspot_y) : ImageRef(ref, bnds, surf, mask, hotspot_x, hotspot_y, 0.0f, 1.0f, 0.0f, 1.0f) {}

ImageRef::ImageRef(IdPoolRef ref, const SDL_Rect &bnds, SDL_Surface *surf, int hotspot_x, int hotspot_y, GLfloat s0, GLfloat t0, GLfloat s1, GLfloat t1)
	: ref(ref), bnds(bnds)
	, hotspot_x(hotspot_x), hotspot_y(hotspot_y), mask(), s0(s0), t0(t0), s1(s1), t1(t1), surf(surf) {}

ImageRef::ImageRef(IdPoolRef ref, const SDL_Rect &bnds, SDL_Surface *surf, const std::vector<std::pair<int, int>> &mask, int hotspot_x, int hotspot_y, GLfloat s0, GLfloat t0, GLfloat s1, GLfloat t1)
	: ref(ref), bnds(bnds)
	, hotspot_x(hotspot_x), hotspot_y(hotspot_y), mask(mask), s0(s0), t0(t0), s1(s1), t1(t1), surf(surf) {}

ImagePacker::ImagePacker(unsigned sheet) : sheet(sheet), images() {}

IdPoolRef ImagePacker::add_img(int hotspot_x, int hotspot_y, SDL_Surface *surf) {
	std::vector<std::pair<int, int>> m;
	return add_img(hotspot_x, hotspot_y, surf, m);
}

IdPoolRef ImagePacker::add_img(int hotspot_x, int hotspot_y, SDL_Surface *surf, const std::vector<std::pair<int,int>> &mask) {
	ZoneScoped;

	assert(surf->w >= 0 && surf->h >= 0);
	unsigned w = surf->w, h = surf->h;

	if (w > UINT16_MAX || h > UINT16_MAX)
		throw std::runtime_error("image too big");

	auto ins = images.emplace(SDL_Rect{ 0, 0, 0, 0 }, surf, mask, hotspot_x, hotspot_y);
	if (!ins.second)
		throw std::runtime_error("cannot add image");

	IdPoolRef id=ins.first->first;
	id.first|=sheet;
	return id;
}

Tileset ImagePacker::collect(int w, int h) {
	ZoneScoped;

	if (w < 1 || h < 1)
		throw std::runtime_error("dimensions must be positive");

	// limit pack size to stbrp limits
	int max_size = std::min(STBRP__MAXVAL, INT_MAX);

	if (w > max_size || h > max_size)
		throw std::runtime_error("target texture too big");

	stbrp_context ctx{ 0 };

	std::vector<IdPoolRef> id_to_ref; // keep track of refs
	std::vector<stbrp_rect> rects;

	rects.reserve(w);

	// add all rects to be packed
	for (auto kv : images) {
		ImageRef &ref = kv.second;
		stbrp_rect rect{ id_to_ref.size(), ref.surf->w, ref.surf->h, 0, 0, 0 };
		rects.push_back(rect);
		id_to_ref.emplace_back(kv.first);
	}
#ifdef BB_IOS
	{
		long long total = 0, big = 0;
		// Thin strips such as the 1024x20 PC menubar (resource icons) cost little area and
		// become unreadable when shrunk, so only wide/tall images with real area qualify.
		auto is_big = [](const stbrp_rect &r) { return (r.w >= 600 || r.h >= 400) && (long long)r.w * r.h >= 60000; };
		for (auto &r : rects) { long long a = (long long)r.w * r.h; total += a; if (is_big(r)) big += a; }
		const long long budget = (long long)(0.7 * (double)w * (double)h);
		if (total > budget && big > 0) {
			double f = std::sqrt(std::max(0.02, (double)(budget - (total - big)) / (double)big));
			f = std::min(1.0, std::max(0.2, f));
			fprintf(stderr, "[ios] atlas sheet %u %dx%d: %lld px > %lld, large images scaled by %.2f\n",
			        sheet, w, h, total, budget, f);
			for (auto &r : rects) if (is_big(r)) {
				r.w = std::max(1, int(r.w * f));
				r.h = std::max(1, int(r.h * f));
			}
		}
	}
#endif

	{
		ZoneScopedN("pack");
		std::vector<stbrp_node> nodes(w);
		auto try_pack = [&] {
			stbrp_init_target(&ctx, w, h, nodes.data(), nodes.size());
			stbrp_setup_heuristic(&ctx, STBRP_HEURISTIC_Skyline_BF_sortHeight);
			stbrp_setup_allow_out_of_mem(&ctx, 0);
			return stbrp_pack_rects(&ctx, rects.data(), rects.size()) != 0;
		};
		bool packed = try_pack();
#ifdef BB_IOS
		if (!packed) {
			// A sheet can fail from rectangle fragmentation even if its total
			// area fits. Retry below the same GPU size/memory ceiling.
			const auto native_rects = rects;
			for (double f : {0.94, 0.87, 0.79, 0.70, 0.60}) {
				rects = native_rects;
				for (auto &r : rects) {
					r.w = r.w ? std::max(1, int(r.w * f)) : 0;
					r.h = r.h ? std::max(1, int(r.h * f)) : 0;
				}
				if ((packed = try_pack())) {
					fprintf(stderr, "[ios] atlas sheet %u packed after scaling by %.2f\n", sheet, f);
					break;
				}
			}
		}
#endif
		if (!packed)
			throw std::runtime_error("cannot fit images in texture (sheet " + std::to_string(sheet) + ")");
	}

	Tileset ts;

	{
		ZoneScopedN("resize");
		w = h = 0;

		// adjust w and h to ensure all images are inclosed in a minimal rectangle
		for (stbrp_rect &r : rects) {
			w = std::max<unsigned>(w, r.x + r.w);
			h = std::max<unsigned>(h, r.y + r.h);
		}
	}

	{
		ZoneScopedN("restore refs");
		// traverse result to restore refs
		for (size_t i = 0; i < rects.size(); ++i) {
			stbrp_rect &r = rects[i];

			// compute texture coordinates
			GLfloat s0 = (GLfloat)r.x / w, t0 = (GLfloat)r.y / h;
			GLfloat s1 = (GLfloat)(r.x + r.w) / w, t1 = (GLfloat)(r.y + r.h) / h;

			const ImageRef &ref = images.at(id_to_ref[i]);
			IdPoolRef key=id_to_ref[i];
			key.first|=sheet;

			#ifdef BB_IOS
			ts.imgs.emplace(key, SDL_Rect{ r.x, r.y, ref.surf->w, ref.surf->h }, nullptr,
#else
			ts.imgs.emplace(key, SDL_Rect{ r.x, r.y, r.w, r.h }, nullptr,
#endif
				 ref.mask, ref.hotspot_x, ref.hotspot_y, s0, t0, s1, t1);
		}
	}

	{
		ZoneScopedN("copy");
		ts.surf.reset(SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32));

		if (!ts.surf) throw std::runtime_error("cannot allocate texture atlas");
		std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> tmp(nullptr, SDL_FreeSurface);
#ifdef BB_IOS
		std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> scaled(nullptr, SDL_FreeSurface);
#endif

		for (const auto &rect : rects) {
			if (!rect.w || !rect.h) continue;
			SDL_Surface *surf = images.at(id_to_ref[rect.id]).surf;
			tmp.reset(SDL_ConvertSurfaceFormat(surf, SDL_PIXELFORMAT_RGBA32, 0));
			if (!tmp)
				throw std::runtime_error("cannot convert image");
			SDL_Surface *pixels = tmp.get();
#ifdef BB_IOS
			if (pixels->w != rect.w || pixels->h != rect.h) {
				scaled.reset(SDL_CreateRGBSurfaceWithFormat(0, rect.w, rect.h, 32, SDL_PIXELFORMAT_RGBA32));
				if (!scaled || SDL_SetSurfaceBlendMode(pixels, SDL_BLENDMODE_NONE) != 0 ||
				    SDL_BlitScaled(pixels, nullptr, scaled.get(), nullptr) != 0)
					throw std::runtime_error("cannot scale image for atlas");
				pixels = scaled.get();
			}
#endif
			uint32_t *pixels1 = (uint32_t*)ts.surf->pixels;
			const uint32_t *pixels0 = (const uint32_t*)pixels->pixels;
			int p1 = ts.surf->pitch >> 2, p0 = pixels->pitch >> 2;
			for (int y = 0; y < pixels->h; ++y)
				memcpy(&pixels1[(rect.y + y) * p1 + rect.x], &pixels0[y * p0], 4 * pixels->w);
		}
		// Store fully transparent texels as black: the sharp-pixel shader divides a bilinear
		// read by its alpha, which then averages only visible texels (no coloured fringe).
		const uint32_t amask = ts.surf->format->Amask;
		uint32_t *all = (uint32_t*)ts.surf->pixels;
		const size_t count = size_t(ts.surf->pitch >> 2) * size_t(h);
		for (size_t i = 0; i < count; ++i)
			if (!(all[i] & amask)) all[i] = 0;
	}

	return ts;
}

}
}
