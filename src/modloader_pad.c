/* Copyright (C) 2026 Rance Quest modding fork
 *
 * rq.pad (2.84.0): the gamepad as the game sees it (pad.c), and the agent's pad that stands in
 * for a real one, from Lua and from the pipe (rqmod-ctl pad).
 */

#ifdef RQ_MODLOADER

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>
#include "lua.h"
#include "lauxlib.h"

#include "system4.h"
#include "input.h"
#include "modloader.h"

static int button_at(lua_State *L, int idx)
{
	const char *name = luaL_checkstring(L, idx);
	int b = pad_button_from_name(name);
	if (b < 0)
		return luaL_error(L, "rq.pad: no button named '%s' (a, b, x, y, lb, rb, back, start, l3, r3, "
				  "up, down, left, right, lt, rt)", name);
	return b;
}

/* "left" 0, "right" 1. */
static int side_at(lua_State *L, int idx, const char *what)
{
	const char *s = luaL_checkstring(L, idx);
	if (!strcmp(s, "left"))
		return 0;
	if (!strcmp(s, "right"))
		return 1;
	return luaL_error(L, "rq.pad: %s is \"left\" or \"right\", not '%s'", what, s);
}

static int l_info(lua_State *L)
{
	struct pad_info i;
	pad_get_info(&i);
	lua_createtable(L, 0, 7);
	lua_pushboolean(L, i.on);
	lua_setfield(L, -2, "on");
	lua_pushboolean(L, i.connected);
	lua_setfield(L, -2, "connected");
	if (i.name) {
		lua_pushstring(L, i.name);
		lua_setfield(L, -2, "name");
	}
	if (i.kind) {
		lua_pushstring(L, i.kind);
		lua_setfield(L, -2, "kind");
	}
	if (i.last) {
		lua_pushstring(L, i.last);
		lua_setfield(L, -2, "last");
	}
	lua_pushboolean(L, i.agent);
	lua_setfield(L, -2, "agent");
	lua_pushboolean(L, i.cursor);
	lua_setfield(L, -2, "cursor");
	return 1;
}

static int l_down(lua_State *L)
{
	lua_pushboolean(L, pad_down(button_at(L, 1)));
	return 1;
}

static int l_stick(lua_State *L)
{
	float x, y;
	pad_stick(side_at(L, 1, "the stick"), &x, &y);
	lua_pushnumber(L, x);
	lua_pushnumber(L, y);
	return 2;
}

static int l_trigger(lua_State *L)
{
	lua_pushnumber(L, pad_trigger(side_at(L, 1, "the trigger")));
	return 1;
}

static int l_set(lua_State *L)
{
	int b = button_at(L, 1);
	pad_agent_button(b, lua_toboolean(L, 2));
	return 0;
}

/* The value as the mod wrote it (2, 1.5), the bounds whole numbers. */
static float number_in(lua_State *L, int idx, int lo, int hi, const char *what)
{
	lua_Number v = luaL_checknumber(L, idx);
	if (!(v >= lo && v <= hi))
		luaL_error(L, "rq.pad: %s is %d to %d, not %s", what, lo, hi, luaL_tolstring(L, idx, NULL));
	return (float)v;
}

static int l_set_stick(lua_State *L)
{
	int right = side_at(L, 1, "the stick");
	float x = number_in(L, 2, -1, 1, "x");
	float y = number_in(L, 3, -1, 1, "y");
	pad_agent_stick(right, x, y);
	return 0;
}

static int l_set_trigger(lua_State *L)
{
	int right = side_at(L, 1, "the trigger");
	pad_agent_trigger(right, number_in(L, 2, 0, 1, "the trigger's value"));
	return 0;
}

static int l_release(lua_State *L)
{
	(void)L;
	pad_agent_release();
	return 0;
}

void rq_pad_lua(lua_State *L)
{
	static const luaL_Reg fns[] = {
		{ "info", l_info },
		{ "down", l_down },
		{ "stick", l_stick },
		{ "trigger", l_trigger },
		{ "set", l_set },
		{ "set_stick", l_set_stick },
		{ "set_trigger", l_set_trigger },
		{ "release", l_release },
		{ NULL, NULL },
	};
	luaL_newlib(L, fns);
}

/* Once a HUD tick, before the mods' frame callbacks: tells lua/pad.lua (priv.pad_tick) when the
 * left stick comes in and goes out and when the pad's arrows are held and let go, so its hooks on
 * a quest's map and in a fight stand only while they are. Two tests a tick otherwise. */
void rq_pad_tick(lua_State *L)
{
	static int told_in, told_arrow;
	int in = pad_stick_in(), arrow = pad_arrow_held();
	if ((in == told_in && arrow == told_arrow) || !L)
		return;
	told_in = in;
	told_arrow = arrow;
	rq_private_push(L);
	lua_getfield(L, -1, "pad_tick");
	if (lua_isfunction(L, -1)) {
		lua_pushboolean(L, in);
		lua_pushboolean(L, arrow);
		if (lua_pcall(L, 2, 0, 0) != LUA_OK) {
			rq_log("pad: %s", lua_tostring(L, -1));
			lua_pop(L, 1);
		}
	} else {
		lua_pop(L, 1);
	}
	lua_pop(L, 1);
}

/* ---- rqmod-ctl pad ---- */

static char *next_word(char **ps)
{
	char *s = *ps, *e;
	while (*s == ' ' || *s == '\t')
		s++;
	e = s;
	while (*e && *e != ' ' && *e != '\t')
		e++;
	if (*e)
		*e++ = 0;
	*ps = e;
	return s;
}

static int side_of(const char *s)
{
	return !strcmp(s, "left") ? 0 : !strcmp(s, "right") ? 1 : -1;
}

static char *status_json(void)
{
	struct pad_info i;
	char buf[1024];
	int n, first = 1;
	float lx, ly, rx, ry;
	pad_get_info(&i);
	pad_stick(0, &lx, &ly);
	pad_stick(1, &rx, &ry);
	n = snprintf(buf, sizeof buf, "{\"on\":%s,\"connected\":%s,\"name\":", i.on ? "true" : "false",
		     i.connected ? "true" : "false");
	if (i.name) {
		buf[n++] = '"';
		for (const char *p = i.name; *p && n < 300; p++) {
			if (*p == '"' || *p == '\\')
				buf[n++] = '\\';
			buf[n++] = (unsigned char)*p < 32 ? ' ' : *p;
		}
		buf[n++] = '"';
	} else {
		n += snprintf(buf + n, sizeof buf - n, "null");
	}
	n += snprintf(buf + n, sizeof buf - n, ",\"kind\":%s%s%s,\"agent\":%s,\"cursor\":%s,\"last\":%s%s%s,\"down\":[",
		      i.kind ? "\"" : "", i.kind ? i.kind : "null", i.kind ? "\"" : "",
		      i.agent ? "true" : "false", i.cursor ? "true" : "false",
		      i.last ? "\"" : "", i.last ? i.last : "null", i.last ? "\"" : "");
	for (int b = 0; b < pad_button_count(); b++) {
		if (!pad_down(b))
			continue;
		n += snprintf(buf + n, sizeof buf - n, "%s\"%s\"", first ? "" : ",", pad_button_name(b));
		first = 0;
	}
	n += snprintf(buf + n, sizeof buf - n,
		      "],\"left\":[%.3f,%.3f],\"right\":[%.3f,%.3f],\"lt\":%.3f,\"rt\":%.3f}\n",
		      lx, ly, rx, ry, pad_trigger(0), pad_trigger(1));
	return strdup(buf);
}

/* pad press BUTTON [MS] | hold BUTTON | let BUTTON | stick left|right X Y | trigger left|right V |
 * release | status. The answer is ok, the status' JSON, or an error. */
int rq_pad_cmd(char *args, int paused, char **out, char *err, int errsz)
{
	char *sub = next_word(&args), *a, *b, *c;
	int btn, side;
	*out = NULL;
	if (!*sub || !strcmp(sub, "status")) {
		*out = status_json();
		return *out != NULL;
	}
	if (paused) {
		snprintf(err, errsz, "paused");
		return 0;
	}
	if (!strcmp(sub, "release")) {
		pad_agent_release();
		return 1;
	}
	a = next_word(&args);
	if (!strcmp(sub, "press") || !strcmp(sub, "hold") || !strcmp(sub, "let")) {
		btn = pad_button_from_name(a);
		if (btn < 0) {
			snprintf(err, errsz, "pad: no button named '%s'", a);
			return 0;
		}
		if (!strcmp(sub, "let")) {
			pad_agent_button(btn, false);
			return 1;
		}
		pad_agent_button(btn, true);
		if (!strcmp(sub, "press")) {
			b = next_word(&args);
			int ms = *b ? atoi(b) : 100;
			if (ms < 16)
				ms = 16;
			if (ms > 5000)
				ms = 5000;
			SDL_Delay((Uint32)ms);
			pad_agent_button(btn, false);
		}
		return 1;
	}
	if (!strcmp(sub, "stick") || !strcmp(sub, "trigger")) {
		side = side_of(a);
		if (side < 0) {
			snprintf(err, errsz, "pad: %s left|right", sub);
			return 0;
		}
		b = next_word(&args);
		if (!strcmp(sub, "trigger")) {
			float v = *b ? (float)atof(b) : 0.0f;
			if (!(v >= 0.0f && v <= 1.0f)) {
				snprintf(err, errsz, "pad: a trigger is 0 to 1");
				return 0;
			}
			pad_agent_trigger(side, v);
			return 1;
		}
		c = next_word(&args);
		if (!*b || !*c) {
			snprintf(err, errsz, "usage: pad stick left|right X Y");
			return 0;
		}
		float x = (float)atof(b), y = (float)atof(c);
		if (!(x >= -1.0f && x <= 1.0f && y >= -1.0f && y <= 1.0f)) {
			snprintf(err, errsz, "pad: a stick is -1 to 1");
			return 0;
		}
		pad_agent_stick(side, x, y);
		return 1;
	}
	snprintf(err, errsz, "usage: pad press|hold|let BUTTON, stick|trigger left|right ..., release, status");
	return 0;
}

#endif /* RQ_MODLOADER */
