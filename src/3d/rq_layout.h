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
 * rq_layout: a room built from a layout, a JSON file of cells (rq.dungeon.room's `layout`), in one
 * of RQ MOD's skins, as the game builds its stock rooms: each of them is a layout of cells dressed
 * in a tileset (the same cells in every tileset). The floor cells get the floor at 0 m with their
 * tiles of the skin's picture, a wall 4 m high on each edge between floor and solid, a top at 4 m
 * over the solid cells round them and a skirt round the room's square, with the floor's light (a
 * light map made from the cells, dark at the walls' feet), and a walk mesh over the floor cells.
 *
 * The builder writes the room as a glTF file in memory, which rq_glb_open_room reads and checks as
 * any room's file (rq_glb.h), so everything after it is a room's: its markers, its row of the map
 * table, its walk mesh. The file holds no picture of its own: rq_layout_attach gives its pictures
 * makers, the skin's pictures read from the player's copy of the game when a model loads them, and
 * the light map made from the cells. A mod's folder holds the layout alone.
 *
 * The layout:
 *
 *   {
 *     "skin": "castle",
 *     "at": [13, 36],                     the cell of the first row's first character (optional)
 *     "cells": [ "##..##", "#....#" ],    rows from north to south: '#' solid, '.' floor,
 *     "tiles": { "c": "carpet" },         or a character tiles gives a floor tile of the skin
 *     "props": [ { "kind": "torch", "at": [15, 36], "face": "N", "shift": 1.5 } ],
 *     "scatter": false,                   no props scattered by the skin (true without it)
 *     "start": { "x": 15, "z": 35, "facing": "N" },
 *     "exits": { "N": [15, 36] },
 *     "spots": [[14, 35]], "wide": [[16, 35]]
 *   }
 *
 * Cells as rq.dungeon.grid counts them (x 0 west to 49 east, z 0 south to 49 north). Without "at"
 * the rows are in the middle of the grid. A tile drawn in patches (the Castle's carpet, a border
 * round its middle) joins the cells of one character side by side: two patches that touch take two
 * characters ("c" and "r" both the carpet). The markers are cells of the grid, as rq.dungeon.room's.
 *
 * A prop stands in a floor cell against the wall on one of its faces: a mesh prop (a torch, a
 * window, a door, a pillar, a potted plant) is copied from the meshes of the skin's stock room in
 * the player's copy at each build, turned to its face and moved along the wall by its shift (metres
 * from the face's middle, east on a north or south face, north on an east or west face, -2 to 2); a
 * tile prop (the Building's doors, shutters and graffiti) puts one of the skin's wall tiles on the
 * face, or on the face and the next one east or north. A torch lights a pool of floor round it.
 *
 * Heights: "levels" (optional) gives each floor cell its height, rows as "cells" has them: a digit
 * 0 to 9 (metres; every floor cell at 0 without "levels") for a flat cell, or an arrow '^' 'v' '>'
 * '<' (rising north, south, east, west) for a ramp, and '#' on each solid cell. A run of ramp cells rises from the flat cell before it to the flat
 * cell after it, at most 2 m a cell, so floors of two heights side by side are a ledge the party
 * does not cross, and a ramp joins them. The walls go from a cell's floor up to the top round it,
 * 4 m over the highest floor it touches, and a ledge is a wall from the low floor to the high one.
 * A skin's stairs (the Castle's, the tile "stairs") take a ramp of two cells by two that rises 4 m
 * or less, the piece the game's rooms use with its walk between its balustrades.
 *
 * A natural skin (the Cave's, the Water Cave's, the Snow's, the Forest's, the Field's, the Burning
 * Forest's, the Waterside's, the Mountain's) has rough walls, as the game's natural rooms: two
 * tiers from the floor to the top, leaning back into the solid, each corner of the floor's outline
 * moved by its own amount (a hash of its place), so its floor is all at 0 m; its walk mesh lies on
 * those corners, the walls' feet, as the game's caves have it. The forests' walls are half as high,
 * their top at 2 m, the Waterside's three quarters, its top at 3 m. It scatters its props (rocks;
 * the Water Cave's water weeds and grass, by the walls most often; the Snow's trees, standing in
 * the rock behind its walls; the forests' trees on the top, thickest a cell or two from the floor,
 * the Field's fences along the walls' tops and its cows) over the floor cells and the top, none on
 * a marker's cell or beside an exit, unless "scatter" is false; a free prop of the layout's
 * ({ "kind": "rock", "at": [x, z] }) stands in its cell's middle, one that stands on the top (a
 * forest's tree, the Field's house) in a solid cell of the room's square. The Water Cave's water
 * lies over the room, the Snow's and the forests' sky round it and the Burning Forest's fire over
 * it, each copied from the skin's stock room.
 *
 * A natural skin's walls are drawn as the game's (rq_layout_corners gives each corner's points), and a
 * layout changes the draw: "rough" (0 to 2; 1 the game's variation, 0 the walls straight on the cells'
 * sides, 2 twice the game's), "seed" (a whole number: another draw of its rough walls, its scattered
 * props and the patches on its floor and its top; 0, the builder's own, without it) and "corners", a list of
 * { "at": [x, z], "into": [foot, middle, top], "along": a } placing a corner of the floor's outline by
 * hand (cell x,z's south-west corner; its points metres into the rock and along the wall, "along" one
 * number or three), each checked as the draw is: within the reach the rock behind it leaves, the foot
 * no further into the floor than the draw's (0.6 m, 1.4 at the floor's outer corner), and the other
 * corners drawn back round it where the walls would fold, what still folds at it an error.
 *
 * The Waterside's floor is a stream's bed under the game's water, which the party wades at 1.3 m;
 * the bed goes on from each exit through the solid cells to the room's square's edge, drawn and lit
 * as the floor but not walked (no walk mesh, no marker, no prop of the top there). The Mountain's
 * solid cells whose region (cells side by side) reaches the square's edge drop away: each corner of
 * the floor's outline beside them gets an edge and a foot drawn as the game's cliffs (their means,
 * spreads and correlation), a cliff of rock from the floor's edge down to about 3.8 m under it, no
 * top and no skirt there, and a mist hanging from the cliffs' feet down to 8 m under the floor,
 * fading out, lit by the room's light map; the solid cells the floor closes in rise as rock 5.6 m high, two tiers of
 * two pictures. Its props stand in floor cells, the scattered fences and trees at the cliffs' rims.
 *
 * A skin of the mod's own: "skin" a skin file's path from the mod's folder ("skins/crypt.json", at
 * most RQ_LAYOUT_MAX_SKIN bytes), read through the game's mod_file call. It takes one of RQ MOD's
 * skins as its "base" (its walls, heights, light map, scatter, water, sky, drops and tileset), and
 * gives in its place what it names: "picture" (a PNG beside it, cut into "grid" squares of one size,
 * at least 16 pixels), "floors" (floor tiles by name, the first the default: a square [column, row]
 * or { "pattern": "one" | "patches" | "checker" | "mix" | "large" | "mix-large" | "stairs", ... }),
 * "walls" (a square, or { "left", "middle", "right", "one", "low" }), "top", "top_near",
 * "top_patch", "skirt", "drop" (squares), "light" (the light map's and the walls' colours by name)
 * and "props" (a base's prop by name taken away with false, or a mesh of a glTF file beside it in its
 * place or added: { "model", "mesh", "stands": "wall" | "floor" | "top", "width", "light", "shade" };
 * a wall's prop with its back on z = 0 facing +z, a standing one with its foot at the origin). With
 * a picture of its own, every square of its base it keeps must lie in its grid. The picture's bytes
 * and the models stay with the room, decoded at each load.
 */

#ifndef RQ_LAYOUT_H
#define RQ_LAYOUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rq_glb.h"

struct cg;
struct pol;

/* The largest layout file, in bytes. */
#define RQ_LAYOUT_MAX_FILE (1024u * 1024)
/* The largest skin file of a mod's own, in bytes. */
#define RQ_LAYOUT_MAX_SKIN (64u * 1024)

struct rq_layout;

/* What the builder reads from the player's copy of the game. Any call may be NULL (its part is left
 * out, with a note). Folders and names as the game's archive holds them ("Data\PolyData\Map\
 * mapE_news01", "mapE_base.png", in Shift-JIS). */
struct rq_layout_game {
	void *ctx;
	/* one of the game's pictures as a model's load reads it (a mod's colours on it): a new 8-bit
	 * RGBA cg, or NULL; called at each load of the room, so ctx outlives every room built */
	struct cg *(*picture)(void *ctx, const char *folder, const char *name);
	/* whether the picture has an alpha channel: 1 or 0, -1 when the player's copy lacks it */
	int (*picture_alpha)(void *ctx, const char *folder, const char *name);
	/* a stock room's model (the folder's .POL of its last part's name), parsed, or NULL */
	struct pol *(*model)(void *ctx, const char *folder);
	void (*free_model)(void *ctx, struct pol *pol);
	/* a file of the mod's folder by its path there ("skins/crypt.json", "/" between its parts), for a
	 * skin of a mod's own: the skin file, its picture, its props' models (and a .gltf's buffers and
	 * pictures). Its bytes, which the builder frees with free(), or NULL with the reason in why (why
	 * may be NULL). NULL itself in a host with no mod's folder, which refuses such a skin. Called only
	 * while rq_layout_build runs: what the room needs later stays with it. */
	void *(*mod_file)(void *ctx, const char *path, size_t *size, char *why, size_t why_len);
};

/*
 * Reads a layout: `json` (copied) of `size` bytes, `name` its path from the mod's folder (for the
 * messages, which give a place in the layout and no file name), `game` (may be NULL; it must outlive
 * the layout) for its props. `call` (may be NULL, read while it builds) holds the markers a call
 * gives in the place of the layout's: the props a natural skin scatters keep off their cells as off
 * the layout's own. The report (may be NULL) gets every problem (rq_glb_report_free frees it). NULL
 * when the layout has an error: not JSON, a key it does not know, a skin RQ MOD does not have, rows
 * of different lengths, a character that is no cell, a block off the grid, no floor cell, a marker
 * that is not a cell of the grid, a prop the skin does not have or with no wall behind it.
 */
struct rq_layout *rq_layout_build(const void *json, size_t size, const char *name, const struct rq_layout_game *game,
                                  const struct rq_glb_marks *call, struct rq_glb_report *report);
void rq_layout_free(struct rq_layout *l);

/* The room as a glTF file (a .glb) for rq_glb_open_room, owned by the layout. */
const uint8_t *rq_layout_glb(const struct rq_layout *l, size_t *size);

/* The layout's own markers, named "the layout's start", "the layout's exits.N", "the layout's
 * spots[2]"...: a room's markers as rq_glb_room_check takes them. */
const struct rq_glb_marks *rq_layout_marks(const struct rq_layout *l);

/*
 * Checks a room's markers (the layout's, or a call's in their place) against the layout's cells, by
 * the game's rules in the layout's words: a start; one marker a cell; each on a floor cell and
 * reached from the start over floor cells side by side, and the cell an exit's arrival takes (the
 * cell beside it toward the room) too; at most RQ_GLB_ROOM_SPOTS spots and RQ_GLB_ROOM_WIDE wide
 * spots. Notes: no exit, floor the start does not reach. The number of errors.
 */
int rq_layout_check_marks(const struct rq_layout *l, const struct rq_glb_marks *marks, struct rq_glb_report *report);

/* Gives the room's file (glb, from rq_layout_glb) its pictures' makers: the skin's pictures read by
 * the layout's game calls at each load, and the light map made from the cells (and the torches).
 * The makers keep what they need; the layout may be freed after. False when glb is not the
 * layout's. */
bool rq_layout_attach(const struct rq_layout *l, struct rq_glb *glb);

struct rq_layout_info {
	const char *skin;       /* its name, "castle", or a skin file's path from the mod's folder */
	const char *base;       /* the RQ MOD skin whose rules it takes: skin itself, or a skin file's base */
	bool own;               /* a skin file of the mod's own */
	int own_props;          /* the skin file's own props (meshes of its models) */
	int kind;               /* the game's map kind (tileset) whose pictures it takes */
	const char *folder;     /* the skin's picture: its folder and name in the game's archive; folder ""
	                         * and picture its path from the mod's folder for a skin file's own */
	const char *picture;
	int floor;              /* floor cells */
	int walls, top, skirt;  /* quads */
	int triangles, points;  /* the drawn mesh's (the base, the props apart) */
	int x0, z0, x1, z1;     /* the room's square: the cells the top and the skirt cover */
	int light_side;         /* the light map's side, in pixels */
	int floor_tiles;        /* the floor tiles the cells use, the skin's default among them */
	int props;              /* the layout's props, tile_props of them wall tiles */
	int tile_props;
	int prop_meshes;        /* the props' meshes in the file and their triangles */
	int prop_triangles;
	int torches;            /* the light map's pools */
	int pictures;           /* the file's pictures, made at each load */
	int raised;             /* flat floor cells over 0 m */
	int ramps;              /* ramp cells, the stairs' apart */
	int stairs;             /* pieces of the skin's stairs */
	int ledges;             /* edges between floors of two heights the party does not cross */
	int steps;              /* edges between tops of two heights */
	float highest;          /* the highest floor (m) */
	bool rough;             /* its walls rough (a natural skin's) */
	float variation;        /* how much they vary (the layout's "rough"; 1 the game's, 0 straight) */
	int seed;               /* the layout's "seed" (0 none) */
	int corners;            /* the corners of its walls the layout places by hand ("corners") */
	int scattered;          /* the skin's props scattered over the floor and the top */
	int standing;           /* the layout's free props, standing in their cells */
	int on_top;             /* the things standing on the top (the layout's and the scattered) */
	int water;              /* cells under the skin's water (0 for none) */
	bool sky;               /* the skin's sky drawn round the room */
	int drops;              /* the solid cells of the square that drop away (a skin with drops) */
	int cliffs;             /* the walls that are a drop's cliffs */
	int stream;             /* the stream's cells past the exits (a skin with a stream) */
};
void rq_layout_info(const struct rq_layout *l, struct rq_layout_info *out);

/* A corner of a natural skin's rough walls as the builder draws it (the layout's "rough", "seed" and
 * "corners" with it, after the draw-back that keeps the walls from folding). Grid corner x,z is cell
 * x,z's south-west corner; places in metres east of the grid's west edge and north of its south edge
 * (a cell 4 m). Its three points, the foot, the middle and the top (at a drop's corner the cliff's
 * edge, middle and bottom), each into the rock (out over the drop) along (ie, in) and along the wall
 * along (-in, ie) from the corner, as "corners" writes them. */
struct rq_layout_corner {
	int x, z;
	char kind;              /* 's' a straight wall's, 'o' the floor's outer corner, 'i' its inner corner */
	bool drop;              /* a drop's cliff (the Mountain's) */
	bool deep;              /* the rock (or the drop) behind it two cells deep or more */
	bool given;             /* placed by the layout's "corners" */
	float ie, in;           /* the way into the rock, a unit vector east and north */
	float into[3], along[3];
	float e[3], n[3];       /* the points themselves */
	float mid_y, top_y;     /* the middle's height and the top's (m; a drop's under 0) */
	/* how far a placed corner's points may stand from it on each axis (m) and its foot into the floor
	 * (m, under 0), as "corners" is checked */
	float reach_e, reach_n, foot_min;
};

/* The corners of a natural skin's rough walls' outline, from the south-west, row by row: up to max in
 * out (may be NULL), the number there are (0 for a skin whose walls are straight). */
int rq_layout_corners(const struct rq_layout *l, struct rq_layout_corner *out, int max);

/* The skins RQ MOD builds, by name ("castle"); NULL past the last. */
const char *rq_layout_skin_name(int i);

/* A skin: its tileset, where its pictures and its props' meshes are in the game's archive (its
 * stock room's folder, the picture and the model in it), how many floor tiles and props it has. */
struct rq_layout_skin {
	const char *name;
	int kind;               /* the game's map kind */
	const char *folder;     /* "Data\PolyData\Map\mapE_news01" */
	const char *picture;    /* its tiles' picture in the folder */
	const char *model;      /* the folder's model, "mapE_news01" (its .POL) */
	int nfloors, nprops;
	bool mesh_props;        /* some of its props are the model's meshes */
	bool rough;             /* its walls rough, its floor all at 0 m (a natural skin) */
	bool water;             /* water over its floor, as the game's room has it */
	bool sky;               /* its stock room's sky round the room */
	bool drop;              /* its solid cells drop away where they reach the room's square's edge, a cliff
	                         * down from the floor (the Mountain); the rest rise as rock */
	bool stream;            /* its floor goes on past each exit to the square's edge (the Waterside) */
	const char *stairs_folder;   /* its stairs' stock room, "Data\PolyData\Map\mapE_0c"; NULL for none */
	const char *stairs_model;    /* the folder's model, "mapE_0c" */
};
bool rq_layout_skin(int i, struct rq_layout_skin *out);

/* A skin's floor tile k (the first is the default, '.'): its name and how it lies, "one" (a square
 * a cell), "patches" (a nine-patch whose border goes round the cells of its character), "checker"
 * (two squares by turns), "mix" (squares mixed a cell at a time), "stairs" (the skin's stairs, a
 * piece of two cells by two on a ramp), "large" (a picture of two squares by two over two cells by
 * two, again and again), "mix-large" (squares mixed a cell at a time, a large picture over two cells
 * by two here and there). */
struct rq_layout_tile_info {
	const char *name;
	const char *pattern;
};
bool rq_layout_skin_floor(int i, int k, struct rq_layout_tile_info *out);

/* A skin's prop k: its name, a mesh against a wall, a mesh standing free in a cell or a wall's tile,
 * its width (along the wall; a free one's across, at its largest), the faces a wall's prop takes (1
 * or 2; 0 for a free one), whether it lights the floor, whether the skin scatters it, whether a free
 * one stands on the top (in a solid cell) rather than on the floor. */
struct rq_layout_prop_info {
	const char *name;
	bool mesh;
	bool free;
	float width;
	int faces;
	bool light;
	bool scattered;
	bool top;
	/* a skin file's prop of its own model: the model's path from the mod's folder and its node's
	 * name; NULL for one of the game's */
	const char *file;
	const char *node;
};
bool rq_layout_skin_prop(int i, int k, struct rq_layout_prop_info *out);

/*
 * A skin file of a mod's own read alone, as a layout that names it reads it (its path from the mod's
 * folder, read through game's mod_file), for a program that shows a mod's skins: a layout with no
 * cells (rq_layout_glb gives none), or NULL after an error; report (may be NULL) gets every problem.
 * The calls below read its skin; free it with rq_layout_free. RQ MOD itself never calls these.
 */
struct rq_layout *rq_layout_read_skin(const char *path, const struct rq_layout_game *game, struct rq_glb_report *report);

/* A layout's skin file of the mod's own (a layout built on one, or rq_layout_read_skin's): false on
 * one of RQ MOD's skins. skin (may be NULL) gets it as rq_layout_skin gives one of RQ MOD's, its name
 * the file's path and its picture the file's own picture's path (the base's without one). */
struct rq_layout_own {
	const char *path;           /* the skin file's, from the mod's folder */
	int base;                   /* its base, rq_layout_skin's index */
	const char *picture;        /* its picture's path from the mod's folder; NULL: the base's picture */
	int picture_w, picture_h;   /* the picture's size in pixels (the base's without one of its own) */
	int columns, rows;          /* its grid of squares */
	int square_px;              /* a square's side in pixels */
	int own_props;              /* its props of its own models */
	int models;                 /* the models it read */
};
bool rq_layout_own(const struct rq_layout *l, struct rq_layout_own *out, struct rq_layout_skin *skin);
/* Its own picture's PNG bytes as read (NULL without one); they live as long as the layout. */
const uint8_t *rq_layout_own_picture(const struct rq_layout *l, size_t *size);
/* Its floor tile k and its prop k, as rq_layout_skin_floor and rq_layout_skin_prop give RQ MOD's. */
bool rq_layout_own_floor(const struct rq_layout *l, int k, struct rq_layout_tile_info *out);
bool rq_layout_own_prop(const struct rq_layout *l, int k, struct rq_layout_prop_info *out);

/* The squares of a layout's skin's picture the room is drawn with, each with what takes it
 * ("floors.moss", "walls.middle", "top", "props.door"; a square two things take is given once for
 * each), on RQ MOD's skins as on a skin file: how many there are; out (may be NULL) gets up to max. */
struct rq_layout_square {
	int col, row;
	char what[48];
};
int rq_layout_squares(const struct rq_layout *l, struct rq_layout_square *out, int max);

#endif /* RQ_LAYOUT_H */
