/* Copyright (C) 2019 Nunuhara Cabbage <nunuhara@haniwa.technology>
 * Copyright (C) 2000- Fumihiko Murata <fmurata@p1.tcnet.ne.jp>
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

#include <SDL.h>
#include "gfx/gl.h"
#include <cglm/cglm.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>

#include "system4.h"
#include "system4/cg.h"
#include "system4/file.h"
#include "system4/utfsjis.h"

#include "gfx/gfx.h"
#include "gfx/font.h"
#include "gfx/private.h"
#include "win32_ui.h"
#include "icon.h"
#include "modloader.h"
#include "profile.h"
#include "xsystem4.h"

struct sdl_private sdl;

static const GLchar glsl_preamble[] =
#ifdef USE_GLES
	"#version 300 es\n"
	"precision highp float;\n"
	"precision highp int;\n";
#else
	"#version 140\n";
#endif

/*
 * Transform from the window coordinate system -> clip-space.
 *
 * Window CS:  x= 0..w, y= 0..h (+y down)
 * clip-space: x=-1..1, y=-1..1 (+y up)
 *
 * +-                 -+
 * | 2/w   0    0   -1 |
 * |  0   -2/h  0    1 |
 * |  0    0    2   -1 |
 * |  0    0    0    1 |
 * +-                 -+
 */
static mat4 world_view_transform = MAT4(
	0, 0, 0, -1,
	0, 0, 0, -1,
	0, 0, 1, -1,
	0, 0, 0,  1);

static struct shader default_shader;
static struct shader present_bicubic;
static struct shader present_lanczos;
static struct shader present_xbrz;
static GLint loc_bicubic_tex_size = -1;
static GLint loc_lanczos_tex_size = -1;
static GLint loc_xbrz_tex_size = -1;
static int scaling_type = GFX_SCALE_STANDARD;

static const char *scaling_names[GFX_SCALE_COUNT] = {
	"standard", "bicubic", "nearest", "lanczos", "xbrz", "fsr"
};

const char *gfx_scaling_name(int type)
{
	if (type < 0 || type >= GFX_SCALE_COUNT)
		return scaling_names[0];
	return scaling_names[type];
}

int gfx_scaling_from_name(const char *name)
{
	if (!name)
		return -1;
	for (int i = 0; i < GFX_SCALE_COUNT; i++) {
		if (!SDL_strcasecmp(scaling_names[i], name))
			return i;
	}
	if (!SDL_strcasecmp(name, "bilinear") || !SDL_strcasecmp(name, "normal"))
		return GFX_SCALE_STANDARD;
	if (!SDL_strcasecmp(name, "pixel"))
		return GFX_SCALE_NEAREST;
	return -1;
}

void gfx_set_scaling_type(int type)
{
	if (type < 0 || type >= GFX_SCALE_COUNT)
		type = GFX_SCALE_STANDARD;
	scaling_type = type;
}

int gfx_get_scaling_type(void)
{
	return scaling_type;
}

void gfx_get_window_pos_size(int *x, int *y, int *w, int *h)
{
	if (!sdl.window)
		return;
	if (x || y)
		SDL_GetWindowPosition(sdl.window, x, y);
	if (w || h)
		SDL_GetWindowSize(sdl.window, w, h);
}

bool gfx_handle_syscommand(possibly_unused unsigned cmd)
{
	return false;
}

static GLuint main_surface_fb;
static struct texture main_surface;
/* One FBO for offscreen blits. CopyUseAMapBorder/AddDA used to
 * glGen/Check/Delete a framebuffer per glyph (~40µs × hundreds). */
static GLuint blit_fbo;
static GLuint blit_attached_tex;
static struct texture *view = &main_surface;
static GLint max_texture_size;
static SDL_Color clear_color = { 0, 0, 0, 255 };
static float frame_rate;
static bool wait_vsync = false;

/*
 * RQ MOD (2.67.0): the 3D at the window's size.
 *
 * A 3D view draws into sharp.target at the window's scale (and copies itself, scaled down, into
 * its sprite). The frame then draws the scene twice into float pictures put on main_surface_fb
 * (gfx_reset_framebuffer binds that one): with the view's sprite black (layer[0], P) and white
 * (layer[1], P + T), every blend being affine in the colour underneath. gfx_layer_finish writes
 * main_surface from them and the sprite's own picture (the game's picture as before, for shots
 * and copies), and gfx_swap shows F(P) + (F(P + T) - F(P)) * X, F the filter chosen and X the
 * view at the window's pixels (shaders/present_layered.f.glsl).
 */
struct layered_shader {
	struct shader s;
	GLint tex_size, white_tex, hires_tex, hires_rect;
	bool tried;
};
static struct {
	bool on;                  // the setting
	bool broken;              // a shader or a picture failed: drawn as before
	struct texture target;    // the view at the window's scale
	void *drawn_key;          // the view that drew this frame
	int drawn;                // how many drew
	struct texture layer[2];  // the scene with the view black, white (RGBA16F)
	bool layer_ok;
	bool in_pass;
	bool armed;               // the next swap shows the view at the window's size
	bool shown;               // the last swap showed it
	float rect[4];            // the view's place in the game's picture (0 to 1)
	struct layered_shader plain, bicubic, lanczos, xbrz, fsr;
	float logged_scale;
	int logged_w, logged_h;
} sharp = { .on = true, .logged_scale = -1.f };

/*
 * HD mode (2.72.0; the setting "Drawn at the Window's Size" at Everything; see gfx_hd_* in gfx.h).
 * On a window larger than the game's picture, the frame's scene is drawn a second time into
 * hd.target at the window's view size: main_surface_fb holds it while hd.in_pass, as it holds the
 * 2.67.0 layers, so a drawing into a texture in the middle of the scene comes back to it
 * (gfx_reset_framebuffer). The fragment shaders loaded by gfx_load_shader take
 * shaders/hd_sample.glsl, whose hd_texture samples a picture enlarged at its place: in the HD pass
 * bicubic (Catmull-Rom) on colours weighted by their alpha, else as before.
 */
#define HD_TEXT_SCALE 2
#define HD_PIC_CAP ((uint64_t)128 << 20)
#define HD_COMP_CAP ((uint64_t)64 << 20)
static struct {
	bool on;                  // the setting (with sharp.on)
	bool broken;
	bool in_pass;
	bool armed;               // hd.target holds the frame to show
	bool shown;               // the last swap showed it
	bool drew_3d;             // the pass drew the 3D view's picture at the window's scale
	bool shown_3d;            // the last swap showed it so
	struct texture target;    // GL_RGB8 as main_surface, so a blend reads a destination alpha of 1
	struct texture *view;     // a transition drawn at the window's size, shown in the place of view
	void *key;                // the 3D view drawn at the window's size this frame
	// Counts: frames drawn, swaps of each, the current stretch of the 1x frame and the pass's time.
	unsigned frames, swaps_hd, swaps_1x, stretch_swaps, stretches_logged;
	uint64_t stretch_start, pass_start;
	const char *stretch_reason;
	double pass_ms;           // the second pass's CPU time, smoothed
	char *snippet;
	/*
	 * Text at a scale: a texture text is drawn into gets a companion HD_TEXT_SCALE times its size,
	 * the same text drawn into it from the font at that size, placed where the 1x layout puts each
	 * glyph. A drawing from or into a texture with a companion (draw.c's copies, fills and blends)
	 * is drawn again into the destination's companion; any other write drops it. The HD pass
	 * samples the companion in the place of the texture.
	 */
	int depth;                // writes whose caller draws the companion itself
	int force_sample;         // hd_sample for a companion's first enlargement, else -1
	float area_scale;         // the bound companion's scale, for the shaders' texel rectangles
	struct texture **comp;    // by GL handle
	unsigned comp_n;
	unsigned comp_live, comp_made, comp_refused, comp_full, drop_write, drop_upload, drop_delete;
	unsigned text_turns;      // times the text at 2x was turned on (gfx_hd_text_stale)
	uint64_t comp_px, mirrors, text_runs;
	/*
	 * A mod's picture given at twice its size (rq.image's scale = 2): its texture's companion is
	 * made from those pixels as it is uploaded, by their own count and cap.
	 */
	unsigned char *comp_pic;  // by GL handle: the companion is such a picture's
	unsigned pic_live, pic_made, pic_full;
	uint64_t pic_px;
	uint64_t logged_sum, last_log;
	// 2.87.0: the pass enlarges (its scale above 1): bicubic and the text at 2x; else bilinear.
	bool up;
	// The viewport the pass draws through now (gfx_reset_framebuffer puts it back).
	int vp[4];
	// The bands of the frame hd.target holds, in the drawable's pixels (0: not a wide frame).
	int tgt_lpx, tgt_rpx;
} hd = { .on = true, .force_sample = -1, .area_scale = 1.f };

/*
 * RQ MOD (2.87.0): the wide frame (rq.ui.set_wide; see gfx_wide_* in gfx.h). While a mod asks, HD
 * mode is at Everything and the drawable is wider than the game's 4:3, the HD pass draws into a
 * frame as wide as the drawable (up to max_aspect, centred), shown one pixel to one. The game's
 * picture keeps its place and size in the middle, so the mouse needs nothing; the bands beside it,
 * left and right game units wide, show what draws through the whole frame (wide_through): the 3D
 * view drawn wider, RQ MOD's own sprites, the HUD, and the game's sprites a mod names (stretch)
 * widened to the frame. Every other game sprite is drawn through the middle and cut at its edges,
 * as before. The game's picture (main_surface) and the 1x frame are as before. When the bands stop
 * (the mod lets go, a transition, a smaller window), the last wide frame's bands fade to black
 * over fade ms.
 */
static struct {
	// The mods' asks combined (gfx_wide_set), taken at the update's end (gfx_update_done).
	bool asked, next_asked;
	float max_aspect, next_max_aspect;
	int fade_ms, next_fade_ms;
	bool redraw;              // the asks changed: a frame is wanted
	// The pass: its frame wide, its bands in the drawable's pixels and in game units, and whether
	// it draws through the whole frame now (else through the middle).
	bool pass, whole;
	int lpx, rpx;
	float left, right;
	// The last swap: the wide frame shown, its bands; the drawable's columns it drew (the frame,
	// the bands fading, or the view) for gfx_save_window; why it was not wide while asked.
	bool shown;
	int shown_lpx, shown_rpx;
	int shot_x, shot_w;
	const char *why;
	// The fade: the last wide frame (hd.target's texture, moved here), its bands drawn dimming.
	struct texture fade;
	bool fading;
	uint64_t fade_start;
	int fade_for, fade_lpx, fade_rpx, fade_vx, fade_vw, fade_vh;
	// Counts and the log.
	unsigned frames, fallbacks, logged;
	int logged_w, logged_h;
	const char *logged_why;
} wide = { .max_aspect = 2.4f, .next_max_aspect = 2.4f, .fade_ms = 150, .next_fade_ms = 150 };
// 2.87.0: the screen's shake (VIEW_SetOffsetPos) in game pixels, for a frame wider than the view.
static int view_off_x, view_off_y;

static GLchar *read_shader_file(const char *path)
{
	GLchar *source = SDL_LoadFile(path, NULL);
	if (!source) {
		char full_path[PATH_MAX];
		snprintf(full_path, PATH_MAX, XSYS4_DATA_DIR "/%s", path);
		source = SDL_LoadFile(full_path, NULL);
		if (!source)
			ERROR("Failed to load shader file %s", full_path, strerror(errno));
	}
	return source;
}

GLuint gfx_load_shader_file(const char *path, GLenum type, const char *defines)
{
	GLint shader_compiled;
	GLuint shader;
	const GLchar *source[3] = {
		glsl_preamble,
		defines ? defines : "",
		read_shader_file(path)
	};
	shader = glCreateShader(type);
	glShaderSource(shader, 3, source, NULL);
	glCompileShader(shader);
	glGetShaderiv(shader, GL_COMPILE_STATUS, &shader_compiled);
	if (!shader_compiled) {
		GLint len;
		glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
		char *infolog = xmalloc(len + 1);
		glGetShaderInfoLog(shader, len, NULL, infolog);
		ERROR("Failed to compile shader %s: %s", path, infolog);
	}
	SDL_free((char*)source[2]);
	return shader;
}

// HD mode: shaders/hd_sample.glsl, put before every fragment shader gfx_load_shader loads.
static const char *hd_snippet(void)
{
	if (!hd.snippet) {
		GLchar *s = SDL_LoadFile("shaders/hd_sample.glsl", NULL);
		if (!s) {
			char full_path[PATH_MAX];
			snprintf(full_path, PATH_MAX, XSYS4_DATA_DIR "/%s", "shaders/hd_sample.glsl");
			s = SDL_LoadFile(full_path, NULL);
		}
		if (!s)
			ERROR("shaders/hd_sample.glsl not found");
		hd.snippet = s;
	}
	return hd.snippet;
}

void gfx_load_shader(struct shader *dst, const char *vertex_shader_path, const char *fragment_shader_path)
{
	GLuint program = glCreateProgram();
	GLuint vertex_shader = gfx_load_shader_file(vertex_shader_path, GL_VERTEX_SHADER, NULL);
	GLuint fragment_shader = gfx_load_shader_file(fragment_shader_path, GL_FRAGMENT_SHADER, hd_snippet());

	glAttachShader(program, vertex_shader);
	glAttachShader(program, fragment_shader);
	glLinkProgram(program);

	GLint link_success;
	glGetProgramiv(program, GL_LINK_STATUS, &link_success);
	if (!link_success)
		ERROR("Failed to link shader: %s, %s", vertex_shader_path, fragment_shader_path);

	dst->program = program;
	dst->world_transform = glGetUniformLocation(program, "world_transform");
	dst->view_transform = glGetUniformLocation(program, "view_transform");
	dst->texture = glGetUniformLocation(program, "tex");
	dst->vertex_pos = glGetAttribLocation(program, "vertex_pos");
	dst->vertex_uv = glGetAttribLocation(program, "vertex_uv");
	dst->prepare = NULL;
	dst->hd_sample1 = glGetUniformLocation(program, "hd_sample") + 1;
}

static void present_prepare_bicubic(struct gfx_render_job *job, void *data)
{
	Texture *t = data;
	glUniform2f(loc_bicubic_tex_size, (float)t->w, (float)t->h);
}

static void present_prepare_lanczos(struct gfx_render_job *job, void *data)
{
	Texture *t = data;
	glUniform2f(loc_lanczos_tex_size, (float)t->w, (float)t->h);
}

static void present_prepare_xbrz(struct gfx_render_job *job, void *data)
{
	Texture *t = data;
	glUniform2f(loc_xbrz_tex_size, (float)t->w, (float)t->h);
}

static int gl_initialize(void)
{
	gfx_load_shader(&default_shader, "shaders/render.v.glsl", "shaders/render.f.glsl");
	gfx_load_shader(&present_bicubic, "shaders/render.v.glsl", "shaders/present_bicubic.f.glsl");
	gfx_load_shader(&present_lanczos, "shaders/render.v.glsl", "shaders/present_lanczos.f.glsl");
	gfx_load_shader(&present_xbrz, "shaders/render.v.glsl", "shaders/present_xbrz.f.glsl");
	loc_bicubic_tex_size = glGetUniformLocation(present_bicubic.program, "tex_size");
	loc_lanczos_tex_size = glGetUniformLocation(present_lanczos.program, "tex_size");
	loc_xbrz_tex_size = glGetUniformLocation(present_xbrz.program, "tex_size");
	present_bicubic.prepare = present_prepare_bicubic;
	present_lanczos.prepare = present_prepare_lanczos;
	present_xbrz.prepare = present_prepare_xbrz;

	const struct gfx_vertex vertex_data[] = {
		//  x,   y,   z,   w,   u,   v
		{ 0.f, 0.f, 0.f, 1.f, 0.f, 0.f },
		{ 1.f, 0.f, 0.f, 1.f, 1.f, 0.f },
		{ 0.f, 1.f, 0.f, 1.f, 0.f, 1.f },
		{ 1.f, 1.f, 0.f, 1.f, 1.f, 1.f }
	};

	const GLuint rect_index_data[] = { 0, 1, 3, 2 };
	const GLuint line_index_data[] = { 0, 3 };

	glGenVertexArrays(1, &sdl.gl.vao);
	glBindVertexArray(sdl.gl.vao);

	glGenBuffers(1, &sdl.gl.vbo);
	glBindBuffer(GL_ARRAY_BUFFER, sdl.gl.vbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof(vertex_data), vertex_data, GL_STATIC_DRAW);
	glGenBuffers(1, &sdl.gl.quad_vbo);

	glGenBuffers(1, &sdl.gl.rect_ibo);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sdl.gl.rect_ibo);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, 4 * sizeof(GLuint), rect_index_data, GL_STATIC_DRAW);

	glGenBuffers(1, &sdl.gl.line_ibo);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sdl.gl.line_ibo);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, 2 * sizeof(GLuint), line_index_data, GL_STATIC_DRAW);

	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

	glBindVertexArray(0);

	glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_texture_size);

	return 0;
}

/* RQ MOD (2.79.0): a mod's name for the window, shown in the game's place (rq.ui.set_window_name).
 * The ini's GameName stays the game's: it also names the save folder. */
static char window_name[256];

static void set_window_title(void)
{
	char title[1024] = { [1023] = 0 };
	if (window_name[0]) {
		rq_window_title(title, sizeof title, window_name);
	} else {
		char *game_name = sjis2utf(config.game_name, 0);
		rq_window_title(title, sizeof title, game_name);
		free(game_name);
	}

	SDL_SetWindowTitle(sdl.window, title);
}

static bool gfx_initialized = false;

/*
 * RQ MOD (2.69.0): which GPU draws the game and which shows its window.
 *
 * Windows draws an OpenGL program on one GPU wherever its window goes. On a laptop with an
 * external GPU that GPU was the laptop's, even for a window made on the external GPU's monitor and
 * with Windows' graphics setting naming the external GPU. On a monitor another GPU drives, every
 * frame is copied from one GPU to the other: there about 3 ms a frame at 1920x1080, so the game
 * showed 140 frames a second on that monitor and 301 on the laptop's own panel. The GPU is the
 * main display's: with the external GPU's monitor made Windows' main display, the game drew on the
 * external GPU, with nothing copied. A laptop that shows its frames through its integrated GPU
 * (Optimus) draws on its other GPU whatever the main display, so the log gives that hint only
 * when the main display's GPU is the one drawing.
 */
static struct {
	char vendor[64];
	char renderer[128];
	char version[128];
	char monitor[64];
	char shown_by[128];
	int display;
	int refresh;
	bool copied;
} gpu = { .display = -1 };

static void gpu_text(char *dst, size_t n, const GLubyte *s, bool cut)
{
	snprintf(dst, n, "%s", s ? (const char *)s : "");
	char *slash = cut ? strchr(dst, '/') : NULL;
	if (slash)
		*slash = '\0';
}

// A GPU's name in lower case without "(r)" and "(tm)", to compare two names of one GPU.
static void gpu_key(const char *in, char *out, size_t n)
{
	size_t o = 0;
	for (size_t i = 0; in[i] && o + 1 < n; i++)
		out[o++] = (char)tolower((unsigned char)in[i]);
	out[o] = '\0';
	static const char *marks[] = { "(r)", "(tm)" };
	for (int m = 0; m < 2; m++) {
		size_t len = strlen(marks[m]);
		char *p;
		while ((p = strstr(out, marks[m])))
			memmove(p, p + len, strlen(p + len) + 1);
	}
}

// True when the two names are one GPU, or when either is unknown (nothing to say then).
static bool gpu_same(const char *a, const char *b)
{
	char ka[128], kb[128];
	if (!a[0] || !b[0])
		return true;
	gpu_key(a, ka, sizeof ka);
	gpu_key(b, kb, sizeof kb);
	return strstr(ka, kb) || strstr(kb, ka);
}

void gfx_note_display(void)
{
	if (!sdl.window)
		return;
	int idx = SDL_GetWindowDisplayIndex(sdl.window);
	if (idx < 0 || idx == gpu.display)
		return;
	gpu.display = idx;
	const char *name = SDL_GetDisplayName(idx);
	SDL_DisplayMode mode;
	gpu.refresh = SDL_GetCurrentDisplayMode(idx, &mode) == 0 ? mode.refresh_rate : 0;
	snprintf(gpu.monitor, sizeof gpu.monitor, "%s", name && name[0] ? name : "a monitor");
	int on_main = 0;
	win32_ui_monitor_adapter(sdl.window, gpu.shown_by, sizeof gpu.shown_by, &on_main);
	gpu.copied = !gpu_same(gpu.renderer, gpu.shown_by);
	char hz[16] = "";
	if (gpu.refresh > 0)
		snprintf(hz, sizeof hz, ", %d Hz", gpu.refresh);
	rq_log("Window on %s%s, shown by %s", gpu.monitor, hz,
	       gpu.shown_by[0] ? gpu.shown_by : "a GPU Windows does not name");
	if (gpu.copied) {
		char main_gpu[128];
		win32_ui_monitor_adapter(NULL, main_gpu, sizeof main_gpu, NULL);
		rq_log("The game is drawn by %s and shown by %s: every frame is copied from one GPU to the "
		       "other, which costs time each frame.", gpu.renderer, gpu.shown_by);
		if (!on_main && main_gpu[0] && gpu_same(gpu.renderer, main_gpu))
			rq_log("Windows draws an OpenGL game on the GPU of its main display: make this monitor "
			       "the main display (Windows' Settings, System, Display) and start the game "
			       "again, and %s should draw it, with nothing copied.", gpu.shown_by);
	}
}

void gfx_gpu_info(struct gfx_gpu_info *out)
{
	out->vendor = gpu.vendor;
	out->renderer = gpu.renderer;
	out->version = gpu.version;
	out->monitor = gpu.monitor;
	out->shown_by = gpu.shown_by;
	out->refresh = gpu.refresh;
	out->copied = gpu.copied;
	out->vsync = wait_vsync;
}

/*
 * Reduce window size if the display resolution is smaller than the game
 * resolution.
 */
static void init_window_size(void)
{
#ifndef __ANDROID__
	int display_id = SDL_GetWindowDisplayIndex(sdl.window);
	if (display_id < 0)
		return;

	SDL_Rect bounds;
	if (SDL_GetDisplayUsableBounds(display_id, &bounds) < 0)
		return;

	int w, h;
	SDL_GetWindowSize(sdl.window, &w, &h);
	if (bounds.w > w && bounds.h > h)
		return;

	int border_top, border_bot;
	if (SDL_GetWindowBordersSize(sdl.window, &border_top, NULL, &border_bot, NULL) < 0)
		return;

	int scaled_h = bounds.h - (border_top + border_bot);
	int scaled_w = ((float)scaled_h / h) * w;
	int scaled_x = bounds.w / 2 - scaled_w / 2;

	SDL_SetWindowSize(sdl.window, scaled_w, scaled_h);
	SDL_SetWindowPosition(sdl.window, bounds.x + scaled_x, bounds.y + border_top);
#endif
}

int gfx_init(void)
{
	if (gfx_initialized)
		return true;

	// RQ MOD 2.84.0: SDL's game controller is started by the Gamepad setting (pad.c), not by
	// AliceStart.ini's UseJoypad, which Rance Quest ships off.
	uint32_t flags = SDL_INIT_VIDEO | SDL_INIT_AUDIO;
#ifdef _WIN32
	// On a monitor scaled above 100% in Windows, Windows stretched the whole window of a program
	// that does not know the scale, which blurred everything. In DPI-scaled points the window keeps
	// its size on the screen while the game is drawn into the screen's own pixels; the mouse is in
	// points (mouse_get_pos_raw in input.c turns it into pixels).
	SDL_SetHint(SDL_HINT_WINDOWS_DPI_SCALING, "1");
#endif
	if (SDL_Init(flags) < 0)
		ERROR("SDL_Init failed: %s", SDL_GetError());

#ifdef USE_GLES
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
#else
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#endif

	sdl.format = SDL_AllocFormat(SDL_PIXELFORMAT_RGBA32);
	sdl.window =  SDL_CreateWindow("XSystem4",
				       SDL_WINDOWPOS_UNDEFINED,
				       SDL_WINDOWPOS_UNDEFINED,
				       config.view_width,
				       config.view_height,
				       SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
	if (!sdl.window)
		ERROR("SDL_CreateWindow failed: %s", SDL_GetError());

	set_window_title();
	win32_ui_init(sdl.window);

	sdl.gl.context = SDL_GL_CreateContext(sdl.window);
	if (!sdl.gl.context)
		ERROR("SDL_GL_CreateContext failed: %s", SDL_GetError());

#ifndef USE_GLES
	glewExperimental = GL_TRUE;
	GLenum err = glewInit();
	if (err != GLEW_OK && err != GLEW_ERROR_NO_GLX_DISPLAY)
		ERROR("glewInit failed");
#endif

	gpu_text(gpu.vendor, sizeof gpu.vendor, glGetString(GL_VENDOR), false);
	gpu_text(gpu.renderer, sizeof gpu.renderer, glGetString(GL_RENDERER), true);
	gpu_text(gpu.version, sizeof gpu.version, glGetString(GL_VERSION), false);
	rq_log("OpenGL: %s (%s), %s", gpu.renderer, gpu.vendor, gpu.version);

	SDL_GL_SetSwapInterval(wait_vsync ? 1 : 0);
	gl_initialize();
	gfx_draw_init();
	gfx_set_window_logical_size(config.view_width, config.view_height);
	init_window_size();
	gfx_note_display();
	atexit(gfx_fini);
	gfx_clear();
	icon_init();
	gfx_initialized = true;
	rq_prof_init();
	return 0;
}

void gfx_fini(void)
{
	if (blit_fbo) {
		glDeleteFramebuffers(1, &blit_fbo);
		blit_fbo = 0;
		blit_attached_tex = 0;
	}
	glDeleteProgram(default_shader.program);
	SDL_DestroyWindow(sdl.window);
	SDL_FreeFormat(sdl.format);
	SDL_Quit();
}

Texture *gfx_main_surface(void)
{
	return &main_surface;
}

static void main_surface_init(int w, int h)
{
	gfx_delete_texture(&main_surface);

	glGenTextures(1, &main_surface.handle);
	glBindTexture(GL_TEXTURE_2D, main_surface.handle);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glBindTexture(GL_TEXTURE_2D, 0);

	main_surface.w = w;
	main_surface.h = h;

	glGenFramebuffers(1, &main_surface_fb);
	glBindFramebuffer(GL_FRAMEBUFFER, main_surface_fb);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, main_surface.handle, 0);
}

void gfx_set_window_logical_size(int w, int h)
{
	sdl.w = w;
	sdl.h = h;
	world_view_transform[0][0] = 2.0 / w;
	world_view_transform[1][1] = 2.0 / h;
	gfx_update_screen_scale();
	main_surface_init(w, h);
}

bool gfx_set_fullscreen(bool enable)
{
	uint32_t flags = enable ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0;
	if (SDL_SetWindowFullscreen(sdl.window, flags) < 0) {
		WARNING("Failed to set fullscreen mode: %s", SDL_GetError());
		return false;
	}
	return true;
}

bool gfx_is_fullscreen(void)
{
	return SDL_GetWindowFlags(sdl.window) & SDL_WINDOW_FULLSCREEN_DESKTOP;
}

void gfx_toggle_fullscreen(void)
{
	gfx_set_fullscreen(!gfx_is_fullscreen());
}

// The drawable's size when the view was last fitted to it.
static int drawable_w, drawable_h;

void gfx_update_screen_scale(void)
{
	int display_w, display_h;
	SDL_GL_GetDrawableSize(sdl.window, &display_w, &display_h);
	drawable_w = display_w;
	drawable_h = display_h;

	if (display_w * sdl.h == display_h * sdl.w) {
		// The aspect ratios are the same, just scale appropriately.
		sdl.viewport.x = 0;
		sdl.viewport.y = 0;
		sdl.viewport.w = display_w;
		sdl.viewport.h = display_h;
		return;
	}

	double logical_aspect = (double)sdl.w / sdl.h;
	double display_aspect = (double)display_w / display_h;
	if (logical_aspect > display_aspect) {
		// letterbox
		sdl.viewport.w = display_w;
		sdl.viewport.h = sdl.h * display_w / sdl.w;
		sdl.viewport.x = 0;
		sdl.viewport.y = (display_h - sdl.viewport.h) / 2;
	} else {
		// pillarbox (side bars)
		sdl.viewport.w = sdl.w * display_h / sdl.h;
		sdl.viewport.h = display_h;
		sdl.viewport.x = (display_w - sdl.viewport.w) / 2;
		sdl.viewport.y = 0;
	}
}

/*
 * RQ MOD (2.69.0): the game's menus wait for input in loops that call Update again and again, and an
 * update with nothing to draw returned at once, so a still screen held a CPU core (thousands of
 * updates a second). Such an update now waits until a period of the monitor's refresh rate has
 * passed since the last update ended, woken early by input: a still screen updates as often as the
 * monitor shows frames. With VSync on an update that draws waits so too (1 ms short of the period,
 * the swap keeping the monitor's own pace): the driver takes a frame at once while its queue has
 * room, so the menus' updates outran the monitor, each one running the game's loop. That is the
 * pace the game had while every update drew and waited for the monitor (as with a mod's HUD on
 * screen), so its loops keep their speed. With VSync off an update that draws does not wait.
 */
static uint64_t idle_last_update;

void gfx_update_done(bool drawn)
{
	uint64_t f = SDL_GetPerformanceFrequency();
	uint64_t period = f / (uint64_t)(gpu.refresh > 0 ? gpu.refresh : 60);
	if (drawn && wait_vsync)
		period = period > f / 1000 ? period - f / 1000 : 0;
	if (!drawn || wait_vsync) {
		uint64_t since = SDL_GetPerformanceCounter() - idle_last_update;
		if (since < period) {
			int ms = (int)((period - since) * 1000 / f);
			if (ms > 0)
				SDL_WaitEventTimeout(NULL, ms);
		}
	}
	idle_last_update = SDL_GetPerformanceCounter();

	// RQ MOD (2.87.0): the mods' asks for the wide frame, taken for the next update, so the 3D
	// (drawn first) and the HD pass of one update see the same frame.
	if (wide.asked != wide.next_asked || wide.max_aspect != wide.next_max_aspect)
		wide.redraw = true;
	wide.asked = wide.next_asked;
	wide.max_aspect = wide.next_max_aspect;
	wide.fade_ms = wide.next_fade_ms;
}

void gfx_set_wait_vsync(bool wait)
{
	/* RQ MOD (2.69.0): said once per change, as it caps the frames at the monitor's rate. */
	if (wait != wait_vsync)
		rq_log("VSync %s", wait ? "on: frames wait for the monitor" : "off");
	wait_vsync = wait;
	if (gfx_initialized)
		SDL_GL_SetSwapInterval(wait ? 1 : 0);
}

void gfx_set_clear_color(int r, int g, int b, int a)
{
	clear_color.r = max(0, min(255, r));
	clear_color.g = max(0, min(255, g));
	clear_color.b = max(0, min(255, b));
	clear_color.a = max(0, min(255, a));
}

void gfx_clear(void)
{
	// RQ MOD (2.87.0): in the wide frame's pass the bands black, the game's picture its colour.
	if (hd.in_pass && wide.pass) {
		GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
		glClearColor(0.f, 0.f, 0.f, 1.f);
		glClear(GL_COLOR_BUFFER_BIT);
		glEnable(GL_SCISSOR_TEST);
		glScissor(wide.lpx, 0, hd.target.w - wide.lpx - wide.rpx, hd.target.h);
		glClearColor(clear_color.r / 255.f, clear_color.g / 255.f, clear_color.b / 255.f, clear_color.a / 255.f);
		glClear(GL_COLOR_BUFFER_BIT);
		if (!scissor)
			glDisable(GL_SCISSOR_TEST);
		return;
	}
	glClearColor(clear_color.r / 255.f, clear_color.g / 255.f, clear_color.b / 255.f, clear_color.a / 255.f);
	glClear(GL_COLOR_BUFFER_BIT);
}

static mat4 mw_transform = GLM_MAT4_IDENTITY_INIT;
// A picture drawn whole into another through a framebuffer, one texel per pixel, rows kept.
static mat4 identity_transform = GLM_MAT4_IDENTITY_INIT;
static mat4 fbo_transform = MAT4(
	2, 0, 0, -1,
	0, 2, 0, -1,
	0, 0, 1,  0,
	0, 0, 0,  1);

void gfx_set_view_offset(int x, int y)
{
	view_off_x = x;
	view_off_y = y;
	glm_mat4_identity(mw_transform);
	if (!x && !y)
		return;
	vec3 off = { (float)x / config.view_width, (float)y / config.view_height, 0 };
	glm_translate(mw_transform, off);
}

float gfx_get_frame_rate(void)
{
	return frame_rate;
}

static void gfx_update_frame_rate_counter(void)
{
	static uint64_t timestamp;
	static int frame_count;

	frame_count++;
	uint64_t current_time = SDL_GetTicks64();
	if (current_time > timestamp + 1000) {
		frame_rate = frame_count * 1000.f / (current_time - timestamp);
		timestamp = current_time;
		frame_count = 0;
	}
}

/* RQ MOD (2.67.0): the 3D at the window's size; see `sharp` at the top. */

void gfx_set_sharp_3d(bool on)
{
	if (sharp.on != on)
		rq_log("3D at the window's size: %s", on ? "on" : "off");
	if (on && !sharp.on)
		hd.text_turns++;
	sharp.on = on;
	if (!on)
		sharp.armed = false;
	sharp.logged_scale = -1.f;
}

bool gfx_get_sharp_3d(void)
{
	return sharp.on;
}

float gfx_sharp_3d_scale(void)
{
	if (!sharp.on || sharp.broken || view != &main_surface || sdl.w <= 0)
		return 1.f;
	float s = (float)sdl.viewport.w / sdl.w;
	// No larger than the game's picture: nothing to gain.
	return s < 1.01f ? 1.f : s;
}

static bool make_texture(struct texture *t, int w, int h, GLint internal, GLenum type)
{
	while (glGetError() != GL_NO_ERROR)
		;
	if (!t->handle)
		glGenTextures(1, &t->handle);
	glBindTexture(GL_TEXTURE_2D, t->handle);
	glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, GL_RGBA, type, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glBindTexture(GL_TEXTURE_2D, 0);
	t->w = w;
	t->h = h;
	return glGetError() == GL_NO_ERROR;
}

static void sharp_fail(const char *what)
{
	WARNING("3D at the window's size: %s; the 3D is drawn at the game's size", what);
	rq_log("3D at the window's size: %s; the 3D is drawn at the game's size", what);
	sharp.broken = true;
	sharp.armed = false;
}

struct texture *gfx_sharp_3d_target(int w, int h)
{
	if (sharp.broken || w <= 0 || h <= 0 || w > max_texture_size || h > max_texture_size)
		return NULL;
	if (sharp.target.handle && sharp.target.w == w && sharp.target.h == h)
		return &sharp.target;
	if (!make_texture(&sharp.target, w, h, GL_RGBA8, GL_UNSIGNED_BYTE)) {
		sharp_fail("no picture of that size");
		return NULL;
	}
	return &sharp.target;
}

void gfx_sharp_3d_drawn(void *key)
{
	sharp.drawn_key = key;
	sharp.drawn++;
}

void *gfx_sharp_3d_take(void)
{
	void *key = sharp.drawn == 1 ? sharp.drawn_key : NULL;
	sharp.drawn = 0;
	sharp.drawn_key = NULL;
	return key;
}

// A shader's source read from the game's folder or the data folder, or NULL.
static GLchar *try_read_shader(const char *path)
{
	GLchar *source = SDL_LoadFile(path, NULL);
	if (!source) {
		char full_path[PATH_MAX];
		snprintf(full_path, PATH_MAX, XSYS4_DATA_DIR "/%s", path);
		source = SDL_LoadFile(full_path, NULL);
	}
	return source;
}

// The layered present over a filter: the filter's file with PRESENT_LAYERED, then
// present_layered.f.glsl. A failure is logged and leaves the shader empty.
static bool load_layered(struct layered_shader *ls, const char *filter_path)
{
	GLchar *filter = try_read_shader(filter_path);
	GLchar *layered = try_read_shader("shaders/present_layered.f.glsl");
	if (!filter || !layered) {
		WARNING("3D at the window's size: %s or present_layered.f.glsl not found", filter_path);
		SDL_free(filter);
		SDL_free(layered);
		return false;
	}
	const GLchar *source[4] = { glsl_preamble, "#define PRESENT_LAYERED\n", filter, layered };
	GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
	glShaderSource(fs, 4, source, NULL);
	glCompileShader(fs);
	SDL_free(filter);
	SDL_free(layered);
	GLint ok = 0;
	glGetShaderiv(fs, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		char log[1024] = "";
		glGetShaderInfoLog(fs, sizeof log, NULL, log);
		WARNING("3D at the window's size: %s: %s", filter_path, log);
		glDeleteShader(fs);
		return false;
	}
	GLuint vs = gfx_load_shader_file("shaders/render.v.glsl", GL_VERTEX_SHADER, NULL);
	GLuint program = glCreateProgram();
	glAttachShader(program, vs);
	glAttachShader(program, fs);
	glLinkProgram(program);
	glDeleteShader(vs);
	glDeleteShader(fs);
	glGetProgramiv(program, GL_LINK_STATUS, &ok);
	if (!ok) {
		WARNING("3D at the window's size: %s did not link", filter_path);
		glDeleteProgram(program);
		return false;
	}
	ls->s.program = program;
	ls->s.world_transform = glGetUniformLocation(program, "world_transform");
	ls->s.view_transform = glGetUniformLocation(program, "view_transform");
	ls->s.texture = glGetUniformLocation(program, "tex");
	ls->s.vertex_pos = glGetAttribLocation(program, "vertex_pos");
	ls->s.vertex_uv = glGetAttribLocation(program, "vertex_uv");
	ls->s.prepare = NULL;
	ls->tex_size = glGetUniformLocation(program, "tex_size");
	ls->white_tex = glGetUniformLocation(program, "white_tex");
	ls->hires_tex = glGetUniformLocation(program, "hires_tex");
	ls->hires_rect = glGetUniformLocation(program, "hires_rect");
	return true;
}

static struct layered_shader *layered_for(int type)
{
	struct layered_shader *ls = &sharp.plain;
	const char *path = "shaders/present_plain.f.glsl";
	switch (type) {
	case GFX_SCALE_BICUBIC:
		ls = &sharp.bicubic;
		path = "shaders/present_bicubic.f.glsl";
		break;
	case GFX_SCALE_LANCZOS:
		ls = &sharp.lanczos;
		path = "shaders/present_lanczos.f.glsl";
		break;
	case GFX_SCALE_XBRZ:
		ls = &sharp.xbrz;
		path = "shaders/present_xbrz.f.glsl";
		break;
	case GFX_SCALE_FSR:
		ls = &sharp.fsr;
		path = "shaders/present_fsr.f.glsl";
		break;
	default:
		break;
	}
	if (!ls->s.program && !ls->tried) {
		ls->tried = true;
		load_layered(ls, path);
	}
	return ls->s.program ? ls : NULL;
}

struct layered_draw {
	struct layered_shader *ls;
	const struct texture *black, *white;
	GLuint hires;
};

static void prepare_layered(possibly_unused struct gfx_render_job *job, void *data)
{
	struct layered_draw *d = data;
	glUniform2f(d->ls->tex_size, (float)d->black->w, (float)d->black->h);
	glUniform4fv(d->ls->hires_rect, 1, sharp.rect);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, d->white->handle);
	glUniform1i(d->ls->white_tex, 1);
	glActiveTexture(GL_TEXTURE2);
	glBindTexture(GL_TEXTURE_2D, d->hires);
	glUniform1i(d->ls->hires_tex, 2);
	glActiveTexture(GL_TEXTURE0);
}

// Two layers (the scene with the view black and white: sharp.layer, or FSR's enlargements of them)
// through a layered shader, each sampled with filter (GL_LINEAR or GL_NEAREST).
static void draw_layered(struct layered_shader *ls, const struct texture *black, const struct texture *white,
		GLuint hires, GLint filter, GLfloat *world, GLfloat *viewt)
{
	const struct texture *both[2] = { black, white };
	for (int i = 0; i < 2; i++) {
		glBindTexture(GL_TEXTURE_2D, both[i]->handle);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
	}
	glBindTexture(GL_TEXTURE_2D, 0);
	struct layered_draw d = { ls, black, white, hires };
	ls->s.prepare = prepare_layered;
	struct gfx_render_job job = {
		.shader = &ls->s,
		.shape = GFX_RECTANGLE,
		.texture = black->handle,
		.world_transform = world,
		.view_transform = viewt,
		.data = &d
	};
	glDisable(GL_BLEND);
	gfx_render(&job);
	glEnable(GL_BLEND);
	glActiveTexture(GL_TEXTURE2);
	glBindTexture(GL_TEXTURE_2D, 0);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, 0);
	glActiveTexture(GL_TEXTURE0);
}

/*
 * RQ MOD (2.68.0): the filter "fsr", AMD FidelityFX Super Resolution 1. Its first pass (EASU,
 * shaders/present_fsr_easu.f.glsl) enlarges the picture shown into fsr.up at the window's view
 * size; the present (RCAS, shaders/present_fsr.f.glsl) then sharpens that one, one texel for each
 * pixel. With the 3D at the window's size both layers are enlarged (up[0] and up[1], as float
 * pictures) and the layered present sharpens the two. A window smaller than the game's picture
 * (FSR only enlarges), or a shader or a picture that failed, is drawn with Lanczos instead.
 */
static struct {
	struct shader easu, rcas;
	GLint easu_tex_size, rcas_tex_size;
	bool tried, broken;
	GLuint fb;
	struct texture up[2];
	GLint up_format[2];
	int logged_w, logged_h;
} fsr;

static void fsr_fail(const char *what)
{
	WARNING("Magnification FSR 1: %s; Lanczos is used instead", what);
	rq_log("Magnification FSR 1: %s; Lanczos is used instead", what);
	fsr.broken = true;
}

// A shader from one fragment file, or false with a warning (the game goes on without it).
static bool load_soft(struct shader *dst, const char *path)
{
	GLchar *text = try_read_shader(path);
	if (!text) {
		WARNING("%s not found", path);
		return false;
	}
	const GLchar *source[2] = { glsl_preamble, text };
	GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
	glShaderSource(fs, 2, source, NULL);
	glCompileShader(fs);
	SDL_free(text);
	GLint ok = 0;
	glGetShaderiv(fs, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		char log[1024] = "";
		glGetShaderInfoLog(fs, sizeof log, NULL, log);
		WARNING("%s: %s", path, log);
		glDeleteShader(fs);
		return false;
	}
	GLuint vs = gfx_load_shader_file("shaders/render.v.glsl", GL_VERTEX_SHADER, NULL);
	GLuint program = glCreateProgram();
	glAttachShader(program, vs);
	glAttachShader(program, fs);
	glLinkProgram(program);
	glDeleteShader(vs);
	glDeleteShader(fs);
	glGetProgramiv(program, GL_LINK_STATUS, &ok);
	if (!ok) {
		WARNING("%s did not link", path);
		glDeleteProgram(program);
		return false;
	}
	dst->program = program;
	dst->world_transform = glGetUniformLocation(program, "world_transform");
	dst->view_transform = glGetUniformLocation(program, "view_transform");
	dst->texture = glGetUniformLocation(program, "tex");
	dst->vertex_pos = glGetAttribLocation(program, "vertex_pos");
	dst->vertex_uv = glGetAttribLocation(program, "vertex_uv");
	dst->prepare = NULL;
	return true;
}

static void fsr_prepare_easu(possibly_unused struct gfx_render_job *job, void *data)
{
	Texture *t = data;
	glUniform2f(fsr.easu_tex_size, (float)t->w, (float)t->h);
}

static void fsr_prepare_rcas(possibly_unused struct gfx_render_job *job, void *data)
{
	Texture *t = data;
	glUniform2f(fsr.rcas_tex_size, (float)t->w, (float)t->h);
}

// Whether FSR draws a picture of w by h into the window's view: its shaders loaded, the view no
// smaller than the picture.
static bool fsr_usable(int w, int h)
{
	if (fsr.broken)
		return false;
	if (!fsr.tried) {
		fsr.tried = true;
		if (!load_soft(&fsr.easu, "shaders/present_fsr_easu.f.glsl")
				|| !load_soft(&fsr.rcas, "shaders/present_fsr.f.glsl")) {
			fsr_fail("its shaders did not load");
			return false;
		}
		fsr.easu_tex_size = glGetUniformLocation(fsr.easu.program, "tex_size");
		fsr.rcas_tex_size = glGetUniformLocation(fsr.rcas.program, "tex_size");
		fsr.easu.prepare = fsr_prepare_easu;
		fsr.rcas.prepare = fsr_prepare_rcas;
		glGenFramebuffers(1, &fsr.fb);
	}
	return sdl.viewport.w >= w && sdl.viewport.h >= h
		&& sdl.viewport.w <= max_texture_size && sdl.viewport.h <= max_texture_size;
}

// EASU: src enlarged into fsr.up[i] at the window's view size, kept as format (GL_RGBA8, or
// GL_RGBA16F for a layer of the 3D at the window's size). Leaves fsr.fb bound.
static bool fsr_enlarge(int i, struct texture *src, GLint format)
{
	int w = sdl.viewport.w, h = sdl.viewport.h;
	struct texture *t = &fsr.up[i];
	if (!t->handle || t->w != w || t->h != h || fsr.up_format[i] != format) {
		fsr.up_format[i] = 0;
		if (!make_texture(t, w, h, format, format == GL_RGBA8 ? GL_UNSIGNED_BYTE : GL_FLOAT)) {
			fsr_fail("no picture at the window's size");
			return false;
		}
		glBindFramebuffer(GL_FRAMEBUFFER, fsr.fb);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->handle, 0);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
			fsr_fail("its picture cannot be drawn into");
			return false;
		}
		fsr.up_format[i] = format;
	}
	glBindFramebuffer(GL_FRAMEBUFFER, fsr.fb);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->handle, 0);
	glViewport(0, 0, w, h);
	struct gfx_render_job job = {
		.shader = &fsr.easu,
		.shape = GFX_RECTANGLE,
		.texture = src->handle,
		.world_transform = identity_transform[0],
		.view_transform = fbo_transform[0],
		.data = src
	};
	glDisable(GL_BLEND);
	gfx_render(&job);
	glEnable(GL_BLEND);
	return true;
}

static void attach_main_surface(void)
{
	glBindFramebuffer(GL_FRAMEBUFFER, main_surface_fb);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, main_surface.handle, 0);
	glViewport(0, 0, sdl.w, sdl.h);
	sharp.in_pass = false;
	hd.in_pass = false;
	// 2.87.0: the game's transform again after the wide frame's.
	if (wide.pass) {
		world_view_transform[0][0] = 2.0f / sdl.w;
		world_view_transform[3][0] = -1.0f;
		wide.pass = wide.whole = false;
	}
}

bool gfx_layer_pass(int pass)
{
	if (sharp.broken || pass < 0 || pass > 1)
		return false;
	if (pass == 0) {
		// The shaders this frame needs, before anything is drawn.
		if (!layered_for(GFX_SCALE_STANDARD) || !layered_for(scaling_type)) {
			sharp_fail("its shaders did not load");
			return false;
		}
	}
	if (!sharp.layer_ok || sharp.layer[0].w != sdl.w || sharp.layer[0].h != sdl.h) {
		sharp.layer_ok = false;
		for (int i = 0; i < 2; i++) {
			if (!make_texture(&sharp.layer[i], sdl.w, sdl.h, GL_RGBA16F, GL_FLOAT)) {
				sharp_fail("no float picture");
				return false;
			}
		}
		glBindFramebuffer(GL_FRAMEBUFFER, main_surface_fb);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sharp.layer[0].handle, 0);
		GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
		attach_main_surface();
		if (status != GL_FRAMEBUFFER_COMPLETE) {
			sharp_fail("a float picture cannot be drawn into");
			return false;
		}
		sharp.layer_ok = true;
	}
	glBindFramebuffer(GL_FRAMEBUFFER, main_surface_fb);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sharp.layer[pass].handle, 0);
	glViewport(0, 0, sdl.w, sdl.h);
	sharp.in_pass = true;
	return true;
}

void gfx_layer_cancel(void)
{
	attach_main_surface();
	sharp.armed = false;
}

void gfx_layer_scene_drawn(void)
{
	if (!sharp.in_pass && !hd.in_pass)
		sharp.armed = false;
	// HD mode: a scene drawn outside the HD pass (the frame's own first one, which the HD pass
	// follows, or the screen's shake) is shown as the 1x frame.
	if (!hd.in_pass)
		hd.armed = false;
}

void gfx_layer_finish(struct texture *x, Rectangle *rect)
{
	attach_main_surface();
	struct layered_shader *ls = layered_for(GFX_SCALE_STANDARD);
	if (!ls || !x || !x->handle || !sharp.target.handle) {
		sharp.armed = false;
		return;
	}
	sharp.rect[0] = (float)rect->x / sdl.w;
	sharp.rect[1] = (float)rect->y / sdl.h;
	sharp.rect[2] = (float)(rect->x + rect->w) / sdl.w;
	sharp.rect[3] = (float)(rect->y + rect->h) / sdl.h;

	// The game's picture: black + (white - black) * the view at the game's size, one pixel each.
	draw_layered(ls, &sharp.layer[0], &sharp.layer[1], x->handle, GL_NEAREST, identity_transform[0],
		fbo_transform[0]);
	sharp.armed = true;

	// Once per size of the 3D's picture (a resize draws one frame at the old size first).
	if (sharp.target.w != sharp.logged_w || sharp.target.h != sharp.logged_h || sharp.logged_scale < 0.f) {
		float s = (float)sharp.target.w / x->w;
		rq_log("3D at the window's size: %dx%d (scale %.2f)", sharp.target.w, sharp.target.h, s);
		sharp.logged_scale = s;
		sharp.logged_w = sharp.target.w;
		sharp.logged_h = sharp.target.h;
	}
}

/* HD mode; see `hd` at the top and gfx_hd_* in gfx.h. */

static void hd_comp_drop(GLuint handle, unsigned *why);

/* The wide frame (2.87.0); see `wide` at the top and gfx_wide_* in gfx.h. */

// This update's wide frame: NULL and its bands in the drawable's pixels, or why there is none.
static const char *wide_plan(int *lpx, int *rpx)
{
	*lpx = *rpx = 0;
	if (!wide.asked)
		return "not asked";
	if (!sharp.on)
		return "HD mode is off";
	if (!hd.on)
		return "3D Only";
	if (sharp.broken || hd.broken)
		return "HD mode failed";
	if (view != &main_surface)
		return "a transition";
	int vx = sdl.viewport.x, vw = sdl.viewport.w, vh = sdl.viewport.h;
	int room_l = vx, room_r = drawable_w - vx - vw;
	if (sdl.w <= 0 || sdl.h <= 0 || vw <= 0 || vh <= 0 || sdl.viewport.y != 0 || room_l < 1 || room_r < 1)
		return "the window is not wider than 4:3";
	// At most max_aspect wide (and a picture the GPU can make), centred on the view.
	int most = (int)floorf(wide.max_aspect * vh);
	if (most > max_texture_size)
		most = max_texture_size;
	int extra = most - vw;
	int l = room_l, r = room_r;
	if (l + r > extra) {
		l = min(room_l, extra / 2);
		r = min(room_r, extra - l);
		l = min(room_l, extra - r);
	}
	if (l < 1 || r < 1)
		return "the window is not wider than 4:3";
	*lpx = l;
	*rpx = r;
	return NULL;
}

// Drawable pixels into game units, at the view's scale across.
static float wide_units(int px)
{
	return sdl.viewport.w > 0 ? (float)px * sdl.w / sdl.viewport.w : 0.f;
}

// In the pass: through the whole frame (the wide transform, x from -left to sdl.w + right on the
// whole target) or through the middle (the game's transform on the view's columns, which cut what
// passes their edges).
static void wide_through(bool whole)
{
	wide.whole = whole;
	if (whole) {
		float W = sdl.w + wide.left + wide.right;
		world_view_transform[0][0] = 2.0f / W;
		world_view_transform[3][0] = 2.0f * wide.left / W - 1.0f;
		hd.vp[0] = 0;
		hd.vp[2] = hd.target.w;
	} else {
		world_view_transform[0][0] = 2.0f / sdl.w;
		world_view_transform[3][0] = -1.0f;
		hd.vp[0] = wide.lpx;
		hd.vp[2] = hd.target.w - wide.lpx - wide.rpx;
	}
	glViewport(hd.vp[0], hd.vp[1], hd.vp[2], hd.vp[3]);
}

void gfx_wide_through(bool whole)
{
	if (hd.in_pass && wide.pass && wide.whole != whole)
		wide_through(whole);
}

bool gfx_wide_pass(float *left, float *right)
{
	bool on = hd.in_pass && wide.pass;
	if (left)
		*left = on ? wide.left : 0.f;
	if (right)
		*right = on ? wide.right : 0.f;
	return on;
}

void gfx_wide_set(bool asked, float max_aspect, int fade_ms)
{
	wide.next_asked = asked;
	wide.next_max_aspect = max_aspect < 1.34f ? 1.34f : max_aspect > 3.f ? 3.f : max_aspect;
	wide.next_fade_ms = fade_ms < 0 ? 0 : fade_ms > 2000 ? 2000 : fade_ms;
}

const char *gfx_wide_plan(float *left, float *right)
{
	int l, r;
	const char *why = wide_plan(&l, &r);
	if (left)
		*left = wide_units(l);
	if (right)
		*right = wide_units(r);
	return why;
}

bool gfx_wide_3d_plan(int x, int w, float scale, int *left_px, int *right_px)
{
	int l, r;
	*left_px = *right_px = 0;
	// A view across the game's whole width, its picture drawn at scale (1 at the game's size).
	if (x != 0 || w != sdl.w || scale <= 0.f || wide_plan(&l, &r))
		return false;
	*left_px = (int)lroundf(wide_units(l) * scale);
	*right_px = (int)lroundf(wide_units(r) * scale);
	return *left_px > 0 || *right_px > 0;
}

bool gfx_wide_shown(float *left, float *right)
{
	if (left)
		*left = wide.shown ? wide_units(wide.shown_lpx) : 0.f;
	if (right)
		*right = wide.shown ? wide_units(wide.shown_rpx) : 0.f;
	return wide.shown;
}

void gfx_wide_stats(struct gfx_wide_stats *st)
{
	memset(st, 0, sizeof *st);
	st->asked = wide.asked;
	st->shown = wide.shown;
	st->left = wide.shown ? wide_units(wide.shown_lpx) : 0.f;
	st->right = wide.shown ? wide_units(wide.shown_rpx) : 0.f;
	if (wide.shown) {
		st->frame_w = sdl.viewport.w + wide.shown_lpx + wide.shown_rpx;
		st->frame_h = sdl.viewport.h;
	}
	st->why = wide.shown ? NULL : wide.why ? wide.why : "not asked";
	st->frames = wide.frames;
	st->fallbacks = wide.fallbacks;
}

GLfloat *gfx_view_transform(void)
{
	return world_view_transform[0];
}

// The fade ends: its picture let go.
static void wide_fade_stop(void)
{
	if (wide.fade.handle)
		glDeleteTextures(1, &wide.fade.handle);
	wide.fade.handle = 0;
	wide.fading = false;
}

// The last swap showed a wide frame that hd.target still holds and the next does not: its
// texture becomes the fade's (no copy), and the next pass makes a new one.
static void wide_keep_bands(void)
{
	if (!wide.shown)
		return;
	wide.shown = false;
	if (!hd.target.handle || (!hd.tgt_lpx && !hd.tgt_rpx) || wide.fade_ms <= 0)
		return;
	wide_fade_stop();
	wide.fade = hd.target;
	wide.fade_lpx = hd.tgt_lpx;
	wide.fade_rpx = hd.tgt_rpx;
	wide.fade_vx = sdl.viewport.x;
	wide.fade_vw = sdl.viewport.w;
	wide.fade_vh = sdl.viewport.h;
	wide.fade_for = wide.fade_ms;
	wide.fade_start = SDL_GetTicks64();
	wide.fading = true;
	memset(&hd.target, 0, sizeof hd.target);
	hd.tgt_lpx = hd.tgt_rpx = 0;
	hd.armed = false;
}

// On a window larger than the game's picture: nothing to gain at its size or below; at any size
// while the wide frame is drawn (2.87.0).
static bool hd_wanted(void)
{
	if (!hd.on || !sharp.on || hd.broken || sharp.broken || sdl.w <= 0 || sdl.h <= 0)
		return false;
	if (sdl.viewport.w > sdl.w || sdl.viewport.h > sdl.h)
		return true;
	int l, r;
	return wide.asked && !wide_plan(&l, &r);
}

// The HD frame's size this update, and its bands (0 when it is not wide).
static void hd_frame_size(int *w, int *h, int *lpx, int *rpx)
{
	*lpx = *rpx = 0;
	if (wide.asked)
		wide_plan(lpx, rpx);
	*w = sdl.viewport.w + *lpx + *rpx;
	*h = sdl.viewport.h;
}

bool gfx_hd_active(void)
{
	return hd_wanted();
}

// The text at 2x is drawn whenever the setting is on, at the game's size too: a text drawn before the
// window grows is then sharp at once (a picture's text is drawn once and shown for long).
static bool hd_text_wanted(void)
{
	return hd.on && sharp.on && !hd.broken && !sharp.broken;
}

bool gfx_hd_text_on(void)
{
	return hd_text_wanted();
}

void gfx_set_hd(bool on)
{
	if (hd.on != on)
		rq_log("HD mode (everything at the window's size): %s", on ? "on" : "off");
	if (on && !hd.on)
		hd.text_turns++;
	hd.on = on;
	// 2.91.6: the companions stay while the setting is off, so the text on the screen is sharp again
	// as soon as it is on. None is made then, and each goes with its texture or at a write into it.
	if (!on)
		hd.armed = false;
}

bool gfx_get_hd(void)
{
	return hd.on;
}

unsigned gfx_hd_text_turns(void)
{
	return hd.text_turns;
}

/* Text at a scale; see HD_TEXT_SCALE in `hd`. */

static struct texture *hd_comp_get(GLuint handle)
{
	return handle < hd.comp_n ? hd.comp[handle] : NULL;
}

bool gfx_hd_text_stale(struct texture *t, unsigned turns)
{
	return turns != hd.text_turns && hd_text_wanted() && !hd_comp_get(t->handle);
}

static void hd_comp_drop(GLuint handle, unsigned *why)
{
	struct texture *c = hd_comp_get(handle);
	if (!c)
		return;
	hd.comp[handle] = NULL;
	hd.comp_live--;
	hd.comp_px -= (uint64_t)c->w * c->h;
	if (hd.comp_pic[handle]) {
		hd.comp_pic[handle] = 0;
		hd.pic_live--;
		hd.pic_px -= (uint64_t)c->w * c->h;
	}
	if (why)
		(*why)++;
	gfx_delete_texture(c);
	free(c);
}

// Room in hd.comp and hd.comp_pic for a texture's handle.
static void hd_comp_room(GLuint handle)
{
	if (handle < hd.comp_n)
		return;
	unsigned n = hd.comp_n ? hd.comp_n : 1024;
	while (n <= handle)
		n *= 2;
	hd.comp = xrealloc(hd.comp, n * sizeof *hd.comp);
	memset(hd.comp + hd.comp_n, 0, (n - hd.comp_n) * sizeof *hd.comp);
	hd.comp_pic = xrealloc(hd.comp_pic, n);
	memset(hd.comp_pic + hd.comp_n, 0, n - hd.comp_n);
	hd.comp_n = n;
}

// The companion of t, its pixels t's enlarged; NULL for one too large or the main surface.
static struct texture *hd_comp_make(struct texture *t)
{
	int k = HD_TEXT_SCALE;
	if (!t->handle || t->handle == main_surface.handle || t->w <= 0 || t->h <= 0
			|| t->w * k > max_texture_size || t->h * k > max_texture_size) {
		hd.comp_refused++;
		return NULL;
	}
	// Past HD_COMP_CAP the text of a new picture stays at 1x (the trial's screens held about 10 MB).
	if ((hd.comp_px - hd.pic_px + (uint64_t)t->w * t->h * k * k) * 4 > HD_COMP_CAP) {
		hd.comp_refused++;
		if (!hd.comp_full++)
			rq_log("HD mode: the text at 2x reached %u MB; a new picture's text stays at 1x",
				(unsigned)(HD_COMP_CAP >> 20));
		return NULL;
	}
	hd_comp_room(t->handle);
	struct texture *c = xcalloc(1, sizeof *c);
	hd.depth++;
	gfx_init_texture_blank(c, t->w * k, t->h * k);
	GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
	if (scissor)
		glDisable(GL_SCISSOR_TEST);
	GLuint fbo = gfx_set_framebuffer(GL_DRAW_FRAMEBUFFER, c, 0, 0, c->w, c->h);
	mat4 wt = WORLD_TRANSFORM(t->w, t->h, 0, 0);
	mat4 vt = WV_TRANSFORM(t->w, t->h);
	struct gfx_render_job job = {
		.shader = &default_shader,
		.shape = GFX_RECTANGLE,
		.texture = t->handle,
		.world_transform = wt[0],
		.view_transform = vt[0],
		.data = t
	};
	// Bilinear by alpha: the pixels under the text, which a later blend reads, stay smooth.
	hd.force_sample = 1;
	glDisable(GL_BLEND);
	gfx_render(&job);
	glEnable(GL_BLEND);
	hd.force_sample = -1;
	gfx_reset_framebuffer(GL_DRAW_FRAMEBUFFER, fbo);
	if (scissor)
		glEnable(GL_SCISSOR_TEST);
	hd.depth--;
	hd.comp[t->handle] = c;
	hd.comp_live++;
	hd.comp_made++;
	hd.comp_px += (uint64_t)c->w * c->h;
	return c;
}

// A mod's picture at 2x being uploaded into t (rq_image_big_for): t's companion from its pixels.
// Past HD_PIC_CAP, or on a texture too large, the picture is drawn at 1x only.
static void hd_attach_big(struct texture *t, const void *pixels)
{
	int k = HD_TEXT_SCALE;
	if (!pixels || hd.depth || !hd_text_wanted() || !rq_image_has_big() || !t->handle)
		return;
	const void *big = rq_image_big_for(pixels, t->w, t->h);
	if (!big || t->w * k > max_texture_size || t->h * k > max_texture_size)
		return;
	uint64_t px = (uint64_t)t->w * t->h * k * k;
	hd_comp_drop(t->handle, NULL);
	if ((hd.pic_px + px) * 4 > HD_PIC_CAP) {
		if (!hd.pic_full++)
			rq_log("HD mode: the pictures at 2x reached %u MB; a new one is drawn at 1x",
				(unsigned)(HD_PIC_CAP >> 20));
		return;
	}
	hd_comp_room(t->handle);
	struct texture *c = xcalloc(1, sizeof *c);
	hd.depth++;
	gfx_init_texture_with_pixels(c, t->w * k, t->h * k, (void *)big);
	hd.depth--;
	glBindTexture(GL_TEXTURE_2D, t->handle);
	hd.comp[t->handle] = c;
	hd.comp_pic[t->handle] = 1;
	hd.comp_live++;
	hd.comp_px += px;
	hd.pic_live++;
	hd.pic_made++;
	hd.pic_px += px;
}

struct texture *gfx_hd_text_begin(struct texture *dst, int *scale)
{
	if (!hd_text_wanted() || hd.depth || !dst)
		return NULL;
	struct texture *c = hd_comp_get(dst->handle);
	if (!c && !(c = hd_comp_make(dst)))
		return NULL;
	hd.depth++;
	hd.text_runs++;
	*scale = HD_TEXT_SCALE;
	return c;
}

void gfx_hd_text_end(struct texture *c)
{
	if (c)
		hd.depth--;
}

bool gfx_hd_mirror_begin(struct texture *dst, struct texture *src, bool allowed,
		struct texture **hd_dst, unsigned *hd_src, int *scale)
{
	if (!dst || !hd.comp_live || hd.depth || !hd_text_wanted())
		return false;
	struct texture *cd = hd_comp_get(dst->handle);
	struct texture *cs = src ? hd_comp_get(src->handle) : NULL;
	if ((!cd && !cs) || !allowed)
		return false;
	if (!cd && !(cd = hd_comp_make(dst)))
		return false;
	if (src && src->handle == dst->handle)
		cs = cd;
	*hd_dst = cd;
	*hd_src = cs ? cs->handle : src ? src->handle : 0;
	*scale = HD_TEXT_SCALE;
	hd.depth++;
	hd.mirrors++;
	return true;
}

// The largest picture made smaller that gets a companion of its own, in pixels: the faces (98 by
// 116 and less) and the lists' thumbnails, not a zoom's pictures, one for each frame it draws.
#define HD_REDUCE_MOST (256 * 256)

struct texture *gfx_hd_reduce_begin(struct texture *dst, struct texture *src, unsigned *hd_src,
		int *src_scale, int *dst_scale)
{
	if (!dst || !src || hd.depth || !hd_text_wanted())
		return NULL;
	struct texture *cd = hd_comp_get(dst->handle);
	struct texture *cs = hd_comp_get(src->handle);
	if (!cd && !cs && dst->w * dst->h > HD_REDUCE_MOST)
		return NULL;
	if (!cd && !(cd = hd_comp_make(dst)))
		return NULL;
	*hd_src = cs ? cs->handle : src->handle;
	*src_scale = cs ? HD_TEXT_SCALE : 1;
	*dst_scale = HD_TEXT_SCALE;
	hd.depth++;
	hd.mirrors++;
	return cd;
}

void gfx_hd_mirror_end(bool mirrored)
{
	if (mirrored)
		hd.depth--;
}

struct texture *gfx_hd_companion(struct texture *t)
{
	// 2.87.0: a pass that does not enlarge (the wide frame at the game's size or below) samples the
	// picture itself.
	return hd.in_pass && hd.up && t ? hd_comp_get(t->handle) : NULL;
}

float gfx_hd_area_scale(void)
{
	return hd.area_scale;
}

void gfx_hd_set_area_scale(float s)
{
	hd.area_scale = s;
}

// Every ten seconds, when they changed.
static void hd_comp_log(void)
{
	uint64_t now = SDL_GetTicks64();
	if (now - hd.last_log < 10000)
		return;
	hd.last_log = now;
	uint64_t sum = hd.comp_made + hd.comp_refused + hd.drop_write + hd.drop_upload + hd.drop_delete
		+ hd.mirrors + hd.text_runs + hd.pic_made + hd.pic_full;
	if (sum == hd.logged_sum)
		return;
	hd.logged_sum = sum;
	unsigned glyphs, resets;
	double glyph_mb;
	gfx_text_hd_stats(&glyphs, &glyph_mb, &resets);
	rq_log("HD mode: text at %dx: %u pictures (%.1f MB), %u made, %u refused (%u by memory); dropped "
		"%u by a write, %u by an upload, %u deleted; %llu drawings mirrored, %llu "
		"texts drawn; %u glyphs (%.1f MB, let go %u times); mods' pictures at 2x: %u (%.1f MB), %u "
		"made, %u at 1x by memory", HD_TEXT_SCALE, hd.comp_live - hd.pic_live,
		(hd.comp_px - hd.pic_px) * 4 / 1048576.0, hd.comp_made, hd.comp_refused, hd.comp_full,
		hd.drop_write, hd.drop_upload, hd.drop_delete, (unsigned long long)hd.mirrors,
		(unsigned long long)hd.text_runs, glyphs, glyph_mb, resets, hd.pic_live,
		hd.pic_px * 4 / 1048576.0, hd.pic_made, hd.pic_full);
}

void gfx_hd_stats(struct gfx_hd_stats *st)
{
	memset(st, 0, sizeof *st);
	st->on = hd.on && sharp.on && !hd.broken && !sharp.broken;
	st->shown = hd.shown;
	st->frames = hd.frames;
	st->swaps_hd = hd.swaps_hd;
	st->swaps_1x = hd.swaps_1x;
	st->pass_ms = hd.pass_ms;
	st->companions = hd.comp_live - hd.pic_live;
	st->companion_mb = (hd.comp_px - hd.pic_px) * 4 / 1048576.0;
	st->pictures = hd.pic_live;
	st->picture_mb = hd.pic_px * 4 / 1048576.0;
	unsigned resets;
	gfx_text_hd_stats(&st->glyphs, &st->glyph_mb, &resets);
	st->texts = hd.text_runs;
	st->mirrors = hd.mirrors;
}

bool gfx_hd_in_pass(void)
{
	return hd.in_pass;
}

static void hd_fail(const char *what)
{
	WARNING("HD mode: %s; the 1x frame is shown", what);
	rq_log("HD mode: %s; the 1x frame is shown", what);
	hd.broken = true;
	hd.armed = false;
}

bool gfx_hd_begin(void *key)
{
	if (!hd_wanted())
		return false;
	int w, h, lpx, rpx;
	hd_frame_size(&w, &h, &lpx, &rpx);
	if (w <= 0 || h <= 0 || w > max_texture_size || h > max_texture_size)
		return false;
	// 2.87.0: the last wide frame's bands kept for their fade before hd.target is drawn otherwise;
	// a wide frame again ends the fade.
	if (!lpx && !rpx)
		wide_keep_bands();
	else
		wide_fade_stop();
	if (!hd.target.handle || hd.target.w != w || hd.target.h != h) {
		if (!make_texture(&hd.target, w, h, GL_RGB8, GL_UNSIGNED_BYTE)) {
			hd_fail("no picture at the window's size");
			return false;
		}
		glBindFramebuffer(GL_FRAMEBUFFER, main_surface_fb);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, hd.target.handle, 0);
		GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
		attach_main_surface();
		if (status != GL_FRAMEBUFFER_COMPLETE) {
			hd_fail("its picture cannot be drawn into");
			return false;
		}
		if (lpx || rpx)
			rq_log("HD mode: the wide frame at %dx%d (scale %.3f), the game's picture at %d to %d",
				w, h, (float)h / sdl.h, lpx, lpx + sdl.viewport.w);
		else
			rq_log("HD mode: the frame at %dx%d (scale %.3f)", w, h, (float)w / sdl.w);
	}
	glBindFramebuffer(GL_FRAMEBUFFER, main_surface_fb);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, hd.target.handle, 0);
	hd.vp[0] = hd.vp[1] = 0;
	hd.vp[2] = w;
	hd.vp[3] = h;
	glViewport(0, 0, w, h);
	hd.in_pass = true;
	hd.key = key;
	hd.drew_3d = false;
	// Text at 2x and bicubic only where the pass enlarges (the wide frame draws at any scale).
	hd.up = sdl.viewport.w > sdl.w || sdl.viewport.h > sdl.h;
	hd.tgt_lpx = lpx;
	hd.tgt_rpx = rpx;
	wide.pass = lpx || rpx;
	if (wide.pass) {
		wide.lpx = lpx;
		wide.rpx = rpx;
		wide.left = wide_units(lpx);
		wide.right = wide_units(rpx);
		// Drawn through the whole frame until the scene draws its sprites through the middle.
		wide_through(true);
	}
	hd.pass_start = SDL_GetPerformanceCounter();
	return true;
}

void gfx_hd_end(bool ok)
{
	bool was_wide = wide.pass;
	attach_main_surface();
	hd.armed = ok;
	if (ok) {
		double ms = (double)(SDL_GetPerformanceCounter() - hd.pass_start) * 1000.0
			/ (double)SDL_GetPerformanceFrequency();
		hd.pass_ms = hd.frames ? hd.pass_ms * 0.9 + ms * 0.1 : ms;
		hd.frames++;
		if (was_wide)
			wide.frames++;
	}
}

struct texture *gfx_hd_3d_picture(void *key, int x, int w, int h, int *left_px, int *right_px)
{
	*left_px = *right_px = 0;
	if (!hd.in_pass || !key || key != hd.key || !sharp.on || sharp.broken || !sharp.target.handle
			|| w <= 0 || h <= 0)
		return NULL;
	// The picture RE_render drew this update: at the 3D's scale as before, or the wide frame's with
	// its bands (gfx_wide_3d_plan); one that does not fit this pass is not drawn at the window's
	// size (the sprite's own picture is).
	float s = gfx_sharp_3d_scale();
	int l = 0, r = 0;
	if (wide.pass)
		gfx_wide_3d_plan(x, w, s, &l, &r);
	if (sharp.target.w != (int)lroundf(w * s) + l + r || sharp.target.h != (int)lroundf(h * s))
		return NULL;
	hd.drew_3d = true;
	*left_px = l;
	*right_px = r;
	return &sharp.target;
}

// HD mode wants the scene drawn again: its frame is not the scene last drawn at the window's size;
// 2.87.0: or the wide frame's asks changed, or its bands are fading.
bool gfx_hd_wants_frame(void)
{
	if (wide.fading || wide.redraw)
		return true;
	if (!hd_wanted())
		return false;
	int w, h, l, r;
	hd_frame_size(&w, &h, &l, &r);
	return !hd.armed || hd.target.w != w || hd.target.h != h || hd.tgt_lpx != l;
}

// The HD frame when it holds the scene last drawn, at this update's frame size; else NULL.
struct texture *gfx_hd_frame(void)
{
	if (!hd_wanted() || !hd.armed)
		return NULL;
	int w, h, l, r;
	hd_frame_size(&w, &h, &l, &r);
	if (hd.target.w != w || hd.target.h != h || hd.tgt_lpx != l)
		return NULL;
	return &hd.target;
}

bool gfx_hd_copy_frame(struct texture *dst)
{
	// 2.87.0: a transition from the wide frame starts from its middle, the view's size: the
	// transition is drawn there, and the bands fade (wide_keep_bands).
	struct texture *f = &hd.target;
	int vw = sdl.viewport.w, vh = sdl.viewport.h;
	bool wide_mid = hd_wanted() && hd.armed && (hd.tgt_lpx || hd.tgt_rpx) && f->h == vh
		&& f->w == vw + hd.tgt_lpx + hd.tgt_rpx;
	if (wide_mid) {
		gfx_init_texture_blank(dst, vw, vh);
		gfx_copy(dst, 0, 0, f, hd.tgt_lpx, 0, vw, vh);
		return true;
	}
	f = gfx_hd_frame();
	if (!f)
		return false;
	gfx_init_texture_blank(dst, f->w, f->h);
	gfx_copy(dst, 0, 0, f, 0, 0, f->w, f->h);
	return true;
}

void gfx_hd_set_view(struct texture *t)
{
	hd.view = t;
}

void gfx_hd_rect(int *x, int *y, int *w, int *h)
{
	if (!hd.in_pass || sdl.w <= 0 || sdl.h <= 0)
		return;
	// 2.87.0: in the wide frame the game's x 0 is at the left band's width.
	int lpx = hd.tgt_lpx;
	float sx = (float)(hd.target.w - hd.tgt_lpx - hd.tgt_rpx) / sdl.w, sy = (float)hd.target.h / sdl.h;
	int x0 = lpx + (int)floorf(*x * sx), y0 = (int)floorf(*y * sy);
	int x1 = lpx + (int)ceilf((*x + *w) * sx), y1 = (int)ceilf((*y + *h) * sy);
	*x = x0;
	*y = y0;
	*w = x1 - x0;
	*h = y1 - y0;
}

void gfx_window_info(struct gfx_window_info *info)
{
	memset(info, 0, sizeof *info);
	if (!sdl.window)
		return;
	SDL_GetWindowSize(sdl.window, &info->w, &info->h);
	SDL_GL_GetDrawableSize(sdl.window, &info->px_w, &info->px_h);
	info->view_x = sdl.viewport.x;
	info->view_y = sdl.viewport.y;
	info->view_w = sdl.viewport.w;
	info->view_h = sdl.viewport.h;
	info->fullscreen = gfx_is_fullscreen();
	info->sharp_3d = sharp.on && !sharp.broken;
	// HD mode shows the 3D at the window's size inside its frame, not by 2.67.0's layers.
	info->sharp_3d_shown = hd.shown ? hd.shown_3d : sharp.shown;
	if (info->sharp_3d_shown) {
		info->sharp_3d_w = sharp.target.w;
		info->sharp_3d_h = sharp.target.h;
	}
	info->hd = info->sharp_3d && hd.on && !hd.broken;
	info->hd_shown = hd.shown;
	if (hd.shown) {
		info->hd_w = hd.target.w;
		info->hd_h = hd.target.h;
	}
	// 2.87.0: the wide frame.
	info->wide = wide.shown;
	info->wide_asked = wide.asked;
	info->wide_why = wide.shown ? NULL : wide.why ? wide.why : "not asked";
	info->wide_left = wide.shown ? wide_units(wide.shown_lpx) : 0.f;
	info->wide_right = wide.shown ? wide_units(wide.shown_rpx) : 0.f;
}

// The window's size in points, out of full screen; the view is fitted again at the size event.
bool gfx_set_window_size(int w, int h)
{
	if (!sdl.window || w < 64 || h < 48 || w > 16384 || h > 16384)
		return false;
	if (gfx_is_fullscreen())
		gfx_set_fullscreen(false);
	SDL_RestoreWindow(sdl.window);
	SDL_SetWindowSize(sdl.window, w, h);
	gfx_update_screen_scale();
	return true;
}

/* The window's name: a mod's (UTF-8, at most 255 bytes), or NULL or "" for the game's. */
void gfx_set_window_name(const char *utf8)
{
	snprintf(window_name, sizeof window_name, "%s", utf8 ? utf8 : "");
	if (sdl.window)
		set_window_title();
}

/* The name the window shows, the mod's or the game's, in UTF-8. */
void gfx_window_name(char *buf, size_t n)
{
	if (!buf || !n)
		return;
	if (window_name[0]) {
		snprintf(buf, n, "%s", window_name);
	} else {
		char *game_name = config.game_name ? sjis2utf(config.game_name, 0) : NULL;
		snprintf(buf, n, "%s", game_name ? game_name : "");
		free(game_name);
	}
}

// The viewport of the window's back buffer, as drawn, saved as a PNG (rows top first); 2.87.0: the
// whole frame while the wide frame shows or its bands fade.
int gfx_save_window(const char *path)
{
	int x = sdl.viewport.x, w = sdl.viewport.w, h = sdl.viewport.h;
	if (wide.shot_w > 0 && wide.shot_x >= 0 && wide.shot_x + wide.shot_w <= drawable_w) {
		x = wide.shot_x;
		w = wide.shot_w;
	}
	if (w <= 0 || h <= 0)
		return 0;
	uint8_t *pixels = xmalloc((size_t)w * h * 4);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(x, sdl.viewport.y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, main_surface_fb);
	// The window's alpha is not the picture's: opaque, as shown (the writer writes RGBA).
	for (size_t i = 3; i < (size_t)w * h * 4; i += 4)
		pixels[i] = 255;
	uint8_t *row = xmalloc((size_t)w * 4);
	for (int y = 0; y < h / 2; y++) {
		uint8_t *a = pixels + (size_t)y * w * 4, *b = pixels + (size_t)(h - 1 - y) * w * 4;
		memcpy(row, a, (size_t)w * 4);
		memcpy(a, b, (size_t)w * 4);
		memcpy(b, row, (size_t)w * 4);
	}
	free(row);
	struct cg cg = {
		.type = ALCG_UNKNOWN,
		.metrics = {
			.w = w,
			.h = h,
			.bpp = 24,
			.has_pixel = true,
			.has_alpha = false,
			.pixel_pitch = w * 3,
			.alpha_pitch = 1
		},
		.pixels = pixels
	};
	FILE *fp = file_open_utf8(path, "wb");
	if (!fp) {
		WARNING("Failed to open %s: %s", display_utf0(path), strerror(errno));
		free(pixels);
		return 0;
	}
	int r = cg_write(&cg, ALCG_PNG, fp);
	fclose(fp);
	free(pixels);
	return r;
}

static mat4 present_wv = MAT4(
	2,  0, 0, -1,
	0, -2, 0,  1,
	0,  0, 1,  0,
	0,  0, 0,  1);

// The 1x frame in the window: the game's picture, or the view set, through the filter chosen; the 3D
// at the window's size when its layers are armed.
static void present_1x(void)
{
	int type = scaling_type;
	// FSR 1 (2.68.0) only enlarges; a smaller window, or FSR failing, is drawn with Lanczos.
	if (type == GFX_SCALE_FSR && !fsr_usable(view->w, view->h))
		type = GFX_SCALE_LANCZOS;
	// The 3D at the window's size (2.67.0): the frame's two layers and the view's own picture.
	bool layered = sharp.armed && sharp.on && view == &main_surface;
	struct layered_shader *ls = layered ? layered_for(type) : NULL;
	if (type == GFX_SCALE_FSR) {
		// EASU first, into pictures at the window's view size.
		bool ok = ls
			? fsr_enlarge(0, &sharp.layer[0], GL_RGBA16F) && fsr_enlarge(1, &sharp.layer[1], GL_RGBA16F)
			: fsr_enlarge(0, view, GL_RGBA8);
		if (!ok) {
			type = GFX_SCALE_LANCZOS;
			ls = layered ? layered_for(type) : NULL;
		} else if (fsr.logged_w != sdl.viewport.w || fsr.logged_h != sdl.viewport.h) {
			rq_log("Magnification FSR 1: %dx%d to %dx%d", view->w, view->h, sdl.viewport.w, sdl.viewport.h);
			fsr.logged_w = sdl.viewport.w;
			fsr.logged_h = sdl.viewport.h;
		}
	}
	struct shader *present = &default_shader;
	GLint mag = GL_LINEAR, minf = GL_LINEAR;
	switch (type) {
	case GFX_SCALE_NEAREST:
		mag = GL_NEAREST;
		minf = GL_NEAREST;
		break;
	case GFX_SCALE_BICUBIC:
		present = &present_bicubic;
		break;
	case GFX_SCALE_LANCZOS:
		present = &present_lanczos;
		break;
	case GFX_SCALE_XBRZ:
		present = &present_xbrz;
		mag = GL_NEAREST;
		minf = GL_NEAREST;
		break;
	case GFX_SCALE_FSR:
		present = &fsr.rcas;
		mag = GL_NEAREST;
		minf = GL_NEAREST;
		break;
	default:
		break;
	}

	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glViewport(sdl.viewport.x, sdl.viewport.y, sdl.viewport.w, sdl.viewport.h);
	gfx_clear();

	glBindTexture(GL_TEXTURE_2D, view->handle);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mag);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minf);
	sharp.shown = ls != NULL;
	if (ls && type == GFX_SCALE_FSR) {
		draw_layered(ls, &fsr.up[0], &fsr.up[1], sharp.target.handle, GL_NEAREST, mw_transform[0],
			present_wv[0]);
	} else if (ls) {
		draw_layered(ls, &sharp.layer[0], &sharp.layer[1], sharp.target.handle, mag, mw_transform[0],
			present_wv[0]);
	} else {
		struct texture *shown = type == GFX_SCALE_FSR ? &fsr.up[0] : view;
		struct gfx_render_job job = {
			.shader = present,
			.shape = GFX_RECTANGLE,
			.texture = shown->handle,
			.world_transform = mw_transform[0],
			.view_transform = present_wv[0],
			.data = shown
		};
		gfx_render(&job);
	}
}

// HD mode: why this swap does not show the HD frame, or NULL when it does.
static const char *hd_not_shown_reason(void)
{
	if (view != &main_surface) {
		if (hd.view && hd.view->handle && hd.view->w == sdl.viewport.w && hd.view->h == sdl.viewport.h)
			return NULL;
		return "a transition";
	}
	if (!hd.armed)
		return hd.frames ? "the scene drawn outside the frame" : "no HD frame yet";
	int w, h, l, r;
	hd_frame_size(&w, &h, &l, &r);
	if (hd.target.w != w || hd.target.h != h || hd.tgt_lpx != l)
		return "the window's size changed";
	return NULL;
}

// HD mode: the HD frame (or a transition drawn at the window's size) one pixel to one in the
// window's view; 2.87.0: the wide frame over the view and its bands.
static void present_hd(void)
{
	struct texture *t = view != &main_surface ? hd.view : &hd.target;
	int lpx = t == &hd.target ? hd.tgt_lpx : 0;
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glViewport(sdl.viewport.x - lpx, sdl.viewport.y, lpx ? t->w : sdl.viewport.w, sdl.viewport.h);
	gfx_clear();
	glBindTexture(GL_TEXTURE_2D, t->handle);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	// The screen's shake moves the frame by its game pixels: over a wide frame, a smaller part of it.
	mat4 shake = GLM_MAT4_IDENTITY_INIT;
	if (lpx && (view_off_x || view_off_y)) {
		float units = sdl.w + wide_units(hd.tgt_lpx) + wide_units(hd.tgt_rpx);
		glm_translate(shake, (vec3){ view_off_x / units, (float)view_off_y / config.view_height, 0 });
	}
	struct gfx_render_job job = {
		.shader = &default_shader,
		.shape = GFX_RECTANGLE,
		.texture = t->handle,
		.world_transform = lpx ? shake[0] : mw_transform[0],
		.view_transform = present_wv[0],
		.data = t
	};
	glDisable(GL_BLEND);
	gfx_render(&job);
	glEnable(GL_BLEND);
}

// 2.87.0: the last wide frame's bands, dimming to black over the fade, beside what the swap shows
// (see `wide`). A window of another size since ends the fade.
static void wide_draw_fade(void)
{
	if (!wide.fading)
		return;
	uint64_t since = SDL_GetTicks64() - wide.fade_start;
	float a = wide.fade_for > 0 ? 1.f - (float)since / wide.fade_for : 0.f;
	if (a <= 0.f || !wide.fade.handle || wide.fade_vx != sdl.viewport.x || wide.fade_vw != sdl.viewport.w
			|| wide.fade_vh != sdl.viewport.h || wide.fade.h != sdl.viewport.h) {
		wide_fade_stop();
		return;
	}
	int x0 = sdl.viewport.x - wide.fade_lpx, y = sdl.viewport.y, h = sdl.viewport.h;
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glViewport(x0, y, wide.fade.w, h);
	glBindTexture(GL_TEXTURE_2D, wide.fade.handle);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	struct gfx_render_job job = {
		.shader = &default_shader,
		.shape = GFX_RECTANGLE,
		.texture = wide.fade.handle,
		.world_transform = identity_transform[0],
		.view_transform = present_wv[0],
		.data = &wide.fade
	};
	// Its colour times a, over nothing: the bands go to black.
	GLint src_rgb, dst_rgb, src_a, dst_a;
	glGetIntegerv(GL_BLEND_SRC_RGB, &src_rgb);
	glGetIntegerv(GL_BLEND_DST_RGB, &dst_rgb);
	glGetIntegerv(GL_BLEND_SRC_ALPHA, &src_a);
	glGetIntegerv(GL_BLEND_DST_ALPHA, &dst_a);
	glEnable(GL_BLEND);
	glBlendColor(0.f, 0.f, 0.f, a);
	glBlendFunc(GL_CONSTANT_ALPHA, GL_ZERO);
	glEnable(GL_SCISSOR_TEST);
	glScissor(x0, y, wide.fade_lpx, h);
	gfx_render(&job);
	glScissor(sdl.viewport.x + sdl.viewport.w, y, wide.fade_rpx, h);
	gfx_render(&job);
	glDisable(GL_SCISSOR_TEST);
	glBlendFuncSeparate(src_rgb, dst_rgb, src_a, dst_a);
}

// 2.87.0: what the swap showed of the wide frame: the counts, why not while asked, the log on a
// change (the first 200).
static void wide_note_swap(bool shown)
{
	const char *why = NULL;
	if (shown) {
		wide.shown_lpx = hd.tgt_lpx;
		wide.shown_rpx = hd.tgt_rpx;
	} else if (wide.asked) {
		int l, r;
		why = wide_plan(&l, &r);
		if (!why)
			why = hd_not_shown_reason();
		if (!why)
			why = "the frame was not drawn";
		wide.fallbacks++;
	}
	wide.shown = shown;
	wide.why = why;
	int w = shown ? hd.target.w : 0, h = shown ? hd.target.h : 0;
	if ((shown || wide.asked || wide.logged_w) && (w != wide.logged_w || h != wide.logged_h
			|| why != wide.logged_why) && wide.logged < 200) {
		wide.logged++;
		if (shown)
			rq_log("Wide frame: %dx%d, bands of %.2f and %.2f game units", w, h,
				wide_units(hd.tgt_lpx), wide_units(hd.tgt_rpx));
		else
			rq_log("Wide frame: not shown (%s)", why ? why : "not asked");
	}
	wide.logged_w = w;
	wide.logged_h = h;
	wide.logged_why = why;
}

// HD mode: a stretch of the 1x frame is logged when it ends, with its reason, swaps and length (the
// first 100; the counts go on in rq.debug.stats).
static void hd_note_swap(bool shown, const char *reason)
{
	uint64_t now = SDL_GetTicks64();
	if (shown) {
		hd.swaps_hd++;
		if (hd.stretch_swaps) {
			if (hd.stretches_logged < 100) {
				hd.stretches_logged++;
				rq_log("HD mode: the 1x frame for %u swaps, %llu ms (%s); the HD frame again",
					hd.stretch_swaps, (unsigned long long)(now - hd.stretch_start),
					hd.stretch_reason);
			}
			hd.stretch_swaps = 0;
		}
	} else {
		hd.swaps_1x++;
		if (!hd.stretch_swaps || hd.stretch_reason != reason) {
			if (hd.stretch_swaps && hd.stretches_logged < 100) {
				hd.stretches_logged++;
				rq_log("HD mode: the 1x frame for %u swaps, %llu ms (%s)", hd.stretch_swaps,
					(unsigned long long)(now - hd.stretch_start), hd.stretch_reason);
			}
			hd.stretch_start = now;
			hd.stretch_reason = reason;
			hd.stretch_swaps = 0;
		}
		hd.stretch_swaps++;
	}
	hd.shown = shown;
	hd.shown_3d = shown && hd.drew_3d;
}

void gfx_swap(void)
{
	// A move to a monitor of another scale changes the drawable's pixels while the window keeps
	// its size in points, which may send no size event.
	int dw, dh;
	SDL_GL_GetDrawableSize(sdl.window, &dw, &dh);
	if (dw != drawable_w || dh != drawable_h)
		gfx_update_screen_scale();

	// HD mode: its frame when it holds this update's scene, else the 1x frame (one test when off).
	bool wide_now = false;
	if (hd_wanted()) {
		const char *not_hd = hd_not_shown_reason();
		wide_now = !not_hd && view == &main_surface && (hd.tgt_lpx || hd.tgt_rpx);
		// 2.87.0: the last wide frame's bands kept for their fade when this swap shows none.
		if (!wide_now)
			wide_keep_bands();
		if (!not_hd)
			present_hd();
		else
			present_1x();
		hd_note_swap(!not_hd, not_hd);
		hd_comp_log();
	} else {
		wide_keep_bands();
		present_1x();
		hd.shown = hd.shown_3d = false;
	}
	// 2.87.0: the wide frame's fading bands; what the swap drew, for a shot of the window.
	if (wide_now)
		wide_fade_stop();
	wide_draw_fade();
	if (wide_now) {
		wide.shot_x = sdl.viewport.x - hd.tgt_lpx;
		wide.shot_w = hd.target.w;
	} else if (wide.fading) {
		wide.shot_x = sdl.viewport.x - wide.fade_lpx;
		wide.shot_w = wide.fade.w;
	} else {
		wide.shot_x = sdl.viewport.x;
		wide.shot_w = sdl.viewport.w;
	}
	wide_note_swap(wide_now);
	wide.redraw = false;
#ifdef RQ_MODLOADER
	rq_ui_before_swap();
#endif

	uint64_t swap0 = SDL_GetPerformanceCounter();
	rq_prof_begin(RQ_PROF_SWAP);
	SDL_GL_SwapWindow(sdl.window);
	rq_prof_end(RQ_PROF_SWAP);
	uint64_t swap1 = SDL_GetPerformanceCounter();
	glBindFramebuffer(GL_FRAMEBUFFER, main_surface_fb);
	glViewport(0, 0, sdl.w, sdl.h);

	gfx_update_frame_rate_counter();
	rq_prof_frame();
#ifdef RQ_MODLOADER
	rq_debug_on_present(swap0, swap1);
	rq_ui_on_present();
	rq_discord_tick();
#endif
}

void gfx_set_view(struct texture *t)
{
	view = t;
}

void gfx_reset_view(void)
{
	view = &main_surface;
}

/*
 * Set up mandatory shader arguments.
 */
void gfx_prepare_job(struct gfx_render_job *job)
{
	glUseProgram(job->shader->program);

	glUniformMatrix4fv(job->shader->world_transform, 1, GL_FALSE, job->world_transform);
	glUniformMatrix4fv(job->shader->view_transform, 1, GL_FALSE, job->view_transform);

	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, job->texture);
	glUniform1i(job->shader->texture, 0);
	// HD mode: the pictures enlarged with bicubic in the HD pass only; everything else samples as
	// before. 2.87.0: a wide frame at the game's size or below samples them bilinear by alpha.
	if (job->shader->hd_sample1)
		glUniform1i(job->shader->hd_sample1 - 1, hd.force_sample >= 0 ? hd.force_sample
			: hd.in_pass ? (hd.up ? 2 : 1) : 0);

	if (job->shader->prepare)
		job->shader->prepare(job, job->data);
}

/*
 * Execute a render job set up previously with gfx_prepare_job.
 */
void gfx_run_job(struct gfx_render_job *job)
{
	glBindVertexArray(sdl.gl.vao);
	glEnableVertexAttribArray(job->shader->vertex_pos);
	glEnableVertexAttribArray(job->shader->vertex_uv);

	glBindBuffer(GL_ARRAY_BUFFER, job->shape == GFX_QUADRILATERAL ? sdl.gl.quad_vbo : sdl.gl.vbo);
	glVertexAttribPointer(job->shader->vertex_pos, 4, GL_FLOAT, GL_FALSE, sizeof(struct gfx_vertex), NULL);
	glVertexAttribPointer(job->shader->vertex_uv, 2, GL_FLOAT, GL_FALSE, sizeof(struct gfx_vertex), (void*)offsetof(struct gfx_vertex, u));

	switch (job->shape) {
	case GFX_RECTANGLE:
	case GFX_QUADRILATERAL:
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sdl.gl.rect_ibo);
		glDrawElements(GL_TRIANGLE_FAN, 4, GL_UNSIGNED_INT, NULL);
#ifdef RQ_MODLOADER
		rq_debug_add_verts(4);
#endif
		break;
	case GFX_LINE:
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sdl.gl.line_ibo);
		glDrawElements(GL_LINES, 2, GL_UNSIGNED_INT, NULL);
#ifdef RQ_MODLOADER
		rq_debug_add_verts(2);
#endif
		break;
	}

	glDisableVertexAttribArray(job->shader->vertex_pos);
	glDisableVertexAttribArray(job->shader->vertex_uv);
	glBindVertexArray(0);
	glUseProgram(0);
}

void gfx_render(struct gfx_render_job *job)
{
	if (!job->shader) {
		job->shader = &default_shader;
		gfx_prepare_job(job);
		gfx_run_job(job);
		job->shader = NULL;
	} else {
		gfx_prepare_job(job);
		gfx_run_job(job);
	}
}

void _gfx_render_texture(struct shader *s, struct texture *t, Rectangle *r, void *data)
{
	if (!t->handle) {
		WARNING("Attempted to render uninitialized texture");
		return;
	}

	mat4 world_transform = WORLD_TRANSFORM(t->w, t->h, r ? r->x : 0, r ? r->y : 0);

	// HD mode: in the HD pass a texture's text at its scale, over the texture's own size.
	struct texture *c = gfx_hd_companion(t);
	struct gfx_render_job job = {
		.shader = s,
		.shape = GFX_RECTANGLE,
		.texture = c ? c->handle : t->handle,
		.world_transform = world_transform[0],
		.view_transform = world_view_transform[0],
		.data = data
	};
	if (c)
		hd.area_scale = (float)c->w / t->w;
	gfx_render(&job);
	hd.area_scale = 1.f;
}

void gfx_render_texture(struct texture *t, Rectangle *r)
{
	_gfx_render_texture(&default_shader, t, r, t);
}

void gfx_render_quadrilateral(struct texture *t, struct gfx_vertex vertices[4])
{
	gfx_render_quadrilateral_with(&default_shader, t, vertices, t);
}

void gfx_render_quadrilateral_with(struct shader *s, struct texture *t, struct gfx_vertex vertices[4], void *data)
{
	if (!t->handle) {
		WARNING("Attempted to render uninitialized texture");
		return;
	}

	// Normalize the texture coordinates to [0, 1]
	struct gfx_vertex buf[4];
	memcpy(buf, vertices, sizeof(struct gfx_vertex) * 4);
	for (int i = 0; i < 4; i++) {
		buf[i].u /= t->w;
		buf[i].v /= t->h;
	}

	glBindBuffer(GL_ARRAY_BUFFER, sdl.gl.quad_vbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof(buf), buf, GL_DYNAMIC_DRAW);

	mat4 world_transform = GLM_MAT4_IDENTITY_INIT;
	// HD mode: the coordinates are normalized, so a companion takes them as they are; a shader's
	// texel rectangle takes its scale (rq.sprite's).
	struct texture *c = gfx_hd_companion(t);
	struct gfx_render_job job = {
		.shader = s,
		.shape = GFX_QUADRILATERAL,
		.texture = c ? c->handle : t->handle,
		.world_transform = world_transform[0],
		.view_transform = world_view_transform[0],
		.data = data
	};
	if (c)
		hd.area_scale = (float)c->w / t->w;
	gfx_render(&job);
	hd.area_scale = 1.f;
}

/*
 * Texture recycling.
 *
 * Creating a GL texture costs ~0.25 ms of driver time whatever its size, and
 * the UI (Party table, shops, quest list) creates and deletes hundreds of
 * small sprite textures in one frame. Deleted RGBA textures of up to
 * TEX_POOL_MAX_SIDE are kept here and handed back to a later request for the
 * same size, which only needs a glTexSubImage2D. Set XSYS4_NO_TEXPOOL to turn
 * it off.
 *
 * tex_flags is indexed by GL handle: TEXF_RGBA marks textures that are safe
 * to recycle (RGBA, default parameters), TEXF_FB_OK marks textures already
 * validated as a framebuffer attachment.
 */
#define TEX_POOL_MAX 2048
#define TEX_POOL_MAX_PX 12000000.0
#define TEX_POOL_MAX_SIDE 512
#define TEXF_RGBA 1
#define TEXF_FB_OK 2

static struct {
	GLuint handle;
	int w, h;
} tex_pool[TEX_POOL_MAX];
static int tex_pool_n;
static double tex_pool_px;
static uint8_t *tex_flags;
static size_t tex_flags_n;
static int tex_pool_on = -1;

static bool tex_pool_enabled(void)
{
	if (tex_pool_on < 0)
		tex_pool_on = getenv("XSYS4_NO_TEXPOOL") == NULL;
	return tex_pool_on;
}

static void tex_flags_set(GLuint handle, uint8_t flags)
{
	if (handle >= tex_flags_n) {
		size_t n = (size_t)handle + 1024;
		tex_flags = xrealloc(tex_flags, n);
		memset(tex_flags + tex_flags_n, 0, n - tex_flags_n);
		tex_flags_n = n;
	}
	tex_flags[handle] = flags;
}

static uint8_t tex_flags_get(GLuint handle)
{
	return handle < tex_flags_n ? tex_flags[handle] : 0;
}

static void tex_destroy(GLuint handle)
{
	hd_comp_drop(handle, &hd.drop_delete);
	if (blit_attached_tex == handle)
		blit_attached_tex = 0;
	tex_flags_set(handle, 0);
	glDeleteTextures(1, &handle);
}

// Take a texture of exactly w*h from the pool. Returns 0 if there is none.
static GLuint tex_pool_take(int w, int h)
{
	for (int i = tex_pool_n - 1; i >= 0; i--) {
		if (tex_pool[i].w != w || tex_pool[i].h != h)
			continue;
		GLuint handle = tex_pool[i].handle;
		memmove(&tex_pool[i], &tex_pool[i + 1], sizeof(tex_pool[0]) * (tex_pool_n - i - 1));
		tex_pool_n--;
		tex_pool_px -= (double)w * h;
		return handle;
	}
	return 0;
}

// Keep a texture for reuse. Returns false if it is not eligible (caller deletes it).
static bool tex_pool_put(struct texture *t)
{
	double px = (double)t->w * t->h;
	if (!tex_pool_enabled() || !(tex_flags_get(t->handle) & TEXF_RGBA))
		return false;
	if (t->w <= 0 || t->h <= 0 || t->w > TEX_POOL_MAX_SIDE || t->h > TEX_POOL_MAX_SIDE)
		return false;
	// drop the oldest entries to make room
	int drop = 0;
	double px_after = tex_pool_px + px;
	while ((tex_pool_n - drop >= TEX_POOL_MAX || px_after > TEX_POOL_MAX_PX) && drop < tex_pool_n) {
		px_after -= (double)tex_pool[drop].w * tex_pool[drop].h;
		tex_destroy(tex_pool[drop].handle);
		drop++;
	}
	if (drop) {
		memmove(&tex_pool[0], &tex_pool[drop], sizeof(tex_pool[0]) * (tex_pool_n - drop));
		tex_pool_n -= drop;
		tex_pool_px = px_after - px;
	}
	tex_pool[tex_pool_n].handle = t->handle;
	tex_pool[tex_pool_n].w = t->w;
	tex_pool[tex_pool_n].h = t->h;
	tex_pool_n++;
	tex_pool_px += px;
	return true;
}

static void init_texture(struct texture *t, int w, int h)
{
	glGenTextures(1, &t->handle);
	hd_comp_drop(t->handle, &hd.drop_upload);
	tex_flags_set(t->handle, 0);
	glBindTexture(GL_TEXTURE_2D, t->handle);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

	t->w = w;
	t->h = h;
}

void gfx_init_texture_with_pixels(struct texture *t, int w, int h, void *pixels)
{
	GLuint recycled = tex_pool_enabled() ? tex_pool_take(w, h) : 0;
	if (recycled) {
		t->handle = recycled;
		t->w = w;
		t->h = h;
		glBindTexture(GL_TEXTURE_2D, recycled);
		if (pixels) {
			glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
			hd_attach_big(t, pixels);
		} else {
			// a new blank texture must not show the previous owner's pixels
			GLuint fbo = gfx_set_framebuffer(GL_DRAW_FRAMEBUFFER, t, 0, 0, w, h);
			glClearColor(0, 0, 0, 0);
			glClear(GL_COLOR_BUFFER_BIT);
			gfx_reset_framebuffer(GL_DRAW_FRAMEBUFFER, fbo);
		}
		return;
	}
	init_texture(t, w, h);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	tex_flags_set(t->handle, TEXF_RGBA);
	hd_attach_big(t, pixels);
}

void gfx_update_texture_with_pixels(struct texture *t, void *pixels)
{
	hd_comp_drop(t->handle, &hd.drop_upload);
	glBindTexture(GL_TEXTURE_2D, t->handle);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, t->w, t->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	hd_attach_big(t, pixels);
}

void gfx_init_texture_with_cg(struct texture *t, struct cg *cg)
{
	gfx_init_texture_with_pixels(t, cg->metrics.w, cg->metrics.h, cg->pixels);
}

void gfx_init_texture_rgba(struct texture *t, int w, int h, SDL_Color color)
{
	if (w > max_texture_size) {
		WARNING("Texture width %d exceeds maximum texture size %d", w, max_texture_size);
		w = max_texture_size;
	}
	if (h > max_texture_size) {
		WARNING("Texture height %d exceeds maximum texture size %d", h, max_texture_size);
		h = max_texture_size;
	}
	gfx_init_texture_blank(t, w, h);
	if (w <= 0 || h <= 0)
		return;
	GLuint fbo = gfx_set_framebuffer(GL_DRAW_FRAMEBUFFER, t, 0, 0, w, h);
	glClearColor(color.r / 255.f, color.g / 255.f, color.b / 255.f, color.a / 255.f);
	glClear(GL_COLOR_BUFFER_BIT);
	gfx_reset_framebuffer(GL_DRAW_FRAMEBUFFER, fbo);
}

void gfx_init_texture_rgb(struct texture *t, int w, int h, SDL_Color color)
{
	if (w > max_texture_size) {
		WARNING("Texture width %d exceeds maximum texture size %d", w, max_texture_size);
		w = max_texture_size;
	}
	if (h > max_texture_size) {
		WARNING("Texture height %d exceeds maximum texture size %d", h, max_texture_size);
		h = max_texture_size;
	}
	init_texture(t, w, h);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
	if (w <= 0 || h <= 0)
		return;
	GLuint fbo = gfx_set_framebuffer(GL_DRAW_FRAMEBUFFER, t, 0, 0, w, h);
	glClearColor(color.r / 255.f, color.g / 255.f, color.b / 255.f, 255.f);
	glClear(GL_COLOR_BUFFER_BIT);
	gfx_reset_framebuffer(GL_DRAW_FRAMEBUFFER, fbo);
}

void gfx_init_texture_amap(struct texture *t, int w, int h, uint8_t *amap, SDL_Color color)
{
	uint32_t *pixels = xmalloc(sizeof(uint32_t) * w * h);
	for (int i = 0; i < w*h; i++) {
		uint32_t c = SDL_MapRGBA(sdl.format, color.r, color.g, color.b, amap[i]);
		pixels[i] = c;
	}

	gfx_init_texture_with_pixels(t, w, h, pixels);
	free(pixels);
}

void gfx_init_texture_rmap(struct texture *t, int w, int h, uint8_t *rmap)
{
	init_texture(t, w, h);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, rmap);
}

void gfx_init_texture_blank(struct texture *t, int w, int h)
{
	gfx_init_texture_with_pixels(t, w, h, NULL);
}

void gfx_copy_main_surface(struct texture *dst)
{
	init_texture(dst, main_surface.w, main_surface.h);
	glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 0, 0, main_surface.w, main_surface.h, 0);
}

void gfx_delete_texture(struct texture *t)
{
	hd_comp_drop(t->handle, &hd.drop_delete);
	if (t->handle && !tex_pool_put(t))
		tex_destroy(t->handle);
	t->handle = 0;
}

GLuint gfx_set_framebuffer(GLenum target, Texture *t, int x, int y, int w, int h)
{
	if (!blit_fbo)
		glGenFramebuffers(1, &blit_fbo);

	// HD mode: a write the caller does not draw again into the companion drops it.
	if (target == GL_DRAW_FRAMEBUFFER && !hd.depth && hd.comp_live)
		hd_comp_drop(t->handle, &hd.drop_write);
	glBindFramebuffer(target, blit_fbo);
	if (blit_attached_tex != t->handle) {
		glFramebufferTexture2D(target, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->handle, 0);
		// completeness is a property of the texture, so check it once
		uint8_t flags = tex_flags_get(t->handle);
		if (!(flags & TEXF_FB_OK)) {
			if (glCheckFramebufferStatus(target) != GL_FRAMEBUFFER_COMPLETE)
				ERROR("Incomplete framebuffer");
			tex_flags_set(t->handle, flags | TEXF_FB_OK);
		}
		blit_attached_tex = t->handle;
	}
	glViewport(x, y, w, h);
	return blit_fbo;
}

void gfx_reset_framebuffer(GLenum target, possibly_unused GLuint fbo)
{
	glBindFramebuffer(target, main_surface_fb);
	// HD mode: back to the HD frame at its size, in the middle of its pass (2.87.0: through the
	// part of the wide frame it draws through now).
	if (hd.in_pass)
		glViewport(hd.vp[0], hd.vp[1], hd.vp[2], hd.vp[3]);
	else
		glViewport(0, 0, sdl.w, sdl.h);
}

SDL_Color gfx_get_pixel(Texture *t, int x, int y)
{
	GLuint fbo = gfx_set_framebuffer(GL_READ_FRAMEBUFFER, t, 0, 0, t->w, t->h);

	uint8_t pixel[4];
	glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);

	gfx_reset_framebuffer(GL_READ_FRAMEBUFFER, fbo);

	return (SDL_Color) {
		.r = pixel[0],
		.g = pixel[1],
		.b = pixel[2],
		.a = pixel[3],
	};
}

void *gfx_get_pixels(Texture *t)
{
	GLuint fbo = gfx_set_framebuffer(GL_READ_FRAMEBUFFER, t, 0, 0, t->w, t->h);
	void *pixels = xmalloc(t->w * t->h * 4);
	glReadPixels(0, 0, t->w, t->h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	gfx_reset_framebuffer(GL_READ_FRAMEBUFFER, fbo);
	return pixels;
}

int gfx_save_texture(Texture *t, const char *path, enum cg_type format)
{
	void *pixels = gfx_get_pixels(t);
	struct cg cg = {
		.type = ALCG_UNKNOWN,
		.metrics = {
			.w = t->w,
			.h = t->h,
			.bpp = 24,
			.has_pixel = true,
			.has_alpha = true,
			.pixel_pitch = t->w * 3,
			.alpha_pitch = 1
		},
		.pixels = pixels
	};
	FILE *fp = file_open_utf8(path, "wb");
	if (!fp) {
		WARNING("Failed to open %s: %s", display_utf0(path), strerror(errno));
		free(pixels);
		return 0;
	}
	int r = cg_write(&cg, format, fp);
	fclose(fp);
	free(pixels);
	return r;
}
