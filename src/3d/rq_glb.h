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
 * rq_glb: a model of a mod's own, from a glTF 2.0 file (a .glb, or a .gltf with its files beside
 * it), built into what model.c builds from the game's .POL, .amt and .MOT files, so the rest of
 * the 3D code draws it as one of the game's models. The file's values are taken as the engine's
 * own (y up, metres, a triangle's front counter-clockwise), as Rance Browser's export of a game
 * model writes them, so a game model exported and read back draws as the game's.
 *
 * An animations file (rq_glb_open_moves) gives a game model new moves instead: its bones are the
 * game model's, found in the file by their names, and only its animations are read.
 *
 * A room (rq_glb_open_room) is a model whose walk mesh is the floor the party walks on, with its
 * markers (the start, the exits, the spots) as the file's empties, checked by the game's rules.
 *
 * A walk mesh, in any file, is the mesh whose extras say rq_walk_mesh (as Rance Browser's export
 * writes), or one named "collision" (the engine's name for it, which Blender's export keeps when it
 * drops the extras), or in a room "walk". Its parts are joined into one mesh named "collision",
 * which the engine does not draw and makes the collider, its points closer than a millimetre welded
 * into one (the collider links two triangles only through shared points, and Blender's export
 * splits a point at each sharp edge), its triangles of no area left out.
 *
 * Opening a file checks all of it: every problem with its place, in plain words, as an error (the
 * file is refused) or a note (it loads, something is left out). No file access: the caller gives
 * the bytes, and a function that reads the files a .gltf names. Rance Browser keeps a copy
 * (src/core/3d/rq_glb.c and .h): change both together.
 */

#ifndef RQ_GLB_H
#define RQ_GLB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct pol;
struct amt;
struct mot;
struct cg;

/* The largest file, in bytes. */
#define RQ_GLB_MAX_FILE (64u * 1024 * 1024)
/* The most triangles in a model. */
#define RQ_GLB_MAX_TRIANGLES 200000
/* The most frames in an animation: 2 minutes at the game's 30 frames a second. */
#define RQ_GLB_MAX_FRAMES 3600
/* The most bone frames (frames times bones) in all the animations of a model together. */
#define RQ_GLB_MAX_BONE_FRAMES 1000000

struct rq_glb_problem {
	bool error;   /* the file is refused; else a note: it loads, with something left out */
	char *text;   /* UTF-8, with its place ("mesh Body, point 812: ...") */
	const char *what;   /* its kind, a fixed text: "rooms with no walk mesh" (RQ_GLB_NO_WALK)... */
};
/* The kind of the problem of a room's file without a walk mesh: not a room (Rance Browser reads such
 * a file as a model unless it is told it is a room). */
#define RQ_GLB_NO_WALK "rooms with no walk mesh"

struct rq_glb_report {
	struct rq_glb_problem *problems;
	int nproblems;
	int nerrors;
};

/* Reads a file a .gltf names (a buffer or a picture), by its path from the mod's folder ("models/
 * slime.bin"): its bytes (malloc'd, freed by the converter) and their size, or NULL with nothing
 * read. The caller refuses a path that leaves the mod's folder. */
typedef uint8_t *(*rq_glb_read_fn)(void *ctx, const char *path, size_t *size);

struct rq_glb;

/*
 * Reads and checks a glTF file: `data` (copied) of `size` bytes, `name` its path from the mod's
 * folder ("models/slime.glb"), `read` and `ctx` for the files a .gltf names (NULL: none). The
 * report (may be NULL) gets every problem; free it with rq_glb_report_free. NULL when the file
 * has an error.
 */
struct rq_glb *rq_glb_open(const void *data, size_t size, const char *name, rq_glb_read_fn read, void *ctx,
                           struct rq_glb_report *report);

/* A bone of the game model an animations file moves, as the model's .POL has it. */
struct rq_glb_bone {
	const char *name;   /* Shift-JIS, as the .POL names it */
	uint32_t id;        /* the .POL's id, which Rance Browser's export writes as rq_bone_id */
	int parent;         /* its parent's index in the list, or -1 */
	float pos[3];       /* the .POL's pos and rotq: model.c's inverse bind matrix is R(rotq) T(pos) */
	float rotq[4];
};

/* A game model's skeleton from its .POL, as rq_glb_open_moves takes it: in the .POL's order, each
 * name borrowed from pol, each parent found by its id (-1 for one the .POL lacks). *n gets the
 * count; free the list with free(). */
struct rq_glb_bone *rq_glb_pol_bones(const struct pol *pol, int *n);

/*
 * Reads and checks an animations file for a game model: its skeleton `bones` (nbones of them, in
 * the .POL's order). A bone is the file's node named as the game names it (rq_name, else its name;
 * its rq_bone_id where the names do not tell); a bone the file lacks keeps its place from its
 * parent bone, as at rest. Each animation turns and moves the model's points as the file's bones
 * move from the file's rest, which may differ from the model's (a note names a joint at another
 * place, about which the game's mesh then bends). The file's meshes
 * and pictures are left out. rq_glb_pol gives NULL; the animations are .MOTs for those bones in
 * their order. NULL when the file has an error: no animation, no bone of the model, a bone whose
 * size changes.
 */
struct rq_glb *rq_glb_open_moves(const void *data, size_t size, const char *name, rq_glb_read_fn read, void *ctx,
                                 const struct rq_glb_bone *bones, int nbones, struct rq_glb_report *report);
void rq_glb_free(struct rq_glb *glb);
void rq_glb_report_free(struct rq_glb_report *report);

/* What model_load reads in the place of the .POL and the .amt: new on each call, freed by
 * pol_free and amt_free. The amt is NULL when no material has the game's specular or shadow
 * values; both are NULL for an animations file. */
struct pol *rq_glb_pol(const struct rq_glb *glb);
struct amt *rq_glb_amt(const struct rq_glb *glb);

/* The file's animations, in the file's order; each is the game's .MOT for the model's bones (in
 * rq_glb_pol's order), sampled at 30 frames a second from its first key, with its texture frames
 * (.txa) when the file's extras give them. rq_glb_mot is new on each call, freed by mot_free; its
 * name is the animation's in Shift-JIS, as the game names a motion (two names that are one there
 * are told apart when the file is read). */
int rq_glb_animations(const struct rq_glb *glb);
const char *rq_glb_animation_name(const struct rq_glb *glb, int i);   /* UTF-8, as the file names it */
const char *rq_glb_animation_mot_name(const struct rq_glb *glb, int i);   /* Shift-JIS: rq_glb_mot's name */
int rq_glb_animation_frames(const struct rq_glb *glb, int i);
int rq_glb_animation_find(const struct rq_glb *glb, const char *name);   /* -1: none */
struct mot *rq_glb_mot(const struct rq_glb *glb, int i);

/* Adds an animation named `name` (the same in UTF-8 and Shift-JIS: ASCII) made of animation
 * `first`'s frames, then animation `then`'s (either -1 for none), as the game's object table plays
 * ranges of one motion: an object's idle, then its touch. Its index, or -1 when both are -1, the
 * name is one the file already has, or the two have different bones. */
int rq_glb_join(struct rq_glb *glb, const char *name, int first, int then);

/* The animation that plays one of the game's moments by default, moment as the game names its
 * motions ("taiki", "kougeki", "daikougeki", "damage", "aruki"): the animation named so, else the
 * first whose name ends in "_" and the moment ("gokiburi_taiki", as Rance Browser's export names a
 * game model's), in any ASCII case; -1 for none. *others (may be NULL) gets how many more end so,
 * which the default leaves aside. */
int rq_glb_animation_for(const struct rq_glb *glb, const char *moment, int *others);

/* A picture of the model by the name its material gives (rq_glb_pol's textures): a new 8-bit
 * RGBA cg the caller frees with cg_free, has_alpha as the material draws it. A picture that does
 * not decode comes back as a small one of the material's colour, with a warning in the log; NULL
 * only for a name the model does not have. */
struct cg *rq_glb_picture(const struct rq_glb *glb, const char *name);

/* Whether rq_glb_picture gives that picture an alpha channel, without decoding it: 1, 0, or -1 for
 * a name the model does not have. */
int rq_glb_picture_alpha(const struct rq_glb *glb, const char *name);

/* Decodes every picture the materials use, as the game decodes each at a model's load: a note in
 * the report (may be NULL) for each that does not, and their count. For the checks of a file
 * (Rance Browser's --check-model and its 3D tab); opening a file reads only the pictures' headers. */
int rq_glb_check_pictures(const struct rq_glb *glb, struct rq_glb_report *report);

/* A picture made when model.c loads it, in the place of an image's bytes: a room built from a layout
 * (rq_layout.h) draws the game's own pictures, read from the player's copy, and a light map made
 * from its cells, so the file holds no picture of its own. make gives a new 8-bit RGBA cg (NULL:
 * drawn in its material's colour) at each load and at rq_glb_check_pictures; done (may be NULL)
 * frees arg with the model, or when another maker takes the image. False when the file has no
 * image of that name. */
typedef struct cg *(*rq_glb_make_fn)(void *arg);
bool rq_glb_image_maker(struct rq_glb *glb, const char *image, rq_glb_make_fn make, void *arg,
                        void (*done)(void *arg));

/* An image of the file by its name there (a glTF image's name), as the file holds it or its maker
 * makes it: a new 8-bit RGBA cg, as decoded, before a material's use of it (no tint, its alpha as
 * the file gives it), or NULL for a name the file does not have or a picture that does not decode.
 * For a program that writes the file again with its pictures in it (Rance Browser's export of a room
 * built from a layout, for Blender); the game never calls it. */
struct cg *rq_glb_image(const struct rq_glb *glb, const char *image);

struct rq_glb_info {
	int bones;          /* 0: a still model; an animations file: the game model's */
	int moved;          /* an animations file: the game model's bones it names (the rest held) */
	bool skinned;       /* the bones are a skin's (else the nodes that move, or none) */
	int meshes;         /* the meshes drawn (the walk mesh apart) */
	int triangles;
	int materials;
	int pictures;       /* the pictures the file holds and the materials use */
	int animations;
	bool walk_mesh;
	float min[3], max[3];   /* the box around the points at rest, in metres */
	/* the walk mesh as the engine takes it: its triangles and points, the file's points welded
	 * into others, and its triangles of no area left out */
	int walk_triangles, walk_points, walk_joined, walk_dropped;
	int floor;          /* a room: the cells whose centre is on the walk mesh */
};
void rq_glb_info(const struct rq_glb *glb, struct rq_glb_info *out);

/* ---- a room ---- */

/* A room's grid: 50 by 50 cells of 4 m. Cell { x, z } (x 0 west to 49 east, z 0 south to 49
 * north, as rq.dungeon.grid counts them) has its centre at x = 4x + 2, z = -(4z + 2) in the file
 * (y up); in Blender (z up), at X = 4x + 2, Y = 4z + 2: the room lies 0 to 200 m on X and Y. */
#define RQ_GLB_ROOM_CELLS 50
#define RQ_GLB_ROOM_SPOTS 25        /* the game's spots and wide spots */
#define RQ_GLB_ROOM_WIDE 5
#define RQ_GLB_WALK_TRIANGLES 65534 /* the collider stops the game at 65,535 */

struct rq_glb_mark {
	char name[64];      /* the empty's name (UTF-8), or the field that gave it ("spots[3]") */
	int x, z;           /* its cell */
	bool empty;         /* the file's empty (the messages say so) */
};

/* A room's markers: its start, an exit a side, its spots and its wide spots. */
struct rq_glb_marks {
	bool has_start;
	struct rq_glb_mark start;
	char facing;                  /* the start's: 'N', 'E', 'S' or 'W' */
	bool has_exit[4];             /* N, S, E, W */
	struct rq_glb_mark exits[4];
	int nspots, nwide;
	struct rq_glb_mark *spots, *wide;
};

/*
 * Reads and checks a room's file, as rq_glb_open: its walk mesh is required, and must be floor the
 * game can walk on (each triangle facing up and not standing, every point inside the room's
 * square and above 0, under RQ_GLB_WALK_TRIANGLES triangles, no two over each other); its markers
 * are its empties (nodes with no mesh): "start", or "start.N", ".E", ".S", ".W" for the way the
 * party faces (south by default, as the game's), "exit.N", "exit.S", "exit.E", "exit.W", and
 * names that begin with "spot" or "wide", in any case, each with Blender's ".001" after it, each
 * the cell under it. Its drawn meshes have no outline unless their extras give rq_edge, as the
 * game's rooms. Its animations are left out.
 */
struct rq_glb *rq_glb_open_room(const void *data, size_t size, const char *name, rq_glb_read_fn read, void *ctx,
                                struct rq_glb_report *report);

/* The markers of a room's file, as rq_glb_open_room read them (spots and wide spots in the order of
 * their names); NULL for a file not opened as a room. */
const struct rq_glb_marks *rq_glb_room_marks(const struct rq_glb *glb);

/*
 * Checks a room's markers (the file's, or the ones a mod gives in their place) against its walk
 * mesh, by the game's rules: a start; at most RQ_GLB_ROOM_SPOTS spots and RQ_GLB_ROOM_WIDE wide
 * spots; one marker a cell; each marker's cell on the walk mesh and reached from the start over
 * its triangles, and the cell an exit's arrival takes (the cell beside it toward the room) too.
 * Notes: a room with no exit, floor the start does not reach. The report (may be NULL) gets the
 * problems; *floor and *reached (may be NULL) the cells on the walk mesh and those of them the
 * start reaches. The number of errors.
 */
int rq_glb_room_check(const struct rq_glb *glb, const struct rq_glb_marks *marks, struct rq_glb_report *report,
                      int *floor, int *reached);

/* A room's cells as rq_glb_room_check sees them, for a view of the room (Rance Browser's): each of
 * the 50 by 50 (cells[x + 50 z]) RQ_GLB_CELL_OFF when its centre is over no walk triangle, else
 * RQ_GLB_CELL_REACHED when the start of marks (NULL: the file's) reaches it over the walk mesh and
 * RQ_GLB_CELL_FLOOR when it does not (every floor cell, with no start on the floor); height (may be
 * NULL) the walk mesh's height at each floor cell's centre, 0 off it. False for a file not opened
 * as a room. */
enum { RQ_GLB_CELL_OFF, RQ_GLB_CELL_FLOOR, RQ_GLB_CELL_REACHED };
bool rq_glb_room_cells(const struct rq_glb *glb, const struct rq_glb_marks *marks, uint8_t *cells, float *height);

/* A fight as CBattleMode sets it (InitCamera, InitProjection, CMonsterList::Align), in a file's
 * space (glTF's, the game's z turned over): the camera RQ_GLB_FIGHT_CAMERA_Y up and
 * RQ_GLB_FIGHT_CAMERA_Z in front of the middle place, looking toward -z and RQ_GLB_FIGHT_PITCH
 * degrees down, its view ending at RQ_GLB_FIGHT_FAR metres; the monsters' five places at 0 m, x and
 * z in rq_glb_fight_places (the front three at z 0, the back two 1 m further). */
#define RQ_GLB_FIGHT_CAMERA_Y 0.7f
#define RQ_GLB_FIGHT_CAMERA_Z 3.4f
#define RQ_GLB_FIGHT_PITCH 4.8f
#define RQ_GLB_FIGHT_FAR 50.f
#define RQ_GLB_FIGHT_PLACES 5
extern const float rq_glb_fight_places[RQ_GLB_FIGHT_PLACES][2];

/*
 * Checks a file as a fight background (rq.battle.background), by the fight's camera and places:
 * an error when every point lies behind the camera (a fight shows none of it); notes for each place
 * with no floor within 0.5 m of 0 m under it (floor, may be NULL, gets for each place whether it has
 * one), for the triangles wholly past the view's end, and for bones and animations, which a
 * background does not play. The report (may be NULL) gets the problems. The number of errors.
 */
int rq_glb_background_check(const struct rq_glb *glb, struct rq_glb_report *report,
                            bool floor[RQ_GLB_FIGHT_PLACES]);

#endif /* RQ_GLB_H */
