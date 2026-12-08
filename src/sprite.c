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

#include <errno.h>
#include <stdlib.h>
#include <assert.h>

#include "system4.h"
#include "system4/cg.h"
#include "system4/file.h"
#include "system4/string.h"
#include "system4/utfsjis.h"

#include "asset_manager.h"
#include "audio.h"
#include "input.h"
#include "gfx/gfx.h"
#include "gfx/font.h"
#include "json.h"
#include "plugin.h"
#include "sprite.h"
#include "vm.h"
#include "vm/page.h"
#include "xsystem4.h"
#include "profile.h"
#include "modloader.h"

bool sact_dirty = true;

LIST_HEAD(listhead, sact_sprite) sprites_with_plugins =
	LIST_HEAD_INITIALIZER(sprites_with_plugins);

// XXX: sprites should typically be set to zero and then initialized with this
//      function upon allocation.
void sprite_init(struct sact_sprite *sp)
{
	sp->blend_rate = 255;
	sp->multiply_color = (SDL_Color){255,255,255,255};
}

static void sprite_drop_texture(struct sact_sprite *sp)
{
	if (sp->texture_unowned) {
		sp->texture.handle = 0;
		sp->texture.w = 0;
		sp->texture.h = 0;
		sp->texture_unowned = false;
	} else {
		gfx_delete_texture(&sp->texture);
	}
}

void sprite_free(struct sact_sprite *sp)
{
	rq_ui_clear_sprite_text(sp->no);
	scene_unregister_sprite(&sp->sp);
	sprite_drop_texture(sp);
	gfx_delete_texture(&sp->text.texture);
	if (sp->plugin) {
		if (sp->plugin->free)
			sp->plugin->free(sp->plugin);
		LIST_REMOVE(sp, entry);
	}
	// restore to initial state
	memset(sp, 0, sizeof(struct sact_sprite));
	sprite_init(sp);
}

static void sprite_init_texture(struct sact_sprite *sp)
{
	if (!sp->texture.handle) {
		if (sp->sp.has_alpha)
			gfx_init_texture_rgba(&sp->texture, sp->rect.w, sp->rect.h, sp->color);
		else
			gfx_init_texture_rgb(&sp->texture, sp->rect.w, sp->rect.h, sp->color);
	}
}

static struct sprite_shader {
	struct shader s;
	GLuint blend_rate;
	GLuint multiply_color;
	GLuint add_color;
	GLuint bot_left;
	GLuint top_right;
	GLint mask;
} sprite_shader = {0};

// RQ MOD (2.67.0): the sprite drawn as a mask (sprite_set_layer_mask: 1 black, 2 white), and
// whether the texture being drawn is its own (not the text over it). Rance Quest draws its
// sprites with the Chipmunk shader, other games with SACT's: both take it.
static struct sact_sprite *mask_sprite;
static int mask_value;
static bool mask_drawing;
// HD mode: the texture drawn is the sprite's at a larger scale (its 3D view at the window's size),
// so the Chipmunk shader's area in texels is scaled too.
static float area_sx = 1.f, area_sy = 1.f;

void sprite_set_layer_mask(struct sact_sprite *sp, int value)
{
	mask_sprite = sp;
	mask_value = sp ? value : 0;
}

static void set_layer_mask(struct sprite_shader *s, struct sact_sprite *sp)
{
	glUniform1i(s->mask, mask_drawing && sp == mask_sprite ? mask_value : 0);
}

static void prepare_sact_shader(struct gfx_render_job *job, void *data)
{
	struct sprite_shader *s = (struct sprite_shader*)job->shader;
	struct sact_sprite *sp = (struct sact_sprite*)data;
	glUniform1f(s->blend_rate, sp->blend_rate / 255.0f);
	glUniform3f(s->multiply_color,
			sp->multiply_color.r / 255.0f,
			sp->multiply_color.g / 255.0f,
			sp->multiply_color.b / 255.0f);
	set_layer_mask(s, sp);
}

static void prepare_chipmunk_shader(struct gfx_render_job *job, void *data)
{
	struct sprite_shader *s = (struct sprite_shader*)job->shader;
	struct sact_sprite *sp = (struct sact_sprite*)data;
	glUniform1f(s->blend_rate, sp->blend_rate / 255.0f);
	glUniform3f(s->multiply_color,
			sp->multiply_color.r / 255.0f,
			sp->multiply_color.g / 255.0f,
			sp->multiply_color.b / 255.0f);
	glUniform3f(s->add_color,
			sp->add_color.r / 255.0f,
			sp->add_color.g / 255.0f,
			sp->add_color.b / 255.0f);

	Rectangle r = sp->surface_area;
	if (!r.w && !r.h) {
		r = (Rectangle) { 0, 0, sp->rect.w, sp->rect.h };
	}

	float ax = area_sx * gfx_hd_area_scale(), ay = area_sy * gfx_hd_area_scale();
	glUniform2f(s->bot_left, r.x * ax, r.y * ay);
	glUniform2f(s->top_right, (r.x + r.w) * ax, (r.y + r.h) * ay);
	set_layer_mask(s, sp);
}

void sprite_init_sact(void)
{
	if (sprite_shader.s.prepare) {
		if (sprite_shader.s.prepare != prepare_sact_shader) {
			WARNING("mixed SACT2/ChipmunkSpriteEngine initialization");
			return;
		}
	}
	gfx_load_shader(&sprite_shader.s, "shaders/render.v.glsl", "shaders/sprite.f.glsl");
	sprite_shader.blend_rate = glGetUniformLocation(sprite_shader.s.program, "blend_rate");
	sprite_shader.multiply_color = glGetUniformLocation(sprite_shader.s.program, "multiply_color");
	sprite_shader.mask = glGetUniformLocation(sprite_shader.s.program, "layer_mask");
	sprite_shader.s.prepare = prepare_sact_shader;

}

void sprite_init_chipmunk(void)
{
	if (sprite_shader.s.prepare) {
		if (sprite_shader.s.prepare != prepare_chipmunk_shader) {
			WARNING("mixed SACT2/ChipmunkSpriteEngine initialization");
		} else {
			return;
		}
	}
	gfx_load_shader(&sprite_shader.s, "shaders/parts.v.glsl", "shaders/parts.f.glsl");
	sprite_shader.blend_rate = glGetUniformLocation(sprite_shader.s.program, "blend_rate");
	sprite_shader.multiply_color = glGetUniformLocation(sprite_shader.s.program, "multiply_color");
	sprite_shader.add_color = glGetUniformLocation(sprite_shader.s.program, "add_color");
	sprite_shader.bot_left = glGetUniformLocation(sprite_shader.s.program, "bot_left");
	sprite_shader.top_right = glGetUniformLocation(sprite_shader.s.program, "top_right");
	sprite_shader.mask = glGetUniformLocation(sprite_shader.s.program, "layer_mask");
	sprite_shader.s.prepare = prepare_chipmunk_shader;
	glUseProgram(sprite_shader.s.program);
	glUniform1i(glGetUniformLocation(sprite_shader.s.program, "use_clipper"), 0);
	glUseProgram(0);
}

/* RQ MOD (2.87.0): t drawn whole over x0..x1 by y0..y1 in the wide frame's game units, through the
 * whole frame (gfx_wide_through), the Chipmunk shader's area its whole picture; then through the
 * game's 4:3 middle again. For the 3D view drawn wider and a sprite a mod widens (rq.ui.set_wide). */
static void render_across(struct sact_sprite *sp, struct texture *t, float x0, float x1, float y0, float y1)
{
	struct gfx_vertex v[4] = {
		{ x0, y0, 0, 1, 0,          0 },
		{ x1, y0, 0, 1, (float)t->w, 0 },
		{ x0, y1, 0, 1, 0,          (float)t->h },
		{ x1, y1, 0, 1, (float)t->w, (float)t->h },
	};
	if (sp->rect.w <= 0 || sp->rect.h <= 0)
		return;
	gfx_wide_through(true);
	area_sx = (float)t->w / sp->rect.w;
	area_sy = (float)t->h / sp->rect.h;
	gfx_render_quadrilateral_with(&sprite_shader.s, t, v, sp);
	area_sx = area_sy = 1.f;
	gfx_wide_through(false);
}

static void sprite_render(struct sprite *_sp);

/* RQ MOD (2.88.0): a game sprite a mod names in rq.ui.set_wide's free, drawn through the whole wide
 * frame where it is, as a mod's sprite (scene.c). */
bool sprite_wide_free(struct sprite *sp)
{
	return sp && sp->render == sprite_render && rq_wide_free(((struct sact_sprite *)sp)->no);
}

static void sprite_render(struct sprite *_sp)
{
	struct sact_sprite *sp = (struct sact_sprite*)_sp;
	if (sp->plugin && sp->plugin->render) {
		rq_prof_begin(RQ_PROF_SPRITE);
		sp->plugin->render(sp);
		rq_prof_end(RQ_PROF_SPRITE);
		rq_prof_count(RQ_PROF_SPRITE);
		return;
	}

#ifdef RQ_MODLOADER
	/* rq.battle.set_face: a mod's picture in place of a fight card's face. */
	if (rq_face_render(sp))
		return;
	/* rq.image (2.25.0): the frame of a moving picture on the CG this sprite shows whole,
	 * then the sprite's text over it as usual. */
	if (sp->rq_whole_cg && rq_moving_render(sp)) {
		if (sp->text.texture.handle) {
			Rectangle tr = sp->rect;
			_gfx_render_texture(&sprite_shader.s, &sp->text.texture, &tr, sp);
		}
		return;
	}
#endif
	rq_prof_begin(RQ_PROF_SPRITE);
	sprite_init_texture(sp);

	switch (sp->draw_method) {
	case DRAW_METHOD_SCREEN:
		glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_COLOR, GL_ZERO, GL_ONE);
		break;
	case DRAW_METHOD_MULTIPLY:
		glBlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_ZERO, GL_ONE);
		break;
	case DRAW_METHOD_ADDITIVE:
		glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
		break;
	case DRAW_METHOD_NORMAL:
		break;
	}

	Rectangle r = sp->rect;
	if (sp->surface_area.x || sp->surface_area.y) {
		r.x -= sp->surface_area.x;
		r.y -= sp->surface_area.y;
	}

	mask_drawing = sp == mask_sprite;
	/* HD mode: in the HD pass the 3D view's sprite shows its picture at the window's scale, drawn
	 * over the sprite's own size. */
	int wide_l = 0, wide_r = 0;
	float band_l, band_r;
	struct texture *hd3d = gfx_hd_in_pass() ? gfx_hd_3d_picture(sp, sp->rect.x, sp->texture.w,
		sp->texture.h, &wide_l, &wide_r) : NULL;
	bool plain_area = !sp->surface_area.x && !sp->surface_area.y && !sp->surface_area.w
		&& !sp->surface_area.h;
	if (hd3d && (wide_l || wide_r) && !plain_area)
		hd3d = NULL;
	if (hd3d && (wide_l || wide_r)) {
		/* 2.87.0: the wide frame's 3D, drawn wider by its bands, through the whole frame. */
		float k = (float)sp->texture.w / (hd3d->w - wide_l - wide_r);
		render_across(sp, hd3d, r.x - wide_l * k, r.x + sp->texture.w + wide_r * k, (float)r.y,
			(float)(r.y + sp->texture.h));
	} else if (!hd3d && plain_area && sp->rect.x == 0 && sp->texture.w == config.view_width
			&& gfx_wide_pass(&band_l, &band_r) && rq_wide_stretched(sp->no)) {
		/* 2.87.0: a game sprite across the game's width that a mod names, widened to the frame. */
		render_across(sp, &sp->texture, r.x - band_l, r.x + sp->texture.w + band_r, (float)r.y,
			(float)(r.y + sp->texture.h));
	} else if (hd3d && sp->texture.w > 0 && sp->texture.h > 0) {
		struct texture big = *hd3d;
		big.w = sp->texture.w;
		big.h = sp->texture.h;
		area_sx = (float)hd3d->w / sp->texture.w;
		area_sy = (float)hd3d->h / sp->texture.h;
		_gfx_render_texture(&sprite_shader.s, &big, &r, sp);
		area_sx = area_sy = 1.f;
	} else {
		_gfx_render_texture(&sprite_shader.s, &sp->texture, &r, sp);
	}
	mask_drawing = false;
	if (sp->text.texture.handle) {
		_gfx_render_texture(&sprite_shader.s, &sp->text.texture, &r, sp);
	}

	if (sp->draw_method != DRAW_METHOD_NORMAL)
		glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ZERO);
	rq_prof_end(RQ_PROF_SPRITE);
	rq_prof_count(RQ_PROF_SPRITE);
}

struct sact_sprite *sprite_as_sact(struct sprite *sp)
{
	if (sp && sp->render == sprite_render)
		return (struct sact_sprite *)sp;
	return NULL;
}

struct texture *sprite_get_texture(struct sact_sprite *sp)
{
	sprite_init_texture(sp);
	return &sp->texture;
}

static cJSON *_sprite_to_json(struct sprite *sp, bool verbose)
{
	return sprite_to_json((struct sact_sprite*)sp, verbose);
}

void sprite_set_cg(struct sact_sprite *sp, struct cg *cg)
{
	sp->rq_whole_cg = 0;
	sprite_drop_texture(sp);
	gfx_init_texture_with_cg(&sp->texture, cg);
	sp->rect.w = cg->metrics.w;
	sp->rect.h = cg->metrics.h;
	sp->sp.has_pixel = true;
	sp->sp.has_alpha = cg->metrics.has_alpha;
	sp->sp.render = sprite_render;
	sp->sp.to_json = _sprite_to_json;
	sprite_dirty(sp);
}

// XXX: Only used in English Rance VI
void sprite_set_cg_2x(struct sact_sprite *sp, struct cg *cg)
{
	// load CG at 1x
	Texture tmp;
	gfx_init_texture_with_cg(&tmp, cg);

	SDL_Color c = { 0, 0, 0, 255 };
	int w = cg->metrics.w*2;
	int h = cg->metrics.h*2;

	// upscale into sprite texture
	sp->rq_whole_cg = 0;
	sprite_drop_texture(sp);
	if (cg->metrics.has_alpha) {
		gfx_init_texture_rgba(&sp->texture, w, h, c);
	} else {
		gfx_init_texture_rgb(&sp->texture, w, h, c);
	}
	gfx_copy_stretch_with_alpha_map(&sp->texture, 0, 0, w, h, &tmp, 0, 0, cg->metrics.w, cg->metrics.h);

	sp->rect.w = w;
	sp->rect.h = h;
	sp->sp.has_pixel = true;
	sp->sp.has_alpha = cg->metrics.has_alpha;
	sp->sp.render = sprite_render;
	sp->sp.to_json = _sprite_to_json;
	sprite_dirty(sp);
	gfx_delete_texture(&tmp);
}

int sprite_set_cg_from_asset(struct sact_sprite *sp, int cg_no)
{
	// RQ MOD (2.69.0): the cache's own pixels, uploaded at once, not a copy of them.
	bool owned;
	struct cg *cg = asset_cg_load_shared(cg_no, &owned);
	if (!cg)
		return 0;
	sprite_set_cg(sp, cg);
	sp->cg_no = cg_no;
	sp->rq_whole_cg = cg_no;
	if (owned)
		cg_free(cg);
	return 1;
}

int sprite_set_cg_2x_from_asset(struct sact_sprite *sp, int cg_no)
{
	struct cg *cg = asset_cg_load(cg_no);
	if (!cg)
		return 0;
	sprite_set_cg_2x(sp, cg);
	sp->cg_no = cg_no;
	cg_free(cg);
	return 1;
}

int sprite_set_cg_by_name(struct sact_sprite *sp, const char *name)
{
	struct cg *cg = asset_cg_load_by_name(name, &sp->cg_no);
	if (!cg)
		return 0;
	sprite_set_cg(sp, cg);
	sp->rq_whole_cg = sp->cg_no > 0 ? sp->cg_no : 0;
	cg_free(cg);
	return 1;
}

int sprite_set_cg_from_file(struct sact_sprite *sp, const char *path)
{
	struct cg *cg = cg_load_file(path);
	if (!cg)
		return 0;
	sprite_set_cg(sp, cg);
	cg_free(cg);
	return 1;
}

int sprite_save_cg(struct sact_sprite *sp, const char *path)
{
	return gfx_save_texture(sprite_get_texture(sp), path, ALCG_QNT);
}

/*
 * Attach pixel data to a sprite. The texture is initialized lazily.
 */
void sprite_init_color(struct sact_sprite *sp, int w, int h, int r, int g, int b, int a)
{
	sp->color = (SDL_Color) { .r = r, .g = g, .b = b, .a = (a >= 0 ? a : 255) };
	sp->rect.w = w;
	sp->rect.h = h;
	sp->rq_whole_cg = 0;
	sprite_drop_texture(sp);

	sp->sp.has_pixel = true;
	sp->sp.has_alpha = a >= 0;
	sp->sp.render = sprite_render;
	sp->sp.to_json = _sprite_to_json;
	sprite_dirty(sp);
}

void sprite_bind_unowned_texture(struct sact_sprite *sp, struct texture *tex)
{
	if (!sp || !tex || !tex->handle)
		return;
	if (sp->texture_unowned && sp->texture.handle == tex->handle) {
		sp->rect.w = tex->w;
		sp->rect.h = tex->h;
		sprite_dirty(sp);
		return;
	}
	sp->rq_whole_cg = 0;
	sprite_drop_texture(sp);
	sp->texture = *tex;
	sp->texture_unowned = true;
	sp->color = (SDL_Color){ 0, 0, 0, 0 };
	sp->rect.w = tex->w;
	sp->rect.h = tex->h;
	sp->sp.has_pixel = true;
	sp->sp.has_alpha = true;
	sp->sp.render = sprite_render;
	sp->sp.to_json = _sprite_to_json;
	sprite_dirty(sp);
}

void sprite_init_custom(struct sact_sprite *sp)
{
	sp->sp.render = sprite_render;
	sp->sp.to_json = _sprite_to_json;
}

/* RQ MOD (2.69.0): a setter given the values a sprite already has asks for no frame
 * (scene_sprite_settled); Rance Quest sets its menus' sprites again on every update. The colours
 * and the surface area ask for one when they change: they never did, and the menus' updates hid it. */
void sprite_set_pos(struct sact_sprite *sp, int x, int y)
{
	if (sp->rect.x == x && sp->rect.y == y && scene_sprite_settled(&sp->sp))
		return;
	sp->rect.x = x;
	sp->rect.y = y;
	sprite_dirty(sp);
}

void sprite_set_x(struct sact_sprite *sp, int x)
{
	if (sp->rect.x == x && scene_sprite_settled(&sp->sp))
		return;
	sp->rect.x = x;
	sprite_dirty(sp);
}

void sprite_set_y(struct sact_sprite *sp, int y)
{
	if (sp->rect.y == y && scene_sprite_settled(&sp->sp))
		return;
	sp->rect.y = y;
	sprite_dirty(sp);
}

void sprite_set_blend_rate(struct sact_sprite *sp, int rate)
{
	rate = max(0, min(255, rate));
	if (sp->blend_rate == rate && scene_sprite_settled(&sp->sp))
		return;
	sp->blend_rate = rate;
	sprite_dirty(sp);
}

void sprite_set_multiply_color(struct sact_sprite *sp, int r, int g, int b)
{
	r = max(0, min(255, r));
	g = max(0, min(255, g));
	b = max(0, min(255, b));
	if (sp->multiply_color.r == r && sp->multiply_color.g == g && sp->multiply_color.b == b)
		return;
	sp->multiply_color.r = r;
	sp->multiply_color.g = g;
	sp->multiply_color.b = b;
	sprite_dirty(sp);
}

void sprite_set_add_color(struct sact_sprite *sp, int r, int g, int b)
{
	r = max(0, min(255, r));
	g = max(0, min(255, g));
	b = max(0, min(255, b));
	if (sp->add_color.r == r && sp->add_color.g == g && sp->add_color.b == b)
		return;
	sp->add_color.r = r;
	sp->add_color.g = g;
	sp->add_color.b = b;
	sprite_dirty(sp);
}

void sprite_set_surface_area(struct sact_sprite *sp, int x, int y, int w, int h)
{
	if (sp->surface_area.x == x && sp->surface_area.y == y && sp->surface_area.w == w &&
	    sp->surface_area.h == h)
		return;
	sp->surface_area = (Rectangle) { x, y, w, h };
	sprite_dirty(sp);
}

int sprite_set_draw_method(struct sact_sprite *sp, enum draw_method method)
{
	if (sp->draw_method == method && scene_sprite_settled(&sp->sp))
		return 1;
	sp->draw_method = method;
	sprite_dirty(sp);
	return 1;
}

enum draw_method sprite_get_draw_method(struct sact_sprite *sp)
{
	return sp->draw_method;
}

void sprite_set_text_home(struct sact_sprite *sp, int x, int y)
{
	sp->text.home = (Point) { .x = x, .y = y };
	sprite_dirty(sp);
}

void sprite_set_text_line_space(struct sact_sprite *sp, int px)
{
	sp->text.line_space = px;
	sprite_dirty(sp);
}

void sprite_set_text_char_space(struct sact_sprite *sp, int px)
{
	sp->text.char_space = px;
	sprite_dirty(sp);
}

void sprite_set_text_pos(struct sact_sprite *sp, int x, int y)
{
	if (sp->text.pos.y != y)
		sp->text.current_line_height = 0;
	sp->text.pos = (Point) { .x = x, .y = y };
	sprite_dirty(sp);
}

void sprite_text_draw(struct sact_sprite *sp, struct string *text, struct text_style *ts)
{
	if (!sp->text.texture.handle) {
		gfx_init_texture_rgba(&sp->text.texture, sp->rect.w, sp->rect.h, COLOR(0, 0, 0, 0));
	}

	ts->font_spacing = sp->text.char_space;
	if (text && text->text)
		rq_ui_note_sprite_text(sp->no, text->text);
	sp->text.pos.x += gfx_render_text(&sp->text.texture, sp->text.pos.x, sp->text.pos.y, text->text, ts, false);
	if (sp->text.current_line_height < ts->size)
		sp->text.current_line_height = ts->size;
	sprite_dirty(sp);
}

void sprite_text_clear(struct sact_sprite *sp)
{
	rq_ui_clear_sprite_text(sp->no);
	gfx_delete_texture(&sp->text.texture);
	sprite_dirty(sp);
}

void sprite_text_home(struct sact_sprite *sp, int size)
{
	sp->text.pos = sp->text.home;
	sp->text.current_line_height = size;
	sprite_dirty(sp);
}

void sprite_text_new_line(struct sact_sprite *sp, int size)
{
	if (!size)
		size = sp->text.current_line_height;
	sp->text.pos = POINT(sp->text.home.x, sp->text.pos.y + size + sp->text.line_space);
	sp->text.current_line_height = 0;
	sprite_dirty(sp);
}

void sprite_text_copy(struct sact_sprite *dsp, struct sact_sprite *ssp)
{
	sprite_text_clear(dsp);
	if (ssp->text.texture.handle) {
		SDL_Color c = { 0, 0, 0, 0 };
		gfx_init_texture_rgba(&dsp->text.texture, dsp->rect.w, dsp->rect.h, c);
		gfx_copy(&dsp->text.texture, 0, 0, &ssp->text.texture, 0, 0, ssp->text.texture.w, ssp->text.texture.h);
		gfx_copy_amap(&dsp->text.texture, 0, 0, &ssp->text.texture, 0, 0, ssp->text.texture.w, ssp->text.texture.h);
	}
	dsp->text.home = ssp->text.home;
	dsp->text.pos = ssp->text.pos;
	dsp->text.char_space = ssp->text.char_space;
	dsp->text.line_space = ssp->text.line_space;
	dsp->text.current_line_height = ssp->text.current_line_height;
	sprite_dirty(dsp);
}

bool sprite_is_point_in_rect(struct sact_sprite *sp, int x, int y)
{
	Point p = POINT(x, y);
	return !!SDL_PointInRect(&p, &sp->rect);
}

bool sprite_is_point_in(struct sact_sprite *sp, int x, int y)
{
	if (!sprite_is_point_in_rect(sp, x, y))
		return 0;

	// check alpha
	struct texture *t = sprite_get_texture(sp);
	SDL_Color c = gfx_get_pixel(t, x - sp->rect.x, y - sp->rect.y);
	return !!c.a;
}

int sprite_get_amap_value(struct sact_sprite *sp, int x, int y)
{
	return gfx_get_pixel(sprite_get_texture(sp), x, y).a;
}

void sprite_get_pixel_value(struct sact_sprite *sp, int x, int y, int *r, int *g, int *b)
{
	SDL_Color c = gfx_get_pixel(sprite_get_texture(sp), x, y);
	*r = c.r;
	*g = c.g;
	*b = c.b;
}

void sprite_bind_plugin(struct sact_sprite *sp, struct draw_plugin *plugin)
{
	if (!sp->plugin && plugin)
		LIST_INSERT_HEAD(&sprites_with_plugins, sp, entry);
	else if (sp->plugin && !plugin)
		LIST_REMOVE(sp, entry);
	if (sp->plugin != plugin && sp->plugin && sp->plugin->free)
		sp->plugin->free(sp->plugin);
	sp->plugin = plugin;
}

void sprite_call_plugins(void)
{
	rq_prof_begin(RQ_PROF_PLUGIN);
	struct sact_sprite *sp;
	LIST_FOREACH(sp, &sprites_with_plugins, entry) {
		if (sp->plugin->update)
			sp->plugin->update(sp);
	}
	rq_prof_end(RQ_PROF_PLUGIN);
}
