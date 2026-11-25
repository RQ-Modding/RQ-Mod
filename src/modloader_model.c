/* Copyright (C) 2026 Rance Quest modding fork
 *
 * Models of a mod's own (2.73.0). rq.monster.model's `file` (lua/monster.lua) reads and checks a
 * glTF file of the mod's folder when it is called (model_file_stage), then gives it an entry of the
 * game's model table (model_file_commit, hll/MonsterInfo.c), whose folder is marked
 * "*g<number>\<name>". rq.dungeon.look's (lua/quests.lua) gives a look of the map's objects a row of
 * the game's object table, named so under the objects' folder (model_file_look). The 3D code
 * (3d/model.c) asks RE_mod_model for each model it loads and builds the one marked so from the file
 * (3d/rq_glb.h) in the place of the game's files. No game model has the mark, so a game model costs
 * one look for it.
 */

#ifdef RQ_MODLOADER

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#include "lua.h"
#include "lauxlib.h"

#include "system4.h"

#include "3d/3d_internal.h"
#include "3d/rq_glb.h"
#include "modloader.h"
#include "modloader_priv.h"

#define MODEL0 100000u

/* A model a mod gave by its file, by its entry's number in the model table or its look's number. */
struct file_model {
	unsigned no;          /* 100000 + the entry's place; a look's, 10000 to 19999 */
	char *stem;           /* the folder's last part: "*g<no>\<stem>" */
	char *file;           /* the path the mod gave, UTF-8 */
	size_t bytes;         /* the bytes read: the file and the files a .gltf names */
	struct rq_glb *glb;
};
static struct file_model *g_models;
static int g_nmodels;

/* The file model_file_stage read last, until model_file_commit takes it or another stage. */
static struct file_model g_staged;

static void free_model(struct file_model *m)
{
	free(m->stem);
	free(m->file);
	rq_glb_free(m->glb);
	memset(m, 0, sizeof *m);
}

struct rq_glb *RE_mod_model(const char *path)
{
	const char *mark = path ? strstr(path, "\\*g") : NULL;
	const char *p;
	unsigned no = 0;
	int digits = 0;

	if (!mark)
		return NULL;
	for (p = mark + 3; *p >= '0' && *p <= '9' && digits < 9; p++, digits++)
		no = no * 10 + (unsigned)(*p - '0');
	if (!digits || *p != '\\')
		return NULL;
	for (int i = 0; i < g_nmodels; i++) {
		if (g_models[i].no == no && !strcmp(p + 1, g_models[i].stem))
			return g_models[i].glb;
	}
	return NULL;
}

void rq_model_stats(int *count, size_t *bytes)
{
	size_t total = 0;
	for (int i = 0; i < g_nmodels; i++)
		total += g_models[i].bytes;
	*count = g_nmodels;
	*bytes = total;
}

/* The name the game loads the model numbered `no` under, from its folder: a monster's under the
 * model table's folder, a look's (a number under MODEL0, rq.dungeon.look) under the map objects'. */
static void model_key(char *out, size_t n, unsigned no, const char *stem)
{
	snprintf(out, n, "Data\\PolyData\\%s\\*g%u\\%s", no >= MODEL0 ? "Chara" : "Etc", no, stem);
}

/* ---- reading ---- */

struct read_ctx {
	lua_State *L;
	size_t bytes;
};

/* The whole file, at most RQ_GLB_MAX_FILE bytes; *too_big is set past that (nothing read). */
static uint8_t *read_whole(const char *full, size_t *size, bool *too_big, double *mb)
{
	FILE *f = rq_fopen(full, "rb");
	long long len = -1;
	uint8_t *data = NULL;

	*too_big = false;
	if (!f)
		return NULL;
	if (!_fseeki64(f, 0, SEEK_END))
		len = _ftelli64(f);
	if (len >= 0 && len > (long long)RQ_GLB_MAX_FILE) {
		*too_big = true;
		*mb = (double)len / 1048576.0;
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

/* A file a .gltf names, by its path from the mod's folder (the converter refused one that leaves
 * the .gltf's folder; the sandbox refuses one outside the mod's). */
static uint8_t *read_beside(void *ctx, const char *path, size_t *size)
{
	struct read_ctx *c = ctx;
	char full[RQ_PATH_MAX];
	bool too_big;
	double mb;
	uint8_t *data;

	if (!rq_sandbox_resolve(c->L, path, full, (int)sizeof full))
		return NULL;
	data = read_whole(full, size, &too_big, &mb);
	if (data)
		c->bytes += *size;
	return data;
}

/* The file's name without its folder and extension, in letters, digits, "_" and "-" (the game
 * loads the model under it). */
static char *file_stem(const char *rel)
{
	const char *s0 = strrchr(rel, '/'), *s1 = strrchr(rel, '\\');
	const char *base = s0 && (!s1 || s0 > s1) ? s0 + 1 : s1 ? s1 + 1 : rel;
	const char *dot = strrchr(base, '.');
	size_t n = dot && dot > base ? (size_t)(dot - base) : strlen(base);
	char *out;

	if (n > 48)
		n = 48;
	out = xmalloc(n + 6);
	for (size_t i = 0; i < n; i++) {
		char c = base[i];
		bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
		out[i] = ok ? c : '_';
	}
	out[n] = '\0';
	if (!n)
		strcpy(out, "model");
	return out;
}

/* model_file_stage(file, who) -> a table of what the file holds, or nil and the error's text.
 * Reads and checks the file; every problem goes to the log, the first errors to the text. The file
 * waits for model_file_commit (a new stage drops one that waits). The table: animations (their
 * names in the file's order), frames (each one's count), defaults (moment -> the animation's place,
 * 1 on: idle, attack, big_attack, damage, and the figure's walk), notes (how many). */
static int l_model_file_stage(lua_State *L)
{
	const char *rel = luaL_checkstring(L, 1);
	const char *who = luaL_checkstring(L, 2);
	char full[RQ_PATH_MAX];
	struct read_ctx ctx = { L, 0 };
	struct rq_glb_report rep = { 0 };
	struct rq_glb *glb;
	uint8_t *data;
	size_t size = 0;
	bool too_big;
	double mb = 0;
	uint64_t t0 = SDL_GetPerformanceCounter();

	free_model(&g_staged);
	if (!rq_sandbox_resolve(L, rel, full, (int)sizeof full)) {
		lua_pushnil(L);
		lua_pushfstring(L, "%s: file '%s' is not inside the mod folder", who, rel);
		return 2;
	}
	data = read_whole(full, &size, &too_big, &mb);
	uint64_t t_read = SDL_GetPerformanceCounter();
	if (!data) {
		FILE *f;
		lua_pushnil(L);
		if (too_big) {
			char text[64];
			snprintf(text, sizeof text, "%.1f MB", mb);
			lua_pushfstring(L, "%s: %s: the file is %s: the most is %d MB", who, rel, text,
			                (int)(RQ_GLB_MAX_FILE / 1048576u));
		} else if ((f = rq_fopen(full, "rb"))) {
			fclose(f);
			lua_pushfstring(L, "%s: file '%s' cannot be read", who, rel);
		} else {
			lua_pushfstring(L, "%s: file '%s' not found in the mod folder", who, rel);
		}
		return 2;
	}
	ctx.bytes = size;
	glb = rq_glb_open(data, size, rel, read_beside, &ctx, &rep);
	free(data);
	for (int i = 0; i < rep.nproblems; i++)
		rq_log("model: %s: %s: %s: %s", who, rel, rep.problems[i].error ? "error" : "note", rep.problems[i].text);
	if (!glb) {
		luaL_Buffer b;
		int shown = 0, errors = 0;
		for (int i = 0; i < rep.nproblems; i++)
			errors += rep.problems[i].error;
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

	struct rq_glb_info info;
	int notes = 0, n = rq_glb_animations(glb);
	for (int i = 0; i < rep.nproblems; i++)
		notes += !rep.problems[i].error;
	rq_glb_report_free(&rep);
	rq_glb_info(glb, &info);
	g_staged.glb = glb;
	g_staged.file = xstrdup(rel);
	g_staged.stem = file_stem(rel);
	g_staged.bytes = ctx.bytes;
	{
		/* the whole call, and the part spent reading the file from the disk (a file's first read
		 * after it was written or copied can take several times its check) */
		char ms[32], disk[32];
		double freq = (double)SDL_GetPerformanceFrequency();
		snprintf(ms, sizeof ms, "%.1f", (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / freq);
		snprintf(disk, sizeof disk, "%.1f", (double)(t_read - t0) * 1000.0 / freq);
		rq_log("model: %s: %s read in %s ms (%s of them reading the file): %d bones, %d meshes, %d triangles, "
		       "%d pictures, %d animations, %d notes", who, rel, ms, disk, info.bones, info.meshes, info.triangles,
		       info.pictures, n, notes);
	}

	lua_createtable(L, 0, 4);
	lua_createtable(L, n, 0);
	for (int i = 0; i < n; i++) {
		lua_pushstring(L, rq_glb_animation_name(glb, i));
		lua_rawseti(L, -2, i + 1);
	}
	lua_setfield(L, -2, "animations");
	lua_createtable(L, n, 0);
	for (int i = 0; i < n; i++) {
		lua_pushinteger(L, rq_glb_animation_frames(glb, i));
		lua_rawseti(L, -2, i + 1);
	}
	lua_setfield(L, -2, "frames");
	{
		static const char *const moments[5][2] = {
			{ "idle", "taiki" }, { "attack", "kougeki" }, { "big_attack", "daikougeki" }, { "damage", "damage" },
			{ "walk", "aruki" },
		};
		lua_createtable(L, 0, 5);
		for (int k = 0; k < 5; k++) {
			int at = rq_glb_animation_for(glb, moments[k][1], NULL);
			if (at < 0)
				continue;
			lua_pushinteger(L, at + 1);
			lua_setfield(L, -2, moments[k][0]);
		}
		lua_setfield(L, -2, "defaults");
	}
	lua_pushinteger(L, notes);
	lua_setfield(L, -2, "notes");
	return 1;
}

static int find_model(unsigned no)
{
	for (int i = 0; i < g_nmodels; i++) {
		if (g_models[i].no == no)
			return i;
	}
	return -1;
}

/* The model numbered `no` no longer draws its old file: the plugins load it again at its next
 * load, and the old file is let go. */
static void drop_model(int i)
{
	char key[RQ_PATH_MAX];
	model_key(key, sizeof key, g_models[i].no, g_models[i].stem);
	rq_reign_model_changed(key);
	free_model(&g_models[i]);
	g_models[i] = g_models[--g_nmodels];
}

/* model_file_commit(slot, base, scale, x, y, z, motions, who[, figure]) -> the entry's index, or
 * nil. The staged file becomes the model: motions maps the motions 0, 1, 2 and 4 to its animations
 * (1 on). slot -1 adds an entry, else changes that one, as model_derive. The log names the
 * animation each moment plays: a monster's four, or with figure (rq.dungeon.figure, 2.73.0) the
 * figure's idle (motion 0) and walk (1). */
static int l_model_file_commit(lua_State *L)
{
	int slot = (int)luaL_checkinteger(L, 1);
	int base = (int)luaL_checkinteger(L, 2);
	float scale = (float)luaL_checknumber(L, 3);
	float x = (float)luaL_checknumber(L, 4), y = (float)luaL_checknumber(L, 5), z = (float)luaL_checknumber(L, 6);
	const char *who = luaL_checkstring(L, 8);
	bool figure = lua_toboolean(L, 9);
	const char *motion[5] = { NULL };
	int frames[5] = { 0 };
	int index[5] = { -1, -1, -1, -1, -1 };
	int at, i;

	luaL_checktype(L, 7, LUA_TTABLE);
	if (!g_staged.glb)
		return 0;
	for (int s = 0; s < 5; s++) {
		lua_rawgeti(L, 7, s);
		if (lua_isinteger(L, -1)) {
			lua_Integer a = lua_tointeger(L, -1);
			if (a >= 1 && a <= rq_glb_animations(g_staged.glb)) {
				index[s] = (int)a - 1;
				motion[s] = rq_glb_animation_mot_name(g_staged.glb, index[s]);
				frames[s] = rq_glb_animation_frames(g_staged.glb, index[s]);
			}
		}
		lua_pop(L, 1);
	}
	at = rq_model_derive_file(slot, base, scale, x, y, z, g_staged.stem, motion, frames);
	if (at < 0)
		return 0;
	{
		static const char *const moment[5] = { "idle", "attack", "big attack", NULL, "damage" };
		static const char *const fig_moment[5] = { "idle", "walk", NULL, NULL, NULL };
		const char *const *names = figure ? fig_moment : moment;
		char plays[5][160];
		for (int s = 0; s < 5; s++) {
			plays[s][0] = 0;
			if (!names[s])
				continue;
			if (index[s] < 0)
				snprintf(plays[s], sizeof plays[s], "%s: the attack's", names[s]);
			else
				snprintf(plays[s], sizeof plays[s], "%s: \"%s\" (%d frames)", names[s],
				         rq_glb_animation_name(g_staged.glb, index[s]), frames[s]);
		}
		if (figure)
			rq_log("model: %s: %s is model %u on %u: %s, %s", who, g_staged.file, MODEL0 + (unsigned)at,
			       MODEL0 + (unsigned)base, plays[0], plays[1]);
		else
			rq_log("model: %s: %s is model %u on %u: %s, %s, %s, %s", who, g_staged.file, MODEL0 + (unsigned)at,
			       MODEL0 + (unsigned)base, plays[0], plays[1], plays[2], plays[4]);
	}
	if ((i = find_model(MODEL0 + (unsigned)at)) >= 0)
		drop_model(i);
	g_models = xrealloc(g_models, (size_t)(g_nmodels + 1) * sizeof *g_models);
	g_models[g_nmodels] = g_staged;
	g_models[g_nmodels].no = MODEL0 + (unsigned)at;
	g_nmodels++;
	memset(&g_staged, 0, sizeof g_staged);
	lua_pushinteger(L, at);
	return 1;
}

/* model_file_drop(no): the model numbered no draws no file of its own any more (a mod called again
 * without one). */
static int l_model_file_drop(lua_State *L)
{
	int i = find_model((unsigned)luaL_checkinteger(L, 1));
	if (i >= 0)
		drop_model(i);
	return 0;
}

/* model_file_look(no, idle, touch, who) -> the idle's and the touch's frames and the model's name, or
 * nil. The staged file becomes look number `no` (rq.dungeon.look, lua/quests.lua), which the game
 * loads as the map object "*g<no>\<stem>": with an idle or a touch (their places in the file, 1 on;
 * nil for none) it gets an animation of that name, the idle's frames then the touch's (rq_glb_join),
 * which the object table's row plays in ranges of one motion, as the game's rows play theirs. The
 * look's older file is let go. */
static int l_model_file_look(lua_State *L)
{
	unsigned no = (unsigned)luaL_checkinteger(L, 1);
	int idle = (int)luaL_optinteger(L, 2, 0) - 1;
	int touch = (int)luaL_optinteger(L, 3, 0) - 1;
	const char *who = luaL_checkstring(L, 4);
	char name[RQ_PATH_MAX], plays[2][160];
	int frames[2], i;

	if (!g_staged.glb || !no || no >= MODEL0)
		return 0;
	if (idle >= rq_glb_animations(g_staged.glb))
		idle = -1;
	if (touch >= rq_glb_animations(g_staged.glb))
		touch = -1;
	frames[0] = idle >= 0 ? rq_glb_animation_frames(g_staged.glb, idle) : 0;
	frames[1] = touch >= 0 ? rq_glb_animation_frames(g_staged.glb, touch) : 0;
	if (idle >= 0)
		snprintf(plays[0], sizeof plays[0], "idle: \"%s\" (%d frames)", rq_glb_animation_name(g_staged.glb, idle), frames[0]);
	else
		snprintf(plays[0], sizeof plays[0], "still");
	if (touch >= 0)
		snprintf(plays[1], sizeof plays[1], "touch: \"%s\" (%d frames)", rq_glb_animation_name(g_staged.glb, touch), frames[1]);
	else
		snprintf(plays[1], sizeof plays[1], "no touch");
	snprintf(name, sizeof name, "*g%u\\%s", no, g_staged.stem);
	if ((idle >= 0 || touch >= 0) && rq_glb_join(g_staged.glb, name, idle, touch) < 0) {
		rq_log("model: %s: %s: its animations cannot be joined as \"%s\"", who, g_staged.file, name);
		return 0;
	}
	rq_log("model: %s: %s is look %u: %s, %s", who, g_staged.file, no, plays[0], plays[1]);
	if ((i = find_model(no)) >= 0)
		drop_model(i);
	g_models = xrealloc(g_models, (size_t)(g_nmodels + 1) * sizeof *g_models);
	g_models[g_nmodels] = g_staged;
	g_models[g_nmodels].no = no;
	g_nmodels++;
	memset(&g_staged, 0, sizeof g_staged);
	lua_pushinteger(L, frames[0]);
	lua_pushinteger(L, frames[1]);
	lua_pushstring(L, name);
	return 3;
}

/* model_file_unstage(): the staged file is let go (a call that raises after reading it). */
static int l_model_file_unstage(lua_State *L)
{
	(void)L;
	free_model(&g_staged);
	return 0;
}

void rq_model_private(lua_State *L, int priv)
{
	lua_pushcfunction(L, l_model_file_stage);
	lua_setfield(L, priv, "model_file_stage");
	lua_pushcfunction(L, l_model_file_commit);
	lua_setfield(L, priv, "model_file_commit");
	lua_pushcfunction(L, l_model_file_drop);
	lua_setfield(L, priv, "model_file_drop");
	lua_pushcfunction(L, l_model_file_look);
	lua_setfield(L, priv, "model_file_look");
	lua_pushcfunction(L, l_model_file_unstage);
	lua_setfield(L, priv, "model_file_unstage");
}

#endif /* RQ_MODLOADER */
