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
 * The gamepad (RQ MOD 2.84.0).
 *
 * Rance Quest reads a pad in only a few places: the message parts of its library (the message
 * wait, the backlog, the back scene, the system message window and the unread skip) ask
 * IbisInputEngine's Joystick_IsKeyDown for AliceSoft's pad codes, and read the keys first. Every
 * other screen of the game reads only keys. So the pad goes in both ways from one table: each
 * button holds the key that does that thing on the game's screens, and answers the pad codes
 * whose functions do the same in the message parts, where a code adds what its key does not
 * (below). The codes follow the keys, not the order AliceSoft's DirectInput pads gave them.
 *
 *   Pad              Key          Codes (the game's functions)
 *   D-pad, left stick  arrows     1 left, 2 right, 3 up, 4 down (a line, a step back)
 *   A                Enter        - (OK: Enter alone, see below)
 *   B                Space        7 (cancel: the back scene, where Space hides the window)
 *   X                Z            - (hide the window: Z alone)
 *   Y                Ctrl         8 (unread skip)
 *   LB               Page Up      11 (a page up; Page Up alone opens the backlog)
 *   RB               Page Down    12 (a page down)
 *   Back             Home         - (open the back scene: Home alone)
 *   Start            Esc          -
 *   LT, RT           the wheel, up and down
 *   Right stick      the mouse    (A the left button and B the right one while it moved it last)
 *
 * A and S (auto mode, read skip) are left out: on a quest's map they walk, as W, A, S and D are
 * the arrows there.
 *
 * The right stick moves the mouse, up to 1,200 of the game's pixels a second fully pushed and
 * slowly near its dead zone, for what only the mouse reaches (the 3D appreciation mode). The game
 * goes to its mouse when the mouse moves and back to its key cursor at a key; so does the pad:
 * while the stick moved the mouse last, A holds the left button and B the right one, and the next
 * arrow (the D-pad or the left stick) gives them back to Enter and Space. A press keeps the key it
 * started with until it is let go.
 *
 * On a quest's map the game walks the party by its arrows toward one of eight points round the
 * view's middle; while the left stick holds its arrows, lua/pad.lua turns that point to the
 * stick's own direction. A fight's selection shown the mouse's way reads no arrow; an arrow the
 * pad holds turns it the keys' way, as Q does (lua/pad.lua; rq_pad_tick tells it when the stick
 * comes in and goes out and when an arrow is held and let go).
 *
 * A, X and Back answer no code, nor LB the code that opens the backlog (9): the message wait and
 * the back scene read a key and its code one after the other, and a click of each did it twice,
 * the second as soon as the first was over (the window hidden again as a click showed it, the
 * backlog and the back scene opened again as they closed, a page turned as a click ended auto
 * mode). The key does each of those alone, wherever the game reads the code.
 *
 * SDL's game controller is started by the Gamepad setting (Config's Other 2, kept in
 * WindowSetting.json beside the window's settings, on by default), not by AliceStart.ini's
 * UseJoypad, which Rance Quest ships off; a setting that is off starts nothing. The first pad
 * connected is the player's; another waits until it goes. The agent's pad (rqmod-ctl pad,
 * rq.pad.set) stands in for the real one until it is released.
 *
 * Costs: off, one test an update and one in each key read; on with a pad, a pass over 14
 * buttons and 6 axes an update, and the mouse warped while the right stick moves it.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <SDL.h>

#include "system4.h"
#include "input.h"
#include "modloader.h"

enum pad_button {
	PAD_A, PAD_B, PAD_X, PAD_Y, PAD_LB, PAD_RB, PAD_BACK, PAD_START, PAD_L3, PAD_R3,
	PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT,
	PAD_DIGITAL,
	PAD_LT = PAD_DIGITAL, PAD_RT,
	PAD_NAMES
};

enum pad_axis { AX_LX, AX_LY, AX_RX, AX_RY, AX_LT, AX_RT, AX_NR };

static const char *const button_names[PAD_NAMES] = {
	"a", "b", "x", "y", "lb", "rb", "back", "start", "l3", "r3",
	"up", "down", "left", "right", "lt", "rt",
};

static const SDL_GameControllerButton sdl_buttons[PAD_DIGITAL] = {
	SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X,
	SDL_CONTROLLER_BUTTON_Y, SDL_CONTROLLER_BUTTON_LEFTSHOULDER,
	SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_START,
	SDL_CONTROLLER_BUTTON_LEFTSTICK, SDL_CONTROLLER_BUTTON_RIGHTSTICK,
	SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN,
	SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
};

struct pad_state {
	bool b[PAD_DIGITAL];
	float ax[AX_NR]; // sticks -1 to 1 (y down), triggers 0 to 1
};

/* The keys the pad holds, read beside key_state[] by key_is_down and key_is_down_raw. */
bool pad_keys[VK_NR_KEYCODES];
/* Nonzero while the pad holds any key: the one test a key read makes. */
volatile int pad_held;

static bool g_on = true;        // the setting
static bool g_started;          // SDL's game controller started by us
static SDL_GameController *g_pad;
static SDL_JoystickID g_pad_id = -1;
static char g_name[128];
static const char *g_kind;

static struct pad_state g_real;  // the player's pad, from SDL's events
static struct pad_state g_agent; // the agent's pad (another thread may write it)
static volatile int g_agent_on;
static struct pad_state g_eff;   // what the last update used

static uint32_t g_codes;     // the game's pad codes held (bit n is code n)
static uint32_t g_captured;  // held at some update since the game's last ClearCaptureFlag
static int g_stick_x, g_stick_y; // the left stick's arrows, -1, 0 or 1 each
static bool g_stick_in;
static int g_wheel_dir;
static uint32_t g_wheel_next;
static bool g_prev[PAD_NAMES];
static bool g_right_in;
static enum { LAST_NONE, LAST_KEYS, LAST_MOUSE, LAST_PAD } g_last;
static uint32_t g_warp_ms;
/* The right stick's cursor: A and B click while it moved the mouse last (g_cursor); the key each
 * press started with; the mouse's place in fractions of a pixel, and the pixel set last. */
static bool g_cursor;
static enum sact_keycode g_a_key, g_b_key;
static unsigned g_prev_arrows;
static float g_cur_fx, g_cur_fy;
static int g_cur_ix = -1, g_cur_iy = -1;
static uint32_t g_cur_ms;

/* The left stick holds an arrow past half its throw and lets go under a third, so a resting
 * stick never flickers; eight ways, a diagonal 30 degrees wide (an axis past half the stick's
 * length, cos 60). */
#define STICK_IN 0.5f
#define STICK_OUT (1.0f / 3.0f)
#define STICK_AXIS 0.5f
/* rq.pad.stick's dead zone: a stick at rest reads 0 under this. */
#define DEAD_ZONE 0.24f
/* A trigger turns the wheel past half: a step at once, then every 120 ms, every 60 ms fully in. */
#define TRIGGER_IN 0.5f
#define TRIGGER_FULL 0.95f
#define WHEEL_SLOW_MS 120
#define WHEEL_FAST_MS 60
/* The right stick's cursor: pixels a second fully pushed, by the square of the push past the dead
 * zone; an update's step at most 50 ms (a stall moves it no further). */
#define CURSOR_SPEED 1200.0f
#define CURSOR_MAX_DT 0.05f

static void clear_out(void)
{
	memset(pad_keys, 0, sizeof pad_keys);
	pad_held = 0;
	g_codes = 0;
	g_captured = 0;
	g_stick_x = g_stick_y = 0;
	g_stick_in = false;
	g_wheel_dir = 0;
	memset(&g_eff, 0, sizeof g_eff);
	memset(g_prev, 0, sizeof g_prev);
	g_right_in = false;
	g_cursor = false;
	g_a_key = g_b_key = 0;
	g_prev_arrows = 0;
}

static const char *kind_of(SDL_GameController *c)
{
	switch (SDL_GameControllerGetType(c)) {
	case SDL_CONTROLLER_TYPE_XBOX360:
	case SDL_CONTROLLER_TYPE_XBOXONE:
		return "xbox";
	case SDL_CONTROLLER_TYPE_PS3:
	case SDL_CONTROLLER_TYPE_PS4:
	case SDL_CONTROLLER_TYPE_PS5:
		return "playstation";
	case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO:
	case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
	case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
	case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
		return "switch";
	default:
		return "other";
	}
}

static void open_pad(int index)
{
	SDL_GameController *c;
	const char *name;
	if (g_pad || !SDL_IsGameController(index))
		return;
	c = SDL_GameControllerOpen(index);
	if (!c) {
		rq_log("gamepad: could not open pad %d: %s", index, SDL_GetError());
		return;
	}
	g_pad = c;
	g_pad_id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c));
	name = SDL_GameControllerName(c);
	snprintf(g_name, sizeof g_name, "%s", name ? name : "Gamepad");
	g_kind = kind_of(c);
	memset(&g_real, 0, sizeof g_real);
	rq_log("gamepad: %s connected (%s)", g_name, g_kind);
}

static void open_first(void)
{
	int n = SDL_NumJoysticks();
	for (int i = 0; i < n && !g_pad; i++)
		open_pad(i);
}

static void close_pad(void)
{
	if (!g_pad)
		return;
	SDL_GameControllerClose(g_pad);
	g_pad = NULL;
	g_pad_id = -1;
	memset(&g_real, 0, sizeof g_real);
}

static void start(void)
{
	char path[1024];
	char *base;
	uint32_t t0;
	if (g_started)
		return;
	t0 = SDL_GetTicks();
	SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "0");
	if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) < 0) {
		rq_log("gamepad: SDL's game controller did not start: %s", SDL_GetError());
		return;
	}
	g_started = true;
	/* A pad SDL does not know: the player's own mappings beside the exe. */
	base = SDL_GetBasePath();
	if (base) {
		int n;
		snprintf(path, sizeof path, "%sgamecontrollerdb.txt", base);
		SDL_free(base);
		n = SDL_GameControllerAddMappingsFromFile(path);
		if (n > 0)
			rq_log("gamepad: %d mappings read from gamecontrollerdb.txt", n);
	}
	open_first();
	rq_log("gamepad: on, SDL's game controller started in %u ms%s", SDL_GetTicks() - t0,
	       g_pad ? "" : ", no pad connected");
}

static void stop(void)
{
	close_pad();
	if (g_started) {
		SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
		g_started = false;
	}
	clear_out();
}

void pad_set_enabled(bool on)
{
	if (on) {
		g_on = true;
		start();
	} else {
		bool was = g_on || g_started;
		g_on = false;
		stop();
		if (was)
			rq_log("gamepad: off");
	}
}

bool pad_enabled(void)
{
	return g_on;
}

void *pad_controller(void)
{
	return g_on ? g_pad : NULL;
}

static int button_of_sdl(int sdl)
{
	for (int i = 0; i < PAD_DIGITAL; i++) {
		if ((int)sdl_buttons[i] == sdl)
			return i;
	}
	return -1;
}

static float axis_value(int axis, int v)
{
	float f = v / 32767.0f;
	if (axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT || axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT)
		return f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
	return f < -1.0f ? -1.0f : f > 1.0f ? 1.0f : f;
}

bool pad_event(void *event)
{
	SDL_Event *e = event;
	int b;
	switch (e->type) {
	case SDL_CONTROLLERDEVICEADDED:
		if (g_on && g_started)
			open_pad(e->cdevice.which);
		return false;
	case SDL_CONTROLLERDEVICEREMOVED:
		if (g_pad && e->cdevice.which == g_pad_id) {
			rq_log("gamepad: %s removed", g_name);
			close_pad();
			open_first();
		}
		return false;
	case SDL_CONTROLLERBUTTONDOWN:
	case SDL_CONTROLLERBUTTONUP:
		if (!g_pad || e->cbutton.which != g_pad_id)
			return false;
		b = button_of_sdl(e->cbutton.button);
		if (b >= 0)
			g_real.b[b] = e->cbutton.state == SDL_PRESSED;
		return true;
	case SDL_CONTROLLERAXISMOTION:
		if (!g_pad || e->caxis.which != g_pad_id)
			return false;
		if (e->caxis.axis < AX_NR)
			g_real.ax[e->caxis.axis] = axis_value(e->caxis.axis, e->caxis.value);
		return true;
	}
	return false;
}

void pad_focus_lost(void)
{
	memset(&g_real, 0, sizeof g_real);
}

void pad_note_input(int kind)
{
	if (kind == 2 && SDL_GetTicks() - g_warp_ms < 100)
		return; // the motion of a warp the game or the agent asked for
	g_last = kind == 1 ? LAST_KEYS : LAST_MOUSE;
}

void pad_note_warp(void)
{
	g_warp_ms = SDL_GetTicks();
}

static void set_key(enum sact_keycode k, bool down)
{
	pad_keys[k] = down;
}

/* The left stick's arrows, with the hysteresis above. */
static void stick_arrows(float x, float y)
{
	float m = sqrtf(x * x + y * y);
	if (g_stick_in ? m < STICK_OUT : m < STICK_IN) {
		g_stick_in = false;
		g_stick_x = g_stick_y = 0;
		return;
	}
	g_stick_in = true;
	g_stick_x = x > STICK_AXIS * m ? 1 : x < -STICK_AXIS * m ? -1 : 0;
	g_stick_y = y > STICK_AXIS * m ? 1 : y < -STICK_AXIS * m ? -1 : 0;
}

static void wheel(const struct pad_state *s, uint32_t now)
{
	float lt = s->ax[AX_LT], rt = s->ax[AX_RT];
	int dir = lt >= TRIGGER_IN && rt < TRIGGER_IN ? 1 : rt >= TRIGGER_IN && lt < TRIGGER_IN ? -1 : 0;
	float v = dir > 0 ? lt : rt;
	if (!dir) {
		g_wheel_dir = 0;
		return;
	}
	if (dir != g_wheel_dir || (int32_t)(now - g_wheel_next) >= 0) {
		mouse_set_wheel(dir);
		g_wheel_next = now + (v >= TRIGGER_FULL ? WHEEL_FAST_MS : WHEEL_SLOW_MS);
		g_wheel_dir = dir;
	}
}

/* The right stick moves the mouse. A place the mouse went to by itself (the player's mouse, the
 * game's own move, the agent's) is taken as the start again. */
static void cursor_move(const struct pad_state *s, uint32_t now)
{
	float x = s->ax[AX_RX], y = s->ax[AX_RY];
	float m = sqrtf(x * x + y * y), k, v, dt;
	int px, py, nx, ny;
	dt = (now - g_cur_ms) / 1000.0f;
	g_cur_ms = now;
	if (m < DEAD_ZONE)
		return;
	if (dt > CURSOR_MAX_DT)
		dt = CURSOR_MAX_DT;
	k = (m - DEAD_ZONE) / (1.0f - DEAD_ZONE);
	if (k > 1.0f)
		k = 1.0f;
	v = CURSOR_SPEED * k * k / m;
	mouse_pad_get(&px, &py);
	if (px != g_cur_ix || py != g_cur_iy) {
		g_cur_fx = px + 0.5f;
		g_cur_fy = py + 0.5f;
	}
	g_cur_fx += x * v * dt;
	g_cur_fy += y * v * dt;
	nx = (int)floorf(g_cur_fx);
	ny = (int)floorf(g_cur_fy);
	if (nx != px || ny != py) {
		mouse_pad_set(&nx, &ny);
		if (nx != (int)floorf(g_cur_fx))
			g_cur_fx = nx + 0.5f;
		if (ny != (int)floorf(g_cur_fy))
			g_cur_fy = ny + 0.5f;
	}
	g_cur_ix = nx;
	g_cur_iy = ny;
	g_cursor = true;
	g_last = LAST_PAD;
}

void pad_update(void)
{
	struct pad_state s;
	bool d[PAD_NAMES];
	bool any, was_in, rin;
	int left, right, up, down;
	uint32_t codes, now;
	unsigned arrows;

	if (!g_on)
		return;
	if (g_agent_on)
		s = g_agent;
	else if (g_pad)
		s = g_real;
	else {
		if (pad_held || g_codes || g_stick_in)
			clear_out();
		return;
	}
	now = SDL_GetTicks();
	was_in = g_stick_in;
	stick_arrows(s.ax[AX_LX], s.ax[AX_LY]);
	left = s.b[PAD_LEFT] || g_stick_x < 0;
	right = s.b[PAD_RIGHT] || g_stick_x > 0;
	up = s.b[PAD_UP] || g_stick_y < 0;
	down = s.b[PAD_DOWN] || g_stick_y > 0;

	/* The right stick's cursor, and an arrow giving A and B back to their keys. */
	cursor_move(&s, now);
	arrows = (unsigned)left | (unsigned)right << 1 | (unsigned)up << 2 | (unsigned)down << 3;
	if (arrows & ~g_prev_arrows)
		g_cursor = false;
	g_prev_arrows = arrows;
	if (s.b[PAD_A] && !g_prev[PAD_A])
		g_a_key = g_cursor ? VK_LBUTTON : VK_RETURN;
	if (s.b[PAD_B] && !g_prev[PAD_B])
		g_b_key = g_cursor ? VK_RBUTTON : VK_SPACE;

	set_key(VK_RETURN, s.b[PAD_A] && g_a_key == VK_RETURN);
	set_key(VK_LBUTTON, s.b[PAD_A] && g_a_key == VK_LBUTTON);
	set_key(VK_SPACE, s.b[PAD_B] && g_b_key == VK_SPACE);
	set_key(VK_RBUTTON, s.b[PAD_B] && g_b_key == VK_RBUTTON);
	set_key(VK_Z, s.b[PAD_X]);
	set_key(VK_CONTROL, s.b[PAD_Y]);
	set_key(VK_PRIOR, s.b[PAD_LB]);
	set_key(VK_NEXT, s.b[PAD_RB]);
	set_key(VK_HOME, s.b[PAD_BACK]);
	set_key(VK_ESCAPE, s.b[PAD_START]);
	set_key(VK_LEFT, left);
	set_key(VK_RIGHT, right);
	set_key(VK_UP, up);
	set_key(VK_DOWN, down);
	any = s.b[PAD_A] || s.b[PAD_B] || s.b[PAD_X] || s.b[PAD_Y] || s.b[PAD_LB] || s.b[PAD_RB]
		|| s.b[PAD_BACK] || s.b[PAD_START] || left || right || up || down;
	pad_held = any;

	codes = 0;
	if (left) codes |= 1u << 1;
	if (right) codes |= 1u << 2;
	if (up) codes |= 1u << 3;
	if (down) codes |= 1u << 4;
	if (s.b[PAD_B] && g_b_key == VK_SPACE) codes |= 1u << 7;
	if (s.b[PAD_Y]) codes |= 1u << 8;
	if (s.b[PAD_LB]) codes |= 1u << 11;
	if (s.b[PAD_RB]) codes |= 1u << 12;
	g_codes = codes;
	g_captured |= codes;

	wheel(&s, now);

	/* What the player used last: a button pressed, a stick or a trigger past half. */
	for (int i = 0; i < PAD_DIGITAL; i++)
		d[i] = s.b[i];
	d[PAD_LT] = s.ax[AX_LT] >= TRIGGER_IN;
	d[PAD_RT] = s.ax[AX_RT] >= TRIGGER_IN;
	for (int i = 0; i < PAD_NAMES; i++) {
		if (d[i] && !g_prev[i])
			g_last = LAST_PAD;
		g_prev[i] = d[i];
	}
	rin = s.ax[AX_RX] * s.ax[AX_RX] + s.ax[AX_RY] * s.ax[AX_RY] >= STICK_IN * STICK_IN;
	if ((g_stick_in && !was_in) || (rin && !g_right_in))
		g_last = LAST_PAD;
	g_right_in = rin;
	g_eff = s;
}

/* ---- The game's pad calls (IbisInputEngine) ---- */

bool pad_code_down(int code)
{
	if (!g_on || code < 1 || code > 31)
		return false;
	return ((g_codes | g_captured) >> code) & 1;
}

void pad_clear_capture(void)
{
	g_captured = 0;
}

int pad_device_count(void)
{
	return g_on && (g_pad || g_agent_on) ? 1 : 0;
}

float pad_axis(int axis)
{
	if (!g_on || axis < 0 || axis >= AX_NR)
		return 0.0f;
	return g_eff.ax[axis];
}

/* ---- rq.pad and the agent's pad ---- */

int pad_button_from_name(const char *name)
{
	if (!name)
		return -1;
	for (int i = 0; i < PAD_NAMES; i++) {
		if (!strcmp(name, button_names[i]))
			return i;
	}
	return -1;
}

const char *pad_button_name(int b)
{
	return b >= 0 && b < PAD_NAMES ? button_names[b] : NULL;
}

int pad_button_count(void)
{
	return PAD_NAMES;
}

bool pad_down(int b)
{
	if (!g_on || b < 0 || b >= PAD_NAMES)
		return false;
	if (b == PAD_LT)
		return g_eff.ax[AX_LT] >= TRIGGER_IN;
	if (b == PAD_RT)
		return g_eff.ax[AX_RT] >= TRIGGER_IN;
	return g_eff.b[b];
}

void pad_stick(int right, float *x, float *y)
{
	float sx = g_on ? g_eff.ax[right ? AX_RX : AX_LX] : 0.0f;
	float sy = g_on ? g_eff.ax[right ? AX_RY : AX_LY] : 0.0f;
	float m = sqrtf(sx * sx + sy * sy), k;
	if (m < DEAD_ZONE) {
		*x = *y = 0.0f;
		return;
	}
	k = (m - DEAD_ZONE) / (1.0f - DEAD_ZONE) / m;
	if (m * k > 1.0f)
		k = 1.0f / m;
	*x = sx * k;
	*y = sy * k;
}

float pad_trigger(int right)
{
	return g_on ? g_eff.ax[right ? AX_RT : AX_LT] : 0.0f;
}

void pad_agent_button(int b, bool down)
{
	if (b < 0 || b >= PAD_NAMES)
		return;
	if (b == PAD_LT || b == PAD_RT)
		g_agent.ax[b == PAD_LT ? AX_LT : AX_RT] = down ? 1.0f : 0.0f;
	else
		g_agent.b[b] = down;
	g_agent_on = 1;
}

static float clamp1(float v, float lo)
{
	return v != v ? 0.0f : v < lo ? lo : v > 1.0f ? 1.0f : v;
}

void pad_agent_stick(int right, float x, float y)
{
	g_agent.ax[right ? AX_RX : AX_LX] = clamp1(x, -1.0f);
	g_agent.ax[right ? AX_RY : AX_LY] = clamp1(y, -1.0f);
	g_agent_on = 1;
}

void pad_agent_trigger(int right, float v)
{
	g_agent.ax[right ? AX_RT : AX_LT] = clamp1(v, 0.0f);
	g_agent_on = 1;
}

void pad_agent_release(void)
{
	g_agent_on = 0;
	memset(&g_agent, 0, sizeof g_agent);
	if (!g_pad)
		clear_out();
}

void pad_get_info(struct pad_info *info)
{
	static const char *const last[] = { NULL, "keys", "mouse", "pad" };
	info->on = g_on;
	info->connected = g_on && g_pad != NULL;
	info->agent = g_agent_on != 0;
	info->name = info->connected ? g_name : NULL;
	info->kind = info->connected ? g_kind : NULL;
	info->last = last[g_last];
	info->cursor = g_on && g_cursor;
}

bool pad_stick_in(void)
{
	return g_on && g_stick_in;
}

bool pad_arrow_held(void)
{
	return g_on && g_prev_arrows != 0;
}
