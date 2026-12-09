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

/* A letter of rq_letters.h composed from a bitmap font's own glyphs at one of its sizes. */

#ifndef RQ_COMPOSE_H
#define RQ_COMPOSE_H

#include <stdbool.h>
#include <stdint.h>

/* 8-bit coverage, rows top first. */
struct rq_bm {
	int w, h;
	uint8_t *p;
};

/* A glyph of the font at this size: its pixels (borrowed: the font keeps them) and advance. */
typedef bool (*rq_glyph_fn)(void *ctx, uint16_t code, struct rq_bm *out, int *advance);

struct rq_composed {
	struct rq_bm bm;   /* owned by the caller; the pen at x = overhang */
	int advance;
	int overhang;      /* columns left of the pen, a multiple of 12 plus 12, or 0 */
};

/* The measures of one size of a font, made at its first letter; free with rq_compose_free. */
struct rq_measure;

bool rq_compose_letter(int index, int height, rq_glyph_fn get, void *ctx, struct rq_measure **m,
		struct rq_composed *out);
void rq_compose_free(struct rq_measure *m);

#endif /* RQ_COMPOSE_H */
