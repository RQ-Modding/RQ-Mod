/* Copyright (C) 2019 Nunuhara Cabbage <nunuhara@haniwa.technology>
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

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#include "system4.h"
#include "system4/cg.h"

#include "asset_manager.h"
#include "cJSON.h"
#include "gfx/gfx.h"
#include "json.h"
#include "modloader.h"
#include "queue.h"
#include "scene.h"
#include "xsystem4.h"
#include "profile.h"

static int id_counter = 0;

bool scene_is_dirty = true;

static TAILQ_HEAD(listhead, sprite) sprite_list = TAILQ_HEAD_INITIALIZER(sprite_list);

static Texture wp = {0};

void scene_register_sprite(struct sprite *sp)
{
	if (sp->in_scene)
		return;

	if (!sp->id)
		sp->id = ++id_counter;

	struct sprite *p;
	TAILQ_FOREACH(p, &sprite_list, entry) {
		if (p->z == sp->z) {
			if (p->z2 > sp->z2) {
				TAILQ_INSERT_BEFORE(p, sp, entry);
				sp->in_scene = true;
				return;
			}
		} else if (p->z > sp->z) {
			TAILQ_INSERT_BEFORE(p, sp, entry);
			sp->in_scene = true;
			return;
		}
	}
	TAILQ_INSERT_TAIL(&sprite_list, sp, entry);
	sp->in_scene = true;
	scene_dirty();
}

void scene_unregister_sprite(struct sprite *sp)
{
	if (!sp->in_scene)
		return;
	TAILQ_REMOVE(&sprite_list, sp, entry);
	sp->in_scene = false;
	scene_dirty();
}

bool scene_render_hd(void *key)
{
	if (!gfx_hd_begin(key))
		return false;
	scene_render();
	gfx_hd_end(true);
	return true;
}

void scene_render_split(int z, void (*mid)(void))
{
	bool mid_done = !mid;
	// RQ MOD (2.87.0): in the wide frame's pass the game's sprites and its wallpaper are drawn
	// through its 4:3 middle, cut at its edges as before; RQ MOD's own sprites and the HUD (mid, and
	// what the frame draws after the scene) through the whole frame. A game sprite drawn wider (the
	// 3D view, a sprite a mod names) asks for the whole frame itself (sprite.c). A game sprite a
	// mod names in free (2.88.0) is drawn through the whole frame where it is, as a mod's.
	bool wide = gfx_wide_pass(NULL, NULL);
	rq_prof_begin(RQ_PROF_SCENE);
	// RQ MOD (2.67.0): a scene drawn outside the 3D's two passes is shown as before.
	gfx_layer_scene_drawn();
	gfx_wide_through(false);
	gfx_clear();
	if (wp.handle) {
		Rectangle r = RECT(0, 0, wp.w, wp.h);
		gfx_render_texture(&wp, &r);
	}

	struct sprite *sp;
	TAILQ_FOREACH(sp, &sprite_list, entry) {
		if (!mid_done && sp->z >= z) {
			gfx_wide_through(true);
			mid();
			mid_done = true;
		}
		if (wide)
			gfx_wide_through(rq_sprite_is_mod(sp) || sprite_wide_free(sp));
		if (sp->render)
			sp->render(sp);
		else
			WARNING("sprite in scene without render function");
	}
	gfx_wide_through(true);
	if (!mid_done)
		mid();
	rq_prof_end(RQ_PROF_SCENE);
}

void scene_render(void)
{
	scene_render_split(0, NULL);
}

int scene_set_wp(int cg_no) {
	if (!cg_no) {
		gfx_delete_texture(&wp);
		scene_dirty();
		return 1;
	}

	struct cg *cg = asset_cg_load(cg_no);
	if (!cg)
		return 0;

	gfx_delete_texture(&wp);
	gfx_init_texture_with_cg(&wp, cg);
	cg_free(cg);
	scene_dirty();
	return 1;
}

int scene_set_wp_color(int r, int g, int b)
{
	gfx_set_clear_color(r, g, b, 255);
	scene_dirty();
	return 1;
}

int scene_set_wp_texture(Texture *tex)
{
	gfx_delete_texture(&wp);
	gfx_init_texture_rgb(&wp, tex->w, tex->h, (SDL_Color){ 0, 0, 0, 255 });
	gfx_copy(&wp, 0, 0, tex, 0, 0, tex->w, tex->h);

	scene_dirty();
	return 1;
}

/*
 * RQ MOD (2.69.0): the same place again took the sprite out of the scene and put it back, which
 * marked the scene changed and moved the sprite after the others of its place. When it is already
 * there (or out of the scene), nothing changes and no frame is asked for; Rance Quest sets its
 * menus' sprites again on every update.
 */
static bool scene_sprite_placed(struct sprite *sp, int z, int z2)
{
	struct sprite *next;
	if (sp->z != z || sp->z2 != z2)
		return false;
	if (!sp->in_scene)
		return true;
	next = TAILQ_NEXT(sp, entry);
	return !next || next->z > z || (next->z == z && next->z2 > z2);
}

void scene_set_sprite_z(struct sprite *sp, int z)
{
	if (scene_sprite_placed(sp, z, sp->z2))
		return;
	sp->z = z;
	if (sp->in_scene) {
		scene_unregister_sprite(sp);
		scene_register_sprite(sp);
	}
}

void scene_set_sprite_z2(struct sprite *sp, int z, int z2)
{
	if (scene_sprite_placed(sp, z, z2))
		return;
	sp->z = z;
	sp->z2 = z2;
	if (sp->in_scene) {
		scene_unregister_sprite(sp);
		scene_register_sprite(sp);
	}
}

void scene_print(void)
{
	struct sprite *p;
	TAILQ_FOREACH(p, &sprite_list, entry) {
		cJSON *json = p->to_json ? p->to_json(p, false) : scene_sprite_to_json(p, false);
		char *text = cJSON_Print(json);
		sys_message("%s\n", text);
		free(text);
		cJSON_Delete(json);
	}
}

cJSON *scene_to_json(bool verbose)
{
	cJSON *ar = cJSON_CreateArray();
	struct sprite *p;
	TAILQ_FOREACH(p, &sprite_list, entry) {
		cJSON *sprite = p->to_json ? p->to_json(p, verbose) : scene_sprite_to_json(p, verbose);
		cJSON_AddItemToArray(ar, sprite);
	}
	return ar;
}

void scene_for_each_sprite(void (*fn)(struct sprite *sp, void *data), void *data)
{
	struct sprite *sp;
	if (!fn)
		return;
	TAILQ_FOREACH(sp, &sprite_list, entry)
		fn(sp, data);
}

struct sprite *scene_get(int id)
{
	struct sprite *p;
	TAILQ_FOREACH(p, &sprite_list, entry) {
		if (p->id == id)
			return p;
	}
	return NULL;
}
