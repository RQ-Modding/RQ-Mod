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
 * rq_effect: a 3D effect of a mod's own (rq.battle.effect), from a JSON file of English names,
 * built into the engine's particle effect (particle.c's struct pae) as the game's own .pae text
 * files are, so the 3D code plays and draws it as one of them. Its objects are pictures that face
 * the camera (billboards), models of the mod's (a glTF file each) and camera shakes; each takes
 * its frames, how many particles, how they move (fixed, in a straight line, emitted), from where
 * and to where (a point, a place from the effect's target, a bone of the target's model, a random
 * offset, or up to three of them added), their sizes, fades, turns, orbits and blending.
 *
 * Its places are in metres in the fight's space as the game's effects give them: x to the view's
 * right, y up, z away from the camera.
 *
 * Reading checks all of it: every problem with its place in the file, in plain words, as an error
 * (the file is refused) or a note. No file access: the caller gives the bytes, and a host that
 * reads the files it names, beside it. Rance Browser keeps a copy (src/core/3d/rq_effect.c and .h):
 * change both together.
 */

#ifndef RQ_EFFECT_H
#define RQ_EFFECT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rq_glb.h"

/* The largest effect file, in bytes. */
#define RQ_EFFECT_MAX_FILE (256u * 1024)
/* The most objects in an effect. */
#define RQ_EFFECT_MAX_OBJECTS 64
/* The most particles of an object, and of the whole effect. */
#define RQ_EFFECT_MAX_COUNT 1000
#define RQ_EFFECT_MAX_PARTICLES 2000
/* The last frame an effect plays: 2 minutes at the game's 30 frames a second. */
#define RQ_EFFECT_MAX_FRAMES 3600
/* The most files (pictures and models) an effect names, each read once, and pictures of an object. */
#define RQ_EFFECT_MAX_FILES 64
/* A picture's largest side, and the pixels of all its pictures together. */
#define RQ_EFFECT_PICTURE_SIDE 1024
#define RQ_EFFECT_MAX_PIXELS (16u * 1024 * 1024)

struct rq_effect;
struct pae;
struct archive;

/* What reads the files an effect names. */
struct rq_effect_host {
	void *ctx;
	/* a file of the mod's folder by its path there ("effects/spark.png", "/" between its parts): its
	 * bytes, which the reader frees with free(), or NULL with the reason in why (why may be NULL).
	 * NULL itself in a host with no mod's folder, which refuses an effect that names a file. */
	void *(*mod_file)(void *ctx, const char *path, size_t *size, char *why, size_t why_len);
};

/*
 * Reads and checks an effect file: `json` of `size` bytes, `name` its path from the mod's folder
 * ("effects/sparks.json"; the files it names are beside it). The report (may be NULL) gets every
 * problem (rq_glb_report_free frees it). NULL when the file has an error. The effect keeps its
 * pictures' bytes and its models, opened, until rq_effect_free.
 */
struct rq_effect *rq_effect_read(const void *json, size_t size, const char *name, const struct rq_effect_host *host,
                                 struct rq_glb_report *report);
void rq_effect_free(struct rq_effect *e);

struct rq_effect_info {
	int objects, billboards, models, shakes;
	int particles;      /* every object's count together */
	int pictures;       /* the picture files */
	int model_files;    /* the model files */
	int first, last;    /* the frames it plays, from first to last (30 a second) */
	size_t bytes;       /* the files' bytes it keeps */
	bool play_bone;     /* a place on "bone": "", the bone the play names */
	int bones;          /* the bones it names (rq_effect_bone) */
};
void rq_effect_info(const struct rq_effect *e, struct rq_effect_info *out);
/* The i-th bone it names, UTF-8, or NULL. */
const char *rq_effect_bone(const struct rq_effect *e, int i);

/*
 * The effect for the 3D code, as pae_load makes one from a game's .pae: each picture decoded and
 * given to OpenGL, each model object's model built from its file (model_load_glb), so it needs the
 * GL context. `path` is the name it is kept under (its models' folder). Freed with pae_free. NULL
 * when a picture cannot be decoded or a model built, why (may be NULL) saying which.
 */
struct pae *rq_effect_pae(const struct rq_effect *e, struct archive *aar, const char *path, char *why, size_t why_len);

#endif /* RQ_EFFECT_H */
