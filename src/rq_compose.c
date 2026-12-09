/* Copyright (C) 2026 Rance Quest modding fork
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, see <http://gnu.org/licenses/>.
 */

/* The letters Shift JIS lacks (rq_letters.h), composed from the game's own bitmap font at each of
 * its sizes (loader 2.90.0).
 *
 * Nothing of the font is shipped: each letter is made from the player's own glyphs. The English
 * game's translators drew one accented letter, an é on 0xA5, as the e with an acute over it; its
 * acute (what the é has that the e has not, above the e) is the model of every mark: the grave is
 * it mirrored, and the other marks are the font's own ^, ~, o, -, u, comma and the i's dot, made
 * as tall as it and placed as it is (its gap over the letter, its lean). Over a capital or a tall
 * letter the gap is smaller and the mark is pressed into the room above it. An i or a j loses its
 * dot under a mark. What no mark makes (ß, ð, þ, the fractions, ©) comes from the TrueType font at
 * the bitmap font's x-height. Every letter takes the width of the letter the game's code reads it
 * as (rq_letter.kern), so the game's kerning places it.
 *
 * Costs: a size's measures once (a dozen glyphs looked at), each letter once per size (the font
 * keeps it, as its own glyphs). */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "system4.h"

#include "gfx/font.h"
#include "rq_compose.h"
#include "rq_letters.h"

/* The TrueType font for what no mark makes (src/text.c) and its raster (src/font_freetype.c). */
struct font *gfx_font_fallback(void);
uint8_t *ft_font_raster(struct font *font, uint32_t code, unsigned px, int *w, int *h, int *left,
		int *top, float *advance);

/* -- bitmaps -- */

static struct rq_bm bm_new(int w, int h)
{
	struct rq_bm b = { w > 0 ? w : 1, h > 0 ? h : 1, NULL };
	b.p = xcalloc((size_t)b.w * b.h, 1);
	return b;
}

static void bm_free(struct rq_bm *b)
{
	free(b->p);
	b->p = NULL;
}

static struct rq_bm bm_copy(const struct rq_bm *s)
{
	struct rq_bm b = bm_new(s->w, s->h);
	memcpy(b.p, s->p, (size_t)s->w * s->h);
	return b;
}

/* The inked box, x1 and y1 past the ink; false when nothing is inked. */
static bool bm_ink(const struct rq_bm *b, int box[4])
{
	int x0 = b->w, y0 = b->h, x1 = -1, y1 = -1;
	for (int y = 0; y < b->h; y++)
		for (int x = 0; x < b->w; x++)
			if (b->p[y * b->w + x] >= 128) {
				if (x < x0) x0 = x;
				if (x > x1) x1 = x;
				if (y < y0) y0 = y;
				if (y > y1) y1 = y;
			}
	if (x1 < 0)
		return false;
	box[0] = x0, box[1] = y0, box[2] = x1 + 1, box[3] = y1 + 1;
	return true;
}

static struct rq_bm bm_crop(const struct rq_bm *s, const int box[4])
{
	struct rq_bm b = bm_new(box[2] - box[0], box[3] - box[1]);
	for (int y = 0; y < b.h; y++)
		memcpy(b.p + y * b.w, s->p + (box[1] + y) * s->w + box[0], b.w);
	return b;
}

/* The inked part of a glyph, or a pixel when it has none. */
static struct rq_bm bm_inked(const struct rq_bm *s)
{
	int box[4];
	if (!bm_ink(s, box))
		return bm_new(1, 1);
	return bm_crop(s, box);
}

/* Scaled by the share of each new pixel's area that is inked, kept 0 or 255. */
static struct rq_bm bm_scale_to(const struct rq_bm *s, int w, int h)
{
	if (w < 1) w = 1;
	if (h < 1) h = 1;
	struct rq_bm b = bm_new(w, h);
	for (int y = 0; y < h; y++) {
		double sy0 = (double)y * s->h / h, sy1 = (double)(y + 1) * s->h / h;
		for (int x = 0; x < w; x++) {
			double sx0 = (double)x * s->w / w, sx1 = (double)(x + 1) * s->w / w;
			double tot = 0, area = 0;
			for (int yy = (int)sy0; yy < s->h && yy < sy1; yy++) {
				double fy = fmin(sy1, yy + 1) - fmax(sy0, yy);
				for (int xx = (int)sx0; xx < s->w && xx < sx1; xx++) {
					double f = fy * (fmin(sx1, xx + 1) - fmax(sx0, xx));
					tot += f * s->p[yy * s->w + xx];
					area += f;
				}
			}
			b.p[y * w + x] = area > 0 && tot / area >= 128 ? 255 : 0;
		}
	}
	return b;
}

static struct rq_bm bm_scale(const struct rq_bm *s, double k)
{
	return bm_scale_to(s, (int)lround(s->w * k), (int)lround(s->h * k));
}

static struct rq_bm bm_turned(const struct rq_bm *s, bool across, bool down)
{
	struct rq_bm b = bm_new(s->w, s->h);
	for (int y = 0; y < s->h; y++)
		for (int x = 0; x < s->w; x++)
			b.p[y * s->w + x] = s->p[(down ? s->h - 1 - y : y) * s->w + (across ? s->w - 1 - x : x)];
	return b;
}

/* Two copies side by side, gap apart. */
static struct rq_bm bm_twice(const struct rq_bm *s, int gap)
{
	struct rq_bm b = bm_new(s->w * 2 + gap, s->h);
	for (int y = 0; y < s->h; y++) {
		memcpy(b.p + y * b.w, s->p + y * s->w, s->w);
		memcpy(b.p + y * b.w + s->w + gap, s->p + y * s->w, s->w);
	}
	return b;
}

/* A bar from the bottom left to the top right of a box w by h, thick pixels across: Ł's and ł's
 * stroke. */
static struct rq_bm bm_stroke(int w, int h, double thick)
{
	struct rq_bm b = bm_new(w, h);
	double dx = w, dy = -h, len = sqrt(dx * dx + dy * dy);
	for (int y = 0; y < b.h; y++)
		for (int x = 0; x < b.w; x++) {
			/* the distance from the pixel's middle to the line through (0, h) and (w, 0) */
			double px = x + 0.5, py = y + 0.5 - h;
			double d = fabs(px * dy - py * dx) / len;
			if (d <= thick / 2)
				b.p[y * b.w + x] = 255;
		}
	return b;
}

/* -- a size's measures and marks -- */

enum { M_ACUTE, M_GRAVE, M_CIRC, M_TILDE, M_DIAER, M_RING, M_CARON, M_MACRON, M_BREVE, M_DOT,
       M_DACUTE, M_TCOMMA, M_CEDILLA, M_OGONEK, M_COMMA, M_APOS, M_SLASH, NR_MARKS };

struct rq_measure {
	int height;
	int x_top, base, cap_top;
	int acute_gap;      /* rows between the é's acute and its e */
	double lean;        /* the acute's middle right of the e's middle */
	int bar_t, bar_y;   /* the hyphen's thickness and top */
	struct rq_bm mark[NR_MARKS];
	unsigned fallback_px;
};

static bool glyph(rq_glyph_fn get, void *ctx, uint16_t code, struct rq_bm *b, int *adv)
{
	int a = 0;
	if (!get(ctx, code, b, &a))
		return false;
	if (adv)
		*adv = a;
	return true;
}

static struct rq_bm inked_of(rq_glyph_fn get, void *ctx, uint16_t code, int box[4])
{
	struct rq_bm g;
	if (!glyph(get, ctx, code, &g, NULL) || !bm_ink(&g, box)) {
		box[0] = box[1] = 0, box[2] = box[3] = 1;
		return bm_new(1, 1);
	}
	return bm_crop(&g, box);
}

static struct rq_measure *measure(int height, rq_glyph_fn get, void *ctx)
{
	struct rq_measure *m = xcalloc(1, sizeof *m);
	m->height = height;
	int box[4];
	struct rq_bm t = inked_of(get, ctx, 'x', box);
	m->x_top = box[1], m->base = box[3];
	bm_free(&t);
	t = inked_of(get, ctx, 'H', box);
	m->cap_top = box[1];
	bm_free(&t);
	t = inked_of(get, ctx, '-', box);
	m->bar_t = box[3] - box[1], m->bar_y = box[1];
	struct rq_bm hyphen = t;

	/* the acute: what the é (0xA5) has above its e */
	struct rq_bm e, ea;
	int ebox[4], abox[4];
	bool have = glyph(get, ctx, 'e', &e, NULL) && glyph(get, ctx, 0xa5, &ea, NULL)
		&& e.w == ea.w && e.h == ea.h && bm_ink(&e, ebox);
	if (have) {
		struct rq_bm acute = bm_new(ea.w, ea.h);
		for (int y = 0; y < ebox[1]; y++)
			for (int x = 0; x < ea.w; x++)
				if (ea.p[y * ea.w + x] >= 128 && e.p[y * e.w + x] < 128)
					acute.p[y * ea.w + x] = 255;
		have = bm_ink(&acute, abox);
		if (have) {
			m->mark[M_ACUTE] = bm_crop(&acute, abox);
			m->acute_gap = ebox[1] - abox[3];
			m->lean = (abox[0] + abox[2]) / 2.0 - (ebox[0] + ebox[2]) / 2.0;
		}
		bm_free(&acute);
	}
	if (!have) {
		/* Shift JIS's own acute (´), at the x-height's half */
		struct rq_bm a = inked_of(get, ctx, 0x814c, box);
		m->mark[M_ACUTE] = bm_scale(&a, (m->base - m->x_top) * 0.42 / a.h);
		bm_free(&a);
		m->acute_gap = m->height / 24 + 1;
		m->lean = 0;
	}
	struct rq_bm *ac = &m->mark[M_ACUTE];
	int ah = ac->h, aw = ac->w;
	if (m->acute_gap < 1)
		m->acute_gap = 1;

	m->mark[M_GRAVE] = bm_turned(ac, true, false);
	struct rq_bm s = inked_of(get, ctx, '^', box);
	m->mark[M_CIRC] = bm_scale(&s, ah * 0.95 / s.h);
	bm_free(&s);
	m->mark[M_CARON] = bm_turned(&m->mark[M_CIRC], false, true);
	s = inked_of(get, ctx, '~', box);
	m->mark[M_TILDE] = bm_scale_to(&s, (int)lround(aw * 1.5), (int)lround(ah * 0.6));
	bm_free(&s);

	/* the i's dot: the i above the x-height */
	struct rq_bm ig;
	if (glyph(get, ctx, 'i', &ig, NULL)) {
		struct rq_bm top = bm_copy(&ig);
		for (int y = m->x_top - 1; y < top.h; y++)
			if (y >= 0)
				memset(top.p + y * top.w, 0, top.w);
		m->mark[M_DOT] = bm_inked(&top);
		bm_free(&top);
	} else {
		m->mark[M_DOT] = bm_new(2, 2);
		memset(m->mark[M_DOT].p, 255, 4);
	}
	int dw = m->mark[M_DOT].w;
	m->mark[M_DIAER] = bm_twice(&m->mark[M_DOT], dw * 9 / 10 > 2 ? dw * 9 / 10 : 2);

	s = inked_of(get, ctx, 'o', box);
	m->mark[M_RING] = bm_scale(&s, ah * 0.85 / s.h);
	bm_free(&s);
	m->mark[M_MACRON] = bm_scale_to(&hyphen, (int)lround(aw * 1.4), hyphen.h);
	s = inked_of(get, ctx, 'u', box);
	{
		int half[4] = { 0, s.h / 2, s.w, s.h };
		struct rq_bm lower = bm_crop(&s, half);
		m->mark[M_BREVE] = bm_scale_to(&lower, (int)lround(aw * 1.3), (int)lround(ah * 0.55));
		bm_free(&lower);
	}
	bm_free(&s);
	s = bm_scale(ac, 0.9);
	m->mark[M_DACUTE] = bm_twice(&s, s.w / 4 > 1 ? s.w / 4 : 1);
	bm_free(&s);
	s = inked_of(get, ctx, ',', box);
	{
		int xh = m->base - m->x_top;
		struct rq_bm c = bm_scale(&s, xh * 0.42 / s.h);
		m->mark[M_CEDILLA] = bm_turned(&c, true, false);
		m->mark[M_OGONEK] = c;
		m->mark[M_COMMA] = bm_scale(&s, xh * 0.45 / s.h);
		m->mark[M_TCOMMA] = bm_turned(&m->mark[M_COMMA], true, true);
	}
	bm_free(&s);
	s = inked_of(get, ctx, '\'', box);
	m->mark[M_APOS] = bm_scale(&s, 0.85);
	bm_free(&s);
	m->mark[M_SLASH] = inked_of(get, ctx, '/', box);
	bm_free(&hyphen);
	return m;
}

void rq_compose_free(struct rq_measure *m)
{
	if (!m)
		return;
	for (int i = 0; i < NR_MARKS; i++)
		bm_free(&m->mark[i]);
	free(m);
}

/* -- composing -- */

/* What a letter is drawn from: up to four bitmaps at places relative to the pen. */
struct parts {
	int n;
	struct rq_bm bm[4];
	int x[4], y[4];
};

static void put(struct parts *ps, struct rq_bm bm, int x, int y)
{
	if (ps->n == 4) {
		bm_free(&bm);
		return;
	}
	ps->bm[ps->n] = bm, ps->x[ps->n] = x, ps->y[ps->n] = y;
	ps->n++;
}

/* The parts drawn into one bitmap, the pen at a column a multiple of 12 plus 12 when a part
 * reaches left of it (so every size the font divides it by keeps the pen on a whole column). */
static void flatten(struct parts *ps, int height, int advance, struct rq_composed *out)
{
	int left = 0, right = advance;
	for (int i = 0; i < ps->n; i++) {
		if (ps->x[i] < left) left = ps->x[i];
		if (ps->x[i] + ps->bm[i].w > right) right = ps->x[i] + ps->bm[i].w;
	}
	int over = left < 0 ? (-left + 11) / 12 * 12 + 12 : 0;
	int w = (over + right + 31) / 32 * 32;
	struct rq_bm c = bm_new(w, height);
	for (int i = 0; i < ps->n; i++) {
		struct rq_bm *b = &ps->bm[i];
		for (int y = 0; y < b->h; y++) {
			int ty = ps->y[i] + y;
			if (ty < 0 || ty >= height)
				continue;
			for (int x = 0; x < b->w; x++) {
				int tx = over + ps->x[i] + x;
				uint8_t v = b->p[y * b->w + x];
				if (tx >= 0 && tx < w && v > c.p[ty * w + tx])
					c.p[ty * w + tx] = v;
			}
		}
		bm_free(b);
	}
	out->bm = c;
	out->advance = advance;
	out->overhang = over;
}

static bool is_above(int kind)
{
	return kind >= RQL_ACUTE && kind <= RQL_TCOMMA;
}

/* The column with the most ink: a letter's stem. */
static int stem_of(const struct rq_bm *b, const int box[4])
{
	int best = (box[0] + box[2]) / 2, most = -1;
	for (int x = box[0]; x < box[2]; x++) {
		int n = 0;
		for (int y = box[1]; y < box[3]; y++)
			n += b->p[y * b->w + x] >= 128;
		if (n > most)
			most = n, best = x;
	}
	return best;
}

/* The column past a letter's stem: the stem's run of columns nearly as inked as it. */
static int stem_right(const struct rq_bm *b, const int box[4])
{
	int stem = stem_of(b, box);
	int most = 0;
	for (int y = box[1]; y < box[3]; y++)
		most += b->p[y * b->w + stem] >= 128;
	int x = stem + 1;
	for (; x < box[2]; x++) {
		int n = 0;
		for (int y = box[1]; y < box[3]; y++)
			n += b->p[y * b->w + x] >= 128;
		if (n * 10 < most * 6)
			break;
	}
	return x;
}

static void fallback(struct rq_measure *m, const struct rq_letter *l, int advance, struct parts *ps)
{
	struct font *f = gfx_font_fallback();
	if (!f)
		return;
	if (!m->fallback_px) {
		/* the size whose x-height is the bitmap font's */
		int w, h, left, top;
		float adv;
		uint8_t *x = ft_font_raster(f, 'x', (unsigned)m->height, &w, &h, &left, &top, &adv);
		int xh = m->base - m->x_top;
		m->fallback_px = x && h > 0 ? (unsigned)lround((double)m->height * xh / h) : (unsigned)m->height;
		free(x);
	}
	int w, h, left, top;
	float adv;
	uint8_t *p = ft_font_raster(f, l->unicode, m->fallback_px, &w, &h, &left, &top, &adv);
	if (!p)
		return;
	struct rq_bm b = { w, h, p };
	put(ps, b, (int)lround((advance - adv) / 2) + left, m->base - top);
}

bool rq_compose_letter(int index, int height, rq_glyph_fn get, void *ctx, struct rq_measure **mp,
		struct rq_composed *out)
{
	if (index < 0 || index >= rq_letter_count())
		return false;
	if (!*mp)
		*mp = measure(height, get, ctx);
	struct rq_measure *m = *mp;
	const struct rq_letter *l = rq_letter_get(index);
	int kind = l->kind;

	struct rq_bm kg;
	int advance;
	if (!glyph(get, ctx, (uint8_t)l->kern, &kg, &advance))
		return false;
	struct rq_bm src;
	int base_adv;
	if (!glyph(get, ctx, (uint8_t)l->base, &src, &base_adv))
		return false;

	struct parts ps = { 0 };
	struct rq_bm base = bm_copy(&src);
	bool dotless = kind == RQL_DOTLESS || (is_above(kind) && (l->base == 'i' || l->base == 'j'));
	if (dotless)
		for (int y = 0; y < m->x_top - 1 && y < base.h; y++)
			memset(base.p + y * base.w, 0, base.w);
	int b[4];
	if (!bm_ink(&base, b)) {
		/* a mark alone (¨ ´ ¯ ¸): over or under a space */
		b[0] = 0, b[1] = m->x_top, b[2] = advance, b[3] = m->base;
	}
	double mid = (b[0] + b[2]) / 2.0;
	bool tall = b[1] < m->x_top - (m->x_top - m->cap_top) / 3 - 1;

	if (is_above(kind)) {
		static const int above[] = {
			[RQL_ACUTE] = M_ACUTE, [RQL_GRAVE] = M_GRAVE, [RQL_CIRC] = M_CIRC,
			[RQL_TILDE] = M_TILDE, [RQL_DIAER] = M_DIAER, [RQL_RING] = M_RING,
			[RQL_CARON] = M_CARON, [RQL_MACRON] = M_MACRON, [RQL_BREVE] = M_BREVE,
			[RQL_DOT] = M_DOT, [RQL_DACUTE] = M_DACUTE, [RQL_TCOMMA] = M_TCOMMA,
		};
		struct rq_bm mk = bm_copy(&m->mark[above[kind]]);
		double lean = kind == RQL_ACUTE || kind == RQL_DACUTE ? m->lean : kind == RQL_GRAVE ? -m->lean : 0;
		int gap = m->acute_gap;
		if (tall) {
			gap = (int)lround(m->acute_gap * 0.6);
			if (gap < 1)
				gap = 1;
			int room = b[1] - 1 - gap;
			if (mk.h > room) {
				struct rq_bm low = bm_scale_to(&mk, mk.w, room > 2 ? room : 2);
				bm_free(&mk);
				mk = low;
			}
		}
		int x = (int)lround(mid + lean - mk.w / 2.0);
		put(&ps, base, 0, 0);
		put(&ps, mk, x, b[1] - gap - mk.h);
	} else switch (kind) {
	case RQL_CEDILLA:
	case RQL_OGONEK:
	case RQL_COMMA: {
		struct rq_bm mk = bm_copy(&m->mark[kind == RQL_CEDILLA ? M_CEDILLA : kind == RQL_OGONEK ? M_OGONEK : M_COMMA]);
		int x = kind == RQL_OGONEK ? b[2] - mk.w : (int)lround(mid - mk.w / 2.0);
		int y = kind == RQL_COMMA ? m->base + m->acute_gap : m->base - 1;
		put(&ps, base, 0, 0);
		put(&ps, mk, x, y);
		break;
	}
	case RQL_APOS: {
		/* ď ľ Ľ ť: beside the stem's top (the d's and l's stem is their right side) */
		struct rq_bm mk = bm_copy(&m->mark[M_APOS]);
		int gap = (m->acute_gap + 1) / 2;
		int y = l->base == 't' ? b[1] - gap : b[1];
		put(&ps, base, 0, 0);
		put(&ps, mk, stem_right(&base, b) + gap, y);
		break;
	}
	case RQL_MIDDOT_AFTER: {
		/* Ŀ ŀ: right of the stem, half way up the letter's body */
		struct rq_bm mk = bm_copy(&m->mark[M_DOT]);
		int top = l->base == 'L' ? m->cap_top : m->x_top;
		put(&ps, base, 0, 0);
		put(&ps, mk, stem_right(&base, b) + m->acute_gap, (top + m->base) / 2 - mk.h / 2);
		break;
	}
	case RQL_BAR: {
		int stem = stem_of(&base, b);
		int w = b[2] - b[0];
		double at = l->base == 'H' ? 0.28 : l->base == 'T' ? 0.55 : 0.5;
		int y = l->base >= 'a' && l->base != 't'
			? (b[1] + m->x_top) / 2
			: b[1] + (int)lround((m->base - b[1]) * at) - m->bar_t / 2;
		int bw = l->base == 'H' ? w + 2 : (int)lround(w * 0.6);
		int x = l->base == 'H' ? b[0] - 1 : stem - bw / 2;
		struct rq_bm bar = bm_new(bw, m->bar_t);
		memset(bar.p, 255, (size_t)bar.w * bar.h);
		put(&ps, base, 0, 0);
		put(&ps, bar, x, y);
		break;
	}
	case RQL_LSTROKE: {
		/* across the stem, past it on both sides by most of its width */
		int right = stem_right(&base, b), left = stem_of(&base, b);
		while (left > b[0] && right - left < (b[2] - b[0]) / 2) {
			int n = 0, most = 0;
			for (int y = b[1]; y < b[3]; y++) {
				n += base.p[y * base.w + left - 1] >= 128;
				most += base.p[y * base.w + left] >= 128;
			}
			if (n * 10 < most * 6)
				break;
			left--;
		}
		int sw = right - left;
		int w = (int)lround(sw * 2.6) > sw + 4 ? (int)lround(sw * 2.6) : sw + 4;
		int h = (int)lround(w * 0.8);
		int top = tall ? b[1] : m->x_top;
		struct rq_bm mk = bm_stroke(w, h, m->bar_t);
		put(&ps, base, 0, 0);
		put(&ps, mk, (left + right) / 2 - w / 2, (top + m->base) / 2 - h / 2 + m->bar_t / 2);
		break;
	}
	case RQL_SLASH: {
		struct rq_bm mk = bm_scale(&m->mark[M_SLASH], (b[3] - b[1]) * 1.15 / m->mark[M_SLASH].h);
		put(&ps, base, 0, 0);
		put(&ps, mk, (int)lround(mid - mk.w / 2.0), (b[1] + b[3]) / 2 - mk.h / 2);
		break;
	}
	case RQL_SAME:
	case RQL_DOTLESS:
		put(&ps, base, 0, 0);
		break;
	case RQL_ROT180: {
		struct rq_bm ink = bm_crop(&base, b);
		bm_free(&base);
		struct rq_bm t = bm_turned(&ink, true, true);
		bm_free(&ink);
		put(&ps, t, base_adv - b[2], m->x_top);
		break;
	}
	case RQL_SUPER:
	case RQL_SUPER_BAR: {
		struct rq_bm ink = bm_crop(&base, b);
		bm_free(&base);
		struct rq_bm s = bm_scale(&ink, 0.62);
		bm_free(&ink);
		int x = (int)lround((advance - s.w) / 2.0), y = m->cap_top;
		if (kind == RQL_SUPER_BAR) {
			struct rq_bm bar = bm_new(s.w, m->bar_t > 1 ? m->bar_t * 3 / 4 : 1);
			memset(bar.p, 255, (size_t)bar.w * bar.h);
			put(&ps, bar, x, y + s.h + m->acute_gap);
		}
		put(&ps, s, x, y);
		break;
	}
	case RQL_GUILL: {
		struct rq_bm ink = bm_crop(&base, b);
		bm_free(&base);
		struct rq_bm s = bm_scale(&ink, (m->base - m->x_top) * 0.75 / ink.h);
		bm_free(&ink);
		int step = (int)lround(s.w * 0.55);
		int x = (int)lround((advance - (s.w + step)) / 2.0);
		int y = (m->x_top + m->base) / 2 - s.h / 2;
		put(&ps, bm_copy(&s), x, y);
		put(&ps, s, x + step, y);
		break;
	}
	case RQL_MIDDOT: {
		bm_free(&base);
		struct rq_bm mk = bm_copy(&m->mark[M_DOT]);
		put(&ps, mk, (int)lround((advance - mk.w) / 2.0), (m->x_top + m->base) / 2 - mk.h / 2);
		break;
	}
	case RQL_LIG: {
		struct rq_bm second;
		int adv2;
		if (!glyph(get, ctx, (uint8_t)l->base2, &second, &adv2)) {
			put(&ps, base, 0, 0);
			break;
		}
		int overlap = base_adv + adv2 - advance;
		if (overlap < 0)
			overlap = 0;
		put(&ps, base, 0, 0);
		put(&ps, bm_copy(&second), base_adv - overlap, 0);
		break;
	}
	case RQL_DASH: {
		bm_free(&base);
		struct rq_bm bar = bm_new(advance > 2 ? advance - 2 : 1, m->bar_t);
		memset(bar.p, 255, (size_t)bar.w * bar.h);
		put(&ps, bar, 1, m->bar_y);
		break;
	}
	case RQL_FALLBACK:
	default: {
		struct parts fb = { 0 };
		fallback(m, l, advance, &fb);
		if (fb.n) {
			bm_free(&base);
			ps = fb;
		} else {
			put(&ps, base, 0, 0);
		}
		break;
	}
	}
	flatten(&ps, height, advance, out);
	return true;
}
