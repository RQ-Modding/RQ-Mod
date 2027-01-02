/* Copyright (C) 2026 Rance Quest modding fork
 *
 * In-engine Lua host. Called from apply_game_specific_hacks after ain_open.
 * No IAT/RVA inject. Camera-zoom / skip-network-popup stay as Lua in mods\.
 */

#ifdef RQ_MODLOADER

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <math.h>
#include <ctype.h>
#include <time.h>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <direct.h>
#endif

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

#include "cJSON.h"
#include "system4.h"
#include "system4/ain.h"
#include "system4/instructions.h"
#include "system4/string.h"
#include "system4/utfsjis.h"

#include "modloader.h"
#include "modloader_priv.h"
#include "modloader_order.h"
#include "profile.h"
#include "vm.h"
#include "vm/heap.h"
#include "xsystem4.h"

char g_rq_game_dir[RQ_PATH_MAX];
char g_rq_mods_dir[RQ_PATH_MAX];
char g_rq_logs_dir[RQ_PATH_MAX];
char g_rq_exe_dir[RQ_PATH_MAX];
FILE *g_rq_log;
int g_rq_verbose;
int g_rq_terminal;
int g_rq_skip_sdl;
static int g_rq_console;

static struct ain *g_ain;
static lua_State *g_L;

lua_State *rq_lua(void)
{
	return g_L;
}

#ifdef _WIN32
int rq_wpath(const char *path, wchar_t *out, int n)
{
	if (!path || !out || n <= 0)
		return 0;
	return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, out, n) > 0;
}

int rq_utf8_name(const wchar_t *name, char *out, int n)
{
	if (!name || !out || n <= 0)
		return 0;
	return WideCharToMultiByte(CP_UTF8, 0, name, -1, out, n, NULL, NULL) > 0;
}

FILE *rq_fopen(const char *path, const char *mode)
{
	wchar_t wp[RQ_PATH_MAX], wm[16];
	if (!path || !mode)
		return NULL;
	if (!rq_wpath(path, wp, RQ_PATH_MAX))
		return GetLastError() == ERROR_NO_UNICODE_TRANSLATION ? fopen(path, mode) : NULL;
	if (!rq_wpath(mode, wm, (int)(sizeof wm / sizeof wm[0])))
		return NULL;
	return _wfopen(wp, wm);
}

unsigned long rq_file_attrs(const char *path)
{
	wchar_t wp[RQ_PATH_MAX];
	if (!rq_wpath(path, wp, RQ_PATH_MAX))
		return INVALID_FILE_ATTRIBUTES;
	return GetFileAttributesW(wp);
}

int rq_move_file(const char *from, const char *to, unsigned long flags)
{
	wchar_t wf[RQ_PATH_MAX], wt[RQ_PATH_MAX];
	if (!rq_wpath(from, wf, RQ_PATH_MAX) || !rq_wpath(to, wt, RQ_PATH_MAX))
		return 0;
	return MoveFileExW(wf, wt, flags) != 0;
}
#else
FILE *rq_fopen(const char *path, const char *mode)
{
	return fopen(path, mode);
}
#endif

static void rq_vlog(const char *tag, const char *fmt, va_list ap)
{
	char buf[1024];
	const char *t = (tag && *tag) ? tag : "rqmod";
	vsnprintf(buf, sizeof buf, fmt, ap);
	rq_crash_note_log(buf);
	fprintf(stderr, "[%s] %s\n", t, buf);
	fflush(stderr);
	if (g_rq_log) {
		fprintf(g_rq_log, "[%s] %s\n", t, buf);
		fflush(g_rq_log);
	}
}

void rq_log(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	rq_vlog("rqmod", fmt, ap);
	va_end(ap);
}

void rq_log_tag(const char *tag, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	rq_vlog(tag, fmt, ap);
	va_end(ap);
}

void rq_format_sp_now(char *buf, size_t n)
{
#ifdef _WIN32
	SYSTEMTIME utc, sp;
	TIME_ZONE_INFORMATION tzi;

	if (!buf || !n)
		return;
	memset(&tzi, 0, sizeof tzi);
	/* UTC = local + bias; America/Sao_Paulo is UTC-3 (no DST since 2019). */
	tzi.Bias = 180;
	GetSystemTime(&utc);
	if (!SystemTimeToTzSpecificLocalTime(&tzi, &utc, &sp))
		sp = utc;
	snprintf(buf, n, "%02d/%02d/%04d %02d:%02d",
		 (int)sp.wDay, (int)sp.wMonth, (int)sp.wYear,
		 (int)sp.wHour, (int)sp.wMinute);
#else
	time_t t = time(NULL);
	struct tm tm;
	t -= 3 * 3600;
	gmtime_r(&t, &tm);
	snprintf(buf, n, "%02d/%02d/%04d %02d:%02d",
		 tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900,
		 tm.tm_hour, tm.tm_min);
#endif
}

void rq_window_title(char *buf, size_t n, const char *game_utf)
{
	const char *game = (game_utf && *game_utf) ? game_utf : "Rance Quest";
	const char *stamp = rq_build_stamp();
	const char *gap = RQ_STAGE[0] ? " " : ""; /* "Public Beta" after the version (2.59.2) */
	if (!buf || !n)
		return;
	if (stamp && *stamp)
		snprintf(buf, n, "%s - RQ MOD " RQ_VERSION "%s" RQ_STAGE " - Build %s", game, gap, stamp);
	else
		snprintf(buf, n, "%s - RQ MOD " RQ_VERSION "%s" RQ_STAGE, game, gap);
}

static void rq_print_banner(void)
{
	char opened[32];
	char title[256];
	const char *stamp = rq_build_stamp();

	rq_window_title(title, sizeof title, "Rance Quest");
	rq_format_sp_now(opened, sizeof opened);
	fprintf(stderr, "%s\n", title);
	fprintf(stderr, "Opened %s\n", opened);
	fflush(stderr);
	if (g_rq_log) {
		fprintf(g_rq_log, "%s\nOpened %s\n", title, opened);
		fflush(g_rq_log);
	}
	(void)stamp;
}

#ifdef _WIN32
static void rq_open_terminal(void)
{
	FILE *con;
	if (!g_rq_terminal || g_rq_console)
		return;
	if (!GetConsoleWindow()) {
		if (!AllocConsole())
			return;
		SetConsoleTitleA("Rance Quest mod log");
	}
	SetConsoleOutputCP(CP_UTF8);
	SetConsoleCP(CP_UTF8);
	/* Debug: RQ_CONSOLE_FILE=<path> writes what the console would show to a file. */
	if (getenv("RQ_CONSOLE_FILE")) {
		con = freopen(getenv("RQ_CONSOLE_FILE"), "w", stdout);
		(void)con;
		con = freopen(getenv("RQ_CONSOLE_FILE"), "a", stderr);
		(void)con;
	} else {
		con = freopen("CONOUT$", "w", stdout);
		(void)con;
		con = freopen("CONOUT$", "w", stderr);
		(void)con;
	}
	con = freopen("CONIN$", "r", stdin);
	(void)con;
	SetConsoleOutputCP(CP_UTF8);
	g_rq_console = 1;
}
#else
static void rq_open_terminal(void) {}
#endif

/* The calling mod's id from its mod.json, as rq.mod.id gives it (the nearest mod frame: the
 * loader's own Lua layer can sit in between), or "lua" outside a mod. The id, not the folder's
 * name, since 2.24.1: a renamed folder keeps its rq.log tag, debug keys and sprites. */
static const char *lua_mod_tag(lua_State *L)
{
	const char *id = rq_sandbox_caller_id(L);
	return id && id[0] ? id : "lua";
}

const char *rq_lua_caller_mod(lua_State *L)
{
	return lua_mod_tag(L);
}

/* A line for the log file only, not the console. */
static void rq_log_file(const char *fmt, ...)
{
	char buf[1024];
	va_list ap;

	if (!g_rq_log)
		return;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	fprintf(g_rq_log, "[rqmod] %s\n", buf);
	fflush(g_rq_log);
}

/* priv.deprecated(call, instead) (2.70.0): lua/deprecated.lua calls it from each call rq.lua marks
 * ---@deprecated. The first time a mod makes such a call, one line in rqmod.log names the mod, the
 * call and what to use instead; the call goes on working. The log file only: the console shows a
 * player the mods they run, which they did not write. 3.0.0's shims, the calls it removes, use the
 * same note, on the console too (`console` true). */
static struct { char *mod, *call; } *g_deprecated_seen;
static int g_deprecated_n, g_deprecated_cap;

int rq_lua_deprecated(lua_State *L)
{
	const char *call = luaL_checkstring(L, 1);
	const char *instead = luaL_checkstring(L, 2);
	int console = lua_toboolean(L, 3);
	const char *mod = lua_mod_tag(L);

	for (int i = 0; i < g_deprecated_n; i++) {
		if (!strcmp(g_deprecated_seen[i].call, call) && !strcmp(g_deprecated_seen[i].mod, mod))
			return 0;
	}
	if (g_deprecated_n == g_deprecated_cap) {
		g_deprecated_cap = g_deprecated_cap ? g_deprecated_cap * 2 : 32;
		g_deprecated_seen = xrealloc(g_deprecated_seen, g_deprecated_cap * sizeof *g_deprecated_seen);
	}
	g_deprecated_seen[g_deprecated_n].mod = xstrdup(mod);
	g_deprecated_seen[g_deprecated_n].call = xstrdup(call);
	g_deprecated_n++;
	if (console)
		rq_log("%s calls %s, which is deprecated: %s", mod, call, instead);
	else
		rq_log_file("%s calls %s, which is deprecated: %s", mod, call, instead);
	return 0;
}

static uint16_t rd16(const uint8_t *p)
{
	return (uint16_t)(p[0] | (p[1] << 8));
}

static int32_t rd32(const uint8_t *p)
{
	return (int32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24));
}

static void wr16(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
}

static void wr32(uint8_t *p, int32_t v)
{
	uint32_t u = (uint32_t)v;
	p[0] = (uint8_t)u;
	p[1] = (uint8_t)(u >> 8);
	p[2] = (uint8_t)(u >> 16);
	p[3] = (uint8_t)(u >> 24);
}

static void wrf(uint8_t *p, float f)
{
	union { float f; uint32_t u; } c;
	c.f = f;
	wr32(p, (int32_t)c.u);
}

static float rdf(const uint8_t *p)
{
	union { float f; uint32_t u; } c;
	c.u = (uint32_t)rd32(p);
	return c.f;
}

static int op_nargs(uint16_t op)
{
	switch (op) {
	case 0x00: case 0x2c: case 0x2d: case 0x2e: case 0x30:
	case 0x40: case 0x41: case 0x5c: case 0x5d: case 0x5e:
	case 0x61: case 0x63: case 0x67: case 0x7e: case 0x82:
	case 0x8a: case 0x8b:
		return 1;
	case 0x5a: case 0x81: case 0x8c: case 0xc7:
		return 2;
	case 0xb8: case 0xb9:
		return 3;
	default:
		return 0;
	}
}

static int instr_len(uint16_t op)
{
	return 2 + op_nargs(op) * 4;
}

/* Where code that starts at `start` ends: at the next function's code. rq.ain.hook moves a hooked
 * function's address to a stub at the end of the code that jumps to its code, which no function's
 * address marks then (2.34.0), so those count too. */
static uint32_t code_end_addr(struct ain *ain, uint32_t start)
{
	const uint32_t *hooked;
	int nhooked = rq_hook_codes(&hooked);
	uint32_t end = (uint32_t)ain->code_size;
	for (int i = 0; i < ain->nr_functions; i++) {
		uint32_t a = ain->functions[i].address;
		if (a > start && a < end)
			end = a;
	}
	for (int i = 0; i < nhooked; i++) {
		if (hooked[i] > start && hooked[i] < end)
			end = hooked[i];
	}
	return end;
}

/* rq.ain.hook's stub (modloader_scene.c, hook_for) at a function's address: PUSH id; CALLSYS
 * VM_XSYS_SCENE_BEFORE; IFZ; RETURN; JUMP code. The code it jumps to, or 0. */
static uint32_t hook_stub_target(struct ain *ain, uint32_t a)
{
	if ((size_t)a + 26 > ain->code_size)
		return 0;
	if (rd16(ain->code + a) != PUSH || rd16(ain->code + a + 6) != CALLSYS
	    || rd32(ain->code + a + 8) != (uint32_t)VM_XSYS_SCENE_BEFORE
	    || rd16(ain->code + a + 12) != IFZ || rd16(ain->code + a + 18) != RETURN
	    || rd16(ain->code + a + 20) != JUMP)
		return 0;
	return rd32(ain->code + a + 22);
}

/* A function's own code, past rq.ain.hook's stub, and where it ends. The patches below read and
 * write there, so a function hooked before or after a patch is still found (2.34.0: the loader's
 * own hooks at boot, as on Ｔ戦闘前初期化, came before Custom TADA Mode's patch). */
static uint32_t code_start(struct ain *ain, int fno)
{
	uint32_t a = ain->functions[fno].address, t;
	for (int i = 0; i < 8 && (t = hook_stub_target(ain, a)) != 0; i++)
		a = t;
	return a;
}

static uint32_t code_end(struct ain *ain, int fno)
{
	return code_end_addr(ain, code_start(ain, fno));
}

/* The loader wraps some game functions (a hook at their head or tail): the name then
 * leads to a short wrapper, and the game's code is in a copy with the same name that
 * the wrapper calls. Follows such calls down to the code, so a patch reaches it.
 * A call to the same number is recursion, not a wrapper. */
static int body_fno(struct ain *ain, int fno)
{
	for (int depth = 0; depth < 16; depth++) {
		uint32_t ip = code_start(ain, fno);
		uint32_t end = code_end(ain, fno);
		int next = -1;
		for (; ip + 6 <= end; ) {
			uint16_t op = rd16(ain->code + ip);
			if (op == 0x30) {
				int32_t to = rd32(ain->code + ip + 2);
				if (to >= 0 && to < ain->nr_functions && to != fno
				    && !strcmp(ain->functions[to].name, ain->functions[fno].name)) {
					next = to;
					break;
				}
			}
			ip += (uint32_t)instr_len(op);
		}
		if (next < 0)
			return fno;
		fno = next;
	}
	return fno;
}

uint32_t rq_game_code(struct ain *ain, int fno, uint32_t *end)
{
	fno = body_fno(ain, fno);
	*end = code_end(ain, fno);
	return code_start(ain, fno);
}

static int find_func_utf8(struct ain *ain, const char *utf8)
{
	char *sjis = rq_utf2sjis(utf8, 0);
	int fno;
	if (!sjis)
		return -1;
	fno = ain_get_function(ain, sjis);
	free(sjis);
	return fno;
}

static int grow_code(struct ain *ain, size_t extra)
{
	ain->code = xrealloc(ain->code, ain->code_size + extra);
	return ain->code != NULL;
}

static uint32_t relocate_func(struct ain *ain, uint32_t start, uint32_t end,
			      uint32_t insert_at, const uint8_t *extra, size_t extra_len)
{
	size_t old_len = end - start;
	size_t new_len = old_len + extra_len;
	uint32_t new_start;
	uint8_t *dst;
	uint32_t ip;

	if (!grow_code(ain, new_len + 16))
		return 0;
	new_start = (uint32_t)ain->code_size;
	dst = ain->code + new_start;

	for (ip = start; ip < end; ) {
		uint16_t op;
		int narg, i, len;
		if (insert_at && ip == insert_at && extra_len) {
			memcpy(dst, extra, extra_len);
			dst += extra_len;
		}
		if (ip + 2 > end)
			break;
		op = rd16(ain->code + ip);
		narg = op_nargs(op);
		len = 2 + narg * 4;
		if (ip + (uint32_t)len > end) {
			memcpy(dst, ain->code + ip, end - ip);
			dst += end - ip;
			break;
		}
		wr16(dst, op);
		for (i = 0; i < narg; i++) {
			int32_t a = rd32(ain->code + ip + 2 + i * 4);
			int is_addr = 0;
			if ((op == 0x2c || op == 0x2d || op == 0x2e) && i == 0)
				is_addr = 1;
			if (op == 0xc7 && i == 1)
				is_addr = 1;
			if (is_addr && (uint32_t)a >= start && (uint32_t)a < end) {
				uint32_t na = (uint32_t)a;
				if (insert_at && na >= insert_at)
					na += (uint32_t)extra_len;
				na = na - start + new_start;
				a = (int32_t)na;
			}
			wr32(dst + 2 + i * 4, a);
		}
		dst += len;
		ip += (uint32_t)len;
	}
	ain->code_size = (size_t)(dst - ain->code);
	return new_start;
}

static int patch_floats(struct ain *ain, int fno, float from, float to, int nth)
{
	uint32_t start = code_start(ain, fno);
	uint32_t end = code_end(ain, fno);
	uint32_t ip;
	int hit = 0, n = 0;
	for (ip = start; ip + 6 <= end; ) {
		uint16_t op = rd16(ain->code + ip);
		int len = instr_len(op);
		if (op == 0x40) {
			float v = rdf(ain->code + ip + 2);
			if (v == from || (from != 0.f && fabsf(v - from) < 0.0001f)) {
				if (nth < 0 || n == nth) {
					wrf(ain->code + ip + 2, to);
					hit++;
				}
				n++;
			}
		}
		if (len < 2)
			len = 2;
		ip += (uint32_t)len;
	}
	return hit;
}

/* PUSH immediates, the int side of patch_floats. */
static int patch_ints(struct ain *ain, int fno, int32_t from, int32_t to, int nth)
{
	uint32_t ip, end = code_end(ain, fno);
	int hit = 0, n = 0;
	for (ip = code_start(ain, fno); ip + 6 <= end; ) {
		uint16_t op = rd16(ain->code + ip);
		int len = instr_len(op);
		int32_t v = 0;
		if (op == 0x00)
			memcpy(&v, ain->code + ip + 2, 4);
		if (op == 0x00 && v == from) {
			if (nth < 0 || n == nth) {
				memcpy(ain->code + ip + 2, &to, 4);
				hit++;
			}
			n++;
		}
		if (len < 2)
			len = 2;
		ip += (uint32_t)len;
	}
	return hit;
}

/* Places patch_int_after wrote, for rq.ain.set_code_int (2.22.0). */
#define MAX_CODE_PLACES 256
#define PLACE_BEFORE 4
#define PLACE_AFTER 2
/* fno: the function asked for; off: the PUSH's offset in its body when found; value: what the PUSH
 * holds now; sig: the opcodes of the instructions around it, to find it again in a body the loader
 * moved and grew (an install that adds code to the function). */
struct code_place {
	int fno;
	int body;
	uint32_t ip;
	uint32_t off;
	int32_t value;
	uint16_t sig[PLACE_BEFORE + PLACE_AFTER];
};
static struct code_place g_code_places[MAX_CODE_PLACES];
static int g_nr_code_places;

/* The opcodes of the PLACE_BEFORE instructions before ip and the PLACE_AFTER after it, in body fno;
 * 0xffff where the body ends. Returns 0 when ip is not an instruction of the body. */
static int place_sig(struct ain *ain, int fno, uint32_t at, uint16_t *sig)
{
	uint32_t ip, end = code_end(ain, fno);
	uint16_t prev[PLACE_BEFORE];
	int i, n = 0;
	for (i = 0; i < PLACE_BEFORE + PLACE_AFTER; i++)
		sig[i] = 0xffff;
	for (i = 0; i < PLACE_BEFORE; i++)
		prev[i] = 0xffff;
	for (ip = code_start(ain, fno); ip + 2 <= end; ) {
		uint16_t op = rd16(ain->code + ip);
		int len = instr_len(op);
		if (len < 2)
			len = 2;
		if (ip == at) {
			uint32_t nx = ip + (uint32_t)len;
			for (i = 0; i < PLACE_BEFORE; i++)
				sig[i] = prev[(n + i) % PLACE_BEFORE];
			for (i = 0; i < PLACE_AFTER && nx + 2 <= end; i++) {
				uint16_t o = rd16(ain->code + nx);
				int l = instr_len(o);
				sig[PLACE_BEFORE + i] = o;
				nx += (uint32_t)(l < 2 ? 2 : l);
			}
			return 1;
		}
		prev[n % PLACE_BEFORE] = op;
		n++;
		ip += (uint32_t)len;
	}
	return 0;
}

/* Patches the first PUSH from that comes within `window` instructions after a read of
 * global gi (SH_GLOBALREF gi, or PUSHGLOBALPAGE then PUSH gi). nth_ref picks one read
 * (0-based), or every read when negative. A PUSH right after a page push is a
 * variable's index, not a value, so it is skipped. */
static int patch_ints_after(struct ain *ain, int fno, int gi, int32_t from, int32_t to,
			    int nth_ref, int window, uint32_t *out, int out_max)
{
	uint32_t ip, end = code_end(ain, fno);
	uint16_t prev = 0xffff;
	int hit = 0, ref = 0, armed = 0;
	for (ip = code_start(ain, fno); ip + 2 <= end; ) {
		uint16_t op = rd16(ain->code + ip);
		int len = instr_len(op);
		int32_t v = 0;
		if (op_nargs(op) >= 1 && ip + 6 <= end)
			v = rd32(ain->code + ip + 2);
		int is_index = op == 0x00 && (prev == 0x04 || prev == 0x05 || prev == 0x5b);
		int is_ref = (op == 0x5d && v == gi) || (op == 0x00 && prev == 0x04 && v == gi);
		if (is_ref) {
			armed = (nth_ref < 0 || ref == nth_ref) ? window : 0;
			ref++;
		} else if (armed > 0) {
			if (op == 0x00 && !is_index && v == from) {
				memcpy(ain->code + ip + 2, &to, 4);
				if (out && hit < out_max)
					out[hit] = ip;
				hit++;
				armed = 0;
			} else {
				armed--;
			}
		}
		prev = op;
		ip += (uint32_t)len;
	}
	return hit;
}

static uint32_t find_op_after_float(struct ain *ain, int fno, float needle, uint16_t want_op, int nth_float)
{
	uint32_t start = code_start(ain, fno);
	uint32_t end = code_end(ain, fno);
	uint32_t ip;
	int n = 0;
	int seen = 0;
	for (ip = start; ip + 2 <= end; ) {
		uint16_t op = rd16(ain->code + ip);
		int len = instr_len(op);
		if (seen && op == want_op)
			return ip;
		if (op == 0x40 && ip + 6 <= end) {
			float v = rdf(ain->code + ip + 2);
			if (fabsf(v - needle) < 0.0001f) {
				if (nth_float < 0 || n == nth_float)
					seen = 1;
				n++;
			}
		}
		if (len < 2)
			len = 2;
		ip += (uint32_t)len;
	}
	return 0;
}

static uint32_t find_jump_after_op(struct ain *ain, int fno, uint16_t after_op)
{
	uint32_t start = code_start(ain, fno);
	uint32_t end = code_end(ain, fno);
	uint32_t ip;
	int seen = 0;
	for (ip = start; ip + 6 <= end; ) {
		uint16_t op = rd16(ain->code + ip);
		int len = instr_len(op);
		if (seen && op == 0x2c)
			return ip;
		if (op == after_op)
			seen = 1;
		if (len < 2)
			len = 2;
		ip += (uint32_t)len;
	}
	return 0;
}

static uint32_t last_localref_before_last_callfunc(struct ain *ain, int fno)
{
	uint32_t start = code_start(ain, fno);
	uint32_t end = code_end(ain, fno);
	uint32_t ip, last_call = 0, last_ref = 0;
	for (ip = start; ip + 6 <= end; ) {
		uint16_t op = rd16(ain->code + ip);
		int len = instr_len(op);
		if (op == 0x5e)
			last_ref = ip;
		if (op == 0x30)
			last_call = ip;
		if (len < 2)
			len = 2;
		ip += (uint32_t)len;
	}
	if (last_ref && last_call && last_ref < last_call)
		return last_ref;
	return 0;
}

/*
 * Where dungeon_camera wrote each number, so that a later call writes the new range there (2.30.0).
 * The first call finds its places by the game's own numbers (35, 60, 80, 200), which it replaces, so it
 * cannot find them again; a second pass would also insert the wheel's step a second time. The
 * places are offsets into ain->code: they stay valid when the code grows.
 */
#define CAM_SITES 8
static struct {
	int done;
	uint32_t min[CAM_SITES * 3], max[CAM_SITES], fog[CAM_SITES], cut[CAM_SITES], step[2];
	int n_min, n_max, n_fog, n_cut, n_step;
} g_cam;

/* patch_floats, recording where each float was written (the immediate's address). */
static int patch_floats_rec(struct ain *ain, int fno, float from, float to, int nth,
			    uint32_t *rec, int *nrec, int cap)
{
	uint32_t start = code_start(ain, fno);
	uint32_t end = code_end(ain, fno);
	uint32_t ip;
	int hit = 0, n = 0;
	for (ip = start; ip + 6 <= end; ) {
		uint16_t op = rd16(ain->code + ip);
		int len = instr_len(op);
		if (op == 0x40) {
			float v = rdf(ain->code + ip + 2);
			if (v == from || (from != 0.f && fabsf(v - from) < 0.0001f)) {
				if (nth < 0 || n == nth) {
					wrf(ain->code + ip + 2, to);
					if (*nrec < cap)
						rec[(*nrec)++] = ip + 2;
					hit++;
				}
				n++;
			}
		}
		if (len < 2)
			len = 2;
		ip += (uint32_t)len;
	}
	return hit;
}

/* An address in a function relocate_func copied from old_start to new_start, with extra_len bytes
 * put in at insert_at: the same instruction's place in the copy. */
static uint32_t moved_addr(uint32_t a, uint32_t old_start, uint32_t new_start, uint32_t insert_at,
			   size_t extra_len)
{
	uint32_t ins = a - 2; /* the instruction holding the immediate */
	return new_start + (a - old_start) + (ins >= insert_at ? (uint32_t)extra_len : 0);
}

/* A later call: the new numbers at the places the first call recorded. */
static int dungeon_camera_again(struct ain *ain, float dmin, float dmax, float fog_far, float cut,
				float step)
{
	int i;
	for (i = 0; i < g_cam.n_min; i++)
		wrf(ain->code + g_cam.min[i], dmin);
	for (i = 0; i < g_cam.n_max; i++)
		wrf(ain->code + g_cam.max[i], dmax);
	for (i = 0; i < g_cam.n_fog; i++)
		wrf(ain->code + g_cam.fog[i], fog_far);
	for (i = 0; i < g_cam.n_cut; i++)
		wrf(ain->code + g_cam.cut[i], cut);
	for (i = 0; i < g_cam.n_step; i++)
		wrf(ain->code + g_cam.step[i], step);
	rq_log("dungeon_camera again: [%.2f, %.2f] fog_far %.2f far %.2f step %.2f (%d/%d/%d/%d/%d places)",
	       dmin, dmax, fog_far, cut, step, g_cam.n_min, g_cam.n_max, g_cam.n_fog, g_cam.n_cut,
	       g_cam.n_step);
	return 1;
}

static int dungeon_camera(struct ain *ain, float lock, float dmin, float dmax, float fog_far, float cut,
			  int steps)
{
	int clamp_fno, scroll_fno, update_fno, fog_fno, move_fno, clear_fno;
	float step;
	int n, i, first;
	uint32_t insert_at, new_addr, old_start, jump_ip, dest;
	uint32_t tmp[CAM_SITES];
	int ntmp;
	uint8_t extra[16];
	uint8_t *p = extra;

	if (steps < 1)
		steps = 25;
	step = (dmax - dmin) / (float)steps;

	if (g_cam.done)
		return dungeon_camera_again(ain, dmin, dmax, fog_far, cut, step);

	clamp_fno = find_func_utf8(ain, "３Ｄマップ_カメラ距離設定");
	scroll_fno = find_func_utf8(ain, "T_MapParts@scrollCameraLength");
	update_fno = find_func_utf8(ain, "T_MapParts@updateCameraLength");
	fog_fno = find_func_utf8(ain, "CMapMode@SetFogParam");
	move_fno = find_func_utf8(ain, "キャラ_移動距離設定");
	clear_fno = find_func_utf8(ain, "CMapMode@Clear");

	if (clamp_fno < 0 || scroll_fno < 0 || update_fno < 0 || fog_fno < 0 || move_fno < 0 ||
	    clear_fno < 0) {
		rq_log("dungeon_camera: missing function (clamp=%d scroll=%d update=%d fog=%d move=%d "
		       "clear=%d)", clamp_fno, scroll_fno, update_fno, fog_fno, move_fno, clear_fno);
		return 0;
	}

	n = patch_floats_rec(ain, clamp_fno, 35.0f, dmin, -1, g_cam.min, &g_cam.n_min, CAM_SITES);
	n += patch_floats_rec(ain, clamp_fno, 60.0f, dmax, -1, g_cam.max, &g_cam.n_max, CAM_SITES);
	rq_log("clamp fno=%d: patched %d float immediates -> [%.2f, %.2f] (lock %.2f still in range)",
	       clamp_fno, n, dmin, dmax, lock);

	n = patch_floats_rec(ain, fog_fno, 80.0f, fog_far, -1, g_cam.fog, &g_cam.n_fog, CAM_SITES);
	rq_log("CMapMode@SetFogParam: patched %d x 80 -> fog_far %.2f (battle/viewer fog untouched)", n, fog_far);

	/* The view's far cut: Clear sets m_fProjectionFar, and Create runs Clear (through Release)
	 * before InitProjection, so the number holds from the next map built. */
	n = patch_floats_rec(ain, clear_fno, 200.0f, cut, -1, g_cam.cut, &g_cam.n_cut, CAM_SITES);
	rq_log("CMapMode@Clear: patched %d x 200 -> far %.2f", n, cut);

	/* The slider and the wheel: patched, then copied elsewhere with the step put in, so the
	 * places recorded in the old copy move with it (moved_addr). */
	for (first = 0; first < 2; first++) {
		int fno = first == 0 ? update_fno : scroll_fno;
		ntmp = 0;
		if (first == 0) {
			insert_at = find_op_after_float(ain, fno, 35.0f, 0x33, 0);
			n = patch_floats_rec(ain, fno, 35.0f, dmin, 1, tmp, &ntmp, CAM_SITES);
		} else {
			n = patch_floats_rec(ain, fno, 35.0f, dmin, -1, tmp, &ntmp, CAM_SITES);
			insert_at = find_op_after_float(ain, fno, dmin, 0x36, 0);
			if (!insert_at)
				insert_at = find_op_after_float(ain, fno, 35.0f, 0x36, 0);
		}
		old_start = code_start(ain, fno);
		new_addr = 0;
		if (insert_at) {
			p = extra;
			wr16(p, 0x40); p += 2;
			wrf(p, step); p += 4;
			wr16(p, first == 0 ? 0x39 : 0x38); p += 2;
			new_addr = relocate_func(ain, old_start, code_end(ain, fno), insert_at,
						 extra, (size_t)(p - extra));
			if (new_addr) {
				uint32_t at = ain->functions[fno].address;
				/* A hooked function keeps its stub, which jumps to the new copy. */
				if (at != old_start && hook_stub_target(ain, at) == old_start)
					memcpy(ain->code + at + 22, &new_addr, 4);
				else
					ain->functions[fno].address = new_addr;
				if (g_cam.n_step < 2)
					g_cam.step[g_cam.n_step++] = new_addr + (insert_at - old_start) + 2;
				if (first == 0)
					rq_log("updateCameraLength: slider maps (d-%.2f)/%.2f, relocated to 0x%x",
					       dmin, step, new_addr);
				else
					rq_log("scrollCameraLength: formula dmin+n*%.2f, relocated to 0x%x", step, new_addr);
			}
		} else if (first == 0) {
			rq_log("updateCameraLength: could not find slider FTOI (float patches=%d)", n);
		} else {
			rq_log("scrollCameraLength: could not find F_ADD after 35.0 (float patches=%d)", n);
		}
		for (i = 0; i < ntmp && g_cam.n_min < CAM_SITES * 3; i++)
			g_cam.min[g_cam.n_min++] = new_addr
				? moved_addr(tmp[i], old_start, new_addr, insert_at, (size_t)(p - extra))
				: tmp[i];
	}
	g_cam.done = 1;

	jump_ip = find_jump_after_op(ain, move_fno, 0x3c);
	dest = last_localref_before_last_callfunc(ain, move_fno);
	if (jump_ip && dest) {
		wr32(ain->code + jump_ip + 2, (int32_t)dest);
		rq_log("move-distance: else-if fix JUMP 0x%x -> 0x%x (below %.1f stays stride 1.8)",
		       jump_ip, dest, lock);
	} else {
		rq_log("move-distance: jump fix skipped (jump=%u dest=%u)", jump_ip, dest);
	}

	(void)lock;
	return 1;
}

static int str_has_needle(struct string *s, const char *sjis_needle)
{
	if (!s || !sjis_needle || !*sjis_needle || s->size <= 0)
		return 0;
	if (s->size > 4000)
		return 0;
	return strstr(s->text, sjis_needle) != NULL;
}

static int skip_msgbox_sites(struct ain *ain, const char *utf8_needle)
{
	char *sjis;
	int i, nstr, str_hits = 0, hits = 0;
	uint8_t *used;

	if (!ain || !utf8_needle || !*utf8_needle)
		return 0;
	sjis = rq_utf2sjis(utf8_needle, 0);
	if (!sjis || !*sjis) {
		free(sjis);
		return 0;
	}

	nstr = ain->nr_strings;
	if (nstr < 0)
		nstr = 0;
	used = xcalloc((size_t)nstr + 1, 1);
	if (used && ain->strings) {
		for (i = 0; i < nstr; i++) {
			if (str_has_needle(ain->strings[i], sjis)) {
				used[i] = 1;
				str_hits++;
			}
		}
	}
	rq_log("skip_msgbox '%s': nr_strings=%d matches=%d", utf8_needle, nstr, str_hits);

	for (i = 0; i < ain->nr_functions; i++) {
		uint32_t start = code_start(ain, i);
		uint32_t end = code_end(ain, i);
		uint32_t ip;
		for (ip = start; ip + 6 <= end; ) {
			uint16_t op = rd16(ain->code + ip);
			int len = instr_len(op);
			if (op == 0x41 && used) {
				int32_t idx = rd32(ain->code + ip + 2);
				if (idx >= 0 && idx < nstr && used[idx]) {
					uint32_t look, found = 0;
					for (look = ip + 6; look + 6 <= end && look <= ip + 80; ) {
						uint16_t op2 = rd16(ain->code + look);
						int len2 = instr_len(op2);
						if (op2 == 0x63) {
							int32_t sys = rd32(ain->code + look + 2);
							if (sys == 0x07 || sys == 0x12) {
								uint32_t after = look + 6;
								if (sys == 0x12) {
									wr16(ain->code + look, 0x00);
									wr32(ain->code + look + 2, 1);
								} else {
									wr16(ain->code + look, 0x2c);
									wr32(ain->code + look + 2, (int32_t)after);
								}
								hits++;
								found = after;
								break;
							}
						}
						if (len2 < 2)
							len2 = 2;
						look += (uint32_t)len2;
					}
					if (found) {
						ip = found;
						continue;
					}
				}
			}
			if (len < 2)
				len = 2;
			ip += (uint32_t)len;
		}
	}
	free(used);
	free(sjis);
	return hits;
}

static int log_matching_funcs(struct ain *ain, const char *utf8_needle)
{
	char *sjis;
	int i, n = 0;
	if (!ain || !utf8_needle || !*utf8_needle)
		return 0;
	sjis = rq_utf2sjis(utf8_needle, 0);
	if (!sjis)
		return 0;
	for (i = 0; i < ain->nr_functions; i++) {
		const char *name = ain->functions[i].name;
		if (!name || !strstr(name, sjis))
			continue;
		char *utf = rq_sjis2utf(name, 0);
		rq_log("find '%s' fno=%d %s", utf8_needle, i, utf ? utf : "?");
		free(utf);
		n++;
		if (n >= 40)
			break;
	}
	free(sjis);
	return n;
}

static int l_log(lua_State *L)
{
	int n = lua_gettop(L);
	luaL_Buffer b;
	int i;
	luaL_buffinit(L, &b);
	for (i = 1; i <= n; i++) {
		if (i > 1)
			luaL_addchar(&b, '\t');
		luaL_tolstring(L, i, NULL);
		luaL_addvalue(&b);
	}
	luaL_pushresult(&b);
	rq_log_tag(lua_mod_tag(L), "%s", lua_tostring(L, -1));
	return 0;
}

static int l_dungeon_camera(lua_State *L)
{
	float lock = 35.0f, dmin = 17.5f, dmax = 120.0f, fog = 160.0f, cut = 200.0f;
	int steps = 25;
	if (!lua_istable(L, 1))
		return luaL_error(L, "dungeon_camera expects a table");
	lua_getfield(L, 1, "lock");
	if (lua_isnumber(L, -1)) lock = (float)lua_tonumber(L, -1);
	lua_getfield(L, 1, "min");
	if (lua_isnumber(L, -1)) dmin = (float)lua_tonumber(L, -1);
	lua_getfield(L, 1, "max");
	if (lua_isnumber(L, -1)) dmax = (float)lua_tonumber(L, -1);
	lua_getfield(L, 1, "fog_far");
	if (lua_isnumber(L, -1)) fog = (float)lua_tonumber(L, -1);
	lua_getfield(L, 1, "far");
	if (lua_isnumber(L, -1)) cut = (float)lua_tonumber(L, -1);
	lua_getfield(L, 1, "slider_steps");
	if (lua_isinteger(L, -1)) steps = (int)lua_tointeger(L, -1);
	lua_settop(L, 1);
	if (!(cut > 5.0f))
		return luaL_error(L, "dungeon.camera: far must be more than 5, the near cut");
	if (!g_ain)
		return luaL_error(L, "AIN not loaded");
	lua_pushboolean(L, dungeon_camera(g_ain, lock, dmin, dmax, fog, cut, steps));
	return 1;
}

static int l_skip_sdl_msgbox(lua_State *L)
{
	(void)L;
	g_rq_skip_sdl = 1;
	rq_log("skip-network-popup: SDL msgbox filter on (getserverversion/TADA/HTTP)");
	return 0;
}

static int l_skip_msgbox(lua_State *L)
{
	const char *needle = luaL_checkstring(L, 1);
	int n;
	if (!g_ain)
		return luaL_error(L, "AIN not loaded");
	n = skip_msgbox_sites(g_ain, needle);
	rq_log("skip_msgbox '%s': %d CALLSYS site(s)", needle, n);
	lua_pushinteger(L, n);
	return 1;
}

static int l_find_funcs(lua_State *L)
{
	const char *needle = luaL_checkstring(L, 1);
	int n;
	if (!g_ain)
		return luaL_error(L, "AIN not loaded");
	n = log_matching_funcs(g_ain, needle);
	lua_pushinteger(L, n);
	return 1;
}

static int l_loot_install(lua_State *L)
{
	int ok;
	if (!g_ain)
		return luaL_error(L, "AIN not loaded");
	ok = rq_loot_install(g_ain);
	if (!ok)
		return luaL_error(L, "loot.install failed (see logs/rqmod.log)");
	lua_pushboolean(L, 1);
	return 1;
}

/* The installs that only place hooks (2.35.0). With no callback the game runs as before, so each
 * call that needs one makes it the first time it is called, and the rq.*.install calls are no
 * longer needed (they stay, and make it too). The log names the first mod that asked and how.
 * rq.loot.install, rq.skilllist.install and rq.battle.install_states turn on something the
 * player sees, so they stay a mod's own choice. */
enum { AI_CHEST, AI_ORB, AI_SKILL, AI_CHARA, AI_COUNTER, AI_SHOP, AI_BATTLE, AI_MARKS, AI_N };

static const struct {
	const char *name;
	int (*fn)(struct ain *);
} k_installs[AI_N] = {
	{ "chest.install", rq_chest_install },
	{ "orb.install", rq_orb_install },
	{ "skill.install", rq_skill_install },
	{ "chara.install", rq_chara_install },
	{ "counter.install", rq_counter_install },
	{ "shop.install", rq_shop_install },
	{ "battle.install", rq_battle_install },
	{ "battle.install_flame", rq_battle_marks_install },
};
static unsigned char g_installed[AI_N];

/* Makes install i, or raises its error. `call` is what asked: "install" or a call's name. */
static void need_install(lua_State *L, int i, const char *call)
{
	if (g_installed[i])
		return;
	if (!g_ain)
		luaL_error(L, "AIN not loaded");
	if (!k_installs[i].fn(g_ain))
		luaL_error(L, "%s failed (see logs/rqmod.log)", k_installs[i].name);
	g_installed[i] = 1;
	rq_log("%s: first asked for by %s (%s)", k_installs[i].name, lua_mod_tag(L), call);
}

/* A call that needs install i: upvalues are i, the call itself and its name. */
static int l_installing(lua_State *L)
{
	need_install(L, (int)lua_tointeger(L, lua_upvalueindex(1)), lua_tostring(L, lua_upvalueindex(3)));
	return lua_tocfunction(L, lua_upvalueindex(2))(L);
}

static void set_installing(lua_State *L, const char *name, lua_CFunction fn, int i)
{
	lua_pushinteger(L, i);
	lua_pushcfunction(L, fn);
	lua_pushstring(L, name);
	lua_pushcclosure(L, l_installing, 3);
	lua_setfield(L, -2, name);
}

static int l_install(lua_State *L)
{
	need_install(L, (int)lua_tointeger(L, lua_upvalueindex(1)), "install");
	lua_pushboolean(L, 1);
	return 1;
}

static void set_install(lua_State *L, const char *name, int i)
{
	lua_pushinteger(L, i);
	lua_pushcclosure(L, l_install, 1);
	lua_setfield(L, -2, name);
}

static int l_saves_install(lua_State *L)
{
	if (!g_ain)
		return luaL_error(L, "AIN not loaded");
	lua_pushboolean(L, rq_saves_install(g_ain));
	return 1;
}

static void set_cfn(lua_State *L, const char *name, lua_CFunction fn)
{
	lua_pushcfunction(L, fn);
	lua_setfield(L, -2, name);
}

static int l_patch_float(lua_State *L)
{
	const char *name = luaL_checkstring(L, 1);
	float from = (float)luaL_checknumber(L, 2);
	float to = (float)luaL_checknumber(L, 3);
	int nth = (int)luaL_optinteger(L, 4, -1);
	int fno, n;
	if (!g_ain)
		return luaL_error(L, "AIN not loaded");
	fno = find_func_utf8(g_ain, name);
	if (fno < 0)
		return luaL_error(L, "function not found: %s", name);
	n = patch_floats(g_ain, body_fno(g_ain, fno), from, to, nth);
	lua_pushinteger(L, n);
	return 1;
}

static int l_patch_int(lua_State *L)
{
	const char *name = luaL_checkstring(L, 1);
	int32_t from = (int32_t)luaL_checkinteger(L, 2);
	int32_t to = (int32_t)luaL_checkinteger(L, 3);
	int nth = (int)luaL_optinteger(L, 4, -1);
	int fno;
	if (!g_ain)
		return luaL_error(L, "AIN not loaded");
	fno = find_func_utf8(g_ain, name);
	if (fno < 0)
		return luaL_error(L, "function not found: %s", name);
	lua_pushinteger(L, patch_ints(g_ain, body_fno(g_ain, fno), from, to, nth));
	return 1;
}

/* dialog.lua's (2.28.0), not part of rq: a constant that is a local's first value
 * (SH_LOCALASSIGN, as `int nZ = 9991;` in T_Select::create), which rq.ain.patch_int does not see.
 * kit.patch_local_int(name, from, to) -> count. */
int rq_lua_ain_patch_local_int(lua_State *L)
{
	const char *name = luaL_checkstring(L, 1);
	int32_t from = (int32_t)luaL_checkinteger(L, 2);
	int32_t to = (int32_t)luaL_checkinteger(L, 3);
	uint32_t ip, end;
	int fno, body, hit = 0;
	if (!g_ain)
		return luaL_error(L, "AIN not loaded");
	fno = find_func_utf8(g_ain, name);
	if (fno < 0)
		return luaL_error(L, "function not found: %s", name);
	body = body_fno(g_ain, fno);
	end = code_end(g_ain, body);
	for (ip = code_start(g_ain, body); ip + 2 <= end; ) {
		uint16_t op = rd16(g_ain->code + ip);
		int len = instr_len(op);
		if (op == SH_LOCALASSIGN && ip + 10 <= end && rd32(g_ain->code + ip + 6) == from) {
			memcpy(g_ain->code + ip + 6, &to, 4);
			hit++;
		}
		ip += (uint32_t)(len < 2 ? 2 : len);
	}
	lua_pushinteger(L, hit);
	return 1;
}

/* knownskills.lua's (2.54.0), not part of rq: a whole number in a function's code, found with
 * the instruction table so fused instructions are stepped over whole. With a local's name, the
 * number a fused instruction compares that local with (SH_IF_LOC_GE_IMM %iic_s 21, the loops and
 * row checks the game compiles that way); without one (nil), a plain PUSH.
 * priv.patch_imm(name, local|nil, from, to) -> count. */
int rq_lua_ain_patch_imm(lua_State *L)
{
	const char *name = luaL_checkstring(L, 1);
	const char *local = luaL_optstring(L, 2, NULL);
	int32_t from = (int32_t)luaL_checkinteger(L, 3);
	int32_t to = (int32_t)luaL_checkinteger(L, 4);
	uint32_t ip, end;
	int fno, body, li = -1, hit = 0;
	if (!g_ain)
		return luaL_error(L, "AIN not loaded");
	fno = find_func_utf8(g_ain, name);
	if (fno < 0)
		return luaL_error(L, "function not found: %s", name);
	body = body_fno(g_ain, fno);
	if (local) {
		struct ain_function *f = &g_ain->functions[body];
		char *sjis = rq_utf2sjis(local, 0);
		for (int i = 0; sjis && i < f->nr_vars; i++) {
			if (f->vars[i].name && !strcmp(f->vars[i].name, sjis)) {
				li = i;
				break;
			}
		}
		free(sjis);
		if (li < 0)
			return luaL_error(L, "%s has no local %s", name, local);
	}
	end = code_end(g_ain, body);
	for (ip = code_start(g_ain, body); ip + 2 <= end; ) {
		unsigned op = rd16(g_ain->code + ip) & 0x3FFFu;
		int n = op < NR_OPCODES ? instructions[op].nr_args : 0;
		if (n < 0 || n > 4)
			n = 0;
		if (ip + 2 + (uint32_t)n * 4 > end)
			break;
		if (local && n >= 2 && instructions[op].args[0] == T_LOCAL && instructions[op].args[1] == T_INT
		    && rd32(g_ain->code + ip + 2) == li && rd32(g_ain->code + ip + 6) == from) {
			memcpy(g_ain->code + ip + 6, &to, 4);
			hit++;
		} else if (!local && op == PUSH && rd32(g_ain->code + ip + 2) == from) {
			memcpy(g_ain->code + ip + 2, &to, 4);
			hit++;
		}
		ip += 2 + (uint32_t)n * 4;
	}
	lua_pushinteger(L, hit);
	return 1;
}

static int local_index(struct ain_function *f, const char *utf8)
{
	char *sjis = rq_utf2sjis(utf8, 0);
	int li = -1;
	for (int i = 0; sjis && i < f->nr_vars; i++) {
		if (f->vars[i].name && !strcmp(f->vars[i].name, sjis)) {
			li = i;
			break;
		}
	}
	free(sjis);
	return li;
}

/* combat.lua's (2.56.1), not part of rq: the local a function hands to a one-argument call,
 * changed to another of its locals: SH_LOCALREF from; CALLFUNC callee, or the long form
 * PUSHLOCALPAGE; PUSH from; REF; CALLFUNC callee. For the game's 戦闘味方_全体補助, which checked
 * the user (nNo) where it meant each place (nTargetNo).
 * priv.patch_call_local(name, callee, from, to) -> count. */
int rq_lua_ain_patch_call_local(lua_State *L)
{
	const char *name = luaL_checkstring(L, 1);
	const char *callee = luaL_checkstring(L, 2);
	const char *from = luaL_checkstring(L, 3);
	const char *to = luaL_checkstring(L, 4);
	uint32_t ip, end, prev[3] = { 0, 0, 0 };
	int fno, cno, body, lf, lt, seen = 0, hit = 0;
	if (!g_ain)
		return luaL_error(L, "AIN not loaded");
	fno = find_func_utf8(g_ain, name);
	if (fno < 0)
		return luaL_error(L, "function not found: %s", name);
	cno = find_func_utf8(g_ain, callee);
	if (cno < 0)
		return luaL_error(L, "function not found: %s", callee);
	body = body_fno(g_ain, fno);
	lf = local_index(&g_ain->functions[body], from);
	lt = local_index(&g_ain->functions[body], to);
	if (lf < 0 || lt < 0)
		return luaL_error(L, "%s has no local %s", name, lf < 0 ? from : to);
	end = code_end(g_ain, body);
	for (ip = code_start(g_ain, body); ip + 2 <= end; ) {
		unsigned op = rd16(g_ain->code + ip) & 0x3FFFu;
		int n = op < NR_OPCODES ? instructions[op].nr_args : 0;
		if (n < 0 || n > 4)
			n = 0;
		if (ip + 2 + (uint32_t)n * 4 > end)
			break;
		if (op == CALLFUNC && rd32(g_ain->code + ip + 2) == cno && seen >= 1) {
			uint8_t *p0 = g_ain->code + prev[0];
			if (rd16(p0) == SH_LOCALREF && rd32(p0 + 2) == lf) {
				wr32(p0 + 2, lt);
				hit++;
			} else if (seen >= 3 && rd16(p0) == REF && rd16(g_ain->code + prev[1]) == PUSH
				   && rd32(g_ain->code + prev[1] + 2) == lf
				   && rd16(g_ain->code + prev[2]) == PUSHLOCALPAGE) {
				wr32(g_ain->code + prev[1] + 2, lt);
				hit++;
			}
		}
		prev[2] = prev[1];
		prev[1] = prev[0];
		prev[0] = ip;
		seen++;
		ip += 2 + (uint32_t)n * 4;
	}
	lua_pushinteger(L, hit);
	return 1;
}

/* rq.ain.patch_int_after(name, global, from, to [, nth_ref [, window]]) */
static int l_patch_int_after(lua_State *L)
{
	const char *name = luaL_checkstring(L, 1);
	const char *global = luaL_checkstring(L, 2);
	int32_t from = (int32_t)luaL_checkinteger(L, 3);
	int32_t to = (int32_t)luaL_checkinteger(L, 4);
	int nth = (int)luaL_optinteger(L, 5, -1);
	int window = (int)luaL_optinteger(L, 6, 8);
	int fno, gi;
	char *sjis;
	if (!g_ain)
		return luaL_error(L, "AIN not loaded");
	fno = find_func_utf8(g_ain, name);
	if (fno < 0)
		return luaL_error(L, "function not found: %s", name);
	sjis = rq_utf2sjis(global, 0);
	gi = sjis ? ain_get_global(g_ain, sjis) : -1;
	free(sjis);
	if (gi < 0)
		return luaL_error(L, "global not found: %s", global);
	if (window < 1)
		return luaL_error(L, "window must be 1 or more");
	{
		uint32_t ips[64];
		int body = body_fno(g_ain, fno);
		int hit = patch_ints_after(g_ain, body, gi, from, to, nth, window, ips, 64);
		int i, n = hit < 64 ? hit : 64;
		lua_pushinteger(L, hit);
		/* The places (2.22.0): handles for rq.ain.set_code_int, kept as the function and
		 * the offset in its body, so a body the loader moves later is still found. */
		lua_createtable(L, n, 0);
		for (i = 0; i < n; i++) {
			if (g_nr_code_places >= MAX_CODE_PLACES)
				return luaL_error(L, "patch_int_after: more than %d places", MAX_CODE_PLACES);
			g_code_places[g_nr_code_places].fno = fno;
			g_code_places[g_nr_code_places].body = body;
			g_code_places[g_nr_code_places].ip = ips[i];
			g_code_places[g_nr_code_places].off = ips[i] - code_start(g_ain, body);
			g_code_places[g_nr_code_places].value = to;
			place_sig(g_ain, body, ips[i], g_code_places[g_nr_code_places].sig);
			g_nr_code_places++;
			lua_pushinteger(L, g_nr_code_places);
			lua_rawseti(L, -2, i + 1);
		}
	}
	return 2;
}

/* The slot of a place, or 0 when it cannot be found. At its offset in the function's body; else,
 * when the loader moved the body and added code to it, the one PUSH of its value with the same
 * opcodes around it. */
static uint32_t place_in(struct code_place *p, int body, int *matches)
{
	uint32_t start = code_start(g_ain, body), end = code_end(g_ain, body);
	uint32_t ip = start + p->off, found = 0;
	uint16_t sig[PLACE_BEFORE + PLACE_AFTER];
	*matches = 0;
	if (ip + 6 <= end && rd16(g_ain->code + ip) == 0x00 && rd32(g_ain->code + ip + 2) == p->value
	    && place_sig(g_ain, body, ip, sig) && !memcmp(sig, p->sig, sizeof sig)) {
		*matches = 1;
		return ip;
	}
	for (ip = start; ip + 2 <= end; ) {
		uint16_t op = rd16(g_ain->code + ip);
		int len = instr_len(op);
		if (op == 0x00 && ip + 6 <= end && rd32(g_ain->code + ip + 2) == p->value
		    && place_sig(g_ain, body, ip, sig) && !memcmp(sig, p->sig, sizeof sig)) {
			found = ip;
			(*matches)++;
		}
		ip += (uint32_t)(len < 2 ? 2 : len);
	}
	return *matches == 1 ? found : 0;
}

/* The slot of a place, or 0 when it cannot be found. In the body it was found in (a hook added later
 * wraps the function's name, not that body), at its offset; else, when the loader moved the body and
 * added code to it, the one PUSH of its value with the same opcodes around it. Then the same in the
 * body the name leads to now. */
static uint32_t code_place_ip(struct code_place *p)
{
	int bodies[2] = { p->body, body_fno(g_ain, p->fno) };
	int i, matches = 0;
	/* A wrap gives the old code a new function number and leaves it where it is, so the PUSH is
	 * first looked for at its address. */
	if (p->ip + 6 <= g_ain->code_size && rd16(g_ain->code + p->ip) == 0x00 && rd32(g_ain->code + p->ip + 2) == p->value)
		return p->ip;
	for (i = 0; i < 2; i++) {
		uint32_t ip;
		if (i == 1 && bodies[1] == bodies[0])
			break;
		ip = place_in(p, bodies[i], &matches);
		if (ip) {
			p->ip = ip;
			p->body = bodies[i];
			p->off = ip - g_ain->functions[bodies[i]].address;
			return ip;
		}
	}
	rq_log("ain: a place in function %d is not found again (%d matches)", p->body, matches);
	return 0;
}
static struct code_place *check_place(lua_State *L, int arg)
{
	lua_Integer h = luaL_checkinteger(L, arg);
	if (!g_ain)
		luaL_error(L, "AIN not loaded");
	if (h < 1 || h > g_nr_code_places)
		luaL_error(L, "no place %d: places come from rq.ain.patch_int_after", (int)h);
	return &g_code_places[h - 1];
}

/* rq.ain.set_code_int(place, value) (2.22.0) */
static int l_set_code_int(lua_State *L)
{
	struct code_place *p = check_place(L, 1);
	int32_t v = (int32_t)luaL_checkinteger(L, 2);
	uint32_t ip = code_place_ip(p);
	if (!ip) {
		lua_pushboolean(L, 0);
		return 1;
	}
	memcpy(g_ain->code + ip + 2, &v, 4);
	p->value = v;
	lua_pushboolean(L, 1);
	return 1;
}

/* rq.ain.code_int(place) (2.22.0) */
static int l_code_int(lua_State *L)
{
	struct code_place *p = check_place(L, 1);
	if (!code_place_ip(p)) {
		lua_pushnil(L);
		return 1;
	}
	lua_pushinteger(L, p->value);
	return 1;
}

static int l_agent_control(lua_State *L)
{
	const char *id = luaL_checkstring(L, 1);
	const char *label = NULL;
	int button = 0, hover = 0, has_button = 0;
	int x = 0, y = 0, w = 0, h = 0;

	if (lua_isnoneornil(L, 2)) {
		rq_agent_clear(id);
		return 0;
	}
	luaL_checktype(L, 2, LUA_TTABLE);
	lua_getfield(L, 2, "label");
	if (lua_isstring(L, -1))
		label = lua_tostring(L, -1);
	lua_getfield(L, 2, "button");
	if (lua_isnumber(L, -1)) {
		button = (int)lua_tointeger(L, -1);
		has_button = button > 0;
	}
	lua_getfield(L, 2, "hoverOnly");
	hover = lua_toboolean(L, -1);
	lua_getfield(L, 2, "x");
	if (lua_isnumber(L, -1))
		x = (int)lua_tointeger(L, -1);
	lua_getfield(L, 2, "y");
	if (lua_isnumber(L, -1))
		y = (int)lua_tointeger(L, -1);
	lua_getfield(L, 2, "w");
	if (lua_isnumber(L, -1))
		w = (int)lua_tointeger(L, -1);
	lua_getfield(L, 2, "h");
	if (lua_isnumber(L, -1))
		h = (int)lua_tointeger(L, -1);
	if (has_button) {
		if (!rq_agent_set(id, label, button, hover))
			return luaL_error(L, "agent.control: id or button rejected");
	} else if (w > 0 && h > 0) {
		if (!rq_agent_set_rect(id, label, x, y, w, h))
			return luaL_error(L, "agent.control: id or rect rejected");
	} else {
		return luaL_error(L, "agent.control: need button or x,y,w,h");
	}
	lua_pushboolean(L, 1);
	return 1;
}

/* Mods load before vm_execute_ain, when the VM stack and heap do not exist yet.
 * These calls use them, and a crash there is an access violation pcall cannot catch. */
static int game_call(lua_State *L)
{
	if (!heap || !heap_size || !heap[0].page)
		return luaL_error(L, "rq.%s: the game is not running yet. Call it from rq.on_frame or a callback, not at the top level of a mod",
				lua_tostring(L, lua_upvalueindex(2)));
	lua_pushvalue(L, lua_upvalueindex(1));
	lua_insert(L, 1);
	lua_call(L, lua_gettop(L) - 1, LUA_MULTRET);
	return lua_gettop(L);
}

static void guard_game_calls(lua_State *L)
{
	static const struct { const char *module; const char *names; } k_calls[] = {
		{ "hud", "text_width wrap cg text_begin" },
		{ "input", "set_key set_mouse wheel release type" },
		{ "ui", "get aim shot shot_result" },
		{ "loot", "list" },
		{ "orb", "roster get_state set_state set_status get_hp get_max_hp set_hp full_heal" },
		{ "skill", "get" },
		{ "chara", "grant rank slots set_slot set_flavor weapon_detail apply_mod offers set_offer"
			" max_uses set_uses set_bar clear_slot recruit find is_recruited dismiss recalc"
			" number get set skill_points add_skill_points forget" },
		{ "item", "number get set give transform equipped remove equip" },
		{ "shop", "in_stock stock" },
		{ "battle", "set_flame set_buff buffs get_drop set_drop skill_usable" }, /* start: Lua since 2.36.0 */
		{ "party", "get set" },
		{ "dungeon", "grid" },
		{ "sprite", "new scene" },
		{ "random", "seed" },
		{ "quests", "_debug_clear new_this_run current" }, /* state, set_state, unlock: Lua since 2.41.0 */
	};
	size_t i;

	for (i = 0; i < sizeof k_calls / sizeof k_calls[0]; i++) {
		const char *p = k_calls[i].names;
		lua_getfield(L, -1, k_calls[i].module);
		while (*p) {
			char name[32], full[64];
			size_t n = strcspn(p, " ");
			snprintf(name, sizeof name, "%.*s", (int)n, p);
			snprintf(full, sizeof full, "%s.%s", k_calls[i].module, name);
			lua_getfield(L, -1, name);
			if (lua_iscfunction(L, -1)) {
				lua_pushstring(L, full);
				lua_pushcclosure(L, game_call, 2);
				lua_setfield(L, -2, name);
			} else {
				rq_log("guard: rq.%s is not a C function", full);
				lua_pop(L, 1);
			}
			p += n;
			if (*p == ' ')
				p++;
		}
		lua_pop(L, 1);
	}
}

/* rq.traceback([co,] msg): the sandbox has no debug library. */
/* Real time. rq.on_frame runs per game update, which is not a steady rate. */
static int l_time_ms(lua_State *L)
{
	lua_pushinteger(L, (lua_Integer)SDL_GetTicks64());
	return 1;
}

static int l_traceback(lua_State *L)
{
	lua_State *from = lua_isthread(L, 1) ? lua_tothread(L, 1) : L;
	int msg = from == L ? 1 : 2;
	luaL_traceback(L, from, luaL_optstring(L, msg, NULL), from == L ? 1 : 0);
	return 1;
}

static void open_rq(lua_State *L)
{
	lua_newtable(L);
	set_cfn(L, "log", l_log);
	set_cfn(L, "traceback", l_traceback);
	set_cfn(L, "time_ms", l_time_ms);
	set_cfn(L, "on_frame", rq_lua_on_frame);
	lua_pushstring(L, g_rq_game_dir);
	lua_setfield(L, -2, "game_dir");
	lua_pushstring(L, g_rq_mods_dir);
	lua_setfield(L, -2, "mods_dir");

	lua_newtable(L);
	set_cfn(L, "patch_float", l_patch_float);
	set_cfn(L, "patch_int", l_patch_int);
	set_cfn(L, "patch_int_after", l_patch_int_after);
	set_cfn(L, "set_code_int", l_set_code_int);
	set_cfn(L, "code_int", l_code_int);
	set_cfn(L, "stack", rq_lua_ain_stack);
	set_cfn(L, "skip_msgbox", l_skip_msgbox);
	set_cfn(L, "skip_sdl_msgbox", l_skip_sdl_msgbox);
	set_cfn(L, "find", l_find_funcs);
	lua_setfield(L, -2, "ain");

	lua_newtable(L);
	set_cfn(L, "camera", l_dungeon_camera);
	set_cfn(L, "active", rq_lua_dungeon_active);
	set_cfn(L, "exploring", rq_lua_dungeon_exploring);
	set_cfn(L, "on_map", rq_lua_dungeon_on_map);
	set_cfn(L, "grid", rq_lua_dungeon_grid);
	lua_setfield(L, -2, "dungeon");

	lua_newtable(L);
	set_cfn(L, "mouse", rq_lua_input_mouse);
	set_cfn(L, "key", rq_lua_input_key);
	set_cfn(L, "code", rq_lua_input_code);
	set_cfn(L, "set_key", rq_lua_input_set_key);
	set_cfn(L, "set_mouse", rq_lua_input_set_mouse);
	set_cfn(L, "wheel", rq_lua_input_wheel);
	set_cfn(L, "scroll", rq_lua_input_scroll);
	set_cfn(L, "release", rq_lua_input_release);
	set_cfn(L, "type", rq_lua_input_type);
	lua_setfield(L, -2, "input");

	rq_pad_lua(L);
	lua_setfield(L, -2, "pad");

	lua_newtable(L);
	set_cfn(L, "get", rq_lua_ui_get);
	set_cfn(L, "aim", rq_lua_ui_aim);
	set_cfn(L, "shot", rq_lua_ui_shot);
	set_cfn(L, "shot_result", rq_lua_ui_shot_result);
	set_cfn(L, "window", rq_lua_ui_window);
	set_cfn(L, "set_window_size", rq_lua_ui_set_window_size);
	set_cfn(L, "set_window_name", rq_lua_ui_set_window_name);
	set_cfn(L, "set_wide", rq_lua_ui_set_wide);
	set_cfn(L, "wide", rq_lua_ui_wide);
	set_cfn(L, "choosing", rq_lua_ui_choosing);
	lua_setfield(L, -2, "ui");

	lua_newtable(L);
	set_cfn(L, "action", rq_lua_debug_action);
	set_cfn(L, "stats", rq_lua_debug_stats);
	lua_setfield(L, -2, "debug");

	lua_newtable(L);
	set_cfn(L, "rect", rq_lua_hud_rect);
	set_cfn(L, "text", rq_lua_hud_text);
	set_cfn(L, "cg", rq_lua_hud_cg);
	set_cfn(L, "cg_size", rq_lua_hud_cg_size);
	set_cfn(L, "clip", rq_lua_hud_clip);
	set_cfn(L, "clip_push", rq_lua_hud_clip_push);
	set_cfn(L, "top", rq_lua_hud_top);
	set_cfn(L, "clip_pop", rq_lua_hud_clip_pop);
	set_cfn(L, "hit", rq_lua_hud_hit);
	set_cfn(L, "clicked", rq_lua_hud_clicked);
	set_cfn(L, "block_game_input", rq_lua_hud_block);
	set_cfn(L, "capture_mouse", rq_lua_hud_capture_mouse);
	set_cfn(L, "captured", rq_lua_hud_captured);
	set_cfn(L, "screen", rq_lua_hud_screen);
	set_cfn(L, "text_width", rq_lua_hud_text_width);
	set_cfn(L, "wrap", rq_lua_hud_wrap);
	set_cfn(L, "block_keys", rq_lua_hud_block_keys);
	set_cfn(L, "text_begin", rq_lua_hud_text_begin);
	set_cfn(L, "text_value", rq_lua_hud_text_value);
	set_cfn(L, "text_end", rq_lua_hud_text_end);
	lua_setfield(L, -2, "hud");

	lua_newtable(L);
	set_cfn(L, "install", l_saves_install);
	set_cfn(L, "title", rq_lua_saves_title);
	set_cfn(L, "active", rq_lua_saves_active);
	set_cfn(L, "list", rq_lua_saves_list);
	set_cfn(L, "current_mods", rq_lua_saves_current_mods);
	set_cfn(L, "vanilla", rq_lua_saves_vanilla);
	set_cfn(L, "create", rq_lua_saves_create);
	set_cfn(L, "clone", rq_lua_saves_clone);
	set_cfn(L, "import_vanilla", rq_lua_saves_import_vanilla);
	set_cfn(L, "rename", rq_lua_saves_rename);
	set_cfn(L, "delete", rq_lua_saves_delete);
	set_cfn(L, "switch", rq_lua_saves_switch);
	set_cfn(L, "faces", rq_lua_saves_faces);               /* 2.65.0 */
	set_cfn(L, "import_faces", rq_lua_saves_import_faces); /* 2.65.0 */
	set_cfn(L, "open_folder", rq_lua_saves_open_folder);   /* 2.65.0 */
	lua_setfield(L, -2, "saves");

	lua_newtable(L);
	set_cfn(L, "install", l_loot_install);
	set_cfn(L, "list", rq_lua_loot_list);
	set_cfn(L, "add", rq_lua_loot_add);
	set_cfn(L, "remove", rq_lua_loot_remove);
	set_cfn(L, "on_pick", rq_lua_loot_on_pick);
	lua_setfield(L, -2, "loot");

	lua_newtable(L);
	set_install(L, "install", AI_CHEST);
	set_installing(L, "on_attempt", rq_lua_chest_on_attempt, AI_CHEST);
	set_installing(L, "on_result", rq_lua_chest_on_result, AI_CHEST);
	set_cfn(L, "get", rq_lua_chest_get);
	set_cfn(L, "set", rq_lua_chest_set);
	lua_setfield(L, -2, "chest");

	lua_newtable(L);
	set_install(L, "install", AI_ORB);
	set_installing(L, "on_heal", rq_lua_orb_on_heal, AI_ORB);
	set_installing(L, "roster", rq_lua_orb_roster, AI_ORB);
	set_installing(L, "get_state", rq_lua_orb_get_state, AI_ORB);
	set_installing(L, "set_state", rq_lua_orb_set_state, AI_ORB);
	set_installing(L, "set_status", rq_lua_orb_set_status, AI_ORB);
	set_installing(L, "get_hp", rq_lua_orb_get_hp, AI_ORB);
	set_installing(L, "get_max_hp", rq_lua_orb_get_max_hp, AI_ORB);
	set_installing(L, "set_hp", rq_lua_orb_set_hp, AI_ORB);
	set_installing(L, "full_heal", rq_lua_orb_full_heal, AI_ORB);
	lua_setfield(L, -2, "orb");

	lua_newtable(L);
	set_install(L, "install", AI_SKILL);
	set_installing(L, "on_describe", rq_lua_skill_on_describe, AI_SKILL);
	set_installing(L, "get", rq_lua_skill_get, AI_SKILL);
	set_installing(L, "define", rq_lua_skill_define, AI_SKILL);
	set_installing(L, "patch", rq_lua_skill_patch, AI_SKILL);
	set_installing(L, "sort_as", rq_lua_skill_sort_as, AI_SKILL);
	lua_setfield(L, -2, "skill");

	lua_newtable(L);
	set_cfn(L, "control", l_agent_control);
	set_cfn(L, "widgets", rq_lua_agent_widgets);
	lua_setfield(L, -2, "agent");

	lua_newtable(L);
	set_install(L, "install", AI_CHARA);
	set_installing(L, "grant", rq_lua_chara_grant, AI_CHARA);
	set_installing(L, "rank", rq_lua_chara_rank, AI_CHARA);
	set_installing(L, "slots", rq_lua_chara_slots, AI_CHARA);
	set_installing(L, "set_slot", rq_lua_chara_set_slot, AI_CHARA);
	set_installing(L, "set_flavor", rq_lua_chara_set_flavor, AI_CHARA);
	set_installing(L, "weapon_detail", rq_lua_chara_weapon_detail, AI_CHARA);
	set_installing(L, "apply_mod", rq_lua_chara_apply_mod, AI_CHARA);
	set_installing(L, "on_recalc", rq_lua_chara_on_recalc, AI_CHARA);
	set_installing(L, "on_offer", rq_lua_chara_on_offer, AI_CHARA);
	set_installing(L, "offers", rq_lua_chara_offers, AI_CHARA);
	set_installing(L, "set_offer", rq_lua_chara_set_offer, AI_CHARA);
	set_installing(L, "max_uses", rq_lua_chara_max_uses, AI_CHARA);
	set_installing(L, "set_uses", rq_lua_chara_set_uses, AI_CHARA);
	set_installing(L, "set_bar", rq_lua_chara_set_bar, AI_CHARA);
	set_installing(L, "clear_slot", rq_lua_chara_clear_slot, AI_CHARA);
	set_cfn(L, "define", rq_lua_chara_define);
	set_cfn(L, "recruit", rq_lua_chara_recruit);
	set_cfn(L, "find", rq_lua_chara_find);
	set_cfn(L, "is_recruited", rq_lua_chara_is_recruited);
	set_cfn(L, "dismiss", rq_lua_chara_dismiss);
	set_cfn(L, "recalc", rq_lua_chara_recalc);
	set_cfn(L, "number", rq_lua_chara_number);
	set_cfn(L, "id_of", rq_lua_chara_id_of);
	set_cfn(L, "no", rq_lua_chara_no);
	set_cfn(L, "edit", rq_lua_chara_edit);
	set_cfn(L, "get", rq_lua_chara_get);
	set_cfn(L, "set", rq_lua_chara_set);
	set_cfn(L, "skill_points", rq_lua_chara_skill_points);
	set_cfn(L, "add_skill_points", rq_lua_chara_add_skill_points);
	set_cfn(L, "forget", rq_lua_chara_forget);
	set_cfn(L, "on_create", rq_lua_chara_on_create);
	set_cfn(L, "on_forget", rq_lua_chara_on_forget);
	lua_setfield(L, -2, "chara");

	lua_newtable(L);
	set_cfn(L, "define", rq_lua_item_define);
	set_cfn(L, "edit", rq_lua_item_edit);
	set_cfn(L, "number", rq_lua_item_number);
	set_cfn(L, "id_of", rq_lua_item_id_of);
	set_cfn(L, "no", rq_lua_item_no);
	set_cfn(L, "get", rq_lua_item_get);
	set_cfn(L, "find", rq_lua_item_find);
	set_cfn(L, "count", rq_lua_item_count);
	set_cfn(L, "set", rq_lua_item_set);
	set_cfn(L, "give", rq_lua_item_give);
	set_cfn(L, "transform", rq_lua_item_transform);
	set_cfn(L, "equipped", rq_lua_item_equipped);
	set_cfn(L, "remove", rq_lua_item_remove);
	set_cfn(L, "equip", rq_lua_item_equip);
	set_cfn(L, "on_create", rq_lua_item_on_create);
	lua_setfield(L, -2, "item");

	lua_newtable(L);
	set_cfn(L, "add", rq_lua_image_add);
	set_cfn(L, "replace", rq_lua_image_replace);
	set_cfn(L, "restore", rq_lua_image_restore);
	set_cfn(L, "info", rq_lua_image_info);
	set_cfn(L, "compose", rq_lua_image_compose);
	set_cfn(L, "add_gif", rq_lua_image_add_gif);
	set_cfn(L, "remove_gif", rq_lua_image_remove_gif);
	set_cfn(L, "gif_info", rq_lua_image_gif_info);
	set_cfn(L, "flash_bitmap", rq_lua_image_flash_bitmap);
	set_cfn(L, "flash_bitmaps", rq_lua_image_flash_bitmaps);
	set_cfn(L, "texture", rq_lua_image_texture);
	set_cfn(L, "textures", rq_lua_image_textures);
	/* 2.63.0; play_flash is Lua over rq.sprite (lua/sprite.lua). */
	set_cfn(L, "add_flash", rq_lua_image_add_flash);
	set_cfn(L, "remove_flash", rq_lua_image_remove_flash);
	set_cfn(L, "flash_info", rq_lua_image_flash_info);
	lua_setfield(L, -2, "image");

	lua_newtable(L);
	set_cfn(L, "get", rq_lua_store_get);
	set_cfn(L, "set", rq_lua_store_set);
	set_cfn(L, "delete", rq_lua_store_delete);
	set_cfn(L, "keys", rq_lua_store_keys);
	rq_store_push_global(L);
	lua_setfield(L, -2, "global");
	lua_setfield(L, -2, "store");

	lua_newtable(L);
	set_install(L, "install", AI_CHARA);
	set_installing(L, "on_physical", rq_lua_combat_on_physical, AI_CHARA);
	set_installing(L, "on_accuracy", rq_lua_combat_on_accuracy, AI_CHARA);
	set_installing(L, "on_crit", rq_lua_combat_on_crit, AI_CHARA);
	lua_setfield(L, -2, "combat");

	lua_newtable(L);
	set_install(L, "install", AI_COUNTER);
	set_installing(L, "on_guard_counter", rq_lua_counter_on_guard_counter, AI_COUNTER);
	lua_setfield(L, -2, "counter");

	lua_newtable(L);
	set_install(L, "install", AI_SHOP);
	set_installing(L, "on_stock", rq_lua_shop_on_stock, AI_SHOP);
	set_installing(L, "in_stock", rq_lua_shop_in_stock, AI_SHOP);
	set_installing(L, "stock", rq_lua_shop_stock, AI_SHOP);
	set_cfn(L, "on_buy", rq_lua_shop_on_buy);
	lua_setfield(L, -2, "shop");

	lua_newtable(L);
	set_install(L, "install", AI_BATTLE);
	set_installing(L, "on_select_key", rq_lua_battle_on_select_key, AI_BATTLE);
	set_cfn(L, "on_start", rq_lua_battle_on_start);
	set_cfn(L, "on_end", rq_lua_battle_on_end);
	set_cfn(L, "on_down", rq_lua_battle_on_down);
	set_cfn(L, "on_support", rq_lua_battle_on_support);
	set_cfn(L, "on_switch", rq_lua_battle_on_switch);
	set_install(L, "install_flame", AI_MARKS);
	set_installing(L, "set_flame", rq_lua_battle_set_flame, AI_MARKS);
	set_cfn(L, "set_buff", rq_lua_battle_set_buff);
	set_cfn(L, "set_rank_buff", rq_lua_battle_set_rank_buff);
	set_installing(L, "set_mark", rq_lua_battle_set_mark, AI_MARKS);
	set_cfn(L, "install_states", rq_lua_battle_install_states);
	set_cfn(L, "states", rq_lua_battle_states);
	set_cfn(L, "set_state", rq_lua_battle_set_state);
	set_cfn(L, "buffs", rq_lua_battle_buffs);
	set_cfn(L, "get_drop", rq_lua_battle_get_drop);
	set_cfn(L, "set_drop", rq_lua_battle_set_drop);
	set_installing(L, "in_ally_select", rq_lua_battle_in_ally_select, AI_BATTLE);
	set_installing(L, "actor", rq_lua_battle_actor, AI_BATTLE);
	set_installing(L, "skill_usable", rq_lua_battle_skill_usable, AI_BATTLE);
	set_cfn(L, "set_face", rq_lua_battle_set_face);
	set_cfn(L, "get_face", rq_lua_battle_get_face);
	set_cfn(L, "on_hp", rq_lua_battle_on_hp);
	lua_setfield(L, -2, "battle");

	lua_newtable(L);
	set_cfn(L, "get", rq_lua_party_get);
	set_cfn(L, "set", rq_lua_party_set);
	lua_setfield(L, -2, "party");

	lua_newtable(L);
	set_cfn(L, "seed", rq_lua_random_seed);
	set_cfn(L, "fix", rq_lua_random_fix);
	lua_setfield(L, -2, "random");

	lua_newtable(L);
	set_cfn(L, "set", rq_lua_speed_set);
	set_cfn(L, "get", rq_lua_speed_get);
	lua_setfield(L, -2, "speed");

	lua_newtable(L);
	set_cfn(L, "play", rq_lua_sound_play);
	set_cfn(L, "play_flash", rq_lua_sound_play_flash);
	set_cfn(L, "flash_info", rq_lua_sound_flash_info);
	set_cfn(L, "stop", rq_lua_sound_stop);
	set_cfn(L, "playing", rq_lua_sound_playing);
	set_cfn(L, "set_volume", rq_lua_sound_set_volume);
	set_cfn(L, "add", rq_lua_sound_add); /* 2.78.0 */
	lua_setfield(L, -2, "sound");

	rq_sprite_open(L, lua_gettop(L));
	rq_query_bind(L);
	rq_scene_open(L, lua_gettop(L));
	rq_battle_lua_open(L, lua_gettop(L));
	rq_item_open_lua(L, lua_gettop(L));
	rq_sprite_hooks(L, lua_gettop(L));
	rq_savedata_open(L, lua_gettop(L)); /* 2.34.0: rq.savedata, rq.saves.on_save and on_load */
	rq_uikit_open(L, lua_gettop(L));
	rq_config_open(L, lua_gettop(L));
	rq_music_open_lua(L, lua_gettop(L)); /* after rq.uikit and rq.config (2.27.0: the page) */
	rq_sandbox_open(L, lua_gettop(L));
	rq_updates_open(L, lua_gettop(L)); /* 2.85.0: rq.mod.info and updates; after rq.mod and rq.config */
	rq_ids_open(L, lua_gettop(L));
	guard_game_calls(L);
	rq_deprecated_lua_open(L, lua_gettop(L)); /* 2.70.0: after guard_game_calls, which wraps C functions only */
	lua_setglobal(L, "rq");
}

/* The engine's own rq.* API, walked once after open_rq and before any mod runs, so the
 * docs coverage check (`rqmod-ctl apidump`, tools/apidoc) sees what the engine exposes
 * and nothing a mod added. Built on the game thread; the pipe thread only reads the text. */
static char *g_api_dump;

static void api_dump_walk(lua_State *L, int t, const char *prefix, cJSON *arr, int visited, int depth)
{
	lua_pushnil(L);
	while (lua_next(L, t)) {
		char name[256];
		const char *kind;
		int vt = lua_type(L, -1);
		if (lua_type(L, -2) != LUA_TSTRING) {
			lua_pop(L, 1);
			continue;
		}
		snprintf(name, sizeof name, "%s.%s", prefix, lua_tostring(L, -2));
		kind = vt == LUA_TFUNCTION ? "function" : vt == LUA_TTABLE ? "table" : "value";
		cJSON *o = cJSON_CreateObject();
		cJSON_AddStringToObject(o, "name", name);
		cJSON_AddStringToObject(o, "kind", kind);
		cJSON_AddItemToArray(arr, o);
		if (vt == LUA_TTABLE && depth < 3) {
			lua_pushvalue(L, -1);
			if (lua_rawget(L, visited) == LUA_TNIL) {
				lua_pop(L, 1);
				lua_pushvalue(L, -1);
				lua_pushboolean(L, 1);
				lua_rawset(L, visited);
				api_dump_walk(L, lua_gettop(L), name, arr, visited, depth + 1);
			} else {
				lua_pop(L, 1);
			}
		}
		lua_pop(L, 1);
	}
}

static void api_dump_build(lua_State *L)
{
	cJSON *root = cJSON_CreateObject(), *arr;
	char *printed;
	int top = lua_gettop(L);
	if (!root)
		return;
	cJSON_AddStringToObject(root, "version", RQ_VERSION);
	arr = cJSON_AddArrayToObject(root, "entries");
	lua_newtable(L);
	int visited = lua_gettop(L);
	if (lua_getglobal(L, "rq") == LUA_TTABLE) {
		lua_pushvalue(L, -1);
		lua_pushboolean(L, 1);
		lua_rawset(L, visited);
		api_dump_walk(L, lua_gettop(L), "rq", arr, visited, 1);
	}
	lua_settop(L, top);
	printed = cJSON_PrintUnformatted(root);
	cJSON_Delete(root);
	if (!printed)
		return;
	free(g_api_dump);
	g_api_dump = malloc(strlen(printed) + 2);
	if (g_api_dump)
		sprintf(g_api_dump, "%s\n", printed);
	free(printed);
}

char *rq_api_dump_json(void)
{
	return g_api_dump ? strdup(g_api_dump) : NULL;
}

struct rq_loaded_mod {
	char name[80];
	char path[RQ_PATH_MAX];
};

static struct rq_loaded_mod g_loaded_mods[RQ_ORDER_MAX];
static int g_nloaded_mods;

static void note_loaded_mod(const char *name, const char *path)
{
	struct rq_loaded_mod *m;
	int i;
	if (!name || !name[0] || !path || !path[0])
		return;
	i = g_nloaded_mods;
	if (i >= RQ_ORDER_MAX)
		return;
	m = &g_loaded_mods[i];
	snprintf(m->name, sizeof m->name, "%s", name);
	snprintf(m->path, sizeof m->path, "%s", path);
	g_nloaded_mods = i + 1;
}

int rq_mod_count(void)
{
	return g_nloaded_mods;
}

const char *rq_mod_id(int i)
{
	return i >= 0 && i < g_nloaded_mods ? g_loaded_mods[i].name : NULL;
}

const char *rq_mod_dir(int i)
{
	return i >= 0 && i < g_nloaded_mods ? g_loaded_mods[i].path : NULL;
}

int rq_mods_json(char **json_out)
{
	cJSON *root, *arr;
	char *printed;
	int i, n;
	size_t len;
	if (!json_out)
		return 0;
	*json_out = NULL;
	root = cJSON_CreateObject();
	if (!root)
		return 0;
	arr = cJSON_AddArrayToObject(root, "mods");
	n = g_nloaded_mods;
	if (n < 0)
		n = 0;
	if (n > RQ_ORDER_MAX)
		n = RQ_ORDER_MAX;
	for (i = 0; i < n; i++) {
		cJSON *o = cJSON_CreateObject();
		cJSON_AddStringToObject(o, "name", g_loaded_mods[i].name);
		cJSON_AddStringToObject(o, "path", g_loaded_mods[i].path);
		cJSON_AddItemToArray(arr, o);
	}
	printed = cJSON_PrintUnformatted(root);
	cJSON_Delete(root);
	if (!printed)
		return 0;
	len = strlen(printed);
	*json_out = malloc(len + 2);
	if (!*json_out) {
		free(printed);
		return 0;
	}
	memcpy(*json_out, printed, len);
	(*json_out)[len] = '\n';
	(*json_out)[len + 1] = 0;
	free(printed);
	return 1;
}

/* An error's first words without the mod's folder (dir), for the RQ MOD page's line (2.85.0). */
static const char *mod_error(const char *msg, const char *dir)
{
	size_t n = dir ? strlen(dir) : 0;
	if (!msg)
		return "an error in init.lua";
	if (n && !strncmp(msg, dir, n) && (msg[n] == '\\' || msg[n] == '/'))
		return msg + n + 1;
	/* Lua cuts a long file name at its start ("...ce Quest Magnum - Mods\mods\x\init.lua:1: ..."):
	 * what follows the mod's folder's own name, else the file's name alone. */
	if (n && !strncmp(msg, "...", 3)) {
		const char *base = dir + n, *at, *lua;
		size_t bn;
		while (base > dir && base[-1] != '\\' && base[-1] != '/')
			base--;
		bn = strlen(base);
		for (at = strstr(msg, base); bn && at; at = strstr(at + 1, base)) {
			if (at > msg && (at[-1] == '\\' || at[-1] == '/') && (at[bn] == '\\' || at[bn] == '/'))
				return at + bn + 1;
		}
		lua = strstr(msg, ".lua:");
		if (lua) {
			for (at = lua; at > msg && at[-1] != '\\' && at[-1] != '/'; at--)
				;
			if (at > msg)
				return at;
		}
	}
	return msg;
}

static int load_one_lua(lua_State *L, const char *path, const char *name, const char *note_path, int env, int found)
{
	int err;
	if (name && name[0])
		rq_debug_unload_mod(name);
	err = luaL_loadfile(L, path);
	if (err != LUA_OK) {
		rq_log("load error %s: %s", path, lua_tostring(L, -1));
		rq_found_done(found, 0, mod_error(lua_tostring(L, -1), note_path));
		lua_pop(L, 1);
		rq_sandbox_mod_done(L, env, 0);
		return 0;
	}
	rq_sandbox_set_env(L, -1, env);
	/* What init.lua returns is what the mod shares (require of its id, rq.mod.get). */
	if (lua_pcall(L, 0, 1, 0) != LUA_OK) {
		rq_log("run error %s: %s", path, lua_tostring(L, -1));
		rq_found_done(found, 0, mod_error(lua_tostring(L, -1), note_path));
		lua_pop(L, 1);
		rq_sandbox_mod_done(L, env, 0);
		return 0;
	}
	rq_sandbox_mod_done(L, env, 1);
	rq_found_done(found, 1, NULL);
	rq_log("Loaded mod file %s", path);
	if (name && note_path)
		note_loaded_mod(name, note_path);
	return 1;
}

#ifdef _WIN32
struct rq_mod_disk {
	struct rq_mod_node node;
	int found; /* its index among the mods found (2.85.0), or -1 */
	char dir[RQ_PATH_MAX];
	char init[RQ_PATH_MAX];
};

static int read_id_list(cJSON *obj, const char *key, char dest[][RQ_ID_LEN], int *n)
{
	cJSON *a, *el;
	*n = 0;
	a = cJSON_GetObjectItemCaseSensitive(obj, key);
	if (!a)
		return 0;
	if (!cJSON_IsArray(a))
		return 0;
	for (el = a->child; el; el = el->next) {
		if (!cJSON_IsString(el) || !el->valuestring || !el->valuestring[0])
			continue;
		if (*n >= RQ_EDGE_MAX)
			return -1;
		snprintf(dest[*n], RQ_ID_LEN, "%s", el->valuestring);
		(*n)++;
	}
	return 0;
}

static int read_manifest(const char *path, const char *folder, struct rq_mod_disk *d)
{
	FILE *fp;
	char *buf;
	long sz;
	cJSON *root, *v;
	memset(d, 0, sizeof *d);
	fp = rq_fopen(path, "rb");
	if (!fp)
		return 0;
	if (fseek(fp, 0, SEEK_END) != 0) {
		fclose(fp);
		return 0;
	}
	sz = ftell(fp);
	if (sz < 2 || sz > 65536) {
		fclose(fp);
		return 0;
	}
	rewind(fp);
	buf = malloc((size_t)sz + 1);
	if (!buf) {
		fclose(fp);
		return 0;
	}
	if (fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
		free(buf);
		fclose(fp);
		return 0;
	}
	buf[sz] = 0;
	fclose(fp);
	root = cJSON_Parse(buf);
	free(buf);
	if (!root)
		return 0;
	snprintf(d->node.id, sizeof d->node.id, "%s", folder);
	v = cJSON_GetObjectItemCaseSensitive(root, "id");
	if (cJSON_IsString(v) && v->valuestring && v->valuestring[0])
		snprintf(d->node.id, sizeof d->node.id, "%s", v->valuestring);
	d->found = rq_found_manifest(d->node.id, root);
	v = cJSON_GetObjectItemCaseSensitive(root, "priority");
	if (cJSON_IsNumber(v))
		d->node.priority = (int)v->valuedouble;
	v = cJSON_GetObjectItemCaseSensitive(root, "loader");
	if (cJSON_IsString(v) && v->valuestring)
		snprintf(d->node.loader, sizeof d->node.loader, "%s", v->valuestring);
	if (read_id_list(root, "dependencies", d->node.deps, &d->node.ndeps) < 0
			|| read_id_list(root, "loadAfter", d->node.after, &d->node.nafter) < 0
			|| read_id_list(root, "loadBefore", d->node.before, &d->node.nbefore) < 0
			|| read_id_list(root, "conflicts", d->node.conf, &d->node.nconf) < 0) {
		cJSON_Delete(root);
		return -1;
	}
	cJSON_Delete(root);
	return 1;
}

static void log_skips(struct rq_mod_disk *mods, int n)
{
	char cycle[512];
	int i, used = 0, any = 0;
	cycle[0] = 0;
	for (i = 0; i < n; i++) {
		struct rq_mod_node *m = &mods[i].node;
		if (m->skip == RQ_SKIP_NONE)
			continue;
		if (m->skip == RQ_SKIP_CYCLE) {
			used += snprintf(cycle + used, sizeof cycle - used, "%s%s",
					any ? ", " : "", m->id);
			any = 1;
			continue;
		}
		if (m->skip == RQ_SKIP_VERSION)
			rq_log("skip %s: loader %s is newer than %s", m->id, m->why_id, RQ_VERSION);
		else if (m->skip == RQ_SKIP_LOADER)
			rq_log("skip %s: loader '%s' is not a semver", m->id, m->why_id);
		else if (m->skip == RQ_SKIP_CONFLICT)
			rq_log("skip %s: conflict %s", m->id, m->why_id);
		else if (m->skip == RQ_SKIP_DEP)
			rq_log("skip %s: missing dependency %s", m->id, m->why_id);
		else if (m->skip == RQ_SKIP_DUP)
			rq_log("skip %s: duplicate id %s", m->id, m->why_id);
		else
			rq_log("skip %s", m->id);
	}
	if (any)
		rq_log("skip cycle: %s", cycle);
}

/* Why each skipped mod is not loaded, for rq.mod.info and the RQ MOD page (2.85.0), as the log says. */
static void note_skips(struct rq_mod_disk *mods, int n)
{
	char why[200];
	int i;
	for (i = 0; i < n; i++) {
		struct rq_mod_node *m = &mods[i].node;
		if (m->skip == RQ_SKIP_NONE)
			continue;
		if (m->skip == RQ_SKIP_VERSION)
			snprintf(why, sizeof why, "it needs RQ MOD %s", m->why_id);
		else if (m->skip == RQ_SKIP_LOADER)
			snprintf(why, sizeof why, "its loader '%s' is not a version", m->why_id);
		else if (m->skip == RQ_SKIP_CONFLICT)
			snprintf(why, sizeof why, "it conflicts with %s", m->why_id);
		else if (m->skip == RQ_SKIP_DEP)
			snprintf(why, sizeof why, "it needs the mod %s", m->why_id);
		else if (m->skip == RQ_SKIP_DUP)
			snprintf(why, sizeof why, "another folder has its id");
		else if (m->skip == RQ_SKIP_CYCLE)
			snprintf(why, sizeof why, "its dependencies go round in a circle");
		else
			snprintf(why, sizeof why, "skipped");
		rq_found_skip(mods[i].found, why);
	}
}

static int load_mods(lua_State *L, uint64_t *ordered)
{
	WIN32_FIND_DATAW fd;
	HANDLE h;
	char pattern[RQ_PATH_MAX];
	wchar_t wpattern[RQ_PATH_MAX];
	struct rq_mod_disk *mods;
	struct rq_mod_node *nodes;
	int order[RQ_ORDER_MAX];
	int envs[RQ_ORDER_MAX];
	char full[80];
	int n = 0, i, norder, loaded = 0;

	/* Folders with mod.json only. loadorder.txt is not read. */
	snprintf(pattern, sizeof pattern, "%s\\*", g_rq_mods_dir);
	if (!rq_wpath(pattern, wpattern, RQ_PATH_MAX))
		return 0;
	h = FindFirstFileW(wpattern, &fd);
	if (h == INVALID_HANDLE_VALUE)
		return 0;
	/* On the heap (2.91.8), as a mod's is 10 KB with its lists; one more place to read a mod past
	 * the limit into, so the RQ MOD page names it with its reason. */
	mods = xcalloc(RQ_ORDER_MAX + 1, sizeof *mods);
	nodes = xcalloc(RQ_ORDER_MAX, sizeof *nodes);
	snprintf(full, sizeof full, "RQ MOD loads at most %d mods", RQ_ORDER_MAX);
	do {
		char json[RQ_PATH_MAX], init[RQ_PATH_MAX], folder[RQ_PATH_MAX];
		int rc;
		if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
			continue;
		if (fd.cFileName[0] == L'.')
			continue;
		if (!rq_utf8_name(fd.cFileName, folder, (int)sizeof folder))
			continue;
		snprintf(json, sizeof json, "%s\\%s\\mod.json", g_rq_mods_dir, folder);
		snprintf(init, sizeof init, "%s\\%s\\init.lua", g_rq_mods_dir, folder);
		if (rq_file_attrs(json) == INVALID_FILE_ATTRIBUTES) {
			if (rq_file_attrs(init) != INVALID_FILE_ATTRIBUTES)
				rq_log("skip %s: no mod.json", folder);
			continue;
		}
		rc = read_manifest(json, folder, &mods[n]);
		if (rc == 0) {
			rq_log("skip %s: bad mod.json", folder);
			rq_found_skip(rq_found_manifest(folder, NULL), "its mod.json could not be read");
			continue;
		}
		if (rc < 0) {
			rq_log("skip %s: too many dependencies", mods[n].node.id[0] ? mods[n].node.id : folder);
			rq_found_skip(mods[n].found, "a list in its mod.json names more than 16 mods");
			continue;
		}
		if (rq_file_attrs(init) == INVALID_FILE_ATTRIBUTES) {
			rq_log("skip %s: no init.lua", mods[n].node.id);
			rq_found_skip(mods[n].found, "it has no init.lua");
			continue;
		}
		if (n >= RQ_ORDER_MAX) {
			rq_log("skip %s: %s", mods[n].node.id, full);
			rq_found_skip(mods[n].found, full);
			continue;
		}
		snprintf(mods[n].dir, sizeof mods[n].dir, "%s\\%s", g_rq_mods_dir, folder);
		snprintf(mods[n].init, sizeof mods[n].init, "%s", init);
		n++;
	} while (FindNextFileW(h, &fd));
	FindClose(h);

	for (i = 0; i < n; i++)
		nodes[i] = mods[i].node;
	norder = rq_order_mods(nodes, n, RQ_VERSION, order);
	for (i = 0; i < n; i++) {
		mods[i].node.skip = nodes[i].skip;
		snprintf(mods[i].node.why_id, sizeof mods[i].node.why_id, "%s", nodes[i].why_id);
	}
	log_skips(mods, n);
	note_skips(mods, n);
	/* Every mod first, so require and rq.mod know the ids of mods that load later. */
	for (i = 0; i < norder; i++) {
		struct rq_mod_disk *m = &mods[order[i]];
		envs[i] = rq_sandbox_add_mod(L, m->dir, &m->node);
	}
	*ordered = SDL_GetPerformanceCounter();
	/* rq and the standard tables are shared: log what each init.lua changed in them. */
	rq_sandbox_watch(L, -1);
	for (i = 0; i < norder; i++) {
		struct rq_mod_disk *m = &mods[order[i]];
		rq_log("Loading %s priority %d", m->node.id, m->node.priority);
		if (load_one_lua(L, m->init, m->node.id, m->dir, envs[i], m->found))
			loaded++;
		rq_sandbox_watch(L, envs[i]);
	}
	free(nodes);
	free(mods);
	return loaded;
}

static int dir_exists(const char *p)
{
	DWORD a = rq_file_attrs(p);
	return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static int file_exists(const char *p)
{
	DWORD a = rq_file_attrs(p);
	return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static void resolve_dirs(void)
{
	char exe[RQ_PATH_MAX];
	char parent[RQ_PATH_MAX];
	char *slash;
	char ainpath[RQ_PATH_MAX], inipath[RQ_PATH_MAX], mods1[RQ_PATH_MAX], mods2[RQ_PATH_MAX];
	wchar_t wexe[RQ_PATH_MAX];
	DWORD got = GetModuleFileNameW(NULL, wexe, RQ_PATH_MAX);

	/* In UTF-8, as every path of the loader: the code page cannot name every folder. */
	if (!got || got >= RQ_PATH_MAX || !rq_utf8_name(wexe, exe, (int)sizeof exe))
		snprintf(exe, sizeof exe, ".\\xsystem4.exe");
	slash = strrchr(exe, '\\');
	if (slash)
		*slash = 0;
	snprintf(g_rq_exe_dir, sizeof g_rq_exe_dir, "%s", exe);

	snprintf(parent, sizeof parent, "%s", exe);
	slash = strrchr(parent, '\\');
	if (slash)
		*slash = 0;
	else
		snprintf(parent, sizeof parent, "%s", exe);

	snprintf(mods1, sizeof mods1, "%s\\mods", exe);
	snprintf(mods2, sizeof mods2, "%s\\mods", parent);
	snprintf(ainpath, sizeof ainpath, "%s\\RanceQuest.ain", parent);
	snprintf(inipath, sizeof inipath, "%s\\AliceStart.ini", parent);

	if (file_exists(ainpath) || file_exists(inipath) || dir_exists(mods2)) {
		snprintf(g_rq_game_dir, sizeof g_rq_game_dir, "%s", parent);
		snprintf(g_rq_mods_dir, sizeof g_rq_mods_dir, "%s", mods2);
	} else {
		snprintf(g_rq_game_dir, sizeof g_rq_game_dir, "%s", exe);
		snprintf(g_rq_mods_dir, sizeof g_rq_mods_dir, "%s", mods1);
	}
	snprintf(g_rq_logs_dir, sizeof g_rq_logs_dir, "%s", g_rq_mods_dir);
	slash = strrchr(g_rq_logs_dir, '\\');
	if (slash)
		snprintf(slash + 1, sizeof g_rq_logs_dir - (size_t)(slash + 1 - g_rq_logs_dir), "logs");
}

/* Logs used to sit in mods\. Make logs\ and bring over what an older loader left there. */
static void prepare_logs_dir(void)
{
	static const char *const k_old[] = { "rqmod*.log", "rqmod-crash-*.dmp", "rqmod-running.flag" };
	WIN32_FIND_DATAW fd;
	wchar_t wide[RQ_PATH_MAX];
	char pattern[RQ_PATH_MAX], name[RQ_PATH_MAX], from[RQ_PATH_MAX], to[RQ_PATH_MAX];
	size_t i;
	HANDLE h;

	if (rq_wpath(g_rq_logs_dir, wide, RQ_PATH_MAX))
		CreateDirectoryW(wide, NULL);
	for (i = 0; i < sizeof k_old / sizeof k_old[0]; i++) {
		snprintf(pattern, sizeof pattern, "%s\\%s", g_rq_mods_dir, k_old[i]);
		if (!rq_wpath(pattern, wide, RQ_PATH_MAX))
			continue;
		h = FindFirstFileW(wide, &fd);
		if (h == INVALID_HANDLE_VALUE)
			continue;
		do {
			if (!rq_utf8_name(fd.cFileName, name, (int)sizeof name))
				continue;
			snprintf(from, sizeof from, "%s\\%s", g_rq_mods_dir, name);
			snprintf(to, sizeof to, "%s\\%s", g_rq_logs_dir, name);
			rq_move_file(from, to, MOVEFILE_REPLACE_EXISTING);
		} while (FindNextFileW(h, &fd));
		FindClose(h);
	}
}
#else
static int load_mods(lua_State *L, uint64_t *ordered) { (void)L; (void)ordered; return 0; }
static int dir_exists(const char *p) { (void)p; return 0; }
static void resolve_dirs(void)
{
	g_rq_exe_dir[0] = '.';
	g_rq_exe_dir[1] = 0;
	snprintf(g_rq_game_dir, sizeof g_rq_game_dir, ".");
	snprintf(g_rq_mods_dir, sizeof g_rq_mods_dir, "./mods");
	snprintf(g_rq_logs_dir, sizeof g_rq_logs_dir, "./logs");
}
static void prepare_logs_dir(void) { }
#endif

static int json_bool_obj(cJSON *o, const char *key, int deflt)
{
	cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
	if (!v)
		return deflt;
	if (cJSON_IsBool(v))
		return cJSON_IsTrue(v);
	if (cJSON_IsNumber(v))
		return v->valuedouble != 0;
	return deflt;
}

static const char DEFAULT_JSON[] =
	"{\n"
	"  \"terminal\": true,\n"
	"  \"verbose\": false,\n"
	"  \"discordApplicationId\": \"1565476265475964938\",\n"
	"  \"disableDiscordRichPresence\": false,\n"
	"  \"profile\": {\n"
	"    \"csv\": false,\n"
	"    \"leftover_ain\": false,\n"
	"    \"hll\": false,\n"
	"    \"text_cache\": false,\n"
	"    \"update_split\": false,\n"
	"    \"vm_ops\": false,\n"
	"    \"ain_fn\": false\n"
	"  }\n"
	"}\n";

static void apply_profile_json(cJSON *root)
{
	struct rq_prof_runtime rt = {0};
	cJSON *p = cJSON_GetObjectItemCaseSensitive(root, "profile");
	if (p && (cJSON_IsBool(p) || cJSON_IsNumber(p))) {
		int on = cJSON_IsTrue(p) || (cJSON_IsNumber(p) && p->valuedouble != 0);
		rt.csv = rt.leftover_ain = rt.hll = rt.text_cache = rt.update_split = rt.vm_ops = rt.ain_fn = on;
	} else if (p && cJSON_IsObject(p)) {
		rt.csv = json_bool_obj(p, "csv", 0);
		rt.leftover_ain = json_bool_obj(p, "leftover_ain", 0);
		rt.hll = json_bool_obj(p, "hll", 0);
		rt.text_cache = json_bool_obj(p, "text_cache", 0);
		rt.update_split = json_bool_obj(p, "update_split", 0);
		rt.vm_ops = json_bool_obj(p, "vm_ops", 0);
		rt.ain_fn = json_bool_obj(p, "ain_fn", 0);
	}
	rq_prof_set_runtime(&rt);
}

static void load_config(void)
{
	char path[RQ_PATH_MAX];
	FILE *fp;
	long n;
	char *buf;
	cJSON *root;

	g_rq_verbose = 0;
	g_rq_terminal = 1;
	snprintf(path, sizeof path, "%s\\config.json", g_rq_exe_dir);
	fp = rq_fopen(path, "rb");
	if (!fp) {
		fp = rq_fopen(path, "wb");
		if (fp) {
			fwrite(DEFAULT_JSON, 1, sizeof DEFAULT_JSON - 1, fp);
			fclose(fp);
		}
		{
			struct rq_prof_runtime z = {0};
			rq_prof_set_runtime(&z);
		}
		return;
	}
	fseek(fp, 0, SEEK_END);
	n = ftell(fp);
	fseek(fp, 0, SEEK_SET);
	if (n < 0 || n > 1 << 20) {
		fclose(fp);
		return;
	}
	buf = xmalloc((size_t)n + 1);
	n = (long)fread(buf, 1, (size_t)n, fp);
	fclose(fp);
	buf[n] = 0;
	root = cJSON_Parse(buf);
	free(buf);
	if (!root)
		return;
	g_rq_verbose = json_bool_obj(root, "verbose", 0);
	g_rq_terminal = json_bool_obj(root, "terminal", 1);
	apply_profile_json(root);
	cJSON_Delete(root);
}

void rq_mods_early_init(void)
{
	static int once;
	char logpath[RQ_PATH_MAX];
	if (once)
		return;
	once = 1;
	/* After a save-profile switch the old process may still own rqmod.log and the pipe. */
	rq_saves_wait_parent();
	resolve_dirs();
	load_config();
	rq_open_terminal();
	if (!g_rq_log && dir_exists(g_rq_mods_dir)) {
		prepare_logs_dir();
		snprintf(logpath, sizeof logpath, "%s\\rqmod.log", g_rq_logs_dir);
		rq_crash_rotate_logs(g_rq_logs_dir);
		g_rq_log = rq_fopen(logpath, "w");
		rq_crash_install();
	}
	if (g_rq_terminal)
		rq_print_banner();
	rq_log("Config: terminal %s, verbose %s, profiling off unless a profile flag is on",
	       g_rq_terminal ? "on (this console)" : "off",
	       g_rq_verbose ? "on" : "off");
}

bool rq_mods_swallow_msgbox(const char *title, const char *msg)
{
	const char *p;
	if (!g_rq_skip_sdl)
		return false;
	p = msg && msg[0] ? msg : title;
	if (!p)
		return false;
	if (strstr(p, "getserverversion")
	    || strstr(p, "TADA")
	    || strstr(p, "HTTPDownloader")
	    || strstr(p, "Unimplemented HLL")
	    || strstr(p, "データ送信")) {
		rq_log("skip-network-popup: swallowed SDL msgbox: %.160s", p);
		return true;
	}
	return false;
}

static int utf_has(const char *s, const char *n)
{
	return s && n && *n && strstr(s, n) != NULL;
}

static const char *classify(const char *u)
{
	if (!u || !*u)
		return NULL;
	if (utf_has(u, "セーブ") || utf_has(u, "Save") || utf_has(u, "SAVE")
	    || utf_has(u, "保存") || utf_has(u, "ロード")
	    || utf_has(u, "LoadData") || utf_has(u, "SaveData"))
		return "save";
	if (utf_has(u, "ダンジョン") || utf_has(u, "Dungeon")
	    || utf_has(u, "突入") || utf_has(u, "脱出") || utf_has(u, "逃走")
	    || utf_has(u, "Escape") || utf_has(u, "パーティ") || utf_has(u, "Party")
	    || utf_has(u, "加入") || utf_has(u, "マップ_サスペンド")
	    || utf_has(u, "マップ_レジューム") || utf_has(u, "３Ｄマップ_初期")
	    || utf_has(u, "３Ｄマップ_終了"))
		return "dungeon";
	if (utf_has(u, "クエスト")
	    && (utf_has(u, "開始") || utf_has(u, "Start") || utf_has(u, "Enter")
		|| utf_has(u, "Load") || utf_has(u, "クリア")))
		return "dungeon";
	if (utf_has(u, "戦闘") || utf_has(u, "Battle") || utf_has(u, "攻撃")
	    || utf_has(u, "ダメージ") || utf_has(u, "Damage") || utf_has(u, "Attack")
	    || utf_has(u, "スキル") || utf_has(u, "Skill"))
		return "combat";
	if (utf_has(u, "購入") || utf_has(u, "買う") || utf_has(u, "Buy")
	    || utf_has(u, "Shop") || utf_has(u, "ショップ"))
		return "shop";
	if (utf_has(u, "会話") || utf_has(u, "Dialog") || utf_has(u, "Talk")
	    || utf_has(u, "メッセージ開"))
		return "dialog";
	if (utf_has(u, "解像度") || utf_has(u, "Resolution") || utf_has(u, "Config")
	    || utf_has(u, "コンフィグ") || utf_has(u, "音量") || utf_has(u, "Volume")
	    || utf_has(u, "オート") || utf_has(u, "Checkbox") || utf_has(u, "チェック"))
		return "settings";
	return NULL;
}

void rq_mods_on_vm_call(int fno, int struct_page)
{
	static unsigned last_tick;
	static int last_fno = -1;
	static unsigned spam;
	struct ain_function *fn;
	char *utf = NULL;
	const char *cat;
	char line[768];
	int used, nargs, i;
	unsigned now;

	rq_crash_note_call(fno, struct_page);
	if (!g_rq_verbose || !g_ain)
		return;
	if (fno < 0 || fno >= g_ain->nr_functions)
		return;
	fn = &g_ain->functions[fno];
	if (!fn->name)
		return;
	utf = rq_sjis2utf(fn->name, 0);
	cat = classify(utf);
	if (!cat) {
		free(utf);
		return;
	}
#ifdef _WIN32
	now = GetTickCount();
#else
	now = 0;
#endif
	if (fno == last_fno && now - last_tick < 40) {
		spam++;
		free(utf);
		return;
	}
	if (now == last_tick && spam > 30) {
		free(utf);
		return;
	}
	if (now != last_tick)
		spam = 0;
	last_tick = now;
	last_fno = fno;

	nargs = fn->nr_args;
	if (nargs < 0)
		nargs = 0;
	if (nargs > 8)
		nargs = 8;
	if (stack_ptr < nargs)
		nargs = stack_ptr;

	used = snprintf(line, sizeof line, "verbose %s %s", cat, utf ? utf : "?");
	for (i = 0; i < nargs && used > 0 && used < (int)sizeof line - 48; i++) {
		int tcode = AIN_INT;
		const char *vname = "arg";
		char nbuf[72];
		union vm_value val = stack[stack_ptr - nargs + i];
		if (fn->vars && i < fn->nr_vars) {
			char *un;
			tcode = fn->vars[i].type.data;
			if (fn->vars[i].name) {
				un = rq_sjis2utf(fn->vars[i].name, 0);
				snprintf(nbuf, sizeof nbuf, "%s", un && *un ? un : "arg");
				free(un);
				vname = nbuf;
			}
		} else {
			snprintf(nbuf, sizeof nbuf, "arg%d", i);
			vname = nbuf;
		}
		if (tcode == AIN_FLOAT) {
			used += snprintf(line + used, sizeof line - used, " %s=%g", vname, val.f);
		} else if (tcode == AIN_STRING && val.i > 0) {
			/* heap string slot — skip detailed decode if not a pointer page */
			used += snprintf(line + used, sizeof line - used, " %s=%d", vname, val.i);
		} else {
			used += snprintf(line + used, sizeof line - used, " %s=%d", vname, val.i);
		}
	}
	if (struct_page >= 0 && used < (int)sizeof line - 24)
		snprintf(line + used, sizeof line - used, " this=%d", struct_page);
	rq_log("%s", line);
	free(utf);
}

void rq_mods_init(struct ain *ain)
{
	char logpath[RQ_PATH_MAX];
	uint64_t began, ordered;
	double ms;
	int n;

	rq_mods_early_init();
	rq_log("Loader version %s", RQ_VERSION);
	rq_debug_init();
	g_ain = ain;
	/* Title detection is engine-level: the version banner needs it with or without mods. */
	rq_saves_install(ain);

	if (!g_rq_log && dir_exists(g_rq_mods_dir)) {
		prepare_logs_dir();
		snprintf(logpath, sizeof logpath, "%s\\rqmod.log", g_rq_logs_dir);
		rq_crash_rotate_logs(g_rq_logs_dir);
		g_rq_log = rq_fopen(logpath, "w");
		rq_crash_install();
	} else if (!dir_exists(g_rq_mods_dir)) {
		rq_log("No mods folder at %s — running vanilla AIN", g_rq_mods_dir);
	}

	rq_log("Game folder: %s", g_rq_game_dir);
	rq_log("Mods folder: %s", g_rq_mods_dir);
	rq_log("Logs folder: %s", g_rq_logs_dir);
	rq_log("AIN loaded (%d functions, version %d)",
	       ain ? ain->nr_functions : 0, ain ? ain->version : 0);
	if (g_rq_verbose)
		rq_log("Verbose event log is on (settings / save / dungeon / shop / combat)");
	rq_log("Profile: csv=%d leftover=%d hll=%d text_cache=%d update_split=%d vm_ops=%d ain_fn=%d",
	       g_rq_prof.csv, g_rq_prof.leftover_ain, g_rq_prof.hll, g_rq_prof.text_cache,
	       g_rq_prof.update_split, g_rq_prof.vm_ops, g_rq_prof.ain_fn);

	/* Whether the party is on a quest's map (rq.dungeon.active, exploring, rq.camera, the map's
	 * buttons, Discord). Only rq.loot.install placed it before 2.91.4. */
	rq_hud_install(ain);
	rq_discord_init(ain);
	rq_config_init(ain);
	g_L = luaL_newstate();
	if (!g_L) {
		rq_log("luaL_newstate failed");
		rq_mods_agent_start();
		return;
	}
	luaL_openlibs(g_L);
	rq_sandbox_install(g_L);
	rq_unwind_install(g_L);
	open_rq(g_L);
	api_dump_build(g_L);
	began = ordered = SDL_GetPerformanceCounter();
	n = load_mods(g_L, &ordered);
	ms = 1000.0 / (double)SDL_GetPerformanceFrequency();
	rq_log("Loaded %d Lua mod(s) in %.1f ms (%.1f ms to read and order them). Ready.", n,
	       (double)(SDL_GetPerformanceCounter() - began) * ms, (double)(ordered - began) * ms);
	rq_lang_start(); /* 2.90.0: the language picked, applied before the game's code runs */
	rq_missing_skills_start(g_L); /* 2.92.0: in the language picked */
	rq_updates_start(); /* 2.85.0: after the mods, which it compares with RQ Manager's file */
	/* Vanilla buffs must all show with or without a mod asking for it. */
	if (rq_battle_marks_install(ain) && !g_installed[AI_MARKS]) {
		g_installed[AI_MARKS] = 1;
		rq_log("battle.install_flame: placed by the engine after the mods loaded");
	}
	/* Pipe comes up after the mod list is finished, so `mods` is complete. */
	rq_mods_agent_start();
}

#endif /* RQ_MODLOADER */
