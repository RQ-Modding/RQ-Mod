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
};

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
void rq_glb_free(struct rq_glb *glb);
void rq_glb_report_free(struct rq_glb_report *report);

/* What model_load reads in the place of the .POL and the .amt: new on each call, freed by
 * pol_free and amt_free. The amt is NULL when no material has the game's specular or shadow
 * values. */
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

/* Decodes every picture the materials use, as the game decodes each at a model's load: a note in
 * the report (may be NULL) for each that does not, and their count. For the checks of a file
 * (Rance Browser's --check-model and its 3D tab); opening a file reads only the pictures' headers. */
int rq_glb_check_pictures(const struct rq_glb *glb, struct rq_glb_report *report);

struct rq_glb_info {
	int bones;          /* 0: a still model */
	bool skinned;       /* the bones are a skin's (else the nodes that move, or none) */
	int meshes;         /* the meshes drawn (the walk mesh apart) */
	int triangles;
	int materials;
	int pictures;       /* the pictures the file holds and the materials use */
	int animations;
	bool walk_mesh;
	float min[3], max[3];   /* the box around the points at rest, in metres */
};
void rq_glb_info(const struct rq_glb *glb, struct rq_glb_info *out);

#endif /* RQ_GLB_H */
