/* Copyright (C) 2019 Nunuhara Cabbage <nunuhara@haniwa.technology>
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

#ifndef SYSTEM4_GFX_CORE_H
#define SYSTEM4_GFX_CORE_H

#include <stdbool.h>
#include <stdint.h>
#include <SDL.h>
#include "gfx/gl.h"
#include "gfx/types.h"

struct cg;
struct text_metrics;
enum cg_type;

enum draw_method {
	DRAW_METHOD_NORMAL,
	DRAW_METHOD_SCREEN,
	DRAW_METHOD_MULTIPLY,
	DRAW_METHOD_ADDITIVE,
};

typedef struct texture {
	GLuint handle;
	int w, h;
} Texture;

struct gfx_render_job;

typedef struct shader {
	GLuint program;
	// variables
	GLuint world_transform;
	GLuint view_transform;
	GLuint texture;
	GLuint vertex_pos;
	GLuint vertex_uv;
	void (*prepare)(struct gfx_render_job *, void *);
	// HD mode: the location of hd_sample plus 1 (0: the program has none); see gfx_hd_*.
	GLint hd_sample1;
} Shader;

enum gfx_shape {
	GFX_RECTANGLE,
	GFX_LINE,
	GFX_QUADRILATERAL,
};

struct gfx_render_job {
	struct shader *shader;
	enum gfx_shape shape;
	GLuint texture;
	GLfloat *world_transform;
	GLfloat *view_transform;
	void *data;
};

struct gfx_vertex {
	GLfloat x, y, z, w;
	GLfloat u, v;
};

int gfx_init(void);
void gfx_fini(void);

Texture *gfx_main_surface(void);
void gfx_set_window_logical_size(int w, int h);
bool gfx_set_fullscreen(bool enable);
bool gfx_is_fullscreen(void);
void gfx_toggle_fullscreen(void);
void gfx_update_screen_scale(void);
void gfx_set_wait_vsync(bool wait);
// RQ MOD (2.69.0): ends an update: one that drew nothing, or any with VSync on, waits until a
// period of the monitor's refresh rate has passed since the last update ended.
void gfx_update_done(bool drawn);
float gfx_get_frame_rate(void);

/* RQ MOD (2.69.0): the GPU that draws the game and the monitor its window is on. */
struct gfx_gpu_info {
	const char *vendor;    // GL_VENDOR
	const char *renderer;  // GL_RENDERER up to its first '/'
	const char *version;   // GL_VERSION
	const char *monitor;   // the window's monitor, "" before it is known
	const char *shown_by;  // the GPU that drives that monitor, "" when Windows does not say
	int refresh;           // the monitor's refresh rate in Hz, 0 when unknown
	bool copied;           // drawn by another GPU than shown_by: each frame is copied between them
	bool vsync;            // the game asks to wait for the monitor (Wait for VSync); a driver may force either
};
void gfx_gpu_info(struct gfx_gpu_info *out);
// Logs the window's monitor and its GPU when the window is on another monitor than last time.
void gfx_note_display(void);

enum gfx_scaling_type {
	GFX_SCALE_STANDARD = 0,
	GFX_SCALE_BICUBIC = 1,
	GFX_SCALE_NEAREST = 2,
	GFX_SCALE_LANCZOS = 3,
	GFX_SCALE_XBRZ = 4,
	GFX_SCALE_FSR = 5,      // RQ MOD 2.68.0: AMD FidelityFX Super Resolution 1 (EASU, then RCAS)
	GFX_SCALE_COUNT
};

void gfx_set_scaling_type(int type);
int gfx_get_scaling_type(void);
const char *gfx_scaling_name(int type);
int gfx_scaling_from_name(const char *name);
void gfx_get_window_pos_size(int *x, int *y, int *w, int *h);
bool gfx_handle_syscommand(unsigned cmd);

/*
 * RQ MOD (2.67.0): the 3D at the window's size. A 3D view is drawn into the window's own pixels
 * (gfx_sharp_3d_target), and the frame's scene twice, with that view black then white
 * (gfx_layer_pass), so the window shows the 2D filtered as before and the 3D at its pixels.
 */
void gfx_set_sharp_3d(bool on);
bool gfx_get_sharp_3d(void);
// The scale a 3D view is drawn at: the window's pixels over the game's, or 1 (the setting off, a
// window no larger than the game, a movie shown).
float gfx_sharp_3d_scale(void);
// The picture a 3D view is drawn into at that scale, made at this size; NULL when there is none.
struct texture *gfx_sharp_3d_target(int w, int h);
// A 3D view drew into the target this frame; key names it (its sprite).
void gfx_sharp_3d_drawn(void *key);
// The view that drew alone since the last call, or NULL (none, or more than one).
void *gfx_sharp_3d_take(void);
// The frame's passes: 0 the scene with the view black, 1 white. Then gfx_layer_finish writes the
// game's picture from them and the view's own (x, at the game's size, drawn at rect) and has the
// next gfx_swap show the view at the window's size.
bool gfx_layer_pass(int pass);
void gfx_layer_finish(struct texture *x, Rectangle *rect);
void gfx_layer_cancel(void);
// The scene was drawn: a frame drawn outside the passes is shown as before.
void gfx_layer_scene_drawn(void);
// The window as shown, at its pixels, saved as a PNG before the next swap's picture goes (2.87.0:
// the whole wide frame while it shows or its bands fade).
int gfx_save_window(const char *path);
struct gfx_window_info {
	int w, h;                            // the window's size in points
	int px_w, px_h;                      // its drawable in pixels
	int view_x, view_y, view_w, view_h;  // the game's picture in the drawable
	bool fullscreen;
	bool sharp_3d;                       // the setting
	bool sharp_3d_shown;                 // the last frame showed the 3D at the window's size
	int sharp_3d_w, sharp_3d_h;          // the 3D's picture then
	bool hd;                             // HD mode's setting (with sharp_3d)
	bool hd_shown;                       // the last frame showed the HD frame
	int hd_w, hd_h;                      // the HD frame then
	bool wide;                           // 2.87.0: the last frame showed the wide frame
	bool wide_asked;                     // a mod asks for it
	const char *wide_why;                // why it did not (NULL when it did)
	float wide_left, wide_right;         // its bands then, in game units
};
void gfx_window_info(struct gfx_window_info *info);
bool gfx_set_window_size(int w, int h);

/*
 * RQ MOD (2.72.0): HD mode, the setting "Drawn at the Window's Size" at Everything (with the 3D at
 * the window's size on). On a window larger than the game's picture the frame's scene is drawn a
 * second time at the window's view size with the game's transform, each picture sampled at its
 * place on the window (bicubic), the text from the font at twice its size; the game's picture
 * (main_surface) is drawn first as before, for the game's copies, the shots and every rq.* call.
 * The window shows the HD frame one pixel to one; while the view is not the game's picture (a
 * transition) or the scene was drawn outside the frame (the screen's shake), the 1x frame.
 */
void gfx_set_hd(bool on);
bool gfx_get_hd(void);
// The setting on and the window larger than the game's picture (2.87.0: or the wide frame drawn):
// the HD pass is drawn.
bool gfx_hd_active(void);
// The setting on: text is drawn at 2x too (at any window size, so it is ready when the window grows).
bool gfx_hd_text_on(void);
struct gfx_hd_stats {
	bool on, shown;
	unsigned frames, swaps_hd, swaps_1x;  // HD frames drawn, swaps that showed it and the 1x frame
	double pass_ms;                       // the second pass's CPU time, smoothed
	unsigned companions;                  // textures with their text at 2x
	double companion_mb;
	unsigned pictures;                    // mods' pictures given at 2x, as companions
	double picture_mb;
	unsigned glyphs;                      // glyphs made at 2x, and their memory
	double glyph_mb;
	uint64_t texts, mirrors;              // texts drawn at 2x, drawings repeated into a companion
};
void gfx_hd_stats(struct gfx_hd_stats *st);
// text.c: the glyphs made at 2x for HD mode, their memory, the times they were let go.
void gfx_text_hd_stats(unsigned *glyphs, double *mb, unsigned *resets);
// The HD frame's pass: begin binds it with its viewport, key the 3D view drawn at the window's size
// this frame (or NULL).
bool gfx_hd_begin(void *key);
void gfx_hd_end(bool ok);
bool gfx_hd_in_pass(void);
// In the HD pass: the 3D view's picture at the window's scale for its sprite (key, at x, w by h game
// pixels), or NULL; 2.87.0: in the wide frame, the bands it was drawn with beside the sprite, in
// its own pixels (else 0).
struct texture *gfx_hd_3d_picture(void *key, int x, int w, int h, int *left_px, int *right_px);
// In the HD pass: a rectangle of the game's pixels turned into the HD frame's (a scissor's); else
// left as it is.
void gfx_hd_rect(int *x, int *y, int *w, int *h);
// HD mode wants the scene drawn again (its frame not at the window's size, or not the last scene).
bool gfx_hd_wants_frame(void);
// The HD frame when it holds the scene last drawn (else NULL), and a copy of it into dst.
struct texture *gfx_hd_frame(void);
bool gfx_hd_copy_frame(struct texture *dst);
// A transition drawn at the window's size, shown while the view is not the game's picture (NULL:
// none, the 1x view is shown).
void gfx_hd_set_view(struct texture *t);
// Text at a scale: the companion to draw a text into (NULL: none), its scale; a drawing from or into
// a texture with one, drawn again into the destination's (draw.c); the companion the HD pass samples
// in the place of t; the texel rectangles' scale while a companion is bound.
struct texture *gfx_hd_text_begin(struct texture *dst, int *scale);
void gfx_hd_text_end(struct texture *companion);
bool gfx_hd_mirror_begin(struct texture *dst, struct texture *src, bool allowed,
		struct texture **hd_dst, unsigned *hd_src, int *scale);
void gfx_hd_mirror_end(bool mirrored);
struct texture *gfx_hd_companion(struct texture *t);
float gfx_hd_area_scale(void);
void gfx_hd_set_area_scale(float s);

/*
 * RQ MOD (2.87.0): the wide frame (rq.ui.set_wide). While a mod asks, HD mode is at Everything and
 * the window is wider than the game's 4:3, the HD pass draws a frame as wide as the window (up to
 * the asks' aspect), shown one pixel to one, at any window size. The game's picture keeps its
 * place and size in the middle; the bands beside it, left and right game pixels wide (x below 0
 * and from the game's width on), show what draws through the whole frame: the 3D view drawn wider,
 * RQ MOD's sprites, the HUD and the game's sprites a mod names. Every other game sprite is drawn
 * through the middle and cut at its edges. The game's picture (main_surface) is as before. When the
 * bands stop, the last ones fade to black.
 */
// The mods' asks combined: one or more asks, the frame's widest aspect (1.34 to 3), the fade in ms
// (0 to 2000); taken at the end of the update.
void gfx_wide_set(bool asked, float max_aspect, int fade_ms);
// This update's frame: NULL when it is wide (its bands in game units), else why not.
const char *gfx_wide_plan(float *left, float *right);
// A 3D view of w game pixels at x, drawn at scale: whether this update draws it wide, and the bands
// beside its middle in its picture's pixels (its middle the view as before).
bool gfx_wide_3d_plan(int x, int w, float scale, int *left_px, int *right_px);
// In the HD pass: whether its frame is wide, and its bands in game units (either may be NULL).
bool gfx_wide_pass(float *left, float *right);
// In the wide frame's pass: draw through the whole frame (x from -left to the game's width plus
// right) or through the game's 4:3 middle, cut at its edges; nothing otherwise.
void gfx_wide_through(bool whole);
// The last swap: whether it showed the wide frame, and its bands in game units.
bool gfx_wide_shown(float *left, float *right);
struct gfx_wide_stats {
	bool asked, shown;
	float left, right;         // the last swap's bands, in game units
	int frame_w, frame_h;      // its frame, in the window's pixels
	const char *why;           // why the last swap was not wide (NULL when it was)
	unsigned frames;           // wide frames drawn
	unsigned fallbacks;        // swaps not wide while asked
};
void gfx_wide_stats(struct gfx_wide_stats *st);
// The transform from the game's coordinates to the frame drawn now (the wide frame's in its pass).
GLfloat *gfx_view_transform(void);

void gfx_load_shader(struct shader *dst, const char *vertex_shader_path, const char *fragment_shader_path);
GLuint gfx_load_shader_file(const char *path, GLenum type, const char *defines);

// rendering
void gfx_set_clear_color(int r, int g, int b, int a);
void gfx_set_view_offset(int x, int y);
void gfx_clear(void);
void gfx_swap(void);
void gfx_set_view(struct texture *t);
void gfx_reset_view(void);
void gfx_prepare_job(struct gfx_render_job *job);
void gfx_run_job(struct gfx_render_job *job);
void gfx_render(struct gfx_render_job *job);
void _gfx_render_texture(struct shader *s, struct texture *t, Rectangle *r, void *data);
void gfx_render_texture(struct texture *t, Rectangle *r);
void gfx_render_quadrilateral(struct texture *t, struct gfx_vertex vertices[4]);
void gfx_render_quadrilateral_with(struct shader *s, struct texture *t, struct gfx_vertex vertices[4], void *data);

// texture management
void gfx_init_texture_blank(struct texture *t, int w, int h);
void gfx_init_texture_with_cg(struct texture *t, struct cg *cg);
void gfx_init_texture_rgba(struct texture *t, int w, int h, SDL_Color color);
void gfx_init_texture_rgb(struct texture *t, int w, int h, SDL_Color color);
void gfx_init_texture_with_pixels(struct texture *t, int w, int h, void *pixels);
void gfx_init_texture_amap(struct texture *t, int w, int h, uint8_t *amap, SDL_Color color);
void gfx_init_texture_rmap(struct texture *t, int w, int h, uint8_t *rmap);
void gfx_update_texture_with_pixels(struct texture *t, void *pixels);
void gfx_copy_main_surface(struct texture *dst);
void gfx_delete_texture(struct texture *t);
GLuint gfx_set_framebuffer(GLenum target, Texture *t, int x, int y, int w, int h);
void gfx_reset_framebuffer(GLenum target, GLuint fbo);
SDL_Color gfx_get_pixel(Texture *t, int x, int y);
void *gfx_get_pixels(Texture *t);
int gfx_save_texture(Texture *t, const char *path, enum cg_type);

// drawing
void gfx_draw_init(void);
void gfx_copy(struct texture *dst, int dx, int dy, struct texture *src, int sx, int sy, int w, int h);
void gfx_copy_bright(struct texture *dst, int dx, int dy, struct texture *src, int sx, int sy, int w, int h, int rate);
void gfx_copy_amap(struct texture *dst, int dx, int dy, struct texture *src, int sx, int sy, int w, int h);
void gfx_copy_sprite(struct texture *dst, int dx, int dy, struct texture *src, int sx, int sy, int w, int h, SDL_Color color);
void gfx_sprite_copy_amap(struct texture *dst, int dx, int dy, struct texture *src, int sx, int sy, int w, int h, int alpha_key);
void gfx_copy_color_reverse(struct texture *dst, int dx, int dy, struct texture *src, int sx, int sy, int w, int h);
void gfx_copy_use_amap_under(struct texture *dst, int dx, int dy, struct texture *src, int sx, int sy, int w, int h, int threshold);
void gfx_copy_use_amap_border(struct texture *dst, int dx, int dy, struct texture *src, int sx, int sy, int w, int h, int threshold);
void gfx_copy_amap_max(struct texture *dst, int dx, int dy, struct texture *src, int sx, int sy, int w, int h);
void gfx_copy_amap_min(struct texture *dst, int dx, int dy, struct texture *src, int sx, int sy, int w, int h);
void gfx_blend(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h, int a);
void gfx_blend_src_bright(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h, int a, int rate);
void gfx_blend_add_satur(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h);
void gfx_blend_amap(struct texture *dst, int dx, int dy, struct texture *src, int sx, int sy, int w, int h);
void gfx_blend_amap_src_only(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h);
void gfx_blend_amap_color(struct texture *dst, int dx, int dy, struct texture *src, int sx, int sy, int w, int h, int r, int g, int b);
void gfx_blend_amap_color_alpha(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h, int r, int g, int b, int a);
void gfx_blend_amap_alpha(struct texture *dst, int dx, int dy, struct texture *src, int sx, int sy, int w, int h, int a);
void gfx_blend_amap_bright(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h, int rate);
void gfx_blend_amap_alpha_src_bright(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h, int alpha, int rate);
void gfx_blend_use_amap_color(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h, int r, int g, int b, int rate);
void gfx_blend_screen(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h);
void gfx_blend_multiply(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h);
void gfx_blend_screen_alpha(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h, int a);
void gfx_fill(struct texture *dst, int x, int y, int w, int h, int r, int g, int b);
void gfx_fill_alpha_color(struct texture *dst, int x, int y, int w, int h, int r, int g, int b, int a);
void gfx_fill_amap(struct texture *dst, int x, int y, int w, int h, int a);
void gfx_fill_amap_over_border(Texture *dst, int x, int y, int w, int h, int alpha, int border);
void gfx_fill_amap_under_border(Texture *dst, int x, int y, int w, int h, int alpha, int border);
void gfx_fill_amap_gradation_ud(Texture *dst, int x, int y, int w, int h, int up_a, int down_a);
void gfx_fill_screen(Texture *dst, int x, int y, int w, int h, int r, int g, int b);
void gfx_fill_multiply(Texture *dst, int x, int y, int w, int h, int r, int g, int b);
void gfx_satur_dp_dpxsa(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h);
void gfx_screen_da_daxsa(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h);
void gfx_add_da_daxsa(struct texture *dst, int dx, int dy, struct texture *src, int sx, int sy, int w, int h);
void gfx_blend_da_daxsa(struct texture *dst, int dx, int dy, struct texture *src, int sx, int sy, int w, int h);
void gfx_sub_da_daxsa(struct texture *dst, int dx, int dy, struct texture *src, int sx, int sy, int w, int h);
void gfx_bright_dest_only(Texture *dst, int x, int y, int w, int h, int rate);
void gfx_copy_stretch(struct texture *dst, int dx, int dy, int dw, int dh, struct texture *src, int sx, int sy, int sw, int sh);
void gfx_copy_stretch_amap(struct texture *dst, int dx, int dy, int dw, int dh, struct texture *src, int sx, int sy, int sw, int sh);
void gfx_copy_stretch_blend(struct texture *dst, int dx, int dy, int dw, int dh, struct texture *src, int sx, int sy, int sw, int sh, int a);
void gfx_copy_stretch_blend_screen(struct texture *dst, int dx, int dy, int dw, int dh, struct texture *src, int sx, int sy, int sw, int sh);
void gfx_copy_stretch_blend_amap(struct texture *dst, int dx, int dy, int dw, int dh, struct texture *src, int sx, int sy, int sw, int sh);
void gfx_copy_stretch_blend_amap_alpha(struct texture *dst, int dx, int dy, int dw, int dh, struct texture *src, int sx, int sy, int sw, int sh, int a);
void gfx_copy_rot_zoom(Texture *dst, Texture *src, int sx, int sy, int w, int h, float rotate, float mag);
void gfx_copy_rot_zoom_amap(Texture *dst, Texture *src, int sx, int sy, int w, int h, float rotate, float mag);
void gfx_copy_rot_zoom_use_amap(Texture *dst, Texture *src, int sx, int sy, int w, int h, float rotate, float mag);
void gfx_copy_rot_zoom2(Texture *dst, float cx, float cy, Texture *src, float scx, float scy, float rot, float mag);
void gfx_copy_reverse_LR(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h);
void gfx_copy_reverse_UD(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h);
void gfx_copy_reverse_amap_LR(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h);
void gfx_copy_reverse_LR_with_alpha_map(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h);
void gfx_copy_rotate_y(Texture *dst, Texture *front, Texture *back, int sx, int sy, int w, int h, float rot, float mag);
void gfx_copy_rotate_y_use_amap(Texture *dst, Texture *front, Texture *back, int sx, int sy, int w, int h, float rot, float mag);
void gfx_copy_rotate_x(Texture *dst, Texture *front, Texture *back, int sx, int sy, int w, int h, float rot, float mag);
void gfx_copy_rotate_x_use_amap(Texture *dst, Texture *front, Texture *back, int sx, int sy, int w, int h, float rot, float mag);
void gfx_copy_width_blur(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h, int blur);
void gfx_copy_height_blur(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h, int blur);
void gfx_copy_amap_width_blur(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h, int blur);
void gfx_copy_amap_height_blur(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h, int blur);
void gfx_copy_with_alpha_map(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h);
void gfx_fill_with_alpha(Texture *dst, int x, int y, int w, int h, int r, int g, int b, int a);
void gfx_copy_stretch_with_alpha_map(Texture *dst, int dx, int dy, int dw, int dh, Texture *src, int sx, int sy, int sw, int sh);
void gfx_copy_grayscale(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h);
void gfx_copy_grayscale_with_alpha_map(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h);
void gfx_copy_grayscale_reverse_LR_with_alpha_map(Texture *dst, int dx, int dy, Texture *src, int sx, int sy, int w, int h);
void gfx_draw_line(Texture *dst, int x0, int y0, int x1, int y1, int r, int g, int b);
void gfx_draw_line_to_amap(Texture *dst, int x0, int y0, int x1, int y1, int a);
void gfx_draw_glyph(Texture *dst, float dx, int dy, Texture *glyph, SDL_Color color, float scale_x, float bold_width, bool blend);
void gfx_draw_glyph_to_pmap(Texture *dst, float dx, int dy, Texture *glyph, Rectangle glyph_pos, SDL_Color color, float scale_x);
void gfx_draw_glyph_to_amap(Texture *dst, float dx, int dy, Texture *glyph, Rectangle glyph_pos, float scale_x);
void gfx_draw_quadrilateral(Texture *dst, Texture *src, struct gfx_vertex vertices[4]);

#endif /* SYSTEM4_SDL_CORE_H */
