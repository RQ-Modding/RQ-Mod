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

/*
 * rq_layout (rq_layout.h): a room built from a layout of cells, as the game builds its stock rooms.
 * What a skin is, measured on the game's Castle rooms (mapE_news01 and the nine others):
 *
 * - Each face is a quad of its own (four points of its own), with one tile of the tileset's picture:
 *   a picture of 4 by 4 tiles, each taken 1 pixel inside its square. A floor or a top tile lies with
 *   the picture's top to the north; a wall's tile stands with its top at the wall's top and its left
 *   at the wall's left as seen from the floor.
 * - The floor at 0 m on each floor cell. The Castle's carpet is a nine-patch of tiles: a cell takes
 *   its column by whether the carpet goes on to its west and east, its row by north and south.
 * - A wall 4 m high on each edge between a floor cell and a solid one (or the grid's edge).
 * - The top at 4 m over the solid cells of the room's square: the game's 30 by 30 cells in the
 *   middle of the grid (10 to 39), grown to 3 cells past a floor that leaves it. Its points are
 *   black but where they touch a floor cell (the rim).
 * - A skirt round the square, -4 m to 4 m, black, facing out.
 * - The walk mesh: two triangles a floor cell, its points shared, a little over the floor.
 * - The light: the game's rooms have a light map from above (the floor dark at the walls' feet,
 *   lighter 4 m from them, darker still in a corner) and their walls dark at the foot. Here the floor
 *   takes a light map made from the cells (make_light), and the walls, the top and the skirt their
 *   light from their points' colours, with a light map's white border under them: the game's walls'
 *   colours at their feet and tops, as its light map gives them.
 */

#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "system4.h"
#include "system4/cg.h"

#include "rq_glb.h"
#include "rq_layout.h"

#define GRID RQ_GLB_ROOM_CELLS
#define CELL 4.0f
/* The game's rooms' square, which the top and the skirt cover at least, and the cells of top they
 * keep round a floor that goes past it. */
#define SQUARE_LO 10
#define SQUARE_HI 39
#define MARGIN 3
/* The light map: a pixel a quarter metre at most, 512 a side at most, with a white border this wide
 * that the walls, the top and the skirt take their light from. */
#define LIGHT_PIXEL_M 0.25f
#define LIGHT_MAX 512
#define LIGHT_BORDER 2
/* Problems of one kind written out; the rest are counted. */
#define MAX_PER_KIND 3

/* ---- the skins ---- */

struct tile {
	const char *name;
	int col, row;          /* its square in the picture; a nine-patch's top left */
	bool nine;             /* a nine-patch of 3 by 3 squares (the carpet) */
};

struct skin {
	const char *name;
	int kind;              /* the game's map kind (tileset) */
	const char *folder;    /* the stock room whose folder holds its picture, in the game's archive */
	const char *picture;
	const char *material;  /* the game's material's name */
	int pic_w, pic_h, tile_px, inset_px;
	float height;          /* the walls' and the top's */
	float walk_y;          /* the walk mesh's height over the floor */
	const struct tile *floors;   /* the first is the default floor, '.' */
	int nfloors;
	int wall[2], top[2];   /* their squares */
	uint8_t light_wall[3]; /* the floor's light map at a wall's foot */
	uint8_t light_open[3]; /* and 4 m from every wall */
	uint8_t wall_foot[3], wall_top[3];   /* the walls' light at their feet and tops */
	uint8_t rim[3];        /* the top's light where it touches the floor */
	float corner;          /* how much a second wall darkens the floor (a corner, a corridor) */
};

static const struct tile CASTLE_FLOORS[] = {
	{ "stone", 0, 3, false },
	{ "slabs", 1, 3, false },
	{ "bricks", 2, 3, false },
	{ "inlay", 3, 1, false },
	{ "carpet", 0, 0, true },
};

static const struct skin SKINS[] = {
	{
		.name = "castle", .kind = 5,
		.folder = "Data\\PolyData\\Map\\mapE_news01", .picture = "mapE_base.png", .material = "baseA",
		.pic_w = 512, .pic_h = 512, .tile_px = 128, .inset_px = 1,
		.height = 4.0f, .walk_y = 0.0557f,
		.floors = CASTLE_FLOORS, .nfloors = sizeof CASTLE_FLOORS / sizeof CASTLE_FLOORS[0],
		.wall = { 3, 0 }, .top = { 3, 2 },
		.light_wall = { 164, 139, 99 }, .light_open = { 240, 232, 218 },
		.wall_foot = { 159, 134, 93 }, .wall_top = { 227, 217, 199 }, .rim = { 225, 214, 196 },
		.corner = 0.4f,
	},
};
#define NSKINS ((int)(sizeof SKINS / sizeof SKINS[0]))

const char *rq_layout_skin_name(int i)
{
	return i >= 0 && i < NSKINS ? SKINS[i].name : NULL;
}

/* ---- the layout ---- */

/* a cell's byte: 0 solid, else its character in the cells (its floor tile by tile_of) */
#define SOLID 0

struct light_map {
	float x0, n1;          /* the picture's west edge (m east) and north edge (m north) */
	float side;            /* its side in metres */
	int px;                /* in pixels */
};

struct rq_layout {
	const struct skin *skin;
	uint8_t cells[GRID * GRID];   /* x + GRID * z */
	int8_t tile_of[128];          /* a cell's character -> its floor tile's place in the skin's list */
	int x0, z0, x1, z1;           /* the room's square */
	struct light_map light;
	struct rq_glb_marks marks;
	uint8_t *glb;
	size_t glb_size;
	struct rq_layout_info info;
};

static bool is_floor(const struct rq_layout *l, int x, int z)
{
	return x >= 0 && x < GRID && z >= 0 && z < GRID && l->cells[x + GRID * z] != SOLID;
}

/* ---- the report ---- */

struct kind {
	const char *what;
	bool error;
	int n;
};

struct ctx {
	struct rq_glb_report *report;
	struct kind *kinds;
	int nkinds;
	int nerrors;
};

static void problem(struct ctx *c, bool error, const char *what, const char *fmt, ...)
{
	if (error)
		c->nerrors++;
	struct kind *k = NULL;
	for (int i = 0; i < c->nkinds; i++) {
		if (!strcmp(c->kinds[i].what, what) && c->kinds[i].error == error)
			k = &c->kinds[i];
	}
	if (!k) {
		c->kinds = xrealloc(c->kinds, (c->nkinds + 1) * sizeof *c->kinds);
		k = &c->kinds[c->nkinds++];
		k->what = what;
		k->error = error;
		k->n = 0;
	}
	if (++k->n > MAX_PER_KIND || !c->report)
		return;
	char text[600];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(text, sizeof text, fmt, ap);
	va_end(ap);
	struct rq_glb_report *r = c->report;
	r->problems = xrealloc(r->problems, (r->nproblems + 1) * sizeof *r->problems);
	r->problems[r->nproblems].error = error;
	r->problems[r->nproblems].text = xstrdup(text);
	r->problems[r->nproblems].what = what;
	r->nproblems++;
	if (error)
		r->nerrors++;
}

static void report_rest(struct ctx *c)
{
	for (int i = 0; c->report && i < c->nkinds; i++) {
		struct kind *k = &c->kinds[i];
		if (k->n <= MAX_PER_KIND)
			continue;
		char text[300];
		snprintf(text, sizeof text, "...and %d more %s", k->n - MAX_PER_KIND, k->what);
		struct rq_glb_report *r = c->report;
		r->problems = xrealloc(r->problems, (r->nproblems + 1) * sizeof *r->problems);
		r->problems[r->nproblems].error = k->error;
		r->problems[r->nproblems].text = xstrdup(text);
		r->problems[r->nproblems].what = k->what;
		r->nproblems++;
		if (k->error)
			r->nerrors += k->n - MAX_PER_KIND;
	}
	free(c->kinds);
	c->kinds = NULL;
	c->nkinds = 0;
}

/* ---- reading the JSON ---- */

static bool json_int(const cJSON *v, int *out)
{
	if (!cJSON_IsNumber(v))
		return false;
	double d = v->valuedouble;
	if (!(d >= -1e9 && d <= 1e9) || d != floor(d))
		return false;
	*out = (int)d;
	return true;
}

static void skin_list(char *out, size_t n)
{
	out[0] = 0;
	for (int i = 0; i < NSKINS; i++) {
		size_t len = strlen(out);
		snprintf(out + len, n - len, "%s%s", i ? ", " : "", SKINS[i].name);
	}
}

static void tile_list(const struct skin *s, char *out, size_t n)
{
	out[0] = 0;
	for (int i = 0; i < s->nfloors; i++) {
		size_t len = strlen(out);
		snprintf(out + len, n - len, "%s%s", i ? ", " : "", s->floors[i].name);
	}
}

static const char FACINGS[] = "NESW";

/* A cell of the grid at v: [x, z], { "x": x, "z": z }, with facing (may be NULL) also [x, z, "N"]
 * and "facing" ('S' when it gives none). False with an error naming field. */
static bool read_cell(struct ctx *c, const cJSON *v, const char *field, int *x, int *z, char *facing)
{
	const cJSON *jx = NULL, *jz = NULL, *jf = NULL;
	bool shape = true;
	if (cJSON_IsArray(v)) {
		int n = cJSON_GetArraySize(v);
		if (n == 2 || (n == 3 && facing)) {
			jx = cJSON_GetArrayItem(v, 0);
			jz = cJSON_GetArrayItem(v, 1);
			jf = n == 3 ? cJSON_GetArrayItem(v, 2) : NULL;
		} else {
			shape = false;
		}
	} else if (cJSON_IsObject(v)) {
		for (const cJSON *k = v->child; k; k = k->next) {
			if (!strcmp(k->string, "x"))
				jx = k;
			else if (!strcmp(k->string, "z"))
				jz = k;
			else if (facing && !strcmp(k->string, "facing"))
				jf = k;
			else {
				problem(c, true, "markers of another shape", "%s has a key \"%.40s\" a cell does not have (x, z%s)", field,
				        k->string, facing ? ", facing" : "");
				return false;
			}
		}
		shape = jx && jz;
	} else {
		shape = false;
	}
	if (!shape) {
		problem(c, true, "markers of another shape", "%s must be a cell: [x, z]%s or { \"x\": x, \"z\": z%s }", field,
		        facing ? ", [x, z, \"N\"]" : "", facing ? ", \"facing\": \"N\"" : "");
		return false;
	}
	if (!json_int(jx, x) || !json_int(jz, z) || *x < 0 || *x >= GRID || *z < 0 || *z >= GRID) {
		problem(c, true, "markers off the grid", "%s: x and z must be whole numbers from 0 to %d (the grid's cells, x "
		        "west to east, z south to north)", field, GRID - 1);
		return false;
	}
	if (facing) {
		*facing = 'S';
		if (jf) {
			const char *f = cJSON_IsString(jf) ? jf->valuestring : NULL;
			if (!f || !f[0] || f[1] || !strchr(FACINGS, f[0])) {
				problem(c, true, "markers of another shape", "%s: its facing must be \"N\", \"E\", \"S\" or \"W\"", field);
				return false;
			}
			*facing = f[0];
		}
	}
	return true;
}

static void set_mark(struct rq_glb_mark *m, const char *name, int x, int z)
{
	memset(m, 0, sizeof *m);
	snprintf(m->name, sizeof m->name, "%s", name);
	m->x = x;
	m->z = z;
	m->empty = false;
}

/* A list of cells (spots, wide): each read as a marker named "the layout's <key>[i]". */
static int read_cells(struct ctx *c, const cJSON *v, const char *key, struct rq_glb_mark **out)
{
	char field[32];
	*out = NULL;
	if (!v)
		return 0;
	if (!cJSON_IsArray(v)) {
		problem(c, true, "markers of another shape", "%s must be a list of cells: [[x, z], [x, z]]", key);
		return 0;
	}
	int n = cJSON_GetArraySize(v), got = 0;
	*out = xcalloc(n ? n : 1, sizeof **out);
	for (int i = 0; i < n; i++) {
		int x, z;
		snprintf(field, sizeof field, "%s[%d]", key, i + 1);
		if (!read_cell(c, cJSON_GetArrayItem(v, i), field, &x, &z, NULL))
			continue;
		char name[64];
		snprintf(name, sizeof name, "the layout's %s", field);
		set_mark(&(*out)[got++], name, x, z);
	}
	return got;
}

static void read_marks(struct ctx *c, const cJSON *root, struct rq_glb_marks *m)
{
	memset(m, 0, sizeof *m);
	m->facing = 'S';
	const cJSON *v = cJSON_GetObjectItemCaseSensitive(root, "start");
	int x, z;
	if (v && read_cell(c, v, "start", &x, &z, &m->facing)) {
		set_mark(&m->start, "the layout's start", x, z);
		m->has_start = true;
	}
	v = cJSON_GetObjectItemCaseSensitive(root, "exits");
	if (v && !cJSON_IsObject(v)) {
		problem(c, true, "markers of another shape", "exits must be { \"N\": [x, z], \"S\": [x, z], \"E\": [x, z], \"W\": "
		        "[x, z] }, a side for each exit");
	} else if (v) {
		static const char *const SIDES[4] = { "N", "S", "E", "W" };   /* struct rq_glb_marks' order */
		for (const cJSON *k = v->child; k; k = k->next) {
			int s = -1;
			for (int i = 0; i < 4; i++) {
				if (!strcmp(k->string, SIDES[i]))
					s = i;
			}
			if (s < 0) {
				problem(c, true, "markers of another shape", "exits: \"%.40s\" is no side (N, S, E or W)", k->string);
				continue;
			}
			if (m->has_exit[s]) {
				problem(c, true, "markers of another shape", "exits: the side %s is given twice", SIDES[s]);
				continue;
			}
			char field[32], name[64];
			snprintf(field, sizeof field, "exits.%s", SIDES[s]);
			if (!read_cell(c, k, field, &x, &z, NULL))
				continue;
			snprintf(name, sizeof name, "the layout's %s", field);
			set_mark(&m->exits[s], name, x, z);
			m->has_exit[s] = true;
		}
	}
	m->nspots = read_cells(c, cJSON_GetObjectItemCaseSensitive(root, "spots"), "spots", &m->spots);
	m->nwide = read_cells(c, cJSON_GetObjectItemCaseSensitive(root, "wide"), "wide", &m->wide);
}

static const char *const KEYS[] = { "$schema", "skin", "at", "cells", "tiles", "start", "exits", "spots", "wide" };

/* The layout's keys, its skin, its tiles, its cells and their place; false after an error. */
static bool read_layout(struct ctx *c, struct rq_layout *l, const cJSON *root)
{
	for (const cJSON *k = root->child; k; k = k->next) {
		bool known = false;
		for (size_t i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++)
			known |= !strcmp(k->string, KEYS[i]);
		if (!known)
			problem(c, true, "keys a layout does not have", "the layout has a key \"%.40s\" RQ MOD does not know (a "
			        "layout's keys: skin, cells, at, tiles, start, exits, spots, wide)", k->string);
		for (const cJSON *p = root->child; p != k; p = p->next) {
			if (!strcmp(p->string, k->string)) {
				problem(c, true, "keys given twice", "the key \"%.40s\" is given twice", k->string);
				break;
			}
		}
	}

	/* the skin */
	char names[200];
	skin_list(names, sizeof names);
	const cJSON *js = cJSON_GetObjectItemCaseSensitive(root, "skin");
	if (!js) {
		problem(c, true, "layouts with no skin", "the layout has no skin: \"skin\": \"castle\" (RQ MOD's skins: %s)", names);
	} else if (!cJSON_IsString(js)) {
		problem(c, true, "layouts with no skin", "skin must be a text, one of RQ MOD's skins: %s", names);
	} else {
		for (int i = 0; i < NSKINS; i++) {
			if (!strcmp(js->valuestring, SKINS[i].name))
				l->skin = &SKINS[i];
		}
		if (!l->skin)
			problem(c, true, "skins RQ MOD does not have", "skin \"%.40s\" is not one of RQ MOD's skins (%s)",
			        js->valuestring, names);
	}

	/* the tiles: a character a floor tile of the skin; '.' the skin's first unless tiles names it */
	int8_t *tile_of = l->tile_of;
	for (int i = 0; i < 128; i++)
		tile_of[i] = -1;
	tile_of['.'] = 0;
	const cJSON *jt = cJSON_GetObjectItemCaseSensitive(root, "tiles");
	if (jt && !cJSON_IsObject(jt)) {
		problem(c, true, "tiles of another shape", "tiles must be { \"c\": \"carpet\" }: a character of the cells and a "
		        "floor tile of the skin");
	} else if (jt) {
		for (const cJSON *k = jt->child; k; k = k->next) {
			const unsigned char *ch = (const unsigned char *)k->string;
			if (!ch[0] || ch[1] || ch[0] <= ' ' || ch[0] >= 127 || ch[0] == '#') {
				problem(c, true, "tiles of another shape", "tiles: \"%.40s\" must be one character (not a space, not '#', "
				        "which is solid)", k->string);
				continue;
			}
			if (!cJSON_IsString(k)) {
				problem(c, true, "tiles of another shape", "tiles: '%c' must name a floor tile of the skin", ch[0]);
				continue;
			}
			if (!l->skin)
				continue;
			int t = -1;
			for (int i = 0; i < l->skin->nfloors; i++) {
				if (!strcmp(k->valuestring, l->skin->floors[i].name))
					t = i;
			}
			if (t < 0) {
				char tiles[200];
				tile_list(l->skin, tiles, sizeof tiles);
				problem(c, true, "tiles a skin does not have", "tiles: '%c' is \"%.40s\", which is not a floor tile of the %s "
				        "skin (its floor tiles: %s)", ch[0], k->valuestring, l->skin->name, tiles);
				continue;
			}
			tile_of[ch[0]] = (int8_t)t;
		}
	}

	/* the cells: rows from north to south, all of one length */
	const cJSON *jc = cJSON_GetObjectItemCaseSensitive(root, "cells");
	int h = cJSON_IsArray(jc) ? cJSON_GetArraySize(jc) : 0, w = 0;
	if (!h) {
		problem(c, true, "layouts with no cells", "the layout has no cells: \"cells\": [\"##..##\", \"#....#\"], rows "
		        "from north to south, '#' solid and '.' floor");
		return false;
	}
	if (h > GRID) {
		problem(c, true, "layouts larger than the grid", "cells has %d rows: the grid has %d", h, GRID);
		return false;
	}
	for (int r = 0; r < h; r++) {
		const cJSON *row = cJSON_GetArrayItem(jc, r);
		if (!cJSON_IsString(row)) {
			problem(c, true, "rows of another shape", "cells, row %d: a row must be a text of cells", r + 1);
			continue;
		}
		int len = (int)strlen(row->valuestring);
		if (!r) {
			w = len;
			if (!w || w > GRID) {
				problem(c, true, "layouts larger than the grid", "cells, row 1 has %d cells: a row has 1 to %d", w, GRID);
				return false;
			}
		} else if (len != w) {
			problem(c, true, "rows of another length", "cells, row %d has %d cells, row 1 %d: every row has the same "
			        "length ('#' for solid cells)", r + 1, len, w);
		}
	}
	if (c->nerrors)
		return false;

	/* where the rows lie: "at" the first row's first cell, else the middle of the grid */
	int ax = (GRID - w) / 2, az = GRID - 1 - (GRID - h) / 2;
	const cJSON *ja = cJSON_GetObjectItemCaseSensitive(root, "at");
	if (ja && !read_cell(c, ja, "at", &ax, &az, NULL))
		return false;
	if (ax + w > GRID || az - h + 1 < 0) {
		problem(c, true, "layouts off the grid", "the cells (%d by %d) at cell %d,%d go past the grid: their east column "
		        "is x %d and their south row z %d (the grid's cells are 0 to %d)", w, h, ax, az, ax + w - 1, az - h + 1,
		        GRID - 1);
		return false;
	}
	memset(l->cells, SOLID, sizeof l->cells);
	int nfloor = 0;
	for (int r = 0; r < h; r++) {
		const unsigned char *row = (const unsigned char *)cJSON_GetArrayItem(jc, r)->valuestring;
		for (int col = 0; col < w; col++) {
			unsigned ch = row[col];
			int x = ax + col, z = az - r;
			if (ch == '#')
				continue;
			if (ch >= 128 || tile_of[ch] < 0) {
				if (ch >= 128)
					problem(c, true, "cells the layout does not know", "cells, row %d, column %d (cell %d,%d): a character "
					        "outside ASCII is no cell ('#' solid, '.' floor, or a character tiles gives)", r + 1, col + 1, x, z);
				else
					problem(c, true, "cells the layout does not know", "cells, row %d, column %d (cell %d,%d): '%c' is no "
					        "cell ('#' solid, '.' floor, or a character tiles gives)", r + 1, col + 1, x, z, (int)ch);
				continue;
			}
			l->cells[x + GRID * z] = (uint8_t)ch;
			nfloor++;
		}
	}
	if (!c->nerrors && !nfloor)
		problem(c, true, "layouts with no floor", "the layout has no floor cell ('.', or a character tiles gives)");
	return !c->nerrors;
}

/* ---- the geometry ---- */

struct geo {
	float *pos, *nrm, *uv0, *uv1, *col;
	int n, cap;
	uint32_t *idx;
	int ni, icap;
};

static void geo_free(struct geo *g)
{
	free(g->pos);
	free(g->nrm);
	free(g->uv0);
	free(g->uv1);
	free(g->col);
	free(g->idx);
}

static uint32_t geo_point(struct geo *g, const float p[3], const float n[3], const float uv[2], const float luv[2],
                          const float col[4])
{
	if (g->n == g->cap) {
		g->cap = g->cap ? g->cap * 2 : 4096;
		g->pos = xrealloc(g->pos, (size_t)g->cap * 3 * sizeof *g->pos);
		g->nrm = xrealloc(g->nrm, (size_t)g->cap * 3 * sizeof *g->nrm);
		g->uv0 = xrealloc(g->uv0, (size_t)g->cap * 2 * sizeof *g->uv0);
		g->uv1 = xrealloc(g->uv1, (size_t)g->cap * 2 * sizeof *g->uv1);
		g->col = xrealloc(g->col, (size_t)g->cap * 4 * sizeof *g->col);
	}
	memcpy(&g->pos[g->n * 3], p, 3 * sizeof *p);
	memcpy(&g->nrm[g->n * 3], n, 3 * sizeof *n);
	memcpy(&g->uv0[g->n * 2], uv, 2 * sizeof *uv);
	memcpy(&g->uv1[g->n * 2], luv, 2 * sizeof *luv);
	memcpy(&g->col[g->n * 4], col, 4 * sizeof *col);
	return (uint32_t)g->n++;
}

static void geo_tri(struct geo *g, uint32_t a, uint32_t b, uint32_t c)
{
	if (g->ni + 3 > g->icap) {
		g->icap = g->icap ? g->icap * 2 : 8192;
		g->idx = xrealloc(g->idx, (size_t)g->icap * sizeof *g->idx);
	}
	g->idx[g->ni++] = a;
	g->idx[g->ni++] = b;
	g->idx[g->ni++] = c;
}

/* A quad of four points of its own (as the game's rooms), its two triangles facing n. */
static void quad(struct geo *g, float p[4][3], const float n[3], float uv[4][2], float luv[4][2], float col[4][4])
{
	uint32_t at[4];
	for (int k = 0; k < 4; k++)
		at[k] = geo_point(g, p[k], n, uv[k], luv[k], col[k]);
	float e1[3], e2[3];
	for (int k = 0; k < 3; k++) {
		e1[k] = p[1][k] - p[0][k];
		e2[k] = p[2][k] - p[0][k];
	}
	float cr[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
	if (cr[0] * n[0] + cr[1] * n[1] + cr[2] * n[2] >= 0) {
		geo_tri(g, at[0], at[1], at[2]);
		geo_tri(g, at[0], at[2], at[3]);
	} else {
		geo_tri(g, at[0], at[2], at[1]);
		geo_tri(g, at[0], at[3], at[2]);
	}
}

struct rect {
	float u0, v0, w, h;
};

static struct rect tile_rect(const struct skin *s, int col, int row)
{
	struct rect r;
	r.u0 = (float)(col * s->tile_px + s->inset_px) / (float)s->pic_w;
	r.v0 = (float)(row * s->tile_px + s->inset_px) / (float)s->pic_h;
	r.w = (float)(s->tile_px - 2 * s->inset_px) / (float)s->pic_w;
	r.h = (float)(s->tile_px - 2 * s->inset_px) / (float)s->pic_h;
	return r;
}

static float srgb_decode(float c)
{
	return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}

/* A point's colour for the game's multiplier rgb (0 to 255): glTF's colours are linear, and the
 * converter gives the game their sRGB values. */
static void colour(float out[4], const uint8_t rgb[3])
{
	for (int k = 0; k < 3; k++)
		out[k] = srgb_decode(rgb[k] / 255.0f);
	out[3] = 1;
}

static void project(const struct light_map *lm, const float p[3], float out[2])
{
	out[0] = (p[0] - lm->x0) / lm->side;
	out[1] = (lm->n1 + p[2]) / lm->side;   /* p[2] is minus the metres north */
}

/* The light map's white border, where the walls, the top and the skirt take their light. */
static void white_spot(const struct light_map *lm, float out[2])
{
	out[0] = out[1] = 1.0f / (float)lm->px;
}

/* A flat quad over cell x, z at height y: corners south-west, south-east, north-east, north-west. */
static void flat_quad(struct geo *g, const struct rq_layout *l, int x, int z, float y, struct rect r, float col[4][4],
                      bool lit)
{
	float p[4][3] = {
		{ CELL * x, y, -CELL * z }, { CELL * x + CELL, y, -CELL * z },
		{ CELL * x + CELL, y, -CELL * z - CELL }, { CELL * x, y, -CELL * z - CELL },
	};
	float uv[4][2] = { { r.u0, r.v0 + r.h }, { r.u0 + r.w, r.v0 + r.h }, { r.u0 + r.w, r.v0 }, { r.u0, r.v0 } };
	float luv[4][2];
	for (int k = 0; k < 4; k++) {
		if (lit)
			project(&l->light, p[k], luv[k]);
		else
			white_spot(&l->light, luv[k]);
	}
	static const float up[3] = { 0, 1, 0 };
	quad(g, p, up, uv, luv, col);
}

/* An upright quad from y0 to y1 between the ground points left and right (x, z in the file's terms)
 * as seen from its front, facing n: the tile's left at the left, its top at the top. */
static void upright_quad(struct geo *g, const struct rq_layout *l, const float left[2], const float right[2], float y0,
                         float y1, const float n[3], struct rect r, const float bottom[4], const float top[4])
{
	float p[4][3] = {
		{ left[0], y0, left[1] }, { right[0], y0, right[1] }, { right[0], y1, right[1] }, { left[0], y1, left[1] },
	};
	float uv[4][2] = { { r.u0, r.v0 + r.h }, { r.u0 + r.w, r.v0 + r.h }, { r.u0 + r.w, r.v0 }, { r.u0, r.v0 } };
	float luv[4][2], col[4][4];
	for (int k = 0; k < 4; k++) {
		white_spot(&l->light, luv[k]);
		memcpy(col[k], k < 2 ? bottom : top, 4 * sizeof(float));
	}
	quad(g, p, n, uv, luv, col);
}

/* The floor tile of a floor cell, a nine-patch's square by its neighbours of the same character:
 * two patches of one tile side by side are two characters ("c" and "r" both the carpet). */
static struct rect floor_rect(const struct rq_layout *l, int x, int z)
{
	const struct skin *s = l->skin;
	int t = l->tile_of[l->cells[x + GRID * z]];
	const struct tile *tl = &s->floors[t];
	if (!tl->nine)
		return tile_rect(s, tl->col, tl->row);
	uint8_t me = l->cells[x + GRID * z];
	bool w = x > 0 && l->cells[x - 1 + GRID * z] == me;
	bool e = x < GRID - 1 && l->cells[x + 1 + GRID * z] == me;
	bool n = z < GRID - 1 && l->cells[x + GRID * (z + 1)] == me;
	bool so = z > 0 && l->cells[x + GRID * (z - 1)] == me;
	int col = !w && e ? 0 : w && !e ? 2 : 1;
	int row = !n && so ? 0 : n && !so ? 2 : 1;
	return tile_rect(s, tl->col + col, tl->row + row);
}

/* Whether the corner between cells (cx - 1 .. cx, cz - 1 .. cz) touches a floor cell. */
static bool corner_on_floor(const struct rq_layout *l, int cx, int cz)
{
	return is_floor(l, cx - 1, cz - 1) || is_floor(l, cx, cz - 1) || is_floor(l, cx - 1, cz) || is_floor(l, cx, cz);
}

static void build_geometry(struct rq_layout *l, struct geo *g, int *nfloor, int *nwalls, int *ntop, int *nskirt)
{
	const struct skin *s = l->skin;
	float white[4] = { 1, 1, 1, 1 }, black[4] = { 0, 0, 0, 1 }, foot[4], wtop[4], rim[4];
	colour(foot, s->wall_foot);
	colour(wtop, s->wall_top);
	colour(rim, s->rim);
	struct rect wall = tile_rect(s, s->wall[0], s->wall[1]);
	struct rect top = tile_rect(s, s->top[0], s->top[1]);
	const float H = s->height;
	*nfloor = *nwalls = *ntop = *nskirt = 0;

	/* the floor, and a wall on each side toward a solid cell */
	for (int z = 0; z < GRID; z++) {
		for (int x = 0; x < GRID; x++) {
			if (!is_floor(l, x, z))
				continue;
			float col[4][4];
			for (int k = 0; k < 4; k++)
				memcpy(col[k], white, sizeof white);
			flat_quad(g, l, x, z, 0, floor_rect(l, x, z), col, true);
			(*nfloor)++;
			float X0 = CELL * x, X1 = CELL * x + CELL, S = -CELL * z, Nn = -CELL * z - CELL;   /* file's z */
			if (!is_floor(l, x, z + 1)) {   /* north wall, facing south */
				float a[2] = { X0, Nn }, b[2] = { X1, Nn }, n[3] = { 0, 0, 1 };
				upright_quad(g, l, a, b, 0, H, n, wall, foot, wtop);
				(*nwalls)++;
			}
			if (!is_floor(l, x, z - 1)) {   /* south wall, facing north */
				float a[2] = { X1, S }, b[2] = { X0, S }, n[3] = { 0, 0, -1 };
				upright_quad(g, l, a, b, 0, H, n, wall, foot, wtop);
				(*nwalls)++;
			}
			if (!is_floor(l, x + 1, z)) {   /* east wall, facing west */
				float a[2] = { X1, Nn }, b[2] = { X1, S }, n[3] = { -1, 0, 0 };
				upright_quad(g, l, a, b, 0, H, n, wall, foot, wtop);
				(*nwalls)++;
			}
			if (!is_floor(l, x - 1, z)) {   /* west wall, facing east */
				float a[2] = { X0, S }, b[2] = { X0, Nn }, n[3] = { 1, 0, 0 };
				upright_quad(g, l, a, b, 0, H, n, wall, foot, wtop);
				(*nwalls)++;
			}
		}
	}
	/* the top over the square's solid cells, its rim lit */
	for (int z = l->z0; z <= l->z1; z++) {
		for (int x = l->x0; x <= l->x1; x++) {
			if (is_floor(l, x, z))
				continue;
			static const int cx[4] = { 0, 1, 1, 0 }, cz[4] = { 0, 0, 1, 1 };   /* SW, SE, NE, NW */
			float col[4][4];
			for (int k = 0; k < 4; k++)
				memcpy(col[k], corner_on_floor(l, x + cx[k], z + cz[k]) ? rim : black, sizeof col[k]);
			flat_quad(g, l, x, z, H, top, col, false);
			(*ntop)++;
		}
	}
	/* the skirt round the square, facing out */
	float W0 = CELL * l->x0, E1 = CELL * (l->x1 + 1), S0 = -CELL * l->z0, N1 = -CELL * (l->z1 + 1);
	for (int x = l->x0; x <= l->x1; x++) {
		float X0 = CELL * x, X1 = CELL * x + CELL;
		float a[2] = { X1, N1 }, b[2] = { X0, N1 }, n[3] = { 0, 0, -1 };   /* north, facing north */
		upright_quad(g, l, a, b, -H, H, n, wall, black, black);
		float c2[2] = { X0, S0 }, d2[2] = { X1, S0 }, m[3] = { 0, 0, 1 };   /* south, facing south */
		upright_quad(g, l, c2, d2, -H, H, m, wall, black, black);
		*nskirt += 2;
	}
	for (int z = l->z0; z <= l->z1; z++) {
		float Z0 = -CELL * z, Z1 = -CELL * z - CELL;
		float a[2] = { E1, Z0 }, b[2] = { E1, Z1 }, n[3] = { 1, 0, 0 };   /* east, facing east */
		upright_quad(g, l, a, b, -H, H, n, wall, black, black);
		float c2[2] = { W0, Z1 }, d2[2] = { W0, Z0 }, m[3] = { -1, 0, 0 };   /* west, facing west */
		upright_quad(g, l, c2, d2, -H, H, m, wall, black, black);
		*nskirt += 2;
	}
}

/* The walk mesh: two triangles a floor cell, the corners shared. */
static void build_walk(const struct rq_layout *l, float **pos_out, int *np, uint32_t **idx_out, int *ni)
{
	int *at = xmalloc((GRID + 1) * (GRID + 1) * sizeof *at);
	for (int i = 0; i < (GRID + 1) * (GRID + 1); i++)
		at[i] = -1;
	float *pos = xmalloc((size_t)(GRID + 1) * (GRID + 1) * 3 * sizeof *pos);
	uint32_t *idx = xmalloc((size_t)GRID * GRID * 6 * sizeof *idx);
	int n = 0, m = 0;
	for (int z = 0; z < GRID; z++) {
		for (int x = 0; x < GRID; x++) {
			if (!is_floor(l, x, z))
				continue;
			static const int cx[4] = { 0, 1, 1, 0 }, cz[4] = { 0, 0, 1, 1 };   /* SW, SE, NE, NW */
			uint32_t c[4];
			for (int k = 0; k < 4; k++) {
				int i = (x + cx[k]) + (GRID + 1) * (z + cz[k]);
				if (at[i] < 0) {
					at[i] = n;
					pos[n * 3] = CELL * (x + cx[k]);
					pos[n * 3 + 1] = l->skin->walk_y;
					pos[n * 3 + 2] = -CELL * (z + cz[k]);
					n++;
				}
				c[k] = (uint32_t)at[i];
			}
			idx[m++] = c[0];
			idx[m++] = c[1];
			idx[m++] = c[2];
			idx[m++] = c[0];
			idx[m++] = c[2];
			idx[m++] = c[3];
		}
	}
	free(at);
	*pos_out = pos;
	*np = n;
	*idx_out = idx;
	*ni = m;
}

/* ---- the file ---- */

struct bin {
	uint8_t *b;
	size_t n, cap;
};

/* Adds bytes at the next multiple of 4; their offset. */
static size_t bin_add(struct bin *b, const void *data, size_t n)
{
	size_t at = (b->n + 3) & ~(size_t)3;
	if (at + n > b->cap) {
		b->cap = (at + n) * 2 + 1024;
		b->b = xrealloc(b->b, b->cap);
	}
	memset(b->b + b->n, 0, at - b->n);
	memcpy(b->b + at, data, n);
	b->n = at + n;
	return at;
}

static int add_view(cJSON *views, size_t offset, size_t length, int target)
{
	cJSON *v = cJSON_CreateObject();
	cJSON_AddNumberToObject(v, "buffer", 0);
	cJSON_AddNumberToObject(v, "byteOffset", (double)offset);
	cJSON_AddNumberToObject(v, "byteLength", (double)length);
	if (target)
		cJSON_AddNumberToObject(v, "target", target);
	cJSON_AddItemToArray(views, v);
	return cJSON_GetArraySize(views) - 1;
}

static int add_accessor(cJSON *accs, int view, int ctype, int count, const char *type, const float *data, int ncomp,
                        bool bounds)
{
	cJSON *a = cJSON_CreateObject();
	cJSON_AddNumberToObject(a, "bufferView", view);
	cJSON_AddNumberToObject(a, "componentType", ctype);
	cJSON_AddNumberToObject(a, "count", count);
	cJSON_AddStringToObject(a, "type", type);
	if (bounds && count) {
		cJSON *mn = cJSON_AddArrayToObject(a, "min"), *mx = cJSON_AddArrayToObject(a, "max");
		for (int k = 0; k < ncomp; k++) {
			float lo = data[k], hi = data[k];
			for (int i = 1; i < count; i++) {
				float v = data[i * ncomp + k];
				lo = v < lo ? v : lo;
				hi = v > hi ? v : hi;
			}
			cJSON_AddItemToArray(mn, cJSON_CreateNumber(lo));
			cJSON_AddItemToArray(mx, cJSON_CreateNumber(hi));
		}
	}
	cJSON_AddItemToArray(accs, a);
	return cJSON_GetArraySize(accs) - 1;
}

/* Indices as glTF's unsigned shorts when they fit, else unsigned ints: the view's bytes. */
static size_t add_indices(struct bin *b, const uint32_t *idx, int n, int points, int *ctype)
{
	if (points <= 65535) {
		uint16_t *s = xmalloc((size_t)(n ? n : 1) * sizeof *s);
		for (int i = 0; i < n; i++)
			s[i] = (uint16_t)idx[i];
		size_t at = bin_add(b, s, (size_t)n * sizeof *s);
		free(s);
		*ctype = 5123;
		return at;
	}
	*ctype = 5125;
	return bin_add(b, idx, (size_t)n * sizeof *idx);
}

/* A valid PNG of one pixel, the bytes of each picture the file names: a maker draws it
 * (rq_layout_attach), and the converter reads only its header. */
static const uint8_t PLACEHOLDER_PNG[] = {
	0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00,
	0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0x1f, 0x15, 0xc4, 0x89, 0x00, 0x00, 0x00,
	0x0d, 0x49, 0x44, 0x41, 0x54, 0x78, 0xda, 0x63, 0x64, 0x60, 0xf8, 0x5f, 0x0f, 0x00, 0x02, 0x87, 0x01, 0x80,
	0xeb, 0x47, 0xba, 0x92, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
};

#define ATLAS_IMAGE "atlas.png"
#define LIGHT_IMAGE "light.png"

static void put32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
	p[2] = (uint8_t)(v >> 16);
	p[3] = (uint8_t)(v >> 24);
}

/* The room as a .glb: the drawn mesh "base" with the skin's material, the walk mesh "collision",
 * as Rance Browser's export writes a game room. */
static void write_glb(struct rq_layout *l, const struct geo *g, const float *wpos, int nwp, const uint32_t *widx, int nwi)
{
	struct bin b = { 0 };
	cJSON *root = cJSON_CreateObject();
	cJSON *asset = cJSON_AddObjectToObject(root, "asset");
	cJSON_AddStringToObject(asset, "version", "2.0");
	cJSON_AddStringToObject(asset, "generator", "RQ MOD's room builder (a layout of cells)");
	cJSON *used = cJSON_AddArrayToObject(root, "extensionsUsed");
	cJSON_AddItemToArray(used, cJSON_CreateString("KHR_materials_unlit"));
	cJSON *views = cJSON_AddArrayToObject(root, "bufferViews");
	cJSON *accs = cJSON_AddArrayToObject(root, "accessors");

	int ictype, wictype;
	int a_pos = add_accessor(accs, add_view(views, bin_add(&b, g->pos, (size_t)g->n * 12), (size_t)g->n * 12, 34962),
	                         5126, g->n, "VEC3", g->pos, 3, true);
	int a_nrm = add_accessor(accs, add_view(views, bin_add(&b, g->nrm, (size_t)g->n * 12), (size_t)g->n * 12, 34962),
	                         5126, g->n, "VEC3", NULL, 3, false);
	int a_uv0 = add_accessor(accs, add_view(views, bin_add(&b, g->uv0, (size_t)g->n * 8), (size_t)g->n * 8, 34962),
	                         5126, g->n, "VEC2", NULL, 2, false);
	int a_uv1 = add_accessor(accs, add_view(views, bin_add(&b, g->uv1, (size_t)g->n * 8), (size_t)g->n * 8, 34962),
	                         5126, g->n, "VEC2", NULL, 2, false);
	int a_col = add_accessor(accs, add_view(views, bin_add(&b, g->col, (size_t)g->n * 16), (size_t)g->n * 16, 34962),
	                         5126, g->n, "VEC4", NULL, 4, false);
	size_t at = add_indices(&b, g->idx, g->ni, g->n, &ictype);
	int a_idx = add_accessor(accs, add_view(views, at, b.n - at, 34963), ictype, g->ni, "SCALAR", NULL, 1, false);
	int a_wpos = add_accessor(accs, add_view(views, bin_add(&b, wpos, (size_t)nwp * 12), (size_t)nwp * 12, 34962), 5126,
	                          nwp, "VEC3", wpos, 3, true);
	at = add_indices(&b, widx, nwi, nwp, &wictype);
	int a_widx = add_accessor(accs, add_view(views, at, b.n - at, 34963), wictype, nwi, "SCALAR", NULL, 1, false);
	int v_atlas = add_view(views, bin_add(&b, PLACEHOLDER_PNG, sizeof PLACEHOLDER_PNG), sizeof PLACEHOLDER_PNG, 0);
	int v_light = add_view(views, bin_add(&b, PLACEHOLDER_PNG, sizeof PLACEHOLDER_PNG), sizeof PLACEHOLDER_PNG, 0);

	cJSON *buffers = cJSON_AddArrayToObject(root, "buffers");
	cJSON *buf = cJSON_CreateObject();
	size_t bin_len = (b.n + 3) & ~(size_t)3;
	cJSON_AddNumberToObject(buf, "byteLength", (double)bin_len);
	cJSON_AddItemToArray(buffers, buf);

	cJSON_AddNumberToObject(root, "scene", 0);
	cJSON *scenes = cJSON_AddArrayToObject(root, "scenes");
	cJSON *scene = cJSON_CreateObject();
	cJSON *snodes = cJSON_AddArrayToObject(scene, "nodes");
	cJSON_AddItemToArray(snodes, cJSON_CreateNumber(0));
	cJSON_AddItemToArray(snodes, cJSON_CreateNumber(1));
	cJSON_AddItemToArray(scenes, scene);

	cJSON *nodes = cJSON_AddArrayToObject(root, "nodes");
	cJSON *nb = cJSON_CreateObject();
	cJSON_AddStringToObject(nb, "name", "base");
	cJSON_AddNumberToObject(nb, "mesh", 0);
	cJSON *ex = cJSON_AddObjectToObject(nb, "extras");
	cJSON_AddStringToObject(ex, "rq_name", "base");
	cJSON_AddNumberToObject(ex, "rq_order", 0);
	cJSON_AddStringToObject(ex, "rq_flags", "no_edge light_uv");
	cJSON_AddItemToArray(nodes, nb);
	cJSON *nw = cJSON_CreateObject();
	cJSON_AddStringToObject(nw, "name", "collision");
	cJSON_AddNumberToObject(nw, "mesh", 1);
	ex = cJSON_AddObjectToObject(nw, "extras");
	cJSON_AddStringToObject(ex, "rq_name", "collision");
	cJSON_AddNumberToObject(ex, "rq_walk_mesh", 1);
	cJSON_AddItemToArray(nodes, nw);

	cJSON *meshes = cJSON_AddArrayToObject(root, "meshes");
	cJSON *mb = cJSON_CreateObject();
	cJSON_AddStringToObject(mb, "name", "base");
	cJSON *prims = cJSON_AddArrayToObject(mb, "primitives");
	cJSON *pr = cJSON_CreateObject();
	cJSON *attrs = cJSON_AddObjectToObject(pr, "attributes");
	cJSON_AddNumberToObject(attrs, "POSITION", a_pos);
	cJSON_AddNumberToObject(attrs, "NORMAL", a_nrm);
	cJSON_AddNumberToObject(attrs, "TEXCOORD_0", a_uv0);
	cJSON_AddNumberToObject(attrs, "TEXCOORD_1", a_uv1);
	cJSON_AddNumberToObject(attrs, "COLOR_0", a_col);
	cJSON_AddNumberToObject(pr, "indices", a_idx);
	cJSON_AddNumberToObject(pr, "material", 0);
	cJSON_AddItemToArray(prims, pr);
	cJSON_AddItemToArray(meshes, mb);
	cJSON *mw = cJSON_CreateObject();
	cJSON_AddStringToObject(mw, "name", "collision");
	prims = cJSON_AddArrayToObject(mw, "primitives");
	pr = cJSON_CreateObject();
	attrs = cJSON_AddObjectToObject(pr, "attributes");
	cJSON_AddNumberToObject(attrs, "POSITION", a_wpos);
	cJSON_AddNumberToObject(pr, "indices", a_widx);
	/* the base's material: a walk mesh is never drawn, and another would be one more for nothing */
	cJSON_AddNumberToObject(pr, "material", 0);
	cJSON_AddItemToArray(prims, pr);
	cJSON_AddItemToArray(meshes, mw);

	cJSON *mats = cJSON_AddArrayToObject(root, "materials");
	cJSON *mat = cJSON_CreateObject();
	cJSON_AddStringToObject(mat, "name", l->skin->material);
	cJSON *pbr = cJSON_AddObjectToObject(mat, "pbrMetallicRoughness");
	cJSON *bct = cJSON_AddObjectToObject(pbr, "baseColorTexture");
	cJSON_AddNumberToObject(bct, "index", 0);
	cJSON_AddNumberToObject(pbr, "metallicFactor", 0);
	cJSON_AddNumberToObject(pbr, "roughnessFactor", 1);
	cJSON *mext = cJSON_AddObjectToObject(mat, "extensions");
	cJSON_AddObjectToObject(mext, "KHR_materials_unlit");
	ex = cJSON_AddObjectToObject(mat, "extras");
	cJSON_AddStringToObject(ex, "rq_material", l->skin->material);
	cJSON_AddStringToObject(ex, "rq_light_map", LIGHT_IMAGE);
	cJSON_AddItemToArray(mats, mat);

	cJSON *texs = cJSON_AddArrayToObject(root, "textures");
	cJSON *tex = cJSON_CreateObject();
	cJSON_AddNumberToObject(tex, "source", 0);
	cJSON_AddNumberToObject(tex, "sampler", 0);
	cJSON_AddItemToArray(texs, tex);
	cJSON *samplers = cJSON_AddArrayToObject(root, "samplers");
	cJSON *smp = cJSON_CreateObject();
	cJSON_AddNumberToObject(smp, "magFilter", 9729);
	cJSON_AddNumberToObject(smp, "minFilter", 9987);
	cJSON_AddNumberToObject(smp, "wrapS", 10497);
	cJSON_AddNumberToObject(smp, "wrapT", 10497);
	cJSON_AddItemToArray(samplers, smp);
	cJSON *images = cJSON_AddArrayToObject(root, "images");
	cJSON *im = cJSON_CreateObject();
	cJSON_AddStringToObject(im, "name", ATLAS_IMAGE);
	cJSON_AddNumberToObject(im, "bufferView", v_atlas);
	cJSON_AddStringToObject(im, "mimeType", "image/png");
	cJSON_AddItemToArray(images, im);
	im = cJSON_CreateObject();
	cJSON_AddStringToObject(im, "name", LIGHT_IMAGE);
	cJSON_AddNumberToObject(im, "bufferView", v_light);
	cJSON_AddStringToObject(im, "mimeType", "image/png");
	cJSON_AddItemToArray(images, im);

	char *js = cJSON_PrintUnformatted(root);
	cJSON_Delete(root);
	size_t jl = strlen(js), jpad = (jl + 3) & ~(size_t)3;
	size_t total = 12 + 8 + jpad + 8 + bin_len;
	uint8_t *out = xmalloc(total);
	put32(out, 0x46546C67u);
	put32(out + 4, 2);
	put32(out + 8, (uint32_t)total);
	put32(out + 12, (uint32_t)jpad);
	put32(out + 16, 0x4E4F534Au);
	memcpy(out + 20, js, jl);
	memset(out + 20 + jl, ' ', jpad - jl);
	size_t o = 20 + jpad;
	put32(out + o, (uint32_t)bin_len);
	put32(out + o + 4, 0x004E4942u);
	memcpy(out + o + 8, b.b, b.n);
	memset(out + o + 8 + b.n, 0, bin_len - b.n);
	cJSON_free(js);
	free(b.b);
	l->glb = out;
	l->glb_size = total;
}

/* ---- the light map ---- */

struct light_arg {
	struct light_map lm;
	uint8_t floor[GRID * GRID];
	uint8_t wall[3], open[3];
	float corner;
};

static float smooth(float t)
{
	t = t < 0 ? 0 : t > 1 ? 1 : t;
	return t * t * (3 - 2 * t);
}

static bool arg_floor(const struct light_arg *a, int x, int z)
{
	return x >= 0 && x < GRID && z >= 0 && z < GRID && a->floor[x + GRID * z];
}

/* The floor's light: each wall within 4 m darkens it, the nearest by its distance (smoothly from
 * the light at a wall's foot to the open floor's 4 m out), a second (a corner, a corridor) by its
 * share; a wall is a solid cell beside the floor's cell, or one across its corner. */
static struct cg *make_light(void *arg)
{
	const struct light_arg *a = arg;
	int P = a->lm.px;
	struct cg *cg = xcalloc(1, sizeof *cg);
	cg->metrics.w = cg->metrics.h = P;
	cg->metrics.bpp = 24;
	cg->metrics.has_pixel = true;
	cg->metrics.pixel_pitch = P * 4;
	cg->metrics.alpha_pitch = 1;
	uint8_t *px = xmalloc((size_t)P * P * 4);
	cg->pixels = px;
	float step = a->lm.side / (float)P;
	for (int py = 0; py < P; py++) {
		float north = a->lm.n1 - (py + 0.5f) * step;
		int cz = (int)floorf(north / CELL);
		float fz = north - CELL * cz;
		for (int pxx = 0; pxx < P; pxx++) {
			uint8_t *q = &px[((size_t)py * P + pxx) * 4];
			q[3] = 255;
			if (pxx < LIGHT_BORDER || py < LIGHT_BORDER || pxx >= P - LIGHT_BORDER || py >= P - LIGHT_BORDER) {
				q[0] = q[1] = q[2] = 255;
				continue;
			}
			float east = a->lm.x0 + (pxx + 0.5f) * step;
			int cx = (int)floorf(east / CELL);
			if (!arg_floor(a, cx, cz)) {
				memcpy(q, a->wall, 3);
				continue;
			}
			float fx = east - CELL * cx;
			bool W = arg_floor(a, cx - 1, cz), E = arg_floor(a, cx + 1, cz);
			bool S = arg_floor(a, cx, cz - 1), Nn = arg_floor(a, cx, cz + 1);
			float d[8];
			int n = 0;
			if (!W)
				d[n++] = fx;
			if (!E)
				d[n++] = CELL - fx;
			if (!S)
				d[n++] = fz;
			if (!Nn)
				d[n++] = CELL - fz;
			if (W && S && !arg_floor(a, cx - 1, cz - 1))
				d[n++] = sqrtf(fx * fx + fz * fz);
			if (E && S && !arg_floor(a, cx + 1, cz - 1))
				d[n++] = sqrtf((CELL - fx) * (CELL - fx) + fz * fz);
			if (W && Nn && !arg_floor(a, cx - 1, cz + 1))
				d[n++] = sqrtf(fx * fx + (CELL - fz) * (CELL - fz));
			if (E && Nn && !arg_floor(a, cx + 1, cz + 1))
				d[n++] = sqrtf((CELL - fx) * (CELL - fx) + (CELL - fz) * (CELL - fz));
			float o1 = 0, o2 = 0;
			for (int i = 0; i < n; i++) {
				float o = 1 - smooth(d[i] / CELL);
				if (o > o1) {
					o2 = o1;
					o1 = o;
				} else if (o > o2) {
					o2 = o;
				}
			}
			float dark = o1 + a->corner * o2 * (1 - o1);
			float lit = 1 - (dark > 1 ? 1 : dark);
			for (int k = 0; k < 3; k++)
				q[k] = (uint8_t)lroundf(a->wall[k] + (a->open[k] - a->wall[k]) * lit);
		}
	}
	return cg;
}

struct picture_arg {
	rq_layout_game_fn game;
	void *ctx;
	char folder[128];
	char name[64];
};

static struct cg *make_picture(void *arg)
{
	const struct picture_arg *a = arg;
	return a->game ? a->game(a->ctx, a->folder, a->name) : NULL;
}

bool rq_layout_attach(const struct rq_layout *l, struct rq_glb *glb, rq_layout_game_fn game, void *ctx)
{
	if (!l || !glb)
		return false;
	struct picture_arg *pa = xcalloc(1, sizeof *pa);
	pa->game = game;
	pa->ctx = ctx;
	snprintf(pa->folder, sizeof pa->folder, "%s", l->skin->folder);
	snprintf(pa->name, sizeof pa->name, "%s", l->skin->picture);
	if (!rq_glb_image_maker(glb, ATLAS_IMAGE, make_picture, pa, free)) {
		free(pa);
		return false;
	}
	struct light_arg *la = xcalloc(1, sizeof *la);
	la->lm = l->light;
	for (int i = 0; i < GRID * GRID; i++)
		la->floor[i] = l->cells[i] != SOLID;
	memcpy(la->wall, l->skin->light_wall, 3);
	memcpy(la->open, l->skin->light_open, 3);
	la->corner = l->skin->corner;
	if (!rq_glb_image_maker(glb, LIGHT_IMAGE, make_light, la, free)) {
		free(la);
		return false;
	}
	return true;
}

/* ---- building ---- */

struct rq_layout *rq_layout_build(const void *json, size_t size, const char *name, struct rq_glb_report *report)
{
	struct ctx c = { report, NULL, 0, 0 };
	struct rq_layout *l = xcalloc(1, sizeof *l);
	cJSON *root = NULL;
	char *text = NULL;
	(void)name;
	if (report)
		memset(report, 0, sizeof *report);
	if (!json || !size) {
		problem(&c, true, "empty layouts", "the layout is empty");
		goto fail;
	}
	if (size > RQ_LAYOUT_MAX_FILE) {
		problem(&c, true, "layouts too large", "the layout is %.0f KB: the most is %u KB", size / 1024.0,
		        RQ_LAYOUT_MAX_FILE / 1024u);
		goto fail;
	}
	text = xmalloc(size + 1);
	memcpy(text, json, size);
	text[size] = 0;
	const char *start = text;
	if (size >= 3 && (uint8_t)text[0] == 0xEF && (uint8_t)text[1] == 0xBB && (uint8_t)text[2] == 0xBF)
		start += 3;
	if (strlen(start) != size - (size_t)(start - text)) {
		problem(&c, true, "layouts that are not JSON", "the layout holds a zero byte: it is not a text file");
		goto fail;
	}
	const char *end = NULL;
	root = cJSON_ParseWithOpts(start, &end, 1);
	if (!root) {
		const char *at = end && end >= start && end <= start + strlen(start) ? end : start;
		int line = 1, col = 1;
		for (const char *p = start; p < at; p++) {
			if (*p == '\n') {
				line++;
				col = 1;
			} else {
				col++;
			}
		}
		problem(&c, true, "layouts that are not JSON", "the layout is not JSON: it breaks at line %d, column %d", line, col);
		goto fail;
	}
	if (!cJSON_IsObject(root)) {
		problem(&c, true, "layouts that are not JSON", "the layout must be a JSON object: { \"skin\": \"castle\", "
		        "\"cells\": [...] }");
		goto fail;
	}
	if (!read_layout(&c, l, root))
		goto fail;
	read_marks(&c, root, &l->marks);
	if (c.nerrors)
		goto fail;

	/* the room's square: the game's 30 by 30, or 3 cells past the floor */
	int fx0 = GRID, fx1 = -1, fz0 = GRID, fz1 = -1, ncells = 0;
	bool used[16] = { false };
	for (int z = 0; z < GRID; z++) {
		for (int x = 0; x < GRID; x++) {
			uint8_t v = l->cells[x + GRID * z];
			if (v == SOLID)
				continue;
			ncells++;
			used[l->tile_of[v] & 15] = true;
			fx0 = x < fx0 ? x : fx0;
			fx1 = x > fx1 ? x : fx1;
			fz0 = z < fz0 ? z : fz0;
			fz1 = z > fz1 ? z : fz1;
		}
	}
	l->x0 = fx0 - MARGIN < SQUARE_LO ? (fx0 - MARGIN < 0 ? 0 : fx0 - MARGIN) : SQUARE_LO;
	l->x1 = fx1 + MARGIN > SQUARE_HI ? (fx1 + MARGIN > GRID - 1 ? GRID - 1 : fx1 + MARGIN) : SQUARE_HI;
	l->z0 = fz0 - MARGIN < SQUARE_LO ? (fz0 - MARGIN < 0 ? 0 : fz0 - MARGIN) : SQUARE_LO;
	l->z1 = fz1 + MARGIN > SQUARE_HI ? (fz1 + MARGIN > GRID - 1 ? GRID - 1 : fz1 + MARGIN) : SQUARE_HI;

	/* the light map over the square, centred, with its white border */
	int sw = l->x1 - l->x0 + 1, sh = l->z1 - l->z0 + 1;
	float sm = CELL * (sw > sh ? sw : sh);
	int px = 64;
	while (px < LIGHT_MAX && (float)(px - 2 * LIGHT_BORDER) * LIGHT_PIXEL_M < sm)
		px *= 2;
	l->light.px = px;
	l->light.side = sm * (float)px / (float)(px - 2 * LIGHT_BORDER);
	l->light.x0 = CELL * 0.5f * (float)(l->x0 + l->x1 + 1) - l->light.side * 0.5f;
	l->light.n1 = CELL * 0.5f * (float)(l->z0 + l->z1 + 1) + l->light.side * 0.5f;

	struct geo g = { 0 };
	int nfloor, nwalls, ntop, nskirt;
	build_geometry(l, &g, &nfloor, &nwalls, &ntop, &nskirt);
	float *wpos;
	uint32_t *widx;
	int nwp, nwi;
	build_walk(l, &wpos, &nwp, &widx, &nwi);
	write_glb(l, &g, wpos, nwp, widx, nwi);
	free(wpos);
	free(widx);

	struct rq_layout_info *info = &l->info;
	info->skin = l->skin->name;
	info->kind = l->skin->kind;
	info->folder = l->skin->folder;
	info->picture = l->skin->picture;
	info->floor = ncells;
	info->walls = nwalls;
	info->top = ntop;
	info->skirt = nskirt;
	info->triangles = g.ni / 3;
	info->points = g.n;
	info->x0 = l->x0;
	info->z0 = l->z0;
	info->x1 = l->x1;
	info->z1 = l->z1;
	info->light_side = px;
	for (int i = 0; i < 16; i++)
		info->floor_tiles += used[i];
	geo_free(&g);
	cJSON_Delete(root);
	free(text);
	report_rest(&c);
	return l;
fail:
	cJSON_Delete(root);
	free(text);
	report_rest(&c);
	rq_layout_free(l);
	return NULL;
}

void rq_layout_free(struct rq_layout *l)
{
	if (!l)
		return;
	free(l->marks.spots);
	free(l->marks.wide);
	free(l->glb);
	free(l);
}

const uint8_t *rq_layout_glb(const struct rq_layout *l, size_t *size)
{
	*size = l ? l->glb_size : 0;
	return l ? l->glb : NULL;
}

const struct rq_glb_marks *rq_layout_marks(const struct rq_layout *l)
{
	return l ? &l->marks : NULL;
}

void rq_layout_info(const struct rq_layout *l, struct rq_layout_info *out)
{
	*out = l->info;
}

/* ---- the markers against the cells ---- */

struct checked {
	const struct rq_glb_mark *m;
	int x, z;
	bool arrival;
};

int rq_layout_check_marks(const struct rq_layout *l, const struct rq_glb_marks *m, struct rq_glb_report *report)
{
	struct ctx c = { report, NULL, 0, 0 };
	if (report)
		memset(report, 0, sizeof *report);
	if (!m->has_start)
		problem(&c, true, "rooms with no start", "the room has no start: give the layout a \"start\" (or the call one)");
	if (m->nspots > RQ_GLB_ROOM_SPOTS)
		problem(&c, true, "rooms with too many spots", "the room has %d spots: the game takes %d", m->nspots,
		        RQ_GLB_ROOM_SPOTS);
	if (m->nwide > RQ_GLB_ROOM_WIDE)
		problem(&c, true, "rooms with too many wide spots", "the room has %d wide spots: the game takes %d", m->nwide,
		        RQ_GLB_ROOM_WIDE);
	/* the markers in the game's order (start, exits, wide spots, spots), then each exit's arrival */
	int nm = 0, cap = 1 + 4 + m->nwide + m->nspots + 4;
	struct checked *list = xmalloc((size_t)cap * sizeof *list);
	if (m->has_start)
		list[nm++] = (struct checked){ &m->start, m->start.x, m->start.z, false };
	for (int s = 0; s < 4; s++) {
		if (m->has_exit[s])
			list[nm++] = (struct checked){ &m->exits[s], m->exits[s].x, m->exits[s].z, false };
	}
	for (int i = 0; i < m->nwide; i++)
		list[nm++] = (struct checked){ &m->wide[i], m->wide[i].x, m->wide[i].z, false };
	for (int i = 0; i < m->nspots; i++)
		list[nm++] = (struct checked){ &m->spots[i], m->spots[i].x, m->spots[i].z, false };
	int nmarks = nm;
	static const int dx[4] = { 0, 0, -1, 1 }, dz[4] = { -1, 1, 0, 0 };   /* N, S, E, W: toward the room */
	for (int s = 0; s < 4; s++) {
		if (m->has_exit[s])
			list[nm++] = (struct checked){ &m->exits[s], m->exits[s].x + dx[s], m->exits[s].z + dz[s], true };
	}
	for (int i = 0; i < nmarks; i++) {
		for (int j = 0; j < i; j++) {
			if (list[i].x == list[j].x && list[i].z == list[j].z) {
				problem(&c, true, "markers on one cell", "%s and %s are both on cell %d,%d: one marker a cell (the party, a "
				        "warp and an object never share one)", list[j].m->name, list[i].m->name, list[i].x, list[i].z);
				break;
			}
		}
	}
	/* the floor the start reaches, over cells side by side */
	uint8_t *reached = xcalloc(GRID * GRID, 1);
	bool start_on = m->has_start && is_floor(l, m->start.x, m->start.z);
	if (start_on) {
		int *queue = xmalloc(GRID * GRID * sizeof *queue);
		int qh = 0, qt = 0;
		reached[m->start.x + GRID * m->start.z] = 1;
		queue[qt++] = m->start.x + GRID * m->start.z;
		while (qh < qt) {
			int i = queue[qh++], x = i % GRID, z = i / GRID;
			static const int nx[4] = { 1, -1, 0, 0 }, nz[4] = { 0, 0, 1, -1 };
			for (int k = 0; k < 4; k++) {
				int x2 = x + nx[k], z2 = z + nz[k];
				if (is_floor(l, x2, z2) && !reached[x2 + GRID * z2]) {
					reached[x2 + GRID * z2] = 1;
					queue[qt++] = x2 + GRID * z2;
				}
			}
		}
		free(queue);
	}
	for (int i = 0; i < nm; i++) {
		const struct checked *k = &list[i];
		char what[200];
		if (k->arrival)
			snprintf(what, sizeof what, "%s (cell %d,%d): the party arrives by it on cell %d,%d, which", k->m->name,
			         k->m->x, k->m->z, k->x, k->z);
		else
			snprintf(what, sizeof what, "%s (cell %d,%d)", k->m->name, k->x, k->z);
		bool in = k->x >= 0 && k->x < GRID && k->z >= 0 && k->z < GRID;
		if (!in)
			problem(&c, true, k->arrival ? "exits whose arrival is off the grid" : "markers off the grid", "%s is outside "
			        "the grid's %d by %d cells", what, GRID, GRID);
		else if (!is_floor(l, k->x, k->z))
			problem(&c, true, k->arrival ? "exits whose arrival is solid" : "markers on solid cells", "%s is on a solid "
			        "cell: %s", what, k->arrival ? "the cell beside an exit toward the room must be floor"
			                                     : "put it on a floor cell");
		else if (start_on && !reached[k->x + GRID * k->z])
			problem(&c, true, k->arrival ? "exits whose arrival the start does not reach" : "markers the start does not "
			        "reach", "%s cannot be reached from the start over the floor", what);
	}
	free(list);
	if (!m->has_exit[0] && !m->has_exit[1] && !m->has_exit[2] && !m->has_exit[3])
		problem(&c, false, "rooms with no exit", "the room has no exit (the layout's \"exits\", or the call's): the party "
		        "leaves it only by an object of its quest");
	if (start_on) {
		int ncells = 0, unreached = 0, first = -1;
		for (int i = 0; i < GRID * GRID; i++) {
			if (l->cells[i] == SOLID)
				continue;
			ncells++;
			if (!reached[i] && !unreached++)
				first = i;
		}
		if (unreached)
			problem(&c, false, "floor the start does not reach", "%d of the layout's %d floor cells cannot be reached from "
			        "the start (the first, cell %d,%d): the party never stands there", unreached, ncells, first % GRID,
			        first / GRID);
	}
	free(reached);
	report_rest(&c);
	return c.nerrors;
}
