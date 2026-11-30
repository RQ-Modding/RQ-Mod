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
 * What a skin is, measured on the game's stock rooms of each built tileset (the Castle's mapE_news01
 * and the nine others, Malgrid's three mapO, mapOb and mapOc, the Building's mapC):
 *
 * - Each face is a quad of its own (four points of its own), with one tile of the tileset's picture:
 *   a picture 4 tiles across (4 down, the Building's 8), each taken 1 pixel inside its square. A floor
 *   or a top tile lies with the picture's top to the north; a wall's tile stands with its top at the
 *   wall's top and its left at the wall's left as seen from the floor.
 * - The floor at 0 m on each floor cell, a tile each. The Castle's carpet is a nine-patch of tiles: a
 *   cell takes its column by whether the carpet goes on to its west and east, its row by north and
 *   south. Malgrid's plates are a chessboard of two tiles; the Building's tiles one of nine a cell,
 *   drawn by the cell from the counts in the game's rooms.
 * - A wall 4 m high on each edge between a floor cell and a solid one (or the grid's edge). The
 *   Castle's and the Building's walls are one tile; Malgrid's take a straight wall's left end, its
 *   middle and its right end, and a tile of their own for a wall one cell long. (The game's Malgrid
 *   rooms are put together from pieces whose walls end where two pieces meet; a layout has no
 *   pieces, so its walls end only where they turn.)
 * - The top at 4 m over the solid cells of the room's square: the game's 30 by 30 cells in the
 *   middle of the grid (10 to 39), grown to 3 cells past a floor that leaves it. Its points are
 *   black but where they touch a floor cell (the rim).
 * - A skirt round the square, -4 m to 4 m, black, facing out.
 * - The walk mesh: two triangles a floor cell, its points shared, a little over the floor.
 * - The props: the Castle's torches, windows and doors, Malgrid's pillars and doors and the
 *   Building's potted plants and posters are meshes of a stock room's model, copied from one copy
 *   there (its points, turned a quarter at a time and moved to the prop's place against its wall)
 *   with the game's materials and pictures. They are read from the player's ReignData.red when the
 *   room is built and never kept or written into a mod. The game's own copies stand where its
 *   designer put them, up to 12 cm from where a copy of the first one stands. The Building's doors,
 *   shutters and graffiti are tiles of its wall's picture in the place of the plain wall's.
 * - The light: the game's rooms have a light map from above (the floor dark at the walls' feet,
 *   lighter 4 m from them, darker still in a corner, lighter round a torch) and their walls dark at
 *   the foot. Here the floor takes a light map made from the cells and the torches (make_light), and
 *   the walls, the top and the skirt their light from their points' colours, with a light map's white
 *   border under them: the game's walls' colours at their feet and tops, as its light map gives them.
 *
 * Heights, measured on the Castle's fixed maps (mapE_0a, mapE_0c, mapE_etc04: its stock rooms are
 * flat) and Malgrid's mapO_etc08:
 *
 * - A floor at 0 to 9 m (the game's built rooms rise in storeys of 4 m); a ramp between two floors,
 *   2 m a cell at most (Malgrid's stairs are a ramp of its flagstones, 4 m over 2 cells).
 * - A solid cell's top 4 m over the floor beside it (the highest of them; a ramp counts its low
 *   end's, so the top beside it ends at its high end, as beside the game's stairs), never under the
 *   floor beside it; a solid cell with no floor beside it takes the nearest tops'. Where two tops
 *   meet at two heights, an upright face of the top's square, black, between them.
 * - A wall from its floor (a ramp's lowest point beside it) up to the top, in bands of 4 m from its
 *   foot, each with the wall's square (a prop's on the first); a face of the wall's middle square
 *   between two floors of two heights, from the lower floor to the higher.
 * - The Castle's stairs: the game's piece in mapE_0c (staier), two cells along, two across, rising
 *   4 m between low walls a half metre thick, copied as the props are, lower for a rise under 4 m.
 *   Its walk mesh, as the game's there: between the low walls, through the middle of its steps.
 *
 * The natural skins, measured on the Cave's ten stock rooms (mapA_news01 and the nine others; the
 * Water Cave's are the same points, the Snow's most of them):
 *
 * - The same cells, the walls rough: on each edge between a floor cell and a solid one a wall in two
 *   tiers, from a foot at the floor to a middle at about half the top's height to the top, each of
 *   the three points of a corner of the floor's outline moved into the solid and along the wall by
 *   its own amount; the floor's cells, the walk mesh's and the top's take those points as their
 *   corners (the game's caves walk to the walls' feet, their walk mesh on the drawn floor's points
 *   within a centimetre), so the party walks up to the rock. How far, by the corner (a straight wall's, the floor's outer corner with
 *   three solid cells round it, its inner corner with one) and the tier: on a straight wall the foot
 *   0.35 m into the solid, the middle 0.91, the top 1.56, each about 0.7 m along it either way; at an
 *   outer corner the foot 0.68 m into the floor (the corner rounded), the middle on it, the top 0.80
 *   m into the solid; at an inner corner 1.67, 2.20 and 2.50 m into the solid (the corner cut). Each
 *   corner's amounts drawn from those means and spreads by a hash of its place, so a layout always
 *   gives the same room; the floor at 0 m (no heights on a rough wall).
 * - The Cave's floor the grey squares at random, with patches of earth two cells by two over about
 *   two cells in five; its walls the rocks' square; its top black but at the rim.
 * - Its rocks (rockA), one in five or six floor cells, of several sizes and turned every way, some on
 *   the floor, some in the walls' feet, each with a dark spot under it on the floor's light: the
 *   designer's in the game's rooms, scattered here by a hash of the cell (never on a marker's cell),
 *   and a layout's own in a cell's middle.
 * - The Water Cave's (mapJ) the Cave's walls on its own picture: sand with patches of darker sand,
 *   the stones of the top's rim round a black top; the Cave's rocks, and its water weeds and grass,
 *   most of them at the walls' feet, half of them the copy's size; its two sheets of water 5 m over
 *   the floor, over the floor cells and the cells round them and clear beyond the walls' tops, each
 *   with its stock room's material, its picture's drift and its alpha map (made into the picture's
 *   alpha, the game's blend by the map).
 * - The Snow's (mapD) snow with patches of drifts, its top and its skirt lit as its floor (the
 *   game's snow lies on every face); its trees standing in the rock behind the walls, one behind six
 *   or seven floor cells with a wall in sixteen, wider or narrower; its stock room's sky, copied as
 *   it stands, 4.5 m under the room.
 * - The Forest (mapB), the Field (mapF) and the Burning Forest (mapK) one geometry: the Cave's walls
 *   at half its height, their top at 2 m (each tier's height halved, its amounts into the solid and
 *   along the wall the Cave's), a skirt down to -4 m; one picture of 8 squares by 4 in three
 *   colourings. Their floor grass with clearings of earth two cells by two, the four corners of the
 *   picture's nine-patch of earth in grass taken where earth meets grass; their walls the earth's
 *   square, lit at the foot and the top as the game's; their top grass, lit by the light map as the
 *   floor is: its trees' shadows broad and blue-green on it, the top light past them and at its rim.
 * - Their trees on the top (on the top's height, as the game's stand), each solid cell of the room's
 *   square taking one by its ring (how many cells it is from the floor: the game's are thickest one
 *   and two cells from it), clear of the walls' slopes, none beside an exit; a large thing one to a
 *   cell. The Field's trees of two kinds, its fences along the walls' tops, its cows, rocks, grass
 *   and stumps on the top; the Burning Forest's burnt trees among its trees. Rocks, grass and flowers
 *   on the floor, most at the walls' feet; stumps on the top behind the walls. Each thing on the top
 *   or the floor a shadow on the light map, as broad as its crown.
 * - Their stock room's sky under the room; the Burning Forest's two sheets of fire, copied as they
 *   stand over the room, added to the picture with their drift (what the stock room's .opr says).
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
#include "system4/utfsjis.h"

#include "3d_internal.h"
#include "rq_glb.h"
#include "rq_layout.h"
#include "rq_pixels.h"

#define GRID RQ_GLB_ROOM_CELLS
/* The grid's corners on each axis: corner x,z is cell x,z's south-west corner. */
#define CORNERS (GRID + 1)
#define CELL 4.0f
#define TWO_PI 6.28318531f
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
/* A layout's "rough" at most (twice the game's variation) and its "seed" at most. */
#define ROUGH_MOST 2.0f
#define SEED_MOST 999999

/* ---- the skins ---- */

struct square {
	int8_t col, row;
};

struct weighted {
	int8_t col, row;
	int16_t weight;
};

enum tile_kind {
	TILE_ONE,              /* one square */
	TILE_NINE,             /* a nine-patch of 3 by 3 squares (the Castle's carpet) */
	TILE_CHECKER,          /* two squares by turns, as a chessboard's */
	TILE_MIX,              /* one of several squares a cell, by their weights and the cell */
	TILE_STAIRS,           /* the skin's stairs: no square, the game's piece over 2 by 2 cells */
	TILE_LARGE,            /* a picture of 2 by 2 squares over 2 by 2 cells, again and again */
	TILE_MIX_LARGE,        /* squares mixed a cell at a time, a large picture over 2 by 2 of them here
	                        * and there */
};

struct tile {
	const char *name;
	int kind;
	int col, row;          /* its square; a nine-patch's or a large picture's top left; a checker's
	                        * where x + z is even */
	int col2, row2;        /* a checker's where x + z is odd */
	const struct weighted *mix;
	int nmix;
	int share;             /* a mix's large pictures: of each 1000 blocks of 2 by 2 cells free for one */
	bool corners;          /* a mix's large picture the four corners of a nine-patch from col, row (the
	                        * squares two apart: a clearing of 2 by 2 cells), not a picture of 2 by 2 */
};

enum prop_how {
	PROP_MESH,             /* meshes copied from the skin's stock room, standing against a wall */
	PROP_TILE,             /* a wall's tile in the place of the skin's, on one face or two */
	PROP_FREE,             /* meshes copied from the skin's stock room, standing in a floor cell */
};

struct prop_kind {
	const char *name;
	int how;
	/* PROP_MESH: the stock room's meshes, by their names (a copy's number after it), and where the
	 * copy taken stands there: its anchor on the wall's line (m east, m north) and the face */
	const char *parts[3];
	int nparts;
	float src_e, src_n;
	char src_face;
	bool torch;            /* it lights the floor round it (the light map's pool) */
	/* PROP_TILE: its squares, a face each, left to right seen from the floor: on its cell's face and
	 * on the next cell's east (a north or south face) or north (an east or west face) */
	struct square tiles[2];
	int ntiles;
	float width;           /* PROP_MESH: its width along the wall (m), the faces it covers; PROP_FREE:
	                        * its width */
	float shade;           /* PROP_FREE: the dark spot's reach under it on the floor's light (m; 0 none) */
	float shade_dark;      /* how dark the spot is at its middle (0: SHADE_DARK) */
	float shade_core;      /* how far the spot is that dark before it fades (m) */
	bool top;              /* PROP_FREE: a layout's own stands on the top of a solid cell (a tree) */
	float ground;          /* PROP_FREE: the ground's height under the copy in the stock room (m: 0 the
	                        * floor's, the top's for a copy on the top) */
	int model;             /* where its meshes are: 0 the skin's stock room, k + 1 a skin file's model k */
};

/* How a skin scatters one of its free props over the floor cells, each drawn by a hash of the cell
 * and the rule's salt (the cell's share at salt, then by a wall or not at + 1, which wall + 2, along
 * it + 3, out of it + 4, its size + 5 to + 7, its turn + 8): in the cell, by one of its walls most
 * often (partly into the wall's foot) or anywhere; or behind one of its walls, in the solid (a tree
 * over the rock). */
enum scatter_where {
	SCATTER_FLOOR,         /* in a floor cell: by a wall (by_wall of each 1000 in a cell with one), else
	                        * anywhere in it */
	SCATTER_WALLS,         /* a floor cell with a wall: behind it */
	SCATTER_TOP,           /* a solid cell of the room's square: on its top, by how far it is from the
	                        * floor (rings), kept off the walls' slopes */
};

enum scatter_size {
	SIZE_ROCK,             /* SCATTER_LARGE of each 1000 about as large as the copy, the rest smaller and
	                        * flatter the smaller */
	SIZE_ALIKE,            /* plain of each 1000 as large as the copy, the rest lo to hi of it, as high as
	                        * across */
	SIZE_ACROSS,           /* lo to hi of the copy across, as high as it */
};

struct scatter {
	const char *prop;      /* the skin's free prop it scatters, by its name */
	int share;             /* of each 1000 floor cells (SCATTER_WALLS: with a wall) */
	int where, by_wall;
	float along, along_span;   /* by a wall: along it from its cell's west or south end (m) */
	float off, off_span;       /* and out of it into the floor (m; under 0 into the solid) */
	int size, plain;
	float lo, hi;
	uint32_t salt;
	bool top;              /* SCATTER_WALLS: standing on the top behind the wall (else at the copy's
	                        * own height, as the Snow's trees) */
	bool along_wall;       /* SCATTER_WALLS: turned along its wall (a fence), else every way */
	int16_t rings[6];      /* SCATTER_TOP: of each 1000 solid cells 1, 2, ... 5 cells from the floor (8
	                        * neighbours: 1 beside it) and 6 or more */
	float space;           /* how far from every other spaced thing it stands at least (m; 0 anywhere):
	                        * the trees, spread as the game's designers spread theirs */
	bool drop_only;        /* SCATTER_WALLS: only behind a drop's edge (the Mountain's fences and trees on
	                        * its rim) */
};

/* The room's own meshes beside its props, copied from the skin's stock room: a sheet over the floor
 * cells and the cells round them, made here with the stock mesh's material, flags and colour (the
 * Water Cave's water, its alpha 1 where a floor cell touches its corner, 0 beyond), or a mesh copied
 * as it stands there (the Snow's sky under the room, as wide as the grid). */
enum room_mesh_how {
	ROOM_SHEET,
	ROOM_AS_IS,
	ROOM_DROP,             /* a skirt under each drop's cliff, from its bottom down to y, fading out (the
	                        * Mountain's mist under its plateau), on the stock mesh's square u[0], v[0] */
};

struct room_mesh {
	const char *name;      /* "water", "sky" */
	int how;
	const char *mesh;      /* the stock room's mesh (its copy of that name alone) */
	float y;               /* ROOM_SHEET: its height (m) */
	float u[3], v[3];      /* ROOM_SHEET: its UVs, m east * [0] + m north * [1] + [2] */
	bool exact;            /* the mesh of that name exactly, not a numbered copy (two of one name) */
	float fade;            /* ROOM_SHEET: its alpha from 0 at the floor's outline to 1 this far (m) into the
	                        * floor, on points 2 m apart (the Waterside's, as the game's water thins out
	                        * toward its banks); 0: 1 where a floor cell touches its corner (the Water Cave's) */
};

/* A rough wall's point at a corner of the floor's outline: how far into the solid (m; less than 0
 * into the floor), its mean and spread. */
struct rough_tier {
	float into, spread;
};

/* A kind of corner's three points (foot, middle, top) and how they go together: the correlations of
 * foot and middle, middle and top, foot and top (the game's move a corner's whole wall in or out). */
struct rough_kind {
	struct rough_tier tier[3];
	float fm, mt, ft;
};

/* The rough walls: the middle tier's height (a share of the walls'), its spread, and the points'
 * moves into the solid by the corner (foot, middle, top) and along the wall. */
struct rough {
	float mid, mid_spread;
	struct rough_kind straight, outer, inner;
	float along, corner_along;   /* the spread along a straight wall, across a corner's way */
};

struct skin {
	const char *name;
	int kind;              /* the game's map kind (tileset) */
	const char *folder;    /* the stock room whose folder holds its picture and its props' model */
	const char *picture;
	const char *material;  /* the game's material's name */
	int pic_w, pic_h, tile_px, inset_px;
	float height;          /* the walls' and the top's */
	float walk_y;          /* the walk mesh's height over the floor */
	const struct tile *floors;   /* the first is the default floor, '.' */
	int nfloors;
	/* a wall's square by its place in a straight wall seen from the floor: its left end, between,
	 * its right end, a wall of one cell (all one square in a skin whose walls are one picture) */
	struct square wall_left, wall_mid, wall_right, wall_one;
	struct square top, skirt;
	/* a natural skin's top on the solid cells beside the floor (across a corner too), when it has
	 * one of its own (the Water Cave's stones round a black top) */
	bool has_top_near;
	struct square top_near;
	uint8_t light_wall[3]; /* the floor's light map at a wall's foot */
	uint8_t light_open[3]; /* and 4 m from every wall */
	/* a rough skin's floor: from its walls' feet themselves, light_foot at a foot out to foot_core m,
	 * then less and less toward light_open (to a share of 1/e foot_reach m further) */
	uint8_t light_foot[3];
	float foot_core, foot_reach;
	uint8_t wall_foot[3], wall_top[3];   /* the walls' light at their feet and tops */
	uint8_t rim[3];        /* the top's light where it touches the floor */
	bool top_lit;          /* all of the top in the rim's light (the Snow's), else black past the rim */
	bool skirt_lit;        /* the skirt in skirt_light (the Snow's), else black */
	uint8_t skirt_light[3];
	/* the top lit by the light map, which has top_light over it with the dark spots of what stands
	 * there (the forests' grass under their trees); its own 2 by 2 patches, the four corners of a
	 * nine-patch from top_patch, over top_patches of each 1000 blocks of solid cells */
	bool top_map;
	uint8_t top_light[3];
	uint8_t shadow[3];     /* a top lit by the map: the colour its dark spots go toward (the game's
	                        * tree shadows, blue-green), on the floor too */
	int top_patches;
	struct square top_patch;
	float skirt_down;      /* how far under 0 m the skirt goes (m; 0: the walls' height) */
	float corner;          /* how much a second wall darkens the floor (a corner, a corridor) */
	const struct prop_kind *props;
	int nprops;
	/* the stairs (a floor tile of pattern "stairs"): the game's piece in another stock room's model,
	 * the copy whose box's middle is nearest stairs_e, stairs_n there, rising toward stairs_rise */
	const char *stairs_folder, *stairs_mesh;
	float stairs_e, stairs_n;
	char stairs_rise;
	/* a natural skin's rough walls (NULL: straight walls 4 m high), the props it scatters over the
	 * floor unless the layout says not to, and the room's own meshes beside the props */
	const struct rough *rough;
	const struct scatter *scatters;
	int nscatters;
	const struct room_mesh *room_meshes;
	int nroom_meshes;
	/* a skin whose solid cells drop away where their region reaches the room's square's edge (the
	 * Mountain's plateau in the sky): drop is the cliff's profile (tier 0 its edge at the floor, tier 2
	 * its bottom, the middle on the line between them), drop_y its bottom's height (m, under 0) and
	 * drop_y_spread its spread, drop_wall its square, drop_light its faces' light, drop_dark how dark
	 * its edge makes the floor against a wall's foot (a share); its other solid cells rise as rock */
	const struct rough *drop;
	float drop_y, drop_y_spread, drop_dark;
	struct square drop_wall;
	uint8_t drop_light[3];
	/* a rough wall's lower tier's own square (the Mountain's rock), the upper the wall's; its light at
	 * its middle, from the foot's to it and from it to the top's (the Mountain's rock dark to its
	 * middle) */
	bool has_wall_low;
	struct square wall_low;
	bool has_wall_middle;
	uint8_t wall_middle[3];
	/* the floor's inner corners moved about this far (m; 0 none), as the Mountain's are */
	float jitter;
	/* the floor goes on past each exit through the solid cells to the room's square's edge, drawn but
	 * not walked (the Waterside's stream) */
	bool stream;
	/* a skin file of a mod's own: the RQ MOD skin whose rules it takes (NULL for those), and whether its
	 * picture is the file's own (picture its path from the mod's folder) */
	const char *base;
	bool own_picture;
};

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* The Castle (mapE): a stone floor, slabs, bricks, an inlay and a carpet; one wall picture; its
 * torches, windows and doors. */
static const struct tile CASTLE_FLOORS[] = {
	{ "stone", TILE_ONE, 0, 3 },
	{ "slabs", TILE_ONE, 1, 3 },
	{ "bricks", TILE_ONE, 2, 3 },
	{ "inlay", TILE_ONE, 3, 1 },
	{ "carpet", TILE_NINE, 0, 0 },
	{ "stairs", TILE_STAIRS, 0, 0 },
};

static const struct prop_kind CASTLE_PROPS[] = {
	{ "torch", PROP_MESH, { "syokudai_tuuro", "fire(both)", "lightA(alpha)" }, 3, 122.0f, 92.0f, 'N', true, { { 0 } }, 0,
	  0.85f },
	{ "window", PROP_MESH, { "window_mapE" }, 1, 66.0f, 120.0f, 'N', false, { { 0 } }, 0, 1.9f },
	{ "door", PROP_MESH, { "door" }, 1, 120.0f, 148.0f, 'N', false, { { 0 } }, 0, 8.1f },
};

/* Malgrid (mapO, and its X strata's mapOb and mapOc in their colours): plates as a chessboard,
 * flagstones; walls of one picture in four squares, a straight wall's ends and middle; its pillars
 * and doors. */
static const struct tile MALGRID_FLOORS[] = {
	{ "plates", TILE_CHECKER, 1, 0, 0, 0 },
	{ "plate", TILE_ONE, 0, 0 },
	{ "dark-plate", TILE_ONE, 1, 0 },
	{ "flagstone", TILE_ONE, 0, 1 },
};

static const struct prop_kind MALGRID_PROPS[] = {
	{ "pillar", PROP_MESH, { "hasira_maoO" }, 1, 78.0f, 100.0f, 'S', false, { { 0 } }, 0, 2.8f },
	{ "door", PROP_MESH, { "tobira_mapO" }, 1, 120.0f, 148.0f, 'N', false, { { 0 } }, 0, 8.0f },
};

/* The Building (mapC): tiles of nine squares mixed a cell at a time (by the game's stock rooms'
 * counts), a star; one wall picture, with shutters, doors and graffiti in its place; its potted
 * plants and posters. */
static const struct weighted BUILDING_MIX[] = {
	{ 0, 0, 306 }, { 2, 3, 156 }, { 2, 1, 151 }, { 1, 3, 123 }, { 2, 2, 104 },
	{ 1, 2, 91 }, { 0, 1, 90 }, { 1, 1, 87 }, { 0, 2, 75 },
};

static const struct tile BUILDING_FLOORS[] = {
	{ "tiles", TILE_MIX, 0, 0, 0, 0, BUILDING_MIX, COUNT(BUILDING_MIX) },
	{ "star", TILE_ONE, 2, 0 },
	{ "tiles-1", TILE_ONE, 0, 0 },
	{ "tiles-2", TILE_ONE, 0, 1 },
	{ "tiles-3", TILE_ONE, 1, 1 },
	{ "tiles-4", TILE_ONE, 2, 1 },
	{ "tiles-5", TILE_ONE, 0, 2 },
	{ "tiles-6", TILE_ONE, 2, 2 },
	{ "tiles-7", TILE_ONE, 2, 3 },
	{ "cracked", TILE_ONE, 1, 2 },
	{ "chipped", TILE_ONE, 1, 3 },
};

static const struct prop_kind BUILDING_PROPS[] = {
	{ "plant", PROP_MESH, { "hati", "leef_ueki(both)" }, 2, 84.88f, 116.0f, 'N', false, { { 0 } }, 0, 1.7f },
	{ "poster", PROP_MESH, { "posta-" }, 1, 80.57f, 108.0f, 'N', false, { { 0 } }, 0, 1.85f },
	{ "door", PROP_TILE, { NULL }, 0, 0, 0, 0, false, { { 1, 0 } }, 1 },
	{ "double-door", PROP_TILE, { NULL }, 0, 0, 0, 0, false, { { 0, 7 }, { 1, 7 } }, 2 },
	{ "shutter", PROP_TILE, { NULL }, 0, 0, 0, 0, false, { { 3, 1 } }, 1 },
	{ "half-shutter", PROP_TILE, { NULL }, 0, 0, 0, 0, false, { { 3, 2 } }, 1 },
	{ "graffiti-1", PROP_TILE, { NULL }, 0, 0, 0, 0, false, { { 3, 3 } }, 1 },
	{ "graffiti-2", PROP_TILE, { NULL }, 0, 0, 0, 0, false, { { 3, 4 } }, 1 },
	{ "graffiti-3", PROP_TILE, { NULL }, 0, 0, 0, 0, false, { { 3, 5 } }, 1 },
};

/* The Cave (mapA): its floor the grey squares at random with patches of earth, or one of them; its
 * walls rough, of one picture; its rocks. The rough walls' amounts measured on its ten stock rooms'
 * 996 straight corners, 269 outer and 245 inner. */
static const struct weighted CAVE_GREYS[] = { { 0, 0, 1 }, { 1, 0, 1 } };

static const struct tile CAVE_FLOORS[] = {
	{ "ground", TILE_MIX_LARGE, 0, 2, 0, 0, CAVE_GREYS, COUNT(CAVE_GREYS), 330 },
	{ "grey", TILE_MIX, 0, 0, 0, 0, CAVE_GREYS, COUNT(CAVE_GREYS) },
	{ "grey-1", TILE_ONE, 0, 0 },
	{ "grey-2", TILE_ONE, 1, 0 },
	{ "earth", TILE_LARGE, 0, 2 },
	{ "stones", TILE_LARGE, 2, 0 },
};

static const struct prop_kind CAVE_PROPS[] = {
	{ "rock", PROP_FREE, { "rockA" }, 1, 68.40f, 120.25f, 'N', false, { { 0 } }, 0, 2.1f, 1.1f },
};

/* The rocks, one in five or six floor cells, by a wall most often (from 0.8 m into it to 1 m out). */
#define ROCKS { "rock", 180, SCATTER_FLOOR, 600, 0.6f, 2.8f, -0.8f, 1.8f, SIZE_ROCK, 0, 0, 0, 50 }

static const struct scatter CAVE_SCATTERS[] = { ROCKS };

/* The Water Cave (mapJ): its floor sand with patches of darker sand, its walls rough, the stones of
 * its top's rim round a black top, the Cave's rocks, its water weeds and grass (on the floor, by the
 * walls most often: measured on its ten stock rooms' 874 weeds and 570 tufts, half of them the
 * copy's size, the rest from half of it to a third more), and two sheets of water 5 m over the floor,
 * their pictures drifting, which the game's rooms lay over the floor and the cells round it. */
static const struct weighted WATER_SANDS[] = { { 2, 3, 1 } };

static const struct tile WATER_CAVE_FLOORS[] = {
	{ "sand", TILE_MIX_LARGE, 2, 0, 0, 0, WATER_SANDS, COUNT(WATER_SANDS), 330 },
	{ "smooth-sand", TILE_ONE, 2, 3 },
	{ "dark-sand", TILE_LARGE, 2, 0 },
	{ "earth", TILE_LARGE, 0, 2 },
	{ "cobbles", TILE_ONE, 1, 1 },
};

static const struct prop_kind WATER_CAVE_PROPS[] = {
	{ "rock", PROP_FREE, { "rockA" }, 1, 68.40f, 120.25f, 'N', false, { { 0 } }, 0, 2.1f, 1.1f },
	{ "waterweed", PROP_FREE, { "mizukusaA(both)" }, 1, 99.92f, 103.28f, 'N', false, { { 0 } }, 0, 3.3f, 0 },
	{ "grass", PROP_FREE, { "kusaA(both)" }, 1, 115.43f, 95.37f, 'N', false, { { 0 } }, 0, 3.3f, 0 },
};

static const struct scatter WATER_CAVE_SCATTERS[] = {
	ROCKS,
	{ "waterweed", 580, SCATTER_FLOOR, 850, 0.6f, 2.8f, -0.6f, 3.2f, SIZE_ALIKE, 500, 0.5f, 1.34f, 60 },
	{ "grass", 380, SCATTER_FLOOR, 850, 0.6f, 2.8f, -0.6f, 3.2f, SIZE_ALIKE, 500, 0.5f, 1.34f, 70 },
};

static const struct room_mesh WATER_CAVE_MESHES[] = {
	{ "water", ROOM_SHEET, "waterA(alpha)", 4.95f, { 0.04409f, 0.04454f, -8.6041f }, { 0.04409f, -0.04454f, -0.6330f } },
	{ "water", ROOM_SHEET, "waterB(alpha)", 5.0f, { 0.04409f, -0.04454f, -0.4589f }, { -0.04409f, -0.04454f, 9.6902f } },
};

/* The Snow (mapD): its floor snow with patches of drifts, its walls rough snow banks, all of it lit
 * (the top and the skirt too), the Cave's rocks in its colours, its snowy trees standing in the rock
 * behind the walls (measured on its ten stock rooms' 77: one behind six or seven floor cells with a
 * wall in sixteen, a metre into the rock, from three quarters of the copy's width to a fifth more,
 * as high as it), and the sky 4.5 m under the room, where the game's rooms have it. */
static const struct weighted SNOW_WHITE[] = { { 0, 0, 1 } };

static const struct tile SNOW_FLOORS[] = {
	{ "snow", TILE_MIX_LARGE, 0, 2, 0, 0, SNOW_WHITE, COUNT(SNOW_WHITE), 330 },
	{ "smooth-snow", TILE_ONE, 0, 0 },
	{ "drift", TILE_LARGE, 0, 2 },
};

static const struct prop_kind SNOW_PROPS[] = {
	{ "rock", PROP_FREE, { "rockA" }, 1, 68.40f, 120.25f, 'N', false, { { 0 } }, 0, 2.1f, 1.1f },
	{ "tree", PROP_FREE, { "treeA" }, 1, 91.28f, 117.71f, 'N', false, { { 0 } }, 0, 7.84f, 0 },
};

static const struct scatter SNOW_SCATTERS[] = {
	ROCKS,
	{ "tree", 72, SCATTER_WALLS, 1000, 0.3f, 3.4f, -1.8f, 1.6f, SIZE_ACROSS, 0, 0.75f, 1.2f, 80, false, false,
	  { 0 }, 11.0f },
};

static const struct room_mesh SNOW_MESHES[] = {
	{ "sky", ROOM_AS_IS, "BG_sky", 0, { 0 }, { 0 } },
};

/* The Forest (mapB), the Field (mapF) and the Burning Forest (mapK): one geometry, the Cave's walls
 * at half its height (their tops at 2 m), one picture of 8 squares by 4 in three colourings. Their
 * floor grass with clearings of earth two cells by two (the four corners of the picture's nine-patch
 * of earth in grass), or one of its squares and large pictures; their top grass lit by the light map,
 * dark under what stands there: a tree's shade as dark as the game's canopy out to its core, so the
 * floor and the top come out as dark on average as on the ten stock rooms read into layouts (within
 * 7 points of the game's light maps; with soft spots alone they were 30 to 40 brighter); trees on the
 * top, thickest a cell or two from the floor (measured on each tileset's ten stock rooms by how far
 * each solid cell is from the floor: the Forest's 547 trees,
 * the Field's 257 and its 454 fences, 34 cows, the Burning Forest's 469 trees and 142 burnt ones),
 * rocks, grass and flowers on the floor, stumps on the top behind the walls; the sky under the room,
 * the Burning Forest's fire over it. */
static const struct weighted FOREST_GRASS[] = { { 1, 3, 1 } };

static const struct tile FOREST_FLOORS[] = {
	{ "grass", TILE_MIX_LARGE, 0, 0, 0, 0, FOREST_GRASS, COUNT(FOREST_GRASS), 450, true },
	{ "lawn", TILE_ONE, 1, 3 },
	{ "clearing", TILE_NINE, 0, 0 },
	{ "grassy-earth", TILE_LARGE, 3, 0 },
	{ "earth", TILE_LARGE, 6, 0 },
};

static const struct tile FIELD_FLOORS[] = {
	{ "grass", TILE_MIX_LARGE, 0, 0, 0, 0, FOREST_GRASS, COUNT(FOREST_GRASS), 700, true },
	{ "lawn", TILE_ONE, 1, 3 },
	{ "clearing", TILE_NINE, 0, 0 },
	{ "grassy-earth", TILE_LARGE, 3, 0 },
	{ "earth", TILE_LARGE, 6, 0 },
	{ "gravel", TILE_ONE, 6, 3 },
};

/* the forests' small things, the stock rooms' copies on the floor (rocks a dark spot under them) */
#define FOREST_SMALL \
	{ "rock", PROP_FREE, { "rockA" }, 1, 106.85f, 108.36f, 'N', false, { { 0 } }, 0, 1.40f, 2.0f, 0.8f }, \
	{ "grass", PROP_FREE, { "kusaA(both)" }, 1, 110.64f, 96.42f, 'N', false, { { 0 } }, 0, 1.38f, 0 }, \
	{ "flower", PROP_FREE, { "flower" }, 1, 123.53f, 140.83f, 'N', false, { { 0 } }, 0, 1.56f, 0 }

static const struct prop_kind FOREST_PROPS[] = {
	FOREST_SMALL,
	{ "stump", PROP_FREE, { "kirikabu" }, 1, 56.62f, 123.50f, 'N', false, { { 0 } }, 0, 2.41f, 2.2f, 0.6f, 0, false, 2.0f },
	{ "tree", PROP_FREE, { "treeA" }, 1, 102.83f, 122.05f, 'N', false, { { 0 } }, 0, 17.87f, 12.5f, 0.88f, 4.5f, true, 2.0f },
};

static const struct prop_kind FIELD_PROPS[] = {
	FOREST_SMALL,
	{ "stump", PROP_FREE, { "kirikabu" }, 1, 133.97f, 111.63f, 'N', false, { { 0 } }, 0, 2.99f, 2.2f, 0.6f, 0, false, 2.0f },
	{ "tree", PROP_FREE, { "treeA" }, 1, 124.47f, 119.74f, 'N', false, { { 0 } }, 0, 10.23f, 7.2f, 0.85f, 3.0f, true, 2.0f },
	{ "tree-2", PROP_FREE, { "treeB" }, 1, 94.24f, 121.82f, 'N', false, { { 0 } }, 0, 10.23f, 7.2f, 0.85f, 3.0f, true, 2.0f },
	{ "fence", PROP_FREE, { "sakuA" }, 1, 113.38f, 97.70f, 'N', false, { { 0 } }, 0, 4.97f, 0, 0, 0, true, 2.0f },
	{ "cow", PROP_FREE, { "usi" }, 1, 58.40f, 101.83f, 'N', false, { { 0 } }, 0, 5.38f, 4.5f, 0.85f, 1.0f, true, 2.0f },
	{ "house", PROP_FREE, { "yamagoya" }, 1, 78.01f, 77.50f, 'N', false, { { 0 } }, 0, 23.88f, 13.0f, 0.95f, 7.0f, true, 2.0f },
	{ "silo", PROP_FREE, { "gyuusyaB" }, 1, 102.58f, 137.76f, 'N', false, { { 0 } }, 0, 11.69f, 7.0f, 0.95f, 3.8f, true, 2.0f },
};

static const struct prop_kind BURNING_FOREST_PROPS[] = {
	FOREST_SMALL,
	{ "stump", PROP_FREE, { "kirikabu" }, 1, 56.62f, 123.50f, 'N', false, { { 0 } }, 0, 2.41f, 2.2f, 0.6f, 0, false, 2.0f },
	{ "tree", PROP_FREE, { "treeA" }, 1, 95.80f, 119.55f, 'N', false, { { 0 } }, 0, 13.19f, 10.5f, 0.88f, 4.0f, true, 2.0f },
	{ "burnt-tree", PROP_FREE, { "touboku(both)" }, 1, 90.24f, 76.06f, 'N', false, { { 0 } }, 0, 14.16f, 6.0f, 0.6f, 2.0f, true,
	  2.0f },
};

/* the floor's rocks (by a wall most often, as large as the copy or from two thirds of it to half again
 * more), grass tufts and flowers, the stumps on the top behind the walls */
#define FOREST_ROCKS { "rock", 240, SCATTER_FLOOR, 600, 0.6f, 2.8f, -0.8f, 1.8f, SIZE_ALIKE, 400, 0.65f, 1.6f, 50 }
#define FOREST_TUFTS { "grass", 280, SCATTER_FLOOR, 850, 0.6f, 2.8f, -0.6f, 2.0f, SIZE_ALIKE, 600, 0.8f, 1.75f, 70 }
#define FOREST_FLOWERS { "flower", 20, SCATTER_FLOOR, 900, 0.6f, 2.8f, -0.3f, 1.3f, SIZE_ALIKE, 600, 0.8f, 1.15f, 90 }

static const struct scatter FOREST_SCATTERS[] = {
	FOREST_ROCKS, FOREST_TUFTS, FOREST_FLOWERS,
	{ "stump", 20, SCATTER_WALLS, 1000, 0.6f, 2.8f, -2.0f, -1.8f, SIZE_ALIKE, 1000, 1, 1, 100, true },
	{ "tree", 0, SCATTER_TOP, 0, 0, 0, 0, 0, SIZE_ACROSS, 0, 0.49f, 1.55f, 110, false, false,
	  { 56, 167, 87, 42, 42, 30 }, 7.5f },
};

static const struct scatter FIELD_SCATTERS[] = {
	{ "fence", 380, SCATTER_WALLS, 1000, 1.5f, 1.0f, -2.4f, -2.0f, SIZE_ALIKE, 1000, 1, 1, 170, true, true },
	{ "rock", 140, SCATTER_FLOOR, 600, 0.6f, 2.8f, -0.8f, 1.8f, SIZE_ALIKE, 400, 0.65f, 1.6f, 50 },
	{ "grass", 180, SCATTER_FLOOR, 850, 0.6f, 2.8f, -0.6f, 2.0f, SIZE_ALIKE, 600, 0.8f, 1.75f, 70 },
	FOREST_FLOWERS,
	{ "tree", 0, SCATTER_TOP, 0, 0, 0, 0, 0, SIZE_ACROSS, 0, 0.69f, 1.4f, 110, false, false,
	  { 23, 21, 22, 15, 12, 6 }, 8.5f },
	{ "tree-2", 0, SCATTER_TOP, 0, 0, 0, 0, 0, SIZE_ACROSS, 0, 0.72f, 1.29f, 115, false, false, { 1, 25, 20, 11, 5, 2 }, 8.5f },
	{ "cow", 0, SCATTER_TOP, 0, 0, 0, 0, 0, SIZE_ALIKE, 1000, 1, 1, 160, false, false, { 0, 8, 13, 7, 6, 0 } },
	{ "rock", 0, SCATTER_TOP, 0, 0, 0, 0, 0, SIZE_ALIKE, 400, 0.65f, 1.6f, 130, false, false, { 120, 124, 44, 13, 7, 0 } },
	{ "grass", 0, SCATTER_TOP, 0, 0, 0, 0, 0, SIZE_ALIKE, 600, 0.8f, 1.75f, 140, false, false, { 180, 150, 28, 23, 1, 0 } },
	{ "stump", 0, SCATTER_TOP, 0, 0, 0, 0, 0, SIZE_ALIKE, 1000, 1, 1, 150, false, false, { 13, 13, 14, 5, 0, 2 } },
};

static const struct scatter BURNING_FOREST_SCATTERS[] = {
	FOREST_ROCKS, FOREST_TUFTS, FOREST_FLOWERS,
	{ "stump", 20, SCATTER_WALLS, 1000, 0.6f, 2.8f, -2.0f, -1.8f, SIZE_ALIKE, 1000, 1, 1, 100, true },
	{ "tree", 0, SCATTER_TOP, 0, 0, 0, 0, 0, SIZE_ACROSS, 0, 0.66f, 1.6f, 110, false, false,
	  { 56, 128, 65, 42, 41, 34 }, 6.5f },
	{ "burnt-tree", 0, SCATTER_TOP, 0, 0, 0, 0, 0, SIZE_ACROSS, 0, 0.75f, 1.08f, 120, false, false,
	  { 12, 54, 39, 6, 0, 0 }, 6.5f },
};

static const struct room_mesh FOREST_MESHES[] = {
	{ "sky", ROOM_AS_IS, "BG_sky", 0, { 0 }, { 0 } },
};

static const struct room_mesh BURNING_FOREST_MESHES[] = {
	{ "sky", ROOM_AS_IS, "BG_sky", 0, { 0 }, { 0 } },
	{ "fire", ROOM_AS_IS, "ef(alpha)", 0, { 0 }, { 0 }, true },
	{ "fire", ROOM_AS_IS, "ef(alpha)001", 0, { 0 }, { 0 }, true },
};

/* The Waterside (mapN): the forests' picture of 8 squares by 4 in its own colouring, the Cave's rough
 * walls at three quarters of its height (their tops at 3 m), its floor a stream's dark bed under two
 * sheets of water 1.4 and 1.5 m over it, which the party wades at 1.3 m, the bed going on past each
 * exit to the room's square's edge; its banks' grass and earth on the top. On its ten stock rooms'
 * 1515 floor cells and 7517 solid cells of the square: rocks, grass and lotus leaves on the floor
 * (most by the walls; the leaves on the water), wooden piles in the banks behind the walls, the
 * grass, daffodils, rocks, two kinds of trees and fireflies on the top (by how far from the floor),
 * fireflies over the water too; the sky under the room. */
static const struct tile WATERSIDE_FLOORS[] = {
	{ "bed", TILE_ONE, 6, 3 },
	{ "earth", TILE_LARGE, 6, 0 },
	{ "grassy-earth", TILE_LARGE, 3, 0 },
	{ "lawn", TILE_ONE, 1, 3 },
	{ "clearing", TILE_NINE, 0, 0 },
};

static const struct prop_kind WATERSIDE_PROPS[] = {
	{ "rock", PROP_FREE, { "rockA" }, 1, 99.10f, 69.74f, 'N', false, { { 0 } }, 0, 1.43f, 2.0f, 0.8f },
	{ "grass", PROP_FREE, { "kusaA(both)" }, 1, 90.52f, 87.37f, 'N', false, { { 0 } }, 0, 2.50f, 0, 0, 0, false, 3.0f },
	{ "lotus", PROP_FREE, { "hasuA" }, 1, 102.40f, 89.73f, 'N', false, { { 0 } }, 0, 1.65f },
	{ "pile", PROP_FREE, { "kui" }, 1, 148.32f, 92.89f, 'N', false, { { 0 } }, 0, 0.71f },
	{ "daffodils", PROP_FREE, { "suisennA(both)" }, 1, 95.56f, 71.09f, 'N', false, { { 0 } }, 0, 2.74f, 0, 0, 0, true, 3.0f },
	{ "firefly", PROP_FREE, { "hotaru(alpha)" }, 1, 54.44f, 105.56f, 'N', false, { { 0 } }, 0, 0.68f, 0, 0, 0, false, 3.0f },
	{ "firefly-2", PROP_FREE, { "hotaruC(alpha)" }, 1, 66.65f, 93.24f, 'N', false, { { 0 } }, 0, 0.66f, 0, 0, 0, false, 3.0f },
	{ "tree", PROP_FREE, { "treeA" }, 1, 63.82f, 126.20f, 'N', false, { { 0 } }, 0, 10.52f, 7.4f, 0.88f, 2.6f, true, 3.0f },
	{ "tree-2", PROP_FREE, { "treeB" }, 1, 96.52f, 84.84f, 'N', false, { { 0 } }, 0, 10.23f, 7.2f, 0.88f, 2.5f, true, 3.0f },
};

static const struct scatter WATERSIDE_SCATTERS[] = {
	{ "rock", 255, SCATTER_FLOOR, 700, 0.6f, 2.8f, -0.8f, 2.6f, SIZE_ALIKE, 400, 0.65f, 1.6f, 50 },
	{ "grass", 635, SCATTER_FLOOR, 850, 0.6f, 2.8f, -0.8f, 2.8f, SIZE_ALIKE, 600, 0.6f, 1.6f, 70 },
	{ "lotus", 660, SCATTER_FLOOR, 800, 0.6f, 2.8f, -0.3f, 3.0f, SIZE_ALIKE, 300, 0.3f, 2.2f, 180 },
	{ "firefly", 37, SCATTER_FLOOR, 600, 0.6f, 2.8f, 0.0f, 2.8f, SIZE_ALIKE, 1000, 1, 1, 230 },
	{ "firefly-2", 49, SCATTER_FLOOR, 600, 0.6f, 2.8f, 0.0f, 2.8f, SIZE_ALIKE, 1000, 1, 1, 240 },
	{ "pile", 310, SCATTER_WALLS, 1000, 0.4f, 3.2f, -2.4f, 2.25f, SIZE_ALIKE, 500, 0.6f, 1.5f, 200 },
	{ "rock", 0, SCATTER_TOP, 0, 0, 0, 0, 0, SIZE_ALIKE, 400, 0.65f, 1.6f, 130, false, false, { 60, 124, 43, 11, 7, 0 } },
	{ "grass", 0, SCATTER_TOP, 0, 0, 0, 0, 0, SIZE_ALIKE, 600, 0.6f, 1.6f, 140, false, false,
	  { 640, 692, 174, 44, 15, 5 } },
	{ "daffodils", 0, SCATTER_TOP, 0, 0, 0, 0, 0, SIZE_ALIKE, 600, 0.55f, 1.5f, 190, false, false,
	  { 203, 247, 43, 13, 8, 3 } },
	{ "firefly", 0, SCATTER_TOP, 0, 0, 0, 0, 0, SIZE_ALIKE, 1000, 1, 1, 210, false, false, { 149, 151, 23, 6, 4, 1 } },
	{ "firefly-2", 0, SCATTER_TOP, 0, 0, 0, 0, 0, SIZE_ALIKE, 1000, 1, 1, 220, false, false, { 197, 199, 31, 7, 6, 1 } },
	{ "tree", 0, SCATTER_TOP, 0, 0, 0, 0, 0, SIZE_ACROSS, 0, 0.62f, 1.45f, 110, false, false, { 5, 27, 45, 32, 11, 8 },
	  7.5f },
	{ "tree-2", 0, SCATTER_TOP, 0, 0, 0, 0, 0, SIZE_ACROSS, 0, 0.66f, 1.33f, 115, false, false, { 3, 33, 34, 13, 3, 4 },
	  7.5f },
};

/* The Waterside's water thins out toward its banks: over its ten stock rooms the water's alpha 0.92 at
 * 2 m into the floor from its outline, 0.79 at 1.5, 0.51 at 1, 0.20 at 0.5 and 0.13 on the line (0 to
 * 0.06 past it); a sheet's alpha from 0 at 0.1 m in to 1 at 2.1 m (0.95, 0.70, 0.45, 0.20 and 0). */
#define WATERSIDE_FADE 2.0f
#define FADE_INSET 0.1f

static const struct room_mesh WATERSIDE_MESHES[] = {
	{ "water", ROOM_SHEET, "waterA(alpha)", 1.37f, { 0.04151f, 0.04144f, -7.5085f }, { 0.04144f, -0.04149f, 0.5160f }, false,
	  WATERSIDE_FADE },
	{ "water", ROOM_SHEET, "waterB(alpha)", 1.47f, { 0.04145f, -0.04147f, 0.3586f }, { -0.04151f, -0.04142f, 8.8810f }, false,
	  WATERSIDE_FADE },
	{ "sky", ROOM_AS_IS, "BG_sky", 0, { 0 }, { 0 } },
};

/* The Mountain (mapG): a plateau in the sky. Its floor grass with patches of earth two cells by two
 * (the corners of the picture's nine-patch of earth in grass) over most of it, its inner corners moved
 * about half a metre; the solid cells round it whose region reaches the room's square's edge drop
 * away, a cliff of rock from the floor's edge down to about 3.8 m under it and a mist under the cliff
 * down to 8 m under the floor, fading out, the sky far under the room; the solid cells the floor closes in rise as rock,
 * 5.6 m high, its lower tier and its upper of two squares, grass on its top. Measured on its ten
 * stock rooms: the cliffs' edges and bottoms at each corner of the floor's outline (their means,
 * spreads and correlations), the rock's walls, the light; rocks, grass and a stump now and then on the
 * floor, fences and trees on the cliffs' rims. */
static const struct weighted MOUNTAIN_GRASS[] = { { 0, 5, 183 }, { 2, 3, 78 }, { 2, 4, 70 } };
static const struct weighted MOUNTAIN_TRODDEN[] = {
	{ 0, 3, 1 }, { 1, 3, 1 }, { 2, 3, 1 }, { 0, 4, 1 }, { 1, 4, 1 }, { 2, 4, 1 },
};

static const struct tile MOUNTAIN_FLOORS[] = {
	{ "grass", TILE_MIX_LARGE, 0, 0, 0, 0, MOUNTAIN_GRASS, COUNT(MOUNTAIN_GRASS), 800, true },
	{ "lawn", TILE_ONE, 0, 5 },
	{ "clearing", TILE_NINE, 0, 0 },
	{ "earth", TILE_ONE, 1, 1 },
	{ "trodden", TILE_MIX, 0, 0, 0, 0, MOUNTAIN_TRODDEN, COUNT(MOUNTAIN_TRODDEN) },
};

static const struct prop_kind MOUNTAIN_PROPS[] = {
	{ "rock", PROP_FREE, { "rockA" }, 1, 90.82f, 63.72f, 'N', false, { { 0 } }, 0, 1.25f, 1.2f, 0.5f },
	{ "grass", PROP_FREE, { "kusaA(both)" }, 1, 124.46f, 82.74f, 'N', false, { { 0 } }, 0, 1.77f },
	{ "stump", PROP_FREE, { "kirikabu" }, 1, 107.78f, 60.87f, 'N', false, { { 0 } }, 0, 1.74f, 1.0f, 0.5f },
	{ "fence", PROP_FREE, { "sakuA" }, 1, 113.46f, 96.63f, 'N', false, { { 0 } }, 0, 4.97f },
	{ "tree", PROP_FREE, { "treeC" }, 1, 109.59f, 98.65f, 'N', false, { { 0 } }, 0, 7.36f, 2.5f, 0.5f, 0.5f },
};

static const struct scatter MOUNTAIN_SCATTERS[] = {
	{ "rock", 390, SCATTER_FLOOR, 700, 0.6f, 2.8f, -1.4f, 3.2f, SIZE_ALIKE, 400, 0.65f, 1.6f, 50 },
	{ "grass", 590, SCATTER_FLOOR, 800, 0.6f, 2.8f, -1.4f, 3.0f, SIZE_ALIKE, 600, 0.7f, 1.6f, 70 },
	{ "stump", 18, SCATTER_FLOOR, 900, 0.6f, 2.8f, -1.0f, 1.6f, SIZE_ALIKE, 1000, 1, 1, 100 },
	{ "fence", 350, SCATTER_WALLS, 1000, 1.5f, 1.0f, -1.2f, 1.0f, SIZE_ALIKE, 1000, 1, 1, 170, false, true, { 0 }, 0, true },
	{ "tree", 180, SCATTER_WALLS, 1000, 0.4f, 3.2f, -1.4f, 2.4f, SIZE_ACROSS, 0, 0.78f, 1.12f, 110, false, false, { 0 },
	  6.0f, true },
};

static const struct room_mesh MOUNTAIN_MESHES[] = {
	{ "sky", ROOM_AS_IS, "sky(alpha)", 0, { 0 }, { 0 } },
	{ "mist", ROOM_DROP, "suso(alpha)", -8.0f, { 3 }, { 2 } },
};

/* The Mountain's rock (the cells the floor closes in), over its ten stock rooms' straight, outer and
 * inner corners: the Cave's spreads and correlations, its own means. */
static const struct rough MOUNTAIN_ROCK = {
	.mid = 0.51f, .mid_spread = 0.097f,
	.straight = { { { 0.26f, 0.46f }, { 1.15f, 0.67f }, { 2.06f, 0.63f } }, 0.73f, 0.78f, 0.67f },
	.outer = { { { -0.73f, 0.69f }, { 0.14f, 0.89f }, { 0.99f, 0.96f } }, 0.78f, 0.81f, 0.75f },
	.inner = { { { 1.43f, 0.57f }, { 2.54f, 0.75f }, { 3.45f, 0.70f } }, 0.51f, 0.70f, 0.63f },
	.along = 0.75f, .corner_along = 0.6f,
};

/* Its cliffs: the edge (tier 0) and the bottom (tier 2) into the open sky at each kind of corner, with
 * the correlation of the two (ft); the middle is on the line between them. */
static const struct rough MOUNTAIN_DROP = {
	.mid = 0.5f,
	.straight = { { { 1.57f, 0.75f }, { 2.75f, 0 }, { 3.93f, 1.06f } }, 0, 0, 0.63f },
	.outer = { { { 0.28f, 0.85f }, { 1.38f, 0 }, { 2.49f, 1.14f } }, 0, 0, 0.72f },
	.inner = { { { 3.09f, 0.86f }, { 3.98f, 0 }, { 4.88f, 0.84f } }, 0, 0, 0.49f },
	.along = 0.75f, .corner_along = 0.6f,
};

static const struct rough CAVE_ROUGH = {
	.mid = 0.5f, .mid_spread = 0.097f,
	/* over the Cave's ten stock rooms (the Forest's and the Snow's the same): each kind's foot, middle
	 * and top into the rock along its way, their spreads and correlations */
	.straight = { { { 0.35f, 0.56f }, { 0.93f, 0.74f }, { 1.66f, 0.76f } }, 0.73f, 0.78f, 0.67f },
	.outer = { { { -0.63f, 0.69f }, { 0.03f, 0.89f }, { 0.86f, 0.96f } }, 0.78f, 0.81f, 0.75f },
	.inner = { { { 1.67f, 0.57f }, { 2.48f, 0.75f }, { 3.25f, 0.70f } }, 0.51f, 0.70f, 0.63f },
	.along = 0.75f, .corner_along = 0.6f,
};

#define CASTLE_WALL .wall_left = { 3, 0 }, .wall_mid = { 3, 0 }, .wall_right = { 3, 0 }, .wall_one = { 3, 0 }
#define MALGRID_WALL .wall_left = { 0, 3 }, .wall_mid = { 1, 3 }, .wall_right = { 2, 3 }, .wall_one = { 3, 3 }
#define MALGRID_SKIN(nm, k, dir) \
	.name = nm, .kind = k, .folder = "Data\\PolyData\\Map\\" dir, .picture = "mapO_base.png", .material = "baseA", \
	.pic_w = 512, .pic_h = 512, .tile_px = 128, .inset_px = 1, .height = 4.0f, .walk_y = 0.0557f, \
	.floors = MALGRID_FLOORS, .nfloors = COUNT(MALGRID_FLOORS), MALGRID_WALL, .top = { 1, 2 }, .skirt = { 1, 3 }, \
	.corner = 0.4f, .props = MALGRID_PROPS, .nprops = COUNT(MALGRID_PROPS)
#define FOREST_SKIN(nm, k, dir, pic) \
	.name = nm, .kind = k, .folder = "Data\\PolyData\\Map\\" dir, .picture = pic, .material = "baseA", \
	.pic_w = 1024, .pic_h = 512, .tile_px = 128, .inset_px = 1, .height = 2.0f, .walk_y = 0.0557f, \
	.wall_left = { 5, 3 }, .wall_mid = { 5, 3 }, .wall_right = { 5, 3 }, .wall_one = { 5, 3 }, \
	.top = { 1, 3 }, .skirt = { 5, 0 }, .top_map = true, .skirt_down = 4.0f, .corner = 0.3f, .rough = &CAVE_ROUGH

/* Measured on each tileset's ten stock rooms by scripts (the light's colours on the game's light
 * maps and walls, the squares on the game's floors and walls, the props' meshes in news01). */
static const struct skin SKINS[] = {
	{
		.name = "castle", .kind = 5,
		.folder = "Data\\PolyData\\Map\\mapE_news01", .picture = "mapE_base.png", .material = "baseA",
		.pic_w = 512, .pic_h = 512, .tile_px = 128, .inset_px = 1,
		.height = 4.0f, .walk_y = 0.0557f,
		.floors = CASTLE_FLOORS, .nfloors = COUNT(CASTLE_FLOORS),
		CASTLE_WALL, .top = { 3, 2 }, .skirt = { 3, 0 },
		.light_wall = { 164, 139, 99 }, .light_open = { 240, 232, 218 },
		.wall_foot = { 159, 134, 93 }, .wall_top = { 227, 217, 199 }, .rim = { 225, 214, 196 },
		.corner = 0.4f,
		.props = CASTLE_PROPS, .nprops = COUNT(CASTLE_PROPS),
		.stairs_folder = "Data\\PolyData\\Map\\mapE_0c", .stairs_mesh = "staier", .stairs_e = 80.0f,
		.stairs_n = 60.0f, .stairs_rise = 'E',
	},
	{
		MALGRID_SKIN("malgrid", 14, "mapO_news01"),
		.light_wall = { 157, 138, 105 }, .light_open = { 206, 193, 172 },
		.wall_foot = { 120, 96, 55 }, .wall_top = { 226, 217, 204 }, .rim = { 225, 217, 203 },
	},
	{
		MALGRID_SKIN("malgrid-x", 20, "mapOb_news01"),
		.light_wall = { 157, 138, 105 }, .light_open = { 206, 193, 172 },
		.wall_foot = { 120, 96, 55 }, .wall_top = { 226, 217, 204 }, .rim = { 225, 217, 203 },
	},
	{
		MALGRID_SKIN("malgrid-x-deep", 21, "mapOc_news01"),
		.light_wall = { 105, 146, 157 }, .light_open = { 172, 199, 206 },
		.wall_foot = { 55, 107, 120 }, .wall_top = { 204, 221, 225 }, .rim = { 203, 221, 225 },
	},
	{
		.name = "building", .kind = 3,
		.folder = "Data\\PolyData\\Map\\mapC_news01", .picture = "mapC_base.png", .material = "baseA",
		.pic_w = 512, .pic_h = 1024, .tile_px = 128, .inset_px = 1,
		.height = 4.0f, .walk_y = 0.0557f,
		.floors = BUILDING_FLOORS, .nfloors = COUNT(BUILDING_FLOORS),
		CASTLE_WALL, .top = { 0, 3 }, .skirt = { 3, 0 },
		.light_wall = { 153, 141, 125 }, .light_open = { 227, 220, 214 },
		.wall_foot = { 134, 122, 103 }, .wall_top = { 237, 232, 227 }, .rim = { 233, 228, 224 },
		.corner = 0.4f,
		.props = BUILDING_PROPS, .nprops = COUNT(BUILDING_PROPS),
	},
	{
		.name = "cave", .kind = 1,
		.folder = "Data\\PolyData\\Map\\mapA_news01", .picture = "yuka_mapA.png", .material = "baseA",
		.pic_w = 512, .pic_h = 512, .tile_px = 128, .inset_px = 1,
		.height = 4.0f, .walk_y = 0.0557f,
		.floors = CAVE_FLOORS, .nfloors = COUNT(CAVE_FLOORS),
		.wall_left = { 0, 1 }, .wall_mid = { 0, 1 }, .wall_right = { 0, 1 }, .wall_one = { 0, 1 },
		.top = { 1, 1 }, .skirt = { 1, 1 },
		.light_wall = { 146, 165, 176 }, .light_open = { 187, 208, 214 },
		.wall_foot = { 91, 113, 129 }, .wall_top = { 153, 173, 182 }, .rim = { 186, 203, 209 },
		.light_foot = { 100, 123, 135 }, .foot_core = 0.0f, .foot_reach = 1.35f,
		.corner = 0.3f,
		.props = CAVE_PROPS, .nprops = COUNT(CAVE_PROPS),
		.rough = &CAVE_ROUGH, .scatters = CAVE_SCATTERS, .nscatters = COUNT(CAVE_SCATTERS),
	},
	{
		.name = "water-cave", .kind = 9,
		.folder = "Data\\PolyData\\Map\\mapJ_news01", .picture = "mapJ_base.png", .material = "baseA",
		.pic_w = 512, .pic_h = 512, .tile_px = 128, .inset_px = 1,
		.height = 4.0f, .walk_y = 0.0557f,
		.floors = WATER_CAVE_FLOORS, .nfloors = COUNT(WATER_CAVE_FLOORS),
		.wall_left = { 2, 2 }, .wall_mid = { 2, 2 }, .wall_right = { 2, 2 }, .wall_one = { 2, 2 },
		.top = { 3, 3 }, .skirt = { 3, 3 }, .has_top_near = true, .top_near = { 1, 1 },
		.light_wall = { 137, 157, 168 }, .light_open = { 177, 201, 206 },
		.wall_foot = { 75, 95, 114 }, .wall_top = { 150, 170, 179 }, .rim = { 185, 203, 208 },
		.light_foot = { 87, 109, 125 }, .foot_core = 0.2f, .foot_reach = 1.75f,
		.corner = 0.3f,
		.props = WATER_CAVE_PROPS, .nprops = COUNT(WATER_CAVE_PROPS),
		.rough = &CAVE_ROUGH, .scatters = WATER_CAVE_SCATTERS, .nscatters = COUNT(WATER_CAVE_SCATTERS),
		.room_meshes = WATER_CAVE_MESHES, .nroom_meshes = COUNT(WATER_CAVE_MESHES),
	},
	{
		.name = "snow", .kind = 4,
		.folder = "Data\\PolyData\\Map\\mapD_news01", .picture = "mapD_base.png", .material = "baseA",
		.pic_w = 512, .pic_h = 512, .tile_px = 128, .inset_px = 1,
		.height = 4.0f, .walk_y = 0.0557f,
		.floors = SNOW_FLOORS, .nfloors = COUNT(SNOW_FLOORS),
		.wall_left = { 0, 1 }, .wall_mid = { 0, 1 }, .wall_right = { 0, 1 }, .wall_one = { 0, 1 },
		.top = { 0, 0 }, .skirt = { 0, 1 },
		.light_wall = { 183, 195, 207 }, .light_open = { 214, 222, 230 },
		.wall_foot = { 167, 184, 199 }, .wall_top = { 196, 207, 217 }, .rim = { 240, 243, 246 },
		.light_foot = { 175, 191, 204 }, .foot_core = 0.1f, .foot_reach = 1.35f,
		.top_lit = true, .skirt_lit = true, .skirt_light = { 201, 206, 219 },
		.corner = 0.3f,
		.props = SNOW_PROPS, .nprops = COUNT(SNOW_PROPS),
		.rough = &CAVE_ROUGH, .scatters = SNOW_SCATTERS, .nscatters = COUNT(SNOW_SCATTERS),
		.room_meshes = SNOW_MESHES, .nroom_meshes = COUNT(SNOW_MESHES),
	},
	{
		FOREST_SKIN("forest", 2, "mapB_news01", "mapB_base.png"),
		.floors = FOREST_FLOORS, .nfloors = COUNT(FOREST_FLOORS),
		.light_wall = { 148, 190, 168 }, .light_open = { 222, 246, 224 }, .top_light = { 230, 248, 238 },
		.shadow = { 30, 80, 70 },
		.wall_foot = { 55, 101, 87 }, .wall_top = { 170, 197, 185 }, .rim = { 224, 245, 234 },
		.light_foot = { 100, 159, 138 }, .foot_core = 0.1f, .foot_reach = 1.65f,
		.props = FOREST_PROPS, .nprops = COUNT(FOREST_PROPS),
		.scatters = FOREST_SCATTERS, .nscatters = COUNT(FOREST_SCATTERS),
		.room_meshes = FOREST_MESHES, .nroom_meshes = COUNT(FOREST_MESHES),
	},
	{
		FOREST_SKIN("field", 6, "mapF_news01", "mapF_base.png"),
		.floors = FIELD_FLOORS, .nfloors = COUNT(FIELD_FLOORS),
		.light_wall = { 167, 191, 154 }, .light_open = { 234, 244, 224 }, .top_light = { 255, 255, 252 },
		.shadow = { 30, 55, 25 },
		.wall_foot = { 101, 135, 90 }, .wall_top = { 213, 225, 206 }, .rim = { 252, 253, 250 },
		.light_foot = { 141, 174, 128 }, .foot_core = 0.1f, .foot_reach = 1.50f,
		.top_patches = 200, .top_patch = { 0, 0 },
		.props = FIELD_PROPS, .nprops = COUNT(FIELD_PROPS),
		.scatters = FIELD_SCATTERS, .nscatters = COUNT(FIELD_SCATTERS),
		.room_meshes = FOREST_MESHES, .nroom_meshes = COUNT(FOREST_MESHES),
	},
	{
		FOREST_SKIN("burning-forest", 10, "mapK_news01", "mapK_base.png"),
		.floors = FOREST_FLOORS, .nfloors = COUNT(FOREST_FLOORS),
		.light_wall = { 136, 180, 160 }, .light_open = { 217, 241, 223 }, .top_light = { 240, 254, 246 },
		.shadow = { 45, 95, 82 },
		.wall_foot = { 63, 108, 94 }, .wall_top = { 187, 209, 199 }, .rim = { 235, 252, 243 },
		.light_foot = { 105, 157, 138 }, .foot_core = 0.0f, .foot_reach = 1.35f,
		.props = BURNING_FOREST_PROPS, .nprops = COUNT(BURNING_FOREST_PROPS),
		.scatters = BURNING_FOREST_SCATTERS, .nscatters = COUNT(BURNING_FOREST_SCATTERS),
		.room_meshes = BURNING_FOREST_MESHES, .nroom_meshes = COUNT(BURNING_FOREST_MESHES),
	},
	{
		.name = "waterside", .kind = 13,
		.folder = "Data\\PolyData\\Map\\mapN_news01", .picture = "mapN_base.png", .material = "baseA",
		.pic_w = 1024, .pic_h = 512, .tile_px = 128, .inset_px = 1,
		.height = 3.0f, .walk_y = 1.3f,
		.floors = WATERSIDE_FLOORS, .nfloors = COUNT(WATERSIDE_FLOORS),
		.wall_left = { 5, 3 }, .wall_mid = { 5, 3 }, .wall_right = { 5, 3 }, .wall_one = { 5, 3 },
		.top = { 1, 3 }, .skirt = { 7, 3 }, .top_map = true, .skirt_down = 4.0f, .corner = 0.3f,
		.light_wall = { 137, 164, 123 }, .light_open = { 182, 203, 170 }, .top_light = { 228, 240, 218 },
		.shadow = { 30, 70, 40 },
		.wall_foot = { 95, 130, 87 }, .wall_top = { 201, 217, 191 }, .rim = { 217, 229, 212 },
		.light_foot = { 75, 110, 65 }, .foot_core = 0.1f, .foot_reach = 1.5f,
		.top_patches = 230, .top_patch = { 0, 0 },
		.props = WATERSIDE_PROPS, .nprops = COUNT(WATERSIDE_PROPS),
		.rough = &CAVE_ROUGH, .scatters = WATERSIDE_SCATTERS, .nscatters = COUNT(WATERSIDE_SCATTERS),
		.room_meshes = WATERSIDE_MESHES, .nroom_meshes = COUNT(WATERSIDE_MESHES),
		.stream = true,
	},
	{
		.name = "mountain", .kind = 7,
		.folder = "Data\\PolyData\\Map\\mapG_news01", .picture = "mapG_base.png", .material = "baseA",
		.pic_w = 512, .pic_h = 1024, .tile_px = 128, .inset_px = 1,
		.height = 5.58f, .walk_y = 0.0557f,
		.floors = MOUNTAIN_FLOORS, .nfloors = COUNT(MOUNTAIN_FLOORS),
		.wall_left = { 3, 1 }, .wall_mid = { 3, 1 }, .wall_right = { 3, 1 }, .wall_one = { 3, 1 },
		.has_wall_low = true, .wall_low = { 3, 3 }, .has_wall_middle = true, .wall_middle = { 133, 129, 68 },
		.top = { 0, 5 }, .skirt = { 3, 1 },
		.light_wall = { 192, 188, 145 }, .light_open = { 232, 228, 199 },
		.wall_foot = { 128, 124, 63 }, .wall_top = { 224, 218, 179 }, .rim = { 233, 228, 200 },
		.light_foot = { 127, 122, 61 }, .foot_core = 0.1f, .foot_reach = 1.35f,
		.top_lit = true, .corner = 0.3f, .jitter = 0.5f,
		.props = MOUNTAIN_PROPS, .nprops = COUNT(MOUNTAIN_PROPS),
		.rough = &MOUNTAIN_ROCK, .scatters = MOUNTAIN_SCATTERS, .nscatters = COUNT(MOUNTAIN_SCATTERS),
		.room_meshes = MOUNTAIN_MESHES, .nroom_meshes = COUNT(MOUNTAIN_MESHES),
		.drop = &MOUNTAIN_DROP, .drop_y = -3.84f, .drop_y_spread = 0.34f, .drop_dark = 0.41f,
		.drop_wall = { 3, 1 }, .drop_light = { 199, 193, 145 },
	},
};
#define NSKINS COUNT(SKINS)

const char *rq_layout_skin_name(int i)
{
	return i >= 0 && i < NSKINS ? SKINS[i].name : NULL;
}

static void skin_info(const struct skin *s, struct rq_layout_skin *out)
{
	memset(out, 0, sizeof *out);
	out->name = s->name;
	out->kind = s->kind;
	out->folder = s->folder;
	out->picture = s->picture;
	out->model = strrchr(s->folder, '\\') + 1;
	out->nfloors = s->nfloors;
	out->nprops = s->nprops;
	for (int k = 0; k < s->nprops; k++)
		out->mesh_props |= s->props[k].how != PROP_TILE;
	out->mesh_props |= s->nroom_meshes > 0;
	out->rough = s->rough != NULL;
	out->drop = s->drop != NULL;
	out->stream = s->stream;
	for (int k = 0; k < s->nroom_meshes; k++) {
		out->water |= s->room_meshes[k].how == ROOM_SHEET;
		out->sky |= s->room_meshes[k].how == ROOM_AS_IS;
	}
	out->stairs_folder = s->stairs_folder;
	out->stairs_model = s->stairs_folder ? strrchr(s->stairs_folder, '\\') + 1 : NULL;
}

bool rq_layout_skin(int i, struct rq_layout_skin *out)
{
	if (i < 0 || i >= NSKINS)
		return false;
	skin_info(&SKINS[i], out);
	return true;
}

static void floor_info(const struct skin *s, int k, struct rq_layout_tile_info *out)
{
	static const char *const PATTERNS[] = { "one", "patches", "checker", "mix", "stairs", "large", "mix-large" };
	const struct tile *t = &s->floors[k];
	out->name = t->name;
	out->pattern = PATTERNS[t->kind];
}

bool rq_layout_skin_floor(int i, int k, struct rq_layout_tile_info *out)
{
	if (i < 0 || i >= NSKINS || k < 0 || k >= SKINS[i].nfloors)
		return false;
	floor_info(&SKINS[i], k, out);
	return true;
}

static void prop_info(const struct skin *s, int k, struct rq_layout_prop_info *out)
{
	const struct prop_kind *p = &s->props[k];
	memset(out, 0, sizeof *out);
	out->name = p->name;
	out->mesh = p->how == PROP_MESH;
	out->free = p->how == PROP_FREE;
	out->width = p->how == PROP_TILE ? CELL * p->ntiles : p->width;
	out->faces = p->how == PROP_MESH ? 1 : p->how == PROP_FREE ? 0 : p->ntiles;
	out->light = p->torch;
	out->top = p->how == PROP_FREE && p->top;
	out->scattered = false;
	for (int r = 0; r < s->nscatters; r++)
		out->scattered |= !strcmp(s->scatters[r].prop, p->name);
}

bool rq_layout_skin_prop(int i, int k, struct rq_layout_prop_info *out)
{
	if (i < 0 || i >= NSKINS || k < 0 || k >= SKINS[i].nprops)
		return false;
	prop_info(&SKINS[i], k, out);
	return true;
}

/* ---- the layout ---- */

/* a cell's byte: 0 solid, else its character in the cells (its floor tile by tile_of) */
#define SOLID 0

struct light_map {
	float x0, n1;          /* the picture's west edge (m east) and north edge (m north) */
	float side;            /* its side in metres */
	int px;                /* in pixels */
};

/* A prop of the layout: its kind in the skin's list, its cell, the face it stands against and its
 * place along that face (m east on a north or south face, m north on an east or west face). */
struct placed {
	int kind;
	int x, z;
	char face;
	float shift;
	/* a standing prop: its place from its cell's middle (m east, m north), its sizes across and up
	 * against the copy's, its turn (radians, counterclockwise seen from above; turned says it has one),
	 * and whether it stands on the top (in a solid cell) */
	float off_e, off_n, across, up, yaw;
	bool turned, on_top;
};

/* The faces of a cell, as a wall square's override is kept: north, east, south, west. */
#define FACES "NESW"

struct torch {
	float e, n;            /* the pool's middle on the floor (m east, m north) */
};

/* A mesh standing on the floor (a free prop, the layout's or scattered): its kind in the skin's
 * list, its middle (m east, m north), its turn (radians, counterclockwise seen from above) and its
 * size across and up against the copy's. */
struct thing {
	int kind;
	float e, n, yaw, across, up;
	float base;            /* the ground under it (m): 0 on the floor, the top's height on the top */
};

/* A dark spot on the light map: its middle (m east, m north), its reach (m), how dark at its middle
 * and how far it stays that dark (m). */
struct shade {
	float e, n, r, d, core;
};

/* A piece of the skin's stairs: its south-west cell of the 2 by 2 it takes, the way it rises, its
 * foot's height and how much it rises (m). */
struct stairs {
	int x, z;
	char rise;
	float lo, height;
};

/* A floor cell's sides the walk mesh crosses (struct rq_layout's open), by FACES' order. */
#define OPEN_N 1
#define OPEN_E 2
#define OPEN_S 4
#define OPEN_W 8

/* A corner of a natural skin's rough walls the layout places by hand ("corners"): its grid corner, its
 * three points' places (m into the rock and along the wall from the corner), its place in the list. */
struct pin {
	int x, z;
	float into[3], along[3];
	int index;
};

struct own_skin;

struct rq_layout {
	const struct skin *skin;
	struct own_skin *own;         /* a skin file of the mod's own (skin points into it), NULL for RQ MOD's */
	const struct rq_layout_game *game;
	/* a natural skin's rough walls: how much they vary (the layout's "rough", 1 the game's), the draw's
	 * seed mixed into every hash (the layout's "seed", 0 none), the corners the layout places by hand
	 * and each grid corner's place among them (-1 none) */
	float rough;
	uint32_t seed, seed_mix;
	struct pin *pins;
	int npins;
	int16_t pin_at[CORNERS * CORNERS];
	uint8_t cells[GRID * GRID];   /* x + GRID * z */
	int8_t tile_of[128];          /* a cell's character -> its floor tile's place in the skin's list */
	struct square face_tile[GRID * GRID * 4];   /* a prop's wall square on a face, col -1 when none */
	/* the heights: a floor cell's ramp (the way it rises, 'N', 'E', 'S', 'W'; 0 flat), its corners'
	 * heights (south-west, south-east, north-east, north-west), its height (a ramp's low end's), the
	 * sides its walk mesh crosses, its piece of stairs (-1 none); a solid cell's top */
	char ramp[GRID * GRID];
	float ch[GRID * GRID][4];
	float base[GRID * GRID];
	uint8_t open[GRID * GRID];
	int16_t piece[GRID * GRID];
	float top[GRID * GRID];
	struct stairs *pieces;
	int npieces;
	struct placed *props;
	int nprops;
	struct torch *torches;
	int ntorches;
	/* the meshes standing on the floor (the layout's free props, then the scattered ones), the dark
	 * spots under them, whether the skin scatters its prop (the layout's "scatter"), a large floor
	 * picture's quarter on each cell (0 north-west, 1 north-east, 2 south-west, 3 south-east; -1 none) */
	struct thing *things;
	int nthings, nscattered;
	struct shade *shades;
	int nshades;
	bool scatter;
	int8_t quarter[GRID * GRID];
	int8_t top_quarter[GRID * GRID];  /* a top patch's quarter on each solid cell, as quarter's */
	int on_top;                       /* things standing on the top */
	char **images;                /* the game's pictures the props' materials name, in the file's order */
	char **image_folders;         /* and the folder each is in */
	char **image_alphas;          /* and the alpha map put into each one's alpha (NULL: none) */
	int nimages;
	int water_cells;              /* the cells under the skin's sheets of water */
	/* a skin with drops: the solid cells that drop away (1) and those that rise as rock (0); a skin
	 * with a stream: the cells of the stream past the exits (1 to 4, from the N, S, E or W exit), drawn
	 * as floor but not walked */
	uint8_t drop[GRID * GRID];
	uint8_t stream[GRID * GRID];
	int drop_cells, stream_cells;
	bool sky;                     /* the skin's sky copied under the room */
	int x0, z0, x1, z1;           /* the room's square */
	struct light_map light;
	struct rq_glb_marks marks;
	const struct rq_glb_marks *call; /* the call's markers while it builds (NULL: none), kept clear too */
	uint8_t *glb;
	size_t glb_size;
	struct rq_layout_info info;
};

static bool is_floor(const struct rq_layout *l, int x, int z)
{
	return x >= 0 && x < GRID && z >= 0 && z < GRID && l->cells[x + GRID * z] != SOLID;
}

/* A floor cell the party walks on: not a stream's past an exit. */
static bool is_walk(const struct rq_layout *l, int x, int z)
{
	return is_floor(l, x, z) && !l->stream[x + GRID * z];
}

/* A solid cell that drops away (outside the grid too). */
static bool is_drop(const struct rq_layout *l, int x, int z)
{
	if (x < 0 || x >= GRID || z < 0 || z >= GRID)
		return l->skin->drop != NULL;
	return l->cells[x + GRID * z] == SOLID && l->drop[x + GRID * z];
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

static const char *const KEYS[] = { "$schema", "skin", "at", "cells", "levels", "tiles", "props", "scatter", "rough",
                                    "seed", "corners", "start", "exits", "spots", "wide" };

/* ---- a skin file of a mod's own ---- */

/* A folder of the skin file's own in the layout's lists of pictures: MOD_FOLDER and its model's number
 * ("\x01" "0"), where the game's are folders of its archive ("Data\\PolyData\\Map\\mapE_news01"). */
#define MOD_FOLDER '\x01'

/* A file of the mod's folder the room keeps: a skin's picture's bytes, decoded at each load, or a
 * props' model opened by RQ MOD's model reader, whose pictures are decoded at each load; shared by
 * the layout and the room's picture makers, which outlive the layout. */
struct mod_src {
	int refs;
	char *path;            /* from the mod's folder */
	uint8_t *bytes;
	size_t size;
	struct rq_glb *glb;
	struct pol *pol;       /* the model's meshes while the layout builds */
};

static struct mod_src *src_keep(struct mod_src *s)
{
	if (s)
		s->refs++;
	return s;
}

static void src_drop(struct mod_src *s)
{
	if (!s || --s->refs > 0)
		return;
	if (s->pol)
		pol_free(s->pol);
	if (s->glb)
		rq_glb_free(s->glb);
	free(s->bytes);
	free(s->path);
	free(s);
}

#define OWN_FLOORS 32
#define OWN_MIX 16
#define OWN_PROPS 16
#define OWN_MODELS 8
#define OWN_NAME 32
/* The skin file's own picture: each square at least this many pixels across. */
#define OWN_SQUARE_MIN 16

/* A skin file: its base's skin with what the file gives in its place, the arrays its skin points to. */
struct own_skin {
	struct skin s;
	char path[256];               /* the skin file's, from the mod's folder */
	char picture[256];            /* its picture's, likewise ("" for its base's) */
	struct tile floors[OWN_FLOORS];
	char floor_names[OWN_FLOORS][OWN_NAME + 1];
	struct weighted mixes[OWN_FLOORS][OWN_MIX];
	struct prop_kind props[OWN_PROPS];
	char prop_names[OWN_PROPS][OWN_NAME + 1];
	char prop_meshes[OWN_PROPS][64];
	int own_props;
	struct mod_src *picture_src;
	struct mod_src *models[OWN_MODELS];
	int nmodels;
};

static void own_skin_free(struct own_skin *o)
{
	if (!o)
		return;
	src_drop(o->picture_src);
	for (int i = 0; i < o->nmodels; i++)
		src_drop(o->models[i]);
	free(o);
}

/* A problem of the skin file, its path first. */
static void skin_problem(struct ctx *c, const struct own_skin *o, bool error, const char *what, const char *fmt, ...)
{
	char text[700];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(text, sizeof text, fmt, ap);
	va_end(ap);
	problem(c, error, what, "the skin %s: %s", o->path, text);
}

/* A path of the mod's folder as a skin gives it: its parts between '/' (or '\'), none empty, "." or
 * "..", no drive and no ':'. The path with '/' in out. */
static bool mod_path_ok(const char *p, char *out, size_t n)
{
	size_t len = strlen(p);
	if (!len || len >= n || len > 200 || p[0] == '/' || p[0] == '\\' || strchr(p, ':'))
		return false;
	for (size_t i = 0; i <= len; i++)
		out[i] = p[i] == '\\' ? '/' : p[i];
	const char *part = out;
	for (;;) {
		const char *end = strchr(part, '/');
		size_t pl = end ? (size_t)(end - part) : strlen(part);
		if (!pl || (pl == 1 && part[0] == '.') || (pl == 2 && part[0] == '.' && part[1] == '.'))
			return false;
		for (size_t i = 0; i < pl; i++) {
			if ((unsigned char)part[i] < ' ')
				return false;
		}
		if (!end)
			return true;
		part = end + 1;
	}
}

static bool ends_with(const char *s, const char *tail)
{
	size_t a = strlen(s), b = strlen(tail);
	if (a < b)
		return false;
	for (size_t i = 0; i < b; i++) {
		char x = s[a - b + i], y = tail[i];
		if ((x >= 'A' && x <= 'Z' ? x + 32 : x) != y)
			return false;
	}
	return true;
}

/* A file beside the skin file: rel from its folder, as a path of the mod's folder in out. */
static bool beside(const struct own_skin *o, const char *rel, char *out, size_t n)
{
	char clean[256];
	if (!mod_path_ok(rel, clean, sizeof clean))
		return false;
	const char *slash = strrchr(o->path, '/');
	int dir = slash ? (int)(slash - o->path) : 0;
	int w = dir ? snprintf(out, n, "%.*s/%s", dir, o->path, clean) : snprintf(out, n, "%s", clean);
	return w > 0 && (size_t)w < n;
}

static bool own_name_ok(const char *s)
{
	size_t n = strlen(s);
	if (!n || n > OWN_NAME)
		return false;
	for (size_t i = 0; i < n; i++) {
		char ch = s[i];
		if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-'))
			return false;
	}
	return true;
}

/* A square of the skin's picture, [column, row] within its grid of cols by rows; w by h squares
 * from it (a nine-patch 3 by 3, a large picture 2 by 2) inside it too. */
static bool own_square(struct ctx *c, const struct own_skin *o, const cJSON *v, const char *field, int cols, int rows,
                       int w, int h, int *col, int *row)
{
	int x, y;
	if (!cJSON_IsArray(v) || cJSON_GetArraySize(v) != 2 || !json_int(cJSON_GetArrayItem(v, 0), &x) ||
	    !json_int(cJSON_GetArrayItem(v, 1), &y)) {
		skin_problem(c, o, true, "skins of another shape", "%s must be a square of its picture, [column, row] from 0 at "
		             "its top left", field);
		return false;
	}
	if (x < 0 || y < 0 || x + w > cols || y + h > rows) {
		if (w == 1 && h == 1)
			skin_problem(c, o, true, "squares outside the picture", "%s: [%d, %d] is outside its picture's %d by %d "
			             "squares (columns 0 to %d, rows 0 to %d)", field, x, y, cols, rows, cols - 1, rows - 1);
		else
			skin_problem(c, o, true, "squares outside the picture", "%s: [%d, %d] takes %d by %d squares from there, "
			             "past its picture's %d by %d", field, x, y, w, h, cols, rows);
		return false;
	}
	*col = x;
	*row = y;
	return true;
}

/* A colour, [r, g, b] (0 to 255) or "#rrggbb". */
static bool own_colour(struct ctx *c, const struct own_skin *o, const cJSON *v, const char *field, uint8_t out[3])
{
	if (cJSON_IsString(v) && strlen(v->valuestring) == 7 && v->valuestring[0] == '#') {
		unsigned r, g, b;
		bool hex = true;
		for (int i = 1; i < 7; i++) {
			char ch = v->valuestring[i];
			hex &= (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F');
		}
		if (hex && sscanf(v->valuestring + 1, "%2x%2x%2x", &r, &g, &b) == 3) {
			out[0] = (uint8_t)r;
			out[1] = (uint8_t)g;
			out[2] = (uint8_t)b;
			return true;
		}
	} else if (cJSON_IsArray(v) && cJSON_GetArraySize(v) == 3) {
		int k[3];
		bool ok = true;
		for (int i = 0; i < 3; i++)
			ok &= json_int(cJSON_GetArrayItem(v, i), &k[i]) && k[i] >= 0 && k[i] <= 255;
		if (ok) {
			for (int i = 0; i < 3; i++)
				out[i] = (uint8_t)k[i];
			return true;
		}
	}
	skin_problem(c, o, true, "skins of another shape", "light.%s must be a colour, [r, g, b] from 0 to 255 or "
	             "\"#rrggbb\"", field);
	return false;
}

static bool own_number(struct ctx *c, const struct own_skin *o, const cJSON *v, const char *field, float lo, float hi,
                       float *out)
{
	if (!cJSON_IsNumber(v) || !(v->valuedouble >= lo && v->valuedouble <= hi)) {
		skin_problem(c, o, true, "skins of another shape", "%s must be a number from %g to %g", field, lo, hi);
		return false;
	}
	*out = (float)v->valuedouble;
	return true;
}

/* Reads a file the skin names through the host; NULL with an error naming what it is for. */
static uint8_t *own_read(struct ctx *c, const struct own_skin *o, const struct rq_layout_game *game, const char *path,
                         const char *what, size_t *size)
{
	char why[300] = "";
	void *data = game->mod_file(game->ctx, path, size, why, sizeof why);
	if (!data)
		skin_problem(c, o, true, "skin files that cannot be read", "its %s %s cannot be read%s%s", what, path,
		             why[0] ? ": " : "", why);
	return data;
}

/* rq_glb's reader of a .gltf's other files, through the host's mod_file. */
static uint8_t *own_gltf_read(void *ctx, const char *path, size_t *size)
{
	const struct rq_layout_game *game = ctx;
	return game->mod_file(game->ctx, path, size, NULL, 0);
}

/* A props' model of the skin (read once a build), opened by RQ MOD's model reader; NULL after an
 * error naming the prop. */
static struct mod_src *own_model(struct ctx *c, struct own_skin *o, const struct rq_layout_game *game, const char *rel,
                                 const char *prop, int *index)
{
	char path[256];
	if (!beside(o, rel, path, sizeof path) || !(ends_with(path, ".glb") || ends_with(path, ".gltf"))) {
		skin_problem(c, o, true, "skins of another shape", "props.%s.model must be a .glb or .gltf file beside the skin "
		             "file, its path from the skin file's folder (\"%s\")", prop, rel);
		return NULL;
	}
	for (int i = 0; i < o->nmodels; i++) {
		if (!strcmp(o->models[i]->path, path)) {
			*index = i;
			return o->models[i];
		}
	}
	if (o->nmodels >= OWN_MODELS) {
		skin_problem(c, o, true, "skins of another shape", "props.%s: a skin's props take at most %d models", prop,
		             OWN_MODELS);
		return NULL;
	}
	size_t size = 0;
	uint8_t *data = own_read(c, o, game, path, "model", &size);
	if (!data)
		return NULL;
	struct rq_glb_report rep;
	memset(&rep, 0, sizeof rep);
	struct rq_glb *glb = rq_glb_open(data, size, path, own_gltf_read, (void *)game, &rep);
	free(data);
	if (!glb) {
		const char *first = "it is not a model RQ MOD reads";
		for (int i = 0; i < rep.nproblems; i++) {
			if (rep.problems[i].error) {
				first = rep.problems[i].text;
				break;
			}
		}
		skin_problem(c, o, true, "skin models that are refused", "props.%s: its model %s is refused: %s", prop, path,
		             first);
		rq_glb_report_free(&rep);
		return NULL;
	}
	rq_glb_report_free(&rep);
	struct pol *pol = rq_glb_pol(glb);
	if (!pol) {
		rq_glb_free(glb);
		skin_problem(c, o, true, "skin models that are refused", "props.%s: its model %s has no meshes", prop, path);
		return NULL;
	}
	struct mod_src *s = xcalloc(1, sizeof *s);
	s->refs = 1;
	s->path = xstrdup(path);
	s->glb = glb;
	s->pol = pol;
	*index = o->nmodels;
	o->models[o->nmodels++] = s;
	return s;
}

static int find_exact(const struct pol *pol, const char *name);
static void named_box(const struct pol *pol, int at, float lo[3], float hi[3]);

/* A prop of the skin's own: { "model", "mesh", "stands", "width", "light", "shade" }. */
static bool own_prop(struct ctx *c, struct own_skin *o, const struct rq_layout_game *game, const cJSON *v,
                     struct prop_kind *pk, int slot)
{
	const char *name = o->prop_names[slot];
	static const char *const PKEYS[] = { "model", "mesh", "stands", "width", "light", "shade" };
	for (const cJSON *k = v->child; k; k = k->next) {
		bool known = false;
		for (int i = 0; i < COUNT(PKEYS); i++)
			known |= !strcmp(k->string, PKEYS[i]);
		if (!known) {
			skin_problem(c, o, true, "keys a skin does not have", "props.%s has a key \"%.40s\" RQ MOD does not know (a "
			             "prop's keys: model, mesh, stands, width, light, shade)", name, k->string);
			return false;
		}
	}
	const cJSON *jm = cJSON_GetObjectItemCaseSensitive(v, "model"), *jn = cJSON_GetObjectItemCaseSensitive(v, "mesh");
	const cJSON *js = cJSON_GetObjectItemCaseSensitive(v, "stands");
	if (!cJSON_IsString(jm) || !cJSON_IsString(jn) || !cJSON_IsString(js)) {
		skin_problem(c, o, true, "skins of another shape", "props.%s needs \"model\" (a .glb beside the skin file), "
		             "\"mesh\" (the node's name in it) and \"stands\" (\"wall\", \"floor\" or \"top\")", name);
		return false;
	}
	memset(pk, 0, sizeof *pk);
	pk->name = name;
	if (!strcmp(js->valuestring, "wall")) {
		pk->how = PROP_MESH;
		pk->src_face = 'N';
	} else if (!strcmp(js->valuestring, "floor") || !strcmp(js->valuestring, "top")) {
		pk->how = PROP_FREE;
		pk->top = js->valuestring[0] == 't';
	} else {
		skin_problem(c, o, true, "skins of another shape", "props.%s.stands is \"%.20s\": \"wall\" (its back against a "
		             "wall), \"floor\" or \"top\" (standing in a cell)", name, js->valuestring);
		return false;
	}
	size_t ml = strlen(jn->valuestring);
	bool ascii = ml > 0 && ml < sizeof o->prop_meshes[0];
	for (size_t i = 0; ascii && i < ml; i++)
		ascii = (unsigned char)jn->valuestring[i] > ' ' && (unsigned char)jn->valuestring[i] < 127;
	if (!ascii) {
		skin_problem(c, o, true, "skins of another shape", "props.%s.mesh must name a node of the model, in letters, "
		             "digits and signs of ASCII (up to %d)", name, (int)sizeof o->prop_meshes[0] - 1);
		return false;
	}
	int index;
	struct mod_src *src = own_model(c, o, game, jm->valuestring, name, &index);
	if (!src)
		return false;
	strcpy(o->prop_meshes[slot], jn->valuestring);
	pk->parts[0] = o->prop_meshes[slot];
	pk->nparts = 1;
	pk->model = index + 1;
	int m = find_exact(src->pol, pk->parts[0]);
	if (m < 0) {
		skin_problem(c, o, true, "skin models that are refused", "props.%s: its model %s has no mesh \"%s\" (a node of "
		             "that name with triangles)", name, src->path, pk->parts[0]);
		return false;
	}
	float lo[3], hi[3];
	named_box(src->pol, m, lo, hi);
	float across = hi[0] - lo[0], deep = hi[2] - lo[2];
	pk->width = pk->how == PROP_MESH ? across : fmaxf(across, deep);
	const cJSON *jw = cJSON_GetObjectItemCaseSensitive(v, "width");
	if (jw && !own_number(c, o, jw, "props.width", 0.1f, 12.0f, &pk->width))
		return false;
	const cJSON *jl = cJSON_GetObjectItemCaseSensitive(v, "light");
	if (jl) {
		if (!cJSON_IsBool(jl) || pk->how != PROP_MESH) {
			skin_problem(c, o, true, "skins of another shape", "props.%s.light is true or false, for a prop that stands "
			             "against a wall (\"stands\": \"wall\")", name);
			return false;
		}
		pk->torch = cJSON_IsTrue(jl);
	}
	const cJSON *jd = cJSON_GetObjectItemCaseSensitive(v, "shade");
	if (jd) {
		if (pk->how != PROP_FREE) {
			skin_problem(c, o, true, "skins of another shape", "props.%s.shade is a standing prop's dark spot on the "
			             "floor (\"stands\": \"floor\" or \"top\")", name);
			return false;
		}
		if (!own_number(c, o, jd, "props.shade", 0, 6, &pk->shade))
			return false;
	}
	if (pk->how == PROP_MESH && (lo[2] < -0.05f || hi[2] < 0.01f))
		skin_problem(c, o, false, "skin props placed by their box", "props.%s: the mesh %s stands from %.2f to %.2f m "
		             "on z: a wall's prop has its back on z = 0 and comes out toward +z (Blender's front view: its back "
		             "on y = 0, facing you)", name, pk->parts[0], lo[2], hi[2]);
	if (pk->how == PROP_FREE && fabsf(lo[1]) > 0.05f)
		skin_problem(c, o, false, "skin props placed by their box", "props.%s: the mesh %s's foot is at %.2f m, not 0: "
		             "it stands that much %s the floor", name, pk->parts[0], lo[1], lo[1] > 0 ? "over" : "into");
	return true;
}

/* A floor tile of the skin's own: a square, or { "pattern", ... }. */
static bool own_floor(struct ctx *c, struct own_skin *o, const cJSON *v, int slot, int cols, int rows)
{
	struct tile *t = &o->floors[slot];
	const char *name = o->floor_names[slot];
	char field[80];
	snprintf(field, sizeof field, "floors.%s", name);
	memset(t, 0, sizeof *t);
	t->name = name;
	t->kind = TILE_ONE;
	if (cJSON_IsArray(v))
		return own_square(c, o, v, field, cols, rows, 1, 1, &t->col, &t->row);
	if (!cJSON_IsObject(v)) {
		skin_problem(c, o, true, "skins of another shape", "%s must be a square, [column, row], or { \"pattern\": ... }",
		             field);
		return false;
	}
	static const char *const FKEYS[] = { "pattern", "at", "second", "squares", "share", "corners" };
	for (const cJSON *k = v->child; k; k = k->next) {
		bool known = false;
		for (int i = 0; i < COUNT(FKEYS); i++)
			known |= !strcmp(k->string, FKEYS[i]);
		if (!known) {
			skin_problem(c, o, true, "keys a skin does not have", "%s has a key \"%.40s\" RQ MOD does not know (a floor "
			             "tile's keys: pattern, at, second, squares, share, corners)", field, k->string);
			return false;
		}
	}
	const cJSON *jp = cJSON_GetObjectItemCaseSensitive(v, "pattern");
	const char *pattern = cJSON_IsString(jp) ? jp->valuestring : jp ? "?" : "one";
	static const char *const PATTERNS[] = { "one", "patches", "checker", "mix", "stairs", "large", "mix-large" };
	int kind = -1;
	for (int i = 0; i < COUNT(PATTERNS); i++) {
		if (!strcmp(pattern, PATTERNS[i]))
			kind = i;
	}
	if (kind < 0) {
		skin_problem(c, o, true, "skins of another shape", "%s.pattern is \"%.20s\": one, patches, checker, mix, large, "
		             "mix-large or stairs", field, pattern);
		return false;
	}
	t->kind = kind;
	const cJSON *at = cJSON_GetObjectItemCaseSensitive(v, "at");
	char f2[100];
	snprintf(f2, sizeof f2, "%s.at", field);
	switch (kind) {
	case TILE_STAIRS:
		if (!o->s.stairs_folder) {
			skin_problem(c, o, true, "skins of another shape", "%s: the %s skin has no stairs to take", field, o->s.base);
			return false;
		}
		return true;
	case TILE_ONE:
		return own_square(c, o, at, f2, cols, rows, 1, 1, &t->col, &t->row);
	case TILE_NINE:
		return own_square(c, o, at, f2, cols, rows, 3, 3, &t->col, &t->row);
	case TILE_LARGE:
		return own_square(c, o, at, f2, cols, rows, 2, 2, &t->col, &t->row);
	case TILE_CHECKER:
		snprintf(f2, sizeof f2, "%s.second", field);
		return own_square(c, o, at, field, cols, rows, 1, 1, &t->col, &t->row) &&
		       own_square(c, o, cJSON_GetObjectItemCaseSensitive(v, "second"), f2, cols, rows, 1, 1, &t->col2, &t->row2);
	default:
		break;
	}
	/* mix and mix-large: the squares with their weights */
	const cJSON *jq = cJSON_GetObjectItemCaseSensitive(v, "squares");
	int nq = cJSON_IsArray(jq) ? cJSON_GetArraySize(jq) : 0;
	if (nq < 1 || nq > OWN_MIX) {
		skin_problem(c, o, true, "skins of another shape", "%s.squares must be 1 to %d squares with their weights, "
		             "[[column, row, weight], ...]", field, OWN_MIX);
		return false;
	}
	int i = 0;
	for (const cJSON *q = jq->child; q; q = q->next, i++) {
		int x, y, w;
		if (!cJSON_IsArray(q) || cJSON_GetArraySize(q) != 3 || !json_int(cJSON_GetArrayItem(q, 0), &x) ||
		    !json_int(cJSON_GetArrayItem(q, 1), &y) || !json_int(cJSON_GetArrayItem(q, 2), &w) || w < 1 || w > 1000) {
			skin_problem(c, o, true, "skins of another shape", "%s.squares[%d] must be [column, row, weight], the weight "
			             "1 to 1000", field, i);
			return false;
		}
		if (x < 0 || y < 0 || x >= cols || y >= rows) {
			skin_problem(c, o, true, "squares outside the picture", "%s.squares[%d]: [%d, %d] is outside its picture's %d "
			             "by %d squares", field, i, x, y, cols, rows);
			return false;
		}
		o->mixes[slot][i].col = (int8_t)x;
		o->mixes[slot][i].row = (int8_t)y;
		o->mixes[slot][i].weight = (int16_t)w;
	}
	t->mix = o->mixes[slot];
	t->nmix = nq;
	if (kind == TILE_MIX)
		return true;
	const cJSON *jc = cJSON_GetObjectItemCaseSensitive(v, "corners");
	if (jc && !cJSON_IsBool(jc)) {
		skin_problem(c, o, true, "skins of another shape", "%s.corners is true or false", field);
		return false;
	}
	t->corners = cJSON_IsTrue(jc);
	t->share = 330;
	const cJSON *js = cJSON_GetObjectItemCaseSensitive(v, "share");
	if (js && (!json_int(js, &t->share) || t->share < 0 || t->share > 1000)) {
		skin_problem(c, o, true, "skins of another shape", "%s.share must be a whole number from 0 to 1000 (of each 1000 "
		             "blocks of 2 by 2 cells)", field);
		return false;
	}
	return own_square(c, o, at, f2, cols, rows, t->corners ? 3 : 2, t->corners ? 3 : 2, &t->col, &t->row);
}

/* Whether a square of the base lies in the skin's grid; an error naming it when not. */
static bool base_square_in(struct ctx *c, const struct own_skin *o, const char *what, int col, int row, int w, int h,
                           int cols, int rows)
{
	if (col >= 0 && row >= 0 && col + w <= cols && row + h <= rows)
		return true;
	char key[24];
	if (!strncmp(what, "floor tile", 10))
		snprintf(key, sizeof key, "floors");
	else
		snprintf(key, sizeof key, "%.*s", (int)strcspn(what, "."), what);
	skin_problem(c, o, true, "squares outside the picture", "the %s skin's %s takes its picture's square [%d, %d]%s, "
	             "outside this picture's %d by %d squares: give the skin its own (\"%s\")", o->s.base, what, col + w - 1,
	             row + h - 1, w > 1 || h > 1 ? " (with the ones before it)" : "", cols, rows, key);
	return false;
}

/* The squares a skin file gives in its base's place (a wall's left end ... a drop's cliff). */
enum { GAVE_LEFT, GAVE_MID, GAVE_RIGHT, GAVE_ONE, GAVE_LOW, GAVE_TOP, GAVE_TOP_NEAR, GAVE_TOP_PATCH, GAVE_SKIRT,
       GAVE_DROP, GAVE_N };

/* The base's squares the skin keeps, within its picture's grid: its floor tiles unless the file
 * gives its own, each square the file does not give, its tile props'. */
static bool base_squares_in(struct ctx *c, const struct own_skin *o, bool own_floors, const bool gave[GAVE_N], int cols,
                            int rows)
{
	const struct skin *s = &o->s;
	bool ok = true;
	for (int i = 0; !own_floors && i < s->nfloors; i++) {
		const struct tile *t = &s->floors[i];
		char what[80];
		snprintf(what, sizeof what, "floor tile %s", t->name);
		switch (t->kind) {
		case TILE_ONE: ok &= base_square_in(c, o, what, t->col, t->row, 1, 1, cols, rows); break;
		case TILE_NINE: ok &= base_square_in(c, o, what, t->col, t->row, 3, 3, cols, rows); break;
		case TILE_LARGE: ok &= base_square_in(c, o, what, t->col, t->row, 2, 2, cols, rows); break;
		case TILE_CHECKER:
			ok &= base_square_in(c, o, what, t->col, t->row, 1, 1, cols, rows) &&
			      base_square_in(c, o, what, t->col2, t->row2, 1, 1, cols, rows);
			break;
		case TILE_MIX:
		case TILE_MIX_LARGE:
			for (int k = 0; k < t->nmix; k++)
				ok &= base_square_in(c, o, what, t->mix[k].col, t->mix[k].row, 1, 1, cols, rows);
			if (t->kind == TILE_MIX_LARGE)
				ok &= base_square_in(c, o, what, t->col, t->row, t->corners ? 3 : 2, t->corners ? 3 : 2, cols, rows);
			break;
		default:
			break;
		}
	}
	struct {
		int gave;
		const char *what;
		const struct square *q;
		int side;
		bool used;
	} sq[] = {
		{ GAVE_LEFT, "walls.left", &s->wall_left, 1, true },
		{ GAVE_MID, "walls.middle", &s->wall_mid, 1, true },
		{ GAVE_RIGHT, "walls.right", &s->wall_right, 1, true },
		{ GAVE_ONE, "walls.one", &s->wall_one, 1, true },
		{ GAVE_LOW, "walls.low", &s->wall_low, 1, s->has_wall_low },
		{ GAVE_TOP, "top", &s->top, 1, true },
		{ GAVE_TOP_NEAR, "top_near", &s->top_near, 1, s->has_top_near },
		{ GAVE_TOP_PATCH, "top_patch", &s->top_patch, 3, s->top_patches > 0 },
		{ GAVE_SKIRT, "skirt", &s->skirt, 1, true },
		{ GAVE_DROP, "drop", &s->drop_wall, 1, s->drop != NULL },
	};
	for (int i = 0; i < COUNT(sq); i++) {
		if (sq[i].used && !gave[sq[i].gave])
			ok &= base_square_in(c, o, sq[i].what, sq[i].q->col, sq[i].q->row, sq[i].side, sq[i].side, cols, rows);
	}
	for (int k = 0; k < s->nprops; k++) {
		const struct prop_kind *pk = &s->props[k];
		for (int t = 0; pk->how == PROP_TILE && t < pk->ntiles; t++) {
			const struct square *q = &pk->tiles[t];
			if (q->col >= cols || q->row >= rows) {
				skin_problem(c, o, true, "squares outside the picture", "the %s skin's prop %s takes its picture's square "
				             "[%d, %d], outside this picture's %d by %d squares: take it away (\"props\": { \"%s\": false "
				             "}) or draw it there", s->base, pk->name, q->col, q->row, cols, rows, pk->name);
				ok = false;
				break;
			}
		}
	}
	return ok;
}

static const char *const SKIN_KEYS[] = { "$schema", "base", "picture", "grid", "floors", "walls", "top", "top_near",
                                         "top_patch", "skirt", "drop", "light", "props" };

/* The skin file's model of a folder MOD_FOLDER and k; NULL for the game's folders. */
static struct mod_src *folder_src(const struct own_skin *o, const char *folder)
{
	if (!o || !folder || folder[0] != MOD_FOLDER)
		return NULL;
	int k = atoi(folder + 1);
	return k >= 0 && k < o->nmodels ? o->models[k] : NULL;
}

/* A folder as the messages name it: the game's stock room's last part, or the skin file's model's path. */
static const char *folder_shown(const struct own_skin *o, const char *folder)
{
	if (folder && folder[0] == MOD_FOLDER) {
		const struct mod_src *m = folder_src(o, folder);
		return m ? m->path : "the skin's model";
	}
	const char *slash = folder ? strrchr(folder, '\\') : NULL;
	return slash ? slash + 1 : folder ? folder : "";
}

/* Reads a skin file of the mod's own (path from the mod's folder): its base's skin with what it gives in
 * its place. NULL after an error. */
static struct own_skin *own_skin_read(struct ctx *c, const struct rq_layout_game *game, const char *given)
{
	struct own_skin *o = xcalloc(1, sizeof *o);
	snprintf(o->path, sizeof o->path, "%.200s", given);
	char path[256];
	if (!mod_path_ok(given, path, sizeof path)) {
		problem(c, true, "skins RQ MOD does not have", "skin \"%.60s\" is a path that leaves the mod's folder: a skin "
		        "file's path from the mod's folder, \"skins/crypt.json\"", given);
		goto fail;
	}
	snprintf(o->path, sizeof o->path, "%s", path);
	if (!game || !game->mod_file) {
		problem(c, true, "skin files that cannot be read", "the skin %s is a skin file of the mod's own, which needs the "
		        "mod's folder: open the layout from inside a mod's folder (one with its mod.json)", path);
		goto fail;
	}
	size_t size = 0;
	char *text = (char *)own_read(c, o, game, path, "file", &size);
	if (!text)
		goto fail;
	if (size > RQ_LAYOUT_MAX_SKIN) {
		free(text);
		skin_problem(c, o, true, "skin files too large", "it is %.0f KB: the most is %u KB", size / 1024.0,
		             RQ_LAYOUT_MAX_SKIN / 1024u);
		goto fail;
	}
	text = xrealloc(text, size + 1);
	text[size] = 0;
	const char *start = text + (size >= 3 && (uint8_t)text[0] == 0xEF && (uint8_t)text[1] == 0xBB &&
	                            (uint8_t)text[2] == 0xBF ? 3 : 0);
	const char *end = NULL;
	cJSON *root = strlen(start) == size - (size_t)(start - text) ? cJSON_ParseWithOpts(start, &end, 1) : NULL;
	if (!root || !cJSON_IsObject(root)) {
		int line = 1, col = 1;
		const char *at = end && end >= start && end <= start + strlen(start) ? end : start;
		for (const char *p = start; root == NULL && p < at; p++) {
			if (*p == '\n') {
				line++;
				col = 1;
			} else {
				col++;
			}
		}
		if (!root)
			skin_problem(c, o, true, "skin files that are not JSON", "it is not JSON: it breaks at line %d, column %d", line,
			             col);
		else
			skin_problem(c, o, true, "skin files that are not JSON", "it must be a JSON object: { \"base\": \"castle\", "
			             "\"picture\": \"crypt.png\", ... }");
		cJSON_Delete(root);
		free(text);
		goto fail;
	}
	free(text);
	int before = c->nerrors;
	for (const cJSON *k = root->child; k; k = k->next) {
		bool known = false;
		for (int i = 0; i < COUNT(SKIN_KEYS); i++)
			known |= !strcmp(k->string, SKIN_KEYS[i]);
		if (!known)
			skin_problem(c, o, true, "keys a skin does not have", "it has a key \"%.40s\" RQ MOD does not know (a skin's "
			             "keys: base, picture, grid, floors, walls, top, top_near, top_patch, skirt, drop, light, props)", k->string);
	}

	/* the base */
	char names[200];
	skin_list(names, sizeof names);
	const cJSON *jb = cJSON_GetObjectItemCaseSensitive(root, "base");
	const struct skin *base = NULL;
	for (int i = 0; cJSON_IsString(jb) && i < NSKINS; i++) {
		if (!strcmp(jb->valuestring, SKINS[i].name))
			base = &SKINS[i];
	}
	if (!base) {
		skin_problem(c, o, true, "skins of another shape", "\"base\" names the RQ MOD skin whose rules it takes, one of %s",
		             names);
		cJSON_Delete(root);
		goto fail;
	}
	o->s = *base;
	o->s.name = o->path;
	o->s.base = base->name;

	/* the picture and its grid of squares */
	int cols = base->pic_w / base->tile_px, rows = base->pic_h / base->tile_px;
	const cJSON *jp = cJSON_GetObjectItemCaseSensitive(root, "picture"), *jg = cJSON_GetObjectItemCaseSensitive(root, "grid");
	if (jg && (!cJSON_IsArray(jg) || cJSON_GetArraySize(jg) != 2 || !json_int(cJSON_GetArrayItem(jg, 0), &cols) ||
	           !json_int(cJSON_GetArrayItem(jg, 1), &rows) || cols < 1 || rows < 1 || cols > 64 || rows > 64)) {
		skin_problem(c, o, true, "skins of another shape", "grid must be [columns, rows] of the picture's squares, 1 to "
		             "64 each");
		cols = base->pic_w / base->tile_px;
		rows = base->pic_h / base->tile_px;
	}
	if (jg && !jp)
		skin_problem(c, o, true, "skins of another shape", "grid is the squares of the skin's own picture: give "
		             "\"picture\" too");
	if (jp) {
		if (!cJSON_IsString(jp) || !beside(o, jp->valuestring, o->picture, sizeof o->picture) ||
		    !ends_with(o->picture, ".png")) {
			skin_problem(c, o, true, "skins of another shape", "picture must be a PNG file beside the skin file, its path "
			             "from the skin file's folder (\"crypt.png\")");
		} else {
			size_t psize = 0;
			uint8_t *png = own_read(c, o, game, o->picture, "picture", &psize);
			int w = 0, h = 0;
			if (png && !rq_pixels_png_size(png, psize, &w, &h)) {
				skin_problem(c, o, true, "skin pictures that are refused", "its picture %s is not a PNG", o->picture);
			} else if (png && (w > RQ_PIXELS_TEXTURE_SIDE || h > RQ_PIXELS_TEXTURE_SIDE)) {
				skin_problem(c, o, true, "skin pictures that are refused", "its picture %s is %d by %d: the most is %d a "
				             "side", o->picture, w, h, RQ_PIXELS_TEXTURE_SIDE);
			} else if (png && (w % cols || h % rows || w / cols != h / rows || w / cols < OWN_SQUARE_MIN)) {
				skin_problem(c, o, true, "skin pictures that are refused", "its picture %s is %d by %d, which does not cut "
				             "into %d by %d squares of one size, at least %d pixels each (grid gives the columns and rows)",
				             o->picture, w, h, cols, rows, OWN_SQUARE_MIN);
			} else if (png) {
				o->s.pic_w = w;
				o->s.pic_h = h;
				o->s.tile_px = w / cols;
				o->s.inset_px = o->s.tile_px >= 64 ? 1 : 0;
				o->s.own_picture = true;
				o->s.picture = o->picture;
				struct mod_src *s = xcalloc(1, sizeof *s);
				s->refs = 1;
				s->path = xstrdup(o->picture);
				s->bytes = png;
				s->size = psize;
				o->picture_src = s;
				png = NULL;
			}
			free(png);
		}
	}

	/* the floor tiles */
	const cJSON *jf = cJSON_GetObjectItemCaseSensitive(root, "floors");
	if (jf) {
		int n = cJSON_IsObject(jf) ? cJSON_GetArraySize(jf) : 0;
		if (n < 1 || n > OWN_FLOORS) {
			skin_problem(c, o, true, "skins of another shape", "floors must be 1 to %d floor tiles by name, { \"stone\": "
			             "[0, 3], ... }, the first the default", OWN_FLOORS);
		} else {
			int i = 0;
			for (const cJSON *k = jf->child; k; k = k->next, i++) {
				if (!own_name_ok(k->string)) {
					skin_problem(c, o, true, "skins of another shape", "floors: \"%.40s\" must be a name of lower-case "
					             "letters, digits and '-', up to %d", k->string, OWN_NAME);
					continue;
				}
				strcpy(o->floor_names[i], k->string);
				own_floor(c, o, k, i, cols, rows);
			}
			o->s.floors = o->floors;
			o->s.nfloors = n;
		}
	}

	/* the walls, the top, its rim, the skirt, a drop's cliff */
	const cJSON *jw = cJSON_GetObjectItemCaseSensitive(root, "walls");
	int col, row;
	bool gave[GAVE_N] = { false };
	if (cJSON_IsArray(jw)) {
		if (own_square(c, o, jw, "walls", cols, rows, 1, 1, &col, &row)) {
			struct square q = { (int8_t)col, (int8_t)row };
			o->s.wall_left = o->s.wall_mid = o->s.wall_right = o->s.wall_one = q;
		}
		gave[GAVE_LEFT] = gave[GAVE_MID] = gave[GAVE_RIGHT] = gave[GAVE_ONE] = true;
	} else if (cJSON_IsObject(jw)) {
		static const char *const WKEYS[] = { "left", "middle", "right", "one", "low" };
		struct square *dst[] = { &o->s.wall_left, &o->s.wall_mid, &o->s.wall_right, &o->s.wall_one, &o->s.wall_low };
		const cJSON *mid = cJSON_GetObjectItemCaseSensitive(jw, "middle");
		for (const cJSON *k = jw->child; k; k = k->next) {
			int at = -1;
			for (int i = 0; i < COUNT(WKEYS); i++) {
				if (!strcmp(k->string, WKEYS[i]))
					at = i;
			}
			if (at < 0) {
				skin_problem(c, o, true, "keys a skin does not have", "walls has a key \"%.40s\" RQ MOD does not know "
				             "(left, middle, right, one, low)", k->string);
				continue;
			}
			if (at == 4 && !base->rough) {
				skin_problem(c, o, true, "skins of another shape", "walls.low is a rough wall's lower tier: the %s skin's "
				             "walls are straight", base->name);
				continue;
			}
			char field[40];
			snprintf(field, sizeof field, "walls.%s", WKEYS[at]);
			if (own_square(c, o, k, field, cols, rows, 1, 1, &col, &row)) {
				dst[at]->col = (int8_t)col;
				dst[at]->row = (int8_t)row;
				o->s.has_wall_low |= at == 4;
			}
			gave[GAVE_LEFT + at] = true;
		}
		if (mid && own_square(c, o, mid, "walls.middle", cols, rows, 1, 1, &col, &row)) {
			/* the middle's for the ends and the wall of one cell it does not give */
			for (int i = 0; i < 4; i++) {
				if (i != 1 && !cJSON_GetObjectItemCaseSensitive(jw, WKEYS[i])) {
					dst[i]->col = (int8_t)col;
					dst[i]->row = (int8_t)row;
					gave[GAVE_LEFT + i] = true;
				}
			}
		}
	} else if (jw) {
		skin_problem(c, o, true, "skins of another shape", "walls must be a square, [column, row], or { \"left\", "
		             "\"middle\", \"right\", \"one\" }");
	}
	struct {
		const char *key;
		struct square *dst;
		bool *flag;
		bool ok;
		int gave, side;
		const char *whose;
	} singles[] = {
		{ "top", &o->s.top, NULL, true, GAVE_TOP, 1, "" },
		{ "top_near", &o->s.top_near, &o->s.has_top_near, base->rough != NULL, GAVE_TOP_NEAR, 1, "natural" },
		{ "top_patch", &o->s.top_patch, NULL, base->top_patches > 0, GAVE_TOP_PATCH, 3, "forest's" },
		{ "skirt", &o->s.skirt, NULL, true, GAVE_SKIRT, 1, "" },
		{ "drop", &o->s.drop_wall, NULL, base->drop != NULL, GAVE_DROP, 1, "dropping" },
	};
	for (int i = 0; i < COUNT(singles); i++) {
		const cJSON *v = cJSON_GetObjectItemCaseSensitive(root, singles[i].key);
		if (!v)
			continue;
		gave[singles[i].gave] = true;
		if (!singles[i].ok) {
			skin_problem(c, o, true, "skins of another shape", "%s is a %s skin's: the %s skin has none", singles[i].key,
			             singles[i].whose, base->name);
			continue;
		}
		if (own_square(c, o, v, singles[i].key, cols, rows, singles[i].side, singles[i].side, &col, &row)) {
			singles[i].dst->col = (int8_t)col;
			singles[i].dst->row = (int8_t)row;
			if (singles[i].flag)
				*singles[i].flag = true;
		}
	}

	/* the light */
	const cJSON *jl = cJSON_GetObjectItemCaseSensitive(root, "light");
	if (jl && !cJSON_IsObject(jl)) {
		skin_problem(c, o, true, "skins of another shape", "light must be { \"wall\": [r, g, b], \"open\": ... }");
	} else if (jl) {
		struct {
			const char *key;
			uint8_t *dst;
			bool *flag;
		} lights[] = {
			{ "wall", o->s.light_wall, NULL }, { "open", o->s.light_open, NULL }, { "foot", o->s.light_foot, NULL },
			{ "wall_foot", o->s.wall_foot, NULL }, { "wall_top", o->s.wall_top, NULL }, { "rim", o->s.rim, NULL },
			{ "top", o->s.top_light, NULL }, { "shadow", o->s.shadow, NULL },
			{ "skirt", o->s.skirt_light, &o->s.skirt_lit }, { "middle", o->s.wall_middle, &o->s.has_wall_middle },
			{ "drop", o->s.drop_light, NULL },
		};
		for (const cJSON *k = jl->child; k; k = k->next) {
			int at = -1;
			for (int i = 0; i < COUNT(lights); i++) {
				if (!strcmp(k->string, lights[i].key))
					at = i;
			}
			if (at < 0) {
				skin_problem(c, o, true, "keys a skin does not have", "light has a key \"%.40s\" RQ MOD does not know "
				             "(wall, open, foot, wall_foot, wall_top, rim, top, shadow, skirt, middle, drop)", k->string);
				continue;
			}
			if (own_colour(c, o, k, lights[at].key, lights[at].dst) && lights[at].flag)
				*lights[at].flag = true;
		}
	}

	/* the props: the base's, then the file's in their place or past them */
	int np = base->nprops < OWN_PROPS ? base->nprops : OWN_PROPS;
	for (int i = 0; i < np; i++) {
		o->props[i] = base->props[i];
		snprintf(o->prop_names[i], sizeof o->prop_names[i], "%s", base->props[i].name);
		o->props[i].name = o->prop_names[i];
	}
	const cJSON *jr = cJSON_GetObjectItemCaseSensitive(root, "props");
	if (jr && !cJSON_IsObject(jr)) {
		skin_problem(c, o, true, "skins of another shape", "props must be { \"lamp\": { \"model\": ..., \"mesh\": ..., "
		             "\"stands\": \"wall\" }, \"window\": false }");
	} else if (jr) {
		for (const cJSON *k = jr->child; k; k = k->next) {
			if (!own_name_ok(k->string)) {
				skin_problem(c, o, true, "skins of another shape", "props: \"%.40s\" must be a name of lower-case letters, "
				             "digits and '-', up to %d", k->string, OWN_NAME);
				continue;
			}
			int at = -1;
			for (int i = 0; i < np; i++) {
				if (!strcmp(o->prop_names[i], k->string))
					at = i;
			}
			if (cJSON_IsFalse(k)) {
				if (at < 0) {
					skin_problem(c, o, true, "skins of another shape", "props.%s is false, which takes away one of the %s "
					             "skin's props: it has none of that name", k->string, base->name);
					continue;
				}
				memmove(&o->props[at], &o->props[at + 1], (size_t)(np - at - 1) * sizeof o->props[0]);
				memmove(o->prop_names[at], o->prop_names[at + 1], (size_t)(np - at - 1) * sizeof o->prop_names[0]);
				memmove(o->prop_meshes[at], o->prop_meshes[at + 1], (size_t)(np - at - 1) * sizeof o->prop_meshes[0]);
				np--;
				for (int i = 0; i < np; i++) {
					o->props[i].name = o->prop_names[i];
					if (o->props[i].model)
						o->props[i].parts[0] = o->prop_meshes[i];
				}
				continue;
			}
			if (!cJSON_IsObject(k)) {
				skin_problem(c, o, true, "skins of another shape", "props.%s must be { \"model\", \"mesh\", \"stands\" } "
				             "(a mesh of the skin's own) or false (none of the base's)", k->string);
				continue;
			}
			if (at < 0) {
				if (np >= OWN_PROPS) {
					skin_problem(c, o, true, "skins of another shape", "props: a skin has at most %d props, its base's "
					             "among them", OWN_PROPS);
					continue;
				}
				at = np++;
				snprintf(o->prop_names[at], sizeof o->prop_names[at], "%s", k->string);
			}
			if (own_prop(c, o, game, k, &o->props[at], at))
				o->own_props++;
		}
	}
	o->s.props = o->props;
	o->s.nprops = np;
	if (o->s.own_picture)
		base_squares_in(c, o, jf != NULL, gave, cols, rows);
	cJSON_Delete(root);
	if (c->nerrors > before)
		goto fail;
	return o;
fail:
	own_skin_free(o);
	return NULL;
}

/* ---- the heights ---- */

/* A ramp's rise a cell at most (m): the game's stairs', 4 m over 2 cells. */
#define RAMP_MAX 2.0f
/* The highest floor (m): a level is one digit. */
#define LEVEL_MAX 9

static char arrow_rise(unsigned ch)
{
	return ch == '^' ? 'N' : ch == '>' ? 'E' : ch == 'v' ? 'S' : ch == '<' ? 'W' : 0;
}

static char rise_arrow(char d)
{
	return d == 'N' ? '^' : d == 'E' ? '>' : d == 'S' ? 'v' : '<';
}

static const char *way_name(char d)
{
	return d == 'N' ? "north" : d == 'E' ? "east" : d == 'S' ? "south" : "west";
}

static char opposite(char f)
{
	return f == 'N' ? 'S' : f == 'S' ? 'N' : f == 'E' ? 'W' : 'E';
}

static void step_of(char d, int *dx, int *dz)
{
	*dx = (d == 'E') - (d == 'W');
	*dz = (d == 'N') - (d == 'S');
}

static int cell_at(int x, int z)
{
	return x + GRID * z;
}

/* The heights of cell i's edge on face f: from its west end to its east end on a north or south
 * face, from its south end to its north end on an east or west face (its neighbour's edge across
 * it, on the opposite face, in the same order). */
static void edge_heights(const struct rq_layout *l, int i, char f, float *h0, float *h1)
{
	const float *c = l->ch[i];
	switch (f) {
	case 'N': *h0 = c[3]; *h1 = c[2]; break;
	case 'S': *h0 = c[0]; *h1 = c[1]; break;
	case 'E': *h0 = c[1]; *h1 = c[2]; break;
	default: *h0 = c[0]; *h1 = c[3]; break;
	}
}

static float cell_high(const struct rq_layout *l, int i)
{
	const float *c = l->ch[i];
	return fmaxf(fmaxf(c[0], c[1]), fmaxf(c[2], c[3]));
}

/* A character of a row in the messages. */
static void char_name(char *out, size_t n, unsigned ch)
{
	if (ch > ' ' && ch < 127)
		snprintf(out, n, "'%c'", (int)ch);
	else if (ch == ' ')
		snprintf(out, n, "a space");
	else
		snprintf(out, n, "a character outside ASCII");
}

/* The layout's levels: a row for each row of its cells, '#' on a solid cell, on a floor cell its
 * height in metres (a digit) or a ramp's arrow, the way it rises ('^' north, '>' east, 'v' south, '<'
 * west). False after an error. */
static bool read_levels(struct ctx *c, struct rq_layout *l, const cJSON *jl, const cJSON *jc, int ax, int az, int w,
                        int h)
{
	int errors = c->nerrors;
	int n = cJSON_IsArray(jl) ? cJSON_GetArraySize(jl) : -1;
	if (n < 0) {
		problem(c, true, "levels of another shape", "levels must be rows as the cells are: [\"#00#\", \"#^1#\"], on each "
		        "floor cell its height in metres (0 to %d) or a ramp's arrow, the way it rises (^ north, > east, v south, "
		        "< west), '#' on each solid cell", LEVEL_MAX);
		return false;
	}
	if (n != h) {
		problem(c, true, "levels of another shape", "levels has %d rows and cells %d: a row of levels for each row of "
		        "cells", n, h);
		return false;
	}
	for (int r = 0; r < h; r++) {
		const cJSON *row = cJSON_GetArrayItem(jl, r);
		if (!cJSON_IsString(row)) {
			problem(c, true, "levels of another shape", "levels, row %d: a row must be a text of levels", r + 1);
			continue;
		}
		int len = (int)strlen(row->valuestring);
		if (len != w) {
			problem(c, true, "levels of another shape", "levels, row %d has %d levels and the cells' rows %d: a level "
			        "for each cell", r + 1, len, w);
			continue;
		}
		const unsigned char *cr = (const unsigned char *)cJSON_GetArrayItem(jc, r)->valuestring;
		const unsigned char *lr = (const unsigned char *)row->valuestring;
		for (int col = 0; col < w; col++) {
			int x = ax + col, z = az - r, i = cell_at(x, z);
			unsigned ch = lr[col];
			char what[32];
			char_name(what, sizeof what, ch);
			if (cr[col] == '#') {
				if (ch != '#')
					problem(c, true, "levels on solid cells", "levels, row %d, column %d (cell %d,%d): the cell is solid "
					        "('#' in cells), so its level is '#', not %s", r + 1, col + 1, x, z, what);
				continue;
			}
			if (ch >= '0' && ch <= '0' + LEVEL_MAX) {
				for (int k = 0; k < 4; k++)
					l->ch[i][k] = (float)(ch - '0');
				l->base[i] = (float)(ch - '0');
			} else if (arrow_rise(ch)) {
				l->ramp[i] = arrow_rise(ch);
			} else {
				problem(c, true, "levels a floor cell cannot take", "levels, row %d, column %d (cell %d,%d): %s is no "
				        "level of a floor cell: its height in metres (0 to %d) or a ramp's arrow, the way it rises (^ north, "
				        "> east, v south, < west)", r + 1, col + 1, x, z, what, LEVEL_MAX);
			}
		}
	}
	return c->nerrors == errors;
}

/* Why cell x, z is no flat floor a ramp ends on. */
static const char *not_flat(const struct rq_layout *l, int x, int z)
{
	if (x < 0 || x >= GRID || z < 0 || z >= GRID)
		return "is off the grid";
	if (!is_floor(l, x, z))
		return "is solid";
	static char text[48];
	snprintf(text, sizeof text, "is a ramp rising %s", way_name(l->ramp[cell_at(x, z)]));
	return text;
}

/* Cell x, z's ramp: the first cell of its run (the lowest), its length, the floors it runs between
 * (before the first, after the last). */
static void ramp_run(const struct rq_layout *l, int x, int z, int *x0, int *z0, int *len)
{
	char d = l->ramp[cell_at(x, z)];
	int dx, dz;
	step_of(d, &dx, &dz);
	while (is_floor(l, x - dx, z - dz) && l->ramp[cell_at(x - dx, z - dz)] == d) {
		x -= dx;
		z -= dz;
	}
	*x0 = x;
	*z0 = z;
	*len = 0;
	while (is_floor(l, x, z) && l->ramp[cell_at(x, z)] == d) {
		(*len)++;
		x += dx;
		z += dz;
	}
}

static bool is_stairs_cell(const struct rq_layout *l, int x, int z)
{
	return is_floor(l, x, z) && l->skin->floors[l->tile_of[l->cells[cell_at(x, z)]]].kind == TILE_STAIRS;
}

/* The ramps' corners from their runs, the stairs' pieces, the sides the walk mesh crosses and the
 * solid cells' tops. False after an error. */
static bool resolve_levels(struct ctx *c, struct rq_layout *l)
{
	int errors = c->nerrors;
	const float H = l->skin->height;
	for (int i = 0; i < GRID * GRID; i++)
		l->piece[i] = -1;

	/* a flat layout (every floor cell at 0 m, no stairs): every side between two floor cells crossed
	 * and every top at the skin's height, what the passes below give it, in a few microseconds
	 * instead of tens */
	bool flat = true;
	for (int i = 0; i < GRID * GRID && flat; i++) {
		if (l->cells[i] != SOLID)
			flat = !l->ramp[i] && l->base[i] == 0 && l->skin->floors[l->tile_of[l->cells[i]]].kind != TILE_STAIRS;
	}
	if (flat) {
		for (int z = 0; z < GRID; z++) {
			for (int x = 0; x < GRID; x++) {
				int i = cell_at(x, z);
				if (!is_floor(l, x, z)) {
					l->top[i] = H;
					continue;
				}
				for (int k = 0; k < 4; k++) {
					char f = FACES[k];
					if (is_floor(l, x + (f == 'E') - (f == 'W'), z + (f == 'N') - (f == 'S')))
						l->open[i] |= (uint8_t)(1 << k);
				}
			}
		}
		return true;
	}

	/* each ramp: a run of one arrow from a flat floor to a higher one */
	uint8_t *seen = xcalloc(GRID * GRID, 1);
	for (int z = 0; z < GRID; z++) {
		for (int x = 0; x < GRID; x++) {
			int i = cell_at(x, z);
			char d = l->ramp[i];
			if (!d || seen[i] || !is_floor(l, x, z))
				continue;
			int x0, z0, len, dx, dz;
			ramp_run(l, x, z, &x0, &z0, &len);
			step_of(d, &dx, &dz);
			for (int k = 0; k < len; k++)
				seen[cell_at(x0 + dx * k, z0 + dz * k)] = 1;
			int bx = x0 - dx, bz = z0 - dz, ex = x0 + dx * len, ez = z0 + dz * len;
			char span[80];
			if (len == 1)
				snprintf(span, sizeof span, "the ramp on cell %d,%d", x0, z0);
			else
				snprintf(span, sizeof span, "the ramp from cell %d,%d to %d,%d", x0, z0, ex - dx, ez - dz);
			bool before = is_floor(l, bx, bz) && !l->ramp[cell_at(bx, bz)];
			bool after = is_floor(l, ex, ez) && !l->ramp[cell_at(ex, ez)];
			if (!before || !after) {
				problem(c, true, "ramps that do not end on flat floor", "levels: %s rises %s ('%c'): a ramp runs from a "
				        "flat floor %s of it to a higher one %s of it, and cell %d,%d %s", span, way_name(d),
				        rise_arrow(d), way_name(opposite(d)), way_name(d), !before ? bx : ex, !before ? bz : ez,
				        !before ? not_flat(l, bx, bz) : not_flat(l, ex, ez));
				continue;
			}
			float lo = l->base[cell_at(bx, bz)], hi = l->base[cell_at(ex, ez)];
			if (hi <= lo) {
				problem(c, true, "ramps that do not rise toward their arrow", "levels: %s rises %s ('%c') from the floor at "
				        "%g m on cell %d,%d to the floor at %g m on cell %d,%d: the floor it rises to must be higher (or "
				        "the arrow the other way)", span, way_name(d), rise_arrow(d), lo, bx, bz, hi, ex, ez);
				continue;
			}
			if (hi - lo > RAMP_MAX * (float)len + 1e-4f) {
				problem(c, true, "ramps too steep", "levels: %s rises %g m over %d cell%s: a ramp rises %g m a cell at most "
				        "(make it longer, or its floors nearer in height)", span, hi - lo, len, len > 1 ? "s" : "",
				        RAMP_MAX);
				continue;
			}
			float step = (hi - lo) / (float)len;
			for (int k = 0; k < len; k++) {
				int ci = cell_at(x0 + dx * k, z0 + dz * k);
				float a = lo + step * (float)k, b = lo + step * (float)(k + 1);
				float *q = l->ch[ci];
				q[0] = q[1] = q[2] = q[3] = a;
				switch (d) {
				case 'N': q[2] = q[3] = b; break;
				case 'S': q[0] = q[1] = b; break;
				case 'E': q[1] = q[2] = b; break;
				default: q[0] = q[3] = b; break;
				}
				l->base[ci] = lo;
			}
		}
	}
	free(seen);
	if (c->nerrors != errors)
		return false;

	/* the stairs: pieces of 2 cells along their rise by 2 across, the west (or south) column first */
	for (int z = 0; z < GRID; z++) {
		for (int x = 0; x < GRID; x++) {
			if (is_stairs_cell(l, x, z) && !l->ramp[cell_at(x, z)])
				problem(c, true, "stairs with no way up", "levels: the stairs on cell %d,%d need a ramp's arrow in "
				        "levels, the way they rise (^ north, > east, v south, < west)", x, z);
		}
	}
	if (c->nerrors != errors)
		return false;
	for (int z = 0; z < GRID; z++) {
		for (int x = 0; x < GRID; x++) {
			int i = cell_at(x, z);
			if (l->piece[i] != -1 || !is_stairs_cell(l, x, z))
				continue;
			char d = l->ramp[i];
			int x0, z0, len, dx, dz;
			ramp_run(l, x, z, &x0, &z0, &len);
			step_of(d, &dx, &dz);
			int ax = d == 'N' || d == 'S', az = !ax;   /* across: east, or north */
			bool all = true;
			for (int k = 0; k < len; k++)
				all &= is_stairs_cell(l, x0 + dx * k, z0 + dz * k);
			const char *why = NULL;
			char text[160];
			if (!all) {
				why = "is stairs on some cells and floor on others: stairs take a whole ramp";
			} else if (len != 2) {
				snprintf(text, sizeof text, "runs %d cell%s: the game's stairs rise over 2 cells and are 2 cells across",
				         len, len > 1 ? "s" : "");
				why = text;
			} else {
				int ox = x0 + ax, oz = z0 + az, ox0 = -1, oz0 = -1, olen = 0;
				bool beside = is_stairs_cell(l, ox, oz) && l->ramp[cell_at(ox, oz)] == d && l->piece[cell_at(ox, oz)] == -1;
				if (beside)
					ramp_run(l, ox, oz, &ox0, &oz0, &olen);
				if (!beside || ox0 != ox || oz0 != oz || olen != 2 ||
				    fabsf(l->base[cell_at(ox, oz)] - l->base[i]) > 1e-4f ||
				    fabsf(cell_high(l, cell_at(ox + dx, oz + dz)) - cell_high(l, cell_at(x0 + dx, z0 + dz))) > 1e-4f) {
					snprintf(text, sizeof text, "has no second column %s of it, rising %s from the same row and as high: "
					         "the game's stairs are 2 cells across", ax ? "east" : "north", way_name(d));
					why = text;
				}
			}
			if (why) {
				char span[64];
				if (len == 1)
					snprintf(span, sizeof span, "on cell %d,%d", x0, z0);
				else
					snprintf(span, sizeof span, "from cell %d,%d to %d,%d", x0, z0, x0 + dx * (len - 1), z0 + dz * (len - 1));
				problem(c, true, "stairs of another size", "levels: the stairs %s (rising %s) %s", span, way_name(d), why);
				for (int k = 0; k < len; k++)
					l->piece[cell_at(x0 + dx * k, z0 + dz * k)] = -2;
				continue;
			}
			l->pieces = xrealloc(l->pieces, (l->npieces + 1) * sizeof *l->pieces);
			struct stairs *p = &l->pieces[l->npieces];
			int sx = x0 < x0 + dx ? x0 : x0 + dx, sz = z0 < z0 + dz ? z0 : z0 + dz;
			p->x = sx;
			p->z = sz;
			p->rise = d;
			p->lo = l->base[i];
			p->height = cell_high(l, cell_at(x0 + dx, z0 + dz)) - p->lo;
			for (int a = 0; a < 2; a++) {
				for (int b = 0; b < 2; b++)
					l->piece[cell_at(sx + a, sz + b)] = (int16_t)l->npieces;
			}
			l->npieces++;
		}
	}
	for (int i = 0; i < GRID * GRID; i++) {
		if (l->piece[i] == -2)
			l->piece[i] = -1;
	}
	if (c->nerrors != errors)
		return false;

	/* the sides the walk mesh crosses: the same heights on both sides of the edge; a piece of stairs
	 * only at its ends, between its low walls */
	for (int z = 0; z < GRID; z++) {
		for (int x = 0; x < GRID; x++) {
			int i = cell_at(x, z);
			if (!is_floor(l, x, z))
				continue;
			for (int k = 0; k < 4; k++) {
				char f = FACES[k];
				int nx = x + (f == 'E') - (f == 'W'), nz = z + (f == 'N') - (f == 'S');
				if (!is_floor(l, nx, nz))
					continue;
				int ni = cell_at(nx, nz);
				float a0, a1, b0, b1;
				edge_heights(l, i, f, &a0, &a1);
				edge_heights(l, ni, opposite(f), &b0, &b1);
				if (fabsf(a0 - b0) > 1e-4f || fabsf(a1 - b1) > 1e-4f)
					continue;
				int p = l->piece[i], q = l->piece[ni];
				if (p != q) {
					if (p >= 0 && q >= 0)
						continue;
					char r = l->pieces[p >= 0 ? p : q].rise;
					if ((f == 'N' || f == 'S') != (r == 'N' || r == 'S'))
						continue;
				}
				l->open[i] |= (uint8_t)(1 << k);
			}
		}
	}

	/* the tops: 4 m over the floor beside a solid cell (a ramp's low end), never under it; the rest
	 * from the nearest tops, the highest of those reaching it first */
	uint8_t *stage = xcalloc(GRID * GRID, 1);   /* 2 set, 1 in the next wave */
	int *cur = xmalloc(GRID * GRID * sizeof *cur), *next = xmalloc(GRID * GRID * sizeof *next), ncur = 0;
	for (int z = 0; z < GRID; z++) {
		for (int x = 0; x < GRID; x++) {
			int i = cell_at(x, z);
			if (is_floor(l, x, z))
				continue;
			float best = -1, high = -1;
			for (int k = 0; k < 4; k++) {
				char f = FACES[k];
				int nx = x + (f == 'E') - (f == 'W'), nz = z + (f == 'N') - (f == 'S');
				if (!is_floor(l, nx, nz))
					continue;
				float h0, h1;
				edge_heights(l, cell_at(nx, nz), opposite(f), &h0, &h1);
				best = fmaxf(best, l->base[cell_at(nx, nz)]);
				high = fmaxf(high, fmaxf(h0, h1));
			}
			if (best >= 0) {
				l->top[i] = fmaxf(best + H, high);
				stage[i] = 2;
				cur[ncur++] = i;
			}
		}
	}
	while (ncur) {
		int nnext = 0;
		for (int j = 0; j < ncur; j++) {
			int i = cur[j], x = i % GRID, z = i / GRID;
			static const int sx[4] = { 1, -1, 0, 0 }, sz[4] = { 0, 0, 1, -1 };
			for (int k = 0; k < 4; k++) {
				int nx = x + sx[k], nz = z + sz[k];
				if (nx < 0 || nx >= GRID || nz < 0 || nz >= GRID || is_floor(l, nx, nz))
					continue;
				int ni = cell_at(nx, nz);
				if (stage[ni] == 2)
					continue;
				if (stage[ni] == 0) {
					stage[ni] = 1;
					l->top[ni] = l->top[i];
					next[nnext++] = ni;
				} else {
					l->top[ni] = fmaxf(l->top[ni], l->top[i]);
				}
			}
		}
		for (int j = 0; j < nnext; j++)
			stage[next[j]] = 2;
		int *t = cur;
		cur = next;
		next = t;
		ncur = nnext;
	}
	for (int i = 0; i < GRID * GRID; i++) {
		if (!stage[i] && l->cells[i] == SOLID)
			l->top[i] = H;
	}
	free(stage);
	free(cur);
	free(next);
	return true;
}

/* The layout's keys, its skin, its tiles, its cells and their place; false after an error. */
static bool read_layout(struct ctx *c, struct rq_layout *l, const cJSON *root)
{
	for (const cJSON *k = root->child; k; k = k->next) {
		bool known = false;
		for (size_t i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++)
			known |= !strcmp(k->string, KEYS[i]);
		if (!known)
			problem(c, true, "keys a layout does not have", "the layout has a key \"%.40s\" RQ MOD does not know (a "
			        "layout's keys: skin, cells, at, levels, tiles, props, scatter, rough, seed, corners, start, exits, spots, "
			        "wide)", k->string);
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
	} else if (ends_with(js->valuestring, ".json")) {
		/* a skin file of the mod's own, its path from the mod's folder */
		l->own = own_skin_read(c, l->game, js->valuestring);
		if (l->own)
			l->skin = &l->own->s;
		else if (!c->nerrors)
			problem(c, true, "skin files that cannot be read", "the skin %.60s cannot be read", js->valuestring);
	} else {
		for (int i = 0; i < NSKINS; i++) {
			if (!strcmp(js->valuestring, SKINS[i].name))
				l->skin = &SKINS[i];
		}
		if (!l->skin)
			problem(c, true, "skins RQ MOD does not have", "skin \"%.40s\" is not one of RQ MOD's skins (%s), nor a skin "
			        "file of the mod's own (\"skins/crypt.json\")", js->valuestring, names);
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
	if (c->nerrors)
		return false;

	/* the heights: the floor at 0 m without levels, and always on a rough wall */
	const cJSON *jl = cJSON_GetObjectItemCaseSensitive(root, "levels");
	if (jl && !read_levels(c, l, jl, jc, ax, az, w, h))
		return false;
	if (jl && l->skin->rough) {
		int high = 0, fx = -1, fz = -1;
		for (int z = GRID - 1; z >= 0; z--) {
			for (int x = 0; x < GRID; x++) {
				int i = cell_at(x, z);
				if (l->cells[i] == SOLID || (!l->ramp[i] && l->base[i] == 0))
					continue;
				if (!high++) {
					fx = x;
					fz = z;
				}
			}
		}
		if (high) {
			problem(c, true, "heights on rough walls", "levels: %d floor cells are not at 0 m, the first cell %d,%d: the %s "
			        "skin's walls are rough, and its floor is all at 0 m (every level 0, or no levels)", high, fx, fz,
			        l->skin->name);
			return false;
		}
	}

	/* the scattered props: the skin's, unless the layout says not to */
	l->scatter = true;
	const cJSON *jsc = cJSON_GetObjectItemCaseSensitive(root, "scatter");
	if (jsc && !cJSON_IsBool(jsc)) {
		bool top = false;
		for (int r = 0; r < l->skin->nscatters; r++)
			top |= l->skin->scatters[r].top || l->skin->scatters[r].where == SCATTER_TOP;
		problem(c, true, "scatter of another shape", "scatter must be true or false: whether the %s skin scatters its "
		        "props over the floor%s (true without it)", l->skin->name, top ? " and the top" : "");
		return false;
	}
	if (jsc)
		l->scatter = cJSON_IsTrue(jsc);
	if (jsc && l->scatter && !l->skin->nscatters)
		problem(c, false, "scatter on a skin that scatters nothing", "scatter: the %s skin scatters nothing over its floor",
		        l->skin->name);

	/* the rough walls' variation and the draw's seed */
	l->rough = 1;
	const cJSON *jr = cJSON_GetObjectItemCaseSensitive(root, "rough");
	if (jr && !l->skin->rough) {
		problem(c, true, "rough on straight walls", "rough: the %s skin's walls are straight on the cells' sides; rough "
		        "is how much a natural skin's rough walls vary", l->skin->name);
		return false;
	}
	if (jr && (!cJSON_IsNumber(jr) || !(jr->valuedouble >= 0 && jr->valuedouble <= ROUGH_MOST))) {
		problem(c, true, "rough of another shape", "rough must be a number from 0 (the walls straight on the cells' "
		        "sides) to %g (twice the game's variation): 1, the game's, without it", (double)ROUGH_MOST);
		return false;
	}
	if (jr)
		l->rough = (float)jr->valuedouble;
	const cJSON *jseed = cJSON_GetObjectItemCaseSensitive(root, "seed");
	if (jseed && (!cJSON_IsNumber(jseed) || !(jseed->valuedouble >= 0 && jseed->valuedouble <= SEED_MOST) ||
	              jseed->valuedouble != floor(jseed->valuedouble))) {
		problem(c, true, "seed of another shape", "seed must be a whole number from 0 to %d: another draw of the "
		        "layout's rough walls, its scattered props and the patches on its floor and its top (0, the "
		        "builder's own, without it)", SEED_MOST);
		return false;
	}
	if (jseed) {
		l->seed = (uint32_t)jseed->valuedouble;
		/* an odd multiplier: each seed its own mix, 0 none */
		l->seed_mix = l->seed * 0x9e3779b1u;
	}
	return resolve_levels(c, l);
}

/* ---- the props ---- */

/* The most props a layout holds. */
#define MAX_PROPS 1024
/* A standing prop's place from its cell's middle (m, each way at most: into the cells beside it, as the
 * game's rocks and trees stand in the rock behind a wall), its size against the game's copy (the game's
 * own from a seventh of it to near four times). */
#define PROP_OFFSET_MAX 6.0f
#define PROP_SIZE_MIN 0.1f
#define PROP_SIZE_MAX 4.0f

static const char *const FACE_NAMES[4] = { "north", "east", "south", "west" };   /* FACES' order */

static int face_index(char f)
{
	const char *p = f ? strchr(FACES, f) : NULL;
	return p ? (int)(p - FACES) : -1;
}

/* Whether cell x, z's face f is a wall: the cell floor, the one across the face solid or off the grid. */
static bool face_is_wall(const struct rq_layout *l, int x, int z, char f)
{
	return is_floor(l, x, z) && !is_floor(l, x + (f == 'E') - (f == 'W'), z + (f == 'N') - (f == 'S'));
}

/* The step along face f toward the east (a north or south face) or the north (an east or west face). */
static void along(char f, int *dx, int *dz)
{
	*dx = f == 'N' || f == 'S';
	*dz = f == 'E' || f == 'W';
}

static void prop_list(const struct skin *s, char *out, size_t n)
{
	out[0] = 0;
	for (int i = 0; i < s->nprops; i++) {
		size_t len = strlen(out);
		snprintf(out + len, n - len, "%s%s", i ? ", " : "", s->props[i].name);
	}
}

/* The layout's props: each against a wall of its floor cell, a mesh prop over the faces its width
 * covers, a wall's tile on its face (or two), a free one in its cell's middle; false after an
 * error. */
static bool read_props(struct ctx *c, struct rq_layout *l, const cJSON *root)
{
	for (int i = 0; i < GRID * GRID * 4; i++)
		l->face_tile[i].col = -1;
	const cJSON *v = cJSON_GetObjectItemCaseSensitive(root, "props");
	if (!v)
		return true;
	int errors = c->nerrors;
	char names[300], example[80];
	prop_list(l->skin, names, sizeof names);
	/* a prop as the skin's first is written */
	bool first_free = l->skin->nprops && l->skin->props[0].how == PROP_FREE;
	snprintf(example, sizeof example, "{ \"kind\": \"%s\", \"at\": [x, z]%s }",
	         l->skin->nprops ? l->skin->props[0].name : "torch", first_free ? "" : ", \"face\": \"N\"");
	if (!cJSON_IsArray(v)) {
		problem(c, true, "props of another shape", "props must be a list: [%s] (the %s skin's props: %s)", example,
		        l->skin->name, names);
		return false;
	}
	int n = cJSON_GetArraySize(v);
	if (n > MAX_PROPS) {
		problem(c, true, "layouts with too many props", "props holds %d props: a layout holds %d at most", n, MAX_PROPS);
		return false;
	}
	l->props = xcalloc(n ? n : 1, sizeof *l->props);
	for (int i = 0; i < n; i++) {
		const cJSON *p = cJSON_GetArrayItem(v, i);
		char field[48];
		snprintf(field, sizeof field, "props[%d]", i + 1);
		if (!cJSON_IsObject(p)) {
			problem(c, true, "props of another shape", "%s must be %s", field, example);
			continue;
		}
		const cJSON *jk = NULL, *ja = NULL, *jf = NULL, *jsh = NULL, *jo = NULL, *jsz = NULL, *jt = NULL;
		bool ok = true;
		for (const cJSON *k = p->child; k; k = k->next) {
			if (!strcmp(k->string, "kind"))
				jk = k;
			else if (!strcmp(k->string, "at"))
				ja = k;
			else if (!strcmp(k->string, "face"))
				jf = k;
			else if (!strcmp(k->string, "shift"))
				jsh = k;
			else if (!strcmp(k->string, "offset"))
				jo = k;
			else if (!strcmp(k->string, "size"))
				jsz = k;
			else if (!strcmp(k->string, "turn"))
				jt = k;
			else {
				problem(c, true, "props of another shape", "%s has a key \"%.40s\" a prop does not have (kind, at, face, "
				        "shift, offset, size, turn)", field, k->string);
				ok = false;
			}
		}
		if (!ok)
			continue;
		int kind = -1;
		if (!cJSON_IsString(jk)) {
			problem(c, true, "props of another shape", "%s needs a kind, one of the %s skin's props (%s)", field,
			        l->skin->name, names);
			continue;
		}
		for (int k = 0; k < l->skin->nprops; k++) {
			if (!strcmp(jk->valuestring, l->skin->props[k].name))
				kind = k;
		}
		if (kind < 0) {
			problem(c, true, "props a skin does not have", "%s: \"%.40s\" is not one of the %s skin's props (%s)", field,
			        jk->valuestring, l->skin->name, names);
			continue;
		}
		const struct prop_kind *pk = &l->skin->props[kind];
		int x, z;
		char at_field[64];
		snprintf(at_field, sizeof at_field, "%s's at", field);
		if (!ja) {
			problem(c, true, "props of another shape", "%s (a %s) needs \"at\": the floor cell it stands in, [x, z]", field,
			        pk->name);
			continue;
		}
		if (!read_cell(c, ja, at_field, &x, &z, NULL))
			continue;
		if (pk->how != PROP_FREE && (jo || jsz || jt)) {
			problem(c, true, "props of another shape", "%s: a %s stands against its wall, by its face and shift: it has no "
			        "%s", field, pk->name, jo ? "offset" : jsz ? "size" : "turn");
			continue;
		}
		if (pk->how == PROP_FREE) {
			/* in its cell's middle or offset from it: on flat floor in a floor cell, or on the top in a solid
			 * cell of the room's square (one that stands on the top only there; in a forest any) */
			if (jf || jsh) {
				problem(c, true, "props of another shape", "%s: a %s stands in its cell (its middle, or offset from it): it "
				        "has no %s", field, pk->name, jf ? "face" : "shift");
				continue;
			}
			float oe = 0, on = 0, across = 1, up = 1, yaw = 0;
			if (jo) {
				const cJSON *je = cJSON_IsArray(jo) && cJSON_GetArraySize(jo) == 2 ? cJSON_GetArrayItem(jo, 0) : NULL;
				const cJSON *jn = je ? cJSON_GetArrayItem(jo, 1) : NULL;
				if (!cJSON_IsNumber(je) || !cJSON_IsNumber(jn) || !(je->valuedouble >= -PROP_OFFSET_MAX) ||
				    !(je->valuedouble <= PROP_OFFSET_MAX) || !(jn->valuedouble >= -PROP_OFFSET_MAX) ||
				    !(jn->valuedouble <= PROP_OFFSET_MAX)) {
					problem(c, true, "props of another shape", "%s: its offset must be [east, north], metres from its cell's "
					        "middle, each from %g to %g", field, -PROP_OFFSET_MAX, PROP_OFFSET_MAX);
					continue;
				}
				oe = (float)je->valuedouble;
				on = (float)jn->valuedouble;
			}
			if (jsz) {
				/* one size, or one across and one up */
				const cJSON *jac = jsz, *jup = jsz;
				if (cJSON_IsArray(jsz)) {
					jac = cJSON_GetArraySize(jsz) == 2 ? cJSON_GetArrayItem(jsz, 0) : NULL;
					jup = jac ? cJSON_GetArrayItem(jsz, 1) : NULL;
				}
				if (!cJSON_IsNumber(jac) || !cJSON_IsNumber(jup) || !(jac->valuedouble >= PROP_SIZE_MIN) ||
				    !(jac->valuedouble <= PROP_SIZE_MAX) || !(jup->valuedouble >= PROP_SIZE_MIN) ||
				    !(jup->valuedouble <= PROP_SIZE_MAX)) {
					problem(c, true, "props of another shape", "%s: its size must be a number from %g to %g, against the "
					        "game's copy (1), or [across, up], each so", field, PROP_SIZE_MIN, PROP_SIZE_MAX);
					continue;
				}
				across = (float)jac->valuedouble;
				up = (float)jup->valuedouble;
			}
			if (jt) {
				if (!cJSON_IsNumber(jt) || !(jt->valuedouble >= -360) || !(jt->valuedouble <= 360)) {
					problem(c, true, "props of another shape", "%s: its turn must be a number of degrees from -360 to 360, "
					        "clockwise seen from above from the game's copy as it stands", field);
					continue;
				}
				yaw = -(float)jt->valuedouble * TWO_PI / 360;
			}
			bool on_top = !is_floor(l, x, z);
			bool past = x < l->x0 || x > l->x1 || z < l->z0 || z > l->z1;
			int in_stream = x >= 0 && x < GRID && z >= 0 && z < GRID ? l->stream[cell_at(x, z)] : 0;
			if (pk->top && in_stream) {
				problem(c, true, "props in the stream", "%s (a %s) is on cell %d,%d, where the stream runs on from the %c "
				        "exit to the room's edge: a %s stands on the top, in a solid cell the stream leaves", field,
				        pk->name, x, z, "NSEW"[in_stream - 1], pk->name);
				continue;
			}
			if (pk->top && !on_top) {
				problem(c, true, "props on the floor", "%s (a %s) is on cell %d,%d, which is floor: a %s stands on the "
				        "top, in a solid cell ('#')", field, pk->name, x, z, pk->name);
				continue;
			}
			if (on_top && !pk->top && !l->skin->top_map) {
				problem(c, true, "props on solid cells", "%s (a %s) is on cell %d,%d, which is solid: it stands in a floor "
				        "cell", field, pk->name, x, z);
				continue;
			}
			if (on_top && past) {
				if (pk->top)
					problem(c, true, "props off the top", "%s (a %s) is on cell %d,%d, past the room's top: the top covers "
					        "cells %d,%d to %d,%d (the game's 30 by 30 in the middle of the grid, or 3 cells past the floor)",
					        field, pk->name, x, z, l->x0, l->z0, l->x1, l->z1);
				else
					problem(c, true, "props off the top", "%s (a %s) is on cell %d,%d, solid and past the room's top: a %s "
					        "stands in a floor cell, or on the top in a solid cell of cells %d,%d to %d,%d", field, pk->name, x,
					        z, pk->name, l->x0, l->z0, l->x1, l->z1);
				continue;
			}
			if (on_top && jo) {
				/* its point on the top of a solid cell of the square too, not over the floor */
				int px = (int)floorf((CELL * x + CELL / 2 + oe) / CELL), pz = (int)floorf((CELL * z + CELL / 2 + on) / CELL);
				if (is_floor(l, px, pz) || px < l->x0 || px > l->x1 || pz < l->z0 || pz > l->z1) {
					problem(c, true, "props on the floor", "%s (a %s) is offset to cell %d,%d, which is %s: a %s on the top "
					        "stands in a solid cell of the room's square", field, pk->name, px, pz,
					        is_walk(l, px, pz) ? "floor" : is_floor(l, px, pz) ? "the stream past an exit" : "past the top",
					        pk->name);
					continue;
				}
			}
			if (!on_top && l->ramp[cell_at(x, z)]) {
				problem(c, true, "props on ramps", "%s (a %s) is on cell %d,%d, which is a ramp: a prop stands on flat "
				        "floor", field, pk->name, x, z);
				continue;
			}
			struct placed *pl = &l->props[l->nprops++];
			pl->kind = kind;
			pl->x = x;
			pl->z = z;
			pl->face = 0;
			pl->shift = 0;
			pl->off_e = oe;
			pl->off_n = on;
			pl->across = across;
			pl->up = up;
			pl->yaw = yaw;
			pl->turned = jt != NULL;
			pl->on_top = on_top;
			continue;
		}
		const char *f = cJSON_IsString(jf) ? jf->valuestring : NULL;
		if (!f || !f[0] || f[1] || face_index(f[0]) < 0) {
			problem(c, true, "props of another shape", "%s (a %s) needs a face: \"N\", \"E\", \"S\" or \"W\", the side of "
			        "its cell whose wall it stands against", field, pk->name);
			continue;
		}
		float shift = 0;
		if (jsh && pk->how == PROP_TILE) {
			problem(c, true, "props of another shape", "%s: a %s takes the whole face of its cell%s: it has no shift", field,
			        pk->name, pk->ntiles > 1 ? " and the next" : "");
			continue;
		}
		if (jsh) {
			if (!cJSON_IsNumber(jsh) || !(jsh->valuedouble >= -2 && jsh->valuedouble <= 2)) {
				problem(c, true, "props of another shape", "%s: its shift must be a number of metres from -2 to 2, along "
				        "the wall from the middle of its cell's face (east on a north or south face, north on an east or "
				        "west face)", field);
				continue;
			}
			shift = (float)jsh->valuedouble;
		}
		char face = f[0];
		int fi = face_index(face);
		if (!is_floor(l, x, z)) {
			problem(c, true, "props on solid cells", "%s (a %s) is on cell %d,%d, which is solid: a prop stands in a "
			        "floor cell, against one of its walls", field, pk->name, x, z);
			continue;
		}
		if (!face_is_wall(l, x, z, face)) {
			problem(c, true, "props with no wall behind them", "%s (a %s): cell %d,%d has no wall on its %s side (the "
			        "cell beside it is floor): a prop stands against a wall", field, pk->name, x, z, FACE_NAMES[fi]);
			continue;
		}
		int ci = cell_at(x, z);
		if (l->ramp[ci]) {
			problem(c, true, "props on ramps", "%s (a %s) is on cell %d,%d, which is %s: a prop stands on flat floor",
			        field, pk->name, x, z, l->piece[ci] >= 0 ? "stairs" : "a ramp");
			continue;
		}
		int dx, dz;
		along(face, &dx, &dz);
		if (pk->how == PROP_TILE) {
			bool placed = true;
			for (int t = 0; t < pk->ntiles && placed; t++) {
				int cx = x + dx * t, cz = z + dz * t;
				if (t && face_is_wall(l, cx, cz, face) &&
				    (l->ramp[cell_at(cx, cz)] || fabsf(l->ch[cell_at(cx, cz)][0] - l->ch[ci][0]) > 1e-3f)) {
					problem(c, true, "props over floor of two heights", "%s (a %s) takes cell %d,%d's %s side too, whose "
					        "floor is not as high as its own cell's: its two faces stand on floor of one height", field,
					        pk->name, cx, cz, FACE_NAMES[fi]);
					placed = false;
					break;
				}
				if (!face_is_wall(l, cx, cz, face)) {
					problem(c, true, "props with no wall behind them", "%s (a %s) takes cell %d,%d's %s side too, which "
					        "has no wall: it covers its cell's face and the next one %s", field, pk->name, cx, cz,
					        FACE_NAMES[fi], dx ? "east" : "north");
					placed = false;
					break;
				}
				if (l->face_tile[(cx + GRID * cz) * 4 + fi].col >= 0) {
					problem(c, true, "props on one face", "%s (a %s) is on cell %d,%d's %s side, which another prop's "
					        "tile already takes", field, pk->name, cx, cz, FACE_NAMES[fi]);
					placed = false;
				}
			}
			if (!placed)
				continue;
			/* left to right seen from the floor: from the west on a north face, the east on a south one, the
			 * north on an east one, the south on a west one */
			bool flip = face == 'S' || face == 'E';
			for (int t = 0; t < pk->ntiles; t++) {
				int cx = x + dx * t, cz = z + dz * t;
				l->face_tile[(cx + GRID * cz) * 4 + fi] = pk->tiles[flip ? pk->ntiles - 1 - t : t];
			}
		} else {
			/* the faces under its width, past half a metre of each: a wall, or a solid cell it goes into
			 * (behind the wall across it, as a door's frame goes into a corridor's sides) */
			float lo = shift - pk->width / 2, hi = shift + pk->width / 2;
			bool placed = true;
			for (int k = -3; k <= 3 && placed; k++) {
				float a = 4.0f * k - 2, b = 4.0f * k + 2;
				float over = (hi < b ? hi : b) - (lo > a ? lo : a);
				if (k == 0 || over <= 0.5f)
					continue;
				int cx = x + dx * k, cz = z + dz * k;
				if (is_floor(l, cx, cz) && !face_is_wall(l, cx, cz, face)) {
					problem(c, true, "props with no wall behind them", "%s (a %s, %.1f m wide) covers cell %d,%d's %s "
					        "side too, which is open floor: move it along the wall (its shift) or give it a wall there",
					        field, pk->name, pk->width, cx, cz, FACE_NAMES[fi]);
					placed = false;
				} else if (is_floor(l, cx, cz) && (l->ramp[cell_at(cx, cz)] ||
				                                   fabsf(l->ch[cell_at(cx, cz)][0] - l->ch[ci][0]) > 1e-3f)) {
					problem(c, true, "props over floor of two heights", "%s (a %s, %.1f m wide) covers cell %d,%d's %s "
					        "side too, whose floor is not as high as its own cell's: move it along the wall (its shift) "
					        "or give the floor under it one height", field, pk->name, pk->width, cx, cz, FACE_NAMES[fi]);
					placed = false;
				}
			}
			if (!placed)
				continue;
		}
		struct placed *pl = &l->props[l->nprops++];
		pl->kind = kind;
		pl->x = x;
		pl->z = z;
		pl->face = face;
		pl->shift = shift;
	}
	return c->nerrors == errors;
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

/* A quarter of a large picture of 2 by 2 squares from col, row (0 north-west, 1 north-east, 2
 * south-west, 3 south-east): the picture taken a pixel inside its outer edge, its quarters meeting
 * without a seam. */
static struct rect large_rect(const struct skin *s, int col, int row, int q)
{
	float half = (float)(2 * s->tile_px - 2 * s->inset_px) / 2;
	struct rect r;
	r.u0 = ((float)(col * s->tile_px + s->inset_px) + half * (float)(q & 1)) / (float)s->pic_w;
	r.v0 = ((float)(row * s->tile_px + s->inset_px) + half * (float)(q >> 1)) / (float)s->pic_h;
	r.w = half / (float)s->pic_w;
	r.h = half / (float)s->pic_h;
	return r;
}

/* A hash of a place and a salt: the same layout always gives the same room, and its "seed" another
 * (0 none, so a layout without it gives the room it gave before the key). */
static uint32_t place_hash(const struct rq_layout *l, int x, int z, uint32_t salt)
{
	uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)z * 19349663u ^ salt * 83492791u;
	h ^= l->seed_mix;
	h ^= h >> 13;
	h *= 0x5bd1e995u;
	h ^= h >> 15;
	h *= 0x27d4eb2du;
	h ^= h >> 16;
	return h;
}

/* From the hash: a number from 0 to 1 (below 1), from -1 to 1 most often near 0 (a triangle's). */
static float hash_unit(const struct rq_layout *l, int x, int z, uint32_t salt)
{
	return (float)(place_hash(l, x, z, salt) >> 8) / 16777216.0f;
}

static float hash_tri(const struct rq_layout *l, int x, int z, uint32_t salt)
{
	return hash_unit(l, x, z, salt) + hash_unit(l, x, z, salt + 7919) - 1;
}

/* The large pictures of the mixes that have them: from the south-west, each block of 2 by 2 cells of
 * one character, none taken yet, takes one by the share (a hash of its south-west cell). */
static void place_quarters(struct rq_layout *l)
{
	memset(l->quarter, -1, sizeof l->quarter);
	for (int z = 0; z + 1 < GRID; z++) {
		for (int x = 0; x + 1 < GRID; x++) {
			uint8_t me = l->cells[cell_at(x, z)];
			if (me == SOLID || l->skin->floors[l->tile_of[me]].kind != TILE_MIX_LARGE)
				continue;
			static const int dx[4] = { 0, 1, 0, 1 }, dz[4] = { 1, 1, 0, 0 };   /* the quarters' cells */
			bool free = true;
			for (int q = 0; q < 4 && free; q++) {
				int i = cell_at(x + dx[q], z + dz[q]);
				free = l->cells[i] == me && l->quarter[i] < 0;
			}
			if (!free || place_hash(l, x, z, 1) % 1000 >= (uint32_t)l->skin->floors[l->tile_of[me]].share)
				continue;
			for (int q = 0; q < 4; q++)
				l->quarter[cell_at(x + dx[q], z + dz[q])] = (int8_t)q;
		}
	}
	/* the top's patches, in a skin that has them: each block of 2 by 2 solid cells of the room's
	 * square, none taken yet, by the skin's share */
	memset(l->top_quarter, -1, sizeof l->top_quarter);
	for (int z = l->z0; l->skin->top_patches && z < l->z1; z++) {
		for (int x = l->x0; x < l->x1; x++) {
			static const int dx[4] = { 0, 1, 0, 1 }, dz[4] = { 1, 1, 0, 0 };
			bool free = true;
			for (int q = 0; q < 4 && free; q++)
				free = !is_floor(l, x + dx[q], z + dz[q]) && l->top_quarter[cell_at(x + dx[q], z + dz[q])] < 0;
			if (!free || place_hash(l, x, z, 2) % 1000 >= (uint32_t)l->skin->top_patches)
				continue;
			for (int q = 0; q < 4; q++)
				l->top_quarter[cell_at(x + dx[q], z + dz[q])] = (int8_t)q;
		}
	}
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

/* A convex polygon of its own points, facing n: a quad as quad() makes it, more points as a fan. */
static void polygon(struct geo *g, float p[][3], const float n[3], float uv[][2], float luv[][2], float col[][4], int m)
{
	if (m == 4) {
		quad(g, p, n, uv, luv, col);
		return;
	}
	uint32_t at[8];
	for (int k = 0; k < m; k++)
		at[k] = geo_point(g, p[k], n, uv[k], luv[k], col[k]);
	float e1[3], e2[3];
	for (int k = 0; k < 3; k++) {
		e1[k] = p[1][k] - p[0][k];
		e2[k] = p[2][k] - p[0][k];
	}
	float cr[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
	bool fwd = cr[0] * n[0] + cr[1] * n[1] + cr[2] * n[2] >= 0;
	for (int k = 1; k + 1 < m; k++) {
		if (fwd)
			geo_tri(g, at[0], at[k], at[k + 1]);
		else
			geo_tri(g, at[0], at[k + 1], at[k]);
	}
}

/* A polygon in (t, y) cut to y >= y0 (above) or y <= y0. */
static int clip_y(float in[][2], int n, float y0, bool above, float out[][2])
{
	int m = 0;
	for (int k = 0; k < n; k++) {
		const float *a = in[k], *b = in[(k + 1) % n];
		bool ina = above ? a[1] >= y0 : a[1] <= y0, inb = above ? b[1] >= y0 : b[1] <= y0;
		if (ina) {
			out[m][0] = a[0];
			out[m][1] = a[1];
			m++;
		}
		if (ina != inb) {
			float s = (y0 - a[1]) / (b[1] - a[1]);
			out[m][0] = a[0] + (b[0] - a[0]) * s;
			out[m][1] = y0;
			m++;
		}
	}
	return m;
}

/* A polygon in (t, y) without points twice over or on a straight side. */
static int tidy(float p[][2], int m)
{
	int n = 0;
	for (int k = 0; k < m; k++) {
		if (n && fabsf(p[k][0] - p[n - 1][0]) < 1e-6f && fabsf(p[k][1] - p[n - 1][1]) < 1e-5f)
			continue;
		p[n][0] = p[k][0];
		p[n][1] = p[k][1];
		n++;
	}
	while (n > 1 && fabsf(p[n - 1][0] - p[0][0]) < 1e-6f && fabsf(p[n - 1][1] - p[0][1]) < 1e-5f)
		n--;
	for (bool again = true; again && n >= 3;) {
		again = false;
		for (int k = 0; k < n; k++) {
			const float *a = p[(k + n - 1) % n], *b = p[k], *c = p[(k + 1) % n];
			float cr = (b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0]);
			if (fabsf(cr) < 1e-7f) {
				memmove(p[k], p[k + 1], (size_t)(n - k - 1) * sizeof p[0]);
				n--;
				again = true;
				break;
			}
		}
	}
	return n;
}

/* An upright face from the ground point left to right (x, z in the file's terms) as seen from its
 * front, facing n, from its foot (b0 at the left, b1 at the right) to its top (t0, t1, never under
 * its foot): in bands of the skin's height from its lowest point, each with a square (the first band
 * first's, a prop's, the others rest's), the square's foot at the band's foot; its points' light from
 * foot (at the face's foot) to top over the first 4 m. The bands drawn. */
static int upright_face(struct geo *g, const struct rq_layout *l, const float left[2], const float right[2], float b0,
                        float b1, float t0, float t1, const float n[3], struct rect first, struct rect rest,
                        const float foot[4], const float top[4])
{
	const float H = l->skin->height;
	float lo = fminf(b0, b1), hi = fmaxf(t0, t1);
	int bands = 0;
	for (int band = 0;; band++) {
		float y0 = lo + H * (float)band, y1 = y0 + H;
		if (y0 >= hi - 1e-4f)
			break;
		float face[4][2] = { { 0, b0 }, { 1, b1 }, { 1, t1 }, { 0, t0 } }, cut[8][2], pt[8][2];
		int m = clip_y(face, 4, y0, true, cut);
		m = clip_y(cut, m, y1, false, pt);
		m = tidy(pt, m);
		if (m < 3)
			continue;
		struct rect r = band ? rest : first;
		float p[8][3], uv[8][2], luv[8][2], col[8][4];
		for (int k = 0; k < m; k++) {
			float t = pt[k][0], y = pt[k][1];
			p[k][0] = left[0] + (right[0] - left[0]) * t;
			p[k][1] = y;
			p[k][2] = left[1] + (right[1] - left[1]) * t;
			uv[k][0] = r.u0 + r.w * t;
			uv[k][1] = r.v0 + r.h * (1 - (y - y0) / H);
			white_spot(&l->light, luv[k]);
			float f = (y - (b0 + (b1 - b0) * t)) / H;
			f = f < 0 ? 0 : f > 1 ? 1 : f;
			for (int q = 0; q < 4; q++)
				col[k][q] = foot[q] + (top[q] - foot[q]) * f;
		}
		polygon(g, p, n, uv, luv, col, m);
		bands++;
	}
	return bands;
}

/* A cell's floor over cell x, z with its corners' heights h (south-west, south-east, north-east,
 * north-west), lying on them: a flat one facing up, a ramp's facing up its slope. */
static void cell_quad(struct geo *g, const struct rq_layout *l, int x, int z, const float h[4], struct rect r,
                      float col[4][4], bool lit)
{
	float p[4][3] = {
		{ CELL * x, h[0], -CELL * z }, { CELL * x + CELL, h[1], -CELL * z },
		{ CELL * x + CELL, h[2], -CELL * z - CELL }, { CELL * x, h[3], -CELL * z - CELL },
	};
	float uv[4][2] = { { r.u0, r.v0 + r.h }, { r.u0 + r.w, r.v0 + r.h }, { r.u0 + r.w, r.v0 }, { r.u0, r.v0 } };
	float luv[4][2];
	for (int k = 0; k < 4; k++) {
		if (lit)
			project(&l->light, p[k], luv[k]);
		else
			white_spot(&l->light, luv[k]);
	}
	float n[3] = { 0, 1, 0 };
	if (h[0] != h[1] || h[0] != h[2] || h[0] != h[3]) {
		float e1[3], e2[3];
		for (int k = 0; k < 3; k++) {
			e1[k] = p[1][k] - p[0][k];
			e2[k] = p[3][k] - p[0][k];
		}
		n[0] = e1[1] * e2[2] - e1[2] * e2[1];
		n[1] = e1[2] * e2[0] - e1[0] * e2[2];
		n[2] = e1[0] * e2[1] - e1[1] * e2[0];
		float len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
		float s = (n[1] < 0 ? -1.0f : 1.0f) / (len > 0 ? len : 1);
		for (int k = 0; k < 3; k++)
			n[k] *= s;
	}
	quad(g, p, n, uv, luv, col);
}

static bool same_cell(const struct rq_layout *l, int x, int z, uint8_t me)
{
	return x >= 0 && x < GRID && z >= 0 && z < GRID && l->cells[x + GRID * z] == me;
}

/* Whether the patch of character me goes on across the corner toward (x + dx, z + dz) alone: the
 * cell across it of me, the two beside it floor of another character (a wall's corner between
 * them keeps two patches apart). */
static bool across_corner(const struct rq_layout *l, int x, int z, int dx, int dz, uint8_t me)
{
	return same_cell(l, x + dx, z + dz, me) && is_floor(l, x + dx, z) && is_floor(l, x, z + dz) &&
	       !same_cell(l, x + dx, z, me) && !same_cell(l, x, z + dz, me);
}

/* The floor tile of a floor cell, a nine-patch's square by its neighbours of the same character:
 * two patches of one tile side by side are two characters ("c" and "r" both the carpet). A patch
 * that goes on only across a cell's corner, over open floor, counts on both of the corner's sides:
 * a ring round a hole, its corners cut, takes the border of the square it fills, as the game's
 * rooms draw one, while two patches whose corners meet at a wall's corner keep their own. */
static struct rect floor_rect(const struct rq_layout *l, int x, int z)
{
	const struct skin *s = l->skin;
	int t = l->tile_of[l->cells[x + GRID * z]];
	const struct tile *tl = &s->floors[t];
	if (tl->kind == TILE_ONE)
		return tile_rect(s, tl->col, tl->row);
	if (tl->kind == TILE_CHECKER)
		return (x + z) % 2 ? tile_rect(s, tl->col2, tl->row2) : tile_rect(s, tl->col, tl->row);
	if (tl->kind == TILE_LARGE)
		return large_rect(s, tl->col, tl->row, (z & 1) ? (x & 1) : 2 + (x & 1));
	if (tl->kind == TILE_MIX_LARGE && l->quarter[cell_at(x, z)] >= 0) {
		int q = l->quarter[cell_at(x, z)];
		if (tl->corners)
			return tile_rect(s, tl->col + 2 * (q & 1), tl->row + 2 * (q >> 1));
		return large_rect(s, tl->col, tl->row, q);
	}
	if (tl->kind == TILE_MIX || tl->kind == TILE_MIX_LARGE) {
		/* a hash of the cell, so a layout always gives the same floor */
		uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)z * 19349663u;
		h ^= h >> 13;
		h *= 0x5bd1e995u;
		h ^= h >> 15;
		int total = 0;
		for (int i = 0; i < tl->nmix; i++)
			total += tl->mix[i].weight;
		int pick = (int)(h % (uint32_t)total);
		for (int i = 0; i < tl->nmix; i++) {
			if (pick < tl->mix[i].weight)
				return tile_rect(s, tl->mix[i].col, tl->mix[i].row);
			pick -= tl->mix[i].weight;
		}
		return tile_rect(s, tl->mix[0].col, tl->mix[0].row);
	}
	uint8_t me = l->cells[x + GRID * z];
	bool w = same_cell(l, x - 1, z, me), e = same_cell(l, x + 1, z, me);
	bool n = same_cell(l, x, z + 1, me), so = same_cell(l, x, z - 1, me);
	bool ne = across_corner(l, x, z, 1, 1, me), nw = across_corner(l, x, z, -1, 1, me);
	bool se = across_corner(l, x, z, 1, -1, me), sw = across_corner(l, x, z, -1, -1, me);
	w = w || nw || sw;
	e = e || ne || se;
	n = n || ne || nw;
	so = so || se || sw;
	int col = !w && e ? 0 : w && !e ? 2 : 1;
	int row = !n && so ? 0 : n && !so ? 2 : 1;
	return tile_rect(s, tl->col + col, tl->row + row);
}

/* The foot of cell x, z's wall on face f: its floor's lowest point there. */
static float wall_foot(const struct rq_layout *l, int x, int z, char f)
{
	float h0, h1;
	edge_heights(l, cell_at(x, z), f, &h0, &h1);
	return fminf(h0, h1);
}

/* Whether the wall on face f of cell x, z goes on into cell x2, z2's: a wall there too, its foot as
 * high. */
static bool wall_goes_on(const struct rq_layout *l, int x, int z, int x2, int z2, char f)
{
	return face_is_wall(l, x2, z2, f) && fabsf(wall_foot(l, x2, z2, f) - wall_foot(l, x, z, f)) < 1e-3f;
}

/* The skin's square of cell x, z's wall on face f by the wall's place in its straight wall seen from
 * the floor (its left end, its middle, its right end, a wall of one cell). */
static struct rect wall_plain(const struct rq_layout *l, int x, int z, char f)
{
	const struct skin *s = l->skin;
	/* the step to the left seen from the floor: looking north the west, south the east, east the
	 * north, west the south */
	int lx = f == 'N' ? -1 : f == 'S' ? 1 : 0, lz = f == 'E' ? 1 : f == 'W' ? -1 : 0;
	bool left = wall_goes_on(l, x, z, x + lx, z + lz, f), right = wall_goes_on(l, x, z, x - lx, z - lz, f);
	struct square q = left && right ? s->wall_mid : left ? s->wall_right : right ? s->wall_left : s->wall_one;
	return tile_rect(s, q.col, q.row);
}

/* The square of cell x, z's wall on face f at its foot: a prop's, else the skin's. */
static struct rect wall_rect(const struct rq_layout *l, int x, int z, char f)
{
	const struct square *o = &l->face_tile[(x + GRID * z) * 4 + face_index(f)];
	if (o->col >= 0)
		return tile_rect(l->skin, o->col, o->row);
	return wall_plain(l, x, z, f);
}

/* Whether the edge between floor cells i and ni (across face f of i) is a side of a piece of stairs
 * across its rise, where its low wall stands. */
static bool stairs_side(const struct rq_layout *l, int i, int ni, char f)
{
	int p = l->piece[i] >= 0 ? l->piece[i] : l->piece[ni];
	if (p < 0 || l->piece[i] == l->piece[ni])
		return false;
	char r = l->pieces[p].rise;
	return (f == 'N' || f == 'S') != (r == 'N' || r == 'S');
}

/* Whether the corner between cells (cx - 1 .. cx, cz - 1 .. cz) touches a floor cell. */
static bool corner_on_floor(const struct rq_layout *l, int cx, int cz)
{
	return is_floor(l, cx - 1, cz - 1) || is_floor(l, cx, cz - 1) || is_floor(l, cx - 1, cz) || is_floor(l, cx, cz);
}

/* The ground point at t along cell x, z's edge on face f, from its west end to its east end (a north
 * or south face) or its south end to its north end (an east or west face), in the file's terms. */
static void edge_point(int x, int z, char f, float t, float out[2])
{
	float X0 = CELL * x, X1 = CELL * x + CELL, S = -CELL * z, Nn = -CELL * z - CELL;
	switch (f) {
	case 'N': out[0] = X0 + CELL * t; out[1] = Nn; break;
	case 'S': out[0] = X0 + CELL * t; out[1] = S; break;
	case 'E': out[0] = X1; out[1] = S - CELL * t; break;
	default: out[0] = X0; out[1] = S - CELL * t; break;
	}
}

/* An upright face on cell x, z's edge on face f, from ta to tb along it (edge_point's way), from its
 * foot (fa at ta, fb at tb) to its top (ha, hb): facing out of the cell over the face (out), else
 * into it. The bands drawn. */
static int edge_face(struct geo *g, const struct rq_layout *l, int x, int z, char f, float ta, float tb, float fa,
                     float fb, float ha, float hb, bool out, struct rect first, struct rect rest, const float foot[4],
                     const float top[4])
{
	float pa[2], pb[2], n[3] = { 0, 0, 0 };
	edge_point(x, z, f, ta, pa);
	edge_point(x, z, f, tb, pb);
	float s = out ? 1.0f : -1.0f;
	switch (f) {
	case 'N': n[2] = -s; break;   /* the file's z is minus the metres north */
	case 'S': n[2] = s; break;
	case 'E': n[0] = s; break;
	default: n[0] = -s; break;
	}
	/* the face's left seen from its front: the edge's east or north end (tb) when its front looks
	 * south (out of a north face, into a south one), west (into an east face, out of a west one) */
	bool rev = out ? (f == 'N' || f == 'W') : (f == 'S' || f == 'E');
	return upright_face(g, l, rev ? pb : pa, rev ? pa : pb, rev ? fb : fa, rev ? fa : fb, rev ? hb : ha, rev ? ha : hb,
	                    n, first, rest, foot, top);
}

/* What the drawn mesh holds, counted. */
struct counts {
	int floor, walls, top, skirt;   /* quads (a wall each face toward a solid cell, its bands one) */
	int drops;                      /* the walls that are a drop's cliffs */
	int ledges, steps;              /* edges between floors of two heights, between tops of two heights */
};

/* The top of the square's edge cell x, z, where the skirt reaches: a solid cell's, else 4 m over the
 * floor's highest point. */
static float edge_top(const struct rq_layout *l, int x, int z)
{
	int i = cell_at(x, z);
	return is_floor(l, x, z) ? cell_high(l, i) + l->skin->height : l->top[i];
}

static void build_skirt(struct rq_layout *l, struct geo *g, struct counts *k);

/* A rough wall's three points at a grid corner (foot, middle, top; m east, m north), the middle's
 * height and the top's: the corner's own place, but on a corner of the floor's outline. At a drop's
 * corner the three are its cliff's edge (at the floor), middle and bottom, top_y under 0, and the walk
 * mesh's point (we, wn) is the rock's foot drawn there, short of the edge, along (ie, in) into the
 * solid; elsewhere the walk mesh's point is the foot. */
struct rough_corner {
	float e[3], n[3];
	float mid_y, top_y;
	bool drop;
	float we, wn, ie, in;
	/* on the outline: its kind (1 a straight wall's, 2 the floor's outer corner, 3 its inner corner; 0
	 * not on it), the rock (or the open) two cells deep behind it, placed by the layout's "corners" */
	int8_t kind;
	bool deep, pin;
};

/* How far a rough wall's point goes from its corner on each axis at most (m). Into a strip of rock one
 * cell wide the tops of its two walls stay apart (REACH, CORNER_REACH); into rock two cells deep or
 * more a wall reaches as far as the game's (its straight walls' tops 0.52 to 2.96 m into the rock from
 * the 5th to the 95th percentile, its inner corners' 3.25 m along the diagonal, 2.3 an axis). */
#define ROUGH_REACH 1.7f
#define ROUGH_REACH_DEEP 3.0f
#define ROUGH_ALONG 1.6f
#define ROUGH_CORNER_REACH 1.5f
#define ROUGH_CORNER_DEEP 3.0f
#define ROUGH_CORNER_ALONG 1.0f
/* A drop's cliff the same way, its bottom further out: into open sky two cells deep or more as far as
 * the Mountain's (its straight cliffs' bottoms 2.2 to 5.7 m out from the 5th to the 95th percentile,
 * its inner corners' 4.9 m along the diagonal), into a strip one cell wide its two cliffs apart. */
#define DROP_REACH 1.9f
#define DROP_REACH_DEEP 6.0f
#define DROP_CORNER_REACH 1.7f
#define DROP_CORNER_DEEP 4.5f
/* The spread of each of a corner's points along the wall about the corner's own move (m). */
#define ROUGH_LEAN 0.15f
/* A point's draw about its mean: a triangle this many times its spread wide on each side, so its
 * spread is the game's (a triangle's is 0.41 of its half-width). */
#define ROUGH_DRAW 2.449f
/* How far a floor cell's or a top cell's corners turn at each corner at least (the cross of its sides,
 * m²; a square cell's is 16), and a wall's middle points apart along it (m): no fold, no sliver. */
#define ROUGH_TURN_MIN 0.5f
#define ROUGH_APART_MIN 0.5f
/* How far each of a wall's points stands past the one under it, into the rock, at least (m). */
#define ROUGH_STEP_MIN 0.05f
/* How much a cell's points that would fold are drawn back toward its corners at each try. */
#define ROUGH_DRAW_BACK 0.8f

static float clampf(float v, float lo, float hi)
{
	return v < lo ? lo : v > hi ? hi : v;
}

/* Whether four points (m east, m north; south-west, south-east, north-east, north-west) turn the same
 * way at each corner by at least ROUGH_TURN_MIN: a cell on them neither folds nor is a sliver. */
static bool rough_quad_ok(const float pe[4], const float pn[4])
{
	for (int k = 0; k < 4; k++) {
		int a = k, b = (k + 1) & 3, c = (k + 2) & 3;
		float cr = (pe[b] - pe[a]) * (pn[c] - pn[b]) - (pn[b] - pn[a]) * (pe[c] - pe[b]);
		if (cr < ROUGH_TURN_MIN)
			return false;
	}
	return true;
}

/* Whether a rough wall's tier between corners a and b (tier 0 from the foot to the middle, 1 from the
 * middle to the top; the wall's solid side dx, dz) faces the floor and does not overhang, split along
 * either diagonal: a wall short between two corners drawn toward each other and leaning unlike at its
 * two ends twists, and one of its triangles turns over. A drop's cliff faces away from the floor and
 * up. */
static bool rough_wall_ok(const struct rough_corner *a, const struct rough_corner *b, int t, int dx, int dz)
{
	float ya0 = t ? a->mid_y : 0, yb0 = t ? b->mid_y : 0, ya1 = t ? a->top_y : a->mid_y, yb1 = t ? b->top_y : b->mid_y;
	/* a drop's cliff faces away from the floor, down and out */
	float way = a->drop ? -1.0f : 1.0f;
	const float q[4][3] = {
		{ a->e[t], ya0, a->n[t] }, { b->e[t], yb0, b->n[t] }, { b->e[t + 1], yb1, b->n[t + 1] },
		{ a->e[t + 1], ya1, a->n[t + 1] },
	};
	static const int tri[4][3] = { { 0, 1, 2 }, { 0, 2, 3 }, { 0, 1, 3 }, { 1, 2, 3 } };
	float ref = 0;
	for (int k = 0; k < 4; k++) {
		const float *p0 = q[tri[k][0]], *p1 = q[tri[k][1]], *p2 = q[tri[k][2]];
		float u[3] = { p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2] };
		float v[3] = { p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2] };
		float c[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
		float len = sqrtf(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
		if (len < 1e-4f)
			continue;
		/* toward the floor (minus the solid side) and up, by the same turn for all four */
		float floor_way = -way * (c[0] * (float)dx + c[2] * (float)dz) / len, up = c[1] / len;
		if (ref == 0)
			ref = floor_way < 0 ? -1.0f : 1.0f;
		if (floor_way * ref < 0.1f || up * ref < -0.05f)
			return false;
	}
	return true;
}

/* A corner's points drawn back toward the corner itself; false for a corner the layout places, which
 * stays. */
static bool rough_draw_back(struct rough_corner *rc, int cx, int cz)
{
	struct rough_corner *c = &rc[cx + CORNERS * cz];
	if (c->pin)
		return false;
	for (int t = 0; t < 3; t++) {
		c->e[t] = CELL * cx + (c->e[t] - CELL * cx) * ROUGH_DRAW_BACK;
		c->n[t] = CELL * cz + (c->n[t] - CELL * cz) * ROUGH_DRAW_BACK;
	}
	return true;
}

static void rough_folds_tell(struct ctx *c, const struct rq_layout *l, uint8_t *told, int x, int z, const int *cxs,
                             const int *czs, int n, const char *what);

/* The drawn corners checked as the room uses them: each floor cell on its feet, each top cell of the
 * room's square on its tops, each wall's middle points in order along it, and at each of its two
 * corners no point nearer the floor than the one under it. Without c, a pass that mends: a cell or a
 * wall whose points would fold (a wall drawn deep into a corner's way, two moved far along toward each
 * other) has its corners' points drawn back together, a tier under its step stepped into the rock, a
 * corner the layout places left as it is; true when it changed one. With c, it changes nothing and
 * tells each failure at a corner the layout places (told: one a corner). */
static bool rough_pass(const struct rq_layout *l, struct rough_corner *rc, struct ctx *c, uint8_t *told)
{
	static const int qx[4] = { 0, 1, 1, 0 }, qz[4] = { 0, 0, 1, 1 };   /* SW, SE, NE, NW */
	static const char *const SIDE[4] = { "south", "east", "north", "west" };
	/* each tier at least this far past the one under it (none at "rough" 0: the walls stand straight) */
	const float step = l->rough < 1 ? ROUGH_STEP_MIN * l->rough : ROUGH_STEP_MIN;
	char what[160];
	bool changed = false;
	for (int z = 0; z < GRID; z++) {
		for (int x = 0; x < GRID; x++) {
			bool floor = is_floor(l, x, z);
			if (!floor && (x < l->x0 || x > l->x1 || z < l->z0 || z > l->z1 || is_drop(l, x, z)))
				continue;
			int t = floor ? 0 : 2;
			float pe[4], pn[4];
			int cxs[4], czs[4];
			for (int k = 0; k < 4; k++) {
				cxs[k] = x + qx[k];
				czs[k] = z + qz[k];
				const struct rough_corner *rk = &rc[cxs[k] + CORNERS * czs[k]];
				pe[k] = rk->e[t];
				pn[k] = rk->n[t];
			}
			if (!rough_quad_ok(pe, pn)) {
				if (c) {
					snprintf(what, sizeof what, floor ? "the floor cell %d,%d folds on the walls' feet round it (a foot "
					         "past another)" : "the top over cell %d,%d folds on the walls' tops round it (a top past "
					         "another)", x, z);
					rough_folds_tell(c, l, told, x, z, cxs, czs, 4, what);
				} else {
					for (int k = 0; k < 4; k++)
						changed |= rough_draw_back(rc, cxs[k], czs[k]);
				}
			}
			if (!floor)
				continue;
			/* each wall of the cell: its middle points apart along it, and at each of its two corners
			 * no point nearer the floor than the one under it (the game's walls never overhang; a
			 * corner's lean across its way can tip a tier back over one of its two walls) */
			for (int f = 0; f < 4; f++) {
				int dx = f == 1 ? 1 : f == 3 ? -1 : 0, dz = f == 2 ? 1 : f == 0 ? -1 : 0;
				if (is_floor(l, x + dx, z + dz))
					continue;
				/* the wall's two corners and its way along: S and N run east, E and W north */
				int ax = x + (dx > 0), az = z + (dz > 0), bx = ax + (dz != 0), bz = az + (dx != 0);
				struct rough_corner *a = &rc[ax + CORNERS * az], *b = &rc[bx + CORNERS * bz];
				const int wx[2] = { ax, bx }, wz[2] = { az, bz };
				float apart = dz != 0 ? b->e[1] - a->e[1] : b->n[1] - a->n[1];
				if (apart < ROUGH_APART_MIN) {
					if (c) {
						snprintf(what, sizeof what, "the wall on cell %d,%d's %s side has its middles %.2f m apart along "
						         "it, at least %.1f", x, z, SIDE[f], (double)apart, (double)ROUGH_APART_MIN);
						rough_folds_tell(c, l, told, x, z, wx, wz, 2, what);
					} else {
						changed |= rough_draw_back(rc, ax, az);
						changed |= rough_draw_back(rc, bx, bz);
					}
				}
				if (!rough_wall_ok(a, b, 0, dx, dz) || !rough_wall_ok(a, b, 1, dx, dz)) {
					if (c) {
						snprintf(what, sizeof what, "the wall on cell %d,%d's %s side twists between its two corners "
						         "or hangs over the floor", x, z, SIDE[f]);
						rough_folds_tell(c, l, told, x, z, wx, wz, 2, what);
					} else {
						changed |= rough_draw_back(rc, ax, az);
						changed |= rough_draw_back(rc, bx, bz);
					}
				}
				struct rough_corner *ends[2] = { a, b };
				for (int k = 0; k < 2; k++) {
					struct rough_corner *e = ends[k];
					for (int t = 1; t < 3; t++) {
						float back = (e->e[t] - e->e[t - 1]) * (float)dx + (e->n[t] - e->n[t - 1]) * (float)dz;
						if (e->pin) {
							/* a placed corner's tiers as given: none nearer the floor than the one under it */
							if (c && back < -0.005f) {
								snprintf(what, sizeof what, "its %s hangs %.2f m over its %s toward the floor on the wall "
								         "on cell %d,%d's %s side", t == 1 ? "middle" : "top", (double)-back,
								         t == 1 ? "foot" : "middle", x, z, SIDE[f]);
								rough_folds_tell(c, l, told, x, z, &wx[k], &wz[k], 1, what);
							}
							continue;
						}
						/* under half of it (a draw-back keeps 0.8 of it, so the two do not take turns) */
						if (!c && back < step / 2) {
							e->e[t] += (step - back) * (float)dx;
							e->n[t] += (step - back) * (float)dz;
							changed = true;
						}
					}
				}
			}
		}
	}
	return changed;
}

/* Tells a failure of the rough walls at the first corner the layout places among the n given, once a
 * corner; with none of them placed (the others drawn back as far as they go), at the cell. */
static void rough_folds_tell(struct ctx *c, const struct rq_layout *l, uint8_t *told, int x, int z, const int *cxs,
                             const int *czs, int n, const char *what)
{
	for (int k = 0; k < n; k++) {
		int p = l->pin_at[cxs[k] + CORNERS * czs[k]];
		if (p < 0)
			continue;
		if (!told[p]) {
			told[p] = 1;
			problem(c, true, "corners that fold", "corners[%d] (the corner %d,%d): %s", l->pins[p].index, cxs[k], czs[k],
			        what);
		}
		return;
	}
	problem(c, true, "corners that fold", "the rough walls fold at cell %d,%d, the corners the layout places leaving "
	        "the others no room: %s", x, z, what);
}

/* The drawn corners mended (rough_pass) until none folds. A cell on its corners themselves is a
 * square, so it ends; in the game's stock rooms' cells it draws back a few corners a room. With
 * corners the layout places it may not end: what is left is the layout's error (read_corners). */
static void rough_unfold(const struct rq_layout *l, struct rough_corner *rc)
{
	for (int round = 0; round < 40; round++) {
		if (!rough_pass(l, rc, NULL, NULL))
			return;
	}
	if (l->npins)
		return;
	/* never reached in practice: the cells still folding on their corners themselves */
	for (int i = 0; i < CORNERS * CORNERS; i++) {
		for (int t = 0; t < 3; t++) {
			rc[i].e[t] = CELL * (i % CORNERS);
			rc[i].n[t] = CELL * (i / CORNERS);
		}
	}
}

/* Each grid corner's rough points (CORNERS by CORNERS, x + CORNERS * z): on a corner of the floor's
 * outline, by its kind (a straight wall, the floor's outer corner, its inner corner), drawn from the
 * skin's means and spreads by a hash of the corner, kept in order (the middle past the foot, the top
 * past the middle), within reach (further into rock two cells deep) and within the room's square, then
 * unfolded (rough_unfold); elsewhere (inside the floor or the solid, a corner two floor cells share
 * across) the corner itself. */
/* The walk mesh's point at each corner, after the unfold: the foot, but at a drop's corner the rock's
 * foot drawn there, never past the edge the unfold left; a floor cell whose walk quad would fold draws
 * its drops' points halfway back to their grid corners, at last onto them. */
static void rough_walk(const struct rq_layout *l, struct rough_corner *rc)
{
	static const int qx[4] = { 0, 1, 1, 0 }, qz[4] = { 0, 0, 1, 1 };   /* SW, SE, NE, NW */
	for (int cz = 0; cz < CORNERS; cz++) {
		for (int cx = 0; cx < CORNERS; cx++) {
			struct rough_corner *c = &rc[cx + CORNERS * cz];
			if (!c->drop) {
				c->we = c->e[0];
				c->wn = c->n[0];
				continue;
			}
			float ge = CELL * cx, gn = CELL * cz;
			float edge = (c->e[0] - ge) * c->ie + (c->n[0] - gn) * c->in;
			float walk = (c->we - ge) * c->ie + (c->wn - gn) * c->in;
			if (walk > edge) {
				c->we -= (walk - edge) * c->ie;
				c->wn -= (walk - edge) * c->in;
			}
		}
	}
	if (!l->skin->drop)
		return;
	for (int round = 0; round <= 8; round++) {
		bool changed = false;
		for (int z = 0; z < GRID; z++) {
			for (int x = 0; x < GRID; x++) {
				if (!is_walk(l, x, z))
					continue;
				float pe[4], pn[4];
				bool drops = false;
				for (int k = 0; k < 4; k++) {
					const struct rough_corner *c = &rc[(x + qx[k]) + CORNERS * (z + qz[k])];
					pe[k] = c->we;
					pn[k] = c->wn;
					drops |= c->drop;
				}
				if (!drops || rough_quad_ok(pe, pn))
					continue;
				for (int k = 0; k < 4; k++) {
					struct rough_corner *c = &rc[(x + qx[k]) + CORNERS * (z + qz[k])];
					if (!c->drop)
						continue;
					float ge = CELL * (x + qx[k]), gn = CELL * (z + qz[k]);
					float f = round < 8 ? 0.5f : 0.0f;
					c->we = ge + f * (c->we - ge);
					c->wn = gn + f * (c->wn - gn);
				}
				changed = true;
			}
		}
		if (!changed)
			break;
	}
}

static void rough_corners(const struct rq_layout *l, struct rough_corner *rc)
{
	const struct skin *s = l->skin;
	const float H = s->height;
	/* the layout's "rough": under 1 each point's move from its corner made smaller (0, none: the walls
	 * straight on the cells' sides), over 1 each draw about its mean made wider */
	const float R = l->rough;
	float e_lo = CELL * l->x0, e_hi = CELL * (l->x1 + 1), n_lo = CELL * l->z0, n_hi = CELL * (l->z1 + 1);
	for (int cz = 0; cz < CORNERS; cz++) {
		for (int cx = 0; cx < CORNERS; cx++) {
			struct rough_corner *c = &rc[cx + CORNERS * cz];
			for (int t = 0; t < 3; t++) {
				c->e[t] = CELL * cx;
				c->n[t] = CELL * cz;
			}
			c->mid_y = H * s->rough->mid;
			c->top_y = H;
			c->drop = false;
			c->ie = c->in = 0;
			c->kind = 0;
			c->deep = c->pin = false;
			/* the cells round it: south-west, south-east, north-east, north-west */
			bool q[4] = { is_floor(l, cx - 1, cz - 1), is_floor(l, cx, cz - 1), is_floor(l, cx, cz), is_floor(l, cx - 1, cz) };
			int nf = q[0] + q[1] + q[2] + q[3];
			if (nf == 4 && s->jitter > 0) {
				/* inside the floor: moved a little, as the Mountain's floor's corners are */
				float hj[2] = { hash_tri(l, cx, cz, 40), hash_tri(l, cx, cz, 41) };
				if (R > 1) {
					hj[0] *= R;
					hj[1] *= R;
				}
				float je = clampf(s->jitter * ROUGH_DRAW * hj[0], -2 * s->jitter, 2 * s->jitter);
				float jn = clampf(s->jitter * ROUGH_DRAW * hj[1], -2 * s->jitter, 2 * s->jitter);
				if (R < 1) {
					je *= R;
					jn *= R;
				}
				for (int t = 0; t < 3; t++) {
					c->e[t] += je;
					c->n[t] += jn;
				}
				continue;
			}
			if (nf == 0 || nf == 4 || (nf == 2 && q[0] == q[2]))
				continue;
			/* its solid cells (all of one region: two of two regions meet only across a corner two floor
			 * cells share) drop away or rise as rock */
			static const int qd[4][2] = { { -1, -1 }, { 0, -1 }, { 0, 0 }, { -1, 0 } };
			bool drop = false;
			for (int k = 0; k < 4; k++)
				drop |= !q[k] && is_drop(l, cx + qd[k][0], cz + qd[k][1]);
			const struct rough *r = drop ? s->drop : s->rough;
			c->drop = drop;
			/* into the solid: from the corner toward the solid cells' middles */
			static const float mid[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
			float ie = 0, in = 0;
			for (int k = 0; k < 4; k++) {
				if (!q[k]) {
					ie += mid[k][0];
					in += mid[k][1];
				}
			}
			float len = sqrtf(ie * ie + in * in);
			ie /= len;
			in /= len;
			const struct rough_kind *rk = nf == 2 ? &r->straight : nf == 1 ? &r->outer : &r->inner;
			bool straight = nf == 2;
			/* the rock behind it two cells deep or more: the cells one further into it from each of
			 * its solid cells all solid (none of the game's stock rooms has a strip one cell wide) */
			int sx = ie > 0.1f ? 1 : ie < -0.1f ? -1 : 0, sz = in > 0.1f ? 1 : in < -0.1f ? -1 : 0;
			bool deep = true;
			for (int k = 0; k < 4 && deep; k++) {
				if (q[k])
					continue;
				int x = cx + qd[k][0], z = cz + qd[k][1];
				deep = !(sx && is_floor(l, x + sx, z)) && !(sz && is_floor(l, x, z + sz)) &&
				       !(sx && sz && is_floor(l, x + sx, z + sz));
			}
			c->kind = (int8_t)(straight ? 1 : nf == 1 ? 2 : 3);
			c->deep = deep;
			c->ie = ie;
			c->in = in;
			/* a corner the layout places: its points as given (read_corners checks them) */
			int p = l->npins ? l->pin_at[cx + CORNERS * cz] : -1;
			c->pin = p >= 0;
			float into[3], al[3];
			/* the draws, wider about their means at a "rough" over 1 */
			float h_al = hash_tri(l, cx, cz, 20);
			float z0 = ROUGH_DRAW * hash_tri(l, cx, cz, 10), z1 = ROUGH_DRAW * hash_tri(l, cx, cz, 11);
			float z2 = ROUGH_DRAW * hash_tri(l, cx, cz, 12);
			float h_lean[3] = { hash_tri(l, cx, cz, 24), hash_tri(l, cx, cz, 25), hash_tri(l, cx, cz, 26) };
			float h_y = hash_tri(l, cx, cz, drop ? 31 : 30);
			if (R > 1) {
				h_al *= R;
				z0 *= R;
				z1 *= R;
				z2 *= R;
				for (int t = 0; t < 3; t++)
					h_lean[t] *= R;
				h_y *= R;
			}
			/* along the wall the corner's three points move together, each a little apart from it, as
			 * the game's do (from the foot to the middle 0.15 m at the median, from the middle to the
			 * top 0.1), so a wall stands as a column and its picture is not sheared */
			float al_all = ROUGH_DRAW * (straight ? r->along : r->corner_along) * h_al;
			/* the three into the rock together, as the game's (three draws of spread 1 mixed by the
			 * kind's correlations) */
			float w1 = sqrtf(1 - rk->fm * rk->fm), wb = (rk->mt - rk->ft * rk->fm) / w1;
			float wc = sqrtf(fmaxf(0, 1 - rk->ft * rk->ft - wb * wb));
			into[0] = rk->tier[0].into + rk->tier[0].spread * z0;
			into[1] = rk->tier[1].into + rk->tier[1].spread * (rk->fm * z0 + w1 * z1);
			into[2] = rk->tier[2].into + rk->tier[2].spread * (rk->ft * z0 + wb * z1 + wc * z2);
			for (int t = 0; t < 3; t++) {
				al[t] = al_all + 2 * ROUGH_LEAN * h_lean[t];
				al[t] = clampf(al[t], straight ? -ROUGH_ALONG : -ROUGH_CORNER_ALONG,
				               straight ? ROUGH_ALONG : ROUGH_CORNER_ALONG);
			}
			/* the foot no more than 0.6 m into a straight wall's floor, 1.4 m into an outer corner's
			 * (the game's 5th percentiles 0.57 and 1.72); each tier at least 0.1 m past the one under it */
			float wi = 0;
			if (drop) {
				/* the walk mesh's point: the rock's foot drawn there (the game's Mountain walks on its
				 * caves' walk mesh, at their walls' feet, not out to the cliff's edge) */
				const struct rough_kind *wk = nf == 2 ? &s->rough->straight : nf == 1 ? &s->rough->outer
				                                                                    : &s->rough->inner;
				wi = clampf(wk->tier[0].into + wk->tier[0].spread * z0, straight ? -0.6f : nf == 1 ? -1.4f : 0.4f,
				            straight ? (deep ? 1.5f : 1.2f) : deep ? 3.0f : 2.2f);
				/* a drop's edge from its grid line to 3 m out (the Mountain's 5th and 95th percentiles 0.4
				 * and 2.8 m on a straight cliff), its bottom past it, the middle on the line between */
				into[0] = clampf(into[0], straight ? 0.0f : nf == 1 ? -1.2f : 1.0f,
				                 straight ? (deep ? 3.0f : 1.5f) : deep ? 4.0f : 1.6f);
				into[2] = fmaxf(into[2], into[0] + 0.2f);
				into[1] = 0.5f * (into[0] + into[2]);
				al[1] = 0.5f * (al[0] + al[2]);
			} else {
				into[0] = clampf(into[0], straight ? -0.6f : nf == 1 ? -1.4f : 0.4f,
				                 straight ? (deep ? 1.5f : 1.2f) : deep ? 3.0f : 2.2f);
				into[1] = fmaxf(into[1], into[0] + 0.1f);
				into[2] = fmaxf(into[2], into[1] + 0.1f);
			}
			/* at a "rough" under 1 each point nearer its corner, the walk's too */
			if (R < 1) {
				for (int t = 0; t < 3; t++) {
					into[t] *= R;
					al[t] *= R;
				}
				wi *= R;
			}
			if (p >= 0) {
				for (int t = 0; t < 3; t++) {
					into[t] = l->pins[p].into[t];
					al[t] = l->pins[p].along[t];
				}
			}
			if (drop) {
				wi = fminf(wi, into[0]);
				float de = wi * ie - al[0] * in, dn = wi * in + al[0] * ie;
				float reach = straight ? (deep ? ROUGH_REACH_DEEP : ROUGH_REACH)
				                       : (deep ? ROUGH_CORNER_DEEP : ROUGH_CORNER_REACH);
				if (straight) {
					float lim_e = ie != 0 ? reach : ROUGH_ALONG, lim_n = in != 0 ? reach : ROUGH_ALONG;
					de = clampf(de, -lim_e, lim_e);
					dn = clampf(dn, -lim_n, lim_n);
				} else {
					de = clampf(de, -reach, reach);
					dn = clampf(dn, -reach, reach);
				}
				c->we = clampf(CELL * cx + de, e_lo, e_hi);
				c->wn = clampf(CELL * cz + dn, n_lo, n_hi);
			}
			for (int t = 0; t < 3; t++) {
				float de = into[t] * ie - al[t] * in, dn = into[t] * in + al[t] * ie;
				if (p >= 0) {
					c->e[t] = CELL * cx + de;
					c->n[t] = CELL * cz + dn;
					continue;
				}
				float reach = drop ? (straight ? (deep ? DROP_REACH_DEEP : DROP_REACH)
				                               : (deep ? DROP_CORNER_DEEP : DROP_CORNER_REACH))
				                   : straight ? (deep ? ROUGH_REACH_DEEP : ROUGH_REACH)
				                              : (deep ? ROUGH_CORNER_DEEP : ROUGH_CORNER_REACH);
				if (straight) {
					/* into the solid along one axis, along the wall along the other */
					float lim_e = ie != 0 ? reach : ROUGH_ALONG, lim_n = in != 0 ? reach : ROUGH_ALONG;
					de = clampf(de, -lim_e, lim_e);
					dn = clampf(dn, -lim_n, lim_n);
				} else {
					de = clampf(de, -reach, reach);
					dn = clampf(dn, -reach, reach);
				}
				c->e[t] = clampf(CELL * cx + de, e_lo, e_hi);
				c->n[t] = clampf(CELL * cz + dn, n_lo, n_hi);
			}
			if (drop) {
				/* the cliff's bottom about the skin's, the middle halfway down */
				c->top_y = clampf(s->drop_y + s->drop_y_spread * ROUGH_DRAW * h_y, 1.4f * s->drop_y, 0.6f * s->drop_y);
				if (R < 1)
					c->top_y = s->drop_y + R * (c->top_y - s->drop_y);
				c->mid_y = 0.5f * c->top_y;
			} else {
				c->mid_y = clampf(H * (r->mid + 2 * r->mid_spread * h_y), 0.3f * H, 0.7f * H);
				if (R < 1)
					c->mid_y = H * r->mid + R * (c->mid_y - H * r->mid);
			}
		}
	}
	rough_unfold(l, rc);
	rough_walk(l, rc);
}

/* How far a hand-placed corner's foot comes into the floor at most (m): as the draw's, so no corridor
 * closes (at the floor's outer corner further, along the diagonal). */
#define ROUGH_FOOT_IN 0.6f
#define ROUGH_FOOT_IN_OUTER 1.4f

/* How far a corner's points may stand from it, as the draw's: on each axis (m; a straight wall's into
 * the rock by the rock behind it and along the wall, a corner of the floor's the same both ways), and
 * the foot into the floor (m, under 0). */
static void rough_limits(const struct rough_corner *c, float *reach_e, float *reach_n, float *foot_min)
{
	bool straight = c->kind == 1;
	float reach = c->drop ? (straight ? (c->deep ? DROP_REACH_DEEP : DROP_REACH)
	                                  : (c->deep ? DROP_CORNER_DEEP : DROP_CORNER_REACH))
	                      : straight ? (c->deep ? ROUGH_REACH_DEEP : ROUGH_REACH)
	                                 : (c->deep ? ROUGH_CORNER_DEEP : ROUGH_CORNER_REACH);
	if (straight) {
		*reach_e = c->ie != 0 ? reach : ROUGH_ALONG;
		*reach_n = c->in != 0 ? reach : ROUGH_ALONG;
	} else {
		*reach_e = *reach_n = reach;
	}
	*foot_min = c->kind == 2 ? -ROUGH_FOOT_IN_OUTER : -ROUGH_FOOT_IN;
}

/* n numbers from v (a list of n, or with one_ok a number for all n). */
static bool read_numbers(const cJSON *v, int n, bool one_ok, float *out)
{
	if (one_ok && cJSON_IsNumber(v)) {
		for (int i = 0; i < n; i++)
			out[i] = (float)v->valuedouble;
		return true;
	}
	if (!cJSON_IsArray(v) || cJSON_GetArraySize(v) != n)
		return false;
	int i = 0;
	for (const cJSON *k = v->child; k; k = k->next, i++) {
		if (!cJSON_IsNumber(k) || !isfinite(k->valuedouble) || fabs(k->valuedouble) > 1000)
			return false;
		out[i] = (float)k->valuedouble;
	}
	return true;
}

/* The corners a layout places by hand ("corners", a natural skin's): each read and checked as the
 * builder's draw is, in the layout's words: a corner of the floor's outline, given once; its three
 * points in order from the floor into the rock, within the reach the rock behind it leaves and the
 * room's square, the foot no further into the floor than the draw's; then the walls drawn round them,
 * the others drawn back where they would fold, and what still folds at one of them its error. Read
 * after the room's square and its drops. */
static bool read_corners(struct ctx *c, struct rq_layout *l, const cJSON *root)
{
	const cJSON *jc = cJSON_GetObjectItemCaseSensitive(root, "corners");
	if (!jc)
		return true;
	const char *example = "{ \"at\": [24, 30], \"into\": [0.4, 1.1, 1.9], \"along\": 0.2 }";
	if (!l->skin->rough) {
		problem(c, true, "corners on straight walls", "corners: the %s skin's walls are straight on the cells' sides; "
		        "corners places a natural skin's rough walls by hand", l->skin->name);
		return false;
	}
	if (!cJSON_IsArray(jc)) {
		problem(c, true, "corners of another shape", "corners must be a list: [%s], each a corner of the floor's "
		        "outline (24, 30: cell 24,30's south-west corner)", example);
		return false;
	}
	int n = cJSON_GetArraySize(jc);
	if (n > CORNERS * CORNERS) {
		problem(c, true, "corners of another shape", "corners holds %d corners: the grid has %d", n,
		        CORNERS * CORNERS);
		return false;
	}
	int errors = c->nerrors;
	l->pins = xcalloc(n ? n : 1, sizeof *l->pins);
	int i = 0;
	for (const cJSON *e = jc->child; e; e = e->next) {
		int at = ++i;
		if (!cJSON_IsObject(e)) {
			problem(c, true, "corners of another shape", "corners[%d] must be %s", at, example);
			continue;
		}
		bool ok = true;
		for (const cJSON *k = e->child; k; k = k->next) {
			if (strcmp(k->string, "at") && strcmp(k->string, "into") && strcmp(k->string, "along")) {
				problem(c, true, "corners of another shape", "corners[%d] has a key \"%.40s\" a corner does not have "
				        "(at, into, along)", at, k->string);
				ok = false;
			}
		}
		if (!ok)
			continue;
		const cJSON *ja = cJSON_GetObjectItemCaseSensitive(e, "at");
		const cJSON *jx = cJSON_IsArray(ja) && cJSON_GetArraySize(ja) == 2 ? ja->child : NULL;
		const cJSON *jz = jx ? jx->next : NULL;
		if (!jx || !cJSON_IsNumber(jx) || !cJSON_IsNumber(jz) || jx->valuedouble != floor(jx->valuedouble) ||
		    jz->valuedouble != floor(jz->valuedouble) || jx->valuedouble < 0 || jx->valuedouble > GRID ||
		    jz->valuedouble < 0 || jz->valuedouble > GRID) {
			problem(c, true, "corners of another shape", "corners[%d].at must be [x, z], a corner of the grid, 0 to %d "
			        "each: cell x,z's south-west corner", at, GRID);
			continue;
		}
		int x = (int)jx->valuedouble, z = (int)jz->valuedouble;
		bool q[4] = { is_floor(l, x - 1, z - 1), is_floor(l, x, z - 1), is_floor(l, x, z), is_floor(l, x - 1, z) };
		int nf = q[0] + q[1] + q[2] + q[3];
		if (nf == 0 || nf == 4 || (nf == 2 && q[0] == q[2])) {
			problem(c, true, "corners off the floor's outline", "corners[%d]: the corner %d,%d is not on the floor's "
			        "outline (%s): a corner of it has one floor cell round it, two side by side or three", at, x, z,
			        nf == 0 ? "no floor cell round it" : nf == 4 ? "floor all round it"
			                                                  : "its two floor cells meet only across it");
			continue;
		}
		int other = l->pin_at[x + CORNERS * z];
		if (other >= 0) {
			problem(c, true, "corners given twice", "corners[%d]: the corner %d,%d is given twice (corners[%d] too)", at,
			        x, z, l->pins[other].index);
			continue;
		}
		struct pin *p = &l->pins[l->npins];
		if (!read_numbers(cJSON_GetObjectItemCaseSensitive(e, "into"), 3, false, p->into)) {
			problem(c, true, "corners of another shape", "corners[%d].into must be [foot, middle, top]: metres into the "
			        "rock from the corner (at a cliff's corner [edge, middle, bottom], out over the drop)", at);
			continue;
		}
		const cJSON *jal = cJSON_GetObjectItemCaseSensitive(e, "along");
		if (jal && !read_numbers(jal, 3, true, p->along)) {
			problem(c, true, "corners of another shape", "corners[%d].along must be a number (metres along the wall from "
			        "the corner, the three points the same) or [foot, middle, top]", at);
			continue;
		}
		if (!(p->into[1] >= p->into[0] && p->into[2] >= p->into[1])) {
			problem(c, true, "corners that hang over the floor", "corners[%d] (the corner %d,%d): into goes back toward "
			        "the floor (%.2f, %.2f, %.2f): each point at least as far into the rock as the one under it",
			        at, x, z, (double)p->into[0], (double)p->into[1], (double)p->into[2]);
			continue;
		}
		p->x = x;
		p->z = z;
		p->index = at;
		l->pin_at[x + CORNERS * z] = (int16_t)l->npins++;
	}
	if (c->nerrors > errors || !l->npins)
		return c->nerrors == errors;

	/* the walls drawn round them: each placed corner within its reach and the square */
	struct rough_corner *rc = xmalloc(CORNERS * CORNERS * sizeof *rc);
	rough_corners(l, rc);
	float e_lo = CELL * l->x0, e_hi = CELL * (l->x1 + 1), n_lo = CELL * l->z0, n_hi = CELL * (l->z1 + 1);
	for (int k = 0; k < l->npins; k++) {
		const struct pin *p = &l->pins[k];
		const struct rough_corner *rk = &rc[p->x + CORNERS * p->z];
		float re, rn, fm;
		rough_limits(rk, &re, &rn, &fm);
		const char *const *names = rk->drop ? (const char *const[]){ "edge", "middle", "bottom" }
		                                    : (const char *const[]){ "foot", "middle", "top" };
		const char *what = rk->drop ? "the drop" : "rock";
		if (p->into[0] < fm - 0.005f) {
			problem(c, true, "corners past their reach", "corners[%d] (the corner %d,%d): its %s %.2f m into the floor: "
			        "%.1f at most at %s, so no corridor closes", p->index, p->x, p->z, names[0], (double)-p->into[0],
			        (double)-fm, rk->kind == 2 ? "the floor's outer corner" : rk->kind == 3 ? "the floor's inner corner"
			                                                                       : "a straight wall");
			continue;
		}
		for (int t = 0; t < 3; t++) {
			float de = rk->e[t] - CELL * p->x, dn = rk->n[t] - CELL * p->z;
			if (fabsf(de) > re + 0.005f || fabsf(dn) > rn + 0.005f) {
				if (rk->kind == 1) {
					problem(c, true, "corners past their reach", "corners[%d] (the corner %d,%d): its %s %.2f m into %s and "
					        "%.2f m along the wall: at most %.1f m into %s %s and %.1f m along it", p->index, p->x, p->z,
					        names[t], (double)p->into[t], what, (double)p->along[t], (double)(rk->ie != 0 ? re : rn),
					        what, rk->deep ? "two cells deep or more" : "one cell wide", (double)ROUGH_ALONG);
				} else {
					problem(c, true, "corners past their reach", "corners[%d] (the corner %d,%d): its %s %.2f m east and "
					        "%.2f m north of the corner: at most %.1f m each way into %s %s", p->index, p->x, p->z,
					        names[t], (double)de, (double)dn, (double)re, what,
					        rk->deep ? "two cells deep or more" : "one cell wide");
				}
				break;
			}
			if (rk->e[t] < e_lo - 0.005f || rk->e[t] > e_hi + 0.005f || rk->n[t] < n_lo - 0.005f ||
			    rk->n[t] > n_hi + 0.005f) {
				problem(c, true, "corners past their reach", "corners[%d] (the corner %d,%d): its %s stands outside the "
				        "room's square (cells %d,%d to %d,%d)", p->index, p->x, p->z, names[t], l->x0, l->z0, l->x1,
				        l->z1);
				break;
			}
		}
	}
	/* then what folds at them */
	if (c->nerrors == errors) {
		uint8_t *told = xcalloc((size_t)l->npins, 1);
		rough_pass(l, rc, c, told);
		free(told);
	}
	free(rc);
	return c->nerrors == errors;
}

/* A face of four points (m east, height, m north; south-west, south-east, north-east, north-west for
 * a flat one), its square's corners on them in that order, facing n. */
static void rough_face(struct geo *g, const struct rq_layout *l, float pt[4][3], const float n[3], struct rect r,
                       const float uvy[4], float col[4][4], bool lit)
{
	float p[4][3], uv[4][2], luv[4][2];
	for (int k = 0; k < 4; k++) {
		p[k][0] = pt[k][0];
		p[k][1] = pt[k][1];
		p[k][2] = -pt[k][2];
		uv[k][0] = r.u0 + ((k == 1 || k == 2) ? r.w : 0);
		uv[k][1] = r.v0 + r.h * uvy[k];
		if (lit)
			project(&l->light, p[k], luv[k]);
		else
			white_spot(&l->light, luv[k]);
	}
	quad(g, p, n, uv, luv, col);
}

/* A rough wall's face of four points as rough_face's, its u from each point's place along the wall
 * (wu, m from the left foot) over the wall's span (lo, span) across the square's width. */
static void rough_wall(struct geo *g, const struct rq_layout *l, float pt[4][3], const float n[3], struct rect r,
                       const float wu[4], float lo, float span, const float uvy[4], float col[4][4])
{
	float p[4][3], uv[4][2], luv[4][2];
	for (int k = 0; k < 4; k++) {
		p[k][0] = pt[k][0];
		p[k][1] = pt[k][1];
		p[k][2] = -pt[k][2];
		uv[k][0] = r.u0 + r.w * clampf((wu[k] - lo) / span, 0, 1);
		uv[k][1] = r.v0 + r.h * uvy[k];
		white_spot(&l->light, luv[k]);
	}
	quad(g, p, n, uv, luv, col);
}

/* The rough walls' points shaded smooth, as the game's walls are: each point's normal the mean of the
 * faces at its corner and level (foot, middle, top) that look its face's way (not the walls across a
 * corner two floor cells share), each by its size; the floor's and the top's normals stay upright. */
struct smooth_point {
	int key;               /* the corner (x + CORNERS * z) times 3 plus the level */
	uint32_t at;           /* the point in the geometry */
	float n[3], w;         /* its face's normal (the file's axes) and size */
};

struct smoothing {
	struct smooth_point *p;
	int n, cap;
};

static void smooth_add(struct smoothing *s, int key, uint32_t at, const float n[3], float w)
{
	if (s->n == s->cap) {
		s->cap = s->cap ? s->cap * 2 : 1024;
		s->p = xrealloc(s->p, (size_t)s->cap * sizeof *s->p);
	}
	struct smooth_point *q = &s->p[s->n++];
	q->key = key;
	q->at = at;
	memcpy(q->n, n, sizeof q->n);
	q->w = w;
}

static int smooth_cmp(const void *pa, const void *pb)
{
	const struct smooth_point *a = pa, *b = pb;
	return a->key != b->key ? (a->key < b->key ? -1 : 1) : (a->at < b->at ? -1 : a->at > b->at);
}

/* A face this near its neighbour's way (the cosine) shares its normal at their corner. */
#define SMOOTH_COS 0.2f

static void smooth_apply(struct smoothing *s, struct geo *g)
{
	qsort(s->p, (size_t)s->n, sizeof *s->p, smooth_cmp);
	for (int i = 0; i < s->n;) {
		int j = i;
		while (j < s->n && s->p[j].key == s->p[i].key)
			j++;
		for (int a = i; a < j; a++) {
			float sum[3] = { 0, 0, 0 };
			for (int b = i; b < j; b++) {
				const float *na = s->p[a].n, *nb = s->p[b].n;
				if (na[0] * nb[0] + na[1] * nb[1] + na[2] * nb[2] < SMOOTH_COS)
					continue;
				for (int k = 0; k < 3; k++)
					sum[k] += nb[k] * s->p[b].w;
			}
			float len = sqrtf(sum[0] * sum[0] + sum[1] * sum[1] + sum[2] * sum[2]);
			if (len > 0) {
				for (int k = 0; k < 3; k++)
					g->nrm[s->p[a].at * 3 + k] = sum[k] / len;
			}
		}
		i = j;
	}
	free(s->p);
	s->p = NULL;
	s->n = s->cap = 0;
}

/* A natural skin's room: the floor and the top on the rough corners, a wall of two tiers on each edge
 * between a floor cell and a solid one (or the grid's edge), the skirt as a built skin's. Its floor
 * all at 0 m. In a skin with drops, a cliff down from the floor's edge on each edge toward a solid
 * cell that drops away, no top over those cells and no skirt. */
static void build_rough(struct rq_layout *l, struct geo *g, struct counts *k)
{
	const struct skin *s = l->skin;
	float white[4] = { 1, 1, 1, 1 }, black[4] = { 0, 0, 0, 1 }, foot[4], wtop[4], rim[4], cliff[4], wmid[4];
	colour(foot, s->wall_foot);
	colour(wtop, s->wall_top);
	colour(wmid, s->wall_middle);
	colour(rim, s->rim);
	colour(cliff, s->drop_light);
	struct rect top = tile_rect(s, s->top.col, s->top.row);
	struct rect wall = tile_rect(s, s->wall_mid.col, s->wall_mid.row);
	struct rect low = s->has_wall_low ? tile_rect(s, s->wall_low.col, s->wall_low.row) : wall;
	struct rect drop_wall = tile_rect(s, s->drop_wall.col, s->drop_wall.row);
	memset(k, 0, sizeof *k);
	struct rough_corner *rc = xmalloc(CORNERS * CORNERS * sizeof *rc);
	rough_corners(l, rc);
	static const int cx[4] = { 0, 1, 1, 0 }, cz[4] = { 0, 0, 1, 1 };   /* SW, SE, NE, NW */
	static const float flat_v[4] = { 1, 1, 0, 0 };
	static const float up[3] = { 0, 1, 0 };
	struct smoothing sm = { 0 };

	for (int z = 0; z < GRID; z++) {
		for (int x = 0; x < GRID; x++) {
			if (!is_floor(l, x, z))
				continue;
			/* the floor on its corners' feet */
			float pt[4][3], col[4][4];
			for (int q = 0; q < 4; q++) {
				const struct rough_corner *c = &rc[(x + cx[q]) + CORNERS * (z + cz[q])];
				pt[q][0] = c->e[0];
				pt[q][1] = 0;
				pt[q][2] = c->n[0];
				memcpy(col[q], white, sizeof white);
			}
			rough_face(g, l, pt, up, floor_rect(l, x, z), flat_v, col, true);
			k->floor++;
			/* a wall of two tiers on each side toward a solid cell, its corners left to right seen from
			 * the floor */
			for (int q = 0; q < 4; q++) {
				char f = FACES[q];
				int ox = x + (f == 'E') - (f == 'W'), oz = z + (f == 'N') - (f == 'S');
				if (is_floor(l, ox, oz))
					continue;
				bool drop = is_drop(l, ox, oz);
				int lx, lz, rx, rz;
				float ne = 0, nn = 0;   /* out of the wall, into the floor */
				switch (f) {
				case 'N': lx = x; lz = z + 1; rx = x + 1; rz = z + 1; nn = -1; break;
				case 'S': lx = x + 1; lz = z; rx = x; rz = z; nn = 1; break;
				case 'E': lx = x + 1; lz = z + 1; rx = x + 1; rz = z; ne = -1; break;
				default: lx = x; lz = z; rx = x; rz = z + 1; ne = 1; break;
				}
				const struct rough_corner *a = &rc[lx + CORNERS * lz], *b = &rc[rx + CORNERS * rz];
				/* the picture along the wall: each point's u from its own place along the wall (from the
				 * left foot toward the right one), the six points' span the square's width, so a point
				 * moved along the wall takes the picture with it and the faces are not sheared; the
				 * middle points the same u in both tiers */
				float de = b->e[0] - a->e[0], dn = b->n[0] - a->n[0], dl = sqrtf(de * de + dn * dn);
				if (dl < 1e-4f) {
					de = (float)(rx - lx);
					dn = (float)(rz - lz);
					dl = 1;
				}
				de /= dl;
				dn /= dl;
				float su[2][3], s_lo = 1e30f, s_hi = -1e30f;
				for (int t = 0; t < 3; t++) {
					su[0][t] = (a->e[t] - a->e[0]) * de + (a->n[t] - a->n[0]) * dn;
					su[1][t] = (b->e[t] - a->e[0]) * de + (b->n[t] - a->n[0]) * dn;
					s_lo = fminf(s_lo, fminf(su[0][t], su[1][t]));
					s_hi = fmaxf(s_hi, fmaxf(su[0][t], su[1][t]));
				}
				float s_span = s_hi - s_lo > 1e-4f ? s_hi - s_lo : 1;
				int ka = lx + CORNERS * lz, kb = rx + CORNERS * rz;
				for (int tier = 0; tier < 2; tier++) {
					float ya = tier ? a->mid_y : 0, yb = tier ? b->mid_y : 0;
					float ya1 = tier ? a->top_y : a->mid_y, yb1 = tier ? b->top_y : b->mid_y;
					float wp[4][3] = {
						{ a->e[tier], ya, a->n[tier] }, { b->e[tier], yb, b->n[tier] },
						{ b->e[tier + 1], yb1, b->n[tier + 1] }, { a->e[tier + 1], ya1, a->n[tier + 1] },
					};
					/* the square from the foot (v 1) to the top (v 0), each tier its own in a skin whose
					 * rock has a lower square; a cliff's from its edge (0) to its bottom (1) */
					const struct rough_corner *pc[4] = { a, b, b, a };
					float v[4];
					for (int p = 0; p < 4; p++) {
						float y = wp[p][1], lo = 0, hi = pc[p]->top_y;
						if (drop) {
							v[p] = y / pc[p]->top_y;
							continue;
						}
						if (s->has_wall_low) {
							lo = tier ? pc[p]->mid_y : 0;
							hi = tier ? pc[p]->top_y : pc[p]->mid_y;
						}
						v[p] = 1 - (y - lo) / (hi - lo);
					}
					float wu[4] = { su[0][tier], su[1][tier], su[1][tier + 1], su[0][tier + 1] };
					float wc[4][4];
					for (int p = 0; p < 4; p++) {
						float y = wp[p][1], t = y / pc[p]->top_y, m = pc[p]->mid_y;
						for (int c4 = 0; c4 < 4; c4++) {
							if (drop)
								wc[p][c4] = cliff[c4];
							else if (!s->has_wall_middle)
								wc[p][c4] = foot[c4] + (wtop[c4] - foot[c4]) * t;
							else if (y <= m)
								wc[p][c4] = foot[c4] + (wmid[c4] - foot[c4]) * (y / m);
							else
								wc[p][c4] = wmid[c4] + (wtop[c4] - wmid[c4]) * ((y - m) / (pc[p]->top_y - m));
						}
					}
					/* its normal from its points (east, up, north), turned to face the floor */
					float e1[3], e2[3];
					for (int c3 = 0; c3 < 3; c3++) {
						e1[c3] = wp[1][c3] - wp[0][c3];
						e2[c3] = wp[3][c3] - wp[0][c3];
					}
					float nm[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2],
					                e1[0] * e2[1] - e1[1] * e2[0] };
					float d = nm[0] * ne + nm[2] * nn;
					float len = sqrtf(nm[0] * nm[0] + nm[1] * nm[1] + nm[2] * nm[2]);
					/* a cliff faces away from the floor */
					float sg = ((d < 0) != drop ? -1.0f : 1.0f) / (len > 0 ? len : 1);
					float fn[3] = { nm[0] * sg, nm[1] * sg, -nm[2] * sg };   /* the file's z is minus north */
					if (len <= 0) {
						fn[0] = drop ? -ne : ne;
						fn[1] = 0;
						fn[2] = drop ? nn : -nn;
					}
					uint32_t at0 = (uint32_t)g->n;
					rough_wall(g, l, wp, fn, drop ? drop_wall : tier ? wall : low, wu, s_lo, s_span, v, wc);
					/* its points for the smooth normals: the corner and the level of each (foot, middle,
					 * top), the face's way and its size */
					static const int lev[2][4] = { { 0, 0, 1, 1 }, { 1, 1, 2, 2 } };
					int key[4] = { ka, kb, kb, ka };
					for (int p = 0; p < 4; p++)
						smooth_add(&sm, key[p] * 3 + lev[tier][p], at0 + (uint32_t)p, fn, len);
				}
				k->walls++;
				k->drops += drop;
			}
		}
	}
	smooth_apply(&sm, g);
	/* the top over the square's solid cells on its corners' tops, its rim lit (all of it in a skin
	 * whose top is lit), its own square beside the floor in a skin that has one; in a skin whose top
	 * the light map lights, white on the map, with its patches */
	struct rect near = s->has_top_near ? tile_rect(s, s->top_near.col, s->top_near.row) : top;
	for (int z = l->z0; z <= l->z1; z++) {
		for (int x = l->x0; x <= l->x1; x++) {
			if (is_floor(l, x, z) || is_drop(l, x, z))
				continue;
			float pt[4][3], col[4][4];
			for (int q = 0; q < 4; q++) {
				const struct rough_corner *c = &rc[(x + cx[q]) + CORNERS * (z + cz[q])];
				pt[q][0] = c->e[2];
				pt[q][1] = l->top[cell_at(x, z)];
				pt[q][2] = c->n[2];
				if (s->top_map)
					memcpy(col[q], white, sizeof col[q]);
				else
					memcpy(col[q], s->top_lit || corner_on_floor(l, x + cx[q], z + cz[q]) ? rim : black, sizeof col[q]);
			}
			bool by_floor = false;
			for (int dz = -1; dz <= 1 && s->has_top_near; dz++) {
				for (int dx = -1; dx <= 1; dx++)
					by_floor |= is_floor(l, x + dx, z + dz);
			}
			struct rect r = by_floor ? near : top;
			int tq = l->top_quarter[cell_at(x, z)];
			if (tq >= 0)
				r = tile_rect(s, s->top_patch.col + 2 * (tq & 1), s->top_patch.row + 2 * (tq >> 1));
			rough_face(g, l, pt, up, r, flat_v, col, s->top_map);
			k->top++;
		}
	}
	free(rc);
	if (!s->drop)
		build_skirt(l, g, k);
}

static void build_geometry(struct rq_layout *l, struct geo *g, struct counts *k)
{
	const struct skin *s = l->skin;
	if (s->rough) {
		build_rough(l, g, k);
		return;
	}
	float white[4] = { 1, 1, 1, 1 }, black[4] = { 0, 0, 0, 1 }, foot[4], wtop[4], rim[4];
	colour(foot, s->wall_foot);
	colour(wtop, s->wall_top);
	colour(rim, s->rim);
	struct rect top = tile_rect(s, s->top.col, s->top.row);
	struct rect mid = tile_rect(s, s->wall_mid.col, s->wall_mid.row);
	const float H = s->height;
	memset(k, 0, sizeof *k);

	/* the floor (the stairs' pieces apart, the game's piece in their place), a wall on each side
	 * toward a solid cell, a face between two floors of two heights */
	for (int z = 0; z < GRID; z++) {
		for (int x = 0; x < GRID; x++) {
			if (!is_floor(l, x, z))
				continue;
			int i = cell_at(x, z);
			if (l->piece[i] < 0) {
				float col[4][4];
				for (int q = 0; q < 4; q++)
					memcpy(col[q], white, sizeof white);
				cell_quad(g, l, x, z, l->ch[i], floor_rect(l, x, z), col, true);
				k->floor++;
			}
			static const char ORDER[] = "NSEW";
			for (int q = 0; q < 4; q++) {
				char f = ORDER[q];
				int nx = x + (f == 'E') - (f == 'W'), nz = z + (f == 'N') - (f == 'S');
				float h0, h1;
				edge_heights(l, i, f, &h0, &h1);
				if (!is_floor(l, nx, nz)) {
					bool in = nx >= 0 && nx < GRID && nz >= 0 && nz < GRID;
					float T = in ? l->top[cell_at(nx, nz)] : fmaxf(h0, h1) + H, b = fminf(h0, h1);
					edge_face(g, l, x, z, f, 0, 1, b, b, T, T, false, wall_rect(l, x, z, f), wall_plain(l, x, z, f), foot,
					          wtop);
					k->walls++;
					continue;
				}
				int ni = cell_at(nx, nz);
				if ((f != 'N' && f != 'E') || l->open[i] & (1 << face_index(f)) || stairs_side(l, i, ni, f))
					continue;
				float g0, g1;
				edge_heights(l, ni, opposite(f), &g0, &g1);
				float d0 = h0 - g0, d1 = h1 - g1;
				float ts[3] = { 0, 1, 1 };
				int nseg = 1;
				if (d0 * d1 < 0) {
					ts[1] = d0 / (d0 - d1);
					nseg = 2;
				}
				bool drawn = false;
				for (int sg = 0; sg < nseg; sg++) {
					float ta = ts[sg], tb = ts[sg + 1];
					if (tb - ta < 1e-4f)
						continue;
					float ma = h0 + (h1 - h0) * ta, mb = h0 + (h1 - h0) * tb;
					float oa = g0 + (g1 - g0) * ta, ob = g0 + (g1 - g0) * tb;
					if (fabsf(ma - oa) < 1e-4f && fabsf(mb - ob) < 1e-4f)
						continue;
					if ((ma - oa) + (mb - ob) > 0)
						edge_face(g, l, x, z, f, ta, tb, oa, ob, ma, mb, true, mid, mid, foot, wtop);
					else
						edge_face(g, l, x, z, f, ta, tb, ma, mb, oa, ob, false, mid, mid, foot, wtop);
					drawn = true;
				}
				k->ledges += drawn;
			}
		}
	}
	/* the top over the square's solid cells, its rim lit, and a face where two tops meet at two
	 * heights */
	for (int z = l->z0; z <= l->z1; z++) {
		for (int x = l->x0; x <= l->x1; x++) {
			if (is_floor(l, x, z))
				continue;
			int i = cell_at(x, z);
			static const int cx[4] = { 0, 1, 1, 0 }, cz[4] = { 0, 0, 1, 1 };   /* SW, SE, NE, NW */
			float col[4][4];
			for (int q = 0; q < 4; q++)
				memcpy(col[q], corner_on_floor(l, x + cx[q], z + cz[q]) ? rim : black, sizeof col[q]);
			flat_quad(g, l, x, z, l->top[i], top, col, false);
			k->top++;
			for (int q = 0; q < 2; q++) {
				char f = q ? 'E' : 'N';
				int nx = x + (f == 'E'), nz = z + (f == 'N');
				if (nx > l->x1 || nz > l->z1 || is_floor(l, nx, nz))
					continue;
				float a = l->top[i], b = l->top[cell_at(nx, nz)];
				if (fabsf(a - b) < 1e-4f)
					continue;
				float lo = fminf(a, b), hi = fmaxf(a, b);
				edge_face(g, l, x, z, f, 0, 1, lo, lo, hi, hi, a > b, top, top, black, black);
				k->steps++;
			}
		}
	}
	build_skirt(l, g, k);
}

/* The skirt round the square, facing out, up to the top beside it: black, or lit in a skin whose
 * skirt is (the Snow's, over its sky). */
static void build_skirt(struct rq_layout *l, struct geo *g, struct counts *k)
{
	const struct skin *s = l->skin;
	const float H = s->height;
	float lit[4] = { 0, 0, 0, 1 };
	if (s->skirt_lit)
		colour(lit, s->skirt_light);
	struct rect skirt = tile_rect(s, s->skirt.col, s->skirt.row);
	float W0 = CELL * l->x0, E1 = CELL * (l->x1 + 1), S0 = -CELL * l->z0, N1 = -CELL * (l->z1 + 1);
	const float D = s->skirt_down > 0 ? -s->skirt_down : -H;
	for (int x = l->x0; x <= l->x1; x++) {
		float X0 = CELL * x, X1 = CELL * x + CELL;
		float a[2] = { X1, N1 }, b[2] = { X0, N1 }, n[3] = { 0, 0, -1 };   /* north, facing north */
		upright_quad(g, l, a, b, D, edge_top(l, x, l->z1), n, skirt, lit, lit);
		float c2[2] = { X0, S0 }, d2[2] = { X1, S0 }, m[3] = { 0, 0, 1 };   /* south, facing south */
		upright_quad(g, l, c2, d2, D, edge_top(l, x, l->z0), m, skirt, lit, lit);
		k->skirt += 2;
	}
	for (int z = l->z0; z <= l->z1; z++) {
		float Z0 = -CELL * z, Z1 = -CELL * z - CELL;
		float a[2] = { E1, Z0 }, b[2] = { E1, Z1 }, n[3] = { 1, 0, 0 };   /* east, facing east */
		upright_quad(g, l, a, b, D, edge_top(l, l->x1, z), n, skirt, lit, lit);
		float c2[2] = { W0, Z1 }, d2[2] = { W0, Z0 }, m[3] = { -1, 0, 0 };   /* west, facing west */
		upright_quad(g, l, c2, d2, D, edge_top(l, l->x0, z), m, skirt, lit, lit);
		k->skirt += 2;
	}
}

/* The walk mesh being built: its points, each once (by its place to the millimetre), its triangles. */
struct walk {
	float *pos;
	int32_t *key;          /* each point's place in millimetres */
	int n, cap;
	uint32_t *idx;
	int ni, icap;
	int32_t *slot;         /* a hash of the places: a point, -1 */
	int nslot;
};

static uint32_t walk_point(struct walk *w, float e, float y, float n)
{
	int32_t q[3] = { (int32_t)lroundf(e * 1000), (int32_t)lroundf(y * 1000), (int32_t)lroundf(n * 1000) };
	uint32_t h = (uint32_t)q[0] * 73856093u ^ (uint32_t)q[1] * 19349663u ^ (uint32_t)q[2] * 83492791u;
	for (uint32_t k = h & (uint32_t)(w->nslot - 1);; k = (k + 1) & (uint32_t)(w->nslot - 1)) {
		int32_t s = w->slot[k];
		if (s >= 0) {
			if (!memcmp(&w->key[s * 3], q, sizeof q))
				return (uint32_t)s;
			continue;
		}
		if (w->n == w->cap) {
			w->cap = w->cap ? w->cap * 2 : 4096;
			w->pos = xrealloc(w->pos, (size_t)w->cap * 3 * sizeof *w->pos);
			w->key = xrealloc(w->key, (size_t)w->cap * 3 * sizeof *w->key);
		}
		w->pos[w->n * 3] = e;
		w->pos[w->n * 3 + 1] = y;
		w->pos[w->n * 3 + 2] = -n;
		memcpy(&w->key[w->n * 3], q, sizeof q);
		w->slot[k] = w->n;
		return (uint32_t)w->n++;
	}
}

/* A triangle of the walk mesh, its points counterclockwise seen from above (facing up). */
static void walk_tri(struct walk *w, uint32_t a, uint32_t b, uint32_t c)
{
	const float *p = w->pos;
	float cr = (p[b * 3] - p[a * 3]) * -(p[c * 3 + 2] - p[a * 3 + 2]) + (p[b * 3 + 2] - p[a * 3 + 2]) * (p[c * 3] - p[a * 3]);
	if (cr < 0) {
		uint32_t t = b;
		b = c;
		c = t;
	}
	if (w->ni + 3 > w->icap) {
		w->icap = w->icap ? w->icap * 2 : 8192;
		w->idx = xrealloc(w->idx, (size_t)w->icap * sizeof *w->idx);
	}
	w->idx[w->ni++] = a;
	w->idx[w->ni++] = b;
	w->idx[w->ni++] = c;
}

/* The game's stairs' walk mesh, as its rooms have it: between the piece's low walls (half a metre
 * in from each side), from its foot to its first step at the steps' slope, through the middle of each
 * step's tread, flat over its last tread. Across and along the piece (m), from its foot's middle. */
#define STAIRS_INSET 0.5f
static const float STAIRS_U[4] = { 0, 0.5f, 7.5f, 8 };
static const float STAIRS_V[3] = { STAIRS_INSET, 4, 8 - STAIRS_INSET };

/* A point of piece p, u along its rise from its foot and v across it from its west (or south) side,
 * in metres east and north. */
static void piece_point(const struct stairs *p, float u, float v, float *e, float *n)
{
	float ex0 = CELL * p->x, nx0 = CELL * p->z;
	switch (p->rise) {
	case 'E': *e = ex0 + u; *n = nx0 + v; break;
	case 'W': *e = ex0 + 2 * CELL - u; *n = nx0 + v; break;
	case 'N': *e = ex0 + v; *n = nx0 + u; break;
	default: *e = ex0 + v; *n = nx0 + 2 * CELL - u; break;
	}
}

/* The height of piece p's walk mesh at u along it. */
static float piece_height(const struct stairs *p, int k)
{
	static const float STEPS[4] = { 0, 0.5f, 4, 4 };   /* the game's piece: 8 risers of 0.5 m */
	return p->lo + STEPS[k] * p->height / 4.0f;
}

/* Whether cell x, z's face f is the floor before or after a piece of stairs: its point there (where
 * the piece's walk mesh meets the cell's edge, inside the low wall), in metres east, up and north. */
static bool piece_end_point(const struct rq_layout *l, int x, int z, char f, float out[3])
{
	for (int i = 0; i < l->npieces; i++) {
		const struct stairs *p = &l->pieces[i];
		int dx, dz;
		step_of(p->rise, &dx, &dz);
		for (int end = 0; end < 2; end++) {
			for (int col = 0; col < 2; col++) {
				/* the piece's cell in this column at this end, then the floor cell beyond it */
				int cx = p->x, cz = p->z;
				if (dx) {
					cx += (dx > 0) == !end ? 0 : 1;
					cz += col;
				} else {
					cx += col;
					cz += (dz > 0) == !end ? 0 : 1;
				}
				int sgn = end ? 1 : -1;
				int ox = cx + dx * sgn, oz = cz + dz * sgn;
				char face = end ? opposite(p->rise) : p->rise;
				if (ox != x || oz != z || face != f)
					continue;
				int k = end ? 3 : 0;
				piece_point(p, STAIRS_U[k], STAIRS_V[col ? 2 : 0], &out[0], &out[2]);
				out[1] = piece_height(p, k);
				return true;
			}
		}
	}
	return false;
}

/* The walk mesh: two triangles a floor cell, the points shared where the heights meet (a cell before
 * or after stairs a fan round its middle, with the stairs' points on its edge); each piece of stairs
 * its own. */
static void build_walk(const struct rq_layout *l, float **pos_out, int *np, uint32_t **idx_out, int *ni)
{
	/* the table sized by the points there can be (9 a cell in a fan, 12 a piece of stairs), at most
	 * half full; the arrays start at what a room without stairs needs */
	int nfloor = 0;
	for (int i = 0; i < GRID * GRID; i++)
		nfloor += l->cells[i] != SOLID;
	struct walk w = { 0 };
	int most = 9 * nfloor + 12 * l->npieces + 16;
	w.nslot = 64;
	while (w.nslot < 2 * most)
		w.nslot *= 2;
	w.cap = 4 * nfloor + 12 * l->npieces + 16;
	w.pos = xmalloc((size_t)w.cap * 3 * sizeof *w.pos);
	w.key = xmalloc((size_t)w.cap * 3 * sizeof *w.key);
	w.icap = 6 * nfloor + 36 * l->npieces + 6;
	w.idx = xmalloc((size_t)w.icap * sizeof *w.idx);
	w.slot = xmalloc((size_t)w.nslot * sizeof *w.slot);
	for (int i = 0; i < w.nslot; i++)
		w.slot[i] = -1;
	const float wy = l->skin->walk_y;
	bool *done = xcalloc((size_t)(l->npieces ? l->npieces : 1), sizeof *done);
	/* a natural skin's walk mesh on its floor's corners, the rough walls' feet, as the game's caves
	 * have it (the party walks up to the rock); no ramp or stairs there */
	struct rough_corner *rc = NULL;
	if (l->skin->rough) {
		rc = xmalloc(CORNERS * CORNERS * sizeof *rc);
		rough_corners(l, rc);
	}
	for (int z = 0; z < GRID; z++) {
		for (int x = 0; x < GRID; x++) {
			if (!is_walk(l, x, z))
				continue;
			int i = cell_at(x, z);
			int p = l->piece[i];
			if (p >= 0) {
				if (done[p])
					continue;
				done[p] = true;
				const struct stairs *st = &l->pieces[p];
				uint32_t at[4][3];
				for (int u = 0; u < 4; u++) {
					for (int v = 0; v < 3; v++) {
						float e, n;
						piece_point(st, STAIRS_U[u], STAIRS_V[v], &e, &n);
						at[u][v] = walk_point(&w, e, piece_height(st, u) + wy, n);
					}
				}
				for (int u = 0; u < 3; u++) {
					for (int v = 0; v < 2; v++) {
						walk_tri(&w, at[u][v], at[u + 1][v], at[u + 1][v + 1]);
						walk_tri(&w, at[u][v], at[u + 1][v + 1], at[u][v + 1]);
					}
				}
				continue;
			}
			static const int cx[4] = { 0, 1, 1, 0 }, cz[4] = { 0, 0, 1, 1 };   /* SW, SE, NE, NW */
			static const char AFTER[4] = { 'S', 'E', 'N', 'W' };   /* the edge from each corner to the next */
			float ring[8][3];
			int nring = 0;
			bool extra = false;
			for (int k = 0; k < 4; k++) {
				ring[nring][0] = CELL * (x + cx[k]);
				ring[nring][1] = l->ch[i][k] + wy;
				ring[nring][2] = CELL * (z + cz[k]);
				if (rc) {
					const struct rough_corner *rk = &rc[(x + cx[k]) + CORNERS * (z + cz[k])];
					ring[nring][0] = rk->we;
					ring[nring][2] = rk->wn;
				}
				nring++;
				float e[3];
				if (l->npieces && piece_end_point(l, x, z, AFTER[k], e)) {
					ring[nring][0] = e[0];
					ring[nring][1] = e[1] + wy;
					ring[nring][2] = e[2];
					nring++;
					extra = true;
				}
			}
			uint32_t c[8];
			for (int k = 0; k < nring; k++)
				c[k] = walk_point(&w, ring[k][0], ring[k][1], ring[k][2]);
			if (!extra) {
				walk_tri(&w, c[0], c[1], c[2]);
				walk_tri(&w, c[0], c[2], c[3]);
				continue;
			}
			/* a fan round its middle: no triangle of no area over the points on its edge */
			float me = 0, mn = 0;
			for (int k = 0; k < nring; k++) {
				me += ring[k][0];
				mn += ring[k][2];
			}
			uint32_t mid = walk_point(&w, me / nring, l->ch[i][0] + wy, mn / nring);
			for (int k = 0; k < nring; k++)
				walk_tri(&w, mid, c[k], c[(k + 1) % nring]);
		}
	}
	free(done);
	free(rc);
	free(w.slot);
	free(w.key);
	*pos_out = w.pos ? w.pos : xmalloc(3 * sizeof(float));
	*np = w.n;
	*idx_out = w.idx ? w.idx : xmalloc(3 * sizeof(uint32_t));
	*ni = w.ni;
}

/* ---- the props' meshes ---- */

/* A part of a prop kind as the room draws it: the triangles of its copies, of one material, in one
 * mesh, with what the file says of the game's mesh and material. */
struct prop_prim {
	int kind, part;
	char *mesh_name;        /* the game's, in UTF-8 */
	uint32_t mesh_flags;    /* the model's and its .opr's (a glow's "additive") */
	float uv_scroll[2];     /* the .opr's, as the game's room gives the mesh */
	float specular_color[3], specular_power;
	char *mat_name;
	uint32_t mat_flags;
	int image, light_image; /* in l->images: its colour and its light map, -1 when none (light_image
	                         * LIGHT_OWN: the layout's own) */
	int alpha;              /* its picture's alpha channel: 1, 0, -1 when it is not there */
	bool alpha_map;         /* its picture made with its material's alpha map in its alpha */
	bool luv, col, alphas;  /* it has light UVs, colours, alphas */
	bool skip;              /* left out: its material has no picture, or the player's copy lacks it */
	const struct pol_material *mat;
	struct geo g;
};

/* A prop's material in glTF's words, as the game draws it: blended (the mesh's or the material's
 * "(alpha)"; by its alpha map too when it has one), cut at the shader's 0.75 with the picture's alpha
 * kept (a picture with alpha on a mesh the game does not blend), cut where its alpha map's red is
 * under 0.1 (the game's cut by an alpha map), or opaque. */
enum { PRIM_OPAQUE, PRIM_MASK, PRIM_BLEND, PRIM_MASK_MAP };

static int prim_mode(const struct prop_prim *p)
{
	if (p->mesh_flags & MESH_ALPHA || p->mat_flags & MATERIAL_ALPHA)
		return PRIM_BLEND;
	if (p->alpha_map)
		return PRIM_MASK_MAP;
	return p->alpha == 1 ? PRIM_MASK : PRIM_OPAQUE;
}

static const struct { uint32_t flag; const char *word; } MESH_WORDS[] = {
	{ MESH_NOLIGHTING, "nolighting" }, { MESH_NOMAKESHADOW, "nomakeshadow" }, { MESH_ENVMAP, "env" },
	{ MESH_BOTH, "both" }, { MESH_SPRITE, "sprite" }, { MESH_BLEND_ADDITIVE, "additive" },
	{ MESH_NO_EDGE, "no_edge" }, { MESH_NO_HEIGHT_DETECTION, "no_height_detection" }, { MESH_ALPHA, "alpha" },
	{ MESH_HAS_LIGHT_UV, "light_uv" }, { MESH_NO_ZWRITE, "no_zwrite" }, { MESH_HEIGHT_DETECTION, "height_detection" },
	{ MESH_HAS_SPECULAR_COLOR, "specular_color" }, { MESH_HAS_SPECULAR_POWER, "specular_power" },
	{ MESH_NO_DRAWSHADOW, "no_drawshadow" },
};

static void flag_words(char *out, size_t n, uint32_t flags, bool mesh)
{
	out[0] = 0;
	if (mesh) {
		for (int i = 0; i < COUNT(MESH_WORDS); i++) {
			if (flags & MESH_WORDS[i].flag) {
				size_t len = strlen(out);
				snprintf(out + len, n - len, "%s%s", len ? " " : "", MESH_WORDS[i].word);
			}
		}
	} else {
		snprintf(out, n, "%s%s%s", flags & MATERIAL_ALPHA ? "alpha" : "", flags & MATERIAL_ALPHA &&
		         flags & MATERIAL_SPRITE ? " " : "", flags & MATERIAL_SPRITE ? "sprite" : "");
	}
}

/* A prop's anchor: the middle of its place on the wall's line (m east, m north). */
static void anchor_of(char face, int x, int z, float shift, float *e, float *n)
{
	switch (face) {
	case 'N': *e = CELL * x + 2 + shift; *n = CELL * (z + 1); break;
	case 'S': *e = CELL * x + 2 + shift; *n = CELL * z; break;
	case 'E': *e = CELL * (x + 1); *n = CELL * z + 2 + shift; break;
	default: *e = CELL * x; *n = CELL * z + 2 + shift; break;
	}
}

/* The way into the room from a wall on face f (east, north). */
static void into_room(char f, float *e, float *n)
{
	*e = f == 'W' ? 1.0f : f == 'E' ? -1.0f : 0;
	*n = f == 'S' ? 1.0f : f == 'N' ? -1.0f : 0;
}

/* Quarter turns counterclockwise, seen from above, from a prop on face a to one on face b: the way
 * into the room turns from south (N) to east (W), north (S), west (E). */
static int turns(char a, char b)
{
	static const char CCW[] = "NWSE";
	return (int)((strchr(CCW, b) - CCW) - (strchr(CCW, a) - CCW) + 4) % 4;
}

static void turn(int k, float *e, float *n)
{
	for (int i = 0; i < k; i++) {
		float t = *e;
		*e = -*n;
		*n = t;
	}
}

static void mesh_box(const struct pol_mesh *m, float lo[3], float hi[3])
{
	for (int k = 0; k < 3; k++) {
		lo[k] = 1e30f;
		hi[k] = -1e30f;
	}
	for (uint32_t v = 0; v < m->nr_vertices; v++) {
		for (int k = 0; k < 3; k++) {
			lo[k] = fminf(lo[k], m->vertices[v].pos[k]);
			hi[k] = fmaxf(hi[k], m->vertices[v].pos[k]);
		}
	}
}

/* The copy of a mesh named name (or name and a copy's number) whose box's middle is nearest to e, n;
 * -1 when the model has none. */
static int find_copy(const struct pol *pol, const char *name, float e, float n)
{
	size_t len = strlen(name);
	int best = -1;
	float bd = 0;
	for (uint32_t i = 0; i < pol->nr_meshes; i++) {
		const struct pol_mesh *m = pol->meshes[i];
		if (!m || !m->name || strncmp(m->name, name, len) || !m->nr_vertices || !m->nr_triangles)
			continue;
		bool numbered = true;
		for (const char *p = m->name + len; *p; p++)
			numbered &= *p >= '0' && *p <= '9';
		if (!numbered)
			continue;
		float lo[3], hi[3];
		mesh_box(m, lo, hi);
		float de = (lo[0] + hi[0]) / 2 - e, dn = -(lo[2] + hi[2]) / 2 - n, d = de * de + dn * dn;
		if (best < 0 || d < bd) {
			best = (int)i;
			bd = d;
		}
	}
	return best;
}

/* The mesh named name exactly, with triangles (a skin file's prop's); -1 when the model has none. */
static int find_exact(const struct pol *pol, const char *name)
{
	for (uint32_t i = 0; i < pol->nr_meshes; i++) {
		const struct pol_mesh *m = pol->meshes[i];
		if (m && m->name && !strcmp(m->name, name) && m->nr_vertices && m->nr_triangles)
			return (int)i;
	}
	return -1;
}

/* The next mesh after at named as it is, with triangles: a skin file's model gives a node a mesh for
 * each of its materials, all named by the node; -1 after the last. */
static int next_named(const struct pol *pol, int at)
{
	const char *name = pol->meshes[at]->name;
	for (uint32_t i = (uint32_t)at + 1; i < pol->nr_meshes; i++) {
		const struct pol_mesh *m = pol->meshes[i];
		if (m && m->name && !strcmp(m->name, name) && m->nr_vertices && m->nr_triangles)
			return (int)i;
	}
	return -1;
}

/* The box of the meshes named as the mesh at is, from it on (a skin file's prop's node). */
static void named_box(const struct pol *pol, int at, float lo[3], float hi[3])
{
	mesh_box(pol->meshes[at], lo, hi);
	for (int i = next_named(pol, at); i >= 0; i = next_named(pol, i)) {
		float l[3], h[3];
		mesh_box(pol->meshes[i], l, h);
		for (int k = 0; k < 3; k++) {
			lo[k] = fminf(lo[k], l[k]);
			hi[k] = fmaxf(hi[k], h[k]);
		}
	}
}

/* A prop's anchor where the stock room has it, from its copy's box: the box's middle along the wall
 * and the cell line its back is nearest (m east, m north), on a wall of face f. */
static void copy_anchor(const struct pol_mesh *m, char f, float *e, float *n)
{
	float lo[3], hi[3];
	mesh_box(m, lo, hi);
	float e0 = lo[0], e1 = hi[0], n0 = -hi[2], n1 = -lo[2];
	switch (f) {
	case 'N': *e = (e0 + e1) / 2; *n = CELL * roundf(n1 / CELL); break;
	case 'S': *e = (e0 + e1) / 2; *n = CELL * roundf(n0 / CELL); break;
	case 'E': *e = CELL * roundf(e1 / CELL); *n = (n0 + n1) / 2; break;
	default: *e = CELL * roundf(e0 / CELL); *n = (n0 + n1) / 2; break;
	}
}

/* A picture of the file by its name, read from folder in the game's archive (the folder of its
 * first; the file names its pictures by name alone). */
static int add_image(struct rq_layout *l, const char *folder, const char *name, const char *alpha)
{
	for (int i = 0; i < l->nimages; i++) {
		bool place = l->image_folders[i][0] != MOD_FOLDER && folder[0] != MOD_FOLDER ? true
		           : !strcmp(l->image_folders[i], folder);
		if (place && !strcmp(l->images[i], name) && (alpha ? l->image_alphas[i] && !strcmp(l->image_alphas[i], alpha)
		                                                   : !l->image_alphas[i]))
			return i;
	}
	l->images = xrealloc(l->images, (l->nimages + 1) * sizeof *l->images);
	l->image_folders = xrealloc(l->image_folders, (l->nimages + 1) * sizeof *l->image_folders);
	l->image_alphas = xrealloc(l->image_alphas, (l->nimages + 1) * sizeof *l->image_alphas);
	l->images[l->nimages] = xstrdup(name);
	l->image_folders[l->nimages] = xstrdup(folder);
	l->image_alphas[l->nimages] = alpha ? xstrdup(alpha) : NULL;
	return l->nimages++;
}

static char *utf8_name(const char *sjis);

/* A picture's name in the file (UTF-8): the game's, or "colour+alpha map" for one made with an alpha
 * map in its alpha. */
static char *image_name(const struct rq_layout *l, int i)
{
	if (l->image_folders[i][0] == MOD_FOLDER) {
		/* a skin file's model's picture: "own0-t3.png", its model's number first */
		char *own = xmalloc(strlen(l->images[i]) + (l->image_alphas[i] ? strlen(l->image_alphas[i]) : 0) + 24);
		sprintf(own, "own%s-%s%s%s", l->image_folders[i] + 1, l->images[i], l->image_alphas[i] ? "+" : "",
		        l->image_alphas[i] ? l->image_alphas[i] : "");
		return own;
	}
	char *u = utf8_name(l->images[i]);
	if (!l->image_alphas[i])
		return u;
	char *a = utf8_name(l->image_alphas[i]);
	char *both = xmalloc(strlen(u) + strlen(a) + 2);
	sprintf(both, "%s+%s", u, a);
	free(u);
	free(a);
	return both;
}

/* A prim's kind's name: a prop's, the stairs' past the skin's props, then the room's meshes'. */
static const char *kind_name(const struct rq_layout *l, int kind)
{
	if (kind < l->skin->nprops)
		return l->skin->props[kind].name;
	return kind == l->skin->nprops ? "stairs" : l->skin->room_meshes[kind - l->skin->nprops - 1].name;
}

static char *utf8_name(const char *sjis)
{
	char *u = sjis2utf(sjis ? sjis : "", 0);
	return u ? u : xstrdup("");
}

/* A triangle's material: its group's, or the child its index picks (a blend group's first leaf, its
 * blend left out). */
static const struct pol_material *triangle_material(const struct pol *pol, const struct pol_mesh *m,
                                                    const struct pol_triangle *t)
{
	if (m->material >= pol->nr_materials)
		return NULL;
	const struct pol_material_group *g = &pol->materials[m->material];
	if (g->nr_children && t->material_group_index < g->nr_children) {
		const struct pol_material_group *child = &g->children[t->material_group_index];
		return child->nr_children ? &child->children[0].m : &child->m;
	}
	return &g->m;
}

/* The prim of kind's part on material mat, made when it is the first (a note when the player's copy
 * lacks its picture, which leaves it out); its pictures in folder. */
/* A prim's light map that is the layout's own (LIGHT_IMAGE), not a picture of the game's. */
#define LIGHT_OWN (-2)

/* Whether a picture of a prop's material has an alpha channel: 1, 0, -1 when it is not there (the
 * player's copy lacks it, or the skin file's model has no picture of that name). */
static int picture_alpha_of(const struct rq_layout *l, const char *folder, const char *name)
{
	if (folder[0] == MOD_FOLDER) {
		const struct mod_src *m = folder_src(l->own, folder);
		return m && m->glb ? rq_glb_picture_alpha(m->glb, name) : -1;
	}
	return l->game && l->game->picture_alpha ? l->game->picture_alpha(l->game->ctx, folder, name) : -1;
}

/* The prim of a kind's part and material, made at its first use; own_light: lit by the layout's own
 * light map where the material takes the stock room's (the Mountain's mist under its cliffs). */
static struct prop_prim *prim_for(struct ctx *c, struct rq_layout *l, struct prop_prim **prims, int *nprims, int kind,
                                  int part, const struct pol_mesh *m, const struct pol_material *mat, const char *folder,
                                  bool own_light)
{
	for (int i = 0; i < *nprims; i++) {
		if ((*prims)[i].kind == kind && (*prims)[i].part == part && (*prims)[i].mat == mat)
			return &(*prims)[i];
	}
	*prims = xrealloc(*prims, (*nprims + 1) * sizeof **prims);
	struct prop_prim *p = &(*prims)[(*nprims)++];
	memset(p, 0, sizeof *p);
	p->kind = kind;
	p->part = part;
	p->mat = mat;
	p->mesh_name = utf8_name(m->name);
	p->mesh_flags = m->flags;
	memcpy(p->uv_scroll, m->uv_scroll, sizeof p->uv_scroll);
	memcpy(p->specular_color, m->specular_color, sizeof p->specular_color);
	p->specular_power = m->specular_power;
	p->mat_name = utf8_name(mat ? mat->name : "default");
	p->mat_flags = mat ? mat->flags : 0;
	p->image = p->light_image = p->alpha = -1;
	if (!mat || !mat->textures[COLOR_MAP]) {
		p->skip = true;
		return p;
	}
	/* its alpha map, as a model's load takes one: a picture of its own, or the colour's file when it
	 * has no alpha, whose red the game blends or cuts by; put into the picture's alpha here */
	const char *am = mat->textures[ALPHA_MAP];
	if (am && am[0] && picture_alpha_of(l, folder, mat->textures[COLOR_MAP]) >= 0) {
		int has = picture_alpha_of(l, folder, am);
		if (!strcmp(am, mat->textures[COLOR_MAP]) && has == 1) {
			/* the colour's own alpha */
		} else if (has >= 0) {
			p->alpha_map = true;
		} else {
			char *u = utf8_name(am);
			problem(c, false, "props left out", "the player's copy of the game has no %s in %s: the %s skin's %s%s are drawn "
			        "without their alpha map", u, folder_shown(l->own, folder), l->skin->name, kind_name(l, kind),
			        kind < l->skin->nprops ? " props" : "");
			free(u);
		}
	}
	p->image = add_image(l, folder, mat->textures[COLOR_MAP], p->alpha_map ? am : NULL);
	p->luv = m->nr_light_uvs > 0 && mat->textures[LIGHT_MAP];
	p->light_image = !p->luv ? -1 : own_light ? LIGHT_OWN : add_image(l, folder, mat->textures[LIGHT_MAP], NULL);
	p->col = m->nr_colors > 0;
	p->alphas = m->nr_alphas > 0;
	p->alpha = picture_alpha_of(l, l->image_folders[p->image], l->images[p->image]);
	if (p->alpha < 0) {
		p->skip = true;
		char *u = utf8_name(l->images[p->image]);
		problem(c, false, "props left out", "the player's copy of the game has no %s in %s: the %s skin's %s%s are drawn "
		        "without their %s", u, folder_shown(l->own, l->image_folders[p->image]), l->skin->name,
		        kind_name(l, kind), kind < l->skin->nprops ? " props" : "", p->mesh_name);
		free(u);
	}
	return p;
}

/* Whether cell x, z holds one of the markers m, or is beside an exit. */
static bool mark_near(const struct rq_glb_marks *m, int x, int z)
{
	if (m->has_start && m->start.x == x && m->start.z == z)
		return true;
	for (int k = 0; k < 4; k++) {
		if (m->has_exit[k] && abs(m->exits[k].x - x) + abs(m->exits[k].z - z) <= 1)
			return true;
	}
	for (int k = 0; k < m->nspots; k++) {
		if (m->spots[k].x == x && m->spots[k].z == z)
			return true;
	}
	for (int k = 0; k < m->nwide; k++) {
		if (m->wide[k].x == x && m->wide[k].z == z)
			return true;
	}
	return false;
}

/* Whether cell x, z holds a marker of the layout's or of the call's (which take their place in the
 * room), or is beside an exit. */
static bool marker_near(const struct rq_layout *l, int x, int z)
{
	return mark_near(&l->marks, x, z) || (l->call && mark_near(l->call, x, z));
}

/* Of each 1000 rocks, those about as large as the game's copy (the rest smaller). */
#define SCATTER_LARGE 280

/* Whether cell x, z is an exit of m's or beside one, across a corner too. */
static bool exit_beside(const struct rq_glb_marks *m, int x, int z)
{
	for (int k = 0; k < 4; k++) {
		if (m->has_exit[k] && abs(m->exits[k].x - x) <= 1 && abs(m->exits[k].z - z) <= 1)
			return true;
	}
	return false;
}

/* How far a thing on the top stands at least past the rough walls' top edge (m): the edge as the walls
 * draw it, up to 3 m into rock two cells deep, further than TOP_MARGIN from the floor. */
#define TOP_EDGE 0.5f

/* The rough walls' top edges round e, n (m east, m north): for each floor cell within two cells of its
 * cell and each of its sides toward a solid cell, the edge between the side's two corners' tops. How
 * far e, n stands past the nearest (into the rock; under 0 over the wall's slope), and the way out of
 * it into the rock; past an edge's end, the distance from that corner's top. 1e30 with none. */
static float top_edge_past(const struct rq_layout *l, const struct rough_corner *rc, float e, float n, float *we,
                           float *wn)
{
	int x0 = (int)floorf(e / CELL), z0 = (int)floorf(n / CELL);
	float best = 1e30f;
	for (int z = z0 - 2; z <= z0 + 2; z++) {
		for (int x = x0 - 2; x <= x0 + 2; x++) {
			if (!is_floor(l, x, z))
				continue;
			for (int f = 0; f < 4; f++) {
				int dx = f == 1 ? 1 : f == 3 ? -1 : 0, dz = f == 2 ? 1 : f == 0 ? -1 : 0;
				if (is_floor(l, x + dx, z + dz))
					continue;
				int ax = x + (dx > 0), az = z + (dz > 0), bx = ax + (dz != 0), bz = az + (dx != 0);
				const struct rough_corner *a = &rc[ax + CORNERS * az], *b = &rc[bx + CORNERS * bz];
				float se = b->e[2] - a->e[2], sn = b->n[2] - a->n[2], len2 = se * se + sn * sn;
				if (len2 < 1e-6f)
					continue;
				float t = ((e - a->e[2]) * se + (n - a->n[2]) * sn) / len2, d, oe, on;
				if (t >= 0 && t <= 1) {
					float len = sqrtf(len2);
					oe = sn / len;
					on = -se / len;
					if (oe * (float)dx + on * (float)dz < 0) {
						oe = -oe;
						on = -on;
					}
					d = (e - a->e[2]) * oe + (n - a->n[2]) * on;
				} else {
					const struct rough_corner *c = t < 0 ? a : b;
					float ve = e - c->e[2], vn = n - c->n[2];
					d = sqrtf(ve * ve + vn * vn);
					oe = d > 1e-4f ? ve / d : (float)dx;
					on = d > 1e-4f ? vn / d : (float)dz;
				}
				if (d < best) {
					best = d;
					*we = oe;
					*wn = on;
				}
			}
		}
	}
	return best;
}

/* A thing on the top pushed past the rough walls' top edge by TOP_EDGE where it stands short of it. */
static void top_edge_push(const struct rq_layout *l, const struct rough_corner *rc, float *e, float *n)
{
	for (int k = 0; rc && k < 3; k++) {
		float we = 0, wn = 0, d = top_edge_past(l, rc, *e, *n, &we, &wn);
		if (d >= TOP_EDGE)
			return;
		*e += we * (TOP_EDGE - d + 0.01f);
		*n += wn * (TOP_EDGE - d + 0.01f);
	}
}

/* Whether a thing on the top at e, n (m east, m north) stands clear of the walls' slopes: in a solid
 * cell of the room's square, at least margin from every floor cell round it, and in a natural skin
 * (rc, the rough corners) TOP_EDGE past the walls' top edge. */
static bool top_clear(const struct rq_layout *l, const struct rough_corner *rc, float e, float n, float margin)
{
	int x = (int)floorf(e / CELL), z = (int)floorf(n / CELL);
	if (x < l->x0 || x > l->x1 || z < l->z0 || z > l->z1 || is_floor(l, x, z))
		return false;
	float we, wn;
	if (rc && top_edge_past(l, rc, e, n, &we, &wn) < TOP_EDGE - 0.02f)
		return false;
	for (int dz = -1; dz <= 1; dz++) {
		for (int dx = -1; dx <= 1; dx++) {
			if (!is_floor(l, x + dx, z + dz))
				continue;
			float ce = fmaxf(fmaxf(CELL * (x + dx) - e, 0), e - CELL * (x + dx + 1));
			float cn = fmaxf(fmaxf(CELL * (z + dz) - n, 0), n - CELL * (z + dz + 1));
			if (ce * ce + cn * cn < margin * margin)
				return false;
		}
	}
	return true;
}

static bool in_quad(const float q[4][2], float e, float n);

/* Whether e, n (m east, m north) is on the floor as drawn: in a floor cell's quad on the walls' feet. */
static bool on_drawn_floor(const struct rq_layout *l, const struct rough_corner *rc, float e, float n)
{
	static const int qx[4] = { 0, 1, 1, 0 }, qz[4] = { 0, 0, 1, 1 };   /* SW, SE, NE, NW */
	int cx = (int)floorf(e / CELL), cz = (int)floorf(n / CELL);
	for (int z = cz - 1; z <= cz + 1; z++) {
		for (int x = cx - 1; x <= cx + 1; x++) {
			if (!is_floor(l, x, z))
				continue;
			float q[4][2];
			for (int k = 0; k < 4; k++) {
				const struct rough_corner *c = &rc[(x + qx[k]) + CORNERS * (z + qz[k])];
				q[k][0] = c->e[0];
				q[k][1] = c->n[0];
			}
			if (in_quad(q, e, n))
				return true;
		}
	}
	return false;
}

/* How far inside a drop's edge a thing on the floor stands at least (m). */
#define RIM_IN 0.4f

/* A thing on the floor of cell x, z at e, n past a drop's edge (over the cliff) drawn back toward the
 * cell's middle until it stands RIM_IN inside the edge (by a wall's rock it may stand in the foot). */
static void rim_pull(const struct rq_layout *l, const struct rough_corner *rc, int x, int z, float *e, float *n)
{
	if (!rc || !l->skin->drop || on_drawn_floor(l, rc, *e, *n))
		return;
	int px = (int)floorf(*e / CELL), pz = (int)floorf(*n / CELL);
	bool by_drop = false;
	for (int dz = -1; dz <= 1; dz++) {
		for (int dx = -1; dx <= 1; dx++)
			by_drop |= is_drop(l, px + dx, pz + dz);
	}
	if (!by_drop)
		return;
	float me = CELL * x + CELL / 2, mn = CELL * z + CELL / 2, ve = *e - me, vn = *n - mn;
	float len = sqrtf(ve * ve + vn * vn), lo = 0, hi = 1;
	for (int k = 0; k < 12; k++) {
		float t = 0.5f * (lo + hi);
		if (on_drawn_floor(l, rc, me + ve * t, mn + vn * t))
			lo = t;
		else
			hi = t;
	}
	float t = len > 0 ? fmaxf(0, lo - RIM_IN / len) : 0;
	*e = me + ve * t;
	*n = mn + vn * t;
}

/* A thing's size by its rule: across and up against the copy's. */
static void scatter_size(const struct rq_layout *l, const struct scatter *sc, int x, int z, struct thing *t)
{
	const uint32_t salt = sc->salt;
	if (sc->size == SIZE_ROCK) {
		if (place_hash(l, x, z, salt + 5) % 1000 < SCATTER_LARGE) {
			t->up = 0.85f + 0.25f * hash_unit(l, x, z, salt + 6);
			t->across = t->up * (0.95f + 0.15f * hash_unit(l, x, z, salt + 7));
		} else {
			t->up = 0.14f + 0.62f * hash_unit(l, x, z, salt + 6);
			t->across = t->up * (1 + (0.8f - t->up) * 1.4f * hash_unit(l, x, z, salt + 7));
		}
	} else if (sc->size == SIZE_ALIKE) {
		if (place_hash(l, x, z, salt + 5) % 1000 < (uint32_t)sc->plain)
			t->up = 1;
		else
			t->up = sc->lo + (sc->hi - sc->lo) * hash_unit(l, x, z, salt + 6);
		t->across = t->up;
	} else {
		t->up = 1;
		t->across = sc->lo + (sc->hi - sc->lo) * hash_unit(l, x, z, salt + 6);
	}
}

/* How far each cell is from the floor, in cells (8 neighbours: 1 beside it, across a corner too),
 * up to 6; 0 on the floor. */
static void floor_rings(const struct rq_layout *l, uint8_t *ring)
{
	for (int i = 0; i < GRID * GRID; i++)
		ring[i] = l->cells[i] != SOLID ? 0 : 6;
	for (int z = 0; z < GRID; z++) {
		for (int x = 0; x < GRID; x++) {
			uint8_t *r = &ring[cell_at(x, z)];
			static const int dx[4] = { -1, -1, 0, 1 }, dz[4] = { 0, -1, -1, -1 };
			for (int k = 0; k < 4; k++) {
				int nx = x + dx[k], nz = z + dz[k];
				if (nx >= 0 && nx < GRID && nz >= 0 && ring[cell_at(nx, nz)] + 1 < *r)
					*r = (uint8_t)(ring[cell_at(nx, nz)] + 1);
			}
		}
	}
	for (int z = GRID - 1; z >= 0; z--) {
		for (int x = GRID - 1; x >= 0; x--) {
			uint8_t *r = &ring[cell_at(x, z)];
			static const int dx[4] = { 1, 1, 0, -1 }, dz[4] = { 0, 1, 1, 1 };
			for (int k = 0; k < 4; k++) {
				int nx = x + dx[k], nz = z + dz[k];
				if (nx >= 0 && nx < GRID && nz < GRID && ring[cell_at(nx, nz)] + 1 < *r)
					*r = (uint8_t)(ring[cell_at(nx, nz)] + 1);
			}
		}
	}
}

/* How far from the floor's grid line a thing on the top stands at least (m): past most walls' slopes;
 * where a wall's top reaches further (up to 3 m into rock two cells deep), top_clear keeps the thing
 * TOP_EDGE past the wall's own top edge. */
#define TOP_MARGIN 2.2f
/* A prop this wide or wider takes its solid cell on the top: one in a cell (a tree, a fence, a cow). */
#define TOP_BIG 3.0f

/* The spaced things standing so far (the trees), m east and m north. */
struct spaced {
	float (*at)[2];
	int count, cap;
};

static bool spaced_clear(const struct spaced *sp, float e, float n, float r)
{
	for (int i = 0; i < sp->count; i++) {
		float de = sp->at[i][0] - e, dn = sp->at[i][1] - n;
		if (de * de + dn * dn < r * r)
			return false;
	}
	return true;
}

static void spaced_add(struct spaced *sp, float e, float n)
{
	if (sp->count == sp->cap) {
		sp->cap = sp->cap ? sp->cap * 2 : 64;
		sp->at = xrealloc(sp->at, (size_t)sp->cap * sizeof *sp->at);
	}
	sp->at[sp->count][0] = e;
	sp->at[sp->count][1] = n;
	sp->count++;
}

/* Places a spaced thing tries in its cell before it gives the cell up. */
#define SPACE_TRIES 4

/* A thing's place on the top of solid cell x, z by the hash's salt: anywhere in the cell, then pushed
 * from the floor beside it and across its corners. */
static void top_place(const struct rq_layout *l, int x, int z, uint32_t salt, float *e, float *n)
{
	float fx = 0.4f + 3.2f * hash_unit(l, x, z, salt + 3), fz = 0.4f + 3.2f * hash_unit(l, x, z, salt + 4);
	if (is_floor(l, x - 1, z))
		fx = fmaxf(fx, TOP_MARGIN);
	if (is_floor(l, x + 1, z))
		fx = fminf(fx, CELL - TOP_MARGIN);
	if (is_floor(l, x, z - 1))
		fz = fmaxf(fz, TOP_MARGIN);
	if (is_floor(l, x, z + 1))
		fz = fminf(fz, CELL - TOP_MARGIN);
	static const int cdx[4] = { -1, 1, 1, -1 }, cdz[4] = { -1, -1, 1, 1 };   /* SW, SE, NE, NW */
	for (int k = 0; k < 4; k++) {
		if (!is_floor(l, x + cdx[k], z + cdz[k]))
			continue;
		float ox = cdx[k] < 0 ? 0 : CELL, oz = cdz[k] < 0 ? 0 : CELL;
		float ve = fx - ox, vn = fz - oz, d = sqrtf(ve * ve + vn * vn);
		if (d >= TOP_MARGIN)
			continue;
		if (d < 1e-3f) {
			ve = -(float)cdx[k];
			vn = -(float)cdz[k];
			d = sqrtf(2.0f);
		}
		fx = ox + ve * TOP_MARGIN / d;
		fz = oz + vn * TOP_MARGIN / d;
	}
	*e = CELL * x + fx;
	*n = CELL * z + fz;
}

/* A rule's things on the top: in the solid cells of the room's square by their ring's share, none
 * beside an exit, a large one in a cell no other large one takes; anywhere in the cell but at least
 * TOP_MARGIN from the floor; a spaced one (a tree) its rule's space from every other, tried again
 * elsewhere in its cell up to SPACE_TRIES times. */
static void scatter_top(struct rq_layout *l, const struct scatter *sc, int kind, uint8_t *taken, const uint8_t *ring,
                        struct spaced *sp, const struct rough_corner *rc)
{
	const uint32_t salt = sc->salt;
	bool big = l->skin->props[kind].width >= TOP_BIG;
	for (int z = l->z0; z <= l->z1; z++) {
		for (int x = l->x0; x <= l->x1; x++) {
			int i = cell_at(x, z);
			if (is_floor(l, x, z) || (big && taken[i]) || exit_beside(&l->marks, x, z) ||
			    (l->call && exit_beside(l->call, x, z)))
				continue;
			int rg = ring[i] < 1 ? 1 : ring[i];
			if (place_hash(l, x, z, salt) % 1000 >= (uint32_t)sc->rings[rg - 1])
				continue;
			float e = 0, n = 0;
			bool ok = false;
			for (int t = 0; t < (sc->space > 0 ? SPACE_TRIES : 1) && !ok; t++) {
				top_place(l, x, z, salt + 20 * (uint32_t)t, &e, &n);
				top_edge_push(l, rc, &e, &n);
				ok = top_clear(l, rc, e, n, TOP_MARGIN - 0.05f) &&
				     (sc->space <= 0 || spaced_clear(sp, e, n, sc->space));
			}
			if (!ok)
				continue;
			if (sc->space > 0)
				spaced_add(sp, e, n);
			struct thing *t = &l->things[l->nthings++];
			t->kind = kind;
			t->e = e;
			t->n = n;
			t->base = l->top[i];
			scatter_size(l, sc, x, z, t);
			t->yaw = TWO_PI * hash_unit(l, x, z, salt + 8);
			if (big)
				taken[i] = 1;
			l->nscattered++;
			l->on_top++;
		}
	}
}

/* The meshes standing on the floor or the top: the layout's free props in their cells' middles, then
 * each of the skin's scattered props by its share, none on a marker's cell or beside an exit or in a
 * cell with a prop of the layout's: over the floor cells, in a cell with a wall most often by it,
 * partly in it, else anywhere in the cell; behind one of a floor cell's walls, in the rock or on the
 * top; or on the top of the room's square's solid cells by how far they are from the floor. Of its
 * sizes, turned every way (a fence along its wall); a hash of the cell draws each. The dark spot under
 * each that has one. */
static void place_things(struct rq_layout *l)
{
	const struct skin *s = l->skin;
	int nfree = 0;
	for (int i = 0; i < l->nprops; i++)
		nfree += s->props[l->props[i].kind].how == PROP_FREE;
	int most = nfree;
	if (l->scatter)
		most += GRID * GRID * s->nscatters;
	if (!most)
		return;
	uint8_t *taken = xcalloc(GRID * GRID, 1);
	uint8_t *ring = NULL;
	struct spaced sp = { 0 };
	/* a natural skin's walls as build_rough draws them, for the things on the top to stand past */
	struct rough_corner *rc = NULL;
	if (s->rough && l->scatter) {
		rc = xmalloc(CORNERS * CORNERS * sizeof *rc);
		rough_corners(l, rc);
	}
	l->things = xmalloc((size_t)most * sizeof *l->things);
	for (int i = 0; i < l->nprops; i++) {
		const struct placed *pl = &l->props[i];
		taken[cell_at(pl->x, pl->z)] = 1;
		if (s->props[pl->kind].how != PROP_FREE)
			continue;
		struct thing *t = &l->things[l->nthings++];
		t->kind = pl->kind;
		t->e = CELL * pl->x + CELL / 2 + pl->off_e;
		t->n = CELL * pl->z + CELL / 2 + pl->off_n;
		t->yaw = pl->turned ? pl->yaw : TWO_PI * hash_unit(l, pl->x, pl->z, 40);
		t->across = pl->across > 0 ? pl->across : 1;
		t->up = pl->up > 0 ? pl->up : 1;
		t->base = 0;
		if (pl->on_top) {
			/* on the top of the cell its point is in */
			int px = (int)floorf(t->e / CELL), pz = (int)floorf(t->n / CELL);
			t->base = l->top[cell_at(px, pz)];
			l->on_top++;
		}
	}
	/* the layout's own things of a kind the skin spaces (its trees): the scattered keep off them too */
	for (int i = 0; l->scatter && i < l->nthings; i++) {
		for (int q = 0; q < s->nscatters; q++) {
			if (s->scatters[q].space > 0 && !strcmp(s->scatters[q].prop, s->props[l->things[i].kind].name)) {
				spaced_add(&sp, l->things[i].e, l->things[i].n);
				break;
			}
		}
	}
	for (int r = 0; l->scatter && r < s->nscatters; r++) {
		const struct scatter *sc = &s->scatters[r];
		const uint32_t salt = sc->salt;
		int kind = -1;
		for (int k = 0; k < s->nprops; k++) {
			if (!strcmp(sc->prop, s->props[k].name))
				kind = k;
		}
		if (kind < 0)
			continue;
		if (sc->where == SCATTER_TOP) {
			if (!ring) {
				ring = xmalloc(GRID * GRID);
				floor_rings(l, ring);
			}
			scatter_top(l, sc, kind, taken, ring, &sp, rc);
			continue;
		}
		bool big = sc->top && s->props[kind].width >= TOP_BIG;
		for (int z = 0; z < GRID; z++) {
			for (int x = 0; x < GRID; x++) {
				if (!is_walk(l, x, z) || taken[cell_at(x, z)] || marker_near(l, x, z))
					continue;
				char walls[4];
				int nw = 0;
				for (int k = 0; k < 4; k++) {
					char f = FACES[k];
					int ox = x + (f == 'E') - (f == 'W'), oz = z + (f == 'N') - (f == 'S');
					if (!is_floor(l, ox, oz) && (!sc->drop_only || is_drop(l, ox, oz)))
						walls[nw++] = f;
				}
				if ((sc->where == SCATTER_WALLS && !nw) || place_hash(l, x, z, salt) % 1000 >= (uint32_t)sc->share)
					continue;
				struct thing *t = &l->things[l->nthings++];
				t->kind = kind;
				t->base = 0;
				char f = 0;
				if (nw && (sc->where == SCATTER_WALLS || place_hash(l, x, z, salt + 1) % 1000 < (uint32_t)sc->by_wall)) {
					/* along the wall, out of it (under 0 into it) */
					f = walls[place_hash(l, x, z, salt + 2) % (uint32_t)nw];
					float along = sc->along + sc->along_span * hash_unit(l, x, z, salt + 3);
					float off = sc->off + sc->off_span * hash_unit(l, x, z, salt + 4);
					switch (f) {
					case 'N': t->e = CELL * x + along; t->n = CELL * (z + 1) - off; break;
					case 'S': t->e = CELL * x + along; t->n = CELL * z + off; break;
					case 'E': t->e = CELL * (x + 1) - off; t->n = CELL * z + along; break;
					default: t->e = CELL * x + off; t->n = CELL * z + along; break;
					}
				} else {
					t->e = CELL * x + 0.8f + 2.4f * hash_unit(l, x, z, salt + 3);
					t->n = CELL * z + 0.8f + 2.4f * hash_unit(l, x, z, salt + 4);
				}
				scatter_size(l, sc, x, z, t);
				t->yaw = TWO_PI * hash_unit(l, x, z, salt + 8);
				if (sc->along_wall && f) {
					/* along its wall, either way round, a little askew */
					float a = f == 'N' || f == 'S' ? 0 : TWO_PI / 4;
					if (hash_unit(l, x, z, salt + 8) >= 0.5f)
						a += TWO_PI / 2;
					t->yaw = a + 0.25f * hash_tri(l, x, z, salt + 9);
				}
				/* on the floor of a skin with drops: not over a cliff */
				if (!sc->top)
					rim_pull(l, rc, x, z, &t->e, &t->n);
				if (sc->space > 0) {
					/* a spaced one (the Snow's trees) its space from every other */
					if (!spaced_clear(&sp, t->e, t->n, sc->space)) {
						l->nthings--;
						continue;
					}
					spaced_add(&sp, t->e, t->n);
				}
				if (sc->top) {
					/* on the top behind the wall, clear of its slope; a large one in a cell of its own */
					top_edge_push(l, rc, &t->e, &t->n);
					int ci = cell_at((int)floorf(t->e / CELL), (int)floorf(t->n / CELL));
					if (!top_clear(l, rc, t->e, t->n, TOP_MARGIN - 0.3f) || (big && taken[ci])) {
						l->nthings--;
						continue;
					}
					t->base = l->top[ci];
					if (big)
						taken[ci] = 1;
					l->on_top++;
				}
				l->nscattered++;
			}
		}
	}
	free(sp.at);
	free(ring);
	free(taken);
	free(rc);
	l->shades = xmalloc((size_t)(l->nthings ? l->nthings : 1) * sizeof *l->shades);
	for (int i = 0; i < l->nthings; i++) {
		const struct thing *t = &l->things[i];
		const struct prop_kind *pk = &s->props[t->kind];
		if (pk->shade <= 0)
			continue;
		struct shade *sh = &l->shades[l->nshades++];
		sh->e = t->e;
		sh->n = t->n;
		sh->r = pk->shade * t->across;
		sh->d = pk->shade_dark;
		sh->core = pk->shade_core * t->across;
	}
}

/* The layout's mesh props, copied from the skin's stock room's model: for each kind, its parts'
 * copies nearest its anchor there, turned and moved onto each of its places, a free prop's turned
 * and sized onto each of its things. The torches' pools too. Notes for a part the model lacks. */
/* The layout's props whose meshes are in pol: the skin's stock room's (model 0, folder its folder) or
 * a skin file's model (model k + 1, its folder MOD_FOLDER and k). */
static void build_props(struct ctx *c, struct rq_layout *l, const struct pol *pol, const char *folder, int model,
                        struct prop_prim **prims, int *nprims)
{
	const struct skin *s = l->skin;
	int src[16][3];
	float ae[16], an[16];   /* each kind's anchor in the stock room, from its first part's copy */
	for (int k = 0; k < s->nprops && k < 16; k++) {
		const struct prop_kind *pk = &s->props[k];
		ae[k] = pk->src_e;
		an[k] = pk->src_n;
		src[k][0] = src[k][1] = src[k][2] = -1;
		if (pk->model != model)
			continue;
		bool used = false;
		for (int i = 0; i < l->nprops; i++)
			used |= l->props[i].kind == k;
		for (int i = 0; i < l->nthings; i++)
			used |= l->things[i].kind == k;
		for (int p = 0; p < pk->nparts; p++) {
			src[k][p] = pk->how == PROP_TILE ? -1 : model ? find_exact(pol, pk->parts[p])
			          : find_copy(pol, pk->parts[p], pk->src_e, pk->src_n);
			if (used && src[k][p] < 0 && !model)
				problem(c, false, "props left out", "the game's %s has no mesh %s: the %s skin's %s props are drawn "
				        "without it", strrchr(s->folder, '\\') + 1, pk->parts[p], s->name, pk->name);
		}
		if (pk->how == PROP_MESH && pk->nparts && src[k][0] >= 0) {
			if (model) {
				/* a skin file's: its back on z = 0, its middle along the wall its node's box's */
				float lo[3], hi[3];
				named_box(pol, src[k][0], lo, hi);
				ae[k] = (lo[0] + hi[0]) / 2;
				an[k] = 0;
			} else {
				copy_anchor(pol->meshes[src[k][0]], pk->src_face, &ae[k], &an[k]);
			}
		}
		if (pk->how == PROP_FREE && pk->nparts && src[k][0] >= 0) {
			/* a free prop's middle: its copy's box's (a skin file's node's) */
			float lo[3], hi[3];
			if (model)
				named_box(pol, src[k][0], lo, hi);
			else
				mesh_box(pol->meshes[src[k][0]], lo, hi);
			ae[k] = (lo[0] + hi[0]) / 2;
			an[k] = -(lo[2] + hi[2]) / 2;
		}
	}
	for (int i = 0; i < l->nthings; i++) {
		const struct thing *th = &l->things[i];
		const struct prop_kind *pk = &s->props[th->kind];
		if (th->kind >= 16 || pk->model != model)
			continue;
		float cy = cosf(th->yaw), sy = sinf(th->yaw);
		for (int p = 0; p < pk->nparts; p++) {
			for (int mi = src[th->kind][p]; mi >= 0; mi = model ? next_named(pol, mi) : -1) {
				const struct pol_mesh *m = pol->meshes[mi];
				for (uint32_t t = 0; t < m->nr_triangles; t++) {
					const struct pol_triangle *tr = &m->triangles[t];
					const struct pol_material *mat = triangle_material(pol, m, tr);
					struct prop_prim *pp = prim_for(c, l, prims, nprims, th->kind, p, m, mat, folder, false);
					if (pp->skip)
						continue;
					bool ok = true;
					for (int v = 0; v < 3; v++) {
						ok &= tr->vert_index[v] < m->nr_vertices && (!m->nr_uvs || tr->uv_index[v] < m->nr_uvs) &&
						      (!pp->luv || tr->light_uv_index[v] < m->nr_light_uvs) &&
						      (!pp->col || tr->color_index[v] < m->nr_colors) &&
						      (!pp->alphas || tr->alpha_index[v] < m->nr_alphas);
					}
					if (!ok)
						continue;
					uint32_t at[3];
					for (int v = 0; v < 3; v++) {
						const float *sp = m->vertices[tr->vert_index[v]].pos;
						float de = (sp[0] - ae[th->kind]) * th->across, dn = (-sp[2] - an[th->kind]) * th->across;
						/* from the ground under the copy in the stock room to the ground under the thing */
						float y = th->base == 0 && pk->ground == 0 ? sp[1] * th->up : th->base + (sp[1] - pk->ground) * th->up;
						float pos[3] = { th->e + de * cy - dn * sy, y, -(th->n + de * sy + dn * cy) };
						/* the normal through the sizes (their inverse), then turned */
						float ne = tr->normals[v][0] / th->across, ny = tr->normals[v][1] / th->up;
						float nn = -tr->normals[v][2] / th->across;
						float len = sqrtf(ne * ne + ny * ny + nn * nn);
						len = len > 0 ? len : 1;
						float nrm[3] = { (ne * cy - nn * sy) / len, ny / len, -(ne * sy + nn * cy) / len };
						float uv[2] = { 0, 0 }, luv[2] = { 0, 0 }, col[4] = { 1, 1, 1, 1 };
						if (m->nr_uvs) {
							uv[0] = m->uvs[tr->uv_index[v]][0] * mat->uv_tiling[0];
							uv[1] = m->uvs[tr->uv_index[v]][1] * mat->uv_tiling[1];
						}
						if (pp->luv)
							memcpy(luv, m->light_uvs[tr->light_uv_index[v]], sizeof luv);
						if (pp->col) {
							for (int q = 0; q < 3; q++)
								col[q] = srgb_decode(m->colors[tr->color_index[v]][q]);
						}
						if (pp->alphas)
							col[3] = m->alphas[tr->alpha_index[v]];
						at[v] = geo_point(&pp->g, pos, nrm, uv, luv, col);
					}
					/* a turn keeps the triangles' way round; the sizes, all positive, keep it too */
					geo_tri(&pp->g, at[0], at[1], at[2]);
				}
			}
		}
	}
	for (int i = 0; i < l->nprops; i++) {
		const struct placed *pl = &l->props[i];
		const struct prop_kind *pk = &s->props[pl->kind];
		if (pk->how != PROP_MESH || pl->kind >= 16 || pk->model != model)
			continue;
		float te, tn;
		anchor_of(pl->face, pl->x, pl->z, pl->shift, &te, &tn);
		int k = turns(pk->src_face, pl->face);
		if (pk->torch) {
			float ie, in;
			into_room(pl->face, &ie, &in);
			l->torches = xrealloc(l->torches, (l->ntorches + 1) * sizeof *l->torches);
			l->torches[l->ntorches].e = te + 0.5f * ie;
			l->torches[l->ntorches].n = tn + 0.5f * in;
			l->ntorches++;
		}
		for (int p = 0; p < pk->nparts; p++) {
			for (int mi = src[pl->kind][p]; mi >= 0; mi = model ? next_named(pol, mi) : -1) {
				const struct pol_mesh *m = pol->meshes[mi];
				for (uint32_t t = 0; t < m->nr_triangles; t++) {
					const struct pol_triangle *tr = &m->triangles[t];
					const struct pol_material *mat = triangle_material(pol, m, tr);
					struct prop_prim *pp = prim_for(c, l, prims, nprims, pl->kind, p, m, mat, folder, false);
					if (pp->skip)
						continue;
					uint32_t at[3];
					bool ok = true;
					for (int v = 0; v < 3; v++) {
						ok &= tr->vert_index[v] < m->nr_vertices && (!m->nr_uvs || tr->uv_index[v] < m->nr_uvs) &&
						      (!pp->luv || tr->light_uv_index[v] < m->nr_light_uvs) &&
						      (!pp->col || tr->color_index[v] < m->nr_colors) &&
						      (!pp->alphas || tr->alpha_index[v] < m->nr_alphas);
					}
					if (!ok)
						continue;
					for (int v = 0; v < 3; v++) {
						const float *sp = m->vertices[tr->vert_index[v]].pos;
						float de = sp[0] - ae[pl->kind], dn = -sp[2] - an[pl->kind];
						turn(k, &de, &dn);
						float pos[3] = { te + de, sp[1] + l->ch[cell_at(pl->x, pl->z)][0], -(tn + dn) };
						float ne = tr->normals[v][0], nn = -tr->normals[v][2];
						turn(k, &ne, &nn);
						float nrm[3] = { ne, tr->normals[v][1], -nn };
						float uv[2] = { 0, 0 }, luv[2] = { 0, 0 }, col[4] = { 1, 1, 1, 1 };
						if (m->nr_uvs) {
							/* the file's UVs carry the material's tiling */
							uv[0] = m->uvs[tr->uv_index[v]][0] * mat->uv_tiling[0];
							uv[1] = m->uvs[tr->uv_index[v]][1] * mat->uv_tiling[1];
						}
						if (pp->luv)
							memcpy(luv, m->light_uvs[tr->light_uv_index[v]], sizeof luv);
						if (pp->col) {
							for (int q = 0; q < 3; q++)
								col[q] = srgb_decode(m->colors[tr->color_index[v]][q]);
						}
						if (pp->alphas)
							col[3] = m->alphas[tr->alpha_index[v]];
						at[v] = geo_point(&pp->g, pos, nrm, uv, luv, col);
					}
					geo_tri(&pp->g, at[0], at[1], at[2]);
				}
			}
		}
	}
	/* what the file keeps of the model: the materials are read now */
	for (int i = 0; i < *nprims; i++)
		(*prims)[i].mat = NULL;
}

/* Quarter turns counterclockwise, seen from above, from a piece rising toward a to one rising
 * toward b. */
static int rise_turns(char a, char b)
{
	static const char CCW[] = "ENWS";
	return (int)((strchr(CCW, b) - CCW) - (strchr(CCW, a) - CCW) + 4) % 4;
}

/* The layout's stairs, copied from the skin's stairs' stock room's model: the copy nearest its place
 * there, turned and moved onto each piece, lower for a piece rising less than its 4 m. A note when
 * the model lacks it. */
static void build_stairs(struct ctx *c, struct rq_layout *l, const struct pol *pol, struct prop_prim **prims,
                         int *nprims)
{
	const struct skin *s = l->skin;
	int src = find_copy(pol, s->stairs_mesh, s->stairs_e, s->stairs_n);
	if (src < 0) {
		problem(c, false, "props left out", "the game's %s has no mesh %s: the layout's %d stairs are left out (their "
		        "walk mesh stays)", strrchr(s->stairs_folder, '\\') + 1, s->stairs_mesh, l->npieces);
		return;
	}
	const struct pol_mesh *m = pol->meshes[src];
	float lo[3], hi[3];
	mesh_box(m, lo, hi);
	/* the copy's foot: the middle of its low edge on the cells' lines, its height in whole metres */
	float e0 = lo[0], e1 = hi[0], n0 = -hi[2], n1 = -lo[2], ae, an;
	switch (s->stairs_rise) {
	case 'E': ae = CELL * roundf(e0 / CELL); an = (n0 + n1) / 2; break;
	case 'W': ae = CELL * roundf(e1 / CELL); an = (n0 + n1) / 2; break;
	case 'N': ae = (e0 + e1) / 2; an = CELL * roundf(n0 / CELL); break;
	default: ae = (e0 + e1) / 2; an = CELL * roundf(n1 / CELL); break;
	}
	float ay = roundf(lo[1]);
	int kind = s->nprops;
	for (int i = 0; i < l->npieces; i++) {
		const struct stairs *p = &l->pieces[i];
		float te, tn;
		piece_point(p, 0, CELL, &te, &tn);
		int k = rise_turns(s->stairs_rise, p->rise);
		float sy = p->height / 4.0f;
		for (uint32_t t = 0; t < m->nr_triangles; t++) {
			const struct pol_triangle *tr = &m->triangles[t];
			const struct pol_material *mat = triangle_material(pol, m, tr);
			struct prop_prim *pp = prim_for(c, l, prims, nprims, kind, 0, m, mat, s->stairs_folder, false);
			if (pp->skip)
				continue;
			bool ok = true;
			for (int v = 0; v < 3; v++) {
				ok &= tr->vert_index[v] < m->nr_vertices && (!m->nr_uvs || tr->uv_index[v] < m->nr_uvs) &&
				      (!pp->luv || tr->light_uv_index[v] < m->nr_light_uvs) &&
				      (!pp->col || tr->color_index[v] < m->nr_colors) &&
				      (!pp->alphas || tr->alpha_index[v] < m->nr_alphas);
			}
			if (!ok)
				continue;
			uint32_t at[3];
			for (int v = 0; v < 3; v++) {
				const float *sp = m->vertices[tr->vert_index[v]].pos;
				float de = sp[0] - ae, dn = -sp[2] - an;
				turn(k, &de, &dn);
				float pos[3] = { te + de, p->lo + (sp[1] - ay) * sy, -(tn + dn) };
				/* a normal under the piece's height: its upward part grows as the piece is lower */
				float ne = tr->normals[v][0], nu = tr->normals[v][1] / (sy > 0 ? sy : 1), nn = -tr->normals[v][2];
				turn(k, &ne, &nn);
				float len = sqrtf(ne * ne + nu * nu + nn * nn);
				len = len > 0 ? len : 1;
				float nrm[3] = { ne / len, nu / len, -nn / len };
				float uv[2] = { 0, 0 }, luv[2] = { 0, 0 }, col[4] = { 1, 1, 1, 1 };
				if (m->nr_uvs) {
					uv[0] = m->uvs[tr->uv_index[v]][0] * mat->uv_tiling[0];
					uv[1] = m->uvs[tr->uv_index[v]][1] * mat->uv_tiling[1];
				}
				if (pp->luv)
					memcpy(luv, m->light_uvs[tr->light_uv_index[v]], sizeof luv);
				if (pp->col) {
					for (int q = 0; q < 3; q++)
						col[q] = srgb_decode(m->colors[tr->color_index[v]][q]);
				}
				if (pp->alphas)
					col[3] = m->alphas[tr->alpha_index[v]];
				at[v] = geo_point(&pp->g, pos, nrm, uv, luv, col);
			}
			geo_tri(&pp->g, at[0], at[1], at[2]);
		}
	}
	for (int i = 0; i < *nprims; i++)
		(*prims)[i].mat = NULL;
}

/* The skin's room meshes from its stock room's model: a sheet over the floor cells and the cells
 * beside them (across a corner too), its points on the cells' corners (where the rough walls move
 * a corner, on its top's place), its UVs from their places, its alpha 1 where a floor cell touches
 * the corner and 0 beyond, with the stock mesh's material, flags and colour; or the stock mesh copied
 * where it stands. A note when the model lacks it. */
/* The skirt under a skin's drops (ROOM_DROP, the Mountain's mist): on each floor cell's side toward a
 * solid cell that drops away, from its cliff's bottom (its corners' tier 2) down to rm->y and
 * DROP_SKIRT_OUT m further out along each corner's way, opaque at the top and clear at the bottom, the
 * skin's square rm->u[0], rm->v[0] across each side from its top to its bottom (as the game's), under
 * the floor's light map. */
#define DROP_SKIRT_OUT 1.5f

static void build_drop_skirt(struct rq_layout *l, const struct room_mesh *rm, struct prop_prim *pp,
                             const struct rough_corner *rc)
{
	const struct skin *s = l->skin;
	struct rect sq = tile_rect(s, (int)rm->u[0], (int)rm->v[0]);
	float none[2] = { 0, 0 };
	for (int z = 0; z < GRID; z++) {
		for (int x = 0; x < GRID; x++) {
			if (!is_floor(l, x, z))
				continue;
			for (int q = 0; q < 4; q++) {
				char f = FACES[q];
				int ox = x + (f == 'E') - (f == 'W'), oz = z + (f == 'N') - (f == 'S');
				if (is_floor(l, ox, oz) || !is_drop(l, ox, oz))
					continue;
				int ends[2][2];
				float ne = 0, nn = 0;   /* out of the floor */
				switch (f) {
				case 'N': ends[0][0] = x; ends[0][1] = z + 1; ends[1][0] = x + 1; ends[1][1] = z + 1; nn = 1; break;
				case 'S': ends[0][0] = x + 1; ends[0][1] = z; ends[1][0] = x; ends[1][1] = z; nn = -1; break;
				case 'E': ends[0][0] = x + 1; ends[0][1] = z + 1; ends[1][0] = x + 1; ends[1][1] = z; ne = 1; break;
				default: ends[0][0] = x; ends[0][1] = z; ends[1][0] = x; ends[1][1] = z + 1; ne = -1; break;
				}
				uint32_t pt[2][2];   /* [end][top, bottom] */
				float pos[2][2][3];
				for (int k = 0; k < 2; k++) {
					int ci = ends[k][0] + CORNERS * ends[k][1];
					const struct rough_corner *c = &rc[ci];
					float we = c->e[2] - c->e[0], wn = c->n[2] - c->n[0], wl = sqrtf(we * we + wn * wn);
					if (wl < 1e-4f) {
						we = ne;
						wn = nn;
						wl = 1;
					}
					float p[2][3] = {
						{ c->e[2], c->top_y, -c->n[2] },
						{ c->e[2] + DROP_SKIRT_OUT * we / wl, rm->y, -(c->n[2] + DROP_SKIRT_OUT * wn / wl) },
					};
					for (int b = 0; b < 2; b++) {
						memcpy(pos[k][b], p[b], sizeof p[b]);
						float luv[2] = { none[0], none[1] }, col[4] = { 1, 1, 1, b ? 0.0f : 1.0f };
						float nrm[3] = { we / wl, 0, -wn / wl };
						float uv[2] = { sq.u0 + (k ? sq.w : 0), sq.v0 + (b ? sq.h : 0) };
						if (pp->luv)
							project(&l->light, p[b], luv);
						pt[k][b] = geo_point(&pp->g, p[b], nrm, uv, luv, col);
					}
				}
				/* wound to face out of the floor */
				float e1[3], e2[3];
				for (int k = 0; k < 3; k++) {
					e1[k] = pos[1][0][k] - pos[0][0][k];
					e2[k] = pos[0][1][k] - pos[0][0][k];
				}
				float cr[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
				if (cr[0] * ne - cr[2] * nn >= 0) {
					geo_tri(&pp->g, pt[0][0], pt[1][0], pt[1][1]);
					geo_tri(&pp->g, pt[0][0], pt[1][1], pt[0][1]);
				} else {
					geo_tri(&pp->g, pt[0][0], pt[1][1], pt[1][0]);
					geo_tri(&pp->g, pt[0][0], pt[0][1], pt[1][1]);
				}
			}
		}
	}
}

/* How far a point (m east, m north) is from the floor's outline into the floor: 0 on it or past it,
 * up to 3 m (the cells round its cell). */
static float floor_depth(const struct rq_layout *l, float e, float n)
{
	int px = (int)floorf(e / CELL), pz = (int)floorf(n / CELL);
	float best = 3;
	for (int z = pz - 1; z <= pz + 1; z++) {
		for (int x = px - 1; x <= px + 1; x++) {
			if (is_floor(l, x, z))
				continue;
			float de = fmaxf(fmaxf(CELL * x - e, e - CELL * x - CELL), 0);
			float dn = fmaxf(fmaxf(CELL * z - n, n - CELL * z - CELL), 0);
			best = fminf(best, sqrtf(de * de + dn * dn));
		}
	}
	return best;
}

/* A sheet over the floor cells and the cells round them (rm's height and UVs, colour col) on points 2 m
 * apart, each cell's corners (on the rough walls' tops at the floor's outline), its edges' middles and
 * its middle, each one's alpha by how far its place on the grid is into the floor (rm->fade). The cells
 * it covers. */
static int sheet_faded(struct rq_layout *l, const struct room_mesh *rm, struct prop_prim *pp,
                       const struct rough_corner *rc, const float col[4])
{
	static const float up[3] = { 0, 1, 0 };
	/* the points at the half corners of the grid, (2 CORNERS - 1) a side, made once each */
	const int side = 2 * CORNERS - 1;
	int32_t *at = xmalloc((size_t)side * side * sizeof *at);
	for (int i = 0; i < side * side; i++)
		at[i] = -1;
	int cells = 0;
	for (int z = l->z0; z <= l->z1; z++) {
		for (int x = l->x0; x <= l->x1; x++) {
			bool under = false;
			for (int dz = -1; dz <= 1; dz++) {
				for (int dx = -1; dx <= 1; dx++)
					under |= is_floor(l, x + dx, z + dz);
			}
			if (!under)
				continue;
			cells++;
			/* the cell's corners where the sheet lies: SW, SE, NE, NW */
			float ce[4], cn[4];
			static const int cx[4] = { 0, 1, 1, 0 }, cz[4] = { 0, 0, 1, 1 };
			for (int v = 0; v < 4; v++) {
				int ci = (x + cx[v]) + CORNERS * (z + cz[v]);
				ce[v] = rc ? rc[ci].e[2] : CELL * (x + cx[v]);
				cn[v] = rc ? rc[ci].n[2] : CELL * (z + cz[v]);
			}
			uint32_t q[3][3];
			for (int j = 0; j < 3; j++) {
				for (int i = 0; i < 3; i++) {
					int hi = 2 * x + i, hj = 2 * z + j;
					int32_t *slot = &at[hi + side * hj];
					if (*slot < 0) {
						/* bilinear over the cell's four corners */
						float s = 0.5f * i, t = 0.5f * j;
						float e = (1 - s) * (1 - t) * ce[0] + s * (1 - t) * ce[1] + s * t * ce[2] + (1 - s) * t * ce[3];
						float n = (1 - s) * (1 - t) * cn[0] + s * (1 - t) * cn[1] + s * t * cn[2] + (1 - s) * t * cn[3];
						float pos[3] = { e, rm->y, -n };
						float uv[2] = { rm->u[0] * e + rm->u[1] * n + rm->u[2], rm->v[0] * e + rm->v[1] * n + rm->v[2] };
						float luv[2] = { 0, 0 };
						if (pp->luv)
							project(&l->light, pos, luv);
						float c4[4] = { col[0], col[1], col[2], 0 };
						float d = floor_depth(l, CELL * x + 0.5f * CELL * s, CELL * z + 0.5f * CELL * t);
						c4[3] = clampf((d - FADE_INSET) / rm->fade, 0, 1);
						*slot = (int32_t)geo_point(&pp->g, pos, up, uv, luv, c4);
					}
					q[j][i] = (uint32_t)*slot;
				}
			}
			for (int j = 0; j < 2; j++) {
				for (int i = 0; i < 2; i++) {
					geo_tri(&pp->g, q[j][i], q[j][i + 1], q[j + 1][i + 1]);
					geo_tri(&pp->g, q[j][i], q[j + 1][i + 1], q[j + 1][i]);
				}
			}
		}
	}
	free(at);
	return cells;
}

static void build_room_meshes(struct ctx *c, struct rq_layout *l, const struct pol *pol, struct prop_prim **prims,
                              int *nprims)
{
	const struct skin *s = l->skin;
	struct rough_corner *rc = NULL;
	int32_t *at = NULL;
	static const float up[3] = { 0, 1, 0 }, none[2] = { 0, 0 };
	static const int cx[4] = { 0, 1, 1, 0 }, cz[4] = { 0, 0, 1, 1 };   /* SW, SE, NE, NW */
	for (int k = 0; k < s->nroom_meshes; k++) {
		const struct room_mesh *rm = &s->room_meshes[k];
		int kind = s->nprops + 1 + k;
		int src = -1;
		if (rm->exact) {
			for (uint32_t i = 0; i < pol->nr_meshes && src < 0; i++) {
				const struct pol_mesh *m = pol->meshes[i];
				if (m && m->name && !strcmp(m->name, rm->mesh) && m->nr_vertices && m->nr_triangles)
					src = (int)i;
			}
		} else {
			src = find_copy(pol, rm->mesh, 0, 0);
		}
		if (src < 0) {
			problem(c, false, "props left out", "the game's %s has no mesh %s: the %s skin's %s is left out",
			        strrchr(s->folder, '\\') + 1, rm->mesh, s->name, rm->name);
			continue;
		}
		const struct pol_mesh *m = pol->meshes[src];
		if (rm->how == ROOM_AS_IS) {
			for (uint32_t t = 0; t < m->nr_triangles; t++) {
				const struct pol_triangle *tr = &m->triangles[t];
				const struct pol_material *mat = triangle_material(pol, m, tr);
				struct prop_prim *pp = prim_for(c, l, prims, nprims, kind, 0, m, mat, s->folder, false);
				if (pp->skip)
					continue;
				bool ok = true;
				for (int v = 0; v < 3; v++) {
					ok &= tr->vert_index[v] < m->nr_vertices && (!m->nr_uvs || tr->uv_index[v] < m->nr_uvs) &&
					      (!pp->luv || tr->light_uv_index[v] < m->nr_light_uvs) &&
					      (!pp->col || tr->color_index[v] < m->nr_colors) &&
					      (!pp->alphas || tr->alpha_index[v] < m->nr_alphas);
				}
				if (!ok)
					continue;
				uint32_t pt[3];
				for (int v = 0; v < 3; v++) {
					float uv[2] = { 0, 0 }, luv[2] = { 0, 0 }, col[4] = { 1, 1, 1, 1 };
					if (m->nr_uvs) {
						uv[0] = m->uvs[tr->uv_index[v]][0] * mat->uv_tiling[0];
						uv[1] = m->uvs[tr->uv_index[v]][1] * mat->uv_tiling[1];
					}
					if (pp->luv)
						memcpy(luv, m->light_uvs[tr->light_uv_index[v]], sizeof luv);
					if (pp->col) {
						for (int q = 0; q < 3; q++)
							col[q] = srgb_decode(m->colors[tr->color_index[v]][q]);
					}
					if (pp->alphas)
						col[3] = m->alphas[tr->alpha_index[v]];
					pt[v] = geo_point(&pp->g, m->vertices[tr->vert_index[v]].pos, tr->normals[v], uv, luv, col);
				}
				geo_tri(&pp->g, pt[0], pt[1], pt[2]);
				l->sky = true;
			}
			continue;
		}
		struct prop_prim *pp = prim_for(c, l, prims, nprims, kind, 0, m, triangle_material(pol, m, &m->triangles[0]),
		                                s->folder, rm->how == ROOM_DROP);
		if (pp->skip)
			continue;
		pp->col = pp->alphas = true;
		if (s->rough && !rc) {
			rc = xmalloc(CORNERS * CORNERS * sizeof *rc);
			rough_corners(l, rc);
		}
		if (rm->how == ROOM_DROP) {
			if (rc)
				build_drop_skirt(l, rm, pp, rc);
			continue;
		}
		if (!at)
			at = xmalloc(CORNERS * CORNERS * sizeof *at);
		for (int i = 0; i < CORNERS * CORNERS; i++)
			at[i] = -1;
		float col[4] = { 1, 1, 1, 1 };
		for (int q = 0; q < 3 && m->nr_colors; q++)
			col[q] = srgb_decode(m->colors[0][q]);
		if (rm->fade > 0) {
			l->water_cells = sheet_faded(l, rm, pp, rc, col);
			continue;
		}
		int cells = 0;
		/* within the room's square (a stream reaches its edge) */
		for (int z = l->z0; z <= l->z1; z++) {
			for (int x = l->x0; x <= l->x1; x++) {
				bool under = false;
				for (int dz = -1; dz <= 1; dz++) {
					for (int dx = -1; dx <= 1; dx++)
						under |= is_floor(l, x + dx, z + dz);
				}
				if (!under)
					continue;
				cells++;
				uint32_t q[4];
				for (int v = 0; v < 4; v++) {
					int ci = (x + cx[v]) + CORNERS * (z + cz[v]);
					if (at[ci] < 0) {
						float e = rc ? rc[ci].e[2] : CELL * (x + cx[v]), n = rc ? rc[ci].n[2] : CELL * (z + cz[v]);
						float pos[3] = { e, rm->y, -n };
						float uv[2] = { rm->u[0] * e + rm->u[1] * n + rm->u[2], rm->v[0] * e + rm->v[1] * n + rm->v[2] };
						/* the floor's light under it, where the stock mesh takes the light map (the
						 * Waterside's) */
						float luv[2] = { none[0], none[1] };
						if (pp->luv)
							project(&l->light, pos, luv);
						col[3] = corner_on_floor(l, x + cx[v], z + cz[v]) ? 1.0f : 0.0f;
						at[ci] = (int32_t)geo_point(&pp->g, pos, up, uv, luv, col);
					}
					q[v] = (uint32_t)at[ci];
				}
				geo_tri(&pp->g, q[0], q[1], q[2]);
				geo_tri(&pp->g, q[0], q[2], q[3]);
			}
		}
		l->water_cells = cells;
	}
	free(rc);
	free(at);
	for (int i = 0; i < *nprims; i++)
		(*prims)[i].mat = NULL;
}

static void prims_free(struct prop_prim *prims, int n)
{
	for (int i = 0; i < n; i++) {
		free(prims[i].mesh_name);
		free(prims[i].mat_name);
		geo_free(&prims[i].g);
	}
	free(prims);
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

static size_t geo_view(struct bin *b, cJSON *views, const float *data, int n, int ncomp, int *view)
{
	size_t bytes = (size_t)n * ncomp * sizeof(float);
	*view = add_view(views, bin_add(b, data, bytes), bytes, 34962);
	return bytes;
}

/* The accessors of a mesh's points: position, normal, UV, light UV (when luv), colour (when col);
 * -1 for those it lacks. */
static void geo_accessors(struct bin *b, cJSON *views, cJSON *accs, const struct geo *g, bool luv, bool col, int a[6])
{
	int v, ct;
	geo_view(b, views, g->pos, g->n, 3, &v);
	a[0] = add_accessor(accs, v, 5126, g->n, "VEC3", g->pos, 3, true);
	geo_view(b, views, g->nrm, g->n, 3, &v);
	a[1] = add_accessor(accs, v, 5126, g->n, "VEC3", NULL, 3, false);
	geo_view(b, views, g->uv0, g->n, 2, &v);
	a[2] = add_accessor(accs, v, 5126, g->n, "VEC2", NULL, 2, false);
	a[3] = a[4] = -1;
	if (luv) {
		geo_view(b, views, g->uv1, g->n, 2, &v);
		a[3] = add_accessor(accs, v, 5126, g->n, "VEC2", NULL, 2, false);
	}
	if (col) {
		geo_view(b, views, g->col, g->n, 4, &v);
		a[4] = add_accessor(accs, v, 5126, g->n, "VEC4", NULL, 4, false);
	}
	size_t at = add_indices(b, g->idx, g->ni, g->n, &ct);
	a[5] = add_accessor(accs, add_view(views, at, b->n - at, 34963), ct, g->ni, "SCALAR", NULL, 1, false);
}

static cJSON *add_primitive(cJSON *mesh, const int a[6], int material)
{
	cJSON *prims = cJSON_AddArrayToObject(mesh, "primitives");
	cJSON *pr = cJSON_CreateObject();
	cJSON *attrs = cJSON_AddObjectToObject(pr, "attributes");
	cJSON_AddNumberToObject(attrs, "POSITION", a[0]);
	if (a[1] >= 0)
		cJSON_AddNumberToObject(attrs, "NORMAL", a[1]);
	if (a[2] >= 0)
		cJSON_AddNumberToObject(attrs, "TEXCOORD_0", a[2]);
	if (a[3] >= 0)
		cJSON_AddNumberToObject(attrs, "TEXCOORD_1", a[3]);
	if (a[4] >= 0)
		cJSON_AddNumberToObject(attrs, "COLOR_0", a[4]);
	cJSON_AddNumberToObject(pr, "indices", a[5]);
	cJSON_AddNumberToObject(pr, "material", material);
	cJSON_AddItemToArray(prims, pr);
	return pr;
}

static void add_image_entry(cJSON *images, const char *name, int view)
{
	cJSON *im = cJSON_CreateObject();
	cJSON_AddStringToObject(im, "name", name);
	cJSON_AddNumberToObject(im, "bufferView", view);
	cJSON_AddStringToObject(im, "mimeType", "image/png");
	cJSON_AddItemToArray(images, im);
}

/* The room as a .glb: the drawn mesh "base" with the skin's material, the walk mesh "collision",
 * as Rance Browser's export writes a game room, then the props' meshes (pp, npp: their triangles,
 * none left out), each with the game's mesh name, flags and material, drawn after the base in the
 * list's order. */
static void write_glb(struct rq_layout *l, const struct geo *g, const float *wpos, int nwp, const uint32_t *widx, int nwi,
                      const struct prop_prim *pp, int npp)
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
	int (*a_prop)[6] = xmalloc((size_t)(npp ? npp : 1) * sizeof *a_prop);
	for (int i = 0; i < npp; i++)
		geo_accessors(&b, views, accs, &pp[i].g, pp[i].luv, pp[i].col || pp[i].alphas, a_prop[i]);
	int v_atlas = add_view(views, bin_add(&b, PLACEHOLDER_PNG, sizeof PLACEHOLDER_PNG), sizeof PLACEHOLDER_PNG, 0);
	int v_light = add_view(views, bin_add(&b, PLACEHOLDER_PNG, sizeof PLACEHOLDER_PNG), sizeof PLACEHOLDER_PNG, 0);
	/* the props' pictures, a placeholder each: a maker draws it */
	int *v_props = xmalloc((size_t)(l->nimages ? l->nimages : 1) * sizeof *v_props);
	for (int i = 0; i < l->nimages; i++)
		v_props[i] = add_view(views, bin_add(&b, PLACEHOLDER_PNG, sizeof PLACEHOLDER_PNG), sizeof PLACEHOLDER_PNG, 0);

	cJSON *buffers = cJSON_AddArrayToObject(root, "buffers");
	cJSON *buf = cJSON_CreateObject();
	size_t bin_len = (b.n + 3) & ~(size_t)3;
	cJSON_AddNumberToObject(buf, "byteLength", (double)bin_len);
	cJSON_AddItemToArray(buffers, buf);

	cJSON_AddNumberToObject(root, "scene", 0);
	cJSON *scenes = cJSON_AddArrayToObject(root, "scenes");
	cJSON *scene = cJSON_CreateObject();
	cJSON *snodes = cJSON_AddArrayToObject(scene, "nodes");
	for (int i = 0; i < 2 + npp; i++)
		cJSON_AddItemToArray(snodes, cJSON_CreateNumber(i));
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
	for (int i = 0; i < npp; i++) {
		const struct prop_prim *p = &pp[i];
		cJSON *np = cJSON_CreateObject();
		char nm[64], words[256];
		snprintf(nm, sizeof nm, "%s.%d", kind_name(l, p->kind), i + 1);
		cJSON_AddStringToObject(np, "name", nm);
		cJSON_AddNumberToObject(np, "mesh", 2 + i);
		ex = cJSON_AddObjectToObject(np, "extras");
		cJSON_AddStringToObject(ex, "rq_name", p->mesh_name);
		cJSON_AddNumberToObject(ex, "rq_order", 1 + i);
		flag_words(words, sizeof words, (p->mesh_flags & ~(uint32_t)MESH_HAS_LIGHT_UV) | MESH_NO_EDGE |
		           (p->luv ? MESH_HAS_LIGHT_UV : 0), true);
		cJSON_AddStringToObject(ex, "rq_flags", words);
		if (p->uv_scroll[0] || p->uv_scroll[1])
			cJSON_AddItemToObject(ex, "rq_uv_scroll", cJSON_CreateFloatArray(p->uv_scroll, 2));
		if (p->mesh_flags & MESH_HAS_SPECULAR_COLOR)
			cJSON_AddItemToObject(ex, "rq_specular_color", cJSON_CreateFloatArray(p->specular_color, 3));
		if (p->mesh_flags & MESH_HAS_SPECULAR_POWER)
			cJSON_AddNumberToObject(ex, "rq_specular_power", p->specular_power);
		cJSON_AddItemToArray(nodes, np);
	}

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
	/* the props' materials, one for the prims alike (the game's material, its pictures, its alpha) */
	int *mat_of = xmalloc((size_t)(npp ? npp : 1) * sizeof *mat_of);
	int nmats = 1;
	for (int i = 0; i < npp; i++) {
		mat_of[i] = -1;
		for (int k = 0; k < i && mat_of[i] < 0; k++) {
			if (!strcmp(pp[k].mat_name, pp[i].mat_name) && pp[k].mat_flags == pp[i].mat_flags &&
			    pp[k].image == pp[i].image && pp[k].light_image == pp[i].light_image && prim_mode(&pp[k]) == prim_mode(&pp[i]))
				mat_of[i] = mat_of[k];
		}
		if (mat_of[i] < 0)
			mat_of[i] = nmats++;
	}
	for (int i = 0; i < npp; i++) {
		cJSON *mp = cJSON_CreateObject();
		cJSON_AddStringToObject(mp, "name", pp[i].mesh_name);
		add_primitive(mp, a_prop[i], mat_of[i]);
		cJSON_AddItemToArray(meshes, mp);
	}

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
	for (int i = 0, made = 1; i < npp; i++) {
		if (mat_of[i] != made)
			continue;
		made++;
		const struct prop_prim *p = &pp[i];
		int mode = prim_mode(p);
		cJSON *pm = cJSON_CreateObject();
		cJSON_AddStringToObject(pm, "name", p->mat_name);
		cJSON *ppbr = cJSON_AddObjectToObject(pm, "pbrMetallicRoughness");
		cJSON *pt = cJSON_AddObjectToObject(ppbr, "baseColorTexture");
		cJSON_AddNumberToObject(pt, "index", 1 + p->image);   /* texture 0 is the atlas */
		cJSON_AddNumberToObject(ppbr, "metallicFactor", 0);
		cJSON_AddNumberToObject(ppbr, "roughnessFactor", 1);
		if (mode == PRIM_BLEND) {
			cJSON_AddStringToObject(pm, "alphaMode", "BLEND");
		} else if (mode == PRIM_MASK) {
			cJSON_AddStringToObject(pm, "alphaMode", "MASK");
			cJSON_AddNumberToObject(pm, "alphaCutoff", 0.75);
		} else if (mode == PRIM_MASK_MAP) {
			/* the alpha map's red in the picture's alpha, cut at the game's 0.1 */
			cJSON_AddStringToObject(pm, "alphaMode", "MASK");
			cJSON_AddNumberToObject(pm, "alphaCutoff", 0.1);
		}
		cJSON *pext = cJSON_AddObjectToObject(pm, "extensions");
		cJSON_AddObjectToObject(pext, "KHR_materials_unlit");
		ex = cJSON_AddObjectToObject(pm, "extras");
		cJSON_AddStringToObject(ex, "rq_material", p->mat_name);
		char words[64];
		flag_words(words, sizeof words, p->mat_flags, false);
		if (words[0])
			cJSON_AddStringToObject(ex, "rq_flags", words);
		if (p->light_image == LIGHT_OWN) {
			cJSON_AddStringToObject(ex, "rq_light_map", LIGHT_IMAGE);
		} else if (p->light_image >= 0) {
			char *u = image_name(l, p->light_image);
			cJSON_AddStringToObject(ex, "rq_light_map", u);
			free(u);
		}
		cJSON_AddItemToArray(mats, pm);
	}

	cJSON *texs = cJSON_AddArrayToObject(root, "textures");
	for (int i = 0; i < 1 + l->nimages; i++) {
		cJSON *tex = cJSON_CreateObject();
		cJSON_AddNumberToObject(tex, "source", i ? 1 + i : 0);   /* image 1 is the light map */
		cJSON_AddNumberToObject(tex, "sampler", 0);
		cJSON_AddItemToArray(texs, tex);
	}
	cJSON *samplers = cJSON_AddArrayToObject(root, "samplers");
	cJSON *smp = cJSON_CreateObject();
	cJSON_AddNumberToObject(smp, "magFilter", 9729);
	cJSON_AddNumberToObject(smp, "minFilter", 9987);
	cJSON_AddNumberToObject(smp, "wrapS", 10497);
	cJSON_AddNumberToObject(smp, "wrapT", 10497);
	cJSON_AddItemToArray(samplers, smp);
	cJSON *images = cJSON_AddArrayToObject(root, "images");
	add_image_entry(images, ATLAS_IMAGE, v_atlas);
	add_image_entry(images, LIGHT_IMAGE, v_light);
	for (int i = 0; i < l->nimages; i++) {
		char *u = image_name(l, i);
		add_image_entry(images, u, v_props[i]);
		free(u);
	}
	free(a_prop);
	free(v_props);
	free(mat_of);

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

/* A torch's pool: the floor's darkness taken down by this share at its middle, less and less out to
 * this many metres (measured on mapE_news01's light map: at a wall's foot 142 of luminance from the
 * walls alone, 173 by a torch, 165 a metre off, 156 at 2 m, 148 at 3 m, 142 at 4 m). */
#define TORCH_LIFT 0.34f
#define TORCH_REACH 4.0f

/* A floor cell's light_arg dark: what darkens it, its sides by FACES' order (bits 0 to 3) and the
 * cells across its corners, north-east, north-west, south-east, south-west (bits 4 to 7). */
#define DARK_SIDE(f) (1 << face_index(f))
#define DARK_NE 16
#define DARK_NW 32
#define DARK_SE 64
#define DARK_SW 128

struct light_arg {
	struct light_map lm;
	uint8_t floor[GRID * GRID];
	uint8_t dark[GRID * GRID];
	uint8_t wall[3], open[3];
	float corner;
	bool top_map;            /* the top lit by the map: top over the solid cells, wall at the floor's edge, the
	                          * dark spots toward shadow */
	uint8_t top[3], shadow[3];
	/* a rough skin's floor: lit from its walls' feet themselves (the corners' feet, m east and m north,
	 * CORNERS by CORNERS), as dark as the walls' foot there (foot) and less and less out to the open */
	bool rough;
	uint8_t foot[3];
	float foot_core, foot_reach;
	/* the solid cells that drop away (a skin with drops), whose cliff's edge darkens the floor by
	 * drop_dark of a wall's foot */
	uint8_t drop[GRID * GRID];
	float drop_dark;
	float *feet;             /* after the shades, in the same block */
	int ntorches, nshades;
	struct shade *shades;    /* after the torches, in the same block */
	struct torch torches[];
};

/* A dark spot under a thing standing on the floor: the floor's light taken down by this share at its
 * middle, less and less out to its reach. */
#define SHADE_DARK 0.35f
/* A top lit by the map: the light of a solid cell's pixel from the floor's at a wall's foot, at the
 * floor's edge, to the top's this far into the solid (m, past the walls' slopes). */
#define TOP_RIM_M 1.8f

static float smooth(float t)
{
	t = t < 0 ? 0 : t > 1 ? 1 : t;
	return t * t * (3 - 2 * t);
}

static bool arg_floor(const struct light_arg *a, int x, int z)
{
	return x >= 0 && x < GRID && z >= 0 && z < GRID && a->floor[x + GRID * z];
}

/* A rough skin's floor cell x, z: its corners' feet, south-west, south-east, north-east, north-west. */
static void foot_quad(const struct light_arg *a, int x, int z, float q[4][2])
{
	static const int dx[4] = { 0, 1, 1, 0 }, dz[4] = { 0, 0, 1, 1 };
	for (int k = 0; k < 4; k++) {
		const float *f = &a->feet[((x + dx[k]) + CORNERS * (z + dz[k])) * 2];
		q[k][0] = f[0];
		q[k][1] = f[1];
	}
}

/* How dark a rough skin's floor is d m from a wall's foot: as the foot out to the core, then less and
 * less (by reach m to a share of 1/e), nothing past 4.5 m. */
static float foot_shade(const struct light_arg *a, float d)
{
	if (d <= a->foot_core)
		return 1;
	if (d >= 4.5f)
		return 0;
	return expf(-(d - a->foot_core) / a->foot_reach) * (1 - smooth((d - 3.0f) / 1.5f));
}

/* Off a rough skin's floor, this near a wall's foot the light map is the foot's: the floor's edge takes
 * its light from the pixels round it (a quarter metre each at most), so the rock's light must not
 * reach in there. */
#define FOOT_EDGE_M 0.6f

/* A rough skin's floor at e, n in cell cx, cz: its darkness from the walls' feet of the floor cells
 * round it, the nearest by its distance, the nearest of another wall's way (a corner, a corridor) by
 * the skin's share; off the floor but within FOOT_EDGE_M of a foot as dark as the foot; false further
 * (in the rock, under a wall's top). */
/* A wall's foot as a segment of the floor's outline: its start (m east, m north), its run, one over its
 * length squared, its way (a unit run). */
struct foot_seg {
	float pe, pn, se, sn, inv_ll, we, wn;
	float w;                 /* how dark it makes the floor: 1 a wall's foot, less a drop's edge */
};

/* A rough skin's floor for the light map, made once a picture: each floor cell's quad on the feet and
 * its sides toward a solid cell (first[i] to first[i + 1] in segs), and the cells on or beside the
 * floor, whose pixels are the only ones that can be on the floor or near a foot. */
struct foot_map {
	float (*quad)[4][2];
	int *first;
	struct foot_seg *segs;
	uint8_t *near;
};

static void foot_map_make(const struct light_arg *a, struct foot_map *fm)
{
	fm->quad = xcalloc(GRID * GRID, sizeof *fm->quad);
	fm->first = xcalloc(GRID * GRID + 1, sizeof *fm->first);
	fm->segs = xmalloc(GRID * GRID * 4 * sizeof *fm->segs);
	fm->near = xcalloc(GRID * GRID, 1);
	/* its sides toward a solid cell: north (NW to NE), east (SE to NE), south (SW to SE), west (SW to
	 * NW) */
	static const int side[4][2] = { { 3, 2 }, { 1, 2 }, { 0, 1 }, { 0, 3 } };
	static const int ox[4] = { 0, 1, 0, -1 }, oz[4] = { 1, 0, -1, 0 };
	int m = 0;
	for (int i = 0; i < GRID * GRID; i++) {
		int x = i % GRID, z = i / GRID;
		fm->first[i] = m;
		for (int dz = -1; dz <= 1; dz++) {
			for (int dx = -1; dx <= 1; dx++)
				fm->near[i] |= arg_floor(a, x + dx, z + dz);
		}
		if (!a->floor[i])
			continue;
		foot_quad(a, x, z, fm->quad[i]);
		for (int k = 0; k < 4; k++) {
			if (arg_floor(a, x + ox[k], z + oz[k]))
				continue;
			const float *p = fm->quad[i][side[k][0]], *r = fm->quad[i][side[k][1]];
			struct foot_seg *s = &fm->segs[m++];
			int ni = (x + ox[k]) + GRID * (z + oz[k]);
			bool off = x + ox[k] < 0 || x + ox[k] >= GRID || z + oz[k] < 0 || z + oz[k] >= GRID;
			s->w = (off ? a->drop_dark > 0 : a->drop[ni]) ? a->drop_dark : 1;
			s->pe = p[0];
			s->pn = p[1];
			s->se = r[0] - p[0];
			s->sn = r[1] - p[1];
			float ll = s->se * s->se + s->sn * s->sn, len = sqrtf(ll);
			s->inv_ll = ll > 0 ? 1 / ll : 0;
			s->we = len > 0 ? s->se / len : 0;
			s->wn = len > 0 ? s->sn / len : 0;
		}
	}
	fm->first[GRID * GRID] = m;
}

static void foot_map_free(struct foot_map *fm)
{
	free(fm->quad);
	free(fm->first);
	free(fm->segs);
	free(fm->near);
}

static bool in_quad(const float q[4][2], float e, float n)
{
	bool in = false;
	for (int i = 0, j = 3; i < 4; j = i++) {
		if ((q[i][1] > n) != (q[j][1] > n) &&
		    e < (q[j][0] - q[i][0]) * (n - q[i][1]) / (q[j][1] - q[i][1]) + q[i][0])
			in = !in;
	}
	return in;
}

static bool foot_dark(const struct light_arg *a, const struct foot_map *fm, float e, float n, int cx, int cz,
                      float *dark)
{
	bool in = a->floor[cx + GRID * cz] && in_quad(fm->quad[cx + GRID * cz], e, n);
	for (int dz = -1; dz <= 1 && !in; dz++) {
		for (int dx = -1; dx <= 1 && !in; dx++) {
			if ((dx || dz) && arg_floor(a, cx + dx, cz + dz))
				in = in_quad(fm->quad[(cx + dx) + GRID * (cz + dz)], e, n);
		}
	}
	float d1 = 1e30f, d2 = 1e30f;
	const struct foot_seg *s1 = NULL;
	/* the nearest foot, then the nearest of another way */
	float dist[36];
	const struct foot_seg *seg[36];
	int m = 0;
	for (int dz = -1; dz <= 1; dz++) {
		int z = cz + dz;
		if (z < 0 || z >= GRID)
			continue;
		for (int dx = -1; dx <= 1; dx++) {
			int x = cx + dx;
			if (x < 0 || x >= GRID)
				continue;
			int i = x + GRID * z;
			for (int k = fm->first[i]; k < fm->first[i + 1] && m < 36; k++) {
				const struct foot_seg *s = &fm->segs[k];
				float t = ((e - s->pe) * s->se + (n - s->pn) * s->sn) * s->inv_ll;
				t = t < 0 ? 0 : t > 1 ? 1 : t;
				float ve = e - s->pe - t * s->se, vn = n - s->pn - t * s->sn;
				float d = ve * ve + vn * vn;
				dist[m] = d;
				seg[m++] = s;
				if (d < d1) {
					d1 = d;
					s1 = s;
				}
			}
		}
	}
	if (!in) {
		/* off the floor: under a wall's foot (a pixel the floor's edge filters from) as the foot, past a
		 * drop's edge as dark as the edge makes the floor */
		*dark = s1 ? s1->w : 1;
		return s1 && d1 < FOOT_EDGE_M * FOOT_EDGE_M;
	}
	const struct foot_seg *s2 = NULL;
	for (int i = 0; s1 && i < m; i++) {
		if (dist[i] < d2 && fabsf(seg[i]->we * s1->we + seg[i]->wn * s1->wn) < 0.7f) {
			d2 = dist[i];
			s2 = seg[i];
		}
	}
	float o1 = s1 ? s1->w * foot_shade(a, sqrtf(d1)) : 0, o2 = s2 ? s2->w * foot_shade(a, sqrtf(d2)) : 0;
	*dark = o1 + a->corner * o2 * (1 - o1);
	return true;
}

/* The floor's light: each wall within 4 m darkens it, the nearest by its distance (smoothly from
 * the light at a wall's foot to the open floor's 4 m out), a second (a corner, a corridor) by its
 * share; a wall is a solid cell beside the floor's cell, or one across its corner. Each torch's
 * pool then takes some of that darkness away round it. */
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
	/* each floor pixel's darkness (0 lit, 1 a wall's foot), -1 off the floor; on a top lit by the map,
	 * each solid pixel's way from the floor's edge (0) to the top's light (1), -1 elsewhere */
	float *darkness = xmalloc((size_t)P * P * sizeof *darkness);
	float *toward = a->top_map ? xmalloc((size_t)P * P * sizeof *toward) : NULL;
	float step = a->lm.side / (float)P;
	/* a rough skin's floor as drawn, its feet and the cells on or beside it */
	struct foot_map fm = { 0 };
	if (a->rough)
		foot_map_make(a, &fm);
	const uint8_t *near = fm.near;
	for (int py = 0; py < P; py++) {
		float north = a->lm.n1 - (py + 0.5f) * step;
		int cz = (int)floorf(north / CELL);
		float fz = north - CELL * cz;
		for (int pxx = 0; pxx < P; pxx++) {
			uint8_t *q = &px[((size_t)py * P + pxx) * 4];
			q[3] = 255;
			darkness[(size_t)py * P + pxx] = -1;
			if (toward)
				toward[(size_t)py * P + pxx] = -1;
			if (pxx < LIGHT_BORDER || py < LIGHT_BORDER || pxx >= P - LIGHT_BORDER || py >= P - LIGHT_BORDER) {
				q[0] = q[1] = q[2] = 255;
				continue;
			}
			float east = a->lm.x0 + (pxx + 0.5f) * step;
			int cx = (int)floorf(east / CELL);
			if (near && cx >= 0 && cx < GRID && cz >= 0 && cz < GRID && near[cx + GRID * cz]) {
				/* the floor as drawn, on the walls' feet (into a solid cell where a foot goes into the
				 * rock); a floor cell's pixel under a wall as dark as the foot */
				float dk;
				if (foot_dark(a, &fm, east, north, cx, cz, &dk)) {
					darkness[(size_t)py * P + pxx] = dk;
					continue;
				}
				if (arg_floor(a, cx, cz)) {
					darkness[(size_t)py * P + pxx] = 1;
					continue;
				}
			}
			if (!arg_floor(a, cx, cz)) {
				memcpy(q, a->wall, 3);
				if (toward) {
					/* the nearest floor cell round it, beside it or across a corner */
					float fx = east - CELL * cx, d = 1e9f;
					if (arg_floor(a, cx - 1, cz))
						d = fminf(d, fx);
					if (arg_floor(a, cx + 1, cz))
						d = fminf(d, CELL - fx);
					if (arg_floor(a, cx, cz - 1))
						d = fminf(d, fz);
					if (arg_floor(a, cx, cz + 1))
						d = fminf(d, CELL - fz);
					if (arg_floor(a, cx - 1, cz - 1))
						d = fminf(d, hypotf(fx, fz));
					if (arg_floor(a, cx + 1, cz - 1))
						d = fminf(d, hypotf(CELL - fx, fz));
					if (arg_floor(a, cx - 1, cz + 1))
						d = fminf(d, hypotf(fx, CELL - fz));
					if (arg_floor(a, cx + 1, cz + 1))
						d = fminf(d, hypotf(CELL - fx, CELL - fz));
					toward[(size_t)py * P + pxx] = smooth(d / TOP_RIM_M);
				}
				continue;
			}
			float fx = east - CELL * cx;
			uint8_t dk = a->dark[cx + GRID * cz];
			bool W = !(dk & DARK_SIDE('W')), E = !(dk & DARK_SIDE('E'));
			bool S = !(dk & DARK_SIDE('S')), Nn = !(dk & DARK_SIDE('N'));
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
			if (W && S && dk & DARK_SW)
				d[n++] = sqrtf(fx * fx + fz * fz);
			if (E && S && dk & DARK_SE)
				d[n++] = sqrtf((CELL - fx) * (CELL - fx) + fz * fz);
			if (W && Nn && dk & DARK_NW)
				d[n++] = sqrtf(fx * fx + (CELL - fz) * (CELL - fz));
			if (E && Nn && dk & DARK_NE)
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
			darkness[(size_t)py * P + pxx] = dark > 1 ? 1 : dark;
		}
	}
	/* the torches' pools, each over the pixels within its reach */
	int reach = (int)ceilf(TORCH_REACH / step) + 1;
	for (int t = 0; t < a->ntorches; t++) {
		float tx = (a->torches[t].e - a->lm.x0) / step - 0.5f, ty = (a->lm.n1 - a->torches[t].n) / step - 0.5f;
		int x0 = (int)tx - reach, x1 = (int)tx + reach, y0 = (int)ty - reach, y1 = (int)ty + reach;
		for (int py = y0 < 0 ? 0 : y0; py <= y1 && py < P; py++) {
			for (int pxx = x0 < 0 ? 0 : x0; pxx <= x1 && pxx < P; pxx++) {
				float *d = &darkness[(size_t)py * P + pxx];
				if (*d <= 0)
					continue;
				float dist = hypotf(pxx - tx, py - ty) * step;
				if (dist < TORCH_REACH)
					*d *= 1 - TORCH_LIFT * (1 - smooth(dist / TORCH_REACH));
			}
		}
	}
	/* the dark spots under the things standing on the floor, each over the pixels within its reach */
	float *dim = NULL;
	if (a->nshades) {
		dim = xmalloc((size_t)P * P * sizeof *dim);
		for (size_t i = 0; i < (size_t)P * P; i++)
			dim[i] = 1;
	}
	for (int t = 0; t < a->nshades; t++) {
		const struct shade *sh = &a->shades[t];
		float tx = (sh->e - a->lm.x0) / step - 0.5f, ty = (a->lm.n1 - sh->n) / step - 0.5f;
		int r = (int)ceilf(sh->r / step) + 1;
		int x0 = (int)tx - r, x1 = (int)tx + r, y0 = (int)ty - r, y1 = (int)ty + r;
		float dk = sh->d > 0 ? sh->d : SHADE_DARK;
		/* its reach and core in pixels, squared: a pixel past the reach is left at a multiply's cost
		 * and one in the core, as dark as its middle, needs no root (a forest's trees reach up to 19 m,
		 * some 23,000 pixels each, a third of them so) */
		float rp = sh->r / step, cp = sh->core / step;
		float reach2 = rp * rp, core2 = sh->core > 0 ? cp * cp : -1;
		for (int py = y0 < 0 ? 0 : y0; py <= y1 && py < P; py++) {
			float dy = py - ty;
			if (dy * dy >= reach2)
				continue;
			for (int pxx = x0 < 0 ? 0 : x0; pxx <= x1 && pxx < P; pxx++) {
				float dx = pxx - tx, q2 = dx * dx + dy * dy;
				if (q2 >= reach2)
					continue;
				float *m = &dim[(size_t)py * P + pxx];
				if (q2 < core2) {
					*m *= 1 - dk;
					continue;
				}
				float dist = sqrtf(q2) * step;
				if (dist < sh->r) {
					/* dark at its middle (out to its core), less and less out to its reach */
					float t = sh->core > 0 ? (dist - sh->core) / (sh->r - sh->core) : dist / sh->r;
					*m *= 1 - dk * (1 - smooth(t));
				}
			}
		}
	}
	for (size_t i = 0; i < (size_t)P * P; i++) {
		uint8_t *q = &px[i * 4];
		float f = dim ? dim[i] : 1;
		if (toward) {
			/* a top lit by the map: the floor's light or the top's, toward the shadow's colour under
			 * what stands there */
			if (darkness[i] < 0 && toward[i] < 0)
				continue;
			for (int k = 0; k < 3; k++) {
				const uint8_t *fl = a->rough ? a->foot : a->wall;
				float base = darkness[i] < 0 ? a->wall[k] + (a->top[k] - a->wall[k]) * toward[i]
				                             : fl[k] + (a->open[k] - fl[k]) * (1 - darkness[i]);
				q[k] = (uint8_t)lroundf(a->shadow[k] + (base - a->shadow[k]) * f);
			}
			continue;
		}
		if (darkness[i] < 0)
			continue;
		float lit = 1 - darkness[i];
		const uint8_t *fl = a->rough ? a->foot : a->wall;
		for (int k = 0; k < 3; k++)
			q[k] = (uint8_t)lroundf((fl[k] + (a->open[k] - fl[k]) * lit) * f);
	}
	free(dim);
	free(darkness);
	free(toward);
	foot_map_free(&fm);
	return cg;
}

struct picture_arg {
	const struct rq_layout_game *game;
	struct mod_src *src;     /* a skin file's model whose picture it is (NULL: the game's) */
	char folder[128];
	char alpha[64];          /* an alpha map whose red goes into the picture's alpha ("": none) */
	char name[];             /* in the archive's Shift-JIS */
};

/* One of the game's pictures; with an alpha map, its alpha times the map's red (the map's size taken
 * to the picture's), as the game blends or cuts the material by the map. */
static struct cg *make_picture(void *arg)
{
	const struct picture_arg *a = arg;
	if (!a->src && (!a->game || !a->game->picture))
		return NULL;
	struct cg *cg = a->src ? rq_glb_picture(a->src->glb, a->name) : a->game->picture(a->game->ctx, a->folder, a->name);
	if (!cg || !cg->pixels || !a->alpha[0])
		return cg;
	struct cg *am = a->src ? rq_glb_picture(a->src->glb, a->alpha) : a->game->picture(a->game->ctx, a->folder, a->alpha);
	if (am && am->pixels && am->metrics.w > 0 && am->metrics.h > 0) {
		int w = cg->metrics.w, h = cg->metrics.h, aw = am->metrics.w, ah = am->metrics.h;
		bool own = cg->metrics.has_alpha;
		for (int y = 0; y < h; y++) {
			/* four bytes a point, whatever the file's own pitch says (a QNT's is its 24 bits) */
			uint8_t *row = (uint8_t *)cg->pixels + (size_t)y * w * 4;
			const uint8_t *arow = (const uint8_t *)am->pixels + (size_t)((int64_t)y * ah / h) * aw * 4;
			for (int x = 0; x < w; x++) {
				uint8_t *q = &row[(size_t)x * 4];
				int red = arow[(size_t)((int64_t)x * aw / w) * 4];
				q[3] = (uint8_t)(((own ? q[3] : 255) * red + 127) / 255);
			}
		}
		cg->metrics.has_alpha = true;
	}
	if (am)
		cg_free(am);
	return cg;
}

static void picture_arg_free(void *arg)
{
	struct picture_arg *pa = arg;
	src_drop(pa->src);
	free(pa);
}

static bool attach_picture(const struct rq_layout *l, struct rq_glb *glb, const char *image, const char *folder,
                           const char *name, const char *alpha)
{
	struct picture_arg *pa = xcalloc(1, sizeof *pa + strlen(name) + 1);
	pa->game = l->game;
	pa->src = src_keep(folder_src(l->own, folder));
	snprintf(pa->folder, sizeof pa->folder, "%s", folder);
	snprintf(pa->alpha, sizeof pa->alpha, "%s", alpha ? alpha : "");
	strcpy(pa->name, name);
	if (!rq_glb_image_maker(glb, image, make_picture, pa, picture_arg_free)) {
		picture_arg_free(pa);
		return false;
	}
	return true;
}

/* The skin file's own picture, decoded at each load from the bytes the room keeps. */
static struct cg *make_own_picture(void *arg)
{
	const struct mod_src *m = arg;
	char why[200] = "";
	struct cg *cg = rq_pixels_png(m->bytes, m->size, RQ_PIXELS_TEXTURE_SIDE, why, sizeof why);
	if (!cg)
		WARNING("%s: does not decode%s%s: the room is drawn without it", m->path, why[0] ? ": " : "", why);
	return cg;
}

static void own_picture_free(void *arg)
{
	src_drop(arg);
}

bool rq_layout_attach(const struct rq_layout *l, struct rq_glb *glb)
{
	if (!l || !glb)
		return false;
	if (l->skin->own_picture && l->own && l->own->picture_src) {
		struct mod_src *m = src_keep(l->own->picture_src);
		if (!rq_glb_image_maker(glb, ATLAS_IMAGE, make_own_picture, m, own_picture_free)) {
			src_drop(m);
			return false;
		}
	} else if (!attach_picture(l, glb, ATLAS_IMAGE, l->skin->folder, l->skin->picture, NULL)) {
		return false;
	}
	for (int i = 0; i < l->nimages; i++) {
		char *u = image_name(l, i);
		bool ok = attach_picture(l, glb, u, l->image_folders[i], l->images[i], l->image_alphas[i]);
		free(u);
		if (!ok)
			return false;
	}
	bool rough = l->skin->rough != NULL;
	struct light_arg *la = xcalloc(1, sizeof *la + (size_t)l->ntorches * sizeof la->torches[0] +
	                                  (size_t)l->nshades * sizeof(struct shade) +
	                                  (rough ? (size_t)CORNERS * CORNERS * 2 * sizeof(float) : 0));
	la->lm = l->light;
	la->nshades = l->nshades;
	la->shades = (struct shade *)(la->torches + l->ntorches);
	if (l->nshades)
		memcpy(la->shades, l->shades, (size_t)l->nshades * sizeof *l->shades);
	if (rough) {
		/* the walls' feet as build_rough drew them (a hash of each corner's place: the same again) */
		la->rough = true;
		la->feet = (float *)(la->shades + l->nshades);
		struct rough_corner *rc = xmalloc(CORNERS * CORNERS * sizeof *rc);
		rough_corners(l, rc);
		for (int i = 0; i < CORNERS * CORNERS; i++) {
			la->feet[i * 2] = rc[i].e[0];
			la->feet[i * 2 + 1] = rc[i].n[0];
		}
		free(rc);
		memcpy(la->foot, l->skin->light_foot, 3);
		memcpy(la->drop, l->drop, sizeof la->drop);
		la->drop_dark = l->skin->drop ? l->skin->drop_dark : 0;
		la->foot_core = l->skin->foot_core;
		la->foot_reach = l->skin->foot_reach > 0 ? l->skin->foot_reach : 1.3f;
	}
	for (int i = 0; i < GRID * GRID; i++)
		la->floor[i] = l->cells[i] != SOLID;
	/* what darkens each floor cell's light: a solid cell beside it, or a higher floor its walk mesh
	 * does not cross to (a ledge's foot); a cell across a corner so, unless the floor goes round it */
	for (int z = 0; z < GRID; z++) {
		for (int x = 0; x < GRID; x++) {
			int i = cell_at(x, z);
			if (!is_floor(l, x, z))
				continue;
			float me = cell_high(l, i);
			uint8_t d = 0;
			for (int k = 0; k < 4; k++) {
				char f = FACES[k];
				int nx = x + (f == 'E') - (f == 'W'), nz = z + (f == 'N') - (f == 'S');
				if (!is_floor(l, nx, nz) ||
				    (!(l->open[i] & (1 << k)) && cell_high(l, cell_at(nx, nz)) > me + 1e-3f))
					d |= (uint8_t)(1 << k);
			}
			static const int ddx[4] = { 1, -1, 1, -1 }, ddz[4] = { 1, 1, -1, -1 };   /* NE, NW, SE, SW */
			for (int k = 0; k < 4; k++) {
				int nx = x + ddx[k], nz = z + ddz[k];
				bool dark = !is_floor(l, nx, nz);
				if (!dark) {
					/* the diagonal's sides toward this cell's two neighbours between them */
					int nd = cell_at(nx, nz);
					uint8_t toward = (uint8_t)((ddz[k] > 0 ? OPEN_S : OPEN_N) | (ddx[k] > 0 ? OPEN_W : OPEN_E));
					dark = cell_high(l, nd) > me + 1e-3f && !(l->open[nd] & toward);
				}
				if (dark)
					d |= (uint8_t)(16 << k);
			}
			la->dark[i] = d;
		}
	}
	memcpy(la->wall, l->skin->light_wall, 3);
	memcpy(la->open, l->skin->light_open, 3);
	la->corner = l->skin->corner;
	la->top_map = l->skin->top_map;
	memcpy(la->top, l->skin->top_light, 3);
	memcpy(la->shadow, l->skin->shadow, 3);
	la->ntorches = l->ntorches;
	if (l->ntorches)
		memcpy(la->torches, l->torches, (size_t)l->ntorches * sizeof la->torches[0]);
	if (!rq_glb_image_maker(glb, LIGHT_IMAGE, make_light, la, free)) {
		free(la);
		return false;
	}
	return true;
}

/* ---- building ---- */

/* Orders the props' meshes as the file draws them: the opaque ones first, then the blended (as the
 * game's rooms list theirs), each in the skin's order of its kinds and their parts. */
static int prim_cmp(const void *pa, const void *pb)
{
	const struct prop_prim *a = pa, *b = pb;
	int ba = prim_mode(a) == PRIM_BLEND, bb = prim_mode(b) == PRIM_BLEND;
	if (ba != bb)
		return ba - bb;
	if (a->kind != b->kind)
		return a->kind - b->kind;
	return a->part - b->part;
}

/* A skin with a stream (the Waterside's): from each exit (the call's, else the layout's) on through
 * the solid cells it faces to the room's square's edge, one cell wide, the floor's default (the game's
 * waterside rooms carry their stream so out of the room), drawn and lit as floor, never walked. */
static void make_stream(struct rq_layout *l)
{
	if (!l->skin->stream)
		return;
	static const int dx[4] = { 0, 0, 1, -1 }, dz[4] = { 1, -1, 0, 0 };   /* the markers' N, S, E, W */
	for (int k = 0; k < 4; k++) {
		const struct rq_glb_marks *m = l->call && l->call->has_exit[k] ? l->call : &l->marks;
		if (!m->has_exit[k] || !is_floor(l, m->exits[k].x, m->exits[k].z))
			continue;
		int x = m->exits[k].x + dx[k], z = m->exits[k].z + dz[k];
		while (x >= l->x0 && x <= l->x1 && z >= l->z0 && z <= l->z1 && !is_floor(l, x, z)) {
			int i = cell_at(x, z);
			l->cells[i] = '.';
			l->stream[i] = (uint8_t)(1 + k);
			l->piece[i] = -1;
			l->stream_cells++;
			x += dx[k];
			z += dz[k];
		}
	}
}

/* A skin with drops (the Mountain's): the solid cells whose region (side by side) reaches the room's
 * square's edge drop away, the rest (enclosed by floor) rise as rock. */
static void find_drops(struct rq_layout *l)
{
	if (!l->skin->drop)
		return;
	int *queue = xmalloc(GRID * GRID * sizeof *queue);
	int qh = 0, qt = 0;
	for (int z = 0; z < GRID; z++) {
		for (int x = 0; x < GRID; x++) {
			int i = cell_at(x, z);
			bool edge = x <= l->x0 || x >= l->x1 || z <= l->z0 || z >= l->z1;
			if (edge && l->cells[i] == SOLID) {
				l->drop[i] = 1;
				queue[qt++] = i;
			}
		}
	}
	while (qh < qt) {
		int i = queue[qh++], x = i % GRID, z = i / GRID;
		static const int dx[4] = { 1, -1, 0, 0 }, dz[4] = { 0, 0, 1, -1 };
		for (int k = 0; k < 4; k++) {
			int x2 = x + dx[k], z2 = z + dz[k];
			if (x2 < 0 || x2 >= GRID || z2 < 0 || z2 >= GRID)
				continue;
			int j = cell_at(x2, z2);
			if (l->cells[j] == SOLID && !l->drop[j]) {
				l->drop[j] = 1;
				queue[qt++] = j;
			}
		}
	}
	free(queue);
	for (int z = l->z0; z <= l->z1; z++) {
		for (int x = l->x0; x <= l->x1; x++)
			l->drop_cells += l->drop[cell_at(x, z)];
	}
}

struct rq_layout *rq_layout_build(const void *json, size_t size, const char *name, const struct rq_layout_game *game,
                                  const struct rq_glb_marks *call, struct rq_glb_report *report)
{
	struct ctx c = { report, NULL, 0, 0 };
	struct rq_layout *l = xcalloc(1, sizeof *l);
	cJSON *root = NULL;
	char *text = NULL;
	(void)name;
	l->game = game;
	l->call = call;
	l->rough = 1;
	memset(l->pin_at, 0xff, sizeof l->pin_at);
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

	read_marks(&c, root, &l->marks);
	make_stream(l);
	read_props(&c, l, root);
	if (c.nerrors)
		goto fail;
	find_drops(l);
	if (!read_corners(&c, l, root))
		goto fail;
	place_quarters(l);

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
	struct counts counts;
	build_geometry(l, &g, &counts);
	float *wpos;
	uint32_t *widx;
	int nwp, nwi;
	build_walk(l, &wpos, &nwp, &widx, &nwi);

	/* the props' meshes from the skin's stock room's model in the player's copy, the scattered ones
	 * among them */
	place_things(l);
	struct prop_prim *prims = NULL;
	int nprims = 0, mesh_props = 0, tile_props = 0, stock_things = 0;
	for (int i = 0; i < l->nprops; i++) {
		const struct prop_kind *pk = &l->skin->props[l->props[i].kind];
		mesh_props += pk->how == PROP_MESH && !pk->model;
		tile_props += pk->how == PROP_TILE;
	}
	for (int i = 0; i < l->nthings; i++)
		stock_things += !l->skin->props[l->things[i].kind].model;
	if (mesh_props || stock_things || l->skin->nroom_meshes) {
		struct pol *pol = game && game->model ? game->model(game->ctx, l->skin->folder) : NULL;
		if (pol) {
			build_props(&c, l, pol, l->skin->folder, 0, &prims, &nprims);
			build_room_meshes(&c, l, pol, &prims, &nprims);
			if (game->free_model)
				game->free_model(game->ctx, pol);
		} else if (mesh_props || stock_things) {
			problem(&c, false, "props left out", "the player's copy of the game has no %s: the layout's %d props of the "
			        "%s skin's meshes are left out%s", strrchr(l->skin->folder, '\\') + 1, mesh_props + stock_things,
			        l->skin->name, l->skin->nroom_meshes ? ", and its room's own" : "");
			l->nshades = 0;
		} else {
			problem(&c, false, "props left out", "the player's copy of the game has no %s: the %s skin's room meshes are "
			        "left out", strrchr(l->skin->folder, '\\') + 1, l->skin->name);
		}
	}
	/* the skin file's own props from its models, whose meshes are kept no longer */
	for (int k = 0; l->own && k < l->own->nmodels; k++) {
		struct mod_src *m = l->own->models[k];
		char folder[8] = { MOD_FOLDER, 0 };
		snprintf(folder + 1, sizeof folder - 1, "%d", k);
		if (m->pol)
			build_props(&c, l, m->pol, folder, k + 1, &prims, &nprims);
		if (m->pol)
			pol_free(m->pol);
		m->pol = NULL;
	}
	/* the stairs from the skin's stairs' stock room's model */
	if (l->npieces) {
		struct pol *pol = game && game->model ? game->model(game->ctx, l->skin->stairs_folder) : NULL;
		if (pol) {
			build_stairs(&c, l, pol, &prims, &nprims);
			if (game->free_model)
				game->free_model(game->ctx, pol);
		} else {
			problem(&c, false, "stairs left out", "the player's copy of the game has no %s: the layout's %d stairs are left "
			        "out (their walk mesh stays)", strrchr(l->skin->stairs_folder, '\\') + 1, l->npieces);
		}
	}
	/* the prims with triangles, in their order */
	int kept = 0;
	for (int i = 0; i < nprims; i++) {
		if (prims[i].g.ni) {
			struct prop_prim t = prims[i];
			prims[i] = prims[kept];
			prims[kept++] = t;
		}
	}
	qsort(prims, (size_t)kept, sizeof *prims, prim_cmp);
	write_glb(l, &g, wpos, nwp, widx, nwi, prims, kept);
	free(wpos);
	free(widx);
	int prop_triangles = 0;
	for (int i = 0; i < kept; i++)
		prop_triangles += prims[i].g.ni / 3;

	struct rq_layout_info *info = &l->info;
	info->skin = l->skin->name;
	info->base = l->skin->base ? l->skin->base : l->skin->name;
	info->own = l->own != NULL;
	info->own_props = l->own ? l->own->own_props : 0;
	info->kind = l->skin->kind;
	info->folder = l->skin->own_picture ? "" : l->skin->folder;
	info->picture = l->skin->picture;
	info->floor = ncells;   /* the layout's, before the stream */
	info->walls = counts.walls;
	info->top = counts.top;
	info->skirt = counts.skirt;
	info->ledges = counts.ledges;
	info->steps = counts.steps;
	info->stairs = l->npieces;
	for (int i = 0; i < GRID * GRID; i++) {
		if (l->cells[i] == SOLID)
			continue;
		info->raised += !l->ramp[i] && l->base[i] > 0;
		info->ramps += l->ramp[i] && l->piece[i] < 0;
		info->highest = fmaxf(info->highest, cell_high(l, i));
	}
	info->triangles = g.ni / 3;
	info->points = g.n;
	info->x0 = l->x0;
	info->z0 = l->z0;
	info->x1 = l->x1;
	info->z1 = l->z1;
	info->light_side = px;
	for (int i = 0; i < 16; i++)
		info->floor_tiles += used[i];
	info->props = l->nprops;
	info->tile_props = tile_props;
	info->prop_meshes = kept;
	info->prop_triangles = prop_triangles;
	info->torches = l->ntorches;
	info->rough = l->skin->rough != NULL;
	info->variation = l->rough;
	info->seed = (int)l->seed;
	info->corners = l->npins;
	info->scattered = l->nscattered;
	info->standing = l->nthings - l->nscattered;
	info->on_top = l->on_top;
	info->water = l->water_cells;
	info->sky = l->sky;
	info->drops = l->drop_cells;
	info->cliffs = counts.drops;
	info->stream = l->stream_cells;
	info->pictures = 2 + l->nimages;
	prims_free(prims, nprims);
	geo_free(&g);
	cJSON_Delete(root);
	free(text);
	report_rest(&c);
	l->call = NULL;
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
	own_skin_free(l->own);
	free(l->marks.spots);
	free(l->marks.wide);
	free(l->glb);
	free(l->props);
	free(l->torches);
	free(l->things);
	free(l->shades);
	free(l->pieces);
	free(l->pins);
	for (int i = 0; i < l->nimages; i++) {
		free(l->images[i]);
		free(l->image_folders[i]);
		free(l->image_alphas[i]);
	}
	free(l->images);
	free(l->image_folders);
	free(l->image_alphas);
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

struct rq_layout *rq_layout_read_skin(const char *path, const struct rq_layout_game *game, struct rq_glb_report *report)
{
	struct ctx c = { report, NULL, 0, 0 };
	struct rq_layout *l = NULL;
	if (report)
		memset(report, 0, sizeof *report);
	if (!path || !ends_with(path, ".json")) {
		problem(&c, true, "skins RQ MOD does not have", "\"%.60s\" is no skin file: a skin file's path from the mod's "
		        "folder ends in .json, \"skins/crypt.json\"", path ? path : "");
	} else {
		struct own_skin *o = own_skin_read(&c, game, path);
		if (o) {
			l = xcalloc(1, sizeof *l);
			l->game = game;
			l->rough = 1;
			memset(l->pin_at, 0xff, sizeof l->pin_at);
			l->own = o;
			l->skin = &o->s;
			l->info.skin = o->s.name;
			l->info.base = o->s.base;
			l->info.own = true;
			l->info.own_props = o->own_props;
			l->info.folder = o->s.own_picture ? "" : o->s.folder;
			l->info.picture = o->s.picture;
		} else if (!c.nerrors) {
			problem(&c, true, "skin files that cannot be read", "the skin %.60s cannot be read", path);
		}
	}
	report_rest(&c);
	return l;
}

bool rq_layout_own(const struct rq_layout *l, struct rq_layout_own *out, struct rq_layout_skin *skin)
{
	if (!l || !l->own)
		return false;
	const struct own_skin *o = l->own;
	const struct skin *s = &o->s;
	memset(out, 0, sizeof *out);
	out->path = o->path;
	out->base = -1;
	for (int i = 0; i < NSKINS; i++) {
		if (!strcmp(SKINS[i].name, s->base))
			out->base = i;
	}
	out->picture = s->own_picture ? o->picture : NULL;
	out->picture_w = s->pic_w;
	out->picture_h = s->pic_h;
	out->square_px = s->tile_px;
	out->columns = s->tile_px ? s->pic_w / s->tile_px : 0;
	out->rows = s->tile_px ? s->pic_h / s->tile_px : 0;
	out->own_props = o->own_props;
	out->models = o->nmodels;
	if (skin)
		skin_info(s, skin);
	return true;
}

const uint8_t *rq_layout_own_picture(const struct rq_layout *l, size_t *size)
{
	const struct mod_src *src = l && l->own ? l->own->picture_src : NULL;
	if (size)
		*size = src ? src->size : 0;
	return src ? src->bytes : NULL;
}

bool rq_layout_own_floor(const struct rq_layout *l, int k, struct rq_layout_tile_info *out)
{
	if (!l || !l->own || k < 0 || k >= l->own->s.nfloors)
		return false;
	floor_info(&l->own->s, k, out);
	return true;
}

bool rq_layout_own_prop(const struct rq_layout *l, int k, struct rq_layout_prop_info *out)
{
	if (!l || !l->own || k < 0 || k >= l->own->s.nprops)
		return false;
	const struct own_skin *o = l->own;
	prop_info(&o->s, k, out);
	const struct prop_kind *p = &o->s.props[k];
	if (p->model > 0 && p->model <= o->nmodels) {
		out->file = o->models[p->model - 1]->path;
		out->node = p->parts[0];
	}
	return true;
}

/* One square the skin draws with, and what takes it, into out[*n] while there is room. */
static void square_of(struct rq_layout_square *out, int max, int *n, int col, int row, const char *fmt, const char *name)
{
	if (out && *n < max) {
		out[*n].col = col;
		out[*n].row = row;
		snprintf(out[*n].what, sizeof out[*n].what, fmt, name);
	}
	(*n)++;
}

/* A block of w by h squares from col, row. */
static void squares_of(struct rq_layout_square *out, int max, int *n, int col, int row, int w, int h, const char *fmt,
                       const char *name)
{
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++)
			square_of(out, max, n, col + x, row + y, fmt, name);
	}
}

int rq_layout_squares(const struct rq_layout *l, struct rq_layout_square *out, int max)
{
	if (!l || !l->skin)
		return 0;
	const struct skin *s = l->skin;
	int n = 0;
	for (int i = 0; i < s->nfloors; i++) {
		const struct tile *t = &s->floors[i];
		switch (t->kind) {
		case TILE_ONE: square_of(out, max, &n, t->col, t->row, "floors.%s", t->name); break;
		case TILE_NINE: squares_of(out, max, &n, t->col, t->row, 3, 3, "floors.%s", t->name); break;
		case TILE_LARGE: squares_of(out, max, &n, t->col, t->row, 2, 2, "floors.%s", t->name); break;
		case TILE_CHECKER:
			square_of(out, max, &n, t->col, t->row, "floors.%s", t->name);
			square_of(out, max, &n, t->col2, t->row2, "floors.%s", t->name);
			break;
		case TILE_MIX:
		case TILE_MIX_LARGE:
			for (int k = 0; k < t->nmix; k++)
				square_of(out, max, &n, t->mix[k].col, t->mix[k].row, "floors.%s", t->name);
			if (t->kind == TILE_MIX_LARGE)
				squares_of(out, max, &n, t->col, t->row, t->corners ? 3 : 2, t->corners ? 3 : 2, "floors.%s", t->name);
			break;
		default:
			break;
		}
	}
	struct {
		const char *what;
		const struct square *q;
		int side;
		bool used;
	} sq[] = {
		{ "walls.left", &s->wall_left, 1, true },
		{ "walls.middle", &s->wall_mid, 1, true },
		{ "walls.right", &s->wall_right, 1, true },
		{ "walls.one", &s->wall_one, 1, true },
		{ "walls.low", &s->wall_low, 1, s->has_wall_low },
		{ "top", &s->top, 1, true },
		{ "top_near", &s->top_near, 1, s->has_top_near },
		{ "top_patch", &s->top_patch, 3, s->top_patches > 0 },
		{ "skirt", &s->skirt, 1, true },
		{ "drop", &s->drop_wall, 1, s->drop != NULL },
	};
	for (int i = 0; i < COUNT(sq); i++) {
		if (sq[i].used)
			squares_of(out, max, &n, sq[i].q->col, sq[i].q->row, sq[i].side, sq[i].side, "%s", sq[i].what);
	}
	for (int k = 0; k < s->nprops; k++) {
		const struct prop_kind *pk = &s->props[k];
		for (int t = 0; pk->how == PROP_TILE && t < pk->ntiles; t++)
			square_of(out, max, &n, pk->tiles[t].col, pk->tiles[t].row, "props.%s", pk->name);
	}
	return n;
}

int rq_layout_corners(const struct rq_layout *l, struct rq_layout_corner *out, int max)
{
	if (!l || !l->skin->rough)
		return 0;
	struct rough_corner *rc = xmalloc(CORNERS * CORNERS * sizeof *rc);
	rough_corners(l, rc);
	int n = 0;
	for (int cz = 0; cz < CORNERS; cz++) {
		for (int cx = 0; cx < CORNERS; cx++) {
			const struct rough_corner *c = &rc[cx + CORNERS * cz];
			if (!c->kind)
				continue;
			if (out && n < max) {
				struct rq_layout_corner *o = &out[n];
				memset(o, 0, sizeof *o);
				o->x = cx;
				o->z = cz;
				o->kind = c->kind == 1 ? 's' : c->kind == 2 ? 'o' : 'i';
				o->drop = c->drop;
				o->deep = c->deep;
				o->given = c->pin;
				o->ie = c->ie;
				o->in = c->in;
				for (int t = 0; t < 3; t++) {
					float de = c->e[t] - CELL * cx, dn = c->n[t] - CELL * cz;
					o->e[t] = c->e[t];
					o->n[t] = c->n[t];
					o->into[t] = de * c->ie + dn * c->in;
					o->along[t] = dn * c->ie - de * c->in;
				}
				if (c->pin) {
					/* as given, not as the floats give them back */
					const struct pin *p = &l->pins[l->pin_at[cx + CORNERS * cz]];
					for (int t = 0; t < 3; t++) {
						o->into[t] = p->into[t];
						o->along[t] = p->along[t];
					}
				}
				o->mid_y = c->mid_y;
				o->top_y = c->top_y;
				rough_limits(c, &o->reach_e, &o->reach_n, &o->foot_min);
			}
			n++;
		}
	}
	free(rc);
	return n;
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
	/* the floor the start reaches, over cells side by side whose floors meet (no ledge between) */
	uint8_t *reached = xcalloc(GRID * GRID, 1);
	bool start_on = m->has_start && is_walk(l, m->start.x, m->start.z);
	if (start_on) {
		int *queue = xmalloc(GRID * GRID * sizeof *queue);
		int qh = 0, qt = 0;
		reached[m->start.x + GRID * m->start.z] = 1;
		queue[qt++] = m->start.x + GRID * m->start.z;
		while (qh < qt) {
			int i = queue[qh++], x = i % GRID, z = i / GRID;
			for (int k = 0; k < 4; k++) {
				char f = FACES[k];
				int x2 = x + (f == 'E') - (f == 'W'), z2 = z + (f == 'N') - (f == 'S');
				if ((l->open[i] & (1 << k)) && is_floor(l, x2, z2) && !reached[x2 + GRID * z2]) {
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
		else if (!is_walk(l, k->x, k->z))
			problem(&c, true, k->arrival ? "exits whose arrival is solid" : "markers on solid cells", "%s is on a solid "
			        "cell: %s", what, k->arrival ? "the cell beside an exit toward the room must be floor"
			                                     : "put it on a floor cell");
		else if (l->ramp[k->x + GRID * k->z])
			problem(&c, true, k->arrival ? "exits whose arrival is on a ramp" : "markers on ramps", "%s is on %s: %s", what,
			        l->piece[k->x + GRID * k->z] >= 0 ? "stairs" : "a ramp", k->arrival
			        ? "the cell beside an exit toward the room must be flat floor" : "put it on a flat floor cell");
		else if (start_on && !reached[k->x + GRID * k->z])
			problem(&c, true, k->arrival ? "exits whose arrival the start does not reach" : "markers the start does not "
			        "reach", "%s cannot be reached from the start over the floor%s", what, l->info.ledges
			        ? " (a ledge between floors of two heights stops the party: a ramp joins them)" : "");
	}
	free(list);
	if (!m->has_exit[0] && !m->has_exit[1] && !m->has_exit[2] && !m->has_exit[3])
		problem(&c, false, "rooms with no exit", "the room has no exit (the layout's \"exits\", or the call's): the party "
		        "leaves it only by an object of its quest");
	if (start_on) {
		int ncells = 0, unreached = 0, first = -1;
		for (int i = 0; i < GRID * GRID; i++) {
			if (l->cells[i] == SOLID || l->stream[i])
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
