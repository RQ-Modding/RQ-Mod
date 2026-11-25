/* Copyright (C) 2026 Rance Quest modding fork
 *
 * Models of a mod's own. The 3D code (3d/model.c) asks RE_mod_model for each model it loads and
 * builds the one a mod gave from its glTF file (3d/rq_glb.h) in the place of the game's files. A
 * mod's model loads from a folder marked "\*g<number>\", which no game model has, so a game model
 * costs one look for the mark.
 */

#ifdef RQ_MODLOADER

#include <stddef.h>
#include <string.h>

#include "3d/3d_internal.h"
#include "3d/rq_glb.h"

struct rq_glb *RE_mod_model(const char *path)
{
	if (!path || !strstr(path, "\\*g"))
		return NULL;
	/* no call registers a model yet */
	return NULL;
}

#endif /* RQ_MODLOADER */
