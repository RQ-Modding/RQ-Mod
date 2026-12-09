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
 * A 3D effect of a mod's own (rq.battle.effect and play_effect, lua/effects.lua, 2.77.0).
 *
 * effect_stage reads and checks the effect file (3d/rq_effect.c) and effect_commit keeps it under a
 * key, "Data\Effect\*f<number>\<stem>", a new number at each commit. effect_play makes an instance
 * of the engine's particle effects (type 8) in the fight's plugin, as the game's own code would:
 * the plugin builds the effect under its key at its first play (its pictures decoded and given to
 * OpenGL, its models built) and keeps it in its effect cache while it lives, so a second play
 * builds nothing. The instance's target is the monster's instance (its places and bones), or the
 * instance itself put at the play's point; its motion runs from the effect's first frame to its
 * last at the game's 30 frames a second and its speed. Once the plugins' motions move on (the
 * game's update of its models each frame, or a BuildModel) the instances of the mod's effects that
 * reached their last frame are released (rq_effect_reap); effect_stop releases one before. A plugin
 * released takes its instances with it (rq_effect_plugin_gone).
 * Nothing runs while no effect plays.
 */

#ifdef RQ_MODLOADER

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>
#include <cglm/cglm.h>

#include "lua.h"
#include "lauxlib.h"

#include "system4.h"
#include "system4/hashtable.h"
#include "system4/utfsjis.h"

#include "3d/3d_internal.h"
#include "3d/rq_effect.h"
#include "3d/rq_glb.h"
#include "modloader.h"
#include "modloader_priv.h"
#include "reign.h"

/* The most effects playing at once, in every plugin. */
#define MAX_PLAYING 64

struct file_effect {
	char *key;
	char *file;
	struct rq_effect *e;
};
static struct file_effect *g_effects;
static int g_neffects;
static struct file_effect g_staged;
static unsigned g_next_no = 1;

struct playing {
	unsigned serial;
	int plugin;
	struct RE_plugin *p;
	int index;
	struct RE_instance *inst;
	const char *key;   /* the registry's */
};
static struct playing g_playing[MAX_PLAYING];
static int g_nplaying;
static unsigned g_next_serial = 1;

static void free_effect(struct file_effect *f)
{
	free(f->key);
	free(f->file);
	rq_effect_free(f->e);
	memset(f, 0, sizeof *f);
}

static int find_effect(const char *key)
{
	for (int i = 0; i < g_neffects; i++) {
		if (!strcmp(g_effects[i].key, key))
			return i;
	}
	return -1;
}

/* ---- reading ---- */

static lua_State *g_reading;

static uint8_t *read_whole(const char *full, size_t max, size_t *size, bool *too_big, double *kb)
{
	FILE *f = rq_fopen(full, "rb");
	long long len = -1;
	uint8_t *data = NULL;

	*too_big = false;
	if (!f)
		return NULL;
	if (!_fseeki64(f, 0, SEEK_END))
		len = _ftelli64(f);
	if (len >= 0 && len > (long long)max) {
		*too_big = true;
		*kb = (double)len / 1024.0;
	} else if (len >= 0 && !_fseeki64(f, 0, SEEK_SET)) {
		data = malloc(len ? (size_t)len : 1);
		if (data && fread(data, 1, (size_t)len, f) != (size_t)len) {
			free(data);
			data = NULL;
		}
	}
	fclose(f);
	if (data)
		*size = (size_t)len;
	return data;
}

/* A file the effect names (a picture, a model, a .gltf's files), by its path from the mod's folder;
 * the sandbox refuses one outside it. */
static void *effect_mod_file(void *ctx, const char *path, size_t *size, char *why, size_t why_len)
{
	char full[RQ_PATH_MAX];
	bool too_big;
	double kb = 0;
	uint8_t *data;
	FILE *f;

	(void)ctx;
	if (!g_reading || !rq_sandbox_resolve(g_reading, path, full, (int)sizeof full)) {
		if (why)
			snprintf(why, why_len, "it is not inside the mod folder");
		return NULL;
	}
	data = read_whole(full, RQ_GLB_MAX_FILE, size, &too_big, &kb);
	if (data || !why)
		return data;
	if (too_big)
		snprintf(why, why_len, "the file is %.1f MB: the most is %d MB", kb / 1024.0, (int)(RQ_GLB_MAX_FILE / 1048576u));
	else if ((f = rq_fopen(full, "rb")) != NULL) {
		fclose(f);
		snprintf(why, why_len, "the file cannot be read");
	} else {
		snprintf(why, why_len, "not found in the mod folder");
	}
	return NULL;
}

static const struct rq_effect_host HOST = { NULL, effect_mod_file };

/* effect_stage(file, who) -> a table of what the file holds, or nil and the error's text. Reads and
 * checks the file; every problem goes to the log, the first errors to the text. It waits for
 * effect_commit (a new stage drops one that waits). The table: objects, billboards, models, shakes,
 * particles, pictures, model_files, first, last (frames), bytes, play_bone, bones (the names), notes. */
static int l_effect_stage(lua_State *L)
{
	const char *rel = luaL_checkstring(L, 1);
	const char *who = luaL_checkstring(L, 2);
	char full[RQ_PATH_MAX];
	bool too_big;
	double kb = 0;
	size_t size = 0;
	uint8_t *data;
	FILE *f;
	uint64_t t0 = SDL_GetPerformanceCounter();

	free_effect(&g_staged);
	if (!rq_sandbox_resolve(L, rel, full, (int)sizeof full)) {
		lua_pushnil(L);
		lua_pushfstring(L, "%s: file '%s' is not inside the mod folder", who, rel);
		return 2;
	}
	data = read_whole(full, RQ_EFFECT_MAX_FILE, &size, &too_big, &kb);
	if (!data) {
		lua_pushnil(L);
		if (too_big) {
			char text[64];
			snprintf(text, sizeof text, "%.0f KB", kb);
			lua_pushfstring(L, "%s: %s: the file is %s: an effect file is at most %d KB", who, rel, text,
			                (int)(RQ_EFFECT_MAX_FILE / 1024u));
		} else if ((f = rq_fopen(full, "rb"))) {
			fclose(f);
			lua_pushfstring(L, "%s: file '%s' cannot be read", who, rel);
		} else {
			lua_pushfstring(L, "%s: file '%s' not found in the mod folder", who, rel);
		}
		return 2;
	}

	struct rq_glb_report rep = { 0 };
	g_reading = L;
	struct rq_effect *e = rq_effect_read(data, size, rel, &HOST, &rep);
	g_reading = NULL;
	free(data);

	luaL_Buffer b;
	int shown = 0, errors = 0, notes = 0;
	for (int i = 0; i < rep.nproblems; i++) {
		rq_log("effect: %s: %s: %s: %s", who, rel, rep.problems[i].error ? "error" : "note", rep.problems[i].text);
		errors += rep.problems[i].error;
		notes += !rep.problems[i].error;
	}
	if (!e) {
		lua_pushnil(L);
		luaL_buffinit(L, &b);
		luaL_addstring(&b, who);
		luaL_addstring(&b, ": ");
		luaL_addstring(&b, rel);
		luaL_addstring(&b, ": ");
		for (int i = 0; i < rep.nproblems && shown < 3; i++) {
			if (!rep.problems[i].error)
				continue;
			if (shown++)
				luaL_addstring(&b, "; ");
			luaL_addstring(&b, rep.problems[i].text);
		}
		if (!shown)
			luaL_addstring(&b, "the file cannot be read");
		if (errors > shown) {
			char more[96];
			snprintf(more, sizeof more, " (and %d more in rqmod.log)", errors - shown);
			luaL_addstring(&b, more);
		}
		luaL_pushresult(&b);
		rq_glb_report_free(&rep);
		return 2;
	}
	rq_glb_report_free(&rep);

	struct rq_effect_info info;
	rq_effect_info(e, &info);
	g_staged.e = e;
	g_staged.file = xstrdup(rel);
	rq_log("effect: %s: %s read in %.1f ms: %d objects (%d billboards, %d models, %d shakes), %d particles, "
	       "%d pictures and %d models (%.0f KB), frames %d to %d, %d notes", who, rel,
	       (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency(), info.objects,
	       info.billboards, info.models, info.shakes, info.particles, info.pictures, info.model_files,
	       (double)info.bytes / 1024.0, info.first, info.last, notes);

	lua_createtable(L, 0, 14);
	lua_pushinteger(L, info.objects);
	lua_setfield(L, -2, "objects");
	lua_pushinteger(L, info.billboards);
	lua_setfield(L, -2, "billboards");
	lua_pushinteger(L, info.models);
	lua_setfield(L, -2, "models");
	lua_pushinteger(L, info.shakes);
	lua_setfield(L, -2, "shakes");
	lua_pushinteger(L, info.particles);
	lua_setfield(L, -2, "particles");
	lua_pushinteger(L, info.pictures);
	lua_setfield(L, -2, "pictures");
	lua_pushinteger(L, info.model_files);
	lua_setfield(L, -2, "model_files");
	lua_pushinteger(L, info.first);
	lua_setfield(L, -2, "first");
	lua_pushinteger(L, info.last);
	lua_setfield(L, -2, "last");
	lua_pushinteger(L, (lua_Integer)info.bytes);
	lua_setfield(L, -2, "bytes");
	lua_pushboolean(L, info.play_bone);
	lua_setfield(L, -2, "play_bone");
	lua_createtable(L, info.bones, 0);
	for (int i = 0; i < info.bones; i++) {
		lua_pushstring(L, rq_effect_bone(e, i));
		lua_rawseti(L, -2, i + 1);
	}
	lua_setfield(L, -2, "bones");
	lua_pushinteger(L, notes);
	lua_setfield(L, -2, "notes");
	return 1;
}

/* effect_unstage(): drops the effect that waits. */
static int l_effect_unstage(lua_State *L)
{
	(void)L;
	free_effect(&g_staged);
	return 0;
}

/* The file's name without its folder and extension, in letters, digits, "_" and "-". */
static void file_stem(const char *rel, char *out, size_t n)
{
	const char *s0 = strrchr(rel, '/'), *s1 = strrchr(rel, '\\');
	const char *base = s0 && (!s1 || s0 > s1) ? s0 + 1 : s1 ? s1 + 1 : rel;
	const char *dot = strrchr(base, '.');
	size_t len = dot && dot > base ? (size_t)(dot - base) : strlen(base);
	if (len > 48)
		len = 48;
	if (len >= n)
		len = n - 1;
	for (size_t i = 0; i < len; i++) {
		char c = base[i];
		bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
		out[i] = ok ? c : '_';
	}
	out[len] = '\0';
	if (!len)
		snprintf(out, n, "effect");
}

/* effect_commit() -> the key the staged effect is kept under (a new one each time), or nil. */
static int l_effect_commit(lua_State *L)
{
	char stem[52], key[96];
	if (!g_staged.e)
		return 0;
	file_stem(g_staged.file, stem, sizeof stem);
	snprintf(key, sizeof key, "Data\\Effect\\*f%u\\%s", g_next_no++, stem);
	g_staged.key = xstrdup(key);
	g_effects = xrealloc(g_effects, (g_neffects + 1) * sizeof *g_effects);
	g_effects[g_neffects++] = g_staged;
	memset(&g_staged, 0, sizeof g_staged);
	lua_pushstring(L, key);
	return 1;
}

/* ---- playing ---- */

static struct RE_instance *live(const struct playing *pl)
{
	struct RE_plugin *p = RE_get_plugin(pl->plugin);
	if (!p || p != pl->p || pl->index >= p->nr_instances || p->instances[pl->index] != pl->inst)
		return NULL;
	return pl->inst;
}

static void take(int i)
{
	g_playing[i] = g_playing[--g_nplaying];
}

static void release(int i)
{
	if (live(&g_playing[i]))
		RE_release_instance(g_playing[i].p, g_playing[i].index);
	take(i);
}

static int find_playing(unsigned serial)
{
	for (int i = 0; i < g_nplaying; i++) {
		if (g_playing[i].serial == serial)
			return i;
	}
	return -1;
}

void rq_effect_reap(void)
{
	for (int i = g_nplaying - 1; i >= 0; i--) {
		struct RE_instance *inst = live(&g_playing[i]);
		if (!inst || !inst->motion || inst->motion->state == RE_MOTION_STATE_STOP)
			release(i);
	}
}

void rq_effect_plugin_gone(int plugin)
{
	for (int i = g_nplaying - 1; i >= 0; i--) {
		if (g_playing[i].plugin == plugin)
			take(i);
	}
}

struct cache_copy {
	struct hash_table *ht;
	const char *skip;
};

static void copy_slot(struct ht_slot *slot, void *data)
{
	struct cache_copy *c = data;
	if (strcmp(slot->key, c->skip))
		ht_put(c->ht, slot->key, slot->value);
}

/* The effect kept under key goes from each plugin's cache, its plays stopped. */
static void drop_from_plugins(const char *key)
{
	for (int i = g_nplaying - 1; i >= 0; i--) {
		if (!strcmp(g_playing[i].key, key))
			release(i);
	}
	for (int h = 0; h < RE_MAX_PLUGINS; h++) {
		struct RE_plugin *p = RE_get_plugin(h);
		struct pae *pae = p && p->effect_cache ? ht_get(p->effect_cache, key, NULL) : NULL;
		if (!pae)
			continue;
		struct cache_copy c = { ht_create(32), key };
		ht_foreach(p->effect_cache, copy_slot, &c);
		ht_free(p->effect_cache);
		p->effect_cache = c.ht;
		pae_free(pae);
		rq_log("effect: dropped %s from plugin %d", key, h);
	}
}

/* effect_drop(key): the effect goes, from the registry and from each plugin. */
static int l_effect_drop(lua_State *L)
{
	const char *key = luaL_checkstring(L, 1);
	int i = find_effect(key);
	drop_from_plugins(key);
	if (i >= 0) {
		free_effect(&g_effects[i]);
		g_effects[i] = g_effects[--g_neffects];
	}
	return 0;
}

/* effect_play(plugin, key, target, x, y, z[, bone]) -> serial, first, last, the bones the target's
 * model lacks (a text, or nil); or nil and why. target is the monster's instance, or -1 for the
 * point x, y, z (the game's axes: z away from the camera). */
static int l_effect_play(lua_State *L)
{
	int plugin = (int)luaL_checkinteger(L, 1);
	const char *key = luaL_checkstring(L, 2);
	int target = (int)luaL_checkinteger(L, 3);
	float x = (float)luaL_checknumber(L, 4), y = (float)luaL_checknumber(L, 5), z = (float)luaL_checknumber(L, 6);
	const char *bone = luaL_optstring(L, 7, NULL);
	struct RE_plugin *p = RE_get_plugin(plugin);
	int at = find_effect(key);
	struct RE_instance *tinst = NULL;

	if (at < 0)
		return luaL_error(L, "effect_play: no effect %s", key);
	if (!p) {
		lua_pushnil(L);
		lua_pushstring(L, "the fight has no 3D view");
		return 2;
	}
	if (target >= 0) {
		tinst = target < p->nr_instances ? p->instances[target] : NULL;
		if (!tinst) {
			lua_pushnil(L);
			lua_pushstring(L, "the monster has no 3D model");
			return 2;
		}
	}
	if (g_nplaying >= MAX_PLAYING) {
		lua_pushnil(L);
		lua_pushfstring(L, "%d effects play already", MAX_PLAYING);
		return 2;
	}
	if (!ht_get(p->effect_cache, key, NULL)) {
		char why[300] = "";
		uint64_t t0 = SDL_GetPerformanceCounter();
		struct pae *pae = rq_effect_pae(g_effects[at].e, p->aar, key, why, sizeof why);
		if (!pae) {
			rq_log("effect: %s (%s) not built: %s", key, g_effects[at].file, why);
			lua_pushnil(L);
			lua_pushstring(L, why);
			return 2;
		}
		ht_put(p->effect_cache, key, pae);
		rq_log("effect: %s (%s) built in plugin %d in %.1f ms", key, g_effects[at].file, plugin,
		       (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency());
	}
	int index = RE_create_instance(p);
	struct RE_instance *inst = index >= 0 && index < p->nr_instances ? p->instances[index] : NULL;
	if (!inst || !RE_instance_set_type(inst, RE_ITYPE_PARTICLE_EFFECT) || !RE_instance_load(inst, key) ||
	    !inst->effect || !inst->motion) {
		if (inst)
			RE_release_instance(p, index);
		lua_pushnil(L);
		lua_pushstring(L, "the engine made no instance of it");
		return 2;
	}
	inst->target[0] = tinst ? target : index;
	if (tinst) {
		glm_vec3_copy(tinst->pos, inst->pos);
	} else {
		inst->pos[0] = x;
		inst->pos[1] = y;
		inst->pos[2] = -z;
	}
	inst->local_transform_needs_update = true;
	if (bone && bone[0])
		inst->effect->rq_bone = rq_utf2sjis(bone, 0);
	inst->motion->current_frame = inst->motion->frame_begin;
	inst->motion->state = RE_MOTION_STATE_NOLOOP;

	struct playing *pl = &g_playing[g_nplaying++];
	pl->serial = g_next_serial++;
	pl->plugin = plugin;
	pl->p = p;
	pl->index = index;
	pl->inst = inst;
	pl->key = g_effects[at].key;

	lua_pushinteger(L, pl->serial);
	lua_pushinteger(L, (lua_Integer)inst->motion->frame_begin);
	lua_pushinteger(L, (lua_Integer)inst->motion->frame_end);

	/* the bones its places name that the target's model lacks: they play at its place */
	luaL_Buffer b;
	int missing = 0;
	luaL_buffinit(L, &b);
	if (tinst) {
		const struct rq_effect *e = g_effects[at].e;
		for (int i = -1; ; i++) {
			const char *name = i < 0 ? bone : rq_effect_bone(e, i);
			if (i >= 0 && !name)
				break;
			if (!name || !name[0])
				continue;
			char *sjis = rq_utf2sjis(name, 0);
			bool has = RE_instance_get_bone_index(tinst, sjis) >= 0;
			free(sjis);
			if (has)
				continue;
			if (missing++)
				luaL_addstring(&b, ", ");
			luaL_addstring(&b, name);
		}
	}
	luaL_pushresult(&b);
	if (!missing) {
		lua_pop(L, 1);
		lua_pushnil(L);
	}
	return 4;
}

/* effect_frame(serial) -> the frame it is at while it plays, else nil. */
static int l_effect_frame(lua_State *L)
{
	int i = find_playing((unsigned)luaL_checkinteger(L, 1));
	struct RE_instance *inst = i >= 0 ? live(&g_playing[i]) : NULL;
	if (!inst || !inst->motion || inst->motion->state == RE_MOTION_STATE_STOP)
		return 0;
	lua_pushnumber(L, inst->motion->current_frame);
	return 1;
}

/* effect_stop(serial): its instance released now. */
static int l_effect_stop(lua_State *L)
{
	int i = find_playing((unsigned)luaL_checkinteger(L, 1));
	if (i >= 0)
		release(i);
	return 0;
}

/* effect_playing() -> how many effects play. */
static int l_effect_playing(lua_State *L)
{
	lua_pushinteger(L, g_nplaying);
	return 1;
}

/* effect_bones(plugin, instance) -> the bones of an instance's model (UTF-8), or nil. */
static int l_effect_bones(lua_State *L)
{
	struct RE_plugin *p = RE_get_plugin((int)luaL_checkinteger(L, 1));
	int index = (int)luaL_checkinteger(L, 2);
	struct RE_instance *inst = p && index >= 0 && index < p->nr_instances ? p->instances[index] : NULL;
	if (!inst || !inst->model)
		return 0;
	lua_createtable(L, inst->model->nr_bones, 0);
	for (int i = 0; i < inst->model->nr_bones; i++) {
		char *u = rq_sjis2utf(inst->model->bones[i].name, 0);
		lua_pushstring(L, u);
		free(u);
		lua_rawseti(L, -2, i + 1);
	}
	return 1;
}

void rq_effect_private(lua_State *L, int priv)
{
	lua_pushcfunction(L, l_effect_stage);
	lua_setfield(L, priv, "effect_stage");
	lua_pushcfunction(L, l_effect_unstage);
	lua_setfield(L, priv, "effect_unstage");
	lua_pushcfunction(L, l_effect_commit);
	lua_setfield(L, priv, "effect_commit");
	lua_pushcfunction(L, l_effect_drop);
	lua_setfield(L, priv, "effect_drop");
	lua_pushcfunction(L, l_effect_play);
	lua_setfield(L, priv, "effect_play");
	lua_pushcfunction(L, l_effect_frame);
	lua_setfield(L, priv, "effect_frame");
	lua_pushcfunction(L, l_effect_stop);
	lua_setfield(L, priv, "effect_stop");
	lua_pushcfunction(L, l_effect_playing);
	lua_setfield(L, priv, "effect_playing");
	lua_pushcfunction(L, l_effect_bones);
	lua_setfield(L, priv, "effect_bones");
}

#endif /* RQ_MODLOADER */
