/* Copyright (C) 2026 Rance Quest modding fork
 *
 * What is newer (2.85.0). The mods the loader found, each folder of the mods folder with a mod.json,
 * loaded or not and why not; and RQ Manager's file rq-manager\updates.json in the game folder, which
 * RQ Manager (1.1.0 and newer) writes each time it reads its list of releases: the latest RQ MOD and
 * every mod of the list, with their dates and release notes. rq.mod.info and rq.mod.updates read
 * both; Config's RQ MOD page (src/lua/updates.lua) and the title's "Update available"
 * (src/lua/title.lua) are drawn over them. The file is read at the loader's start and again when
 * one of those looks (priv.updates_look: the Mods tab opening, the title showing) and its time or
 * size changed; a broken file, or one of a newer format, is logged once and taken as none. Only a
 * newer version is said: a stale file can miss an update, never make one up. "Open RQ Manager"
 * starts the program the file names, only when it is named rq-manager.exe and is there.
 */

#ifdef RQ_MODLOADER

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <SDL.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "lua.h"
#include "lauxlib.h"

#include "cJSON.h"
#include "system4.h"
#include "modloader.h"
#include "modloader_order.h"
#include "modloader_priv.h"

/* The newest format of the file this RQ MOD reads (RQ Manager's UPDATES_FORMAT). */
#define UPDATES_FORMAT 1
#define UPDATES_MAX (1 << 20)

enum { FOUND_LOADING, FOUND_LOADED, FOUND_FAILED, FOUND_SKIPPED };

struct found {
	char id[RQ_ID_LEN];
	char *name, *version, *author, *description, *loader;
	int state;
	char why[200];
};

static struct found *g_found; /* every mod found, those past the limit too (2.91.8) */
static int g_nfound, g_found_cap;

static cJSON *g_file;               /* the file as read, NULL with none or one not taken */
static int g_seen;                  /* a file was there at the last look */
static unsigned long long g_seen_time, g_seen_size;
static int g_newer_rqmod;           /* the file names a newer RQ MOD */
static int g_newer_mods;            /* found mods it names a newer release of */
static char g_note[1024];           /* the title's tip, "" when nothing is newer */
static char g_problem[160];         /* why the file there is not taken, "" when it is or none is */

static char *dup_str(const cJSON *o, const char *key)
{
	const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
	return cJSON_IsString(v) && v->valuestring && v->valuestring[0] ? strdup(v->valuestring) : NULL;
}

static const char *str_of(const cJSON *o, const char *key)
{
	const cJSON *v = o ? cJSON_GetObjectItemCaseSensitive(o, key) : NULL;
	return cJSON_IsString(v) && v->valuestring && v->valuestring[0] ? v->valuestring : NULL;
}

/* ---- The mods found (modloader.c's load_mods) ---- */

int rq_found_manifest(const char *id, const struct cJSON *manifest)
{
	struct found *f;
	if (g_nfound == g_found_cap) {
		g_found_cap = g_found_cap ? g_found_cap * 2 : 64;
		g_found = xrealloc(g_found, g_found_cap * sizeof *g_found);
	}
	f = &g_found[g_nfound];
	memset(f, 0, sizeof *f);
	snprintf(f->id, sizeof f->id, "%s", id);
	if (manifest) {
		f->name = dup_str(manifest, "name");
		f->version = dup_str(manifest, "version");
		f->author = dup_str(manifest, "author");
		f->description = dup_str(manifest, "description");
		f->loader = dup_str(manifest, "loader");
	}
	f->state = FOUND_LOADING;
	return g_nfound++;
}

void rq_found_skip(int i, const char *why)
{
	if (i < 0 || i >= g_nfound)
		return;
	g_found[i].state = FOUND_SKIPPED;
	snprintf(g_found[i].why, sizeof g_found[i].why, "%s", why ? why : "");
}

/* An init.lua that ran, or raised an error: its message's first line, as the log has it whole. */
void rq_found_done(int i, int ok, const char *why)
{
	char *nl;
	if (i < 0 || i >= g_nfound)
		return;
	g_found[i].state = ok ? FOUND_LOADED : FOUND_FAILED;
	if (ok)
		return;
	snprintf(g_found[i].why, sizeof g_found[i].why, "%s", why ? why : "an error in init.lua");
	nl = strchr(g_found[i].why, '\n');
	if (nl)
		*nl = 0;
}

/* A mod by its id: the one loaded when two folders have it, else the first found. */
static int find_id(const char *id)
{
	int i, first = -1;
	for (i = 0; i < g_nfound; i++) {
		if (strcmp(g_found[i].id, id))
			continue;
		if (g_found[i].state == FOUND_LOADED)
			return i;
		if (first < 0)
			first = i;
	}
	return first;
}

/* ---- The file ---- */

static int newer(const char *a, const char *b)
{
	int ok = 0;
	if (!a || !b)
		return 0;
	return rq_semver_cmp(a, b, &ok) > 0 && ok;
}

static const cJSON *file_mod(const char *id)
{
	const cJSON *mods = g_file ? cJSON_GetObjectItemCaseSensitive(g_file, "mods") : NULL;
	const cJSON *m = cJSON_IsObject(mods) ? cJSON_GetObjectItemCaseSensitive(mods, id) : NULL;
	return cJSON_IsObject(m) ? m : NULL;
}

/* The file's entry for found mod i when it names a newer release than its mod.json's version. */
static const cJSON *newer_release(int i)
{
	const cJSON *m = file_mod(g_found[i].id);
	return m && newer(str_of(m, "latest"), g_found[i].version) ? m : NULL;
}

static const cJSON *newer_rqmod(void)
{
	const cJSON *r = g_file ? cJSON_GetObjectItemCaseSensitive(g_file, "rqmod") : NULL;
	return cJSON_IsObject(r) && newer(str_of(r, "latest"), RQ_VERSION) ? r : NULL;
}

static const char *const MONTHS[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep",
	"Oct", "Nov", "Dec" };

/* "2026-12-20" as "20 Dec 2026"; a time with its "T...Z" (UTC) as the day it is here. */
static int day_text(const char *s, char *out, size_t n)
{
	int y, mo, d, h = 0, mi = 0, se = 0;
	if (!s || sscanf(s, "%4d-%2d-%2d", &y, &mo, &d) != 3 || mo < 1 || mo > 12 || d < 1 || d > 31)
		return 0;
	if (strlen(s) > 10 && sscanf(s + 10, "T%2d:%2d:%2d", &h, &mi, &se) == 3) {
#ifdef _WIN32
		struct tm tm = { 0 }, here;
		time_t t;
		tm.tm_year = y - 1900;
		tm.tm_mon = mo - 1;
		tm.tm_mday = d;
		tm.tm_hour = h;
		tm.tm_min = mi;
		tm.tm_sec = se;
		t = _mkgmtime(&tm);
		if (t != (time_t)-1 && !localtime_s(&here, &t)) {
			y = here.tm_year + 1900;
			mo = here.tm_mon + 1;
			d = here.tm_mday;
		}
#endif
	}
	snprintf(out, n, "%d %s %d", d, MONTHS[mo - 1], y);
	return 1;
}

/* What is newer, counted, and the title's tip. */
static void count_newer(void)
{
	const cJSON *r = newer_rqmod();
	size_t used = 0;
	int i, listed = 0;
	g_newer_rqmod = r != NULL;
	g_newer_mods = 0;
	g_note[0] = 0;
	if (r) {
		char day[32];
		const char *pub = str_of(r, "published");
		if (day_text(pub, day, sizeof day))
			used += snprintf(g_note + used, sizeof g_note - used, "RQ MOD %s is out (%s).", str_of(r, "latest"), day);
		else
			used += snprintf(g_note + used, sizeof g_note - used, "RQ MOD %s is out.", str_of(r, "latest"));
	}
	for (i = 0; i < g_nfound; i++) {
		const cJSON *m;
		if (find_id(g_found[i].id) != i || !(m = newer_release(i)))
			continue;
		g_newer_mods++;
		if (listed < 6 && used < sizeof g_note - 1) {
			used += snprintf(g_note + used, sizeof g_note - used, "%s%s %s is out.", used ? "\n" : "",
					 g_found[i].name ? g_found[i].name : g_found[i].id, str_of(m, "latest"));
			listed++;
		}
	}
	if (g_newer_mods > listed && used < sizeof g_note - 1)
		used += snprintf(g_note + used, sizeof g_note - used, "\nAnd %d more mods.", g_newer_mods - listed);
	if (used && used < sizeof g_note - 1)
		snprintf(g_note + used, sizeof g_note - used, "\nConfig's Mods tab, the RQ MOD page, says more.");
}

static void updates_path(char *out, size_t n)
{
	snprintf(out, n, "%s\\rq-manager\\updates.json", g_rq_game_dir);
}

static void drop_file(void)
{
	cJSON_Delete(g_file);
	g_file = NULL;
	g_problem[0] = 0;
	count_newer();
}

static void not_taken(const char *problem)
{
	snprintf(g_problem, sizeof g_problem, "%s", problem);
}

/* Reads the file of size bytes; logs what it found, or why it is not taken. */
static void read_file(const char *path, unsigned long long size)
{
	Uint64 t0 = SDL_GetPerformanceCounter();
	const cJSON *fmt;
	FILE *fp;
	char *buf;
	cJSON *root;
	drop_file();
	if (size > UPDATES_MAX) {
		rq_log("updates: rq-manager\\updates.json is %llu bytes, more than RQ Manager writes: not read", size);
		not_taken("it is larger than RQ Manager writes it");
		return;
	}
	fp = rq_fopen(path, "rb");
	if (!fp) {
		rq_log("updates: rq-manager\\updates.json could not be opened: not read");
		not_taken("it could not be opened");
		return;
	}
	buf = malloc((size_t)size + 1);
	if (!buf) {
		fclose(fp);
		return;
	}
	size = fread(buf, 1, (size_t)size, fp);
	fclose(fp);
	buf[size] = 0;
	root = cJSON_Parse(buf);
	free(buf);
	fmt = root ? cJSON_GetObjectItemCaseSensitive(root, "format") : NULL;
	if (!cJSON_IsObject(root) || !cJSON_IsNumber(fmt) || fmt->valuedouble < 1) {
		rq_log("updates: rq-manager\\updates.json is not a file of RQ Manager's as this RQ MOD reads it: not read");
		not_taken("it is not as RQ Manager writes it");
		cJSON_Delete(root);
		return;
	}
	if (fmt->valuedouble > UPDATES_FORMAT) {
		rq_log("updates: rq-manager\\updates.json has format %d, newer than the %d this RQ MOD reads: not read",
		       (int)fmt->valuedouble, UPDATES_FORMAT);
		not_taken("a newer RQ Manager wrote it, for a newer RQ MOD");
		cJSON_Delete(root);
		return;
	}
	g_file = root;
	count_newer();
	{
		const char *checked = str_of(g_file, "checked");
		const cJSON *cache = cJSON_GetObjectItemCaseSensitive(g_file, "fromCache");
		const cJSON *r = newer_rqmod();
		rq_log("updates: rq-manager\\updates.json read (checked %s%s): %s%s, %d mod(s) newer (%.2f ms)",
		       checked ? checked : "at no time given", cJSON_IsTrue(cache) ? ", from its saved list" : "",
		       r ? "RQ MOD " : "RQ MOD up to date", r ? str_of(r, "latest") : "", g_newer_mods,
		       (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency());
	}
}

/* Reads the file again when its time or size changed since the last look. 1 when it was read
 * again or went away. */
static int look(void)
{
#ifdef _WIN32
	char path[RQ_PATH_MAX + 32]; /* the game folder and rq-manager's file */
	wchar_t w[RQ_PATH_MAX];
	WIN32_FILE_ATTRIBUTE_DATA fa;
	unsigned long long t, size;
	updates_path(path, sizeof path);
	if (!rq_wpath(path, w, RQ_PATH_MAX))
		return 0;
	if (!GetFileAttributesExW(w, GetFileExInfoStandard, &fa) || (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
		if (!g_seen)
			return 0;
		g_seen = 0;
		drop_file();
		rq_log("updates: rq-manager\\updates.json is gone");
		return 1;
	}
	t = (unsigned long long)fa.ftLastWriteTime.dwHighDateTime << 32 | fa.ftLastWriteTime.dwLowDateTime;
	size = (unsigned long long)fa.nFileSizeHigh << 32 | fa.nFileSizeLow;
	if (g_seen && t == g_seen_time && size == g_seen_size)
		return 0;
	g_seen = 1;
	g_seen_time = t;
	g_seen_size = size;
	read_file(path, size);
	return 1;
#else
	return 0;
#endif
}

void rq_updates_start(void)
{
	if (!look())
		rq_log("updates: no rq-manager\\updates.json (RQ Manager writes it each time it looks)");
}

/* ---- Lua ---- */

static void set_str(lua_State *L, const char *key, const char *v)
{
	if (!v)
		return;
	lua_pushstring(L, v);
	lua_setfield(L, -2, key);
}

/* rq.ModInfo of found mod i. */
static void push_info(lua_State *L, int i)
{
	const struct found *f = &g_found[i];
	const cJSON *m = newer_release(i);
	lua_createtable(L, 0, 12);
	set_str(L, "id", f->id);
	set_str(L, "name", f->name ? f->name : f->id);
	set_str(L, "version", f->version);
	set_str(L, "author", f->author);
	set_str(L, "description", f->description);
	set_str(L, "loader", f->loader);
	lua_pushboolean(L, f->state == FOUND_LOADED);
	lua_setfield(L, -2, "loaded");
	if (f->state == FOUND_FAILED || f->state == FOUND_SKIPPED)
		set_str(L, "why", f->why);
	if (m) {
		set_str(L, "latest", str_of(m, "latest"));
		set_str(L, "latest_loader", str_of(m, "loader"));
		set_str(L, "published", str_of(m, "published"));
		set_str(L, "notes", str_of(m, "notes"));
	}
}

/* rq.mod.info(id) */
static int l_info(lua_State *L)
{
	int i = find_id(luaL_checkstring(L, 1));
	if (i < 0)
		lua_pushnil(L);
	else
		push_info(L, i);
	return 1;
}

/* rq.mod.updates() */
static int l_updates(lua_State *L)
{
	const cJSON *r;
	int i, n = 0;
	if (!g_file) {
		lua_pushnil(L);
		return 1;
	}
	lua_createtable(L, 0, 5);
	set_str(L, "checked", str_of(g_file, "checked"));
	set_str(L, "catalog", str_of(g_file, "catalog"));
	lua_pushboolean(L, cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(g_file, "fromCache")));
	lua_setfield(L, -2, "from_cache");
	r = newer_rqmod();
	if (r) {
		lua_createtable(L, 0, 5);
		set_str(L, "version", RQ_VERSION);
		set_str(L, "latest", str_of(r, "latest"));
		set_str(L, "stage", str_of(r, "stage"));
		set_str(L, "published", str_of(r, "published"));
		set_str(L, "notes", str_of(r, "notes"));
		lua_setfield(L, -2, "rqmod");
	}
	lua_newtable(L);
	for (i = 0; i < g_nfound; i++) {
		if (find_id(g_found[i].id) != i || !newer_release(i))
			continue;
		push_info(L, i);
		lua_rawseti(L, -2, ++n);
	}
	lua_setfield(L, -2, "mods");
	return 1;
}

/* priv.updates_look(): the file read again when it changed; true when it was. */
static int l_look(lua_State *L)
{
	lua_pushboolean(L, look());
	return 1;
}

/* priv.updates_found(): the ids of the mods found, each once, in the order found. */
static int l_found(lua_State *L)
{
	int i, n = 0;
	lua_createtable(L, g_nfound, 0);
	for (i = 0; i < g_nfound; i++) {
		if (find_id(g_found[i].id) != i)
			continue;
		lua_pushstring(L, g_found[i].id);
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

/* priv.updates_note(): the title's tip while the file names something newer, else nil. */
static int l_note(lua_State *L)
{
	if (g_note[0])
		lua_pushstring(L, g_note);
	else
		lua_pushnil(L);
	return 1;
}

/* priv.updates_problem(): why the file there is not taken, else nil. */
static int l_problem(lua_State *L)
{
	if (g_problem[0])
		lua_pushstring(L, g_problem);
	else
		lua_pushnil(L);
	return 1;
}

/* priv.updates_day(text): "2026-12-20" or a UTC time as "20 Dec 2026", else nil. */
static int l_day(lua_State *L)
{
	char day[32];
	if (day_text(luaL_optstring(L, 1, NULL), day, sizeof day))
		lua_pushstring(L, day);
	else
		lua_pushnil(L);
	return 1;
}

/* The Manager the file names, when it is named rq-manager.exe and is there; else NULL and why. */
static const char *manager_exe(const char **why)
{
#ifdef _WIN32
	const cJSON *mg = g_file ? cJSON_GetObjectItemCaseSensitive(g_file, "manager") : NULL;
	const char *exe = str_of(mg, "exe"), *base;
	unsigned long a;
	*why = NULL;
	if (!exe) {
		*why = "the file names no RQ Manager";
		return NULL;
	}
	base = strrchr(exe, '\\');
	if (strrchr(exe, '/') > base)
		base = strrchr(exe, '/');
	base = base ? base + 1 : exe;
	if (_stricmp(base, "rq-manager.exe")) {
		*why = "the program the file names is not rq-manager.exe";
		return NULL;
	}
	a = rq_file_attrs(exe);
	if (a == INVALID_FILE_ATTRIBUTES || (a & FILE_ATTRIBUTE_DIRECTORY)) {
		*why = "the RQ Manager the file names is not there";
		return NULL;
	}
	return exe;
#else
	*why = "only on Windows";
	return NULL;
#endif
}

/* priv.manager_exe(): its path, else nil and why. */
static int l_manager_exe(lua_State *L)
{
	const char *why, *exe = manager_exe(&why);
	if (!exe) {
		lua_pushnil(L);
		lua_pushstring(L, why);
		return 2;
	}
	lua_pushstring(L, exe);
	return 1;
}

/* priv.open_manager(): RQ Manager started on this game folder (--game); true, or false and why. */
static int l_open_manager(lua_State *L)
{
#ifdef _WIN32
	const char *why, *exe = manager_exe(&why);
	char cmd[RQ_PATH_MAX * 2 + 32], dir[RQ_PATH_MAX], *slash;
	static wchar_t wcmd[RQ_PATH_MAX * 2 + 32];
	wchar_t wexe[RQ_PATH_MAX], wdir[RQ_PATH_MAX];
	STARTUPINFOW si;
	PROCESS_INFORMATION pi;
	if (!exe) {
		rq_log("updates: RQ Manager not started: %s", why);
		lua_pushboolean(L, 0);
		lua_pushstring(L, why);
		return 2;
	}
	snprintf(dir, sizeof dir, "%s", exe);
	slash = strrchr(dir, '\\');
	if (slash)
		*slash = 0;
	snprintf(cmd, sizeof cmd, "\"%s\" --game \"%s\"", exe, g_rq_game_dir);
	if (!rq_wpath(exe, wexe, RQ_PATH_MAX) || !rq_wpath(cmd, wcmd, (int)(sizeof wcmd / sizeof wcmd[0]))
			|| !rq_wpath(dir, wdir, RQ_PATH_MAX)) {
		lua_pushboolean(L, 0);
		lua_pushstring(L, "its path is too long");
		return 2;
	}
	memset(&si, 0, sizeof si);
	si.cb = sizeof si;
	if (!CreateProcessW(wexe, wcmd, NULL, NULL, FALSE, 0, NULL, wdir, &si, &pi)) {
		rq_log("updates: RQ Manager not started: Windows' error %lu (%s)", GetLastError(), exe);
		lua_pushboolean(L, 0);
		lua_pushstring(L, "Windows could not start it");
		return 2;
	}
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);
	rq_log("updates: started %s --game %s", exe, g_rq_game_dir);
	lua_pushboolean(L, 1);
	return 1;
#else
	lua_pushboolean(L, 0);
	lua_pushstring(L, "only on Windows");
	return 2;
#endif
}

extern const char rq_updates_lua[];
extern const unsigned rq_updates_lua_len;

/* rq.mod.info and rq.mod.updates on rq.mod (after rq_sandbox_open), the private calls, then
 * updates.lua (Config's RQ MOD page) with rq and the private table (after rq_config_open). */
void rq_updates_open(lua_State *L, int rq_index)
{
	rq_index = lua_absindex(L, rq_index);
	if (lua_getfield(L, rq_index, "mod") == LUA_TTABLE) {
		lua_pushcfunction(L, l_info);
		lua_setfield(L, -2, "info");
		lua_pushcfunction(L, l_updates);
		lua_setfield(L, -2, "updates");
	}
	lua_pop(L, 1);
	rq_private_push(L);
	lua_pushcfunction(L, l_look);
	lua_setfield(L, -2, "updates_look");
	lua_pushcfunction(L, l_found);
	lua_setfield(L, -2, "updates_found");
	lua_pushcfunction(L, l_note);
	lua_setfield(L, -2, "updates_note");
	lua_pushcfunction(L, l_day);
	lua_setfield(L, -2, "updates_day");
	lua_pushcfunction(L, l_problem);
	lua_setfield(L, -2, "updates_problem");
	lua_pushcfunction(L, l_manager_exe);
	lua_setfield(L, -2, "manager_exe");
	lua_pushcfunction(L, l_open_manager);
	lua_setfield(L, -2, "open_manager");
	lua_pushstring(L, RQ_STAGE);
	lua_setfield(L, -2, "rq_stage");
	lua_pop(L, 1);
	if (luaL_loadbuffer(L, rq_updates_lua, rq_updates_lua_len, "=updates") != LUA_OK) {
		rq_log("updates: %s", lua_tostring(L, -1));
		lua_pop(L, 1);
		return;
	}
	lua_pushvalue(L, rq_index);
	rq_private_push(L);
	if (lua_pcall(L, 2, 0, 0) != LUA_OK) {
		rq_log("updates: %s", lua_tostring(L, -1));
		lua_pop(L, 1);
	}
}

#endif /* RQ_MODLOADER */
