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

/* Letters the game's text cannot hold (loader 2.90.0).
 *
 * The game keeps its text in Shift JIS, which has no accented Latin letter, and draws it with its
 * own bitmap font, whose glyphs are Shift JIS's. RQ MOD gives each letter Shift JIS lacks a code
 * of Shift JIS's user area (0xF040 on), which the game and its font never use: a fixed table, so a
 * code always means the same letter. The font draws one by composing the player's own glyphs (the
 * letter and its mark, src/font_fnl.c), and the VM reads it as its plain letter (C_REF), so the
 * English game's kerning places it as that letter, as it does for the é its translators drew. */

#ifndef RQ_LETTERS_H
#define RQ_LETTERS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* How a letter is drawn from the game's font. */
enum rq_letter_kind {
	RQL_FALLBACK,     /* from the TrueType font, fitted into `kern`'s width */
	/* `base` with a mark above it (an i or a j loses its dot) */
	RQL_ACUTE, RQL_GRAVE, RQL_CIRC, RQL_TILDE, RQL_DIAER, RQL_RING, RQL_CARON, RQL_MACRON,
	RQL_BREVE, RQL_DOT, RQL_DACUTE, RQL_TCOMMA,
	/* `base` with a mark under it */
	RQL_CEDILLA, RQL_OGONEK, RQL_COMMA,
	/* `base` with a mark beside or through it */
	RQL_APOS, RQL_MIDDOT_AFTER, RQL_BAR, RQL_LSTROKE, RQL_SLASH,
	/* whole */
	RQL_SAME,         /* `base` as it is */
	RQL_DOTLESS,      /* `base` (an i or a j) without its dot */
	RQL_ROT180,       /* `base` turned over (¡ ¿) */
	RQL_SUPER,        /* `base` small and raised (¹ ² ³) */
	RQL_SUPER_BAR,    /* the same with a bar under it (ª º) */
	RQL_GUILL,        /* two of `base` (< or >) small and close (« ») */
	RQL_MIDDOT,       /* the i's dot at the x-height's middle */
	RQL_LIG,          /* `base` and `base2` joined into `kern`'s width */
	RQL_DASH,         /* the hyphen's bar across `kern`'s width */
};

struct rq_letter {
	uint32_t unicode;
	char kern;        /* the ASCII letter the game's code reads it as, and whose width it takes */
	char base;        /* the glyph it is drawn from */
	char base2;       /* RQL_LIG's second glyph */
	uint8_t kind;     /* enum rq_letter_kind */
};

/* The table's entry for a code of the game's text (Shift JIS, lead byte high), or -1. */
int rq_letter_index(uint16_t code);
int rq_letter_count(void);
const struct rq_letter *rq_letter_get(int index);
uint16_t rq_letter_code(int index);

/* The ASCII letter a two-byte character read by the VM (its lead byte low, as string_get_char
 * gives it) stands for, or the character itself. */
static inline int32_t rq_letter_read(int32_t ch)
{
	if (ch > 0xff && (ch & 0xff) >= 0xf0) {
		int i = rq_letter_index((uint16_t)((ch & 0xff) << 8 | ((ch >> 8) & 0xff)));
		if (i >= 0)
			return (unsigned char)rq_letter_get(i)->kern;
	}
	return ch;
}

/* True for a Unicode character of the table that Shift JIS lacks: a TrueType font gives it its own
 * width, as a Latin letter. */
bool rq_letter_proportional(uint32_t unicode);

/* UTF-8 to the game's text and back, as libsys4's utf2sjis and sjis2utf (the same arguments and a
 * malloc'd answer), with the table's letters. Every text RQ MOD's loader passes between Lua and the
 * game goes through these. */
char *rq_utf2sjis(const char *utf, size_t len);
char *rq_sjis2utf(const char *sjis, size_t len);

#endif /* RQ_LETTERS_H */
