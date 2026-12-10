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

/* The game's shown texts (loader 2.79.0): rq.game.texts and rq.game.replace_text.
 *
 * A text the game shows is a message line (_MSG: the scenes' text, always shown) or a string of its
 * code. A string is also how the code names a file, a picture, a flag or a function, and the code
 * compares strings, so a string is changed only where the walk below sees the code show it and
 * nowhere sees it used as a name.
 *
 * One walk over the code, made at the first call, keeps the stack of values each instruction takes
 * and gives (libsys4's table, with the VM's counts where the two differ; a call takes its
 * function's parameters) and follows each string from the place the code pushes it (S_PUSH, and a
 * string assigned or compared by a fused instruction) through the variables it is put in (a
 * function's locals and parameters, the globals, a struct's members by its type, an array as one
 * variable, a ref string and what it names), the functions' answers, the strings joined from it
 * (+, %, a part of it), arrays copied and the values two branches leave (a ? b : c). Two strings
 * compared or searched in each other share one verdict, so a text and what it is compared with
 * change together or stay together. Where a string ends:
 *   - shown: the message function's text (message(), which S() calls), the libraries' text calls
 *     (a text sprite, its width, a letter sprite, the GUI parts' texts, the backlog) and the
 *     message boxes;
 *   - a name: a switch on it (its cases are the game's), any other library call that takes a
 *     string (a picture, a file, a sound, a model, a key), any other system call, a function or
 *     method named by a string;
 *   - neither: the logs, a string written into a file, and what the walk cannot follow (a value
 *     worked out, a delegate's call): never a proof either way.
 * A string is shown when one of its places reaches a shown end and none reaches a name; a
 * function shared by texts and names (one walk for every caller) protects them all. Each place
 * is changed alone: the code's operand is pointed at a new string, so the same string elsewhere,
 * as a name, stays the game's.
 *
 * Costs: nothing until the first call; then the walk once (22 to 61 ms on Rance Quest's code,
 * 80,114 places, in the log line), its graph freed after it but each place's verdict (1.3 MB);
 * each call a search over the messages and the places. */

#ifdef RQ_MODLOADER

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include <SDL.h>

#include "lua.h"
#include "lauxlib.h"

#include "system4.h"
#include "system4/ain.h"
#include "system4/instructions.h"
#include "system4/string.h"
#include "system4/utfsjis.h"

#include "modloader.h"
#include "rq_texts_walk.h"
#include "modloader_priv.h"
#include "vm.h"
#include "vm/heap.h"
#include "vm/page.h"

/* ---- the verdicts kept after the walk (rq_texts_walk.c) ---- */

static struct rq_text_site *g_sites;
static int g_nsites;
static int32_t *g_msg_fn;      /* each message line's function (the first that shows it) */
static struct string **g_msg_orig; /* each message line as the game had it, held (2.90.0) */
static uint8_t *g_msg_lang;    /* the line now is a language pack's (2.90.0) */
static uint8_t *g_var_flags;   /* per global, then per struct member: RQ_VAR_TEXT, RQ_VAR_NAME (2.90.0) */
static int32_t *g_var_member;  /* per struct: its first member's place in g_var_flags */
static bool g_walked;
static int g_walk_ms;

static void walk_once(void)
{
	if (g_walked || !ain)
		return;
	g_walked = true;
	uint32_t t0 = SDL_GetTicks();
	/* The lines as the game has them, before any mod's replace: a language pack's keys. */
	g_msg_orig = xcalloc((size_t)(ain->nr_messages > 0 ? ain->nr_messages : 1), sizeof *g_msg_orig);
	g_msg_lang = xcalloc((size_t)(ain->nr_messages > 0 ? ain->nr_messages : 1), 1);
	for (int i = 0; i < ain->nr_messages; i++)
		g_msg_orig[i] = ain->messages[i] ? string_ref(ain->messages[i]) : NULL;
	struct rq_texts_walk w;
	rq_texts_walk_code(ain, &w);
	g_sites = w.sites;
	g_nsites = w.nsites;
	g_msg_fn = w.msg_fn;
	g_var_flags = w.var_flags;
	g_var_member = w.var_member;
	if (!g_msg_fn) {
		g_msg_fn = xmalloc((size_t)(ain->nr_messages > 0 ? ain->nr_messages : 1) * sizeof *g_msg_fn);
		for (int i = 0; i < ain->nr_messages; i++)
			g_msg_fn[i] = -1;
	}
	g_walk_ms = (int)(SDL_GetTicks() - t0);
	rq_log("rq.game: the game's texts read in %d ms: %d message lines, %d strings in the code "
	       "(%d shown, %d names, %d neither; %d values, %d flows, %d uneven landings)", g_walk_ms,
	       ain->nr_messages, g_nsites, w.shown, w.names, g_nsites - w.shown - w.names, w.values,
	       w.flows, w.uneven);
}

/* ---- finding and replacing, in Shift JIS ---- */

static bool sjis_lead(unsigned char c)
{
	return (c >= 0x81 && c <= 0x9f) || (c >= 0xe0 && c <= 0xfc);
}

/* The first place of needle in hay at or after from, at a character's start; -1 when none. */
static int sjis_find(const char *hay, int len, const char *needle, int nlen, int from)
{
	for (int i = from; i + nlen <= len; ) {
		if (!memcmp(hay + i, needle, (size_t)nlen))
			return i;
		i += sjis_lead((unsigned char)hay[i]) && i + 1 < len ? 2 : 1;
	}
	return -1;
}

static struct string *replaced(const struct string *s, const char *from, int flen, const char *to, int tlen)
{
	int len = s->size, at = sjis_find(s->text, len, from, flen, 0);
	if (at < 0)
		return NULL;
	size_t cap = (size_t)len + 16, used = 0;
	char *out = xmalloc(cap);
	int i = 0;
	while (at >= 0) {
		size_t need = used + (size_t)(at - i) + (size_t)tlen + 1;
		if (need > cap) {
			cap = need * 2;
			out = xrealloc(out, cap);
		}
		memcpy(out + used, s->text + i, (size_t)(at - i));
		used += (size_t)(at - i);
		memcpy(out + used, to, (size_t)tlen);
		used += (size_t)tlen;
		i = at + flen;
		at = sjis_find(s->text, len, from, flen, i);
	}
	size_t need = used + (size_t)(len - i) + 1;
	if (need > cap)
		out = xrealloc(out, need);
	memcpy(out + used, s->text + i, (size_t)(len - i));
	used += (size_t)(len - i);
	struct string *r = make_string(out, used);
	free(out);
	return r;
}

#define CANNOT "holds a character the game's text cannot (Shift JIS and RQ MOD's added letters)"

/* A text from Lua (checked a string by the caller) in the game's characters, or NULL when it
 * holds one they cannot. */
static char *to_sjis(lua_State *L, int idx, int *len)
{
	size_t n;
	const char *utf = lua_tolstring(L, idx, &n);
	char *sjis = rq_utf2sjis(utf, n);
	char *back = sjis ? rq_sjis2utf(sjis, strlen(sjis)) : NULL;
	bool same = back && strlen(back) == n && !memcmp(back, utf, n);
	free(back);
	if (!same) {
		free(sjis);
		return NULL;
	}
	*len = (int)strlen(sjis);
	return sjis;
}

static const char *fn_name(int fn)
{
	return fn >= 0 && fn < ain->nr_functions ? ain->functions[fn].name : "";
}

static void push_utf(lua_State *L, const char *sjis, int len)
{
	char *utf = rq_sjis2utf(sjis, (size_t)len);
	lua_pushstring(L, utf ? utf : "");
	free(utf);
}

/* priv.texts_find(text) -> rows { kind, text, where, shown, why }, the walk's ms */
static int l_texts_find(lua_State *L)
{
	if (!ain)
		return luaL_error(L, "rq.game.texts: the game's code is not loaded");
	luaL_checkstring(L, 1);
	int flen;
	char *from = to_sjis(L, 1, &flen);
	if (!from)
		return luaL_error(L, "rq.game: the text to find " CANNOT);
	walk_once();
	lua_newtable(L);
	int row = 0;
	for (int i = 0; i < ain->nr_messages; i++) {
		struct string *s = ain->messages[i];
		if (!s || sjis_find(s->text, s->size, from, flen, 0) < 0)
			continue;
		lua_createtable(L, 0, 5);
		lua_pushstring(L, "line");
		lua_setfield(L, -2, "kind");
		push_utf(L, s->text, s->size);
		lua_setfield(L, -2, "text");
		push_utf(L, fn_name(g_msg_fn[i]), (int)strlen(fn_name(g_msg_fn[i])));
		lua_setfield(L, -2, "where");
		lua_pushboolean(L, 1);
		lua_setfield(L, -2, "shown");
		lua_rawseti(L, -2, ++row);
	}
	for (int i = 0; i < g_nsites; i++) {
		struct rq_text_site *st = &g_sites[i];
		struct string *s = ain->strings[st->str];
		if (!s || sjis_find(s->text, s->size, from, flen, 0) < 0)
			continue;
		lua_createtable(L, 0, 5);
		lua_pushstring(L, "text");
		lua_setfield(L, -2, "kind");
		push_utf(L, s->text, s->size);
		lua_setfield(L, -2, "text");
		push_utf(L, fn_name(st->fn), (int)strlen(fn_name(st->fn)));
		lua_setfield(L, -2, "where");
		lua_pushboolean(L, st->why == RQ_WHY_SHOWN);
		lua_setfield(L, -2, "shown");
		if (st->why != RQ_WHY_SHOWN) {
			if (st->why == RQ_WHY_LIBRARY && st->lib >= 0 && st->lfn >= 0) {
				char buf[256];
				snprintf(buf, sizeof buf, "%s (%s.%s)", rq_why_text[st->why], ain->libraries[st->lib].name,
				         ain->libraries[st->lib].functions[st->lfn].name);
				lua_pushstring(L, buf);
			} else {
				lua_pushstring(L, rq_why_text[st->why]);
			}
			lua_setfield(L, -2, "why");
		}
		lua_rawseti(L, -2, ++row);
	}
	free(from);
	lua_pushinteger(L, g_walk_ms);
	return 2;
}

/* The index of a string, added to the code's strings when new. */
static int32_t add_string(struct string *s)
{
	int n = ain->nr_strings;
	ain->strings = xrealloc(ain->strings, (size_t)(n + 1) * sizeof *ain->strings);
	ain->strings[n] = s;
	ain->nr_strings = n + 1;
	return n;
}

static void write32(uint8_t *p, int32_t v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
	p[2] = (uint8_t)(v >> 16);
	p[3] = (uint8_t)(v >> 24);
}

/* priv.texts_replace(from, to) -> lines, texts, ms */
static int l_texts_replace(lua_State *L)
{
	if (!ain)
		return luaL_error(L, "rq.game.replace_text: the game's code is not loaded");
	luaL_checkstring(L, 1);
	luaL_checkstring(L, 2);
	int flen, tlen;
	char *from = to_sjis(L, 1, &flen);
	if (!from)
		return luaL_error(L, "rq.game: the text to replace " CANNOT);
	char *to = to_sjis(L, 2, &tlen);
	if (!to) {
		free(from);
		return luaL_error(L, "rq.game: the new text " CANNOT);
	}
	walk_once();
	uint32_t t0 = SDL_GetTicks();
	int lines = 0, texts = 0;
	for (int i = 0; i < ain->nr_messages; i++) {
		struct string *s = ain->messages[i];
		if (!s)
			continue;
		struct string *r = replaced(s, from, flen, to, tlen);
		if (!r)
			continue;
		free_string(s);
		ain->messages[i] = r;
		g_msg_lang[i] = 0;
		lines++;
	}
	/* one new string for each old one, shared by its shown places */
	int32_t *made = NULL;
	int nmade = 0;
	for (int i = 0; i < g_nsites; i++) {
		struct rq_text_site *st = &g_sites[i];
		if (st->why != RQ_WHY_SHOWN)
			continue;
		struct string *s = ain->strings[st->str];
		if (!s || sjis_find(s->text, s->size, from, flen, 0) < 0)
			continue;
		int32_t idx = -1;
		for (int k = 0; k < nmade; k++)
			if (made[2 * k] == st->str) {
				idx = made[2 * k + 1];
				break;
			}
		if (idx < 0) {
			struct string *r = replaced(s, from, flen, to, tlen);
			if (!r)
				continue;
			idx = add_string(r);
			made = xrealloc(made, (size_t)(nmade + 1) * 2 * sizeof *made);
			made[2 * nmade] = st->str;
			made[2 * nmade + 1] = idx;
			nmade++;
		}
		write32(ain->code + st->addr + 2 + 4 * st->argi, idx);
		st->str = idx;
		st->lang = 0;
		texts++;
	}
	free(made);
	free(from);
	free(to);
	lua_pushinteger(L, lines);
	lua_pushinteger(L, texts);
	lua_pushinteger(L, (lua_Integer)(SDL_GetTicks() - t0));
	return 3;
}

/* ---- for language packs (2.90.0, modloader_lang.c) ----
 * A line or a place is the game's (0), a pack's (1) or a mod's (2: rq.game.replace_text changed it,
 * and a pack leaves it alone); a place the walk does not see shown is -1. A pack's text is set as
 * the line itself, or as a new string of the code the place's operand is pointed at; NULL and -1
 * put the game's own back. */

void rq_texts_walk(void)
{
	walk_once();
}

int rq_texts_walk_ms(void)
{
	return g_walk_ms;
}

int rq_texts_line_fn(int i)
{
	return g_msg_fn && i >= 0 && i < ain->nr_messages ? g_msg_fn[i] : -1;
}

const struct string *rq_texts_line_orig(int i)
{
	return g_msg_orig && i >= 0 && i < ain->nr_messages ? g_msg_orig[i] : NULL;
}

int rq_texts_line_state(int i)
{
	if (g_msg_lang[i])
		return 1;
	return ain->messages[i] == g_msg_orig[i] ? 0 : 2;
}

void rq_texts_line_set(int i, struct string *s)
{
	struct string *old = ain->messages[i], *now = s ? s : g_msg_orig[i];
	g_msg_lang[i] = s != NULL;
	if (old == now || !now)
		return;
	ain->messages[i] = string_ref(now);
	if (old)
		free_string(old);
}

int rq_texts_places(void)
{
	return g_nsites;
}

int32_t rq_texts_place_orig(int i)
{
	return g_sites[i].orig;
}

int rq_texts_place_state(int i)
{
	const struct rq_text_site *st = &g_sites[i];
	if (st->why != RQ_WHY_SHOWN)
		return -1;
	if (st->lang)
		return 1;
	return st->str == st->orig ? 0 : 2;
}

void rq_texts_place_set(int i, int32_t str)
{
	struct rq_text_site *st = &g_sites[i];
	int32_t now = str < 0 ? st->orig : str;
	st->lang = str >= 0;
	if (st->str == now)
		return;
	write32(ain->code + st->addr + 2 + 4 * st->argi, now);
	st->str = now;
}

/* A string added to the code's strings (it keeps the reference given), its index. */
int32_t rq_texts_add_string(struct string *s)
{
	return add_string(s);
}

/* ---- the strings the game holds ----
 * Every string a global, an array of them or a struct's member holds where the walk sees the
 * variable reach a shown end, given to map: what it answers (or NULL to keep the string) is put in
 * its place. A variable that also reaches a name is taken too: the map changes only a string the
 * code's own translated places would put there, as the game's registrations at each load do. Structs and arrays are followed by their types; a ref, a delegate
 * and an interface are not. */

struct remap {
	rq_texts_map_fn map;
	void *ctx;
	int seen, changed;
};

static void remap_value(struct remap *r, enum ain_data_type t, int slot, bool shown, int depth);

/* An array the variable owns: the older games' typed arrays (array@string, array@sＱ) and the
 * newer ones' AIN_ARRAY; a ref to an array is not followed. */
static bool owned_array(enum ain_data_type t)
{
	switch (t) {
	case AIN_ARRAY_TYPE:
	case AIN_ARRAY:
		return true;
	default:
		return false;
	}
}

static void remap_string(struct remap *r, int slot)
{
	if (!string_index_valid(slot))
		return;
	struct string *s = heap[slot].s;
	if (!s || !s->size)
		return;
	r->seen++;
	struct string *to = r->map(s, r->ctx);
	if (!to || to == s)
		return;
	heap_string_assign(slot, to);
	r->changed++;
}

static void remap_array(struct remap *r, int slot, bool shown, int depth)
{
	if (!page_index_valid(slot))
		return;
	struct page *page = heap[slot].page;
	if (!page || page->type != ARRAY_PAGE || page->nr_vars <= 0)
		return;
	enum ain_data_type et = variable_type(page, 0, NULL, NULL);
	if (!(et == AIN_STRING && shown) && et != AIN_STRUCT && !owned_array(et))
		return;
	for (int i = 0; i < page->nr_vars; i++)
		remap_value(r, et, page->values[i].i, shown, depth + 1);
}

static void remap_struct(struct remap *r, int slot, int depth)
{
	if (!page_index_valid(slot))
		return;
	struct page *page = heap[slot].page;
	if (!page || page->type != STRUCT_PAGE || page->index < 0 || page->index >= ain->nr_structures)
		return;
	int base = g_var_member[page->index];
	for (int k = 0; k < page->nr_vars && k < ain->structures[page->index].nr_members; k++) {
		enum ain_data_type t = variable_type(page, k, NULL, NULL);
		remap_value(r, t, page->values[k].i, (g_var_flags[base + k] & RQ_VAR_TEXT) != 0, depth + 1);
	}
}

static void remap_value(struct remap *r, enum ain_data_type t, int slot, bool shown, int depth)
{
	if (depth > 16)
		return;
	if (t == AIN_STRING) {
		if (shown)
			remap_string(r, slot);
	} else if (t == AIN_STRUCT) {
		remap_struct(r, slot, depth);
	} else if (owned_array(t)) {
		remap_array(r, slot, shown, depth);
	}
}

int rq_texts_remap(rq_texts_map_fn map, void *ctx, int *seen)
{
	struct remap r = { map, ctx, 0, 0 };
	walk_once();
	if (seen)
		*seen = 0;
	if (!heap || !heap_size || !page_index_valid(0))
		return 0;
	struct page *globals = heap[0].page;
	if (!globals || globals->type != GLOBAL_PAGE)
		return 0;
	for (int k = 0; k < globals->nr_vars && k < ain->nr_globals; k++) {
		enum ain_data_type t = ain->globals[k].type.data;
		remap_value(&r, t, globals->values[k].i, (g_var_flags[k] & RQ_VAR_TEXT) != 0, 0);
	}
	if (seen)
		*seen = r.seen;
	return r.changed;
}

void rq_texts_private(lua_State *L, int priv)
{
	lua_pushcfunction(L, l_texts_find);
	lua_setfield(L, priv, "texts_find");
	lua_pushcfunction(L, l_texts_replace);
	lua_setfield(L, priv, "texts_replace");
}

#endif /* RQ_MODLOADER */
