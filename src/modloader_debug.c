/* Copyright (C) 2026 Rance Quest modding fork
 *
 * Hold F3 for the debug action list. Rendering Stats is an engine toggle
 * (OutFox-style, key 6). Mods only append rows through rq.debug.action.
 * The frame and CPU times behind Rendering Stats are kept always, for rq.debug.stats (2.69.0).
 */

#ifdef RQ_MODLOADER

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>

#include "lua.h"
#include "lauxlib.h"

#include "system4.h"
#include "system4/utfsjis.h"

#include "gfx/gfx.h"
#include "gfx/font.h"
#include "input.h"
#include "modloader.h"
#include "modloader_priv.h"
#include "xsystem4.h"

#define DEBUG_MAX 32

enum {
	ACT_PRESS = 0,
	ACT_STATS,
	ACT_VOL_UP,
	ACT_VOL_DOWN,
	ACT_MUTE
};

struct debug_action {
	int used;
	int builtin;
	int toggle;
	int kind;
	int on;
	int vk;
	int ref;
	int down_prev;
	char id[40];
	char label[80];
	char key[16];
	char page[24];
	char mod[64];
};

static struct debug_action g_act[DEBUG_MAX];
static int g_ready;
static int g_stats_on;
static int g_pending_toggle;
static int g_primed;
static int g_in_press;

static int g_vpf;
static double g_memory_mb;
static int g_verts;

/* Frame and CPU times (2.69.0), kept always so rq.debug.stats can answer: two clock reads a
 * present and one an update; the process's CPU time and memory once a second. The second rolls
 * over on the updates, as a still screen draws no frame. */
static uint64_t g_freq;
static uint64_t g_first;	/* the first present */
static uint64_t g_last;		/* the last present */
static uint64_t g_frames;	/* presents after the first */
static uint64_t g_updates;	/* sact_Update calls, drawn or not */
static double g_frame_ms;	/* time between presents, smoothed */
static double g_swap_ms;	/* time in SDL_GL_SwapWindow, smoothed */
static double g_swap_total_ms;	/* time in SDL_GL_SwapWindow since the first present */
static double g_worst_ms;	/* the longest frame of the last whole second */
static double g_worst_run;	/* the longest frame of the second under way */
static uint64_t g_sec;		/* when the second under way began */
static uint64_t g_sec_updates;	/* g_updates then */
static double g_sec_cpu_ms;	/* the process's CPU time then */
static double g_cpu;		/* the process's CPU time in the last whole second, % of one core */
static double g_ups;		/* sact_Update calls a second, over the last whole second */
static uint64_t g_sec_frames;	/* g_frames when the second under way began */
static double g_fps;		/* presents a second, over the last whole second */
static int g_shown;		/* at the last tick: 1 the F3 menu on screen, 2 Rendering Stats */
static int g_frame_once;	/* one frame asked for, to take the F3 menu or the stats off */

const char *rq_lua_caller_mod(lua_State *L);

static int id_ok(const char *id)
{
	int i, n;
	if (!id || !id[0])
		return 0;
	n = (int)strlen(id);
	if (n <= 0 || n >= 40)
		return 0;
	for (i = 0; i < n; i++) {
		unsigned char c = (unsigned char)id[i];
		if (c <= 32 || c >= 127)
			return 0;
	}
	return 1;
}

static struct debug_action *find_id(const char *id)
{
	int i;
	for (i = 0; i < DEBUG_MAX; i++) {
		if (g_act[i].used && !strcmp(g_act[i].id, id))
			return &g_act[i];
	}
	return NULL;
}

static int engine_id(const char *id)
{
	return id && (!strcmp(id, "rendering-stats") || !strcmp(id, "master-up")
		|| !strcmp(id, "master-down") || !strcmp(id, "master-mute"));
}

static int reserved_vk(int vk)
{
	return vk == VK_F3 || vk == VK_6 || vk == VK_ADD || vk == VK_SUBTRACT || vk == VK_M;
}

static void clear_action(struct debug_action *a, lua_State *L)
{
	if (a->ref != LUA_NOREF && L)
		luaL_unref(L, LUA_REGISTRYINDEX, a->ref);
	memset(a, 0, sizeof *a);
	a->ref = LUA_NOREF;
}

static void place_builtin(const char *id, const char *label, const char *key,
		int vk, int kind, int toggle)
{
	struct debug_action *a;
	int i;
	a = find_id(id);
	if (a)
		return;
	for (i = 0; i < DEBUG_MAX; i++) {
		if (!g_act[i].used) {
			a = &g_act[i];
			break;
		}
	}
	if (!a)
		return;
	memset(a, 0, sizeof *a);
	a->used = 1;
	a->builtin = 1;
	a->toggle = toggle;
	a->kind = kind;
	a->vk = vk;
	a->ref = LUA_NOREF;
	snprintf(a->id, sizeof a->id, "%s", id);
	snprintf(a->label, sizeof a->label, "%s", label);
	snprintf(a->key, sizeof a->key, "%s", key);
	snprintf(a->page, sizeof a->page, "Main");
	snprintf(a->mod, sizeof a->mod, "engine");
}

static void ensure_builtin(void)
{
	if (!g_ready)
		return;
	place_builtin("rendering-stats", "Rendering Stats", "Key 6", VK_6, ACT_STATS, 1);
	place_builtin("master-up", "Increase Master by 10%", "Key +", VK_ADD, ACT_VOL_UP, 0);
	place_builtin("master-down", "Reduce Master by 10%", "Key -", VK_SUBTRACT, ACT_VOL_DOWN, 0);
	place_builtin("master-mute", "Mute Master", "Key M", VK_M, ACT_MUTE, 1);
}

void rq_debug_init(void)
{
	int i;
	if (g_ready)
		return;
	memset(g_act, 0, sizeof g_act);
	for (i = 0; i < DEBUG_MAX; i++)
		g_act[i].ref = LUA_NOREF;
	g_ready = 1;
	g_pending_toggle = 0;
	g_stats_on = 0;
	ensure_builtin();
}

void rq_debug_unload_mod(const char *mod)
{
	lua_State *L;
	int i;
	if (!g_ready || !mod || !mod[0])
		return;
	L = rq_lua();
	for (i = 0; i < DEBUG_MAX; i++) {
		if (!g_act[i].used || g_act[i].builtin)
			continue;
		if (strcmp(g_act[i].mod, mod) != 0)
			continue;
		clear_action(&g_act[i], L);
	}
}

static int remove_id(const char *id)
{
	struct debug_action *a;
	if (!id_ok(id))
		return 0;
	if (engine_id(id))
		return 0;
	a = find_id(id);
	if (!a)
		return 1;
	clear_action(a, rq_lua());
	return 1;
}

int rq_debug_swallows(int code)
{
	int i;
	if (!g_ready)
		return 0;
	if (code == VK_F3)
		return 1;
	if (!key_is_down_raw(VK_F3))
		return 0;
	for (i = 0; i < DEBUG_MAX; i++) {
		if (g_act[i].used && g_act[i].vk == code)
			return 1;
	}
	return 0;
}

int rq_debug_wants_frame(void)
{
	if (!g_ready)
		return 0;
	if (g_frame_once || key_is_down_raw(VK_F3))
		return 1;
	/* 2.69.0: Rendering Stats asks for a frame four times a second to show its numbers; it asked
	 * on every update, so a still screen drew for it alone and the stats never showed one. */
	return g_stats_on && (!g_last || SDL_GetPerformanceCounter() - g_last >= g_freq / 4);
}

void rq_debug_add_verts(int n)
{
	if (n > 0)
		g_verts += n;
}

#ifdef _WIN32
typedef struct rq_pmc {
	unsigned long cb;
	unsigned long page_faults;
	size_t peak_working_set;
	size_t working_set;
	size_t quota_peak_paged;
	size_t quota_paged;
	size_t quota_peak_nonpaged;
	size_t quota_nonpaged;
	size_t pagefile;
	size_t peak_pagefile;
} rq_pmc;

__declspec(dllimport) int __stdcall GetProcessMemoryInfo(void *process, rq_pmc *pmc, unsigned long cb);
__declspec(dllimport) void *__stdcall GetCurrentProcess(void);

typedef struct rq_filetime {
	unsigned long low;
	unsigned long high;
} rq_filetime;

__declspec(dllimport) int __stdcall GetProcessTimes(void *process, rq_filetime *created,
	rq_filetime *exited, rq_filetime *kernel, rq_filetime *user);
#endif

static void sample_memory(void)
{
#ifdef _WIN32
	rq_pmc pmc;
	memset(&pmc, 0, sizeof pmc);
	pmc.cb = sizeof pmc;
	if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc))
		g_memory_mb = (double)pmc.working_set / (1024.0 * 1024.0);
#endif
}

/* The CPU time of every thread of the game since it started, in ms. */
static double process_cpu_ms(void)
{
#ifdef _WIN32
	rq_filetime c, e, k, u;
	if (!GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u))
		return 0.0;
	uint64_t t = ((((uint64_t)k.high) << 32) | k.low) + ((((uint64_t)u.high) << 32) | u.low);
	return (double)t / 10000.0;
#else
	return (double)clock() * 1000.0 / CLOCKS_PER_SEC;
#endif
}

static double ticks_ms(uint64_t ticks)
{
	return g_freq ? (double)ticks * 1000.0 / (double)g_freq : 0.0;
}

/* The last whole second's numbers. */
static void roll_second(uint64_t now)
{
	double secs = ticks_ms(now - g_sec) / 1000.0;
	double cpu = process_cpu_ms();
	g_cpu = (cpu - g_sec_cpu_ms) / (secs * 10.0);
	g_ups = (double)(g_updates - g_sec_updates) / secs;
	g_fps = (double)(g_frames - g_sec_frames) / secs;
	g_worst_ms = g_worst_run;
	g_worst_run = 0.0;
	g_sec = now;
	g_sec_updates = g_updates;
	g_sec_frames = g_frames;
	g_sec_cpu_ms = cpu;
	sample_memory();
}

void rq_debug_on_update(void)
{
	uint64_t now;
	g_updates++;
	if (!g_first)
		return;
	now = SDL_GetPerformanceCounter();
	if (now - g_sec >= g_freq)
		roll_second(now);
}

void rq_debug_on_present(uint64_t swap_start, uint64_t swap_end)
{
	uint64_t now = swap_end;
	double frame, swap;
	if (!g_freq)
		g_freq = SDL_GetPerformanceFrequency();
	swap = swap_end > swap_start ? ticks_ms(swap_end - swap_start) : 0.0;
	g_vpf = g_verts;
	g_verts = 0;
	g_frame_once = 0;
	if (!g_first) {
		g_first = g_last = g_sec = now;
		g_sec_updates = g_updates;
		g_sec_frames = g_frames;
		g_sec_cpu_ms = process_cpu_ms();
		sample_memory();
		return;
	}
	frame = ticks_ms(now - g_last);
	g_last = now;
	g_frames++;
	g_swap_total_ms += swap;
	if (g_frames == 1) {
		g_frame_ms = frame;
		g_swap_ms = swap;
	} else {
		g_frame_ms = g_frame_ms * 0.9 + frame * 0.1;
		g_swap_ms = g_swap_ms * 0.9 + swap * 0.1;
	}
	if (frame > g_worst_run)
		g_worst_run = frame;
}

static double avg_fps(void)
{
	double ms = g_first ? ticks_ms(g_last - g_first) : 0.0;
	return ms > 0.0 ? (double)g_frames * 1000.0 / ms : 0.0;
}

static void cut_copy(char *dst, size_t n, const char *src)
{
	snprintf(dst, n, "%s", src ? src : "");
}

/* rq.debug.stats(): the frame and CPU times, smoothed and counted, and the GPU and the monitor. */
int rq_lua_debug_stats(lua_State *L)
{
	struct gfx_gpu_info gi;
	uint64_t now;
	if (!g_freq)
		g_freq = SDL_GetPerformanceFrequency();
	now = SDL_GetPerformanceCounter();
	gfx_gpu_info(&gi);
	lua_createtable(L, 0, 24);
	lua_pushnumber(L, g_fps);
	lua_setfield(L, -2, "fps");
	lua_pushnumber(L, avg_fps());
	lua_setfield(L, -2, "avg_fps");
	lua_pushnumber(L, g_frame_ms);
	lua_setfield(L, -2, "frame_ms");
	lua_pushnumber(L, g_worst_ms);
	lua_setfield(L, -2, "worst_ms");
	lua_pushnumber(L, g_swap_ms);
	lua_setfield(L, -2, "swap_ms");
	lua_pushnumber(L, g_cpu);
	lua_setfield(L, -2, "cpu");
	lua_pushnumber(L, g_ups);
	lua_setfield(L, -2, "updates_per_second");
	lua_pushnumber(L, g_memory_mb);
	lua_setfield(L, -2, "memory_mb");
	lua_pushinteger(L, (lua_Integer)g_frames);
	lua_setfield(L, -2, "frames");
	lua_pushinteger(L, (lua_Integer)g_updates);
	lua_setfield(L, -2, "updates");
	lua_pushnumber(L, g_first ? ticks_ms(now - g_first) : 0.0);
	lua_setfield(L, -2, "time_ms");
	lua_pushnumber(L, process_cpu_ms());
	lua_setfield(L, -2, "cpu_ms");
	lua_pushnumber(L, g_swap_total_ms);
	lua_setfield(L, -2, "swap_total_ms");
	lua_pushstring(L, gi.renderer);
	lua_setfield(L, -2, "gpu");
	lua_pushstring(L, gi.vendor);
	lua_setfield(L, -2, "gl_vendor");
	lua_pushstring(L, gi.version);
	lua_setfield(L, -2, "gl_version");
	lua_pushstring(L, gi.monitor);
	lua_setfield(L, -2, "monitor");
	lua_pushinteger(L, gi.refresh);
	lua_setfield(L, -2, "refresh");
	lua_pushstring(L, gi.shown_by);
	lua_setfield(L, -2, "shown_by");
	lua_pushboolean(L, gi.copied);
	lua_setfield(L, -2, "copied");
	lua_pushboolean(L, gi.vsync);
	lua_setfield(L, -2, "vsync");
	{
		int n;
		size_t bytes;
		unsigned long drops, decodes;
		rq_image_stats(&n, &bytes, &drops, &decodes);
		lua_pushinteger(L, n);
		lua_setfield(L, -2, "pictures");
		lua_pushnumber(L, (double)bytes / (1024.0 * 1024.0));
		lua_setfield(L, -2, "picture_mb");
		lua_pushinteger(L, (lua_Integer)decodes);
		lua_setfield(L, -2, "picture_decodes");
		lua_pushinteger(L, (lua_Integer)drops);
		lua_setfield(L, -2, "picture_drops");
	}
	{
		/* 2.73.0: the mods' models of their own files. */
		int n;
		size_t bytes;
		rq_model_stats(&n, &bytes);
		lua_pushinteger(L, n);
		lua_setfield(L, -2, "models");
		lua_pushnumber(L, (double)bytes / (1024.0 * 1024.0));
		lua_setfield(L, -2, "model_mb");
	}
	{
		/* 2.72.0: HD mode. */
		struct gfx_hd_stats hs;
		gfx_hd_stats(&hs);
		lua_pushboolean(L, hs.shown);
		lua_setfield(L, -2, "hd");
		lua_pushnumber(L, hs.pass_ms);
		lua_setfield(L, -2, "hd_ms");
		lua_pushinteger(L, (lua_Integer)hs.frames);
		lua_setfield(L, -2, "hd_frames");
		lua_pushinteger(L, (lua_Integer)hs.swaps_1x);
		lua_setfield(L, -2, "hd_fallbacks");
		lua_pushinteger(L, (lua_Integer)hs.companions);
		lua_setfield(L, -2, "hd_texts");
		lua_pushnumber(L, hs.companion_mb);
		lua_setfield(L, -2, "hd_text_mb");
		lua_pushinteger(L, (lua_Integer)hs.pictures);
		lua_setfield(L, -2, "hd_pictures");
		lua_pushnumber(L, hs.picture_mb);
		lua_setfield(L, -2, "hd_picture_mb");
	}
	{
		/* 2.87.0: the wide frame. */
		struct gfx_wide_stats ws;
		gfx_wide_stats(&ws);
		lua_pushboolean(L, ws.shown);
		lua_setfield(L, -2, "wide");
		lua_pushinteger(L, (lua_Integer)ws.frames);
		lua_setfield(L, -2, "wide_frames");
		lua_pushinteger(L, (lua_Integer)ws.fallbacks);
		lua_setfield(L, -2, "wide_fallbacks");
		if (ws.why) {
			lua_pushstring(L, ws.why);
			lua_setfield(L, -2, "wide_why");
		}
	}
	return 1;
}

static void call_press(struct debug_action *a)
{
	lua_State *L;
	if (!a || a->builtin || a->ref == LUA_NOREF || g_in_press)
		return;
	L = rq_lua();
	if (!L)
		return;
	g_in_press = 1;
	lua_rawgeti(L, LUA_REGISTRYINDEX, a->ref);
	if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
		rq_log("debug action %s: %s", a->id, lua_tostring(L, -1));
		lua_pop(L, 1);
	}
	g_in_press = 0;
}

void rq_debug_tick(void)
{
	int i, nfire, fire[DEBUG_MAX];
	int f3;
	if (!g_ready)
		return;
	ensure_builtin();
	if (g_pending_toggle) {
		g_stats_on = !g_stats_on;
		g_pending_toggle = 0;
	}
	for (i = 0; i < DEBUG_MAX; i++) {
		if (!g_act[i].used)
			continue;
		if (g_act[i].kind == ACT_STATS)
			g_act[i].on = g_stats_on;
		else if (g_act[i].kind == ACT_MUTE)
			g_act[i].on = rq_sound_master_muted();
	}
	f3 = key_is_down_raw(VK_F3) ? 1 : 0;
	/* A frame to take the menu or the stats off the screen when they close (2.69.0: a still
	 * screen draws only when asked). */
	{
		int shown = (f3 ? 1 : 0) | (g_stats_on ? 2 : 0);
		if (g_shown & ~shown)
			g_frame_once = 1;
		g_shown = shown;
	}
	nfire = 0;
	for (i = 0; i < DEBUG_MAX; i++) {
		int down;
		if (!g_act[i].used)
			continue;
		down = key_is_down_raw((enum sact_keycode)g_act[i].vk) ? 1 : 0;
		if (!g_primed) {
			g_act[i].down_prev = down;
			continue;
		}
		if (f3 && down && !g_act[i].down_prev) {
			if (g_act[i].kind == ACT_STATS)
				g_pending_toggle = 1;
			else if (g_act[i].kind == ACT_VOL_UP)
				rq_sound_master_add(10);
			else if (g_act[i].kind == ACT_VOL_DOWN)
				rq_sound_master_add(-10);
			else if (g_act[i].kind == ACT_MUTE)
				rq_sound_master_toggle_mute();
			else if (nfire < DEBUG_MAX)
				fire[nfire++] = i;
		}
		g_act[i].down_prev = down;
	}
	g_primed = 1;
	for (i = 0; i < nfire; i++) {
		if (g_act[fire[i]].used)
			call_press(&g_act[fire[i]]);
	}
}

static void row_label(const struct debug_action *a, char *dst, int n)
{
	if (a->toggle)
		snprintf(dst, n, "%s: %s", a->label, a->on ? "On" : "Off");
	else
		snprintf(dst, n, "%s", a->label);
}

int rq_debug_snapshot(struct rq_debug_view *out)
{
	int i, n, menu;
	if (!out)
		return 0;
	memset(out, 0, sizeof *out);
	if (!g_ready)
		return 0;
	menu = key_is_down_raw(VK_F3) ? 1 : 0;
	if (!menu && !g_stats_on)
		return 0;
	out->menu = menu;
	out->stats = g_stats_on;
	for (i = 0; i < DEBUG_MAX; i++) {
		if (!g_act[i].used)
			continue;
		if (g_act[i].kind == ACT_STATS)
			g_act[i].on = g_stats_on;
		else if (g_act[i].kind == ACT_MUTE)
			g_act[i].on = rq_sound_master_muted();
	}
	n = 0;
	for (i = 0; i < DEBUG_MAX && n < RQ_DEBUG_ACTIONS; i++) {
		struct rq_debug_row *row;
		if (!g_act[i].used)
			continue;
		row = &out->actions[n++];
		snprintf(row->id, sizeof row->id, "%s", g_act[i].id);
		snprintf(row->key, sizeof row->key, "%s", g_act[i].key);
		snprintf(row->page, sizeof row->page, "%s", g_act[i].page);
		row_label(&g_act[i], row->label, (int)sizeof row->label);
		row->on = g_act[i].on ? 1 : 0;
	}
	out->nactions = n;
	if (!g_stats_on)
		return 1;
	out->fps = g_fps;
	out->avg_fps = avg_fps();
	out->memory_mb = g_memory_mb;
	out->vpf = g_vpf;
	out->frame_ms = g_frame_ms;
	out->worst_ms = g_worst_ms;
	out->swap_ms = g_swap_ms;
	out->cpu = g_cpu;
	out->updates = g_ups;
	{
		struct gfx_gpu_info gi;
		gfx_gpu_info(&gi);
		cut_copy(out->gpu, sizeof out->gpu, gi.renderer);
		cut_copy(out->monitor, sizeof out->monitor, gi.monitor);
		cut_copy(out->shown_by, sizeof out->shown_by, gi.shown_by);
		out->refresh = gi.refresh;
		out->copied = gi.copied ? 1 : 0;
		out->vsync = gi.vsync ? 1 : 0;
	}
	{
		struct gfx_hd_stats hs;
		gfx_hd_stats(&hs);
		out->hd = hs.shown;
		out->hd_ms = hs.pass_ms;
		out->hd_texts = (int)hs.companions;
		out->hd_text_mb = hs.companion_mb;
	}
	{
		struct gfx_wide_stats ws;
		gfx_wide_stats(&ws);
		out->wide = ws.shown;
		out->wide_asked = ws.asked;
		out->wide_w = ws.frame_w;
		out->wide_h = ws.frame_h;
		out->wide_left = ws.left;
		out->wide_right = ws.right;
		cut_copy(out->wide_why, sizeof out->wide_why, ws.why ? ws.why : "");
	}
	rq_ui_layers(out->screen, (int)sizeof out->screen, out->overlays,
		RQ_DEBUG_OV, &out->nov);
	if (menu && out->nov < RQ_DEBUG_OV) {
		int k, have = 0;
		for (k = 0; k < out->nov; k++) {
			if (!strcmp(out->overlays[k], "debug"))
				have = 1;
		}
		if (!have) {
			snprintf(out->overlays[out->nov], sizeof out->overlays[0], "debug");
			out->nov++;
		}
	}
	return 1;
}

static void make_ts(struct text_style *ts)
{
	memset(ts, 0, sizeof *ts);
	ts->face = FONT_GOTHIC;
	ts->size = 16.0f;
	ts->weight = FW_NORMAL;
	ts->edge_left = 1.0f;
	ts->edge_up = 1.0f;
	ts->edge_right = 1.0f;
	ts->edge_down = 1.0f;
	ts->color.r = 245;
	ts->color.g = 245;
	ts->color.b = 245;
	ts->color.a = 255;
	ts->edge_color.a = 255;
	ts->scale_x = 1.0f;
	ts->space_scale_x = 1.0f;
}

static void draw_text(int x, int y, const char *utf)
{
	struct text_style ts;
	Texture t;
	Rectangle r;
	char *sjis;
	int tw, th;
	if (!utf || !utf[0])
		return;
	make_ts(&ts);
	sjis = rq_utf2sjis(utf, 0);
	if (!sjis)
		return;
	tw = (int)ceilf(gfx_size_text(&ts, sjis)) + 8;
	if (tw < 16)
		tw = 16;
	th = 22;
	gfx_init_texture_rgba(&t, tw, th, (SDL_Color){ 0, 0, 0, 0 });
	gfx_render_text(&t, 0.0f, 0, sjis, &ts, false);
	free(sjis);
	r = RECT(x, y, t.w, t.h);
	gfx_render_texture(&t, &r);
	gfx_delete_texture(&t);
}

static void draw_rect(int x, int y, int w, int h, int r, int g, int b, int a)
{
	Texture t;
	Rectangle rect;
	SDL_Color col;
	if (w <= 0 || h <= 0)
		return;
	col = (SDL_Color){ (uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)a };
	gfx_init_texture_rgba(&t, w, h, col);
	rect = RECT(x, y, w, h);
	gfx_render_texture(&t, &rect);
	gfx_delete_texture(&t);
}

static int page_seen(const char pages[][24], int n, const char *page)
{
	int i;
	for (i = 0; i < n; i++) {
		if (!strcmp(pages[i], page))
			return 1;
	}
	return 0;
}

static void draw_rows(const struct rq_debug_view *v, const char *page, int *y, int *widest)
{
	int i;
	for (i = 0; i < v->nactions; i++) {
		char line[128];
		int w;
		if (strcmp(v->actions[i].page, page) != 0)
			continue;
		snprintf(line, sizeof line, "%s  %s", v->actions[i].key, v->actions[i].label);
		w = (int)strlen(line) * 9 + 24;
		if (w > *widest)
			*widest = w;
		draw_text(16, *y, line);
		*y += 18;
	}
}

void rq_debug_draw(void)
{
	struct rq_debug_view v;
	char pages[RQ_DEBUG_ACTIONS][24];
	int npages = 0;
	int i, y, widest, sw;
	if (!rq_debug_snapshot(&v))
		return;
	sw = config.view_width > 0 ? config.view_width : 1024;
	if (v.menu) {
		int nmain = 0;
		y = 12;
		widest = 160;
		for (i = 0; i < v.nactions; i++) {
			if (!strcmp(v.actions[i].page, "Main"))
				nmain++;
		}
		draw_rect(8, 8, 460, 20 + 18 * (nmain + v.nactions + 6), 12, 16, 28, 210);
		draw_text(16, y, "Main");
		y += 18;
		y += 18;
		draw_rows(&v, "Main", &y, &widest);
		for (i = 0; i < v.nactions; i++) {
			if (!strcmp(v.actions[i].page, "Main"))
				continue;
			if (page_seen(pages, npages, v.actions[i].page))
				continue;
			if (npages < RQ_DEBUG_ACTIONS) {
				snprintf(pages[npages], sizeof pages[0], "%s", v.actions[i].page);
				npages++;
			}
		}
		for (i = 0; i < npages; i++) {
			y += 6;
			draw_text(16, y, pages[i]);
			y += 18;
			y += 18;
			draw_rows(&v, pages[i], &y, &widest);
		}
		(void)widest;
	}
	if (!v.stats)
		return;
	{
		char lines[15][128];
		int nl = 0;
		int x = sw - 372;
		int yy = 8;
		snprintf(lines[nl++], sizeof lines[0], "FPS %.1f, average %.1f", v.fps, v.avg_fps);
		snprintf(lines[nl++], sizeof lines[0], "Frame %.2f ms, worst %.2f ms", v.frame_ms, v.worst_ms);
		snprintf(lines[nl++], sizeof lines[0], "Swap %.2f ms, VSync %s", v.swap_ms,
			 v.vsync ? "on" : "off");
		snprintf(lines[nl++], sizeof lines[0], "CPU %.0f%% of a core", v.cpu);
		snprintf(lines[nl++], sizeof lines[0], "Updates %.0f a second", v.updates);
		snprintf(lines[nl++], sizeof lines[0], "Memory %.1f MB", v.memory_mb);
		snprintf(lines[nl++], sizeof lines[0], "VPF %d", v.vpf);
		if (v.gpu[0])
			snprintf(lines[nl++], sizeof lines[0], "GPU %s", v.gpu);
		if (v.monitor[0] && v.refresh > 0)
			snprintf(lines[nl++], sizeof lines[0], "%s, %d Hz", v.monitor, v.refresh);
		else if (v.monitor[0])
			snprintf(lines[nl++], sizeof lines[0], "%s", v.monitor);
		if (v.copied)
			snprintf(lines[nl++], sizeof lines[0], "Shown by %s, copied", v.shown_by);
		if (v.hd)
			snprintf(lines[nl++], sizeof lines[0], "HD %.2f ms, text %d (%.1f MB)", v.hd_ms,
				 v.hd_texts, v.hd_text_mb);
		/* 2.87.0: the wide frame, when a mod asks for it. */
		if (v.wide)
			snprintf(lines[nl++], sizeof lines[0], "Wide %dx%d, bands %.1f and %.1f", v.wide_w,
				 v.wide_h, v.wide_left, v.wide_right);
		else if (v.wide_asked)
			snprintf(lines[nl++], sizeof lines[0], "Wide off: %s", v.wide_why);
		snprintf(lines[nl++], sizeof lines[0], "%s", v.screen[0] ? v.screen : "other");
		if (x < 8)
			x = 8;
		draw_rect(x, 8, 360, 18 * (nl + v.nov) + 16, 12, 16, 28, 210);
		for (i = 0; i < nl; i++) {
			draw_text(x + 8, yy, lines[i]);
			yy += 18;
		}
		for (i = 0; i < v.nov; i++) {
			draw_text(x + 8, yy, v.overlays[i]);
			yy += 18;
		}
	}
}

int rq_lua_debug_action(lua_State *L)
{
	const char *id, *label, *key, *page, *mod;
	struct debug_action *slot;
	int vk, ref, i;
	if (!g_ready)
		rq_debug_init();
	if (lua_type(L, 1) == LUA_TSTRING) {
		if (!remove_id(lua_tostring(L, 1)))
			return luaL_error(L, "debug.action: cannot remove that id");
		lua_pushboolean(L, 1);
		return 1;
	}
	luaL_checktype(L, 1, LUA_TTABLE);
	lua_getfield(L, 1, "id");
	id = lua_tostring(L, -1);
	lua_getfield(L, 1, "label");
	label = lua_tostring(L, -1);
	lua_getfield(L, 1, "key");
	key = lua_tostring(L, -1);
	lua_getfield(L, 1, "page");
	page = lua_tostring(L, -1);
	lua_getfield(L, 1, "onPress");
	if (!id_ok(id))
		return luaL_error(L, "debug.action: id required");
	if (!label && !key && lua_isnil(L, -1)) {
		if (!remove_id(id))
			return luaL_error(L, "debug.action: cannot remove that id");
		lua_pushboolean(L, 1);
		return 1;
	}
	if (!label || !label[0] || strlen(label) >= 80)
		return luaL_error(L, "debug.action: label required");
	if (!key || !key[0] || strlen(key) >= 16)
		return luaL_error(L, "debug.action: key required");
	if (!lua_isfunction(L, -1))
		return luaL_error(L, "debug.action: onPress function required");
	if (engine_id(id))
		return luaL_error(L, "debug.action: that id is engine-owned");
	vk = rq_key_from_name(key);
	if (vk < 0)
		return luaL_error(L, "debug.action: unknown key");
	if (reserved_vk(vk))
		return luaL_error(L, "debug.action: that key is reserved");
	if (!page || !page[0])
		page = "Main";
	if (strlen(page) >= 24)
		return luaL_error(L, "debug.action: page is too long");
	slot = find_id(id);
	if (!slot) {
		for (i = 0; i < DEBUG_MAX; i++) {
			if (!g_act[i].used) {
				slot = &g_act[i];
				break;
			}
		}
	}
	if (!slot)
		return luaL_error(L, "debug.action: too many actions");
	if (slot->builtin)
		return luaL_error(L, "debug.action: that row is engine-owned");
	lua_pushvalue(L, -1);
	ref = luaL_ref(L, LUA_REGISTRYINDEX);
	if (slot->used && slot->ref != LUA_NOREF)
		luaL_unref(L, LUA_REGISTRYINDEX, slot->ref);
	memset(slot, 0, sizeof *slot);
	slot->used = 1;
	slot->vk = vk;
	slot->ref = ref;
	slot->down_prev = key_is_down_raw((enum sact_keycode)vk) ? 1 : 0;
	snprintf(slot->id, sizeof slot->id, "%s", id);
	snprintf(slot->label, sizeof slot->label, "%s", label);
	snprintf(slot->key, sizeof slot->key, "%s", key);
	snprintf(slot->page, sizeof slot->page, "%s", page);
	mod = rq_lua_caller_mod(L);
	snprintf(slot->mod, sizeof slot->mod, "%s", mod ? mod : "lua");
	lua_pushboolean(L, 1);
	return 1;
}

#endif /* RQ_MODLOADER */
