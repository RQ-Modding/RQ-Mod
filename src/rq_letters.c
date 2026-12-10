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

/* Letters the game's text cannot hold (loader 2.90.0): the table and the conversions. See
 * include/rq_letters.h.
 *
 * The table is Latin-1 (U+00A0 to U+00FF) and Latin Extended-A (U+0100 to U+017F) in Unicode
 * order, then the dashes; an entry's place is its code, so a new entry only ever goes at the end.
 * Some of them are in Shift JIS already (§ ¨ ° ± ´ ¶ × ÷ and others): those keep Shift JIS's code,
 * as before, and their entry is never used.
 *
 * Costs: the table's 226 entries; the first conversion of a character outside ASCII looks once
 * through libsys4's Shift JIS table for the entries Shift JIS has (9,500 values). */

#include <stdlib.h>
#include <string.h>

#include "system4.h"
#include "system4/utfsjis.h"

#include "rq_letters.h"

/* libsys4's Shift JIS table (src/utfsjis.c): a row per lead byte from 0x80, 192 trail bytes from
 * 0x40. */
extern unsigned short *s2u[];

#define L(u, kern, base, kind) { u, kern, base, 0, RQL_##kind }
#define LIG(u, kern, a, b) { u, kern, a, b, RQL_LIG }

static const struct rq_letter letters[] = {
	L(0x00A0, ' ', ' ', SAME),           /* no-break space */
	L(0x00A1, '!', '!', ROT180),         /* ¡ */
	L(0x00A2, 'c', 'c', FALLBACK),       /* ¢ */
	L(0x00A3, 'L', 'L', FALLBACK),       /* £ */
	L(0x00A4, 'o', 'o', FALLBACK),       /* ¤ */
	L(0x00A5, 'Y', 'Y', FALLBACK),       /* ¥ */
	L(0x00A6, '|', '|', FALLBACK),       /* ¦ */
	L(0x00A7, 's', 's', FALLBACK),       /* § */
	L(0x00A8, ' ', ' ', DIAER),          /* ¨ */
	L(0x00A9, 'O', 'O', FALLBACK),       /* © */
	L(0x00AA, 'a', 'a', SUPER_BAR),      /* ª */
	L(0x00AB, '<', '<', GUILL),          /* « */
	L(0x00AC, '-', '-', FALLBACK),       /* ¬ */
	L(0x00AD, '-', '-', SAME),           /* soft hyphen */
	L(0x00AE, 'O', 'O', FALLBACK),       /* ® */
	L(0x00AF, ' ', ' ', MACRON),         /* ¯ */
	L(0x00B0, 'o', 'o', FALLBACK),       /* ° */
	L(0x00B1, '+', '+', FALLBACK),       /* ± */
	L(0x00B2, '2', '2', SUPER),          /* ² */
	L(0x00B3, '3', '3', SUPER),          /* ³ */
	L(0x00B4, ' ', ' ', ACUTE),          /* ´ */
	L(0x00B5, 'u', 'u', FALLBACK),       /* µ */
	L(0x00B6, 'P', 'P', FALLBACK),       /* ¶ */
	L(0x00B7, '.', '.', MIDDOT),         /* · */
	L(0x00B8, ' ', ' ', CEDILLA),        /* ¸ */
	L(0x00B9, '1', '1', SUPER),          /* ¹ */
	L(0x00BA, 'o', 'o', SUPER_BAR),      /* º */
	L(0x00BB, '>', '>', GUILL),          /* » */
	L(0x00BC, 'M', 'M', FALLBACK),       /* ¼ */
	L(0x00BD, 'M', 'M', FALLBACK),       /* ½ */
	L(0x00BE, 'M', 'M', FALLBACK),       /* ¾ */
	L(0x00BF, '?', '?', ROT180),         /* ¿ */
	L(0x00C0, 'A', 'A', GRAVE), L(0x00C1, 'A', 'A', ACUTE), L(0x00C2, 'A', 'A', CIRC),
	L(0x00C3, 'A', 'A', TILDE), L(0x00C4, 'A', 'A', DIAER), L(0x00C5, 'A', 'A', RING),
	LIG(0x00C6, 'W', 'A', 'E'),                                     /* Æ */
	L(0x00C7, 'C', 'C', CEDILLA),
	L(0x00C8, 'E', 'E', GRAVE), L(0x00C9, 'E', 'E', ACUTE), L(0x00CA, 'E', 'E', CIRC),
	L(0x00CB, 'E', 'E', DIAER),
	L(0x00CC, 'I', 'I', GRAVE), L(0x00CD, 'I', 'I', ACUTE), L(0x00CE, 'I', 'I', CIRC),
	L(0x00CF, 'I', 'I', DIAER),
	L(0x00D0, 'D', 'D', BAR),            /* Ð */
	L(0x00D1, 'N', 'N', TILDE),
	L(0x00D2, 'O', 'O', GRAVE), L(0x00D3, 'O', 'O', ACUTE), L(0x00D4, 'O', 'O', CIRC),
	L(0x00D5, 'O', 'O', TILDE), L(0x00D6, 'O', 'O', DIAER),
	L(0x00D7, 'x', 'x', FALLBACK),       /* × */
	L(0x00D8, 'O', 'O', SLASH),          /* Ø */
	L(0x00D9, 'U', 'U', GRAVE), L(0x00DA, 'U', 'U', ACUTE), L(0x00DB, 'U', 'U', CIRC),
	L(0x00DC, 'U', 'U', DIAER),
	L(0x00DD, 'Y', 'Y', ACUTE),
	L(0x00DE, 'P', 'P', FALLBACK),       /* Þ */
	L(0x00DF, 'B', 'B', FALLBACK),       /* ß */
	L(0x00E0, 'a', 'a', GRAVE), L(0x00E1, 'a', 'a', ACUTE), L(0x00E2, 'a', 'a', CIRC),
	L(0x00E3, 'a', 'a', TILDE), L(0x00E4, 'a', 'a', DIAER), L(0x00E5, 'a', 'a', RING),
	LIG(0x00E6, 'm', 'a', 'e'),                                     /* æ */
	L(0x00E7, 'c', 'c', CEDILLA),
	L(0x00E8, 'e', 'e', GRAVE), L(0x00E9, 'e', 'e', ACUTE), L(0x00EA, 'e', 'e', CIRC),
	L(0x00EB, 'e', 'e', DIAER),
	L(0x00EC, 'i', 'i', GRAVE), L(0x00ED, 'i', 'i', ACUTE), L(0x00EE, 'i', 'i', CIRC),
	L(0x00EF, 'i', 'i', DIAER),
	L(0x00F0, 'o', 'o', FALLBACK),       /* ð */
	L(0x00F1, 'n', 'n', TILDE),
	L(0x00F2, 'o', 'o', GRAVE), L(0x00F3, 'o', 'o', ACUTE), L(0x00F4, 'o', 'o', CIRC),
	L(0x00F5, 'o', 'o', TILDE), L(0x00F6, 'o', 'o', DIAER),
	L(0x00F7, '+', '+', FALLBACK),       /* ÷ */
	L(0x00F8, 'o', 'o', SLASH),          /* ø */
	L(0x00F9, 'u', 'u', GRAVE), L(0x00FA, 'u', 'u', ACUTE), L(0x00FB, 'u', 'u', CIRC),
	L(0x00FC, 'u', 'u', DIAER),
	L(0x00FD, 'y', 'y', ACUTE),
	L(0x00FE, 'p', 'p', FALLBACK),       /* þ */
	L(0x00FF, 'y', 'y', DIAER),
	/* Latin Extended-A */
	L(0x0100, 'A', 'A', MACRON), L(0x0101, 'a', 'a', MACRON),
	L(0x0102, 'A', 'A', BREVE), L(0x0103, 'a', 'a', BREVE),
	L(0x0104, 'A', 'A', OGONEK), L(0x0105, 'a', 'a', OGONEK),
	L(0x0106, 'C', 'C', ACUTE), L(0x0107, 'c', 'c', ACUTE),
	L(0x0108, 'C', 'C', CIRC), L(0x0109, 'c', 'c', CIRC),
	L(0x010A, 'C', 'C', DOT), L(0x010B, 'c', 'c', DOT),
	L(0x010C, 'C', 'C', CARON), L(0x010D, 'c', 'c', CARON),
	L(0x010E, 'D', 'D', CARON), L(0x010F, 'd', 'd', APOS),
	L(0x0110, 'D', 'D', BAR), L(0x0111, 'd', 'd', BAR),
	L(0x0112, 'E', 'E', MACRON), L(0x0113, 'e', 'e', MACRON),
	L(0x0114, 'E', 'E', BREVE), L(0x0115, 'e', 'e', BREVE),
	L(0x0116, 'E', 'E', DOT), L(0x0117, 'e', 'e', DOT),
	L(0x0118, 'E', 'E', OGONEK), L(0x0119, 'e', 'e', OGONEK),
	L(0x011A, 'E', 'E', CARON), L(0x011B, 'e', 'e', CARON),
	L(0x011C, 'G', 'G', CIRC), L(0x011D, 'g', 'g', CIRC),
	L(0x011E, 'G', 'G', BREVE), L(0x011F, 'g', 'g', BREVE),
	L(0x0120, 'G', 'G', DOT), L(0x0121, 'g', 'g', DOT),
	L(0x0122, 'G', 'G', COMMA), L(0x0123, 'g', 'g', TCOMMA),
	L(0x0124, 'H', 'H', CIRC), L(0x0125, 'h', 'h', CIRC),
	L(0x0126, 'H', 'H', BAR), L(0x0127, 'h', 'h', BAR),
	L(0x0128, 'I', 'I', TILDE), L(0x0129, 'i', 'i', TILDE),
	L(0x012A, 'I', 'I', MACRON), L(0x012B, 'i', 'i', MACRON),
	L(0x012C, 'I', 'I', BREVE), L(0x012D, 'i', 'i', BREVE),
	L(0x012E, 'I', 'I', OGONEK), L(0x012F, 'i', 'i', OGONEK),
	L(0x0130, 'I', 'I', DOT), L(0x0131, 'i', 'i', DOTLESS),
	LIG(0x0132, 'U', 'I', 'J'), LIG(0x0133, 'u', 'i', 'j'),          /* Ĳ ĳ */
	L(0x0134, 'J', 'J', CIRC), L(0x0135, 'j', 'j', CIRC),
	L(0x0136, 'K', 'K', COMMA), L(0x0137, 'k', 'k', COMMA),
	L(0x0138, 'k', 'k', FALLBACK),       /* ĸ */
	L(0x0139, 'L', 'L', ACUTE), L(0x013A, 'l', 'l', ACUTE),
	L(0x013B, 'L', 'L', COMMA), L(0x013C, 'l', 'l', COMMA),
	L(0x013D, 'L', 'L', APOS), L(0x013E, 'l', 'l', APOS),
	L(0x013F, 'L', 'L', MIDDOT_AFTER), L(0x0140, 'l', 'l', MIDDOT_AFTER),
	L(0x0141, 'L', 'L', LSTROKE), L(0x0142, 'l', 'l', LSTROKE),
	L(0x0143, 'N', 'N', ACUTE), L(0x0144, 'n', 'n', ACUTE),
	L(0x0145, 'N', 'N', COMMA), L(0x0146, 'n', 'n', COMMA),
	L(0x0147, 'N', 'N', CARON), L(0x0148, 'n', 'n', CARON),
	L(0x0149, 'n', 'n', FALLBACK),       /* ŉ */
	L(0x014A, 'N', 'N', FALLBACK),       /* Ŋ */
	L(0x014B, 'n', 'n', FALLBACK),       /* ŋ */
	L(0x014C, 'O', 'O', MACRON), L(0x014D, 'o', 'o', MACRON),
	L(0x014E, 'O', 'O', BREVE), L(0x014F, 'o', 'o', BREVE),
	L(0x0150, 'O', 'O', DACUTE), L(0x0151, 'o', 'o', DACUTE),
	LIG(0x0152, 'W', 'O', 'E'), LIG(0x0153, 'm', 'o', 'e'),          /* Œ œ */
	L(0x0154, 'R', 'R', ACUTE), L(0x0155, 'r', 'r', ACUTE),
	L(0x0156, 'R', 'R', COMMA), L(0x0157, 'r', 'r', COMMA),
	L(0x0158, 'R', 'R', CARON), L(0x0159, 'r', 'r', CARON),
	L(0x015A, 'S', 'S', ACUTE), L(0x015B, 's', 's', ACUTE),
	L(0x015C, 'S', 'S', CIRC), L(0x015D, 's', 's', CIRC),
	L(0x015E, 'S', 'S', CEDILLA), L(0x015F, 's', 's', CEDILLA),
	L(0x0160, 'S', 'S', CARON), L(0x0161, 's', 's', CARON),
	L(0x0162, 'T', 'T', CEDILLA), L(0x0163, 't', 't', CEDILLA),
	L(0x0164, 'T', 'T', CARON), L(0x0165, 't', 't', APOS),
	L(0x0166, 'T', 'T', BAR), L(0x0167, 't', 't', BAR),
	L(0x0168, 'U', 'U', TILDE), L(0x0169, 'u', 'u', TILDE),
	L(0x016A, 'U', 'U', MACRON), L(0x016B, 'u', 'u', MACRON),
	L(0x016C, 'U', 'U', BREVE), L(0x016D, 'u', 'u', BREVE),
	L(0x016E, 'U', 'U', RING), L(0x016F, 'u', 'u', RING),
	L(0x0170, 'U', 'U', DACUTE), L(0x0171, 'u', 'u', DACUTE),
	L(0x0172, 'U', 'U', OGONEK), L(0x0173, 'u', 'u', OGONEK),
	L(0x0174, 'W', 'W', CIRC), L(0x0175, 'w', 'w', CIRC),
	L(0x0176, 'Y', 'Y', CIRC), L(0x0177, 'y', 'y', CIRC),
	L(0x0178, 'Y', 'Y', DIAER),
	L(0x0179, 'Z', 'Z', ACUTE), L(0x017A, 'z', 'z', ACUTE),
	L(0x017B, 'Z', 'Z', DOT), L(0x017C, 'z', 'z', DOT),
	L(0x017D, 'Z', 'Z', CARON), L(0x017E, 'z', 'z', CARON),
	L(0x017F, 'f', 'f', FALLBACK),       /* ſ */
	/* after U+017F: new entries only at the end */
	L(0x2013, 'n', 'n', DASH),           /* – */
	L(0x2014, 'm', 'm', DASH),           /* — */
};

#define NR_LETTERS ((int)(sizeof letters / sizeof letters[0]))
#define LATIN_FIRST 0x00A0
#define LATIN_LAST 0x017F

/* Per entry: Shift JIS has the character, so it keeps Shift JIS's code. */
static uint8_t has_sjis[NR_LETTERS];
static bool scanned;

static int index_of_unicode(uint32_t u)
{
	if (u >= LATIN_FIRST && u <= LATIN_LAST)
		return (int)(u - LATIN_FIRST);
	for (int i = LATIN_LAST - LATIN_FIRST + 1; i < NR_LETTERS; i++)
		if (letters[i].unicode == u)
			return i;
	return -1;
}

static void scan_sjis(void)
{
	if (scanned)
		return;
	scanned = true;
	for (int lead = 0x81; lead <= 0xfc; lead++) {
		/* the half-width katakana are single bytes; the user area is ours */
		if ((lead >= 0xa0 && lead <= 0xdf) || (lead >= 0xf0 && lead <= 0xf9))
			continue;
		const unsigned short *row = s2u[lead - 0x80];
		for (int trail = 0x40; trail <= 0xfc; trail++) {
			if (trail == 0x7f)
				continue;
			int i = index_of_unicode(row[trail - 0x40]);
			if (i >= 0)
				has_sjis[i] = 1;
		}
	}
}

int rq_letter_index(uint16_t code)
{
	unsigned lead = code >> 8, trail = code & 0xff;
	if (lead < 0xf0 || lead > 0xf9 || trail < 0x40 || trail == 0x7f || trail > 0xfc)
		return -1;
	int i = (int)(lead - 0xf0) * 188 + (int)(trail - 0x40) - (trail > 0x7f ? 1 : 0);
	return i < NR_LETTERS ? i : -1;
}

int rq_letter_count(void)
{
	return NR_LETTERS;
}

const struct rq_letter *rq_letter_get(int index)
{
	return &letters[index];
}

uint16_t rq_letter_code(int index)
{
	unsigned t = (unsigned)index % 188;
	unsigned trail = 0x40 + t + (t >= 0x3f ? 1 : 0);
	return (uint16_t)((0xf0 + index / 188) << 8 | trail);
}

/* The entry the game's text takes for a character, or -1 when Shift JIS has it or the table has
 * not. */
static int letter_for(uint32_t u)
{
	int i = index_of_unicode(u);
	if (i < 0)
		return -1;
	scan_sjis();
	return has_sjis[i] ? -1 : i;
}

bool rq_letter_proportional(uint32_t unicode)
{
	return letter_for(unicode) >= 0;
}

/* One UTF-8 character at s (n bytes left): its code point and length, or -1. */
static int decode_utf8(const unsigned char *s, size_t n, uint32_t *u)
{
	if (s[0] < 0x80) {
		*u = s[0];
		return 1;
	}
	int len = s[0] >= 0xf0 ? 4 : s[0] >= 0xe0 ? 3 : s[0] >= 0xc0 ? 2 : 1;
	if ((size_t)len > n || len == 1)
		return -1;
	uint32_t c = s[0] & (0x7f >> len);
	for (int k = 1; k < len; k++) {
		if ((s[k] & 0xc0) != 0x80)
			return -1;
		c = c << 6 | (s[k] & 0x3f);
	}
	*u = c;
	return len;
}

/* Each code point's Shift JIS code, as libsys4's unicode_to_sjis finds it (the first lead and
 * trail byte in its order whose character it is), built once: libsys4 looks through the whole table
 * for each character, about 20 us, which a language pack of the whole game paid on each of its
 * quotes and dots. 128 KB. */
static uint16_t *u2s;

static void make_u2s(void)
{
	u2s = xcalloc(0x10000, sizeof *u2s);
	for (int b1 = 0x81; b1 <= 0xff; b1++) {
		if (b1 >= 0xa0 && b1 <= 0xdf)
			continue;
		const unsigned short *row = s2u[b1 - 0x80];
		for (int b2 = 0x40; b2 <= 0xff; b2++) {
			unsigned short u = row[b2 - 0x40];
			if (u && !u2s[u])
				u2s[u] = (uint16_t)(b1 << 8 | b2);
		}
	}
}

/* libsys4's utf2sjis on bytes [from, to), appended at *dst, the same bytes with the table above
 * (not for GBK, which goes through libsys4's own). */
static void convert_run(const char *from, const char *to, char **dst)
{
	const uint8_t *src = (const uint8_t*)from, *end = (const uint8_t*)to;
	uint8_t *out = (uint8_t*)*dst;
	while (src < end && *src) {
		if (*src <= 0x7f) {
			*out++ = *src++;
			continue;
		}
		int u;
		if (*src <= 0xdf) {
			if (src + 1 >= end) {
				*out++ = '?';
				break;
			}
			u = (src[0] & 0x1f) << 6 | (src[1] & 0x3f);
			src += 2;
		} else if (*src <= 0xef) {
			if (src + 2 >= end) {
				*out++ = '?';
				break;
			}
			u = (src[0] & 0xf) << 12 | (src[1] & 0x3f) << 6 | (src[2] & 0x3f);
			src += 3;
		} else {
			*out++ = '?';
			do src++; while (src < end && (*src & 0xc0) == 0x80);
			continue;
		}
		if (u > 0xff60 && u <= 0xff9f) {
			*out++ = (uint8_t)(u - 0xff60 + 0xa0);
		} else {
			if (!u2s)
				make_u2s();
			uint16_t c = u2s[u];
			if (c) {
				*out++ = (uint8_t)(c >> 8);
				*out++ = (uint8_t)(c & 0xff);
			} else {
				*out++ = '?';
			}
		}
	}
	*dst = (char*)out;
}

/* True when the text holds a letter of the table that Shift JIS lacks. */
static bool has_letters(const char *utf, size_t n)
{
	const unsigned char *p = (const unsigned char*)utf;
	for (size_t i = 0; i < n; i++) {
		/* U+00A0 to U+017F begin with 0xC2 to 0xC5, the dashes with 0xE2 */
		if (p[i] < 0xc2 || (p[i] > 0xc5 && p[i] != 0xe2))
			continue;
		uint32_t u;
		int l = decode_utf8(p + i, n - i, &u);
		if (l > 0 && letter_for(u) >= 0)
			return true;
	}
	return false;
}

char *rq_utf2sjis(const char *utf, size_t len)
{
	size_t n = strlen(utf);
	if (len && len < n)
		n = len;
	if (use_gbk)
		return utf2sjis(utf, len);
	/* most text holds none: libsys4's conversion's bytes, by the table */
	if (!has_letters(utf, n)) {
		char *out = xmalloc(n + 1), *dst = out;
		convert_run(utf, utf + n, &dst);
		*dst = '\0';
		return out;
	}
	/* a Shift JIS character takes at most as many bytes as its UTF-8 */
	char *out = xmalloc(n + 1), *dst = out;
	const char *run = utf, *p = utf, *end = utf + n;
	while (p < end) {
		unsigned char c = (unsigned char)*p;
		if (c < 0x80) {
			p++;
			continue;
		}
		uint32_t u;
		int l = decode_utf8((const unsigned char*)p, (size_t)(end - p), &u);
		if (l < 0) {
			p++;
			continue;
		}
		int i = u >= LATIN_FIRST ? letter_for(u) : -1;
		if (i >= 0) {
			convert_run(run, p, &dst);
			uint16_t code = rq_letter_code(i);
			*dst++ = (char)(code >> 8);
			*dst++ = (char)(code & 0xff);
			run = p + l;
		}
		p += l;
	}
	convert_run(run, end, &dst);
	*dst = '\0';
	return out;
}

/* True when the text holds a byte of RQ MOD's lead bytes (0xF0 to 0xF9). */
static bool has_ours(const char *sjis)
{
	for (const unsigned char *p = (const unsigned char*)sjis; *p; p++)
		if (*p >= 0xf0 && *p <= 0xf9)
			return true;
	return false;
}

char *rq_sjis2utf(const char *sjis, size_t len)
{
	if (use_gbk || !has_ours(sjis))
		return sjis2utf(sjis, len);
	size_t n = strlen(sjis);
	if (len > n)
		n = len;
	const uint8_t *src = (const uint8_t*)sjis;
	uint8_t *out = xmalloc(n * 3 + 1), *dst = out;
	while (*src) {
		int c;
		int i = (*src >= 0xf0 && *src <= 0xf9 && src[1]) ? rq_letter_index((uint16_t)(src[0] << 8 | src[1])) : -1;
		if (i >= 0) {
			c = (int)letters[i].unicode;
			src += 2;
		} else {
			src = (const uint8_t*)sjis_char2unicode((const char*)src, &c);
		}
		if (c <= 0x7f) {
			*dst++ = (uint8_t)c;
		} else if (c <= 0x7ff) {
			*dst++ = 0xc0 | c >> 6;
			*dst++ = 0x80 | (c & 0x3f);
		} else {
			*dst++ = 0xe0 | c >> 12;
			*dst++ = 0x80 | (c >> 6 & 0x3f);
			*dst++ = 0x80 | (c & 0x3f);
		}
	}
	*dst = '\0';
	return (char*)out;
}
