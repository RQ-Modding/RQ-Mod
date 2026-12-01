/* Copyright (C) 2026 Rance Quest modding fork
 *
 * Models of a mod's own (2.73.0). rq.monster.model's `file` (lua/monster.lua) reads and checks a
 * glTF file of the mod's folder when it is called (model_file_stage), then gives it an entry of the
 * game's model table (model_file_commit, hll/MonsterInfo.c), whose folder is marked
 * "*g<number>\<name>". rq.dungeon.look's (lua/quests.lua) gives a look of the map's objects a row of
 * the game's object table, named so under the objects' folder (model_file_look); rq.dungeon.room's
 * (2.74.0) gives a room of the mod's own a row of the game's map table, named so under the rooms'
 * folder, its walk mesh the floor the party walks on (model_file_room); its `layout` (2.75.0)
 * builds the room from a layout of cells in one of RQ MOD's skins (3d/rq_layout.h,
 * model_layout_stage) and reads what it built as a room's file. rq.battle.background's (2.76.0,
 * lua/backgrounds.lua) gives a fight background of the mod's own a row of the game's table of fight
 * backgrounds, named so under their folder (model_file_background). The 3D code
 * (3d/model.c) asks RE_mod_model for each model it loads and builds the one marked so from the file
 * (3d/rq_glb.h) in the place of the game's files. No game model has the mark, so a game model costs
 * one look for it.
 *
 * rq.monster.model's `animations` gives a game model new moves from a file (model_moves_stage reads
 * it against the base's skeleton, model_moves_commit gives it its entry), its folder marked
 * "*<number>\<base's folder>" as for textures of its own: the 3D code asks RE_mod_moves for the
 * model and puts the file's animations in its motion cache. With no such file, one look at a count.
 */

#ifdef RQ_MODLOADER

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#include "lua.h"
#include "lauxlib.h"

#include "system4.h"
#include "system4/archive.h"
#include "system4/cg.h"
#include "system4/utfsjis.h"

#include "3d/3d_internal.h"
#include "3d/rq_glb.h"
#include "3d/rq_layout.h"
#include "3d/rq_textures.h"
#include "modloader.h"
#include "modloader_priv.h"
#include "rq_pixels.h"

#define MODEL0 100000u
/* A room's numbers (rq.dungeon.room, 2.74.0): the map table's rows of the mods' rooms. */
#define ROOM_LO 30000u
#define ROOM_HI 49999u
/* A fight background's numbers (rq.battle.background, 2.76.0): the rows of the mods' backgrounds in
 * the game's table of fight backgrounds (its own 1 to 102). */
#define BG_LO 20000u
#define BG_HI 29999u

/* A model a mod gave by its file, by its entry's number in the model table or its look's number. */
struct file_model {
	unsigned no;          /* 100000 + the entry's place; a look's, 10000 to 19999; a fight background's, 20000
	                       * to 29999; a room's, 30000 to 49999 */
	char *stem;           /* the folder's last part: "*g<no>\<stem>" */
	char *file;           /* the path the mod gave, UTF-8 */
	size_t bytes;         /* the bytes read: the file and the files a .gltf names (a layout's: the room built) */
	struct rq_glb *glb;
	struct rq_layout *layout;   /* staged from a layout (model_layout_stage), until model_file_room */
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
	rq_layout_free(m->layout);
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

/* An animations file a mod gave a game model, by the number of the model's entry, which its
 * folder's mark carries. */
struct moves_file {
	unsigned no;          /* 100000 + the entry's place */
	char *file;           /* the path the mod gave, UTF-8 */
	char *folder;         /* the base's folder in the archive's terms, whose models a change reloads */
	size_t bytes;
	struct rq_glb *glb;
};
static struct moves_file *g_moves;
static int g_nmoves;
static struct moves_file g_moves_staged;

static void free_moves(struct moves_file *m)
{
	free(m->file);
	free(m->folder);
	rq_glb_free(m->glb);
	memset(m, 0, sizeof *m);
}

struct rq_glb *RE_mod_moves(const char *path)
{
	int no;

	if (!g_nmoves || !(no = rq_textures_mark(path)))
		return NULL;
	for (int i = 0; i < g_nmoves; i++) {
		if (g_moves[i].no == (unsigned)no)
			return g_moves[i].glb;
	}
	return NULL;
}

void rq_model_stats(int *count, size_t *bytes)
{
	size_t total = 0;
	for (int i = 0; i < g_nmodels; i++)
		total += g_models[i].bytes;
	for (int i = 0; i < g_nmoves; i++)
		total += g_moves[i].bytes;
	*count = g_nmodels + g_nmoves;
	*bytes = total;
}

/* The name the game loads the model numbered `no` under, from its folder: a monster's under the
 * model table's folder, a look's (rq.dungeon.look) under the map objects', a room's
 * (rq.dungeon.room) under the rooms', a fight background's (rq.battle.background) under the fight
 * backgrounds'. */
static void model_key(char *out, size_t n, unsigned no, const char *stem)
{
	const char *dir = no >= MODEL0 ? "Chara" : no >= ROOM_LO && no <= ROOM_HI ? "Map"
	                : no >= BG_LO && no <= BG_HI ? "BG" : "Etc";
	snprintf(out, n, "Data\\PolyData\\%s\\*g%u\\%s", dir, no, stem);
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

/* The file at rel in the mod's folder, read whole: its bytes, or NULL with nil and the error's text
 * pushed. */
static uint8_t *stage_read(lua_State *L, const char *rel, const char *who, size_t *size)
{
	char full[RQ_PATH_MAX];
	uint8_t *data;
	bool too_big;
	double mb = 0;
	FILE *f;

	if (!rq_sandbox_resolve(L, rel, full, (int)sizeof full)) {
		lua_pushnil(L);
		lua_pushfstring(L, "%s: file '%s' is not inside the mod folder", who, rel);
		return NULL;
	}
	data = read_whole(full, size, &too_big, &mb);
	if (data)
		return data;
	lua_pushnil(L);
	if (too_big) {
		char text[64];
		snprintf(text, sizeof text, "%.1f MB", mb);
		lua_pushfstring(L, "%s: %s: the file is %s: the most is %d MB", who, rel, text, (int)(RQ_GLB_MAX_FILE / 1048576u));
	} else if ((f = rq_fopen(full, "rb"))) {
		fclose(f);
		lua_pushfstring(L, "%s: file '%s' cannot be read", who, rel);
	} else {
		lua_pushfstring(L, "%s: file '%s' not found in the mod folder", who, rel);
	}
	return NULL;
}

/* Every problem of the report to the log; a refused file's first errors pushed after nil (2
 * results), else the count of its notes (0 results). */
static int stage_report(lua_State *L, const char *who, const char *rel, const struct rq_glb_report *rep, bool refused,
                        int *notes)
{
	luaL_Buffer b;
	int shown = 0, errors = 0;

	*notes = 0;
	for (int i = 0; i < rep->nproblems; i++) {
		rq_log("model: %s: %s: %s: %s", who, rel, rep->problems[i].error ? "error" : "note", rep->problems[i].text);
		errors += rep->problems[i].error;
		*notes += !rep->problems[i].error;
	}
	if (!refused)
		return 0;
	lua_pushnil(L);
	luaL_buffinit(L, &b);
	luaL_addstring(&b, who);
	luaL_addstring(&b, ": ");
	luaL_addstring(&b, rel);
	luaL_addstring(&b, ": ");
	for (int i = 0; i < rep->nproblems && shown < 3; i++) {
		if (!rep->problems[i].error)
			continue;
		if (shown++)
			luaL_addstring(&b, "; ");
		luaL_addstring(&b, rep->problems[i].text);
	}
	if (!shown)
		luaL_addstring(&b, "the file cannot be read");
	if (errors > shown) {
		char more[96];
		snprintf(more, sizeof more, " (and %d more in rqmod.log)", errors - shown);
		luaL_addstring(&b, more);
	}
	luaL_pushresult(&b);
	return 2;
}

/* The whole call's milliseconds since t0 and the part spent reading the file from the disk (a
 * file's first read after it was written or copied can take several times its check), as texts. */
static void stage_times(uint64_t t0, uint64_t disk_ticks, char ms[32], char disk[32])
{
	double freq = (double)SDL_GetPerformanceFrequency();
	snprintf(ms, 32, "%.1f", (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / freq);
	snprintf(disk, 32, "%.1f", (double)disk_ticks * 1000.0 / freq);
}

static void push_contents(lua_State *L, struct rq_glb *glb, int notes);
static void push_room_marks(lua_State *L, const struct rq_glb_marks *m);

/* model_file_stage(file, who[, "room"]) -> a table of what the file holds, or nil and the error's
 * text. Reads and checks the file (as a room's: rq_glb_open_room); every problem goes to the log,
 * the first errors to the text. The file waits for model_file_commit, model_file_look or
 * model_file_room (a new stage drops one that waits). The table: animations (their names in the
 * file's order), frames (each one's count), defaults (moment -> the animation's place, 1 on: idle,
 * attack, big_attack, damage, and the figure's walk), notes (how many); a room's, room (its
 * markers, as model_file_room takes them). */
static int l_model_file_stage(lua_State *L)
{
	const char *rel = luaL_checkstring(L, 1);
	const char *who = luaL_checkstring(L, 2);
	const char *kind = luaL_optstring(L, 3, "");
	bool room = !strcmp(kind, "room");
	struct read_ctx ctx = { L, 0 };
	struct rq_glb_report rep = { 0 };
	struct rq_glb *glb;
	uint8_t *data;
	size_t size = 0;
	int notes, r;
	uint64_t t0 = SDL_GetPerformanceCounter();

	free_model(&g_staged);
	data = stage_read(L, rel, who, &size);
	uint64_t t_read = SDL_GetPerformanceCounter();
	if (!data)
		return 2;
	ctx.bytes = size;
	glb = room ? rq_glb_open_room(data, size, rel, read_beside, &ctx, &rep)
	           : rq_glb_open(data, size, rel, read_beside, &ctx, &rep);
	free(data);
	r = stage_report(L, who, rel, &rep, !glb, &notes);
	rq_glb_report_free(&rep);
	if (!glb)
		return r;

	struct rq_glb_info info;
	int n = rq_glb_animations(glb);
	rq_glb_info(glb, &info);
	g_staged.glb = glb;
	g_staged.file = xstrdup(rel);
	g_staged.stem = file_stem(rel);
	g_staged.bytes = ctx.bytes;
	{
		char ms[32], disk[32];
		stage_times(t0, t_read - t0, ms, disk);
		if (room)
			rq_log("model: %s: %s read in %s ms (%s of them reading the file): %d meshes, %d triangles, %d pictures, "
			       "a walk mesh of %d triangles and %d points (%d points welded, %d triangles of no area left out), "
			       "%d floor cells, %d notes", who, rel, ms, disk, info.meshes, info.triangles, info.pictures,
			       info.walk_triangles, info.walk_points, info.walk_joined, info.walk_dropped, info.floor, notes);
		else
			rq_log("model: %s: %s read in %s ms (%s of them reading the file): %d bones, %d meshes, %d triangles, "
			       "%d pictures, %d animations, %d notes", who, rel, ms, disk, info.bones, info.meshes, info.triangles,
			       info.pictures, n, notes);
	}
	push_contents(L, glb, notes);
	if (room) {
		push_room_marks(L, rq_glb_room_marks(glb));
		lua_setfield(L, -2, "room");
	}
	return 1;
}

/* ---- a room built from a layout (rq.dungeon.room's layout, 2.75.0) ---- */

/* One of the game's pictures for a room built from a layout (rq_layout_attach): its file in
 * ReignData.red, with a mod's picture or colours on it (rq.image.texture) as a model's load takes
 * them, decoded when a model loads it, so nothing of it is kept between loads. */
static struct cg *layout_game_picture(void *ctx, const char *folder, const char *name)
{
	struct archive *aar = rq_reign_archive();
	struct archive_data *dfile;
	struct cg *cg;

	(void)ctx;
	if (!aar || !(dfile = RE_get_aar_entry(aar, folder, name, "")))
		return NULL;
	cg = RE_mod_texture(dfile, folder, name, COLOR_MAP);
	if (cg) {
		struct cg_metrics game;
		bool game_alpha = cg_get_metrics_data(dfile, &game) ? game.has_alpha : cg->metrics.has_alpha;
		struct cg *game_cg = game_alpha && !cg->metrics.has_alpha ? cg_load_data(dfile) : NULL;
		rq_pixels_game_alpha(cg, game_alpha, game_cg);
		cg_free(game_cg);
	} else {
		cg = cg_load_data(dfile);
	}
	archive_free_data(dfile);
	return cg;
}

/* Whether one of the game's pictures has an alpha channel, by its header: 1, 0, -1 when it is not in
 * ReignData.red. */
static int layout_game_alpha(void *ctx, const char *folder, const char *name)
{
	struct archive *aar = rq_reign_archive();
	struct archive_data *dfile;
	struct cg_metrics m;
	int r;

	(void)ctx;
	if (!aar || !(dfile = RE_get_aar_entry(aar, folder, name, "")))
		return -1;
	r = cg_get_metrics_data(dfile, &m) ? (m.has_alpha ? 1 : 0) : -1;
	archive_free_data(dfile);
	return r;
}

/* A skin's stock room's model, for the props the builder copies from it, with what its .opr says of
 * each mesh as model_load reads it (a torch's glow added to what is under it, not blended over it). */
static struct pol *layout_game_model(void *ctx, const char *folder)
{
	struct archive *aar = rq_reign_archive();
	struct archive_data *dfile;
	const char *stem = strrchr(folder, '\\');
	struct pol *pol;

	(void)ctx;
	if (!aar || !(dfile = RE_get_aar_entry(aar, folder, stem ? stem + 1 : folder, ".POL")))
		return NULL;
	pol = pol_parse(dfile->data, dfile->size);
	archive_free_data(dfile);
	if (pol && (dfile = RE_get_aar_entry(aar, folder, stem ? stem + 1 : folder, ".opr"))) {
		opr_load(dfile->data, dfile->size, pol);
		archive_free_data(dfile);
	}
	return pol;
}

static void layout_game_free_model(void *ctx, struct pol *pol)
{
	(void)ctx;
	pol_free(pol);
}

/* The mod whose layout builds (model_layout_stage), for a skin file of its own: the builder reads
 * the mod's files only while it builds. */
static lua_State *g_layout_mod;

/* A file of the mod's folder a skin file names (the skin file, its picture, its props' models), by
 * its path from the mod's folder; the sandbox refuses one outside it. */
static void *layout_mod_file(void *ctx, const char *path, size_t *size, char *why, size_t why_len)
{
	char full[RQ_PATH_MAX];
	bool too_big;
	double mb = 0;
	uint8_t *data;
	FILE *f;

	(void)ctx;
	if (!g_layout_mod || !rq_sandbox_resolve(g_layout_mod, path, full, (int)sizeof full)) {
		if (why)
			snprintf(why, why_len, "it is not inside the mod folder");
		return NULL;
	}
	data = read_whole(full, size, &too_big, &mb);
	if (data || !why)
		return data;
	if (too_big)
		snprintf(why, why_len, "the file is %.1f MB: the most is %d MB", mb, (int)(RQ_GLB_MAX_FILE / 1048576u));
	else if ((f = rq_fopen(full, "rb")) != NULL) {
		fclose(f);
		snprintf(why, why_len, "the file cannot be read");
	} else {
		snprintf(why, why_len, "not found in the mod folder");
	}
	return NULL;
}

static const struct rq_layout_game LAYOUT_GAME = {
	NULL, layout_game_picture, layout_game_alpha, layout_game_model, layout_game_free_model, layout_mod_file,
};

/* layout_skins() -> the skins a layout takes (rq.dungeon.skins): each { name, tileset, folder,
 * picture, model, installed, rough, water, sky, drop, stream, floors = { { name, pattern } }, props = { { name, type
 * ("mesh", "standing" or "tile"), scattered, width, faces, light, top } } }, installed whether the player's
 * ReignData.red has the skin's picture and, when some of its props are meshes, its stock room's
 * model. */
static int l_layout_skins(lua_State *L)
{
	struct archive *aar = rq_reign_archive();
	struct rq_layout_skin s;
	char path[512];
	int i;

	lua_newtable(L);
	for (i = 0; rq_layout_skin(i, &s); i++) {
		bool installed;
		int k;

		lua_createtable(L, 0, 8);
		lua_pushstring(L, s.name);
		lua_setfield(L, -2, "name");
		lua_pushinteger(L, s.kind);
		lua_setfield(L, -2, "tileset");
		lua_pushstring(L, s.folder);
		lua_setfield(L, -2, "folder");
		lua_pushstring(L, s.picture);
		lua_setfield(L, -2, "picture");
		lua_pushstring(L, s.model);
		lua_setfield(L, -2, "model");
		snprintf(path, sizeof path, "%s\\%s", s.folder, s.picture);
		installed = aar && archive_exists_by_name(aar, path, NULL);
		if (installed && s.mesh_props) {
			snprintf(path, sizeof path, "%s\\%s.POL", s.folder, s.model);
			installed = archive_exists_by_name(aar, path, NULL);
		}
		lua_pushboolean(L, installed);
		lua_setfield(L, -2, "installed");
		lua_pushboolean(L, s.rough);
		lua_setfield(L, -2, "rough");
		lua_pushboolean(L, s.water);
		lua_setfield(L, -2, "water");
		lua_pushboolean(L, s.sky);
		lua_setfield(L, -2, "sky");
		lua_pushboolean(L, s.drop);
		lua_setfield(L, -2, "drop");
		lua_pushboolean(L, s.stream);
		lua_setfield(L, -2, "stream");
		lua_createtable(L, s.nfloors, 0);
		for (k = 0; k < s.nfloors; k++) {
			struct rq_layout_tile_info t;
			rq_layout_skin_floor(i, k, &t);
			lua_createtable(L, 0, 2);
			lua_pushstring(L, t.name);
			lua_setfield(L, -2, "name");
			lua_pushstring(L, t.pattern);
			lua_setfield(L, -2, "pattern");
			lua_rawseti(L, -2, k + 1);
		}
		lua_setfield(L, -2, "floors");
		lua_createtable(L, s.nprops, 0);
		for (k = 0; k < s.nprops; k++) {
			struct rq_layout_prop_info p;
			rq_layout_skin_prop(i, k, &p);
			lua_createtable(L, 0, 7);
			lua_pushstring(L, p.name);
			lua_setfield(L, -2, "name");
			lua_pushstring(L, p.free ? "standing" : p.mesh ? "mesh" : "tile");
			lua_setfield(L, -2, "type");
			lua_pushboolean(L, p.scattered);
			lua_setfield(L, -2, "scattered");
			lua_pushnumber(L, (lua_Number)lroundf(p.width * 100) / 100);
			lua_setfield(L, -2, "width");
			lua_pushinteger(L, p.faces);
			lua_setfield(L, -2, "faces");
			lua_pushboolean(L, p.light);
			lua_setfield(L, -2, "light");
			lua_pushboolean(L, p.top);
			lua_setfield(L, -2, "top");
			lua_rawseti(L, -2, k + 1);
		}
		lua_setfield(L, -2, "props");
		lua_rawseti(L, -2, i + 1);
	}
	return 1;
}

static void read_room_marks(lua_State *L, int idx, struct rq_glb_marks *m);

/* model_layout_stage(file, who[, call]) -> what the room holds (model_file_stage's table with room:
 * the layout's markers, and skin: the skin's name), or nil and the error's text. Reads a layout of
 * cells (rq_layout.h), builds the room in its skin and reads what it built as a room's file
 * (rq_glb_open_room), its pictures the skin's, read from the game's archive at each load, and a light
 * map made from the cells. call (the call's markers, as model_file_room takes them; an exit false is
 * none) keeps the props a natural skin scatters off its cells too. It waits for model_file_room as a
 * file does, which checks the markers against the layout's cells in the layout's words. Every problem
 * goes to the log, the first errors to the text. */
static int l_model_layout_stage(lua_State *L)
{
	const char *rel = luaL_checkstring(L, 1);
	const char *who = luaL_checkstring(L, 2);
	struct rq_glb_marks call;
	bool has_call = lua_istable(L, 3);
	struct rq_glb_report rep = { 0 };
	struct rq_layout_info li;
	struct rq_layout *layout;
	struct rq_glb_info info;
	struct rq_glb *glb;
	struct archive *aar;
	const uint8_t *built;
	uint8_t *data;
	size_t size = 0, built_size = 0;
	char ms[32], disk[32], build_ms[32], path[RQ_PATH_MAX], heights[320], skin[400];
	int notes, r, more = 0;
	uint64_t t0 = SDL_GetPerformanceCounter(), t_read, t_built;

	free_model(&g_staged);
	data = stage_read(L, rel, who, &size);
	t_read = SDL_GetPerformanceCounter();
	if (!data)
		return 2;
	if (has_call)
		read_room_marks(L, 3, &call);
	g_layout_mod = L;
	layout = rq_layout_build(data, size, rel, &LAYOUT_GAME, has_call ? &call : NULL, &rep);
	g_layout_mod = NULL;
	if (has_call) {
		free(call.spots);
		free(call.wide);
	}
	free(data);
	t_built = SDL_GetPerformanceCounter();
	r = stage_report(L, who, rel, &rep, !layout, &notes);
	rq_glb_report_free(&rep);
	if (!layout)
		return r;
	rq_layout_info(layout, &li);
	built = rq_layout_glb(layout, &built_size);
	glb = rq_glb_open_room(built, built_size, rel, NULL, NULL, &rep);
	r = stage_report(L, who, rel, &rep, !glb, &more);
	rq_glb_report_free(&rep);
	if (!glb) {
		rq_layout_free(layout);
		return r;
	}
	notes += more;
	if (!rq_layout_attach(layout, glb)) {
		rq_glb_free(glb);
		rq_layout_free(layout);
		lua_pushnil(L);
		lua_pushfstring(L, "%s: %s: the room built from the layout has no pictures to draw", who, rel);
		return 2;
	}
	snprintf(path, sizeof path, "%s\\%s", li.folder, li.picture);
	aar = rq_reign_archive();
	if (li.folder[0] && (!aar || !archive_exists_by_name(aar, path, NULL))) {
		rq_log("model: %s: %s: note: the %s skin's picture (%s) is not in the game's ReignData.red: the room is "
		       "drawn without it", who, rel, li.skin, path);
		notes++;
	}
	rq_glb_info(glb, &info);
	g_staged.glb = glb;
	g_staged.layout = layout;
	g_staged.file = xstrdup(rel);
	g_staged.stem = file_stem(rel);
	g_staged.bytes = built_size;
	stage_times(t0, t_read - t0, ms, disk);
	snprintf(build_ms, sizeof build_ms, "%.1f", (double)(t_built - t_read) * 1000.0 / (double)SDL_GetPerformanceFrequency());
	heights[0] = '\0';
	if (li.raised || li.ramps || li.stairs)
		snprintf(heights, sizeof heights, "; heights: %d cells raised (up to %g m), %d ramp cells, %d stairs, %d "
		         "ledges, %d steps in the top", li.raised, li.highest, li.ramps, li.stairs, li.ledges, li.steps);
	else if (li.rough) {
		char top[48] = "", drops[96] = "", stream[48] = "", walls[96] = "";
		if (li.variation != 1 || li.seed || li.corners)
			snprintf(walls, sizeof walls, " (rough %g, seed %d, %d corner%s placed by hand)", (double)li.variation,
			         li.seed, li.corners, li.corners == 1 ? "" : "s");
		if (li.on_top)
			snprintf(top, sizeof top, ", %d on the top", li.on_top);
		if (li.cliffs)
			snprintf(drops, sizeof drops, ", %d cells dropping away (%d cliffs)", li.drops, li.cliffs);
		if (li.stream)
			snprintf(stream, sizeof stream, ", a stream of %d cells past the exits", li.stream);
		snprintf(heights, sizeof heights, "; rough walls%s, %d props scattered, %d standing%s%s%s%s%s", walls,
		         li.scattered, li.standing, top, drops, stream, li.water ? ", water over the room" : "",
		         li.sky ? ", the sky round it" : "");
	}
	if (li.own)
		snprintf(skin, sizeof skin, "the skin %s (the %s skin's rules%s, %d props of its own)", li.skin, li.base,
		         li.folder[0] ? "" : ", its own picture", li.own_props);
	else
		snprintf(skin, sizeof skin, "the %s skin", li.skin);
	rq_log("model: %s: %s built in %s ms (%s of them reading the file, %s building the room): %s, %d floor "
	       "cells, %d walls, a top of %d cells, %d props (%d wall tiles, %d meshes of %d triangles), %d torches, %d "
	       "triangles, %d points, a walk mesh of %d triangles, a light map of %d by %d, %d pictures, %d notes%s", who,
	       rel, ms, disk, build_ms, skin, li.floor, li.walls, li.top, li.props, li.tile_props, li.prop_meshes,
	       li.prop_triangles, li.torches, info.triangles, li.points, info.walk_triangles, li.light_side, li.light_side,
	       li.pictures, notes, heights);
	push_contents(L, glb, notes);
	push_room_marks(L, rq_layout_marks(layout));
	lua_setfield(L, -2, "room");
	lua_pushstring(L, li.skin);
	lua_setfield(L, -2, "skin");
	lua_pushstring(L, li.base);
	lua_setfield(L, -2, "base");
	return 1;
}

/* ---- a room's markers, between Lua and the converter ---- */

static const char *const SIDE_KEYS[4] = { "N", "S", "E", "W" };   /* struct rq_glb_marks' order */

static void push_mark(lua_State *L, const struct rq_glb_mark *m)
{
	lua_createtable(L, 0, 4);
	lua_pushinteger(L, m->x);
	lua_setfield(L, -2, "x");
	lua_pushinteger(L, m->z);
	lua_setfield(L, -2, "z");
	lua_pushstring(L, m->name);
	lua_setfield(L, -2, "name");
	lua_pushboolean(L, m->empty);
	lua_setfield(L, -2, "empty");
}

/* { start = { x, z, facing, name, empty }, exits = { N = mark, ... }, spots = { mark, ... },
 * wide = { mark, ... } }: start only when there is one. */
static void push_room_marks(lua_State *L, const struct rq_glb_marks *m)
{
	lua_createtable(L, 0, 4);
	if (!m)
		return;
	if (m->has_start) {
		char facing[2] = { m->facing, 0 };
		push_mark(L, &m->start);
		lua_pushstring(L, facing);
		lua_setfield(L, -2, "facing");
		lua_setfield(L, -2, "start");
	}
	lua_createtable(L, 0, 4);
	for (int s = 0; s < 4; s++) {
		if (!m->has_exit[s])
			continue;
		push_mark(L, &m->exits[s]);
		lua_setfield(L, -2, SIDE_KEYS[s]);
	}
	lua_setfield(L, -2, "exits");
	lua_createtable(L, m->nspots, 0);
	for (int i = 0; i < m->nspots; i++) {
		push_mark(L, &m->spots[i]);
		lua_rawseti(L, -2, i + 1);
	}
	lua_setfield(L, -2, "spots");
	lua_createtable(L, m->nwide, 0);
	for (int i = 0; i < m->nwide; i++) {
		push_mark(L, &m->wide[i]);
		lua_rawseti(L, -2, i + 1);
	}
	lua_setfield(L, -2, "wide");
}

/* The mark at the top of the stack (a table: x, z, name, empty), popped; false for no table. */
static bool pop_mark(lua_State *L, struct rq_glb_mark *m, const char *field)
{
	bool ok = lua_istable(L, -1);
	memset(m, 0, sizeof *m);
	if (ok) {
		lua_getfield(L, -1, "x");
		m->x = (int)luaL_optinteger(L, -1, -1);
		lua_getfield(L, -2, "z");
		m->z = (int)luaL_optinteger(L, -1, -1);
		lua_getfield(L, -3, "name");
		snprintf(m->name, sizeof m->name, "%s", lua_isstring(L, -1) ? lua_tostring(L, -1) : field);
		lua_getfield(L, -4, "empty");
		m->empty = lua_toboolean(L, -1);
		lua_pop(L, 4);
	}
	lua_pop(L, 1);
	return ok;
}

/* A list of marks (spots or wide spots) from the table at idx's field. */
static int read_marks_list(lua_State *L, int idx, const char *field, struct rq_glb_mark **out)
{
	int n = 0;
	*out = NULL;
	lua_getfield(L, idx, field);
	if (lua_istable(L, -1)) {
		int len = (int)lua_rawlen(L, -1);
		*out = xcalloc(len ? (size_t)len : 1, sizeof **out);
		for (int i = 1; i <= len; i++) {
			char name[32];
			snprintf(name, sizeof name, "%s[%d]", field, i);
			lua_rawgeti(L, -1, i);
			if (pop_mark(L, &(*out)[n], name))
				n++;
		}
	}
	lua_pop(L, 1);
	return n;
}

/* The marks table at idx (push_room_marks' shape) as the converter takes them. */
static void read_room_marks(lua_State *L, int idx, struct rq_glb_marks *m)
{
	memset(m, 0, sizeof *m);
	m->facing = 'S';
	lua_getfield(L, idx, "start");
	if (lua_istable(L, -1)) {
		lua_getfield(L, -1, "facing");
		const char *f = lua_tostring(L, -1);
		if (f && (f[0] == 'N' || f[0] == 'E' || f[0] == 'S' || f[0] == 'W') && !f[1])
			m->facing = f[0];
		lua_pop(L, 1);
	}
	m->has_start = pop_mark(L, &m->start, "start");
	lua_getfield(L, idx, "exits");
	if (lua_istable(L, -1)) {
		for (int s = 0; s < 4; s++) {
			char name[16];
			snprintf(name, sizeof name, "exits.%s", SIDE_KEYS[s]);
			lua_getfield(L, -1, SIDE_KEYS[s]);
			m->has_exit[s] = pop_mark(L, &m->exits[s], name);
		}
	}
	lua_pop(L, 1);
	m->nspots = read_marks_list(L, idx, "spots", &m->spots);
	m->nwide = read_marks_list(L, idx, "wide", &m->wide);
}

static void push_contents(lua_State *L, struct rq_glb *glb, int notes)
{
	int n = rq_glb_animations(glb);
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

/* room_floor(x, z) -> true when cell x, z (rq.dungeon.grid's) is on the walk mesh of the map the
 * game shows or is loading, false off it, nil with no map model: lua/quests.lua's objects at a cell,
 * placed while ＭＡＰ読み込み runs, before rq.dungeon.grid has the new map. */
static int l_room_floor(lua_State *L)
{
	int on = rq_path_cell_on_mesh((int)luaL_checkinteger(L, 1), (int)luaL_checkinteger(L, 2));
	if (on < 0)
		lua_pushnil(L);
	else
		lua_pushboolean(L, on);
	return 1;
}

/* model_file_room(no, who, marks) -> the model's name and { triangles, meshes, walk, points, floor,
 * reached, welded, dropped }, or nil and the error's text (the file stays staged: the caller
 * unstages it). The staged file, read as a room (model_file_stage's "room"), becomes room number
 * `no` (rq.dungeon.room, lua/quests.lua), which the game loads as the map "*g<no>\<stem>" under
 * the rooms' folder: its walk mesh (the mesh the converter names "collision") is the floor the party
 * walks on, the collider of model_load. marks (model_file_stage's room table, with the call's in the
 * place of the file's) are checked against the walk mesh by the game's rules (rq_glb_room_check):
 * every problem to the log, the first errors to the text. A room built from a layout
 * (model_layout_stage) has them checked against the layout's cells first, in its words
 * (rq_layout_check_marks), the walk mesh's check then giving only an error the cells' missed. The
 * room's older file is let go. */
static int l_model_file_room(lua_State *L)
{
	unsigned no = (unsigned)luaL_checkinteger(L, 1);
	const char *who = luaL_checkstring(L, 2);
	struct rq_glb_info info;
	struct rq_glb_marks marks;
	struct rq_glb_report rep = { 0 };
	char name[RQ_PATH_MAX], ms[32], unused[32];
	int floor = 0, reached = 0, errors = 0, notes = 0, more = 0, r, i;
	uint64_t t0;

	luaL_checktype(L, 3, LUA_TTABLE);
	if (!g_staged.glb || no < ROOM_LO || no > ROOM_HI)
		return 0;
	if (!rq_glb_room_marks(g_staged.glb)) {
		lua_pushnil(L);
		lua_pushfstring(L, "%s: %s: the file was not read as a room", who, g_staged.file);
		return 2;
	}
	read_room_marks(L, 3, &marks);
	t0 = SDL_GetPerformanceCounter();
	if (g_staged.layout) {
		errors = rq_layout_check_marks(g_staged.layout, &marks, &rep);
		r = stage_report(L, who, g_staged.file, &rep, errors > 0, &notes);
		rq_glb_report_free(&rep);
		if (errors) {
			free(marks.spots);
			free(marks.wide);
			return r;
		}
	}
	errors = rq_glb_room_check(g_staged.glb, &marks, &rep, &floor, &reached);
	stage_times(t0, 0, ms, unused);
	free(marks.spots);
	free(marks.wide);
	if (g_staged.layout) {
		/* the layout's check gave its notes in the layout's words */
		int k = 0;
		for (int j = 0; j < rep.nproblems; j++) {
			if (rep.problems[j].error)
				rep.problems[k++] = rep.problems[j];
			else
				free(rep.problems[j].text);
		}
		rep.nproblems = k;
	}
	r = stage_report(L, who, g_staged.file, &rep, errors > 0, &more);
	rq_glb_report_free(&rep);
	notes += more;
	if (errors)
		return r;
	rq_layout_free(g_staged.layout);
	g_staged.layout = NULL;
	rq_glb_info(g_staged.glb, &info);
	snprintf(name, sizeof name, "*g%u\\%s", no, g_staged.stem);
	rq_log("model: %s: %s is room %u, checked in %s ms: %d meshes, %d triangles, a walk mesh of %d triangles and %d "
	       "points, %d floor cells (%d of them reached from the start), %d notes", who, g_staged.file, no, ms,
	       info.meshes, info.triangles, info.walk_triangles, info.walk_points, floor, reached, notes);
	if ((i = find_model(no)) >= 0)
		drop_model(i);
	g_models = xrealloc(g_models, (size_t)(g_nmodels + 1) * sizeof *g_models);
	g_models[g_nmodels] = g_staged;
	g_models[g_nmodels].no = no;
	g_nmodels++;
	memset(&g_staged, 0, sizeof g_staged);
	lua_pushstring(L, name);
	lua_createtable(L, 0, 8);
	lua_pushinteger(L, info.triangles);
	lua_setfield(L, -2, "triangles");
	lua_pushinteger(L, info.meshes);
	lua_setfield(L, -2, "meshes");
	lua_pushinteger(L, info.walk_triangles);
	lua_setfield(L, -2, "walk");
	lua_pushinteger(L, info.walk_points);
	lua_setfield(L, -2, "points");
	lua_pushinteger(L, floor);
	lua_setfield(L, -2, "floor");
	lua_pushinteger(L, reached);
	lua_setfield(L, -2, "reached");
	lua_pushinteger(L, info.walk_joined);
	lua_setfield(L, -2, "welded");
	lua_pushinteger(L, info.walk_dropped);
	lua_setfield(L, -2, "dropped");
	return 2;
}

/* ---- a fight background's checks (rq.battle.background, 2.76.0) ---- */

/* The fight's camera and places as CBattleMode sets them (InitCamera, InitProjection,
 * CMonsterList::Align), in the file's space (glTF's, as the converter keeps it: the game's z turned
 * round, so the camera stands at +3.4 and looks toward -z): at 0.7 m up, 3.4 m before the middle
 * place, looking 4.8 degrees down, 40 degrees high over a view of 1024 by 378, its view ending at
 * 50 m; the five places at 0 m, the back two 1 m further. */
#define BG_CAM_Y 0.7f
#define BG_CAM_Z 3.4f
#define BG_PITCH 4.8f
#define BG_FAR 50.f
#define BG_FLOOR 0.5f
static const float bg_places[5][2] = { { -1.f, 0.f }, { -0.65f, -1.f }, { 0.f, 0.f }, { 0.65f, -1.f }, { 1.f, 0.f } };

/* How far in front of the fight's camera a point lies, along its view. */
static float bg_depth(const float *p)
{
	float s = sinf(BG_PITCH * 0.017453293f), c = cosf(BG_PITCH * 0.017453293f);
	return (p[1] - BG_CAM_Y) * -s + (p[2] - BG_CAM_Z) * -c;
}

/* The height of the triangle a b c at x, z, when the point lies over it (seen from above). */
static bool bg_height_at(const float *a, const float *b, const float *c, float x, float z, float *y)
{
	float d = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]);
	if (fabsf(d) < 1e-9f)
		return false;
	float u = ((b[2] - c[2]) * (x - c[0]) + (c[0] - b[0]) * (z - c[2])) / d;
	float v = ((c[2] - a[2]) * (x - c[0]) + (a[0] - c[0]) * (z - c[2])) / d;
	float w = 1.f - u - v;
	if (u < -1e-5f || v < -1e-5f || w < -1e-5f)
		return false;
	*y = u * a[1] + v * b[1] + w * c[1];
	return true;
}

/* The staged file's checks as a fight background: an error (the text in err) when every point lies
 * behind the fight's camera, so nothing is seen; a note for each place with no floor within 0.5 m of
 * 0 m under it (the monster there stands on air), and one for the triangles wholly past the view's
 * end at 50 m (never drawn). Returns the notes given, or -1 for the error. */
static int background_check(struct rq_glb *glb, const char *who, const char *file, char *err, size_t errn)
{
	struct pol *pol = rq_glb_pol(glb);
	bool floor[5] = { false };
	bool seen = false;
	int far = 0, notes = 0;

	if (!pol) {
		snprintf(err, errn, "%s: %s: the file has nothing to draw", who, file);
		return -1;
	}
	for (uint32_t m = 0; m < pol->nr_meshes; m++) {
		struct pol_mesh *pm = pol->meshes[m];
		for (uint32_t t = 0; t < pm->nr_triangles; t++) {
			const float *p[3];
			int past = 0;
			for (int k = 0; k < 3; k++) {
				uint32_t vi = pm->triangles[t].vert_index[k];
				p[k] = vi < pm->nr_vertices ? pm->vertices[vi].pos : NULL;
			}
			if (!p[0] || !p[1] || !p[2])
				continue;
			for (int k = 0; k < 3; k++) {
				float d = bg_depth(p[k]);
				if (d > BG_FLOOR)
					seen = true;
				if (d > BG_FAR)
					past++;
			}
			if (past == 3)
				far++;
			for (int i = 0; i < 5; i++) {
				float y;
				if (!floor[i] && bg_height_at(p[0], p[1], p[2], bg_places[i][0], bg_places[i][1], &y)
				    && fabsf(y) <= BG_FLOOR)
					floor[i] = true;
			}
		}
	}
	pol_free(pol);
	if (!seen) {
		snprintf(err, errn, "%s: %s: every point of the file lies behind the fight's camera, so a fight shows none of "
		         "it: the camera stands 3.4 m south of the middle place (Blender's -Y), 0.7 m up, and looks north "
		         "(Blender's +Y)", who, file);
		return -1;
	}
	for (int i = 0; i < 5; i++) {
		if (floor[i])
			continue;
		rq_log("model: %s: %s: note: no floor within 0.5 m of 0 m under the monsters' place %d (%.2f m east, %.0f m "
		       "north of the middle place; in Blender X %.2f, Y %.0f): a monster there stands on air", who, file, i + 1,
		       bg_places[i][0], -bg_places[i][1], bg_places[i][0], -bg_places[i][1]);
		notes++;
	}
	if (far) {
		rq_log("model: %s: %s: note: %d triangles lie wholly past 50 m from the fight's camera, where its view ends: "
		       "they are never drawn", who, file, far);
		notes++;
	}
	return notes;
}

/* model_file_background(no, who) -> the model's name and { triangles, meshes, pictures, bones,
 * animations, notes }, or nil and the error's text. The staged file (model_file_stage's), checked as
 * a fight background (background_check), becomes fight background number
 * `no` (rq.battle.background, lua/backgrounds.lua), which the game loads as "*g<no>\<stem>" under
 * the fight backgrounds' folder (CBattleMode::SetMap, Data\PolyData\BG), as it loads its own: a
 * still instance, which plays no motion, so a file's bones and animations are not played (a note;
 * its meshes are drawn as they stand at rest). The background's older file is let go. */
static int l_model_file_background(lua_State *L)
{
	unsigned no = (unsigned)luaL_checkinteger(L, 1);
	const char *who = luaL_checkstring(L, 2);
	int notes = (int)luaL_optinteger(L, 3, 0);
	struct rq_glb_info info;
	char name[RQ_PATH_MAX], err[512];
	int i, more;

	if (!g_staged.glb || no < BG_LO || no > BG_HI)
		return 0;
	more = background_check(g_staged.glb, who, g_staged.file, err, sizeof err);
	if (more < 0) {
		rq_log("model: %s: %s", who, err + strlen(who) + 2);
		lua_pushnil(L);
		lua_pushstring(L, err);
		return 2;
	}
	notes += more;
	rq_glb_info(g_staged.glb, &info);
	if (info.bones > 0 || info.animations > 0) {
		rq_log("model: %s: %s: note: a fight background is drawn still: its %d bones and %d animations are not "
		       "played, its meshes drawn as they stand at rest", who, g_staged.file, info.bones, info.animations);
		notes++;
	}
	snprintf(name, sizeof name, "*g%u\\%s", no, g_staged.stem);
	rq_log("model: %s: %s is fight background %u (%s): %d meshes, %d triangles, %d pictures, %d notes", who,
	       g_staged.file, no, name, info.meshes, info.triangles, info.pictures, notes);
	if ((i = find_model(no)) >= 0)
		drop_model(i);
	g_models = xrealloc(g_models, (size_t)(g_nmodels + 1) * sizeof *g_models);
	g_models[g_nmodels] = g_staged;
	g_models[g_nmodels].no = no;
	g_nmodels++;
	memset(&g_staged, 0, sizeof g_staged);
	lua_pushstring(L, name);
	lua_createtable(L, 0, 6);
	lua_pushinteger(L, info.triangles);
	lua_setfield(L, -2, "triangles");
	lua_pushinteger(L, info.meshes);
	lua_setfield(L, -2, "meshes");
	lua_pushinteger(L, info.pictures);
	lua_setfield(L, -2, "pictures");
	lua_pushinteger(L, info.bones);
	lua_setfield(L, -2, "bones");
	lua_pushinteger(L, info.animations);
	lua_setfield(L, -2, "animations");
	lua_pushinteger(L, notes);
	lua_setfield(L, -2, "notes");
	return 2;
}

/* plugin_lit(plugin, on) -> the plugin's lighting draw option, or -1: the fight's plugin lit by its
 * light and ambient while on (a mod's fight background's light, backgrounds.lua). */
static int l_plugin_lit(lua_State *L)
{
	int plugin = (int)luaL_checkinteger(L, 1);
	lua_pushinteger(L, rq_reign_set_lit(plugin, lua_toboolean(L, 2)));
	return 1;
}

/* model_file_unstage(): the staged file is let go (a call that raises after reading it). */
static int l_model_file_unstage(lua_State *L)
{
	(void)L;
	free_model(&g_staged);
	return 0;
}

/* ---- an animations file for a game model ---- */

/* The skeleton of the model table's entry `base` from its .POL in the game's archive, in the
 * .POL's order (each name borrowed from *pol_out, which the caller frees with pol_free), and the
 * base's folder in the archive's terms (Shift-JIS, upper case, \), whose kept models a change loads
 * again; false with the reason. */
static bool base_skeleton(int base, struct pol **pol_out, struct rq_glb_bone **out, int *n, char *folder, size_t flen,
                          char *why, size_t wlen)
{
	char *name = NULL, *poly = NULL, *sjis, dir[RQ_PATH_MAX];
	float s, x, y, z;
	int motions;
	struct archive *aar;
	struct archive_data *f = NULL;
	struct pol *pol = NULL;

	if (!rq_model_info(base, &name, &poly, &s, &x, &y, &z, &motions)) {
		snprintf(why, wlen, "no base model");
		return false;
	}
	free(name);
	sjis = utf2sjis(poly, 0);
	snprintf(dir, sizeof dir, "Data\\PolyData\\Chara\\%s", sjis ? sjis : "");
	free(sjis);
	aar = rq_reign_archive();
	if (aar && poly[0])
		f = RE_get_aar_entry(aar, dir, strrchr(dir, '\\') + 1, ".POL");
	if (f) {
		pol = pol_parse(f->data, f->size);
		archive_free_data(f);
	}
	if (!pol) {
		snprintf(why, wlen, "the game model's %s.POL cannot be read", poly[0] ? poly : "(no folder)");
		free(poly);
		return false;
	}
	free(poly);
	snprintf(folder, flen, "%s", dir);
	sjis_normalize_path(folder);
	*pol_out = pol;
	*out = rq_glb_pol_bones(pol, n);
	return true;
}

/* model_moves_stage(file, base_index, who) -> what the file holds (model_file_stage's table, with
 * moved: the base's bones the file names, and bones: the base's), or nil and the error's text.
 * Reads and checks an animations file against the base's skeleton; it waits for
 * model_moves_commit. */
static int l_model_moves_stage(lua_State *L)
{
	const char *rel = luaL_checkstring(L, 1);
	int base = (int)luaL_checkinteger(L, 2);
	const char *who = luaL_checkstring(L, 3);
	struct read_ctx ctx = { L, 0 };
	struct rq_glb_report rep = { 0 };
	struct rq_glb_bone *bones = NULL;
	struct pol *pol = NULL;
	struct rq_glb *glb;
	struct rq_glb_info info;
	char folder[RQ_PATH_MAX], why[RQ_PATH_MAX + 64], ms[32], disk[32];
	int nbones = 0, notes, r;
	size_t size = 0;
	uint8_t *data;
	uint64_t t0 = SDL_GetPerformanceCounter(), t1, t_read;

	free_moves(&g_moves_staged);
	if (!base_skeleton(base, &pol, &bones, &nbones, folder, sizeof folder, why, sizeof why)) {
		lua_pushnil(L);
		lua_pushfstring(L, "%s: animations: %s", who, why);
		return 2;
	}
	t1 = SDL_GetPerformanceCounter();
	data = stage_read(L, rel, who, &size);
	t_read = SDL_GetPerformanceCounter();
	if (!data) {
		pol_free(pol);
		free(bones);
		return 2;
	}
	ctx.bytes = size;
	glb = rq_glb_open_moves(data, size, rel, read_beside, &ctx, bones, nbones, &rep);
	free(data);
	pol_free(pol);
	free(bones);
	r = stage_report(L, who, rel, &rep, !glb, &notes);
	rq_glb_report_free(&rep);
	if (!glb)
		return r;
	rq_glb_info(glb, &info);
	g_moves_staged.glb = glb;
	g_moves_staged.file = xstrdup(rel);
	g_moves_staged.folder = xstrdup(folder);
	g_moves_staged.bytes = ctx.bytes;
	stage_times(t0, t_read - t1, ms, disk);
	rq_log("model: %s: %s read in %s ms (%s of them reading the file): animations for %d of the game model's %d "
	       "bones, %d animations, %d notes", who, rel, ms, disk, info.moved, info.bones, info.animations, notes);
	push_contents(L, glb, notes);
	lua_pushinteger(L, info.moved);
	lua_setfield(L, -2, "moved");
	lua_pushinteger(L, info.bones);
	lua_setfield(L, -2, "bones");
	return 1;
}

static int find_moves(unsigned no)
{
	for (int i = 0; i < g_nmoves; i++) {
		if (g_moves[i].no == no)
			return i;
	}
	return -1;
}

/* The model numbered no plays its old file's moves no more: each plugin keeping it under its mark
 * loads it again at its next load, and the file is let go. */
static void drop_moves(int i)
{
	rq_reign_texture_changed(g_moves[i].folder, NULL, (int)g_moves[i].no);
	free_moves(&g_moves[i]);
	g_moves[i] = g_moves[--g_nmoves];
}

/* model_moves_commit(slot, base, scale, x, y, z, textures, motions, who) -> the entry's index, or
 * nil. The staged animations file gives the entry its moves: motions maps the motions 0, 1, 2 and 4
 * to its animations (1 on), the base's own playing the rest. slot -1 adds an entry, else changes
 * that one, as model_derive; textures: it has textures of its own too. The log names what each
 * moment plays. */
static int l_model_moves_commit(lua_State *L)
{
	static const char *const moment[5] = { "idle", "attack", "big attack", NULL, "damage" };
	int slot = (int)luaL_checkinteger(L, 1);
	int base = (int)luaL_checkinteger(L, 2);
	float scale = (float)luaL_checknumber(L, 3);
	float x = (float)luaL_checknumber(L, 4), y = (float)luaL_checknumber(L, 5), z = (float)luaL_checknumber(L, 6);
	bool textures = lua_toboolean(L, 7);
	const char *who = luaL_checkstring(L, 9);
	const char *motion[5] = { NULL };
	int frames[5] = { 0 }, index[5] = { -1, -1, -1, -1, -1 };
	char plays[5][160];
	unsigned no;
	int at, i;

	luaL_checktype(L, 8, LUA_TTABLE);
	if (!g_moves_staged.glb)
		return 0;
	for (int s = 0; s < 5; s++) {
		lua_rawgeti(L, 8, s);
		if (lua_isinteger(L, -1)) {
			lua_Integer a = lua_tointeger(L, -1);
			if (a >= 1 && a <= rq_glb_animations(g_moves_staged.glb)) {
				index[s] = (int)a - 1;
				motion[s] = rq_glb_animation_mot_name(g_moves_staged.glb, index[s]);
				frames[s] = rq_glb_animation_frames(g_moves_staged.glb, index[s]);
			}
		}
		lua_pop(L, 1);
	}
	at = rq_model_derive_moves(slot, base, scale, x, y, z, textures, motion, frames);
	if (at < 0)
		return 0;
	no = MODEL0 + (unsigned)at;
	for (int s = 0; s < 5; s++) {
		plays[s][0] = '\0';
		if (!moment[s])
			continue;
		if (index[s] < 0)
			snprintf(plays[s], sizeof plays[s], "%s: the game model's", moment[s]);
		else
			snprintf(plays[s], sizeof plays[s], "%s: \"%s\" (%d frames)", moment[s],
			         rq_glb_animation_name(g_moves_staged.glb, index[s]), frames[s]);
	}
	rq_log("model: %s: %s moves model %u on %u: %s, %s, %s, %s", who, g_moves_staged.file, no,
	       MODEL0 + (unsigned)base, plays[0], plays[1], plays[2], plays[4]);
	if ((i = find_moves(no)) >= 0)
		drop_moves(i);
	g_moves = xrealloc(g_moves, (size_t)(g_nmoves + 1) * sizeof *g_moves);
	g_moves[g_nmoves] = g_moves_staged;
	g_moves[g_nmoves].no = no;
	g_nmoves++;
	memset(&g_moves_staged, 0, sizeof g_moves_staged);
	/* a copy a plugin keeps under the mark plays the file at its next load */
	rq_reign_texture_changed(g_moves[g_nmoves - 1].folder, NULL, (int)no);
	lua_pushinteger(L, at);
	return 1;
}

/* model_moves_drop(no): the model numbered no plays no animations file any more. */
static int l_model_moves_drop(lua_State *L)
{
	int i = find_moves((unsigned)luaL_checkinteger(L, 1));
	if (i >= 0)
		drop_moves(i);
	return 0;
}

/* model_moves_unstage(): the staged animations file is let go. */
static int l_model_moves_unstage(lua_State *L)
{
	(void)L;
	free_moves(&g_moves_staged);
	return 0;
}

void rq_model_private(lua_State *L, int priv)
{
	lua_pushcfunction(L, l_model_moves_stage);
	lua_setfield(L, priv, "model_moves_stage");
	lua_pushcfunction(L, l_model_moves_commit);
	lua_setfield(L, priv, "model_moves_commit");
	lua_pushcfunction(L, l_model_moves_drop);
	lua_setfield(L, priv, "model_moves_drop");
	lua_pushcfunction(L, l_model_moves_unstage);
	lua_setfield(L, priv, "model_moves_unstage");
	lua_pushcfunction(L, l_model_file_stage);
	lua_setfield(L, priv, "model_file_stage");
	lua_pushcfunction(L, l_model_file_commit);
	lua_setfield(L, priv, "model_file_commit");
	lua_pushcfunction(L, l_model_file_drop);
	lua_setfield(L, priv, "model_file_drop");
	lua_pushcfunction(L, l_model_file_look);
	lua_setfield(L, priv, "model_file_look");
	lua_pushcfunction(L, l_model_file_room);
	lua_setfield(L, priv, "model_file_room");
	lua_pushcfunction(L, l_model_file_background);
	lua_setfield(L, priv, "model_file_background");
	lua_pushcfunction(L, l_model_layout_stage);
	lua_setfield(L, priv, "model_layout_stage");
	lua_pushcfunction(L, l_layout_skins);
	lua_setfield(L, priv, "layout_skins");
	lua_pushcfunction(L, l_room_floor);
	lua_setfield(L, priv, "room_floor");
	lua_pushcfunction(L, l_model_file_unstage);
	lua_setfield(L, priv, "model_file_unstage");
	lua_pushcfunction(L, l_plugin_lit);
	lua_setfield(L, priv, "plugin_lit");
}

#endif /* RQ_MODLOADER */
