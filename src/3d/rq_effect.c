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
 * rq_effect (rq_effect.h): an effect file of a mod's own, read into the objects of particle.c's
 * struct pae, field for field as particle.c reads a game's .pae:
 *
 *   kind       種類              billboard 0, model 1 (polygon object), shake 3 (camera quake)
 *   move       移動タイプ        fixed 0, straight 1 (linear), emitted 2 (emitter)
 *   from, to   位置              its two places; each unit 絶対位置 (point), ターゲット (target),
 *                                ボーン (bone), ランダム方向 (random), ランダム方向Ｙ＋ (random_up)
 *   ease       移動カーブ        1 even; the engine's 0 jumps to `to`, so 1 is the default
 *   pictures   テクスチャ        picture_frames: テクスチャアニメフレーム
 *   model      ポリゴン
 *   size       サイズ            a billboard's quad is 2 across, so its width in metres is halved
 *   sizes      サイズ2           stretch: サイズＸ, サイズＹ
 *   frames     フレーム          count: 個数
 *   fade_in    アルファフェードインフレーム, fade_out アルファフェードアウトフレーム
 *   turn       Ｘ/Ｙ/Ｚ軸自転角度 (degrees, from a particle's start to its end)
 *   orbit      Ｘ/Ｙ/Ｚ軸公転角度 and 公転距離
 *   arc        カーブＸ/Ｙ/Ｚ距離 (the engine bows a path by 4.9 t (1 - t) times it: 1.225 at the
 *              middle, so the file's arc, the bow at the middle, is divided by that)
 *   blend      ブレンドタイプ    normal 0, add 1
 *   up         アップベクトルタイプ  y 0, move 1, particle 2
 *   anchor     オフセットＸ, オフセットＹ
 *   emit       子フレーム (life), 子距離 (length), 子傾き and 子傾き２ (spread, as angles), 子生成開始
 *              and 子生成終了フレーム (frames), 子移動方向タイプ (inward), 方向タイプ (flat)
 *
 * The z of a place, a bone's offset and an arc is turned over, as particle.c's reader turns over
 * a .pae's. The fields the engine reads and never uses (停止フレーム, フレーム参照, ダメージ, the
 * サイズタイプ lists and the times) have no key.
 */

#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "system4.h"
#include "system4/cg.h"
#include "system4/hashtable.h"
#include "system4/utfsjis.h"

#include "3d_internal.h"
#include "rq_effect.h"
#include "rq_glb.h"
#include "rq_pixels.h"

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define MAX_PER_KIND 3
#define ARC_PEAK 1.225f
#define MAX_COORD 100.0
#define MAX_NAME 64
#define MAX_SIZE 100.0
#define MAX_TURN 36000.0
#define MAX_NAMED_BONES 32

struct effect_file {
	char *path;           /* from the mod's folder, "/" between its parts */
	bool model;
	uint8_t *data;        /* a picture's bytes */
	size_t size;
	int w, h;
	struct rq_glb *glb;   /* a model's, opened */
};

struct rq_effect {
	char *name;
	int nobjects;
	struct pae_object *objects;   /* textures: the pictures' paths; no polygon_name */
	int *model_file;              /* each object's model in files, or -1 */
	struct effect_file *files;
	int nfiles;
	size_t bytes;
	int first, last;
	int particles;
	bool play_bone;
	char *bones[MAX_NAMED_BONES];   /* UTF-8, distinct */
	int nbones;
};

/* ---- problems, as rq_layout.c reports them ---- */

struct kind {
	const char *what;
	bool error;
	int n;
};

struct ctx {
	struct rq_glb_report *report;
	struct kind *kinds;
	int nkinds;
	int nerrors;
	const char *name;
	const struct rq_effect_host *host;
	struct rq_effect *e;
	size_t pixels;
};

static void problem(struct ctx *c, bool error, const char *what, const char *fmt, ...)
{
	if (error)
		c->nerrors++;
	struct kind *k = NULL;
	for (int i = 0; i < c->nkinds; i++) {
		if (!strcmp(c->kinds[i].what, what) && c->kinds[i].error == error)
			k = &c->kinds[i];
	}
	if (!k) {
		c->kinds = xrealloc(c->kinds, (c->nkinds + 1) * sizeof *c->kinds);
		k = &c->kinds[c->nkinds++];
		k->what = what;
		k->error = error;
		k->n = 0;
	}
	if (++k->n > MAX_PER_KIND || !c->report)
		return;
	char text[600];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(text, sizeof text, fmt, ap);
	va_end(ap);
	struct rq_glb_report *r = c->report;
	r->problems = xrealloc(r->problems, (r->nproblems + 1) * sizeof *r->problems);
	r->problems[r->nproblems].error = error;
	r->problems[r->nproblems].text = xstrdup(text);
	r->problems[r->nproblems].what = what;
	r->nproblems++;
	if (error)
		r->nerrors++;
}

static void report_rest(struct ctx *c)
{
	for (int i = 0; c->report && i < c->nkinds; i++) {
		struct kind *k = &c->kinds[i];
		if (k->n <= MAX_PER_KIND)
			continue;
		char text[300];
		snprintf(text, sizeof text, "...and %d more %s", k->n - MAX_PER_KIND, k->what);
		struct rq_glb_report *r = c->report;
		r->problems = xrealloc(r->problems, (r->nproblems + 1) * sizeof *r->problems);
		r->problems[r->nproblems].error = k->error;
		r->problems[r->nproblems].text = xstrdup(text);
		r->problems[r->nproblems].what = k->what;
		r->nproblems++;
		if (k->error)
			r->nerrors += k->n - MAX_PER_KIND;
	}
	free(c->kinds);
	c->kinds = NULL;
	c->nkinds = 0;
}

#define SHAPE "effects of another shape"
#define FILES "effect files that cannot be read"

/* ---- values ---- */

static bool num(const cJSON *v, double lo, double hi, float *out)
{
	if (!cJSON_IsNumber(v) || !(v->valuedouble >= lo && v->valuedouble <= hi))
		return false;
	*out = (float)v->valuedouble;
	return true;
}

static bool whole(const cJSON *v, int lo, int hi, int *out)
{
	if (!cJSON_IsNumber(v) || !(v->valuedouble >= lo && v->valuedouble <= hi) || v->valuedouble != floor(v->valuedouble))
		return false;
	*out = (int)v->valuedouble;
	return true;
}

/* [x, y, z], each within lim. */
static bool vec3_of(const cJSON *v, double lim, float out[3])
{
	if (!cJSON_IsArray(v) || cJSON_GetArraySize(v) != 3)
		return false;
	for (int i = 0; i < 3; i++) {
		if (!num(cJSON_GetArrayItem(v, i), -lim, lim, &out[i]))
			return false;
	}
	return true;
}

/* A number, or [from, to]. */
static bool pair_of(const cJSON *v, double lo, double hi, float out[2])
{
	if (num(v, lo, hi, &out[0])) {
		out[1] = out[0];
		return true;
	}
	return cJSON_IsArray(v) && cJSON_GetArraySize(v) == 2 && num(cJSON_GetArrayItem(v, 0), lo, hi, &out[0]) &&
	       num(cJSON_GetArrayItem(v, 1), lo, hi, &out[1]);
}

static bool keys_known(struct ctx *c, const cJSON *v, const char *where, const char *const *keys, int n,
                       const char *list)
{
	for (const cJSON *k = v->child; k; k = k->next) {
		bool known = false;
		for (int i = 0; i < n; i++)
			known |= !strcmp(k->string, keys[i]);
		if (!known) {
			problem(c, true, "keys an effect does not have", "%s has a key \"%.40s\" RQ MOD does not know (%s)", where,
			        k->string, list);
			return false;
		}
	}
	return true;
}

/* ---- places ---- */

static void add_bone(struct ctx *c, const char *name)
{
	struct rq_effect *e = c->e;
	if (!name[0]) {
		e->play_bone = true;
		return;
	}
	for (int i = 0; i < e->nbones; i++) {
		if (!strcmp(e->bones[i], name))
			return;
	}
	if (e->nbones < MAX_NAMED_BONES)
		e->bones[e->nbones++] = xstrdup(name);
}

static const char *const PLACE_KEYS[] = { "point", "target", "bone", "offset", "random", "random_up" };

static bool read_unit(struct ctx *c, const char *where, const cJSON *v, struct particle_position_unit *u)
{
	float p[3] = { 0, 0, 0 };
	if (cJSON_IsArray(v)) {
		if (!vec3_of(v, MAX_COORD, p)) {
			problem(c, true, SHAPE, "%s: a point is [x, y, z] in metres, each -100 to 100", where);
			return false;
		}
		u->type = PARTICLE_POS_UNIT_ABSOLUTE;
		u->absolute[0] = p[0];
		u->absolute[1] = p[1];
		u->absolute[2] = -p[2];
		return true;
	}
	if (!cJSON_IsObject(v)) {
		problem(c, true, SHAPE, "%s must be a place: [x, y, z], { \"target\": [x, y, z] }, { \"bone\": \"name\" }, "
		        "{ \"random\": metres }, { \"random_up\": metres }, or a list of up to 3 of them, added", where);
		return false;
	}
	if (!keys_known(c, v, where, PLACE_KEYS, COUNT(PLACE_KEYS), "a place's keys: point, target, bone with offset, "
	                "random, random_up"))
		return false;
	const cJSON *jp = cJSON_GetObjectItemCaseSensitive(v, "point"), *jt = cJSON_GetObjectItemCaseSensitive(v, "target");
	const cJSON *jb = cJSON_GetObjectItemCaseSensitive(v, "bone"), *jo = cJSON_GetObjectItemCaseSensitive(v, "offset");
	const cJSON *jr = cJSON_GetObjectItemCaseSensitive(v, "random");
	const cJSON *ju = cJSON_GetObjectItemCaseSensitive(v, "random_up");
	int kinds = !!jp + !!jt + !!jb + !!jr + !!ju;
	if (kinds != 1) {
		problem(c, true, SHAPE, "%s takes one of point, target, bone, random and random_up (a list adds places: "
		        "[{ \"bone\": \"head\" }, { \"random\": 0.2 }])", where);
		return false;
	}
	if (jo && !jb) {
		problem(c, true, SHAPE, "%s: offset goes with bone (a target's place is its own offset)", where);
		return false;
	}
	if (jp || jt) {
		if (!vec3_of(jp ? jp : jt, MAX_COORD, p)) {
			problem(c, true, SHAPE, "%s: %s is [x, y, z] in metres, each -100 to 100", where, jp ? "point" : "target");
			return false;
		}
		if (jp) {
			u->type = PARTICLE_POS_UNIT_ABSOLUTE;
			u->absolute[0] = p[0];
			u->absolute[1] = p[1];
			u->absolute[2] = -p[2];
		} else {
			u->type = PARTICLE_POS_UNIT_TARGET;
			u->target.index = 0;
			u->target.offset[0] = p[0];
			u->target.offset[1] = p[1];
			u->target.offset[2] = -p[2];
		}
		return true;
	}
	if (jb) {
		if (!cJSON_IsString(jb) || strlen(jb->valuestring) > MAX_NAME) {
			problem(c, true, SHAPE, "%s: bone is a bone's name in the target's model, up to 64 bytes (\"\": the bone "
			        "rq.battle.play_effect names)", where);
			return false;
		}
		if (jo && !vec3_of(jo, MAX_COORD, p)) {
			problem(c, true, SHAPE, "%s: offset is [x, y, z] in metres from the bone, each -100 to 100", where);
			return false;
		}
		u->type = PARTICLE_POS_UNIT_BONE;
		u->bone.target_index = 0;
		u->bone.name = utf2sjis(jb->valuestring, 0);
		u->bone.offset[0] = p[0];
		u->bone.offset[1] = p[1];
		u->bone.offset[2] = -p[2];
		add_bone(c, jb->valuestring);
		return true;
	}
	float r;
	if (!num(jr ? jr : ju, 0, MAX_COORD, &r)) {
		problem(c, true, SHAPE, "%s: %s is how far from it in metres, 0 to 100", where, jr ? "random" : "random_up");
		return false;
	}
	u->type = jr ? PARTICLE_POS_UNIT_RAND : PARTICLE_POS_UNIT_RAND_POSITIVE_Y;
	u->rand.f = r;
	return true;
}

static void position_free(struct particle_position *pp)
{
	if (!pp)
		return;
	for (int i = 0; i < NR_PARTICLE_POSITION_UNITS; i++) {
		if (pp->units[i].type == PARTICLE_POS_UNIT_BONE)
			free(pp->units[i].bone.name);
	}
	free(pp);
}

static struct particle_position *position_copy(const struct particle_position *src)
{
	if (!src)
		return NULL;
	struct particle_position *pp = xmalloc(sizeof *pp);
	*pp = *src;
	for (int i = 0; i < NR_PARTICLE_POSITION_UNITS; i++) {
		if (pp->units[i].type == PARTICLE_POS_UNIT_BONE)
			pp->units[i].bone.name = xstrdup(src->units[i].bone.name);
	}
	return pp;
}

static bool position_same(const struct particle_position *a, const struct particle_position *b)
{
	for (int i = 0; i < NR_PARTICLE_POSITION_UNITS; i++) {
		const struct particle_position_unit *x = &a->units[i], *y = &b->units[i];
		if (x->type != y->type)
			return false;
		switch (x->type) {
		case PARTICLE_POS_UNIT_NONE:
			break;
		case PARTICLE_POS_UNIT_TARGET:
			if (memcmp(x->target.offset, y->target.offset, sizeof x->target.offset))
				return false;
			break;
		case PARTICLE_POS_UNIT_BONE:
			if (strcmp(x->bone.name, y->bone.name) || memcmp(x->bone.offset, y->bone.offset, sizeof x->bone.offset))
				return false;
			break;
		case PARTICLE_POS_UNIT_RAND:
		case PARTICLE_POS_UNIT_RAND_POSITIVE_Y:
			return false;   /* each particle draws its own */
		case PARTICLE_POS_UNIT_ABSOLUTE:
			if (memcmp(x->absolute, y->absolute, sizeof x->absolute))
				return false;
			break;
		}
	}
	return true;
}

static struct particle_position *read_position(struct ctx *c, const char *where, const cJSON *v)
{
	struct particle_position *pp = xcalloc(1, sizeof *pp);
	bool list = cJSON_IsArray(v) && cJSON_GetArraySize(v) > 0 && !cJSON_IsNumber(cJSON_GetArrayItem(v, 0));
	bool ok = true;
	if (list) {
		int n = cJSON_GetArraySize(v);
		if (n > NR_PARTICLE_POSITION_UNITS) {
			problem(c, true, SHAPE, "%s adds at most %d places", where, NR_PARTICLE_POSITION_UNITS);
			ok = false;
		}
		for (int i = 0; ok && i < n; i++) {
			char at[160];
			snprintf(at, sizeof at, "%s[%d]", where, i);
			ok = read_unit(c, at, cJSON_GetArrayItem(v, i), &pp->units[i]);
		}
	} else {
		ok = read_unit(c, where, v, &pp->units[0]);
	}
	if (!ok) {
		position_free(pp);
		return NULL;
	}
	return pp;
}

/* ---- files beside the effect file ---- */

static bool mod_path_ok(const char *p, char *out, size_t n)
{
	size_t len = strlen(p);
	if (!len || len >= n || len > 200 || p[0] == '/' || p[0] == '\\' || strchr(p, ':'))
		return false;
	for (size_t i = 0; i <= len; i++)
		out[i] = p[i] == '\\' ? '/' : p[i];
	const char *part = out;
	for (;;) {
		const char *end = strchr(part, '/');
		size_t pl = end ? (size_t)(end - part) : strlen(part);
		if (!pl || (pl == 1 && part[0] == '.') || (pl == 2 && part[0] == '.' && part[1] == '.'))
			return false;
		for (size_t i = 0; i < pl; i++) {
			if ((unsigned char)part[i] < ' ')
				return false;
		}
		if (!end)
			return true;
		part = end + 1;
	}
}

static bool ends_with(const char *s, const char *tail)
{
	size_t a = strlen(s), b = strlen(tail);
	if (a < b)
		return false;
	for (size_t i = 0; i < b; i++) {
		char x = s[a - b + i], y = tail[i];
		if ((x >= 'A' && x <= 'Z' ? x + 32 : x) != y)
			return false;
	}
	return true;
}

/* A file beside the effect file: rel from its folder, as a path of the mod's folder in out. */
static bool beside(const char *name, const char *rel, char *out, size_t n)
{
	char clean[256];
	if (!mod_path_ok(rel, clean, sizeof clean))
		return false;
	const char *s0 = strrchr(name, '/'), *s1 = strrchr(name, '\\');
	const char *slash = s0 && (!s1 || s0 > s1) ? s0 : s1;
	int dir = slash ? (int)(slash - name) : 0;
	int w = dir ? snprintf(out, n, "%.*s/%s", dir, name, clean) : snprintf(out, n, "%s", clean);
	for (char *q = out; *q; q++) {
		if (*q == '\\')
			*q = '/';
	}
	return w > 0 && (size_t)w < n;
}

static uint8_t *gltf_read(void *ctx, const char *path, size_t *size)
{
	const struct rq_effect_host *host = ctx;
	return host->mod_file(host->ctx, path, size, NULL, 0);
}

/* The file of a picture or a model, read once: its index in the effect's files, or -1 after an
 * error naming it. */
static int add_file(struct ctx *c, const char *where, const char *rel, bool model)
{
	struct rq_effect *e = c->e;
	char path[256];
	if (!beside(c->name, rel, path, sizeof path) ||
	    !(model ? ends_with(path, ".glb") || ends_with(path, ".gltf") : ends_with(path, ".png"))) {
		problem(c, true, SHAPE, "%s: \"%.80s\" must be a %s file beside the effect file, its path from the effect file's "
		        "folder", where, rel, model ? ".glb or .gltf" : ".png");
		return -1;
	}
	for (int i = 0; i < e->nfiles; i++) {
		if (strcmp(e->files[i].path, path))
			continue;
		if (e->files[i].model != model) {
			problem(c, true, SHAPE, "%s: %s is a picture and a model", where, path);
			return -1;
		}
		return i;
	}
	if (e->nfiles >= RQ_EFFECT_MAX_FILES) {
		problem(c, true, SHAPE, "%s: an effect names at most %d files", where, RQ_EFFECT_MAX_FILES);
		return -1;
	}
	if (!c->host || !c->host->mod_file) {
		problem(c, true, FILES, "%s: %s cannot be read here (no mod's folder)", where, path);
		return -1;
	}
	char why[300] = "";
	size_t size = 0;
	uint8_t *data = c->host->mod_file(c->host->ctx, path, &size, why, sizeof why);
	if (!data) {
		problem(c, true, FILES, "%s: %s cannot be read%s%s", where, path, why[0] ? ": " : "", why);
		return -1;
	}
	struct effect_file f = { 0 };
	f.model = model;
	if (!model) {
		int w = 0, h = 0;
		if (!rq_pixels_is_png(data, size) || !rq_pixels_png_size(data, size, &w, &h)) {
			problem(c, true, FILES, "%s: %s is not a PNG file", where, path);
			free(data);
			return -1;
		}
		if (w < 1 || h < 1 || w > RQ_EFFECT_PICTURE_SIDE || h > RQ_EFFECT_PICTURE_SIDE) {
			problem(c, true, SHAPE, "%s: %s is %d by %d pixels: an effect's picture is at most %d a side", where, path,
			        w, h, RQ_EFFECT_PICTURE_SIDE);
			free(data);
			return -1;
		}
		if (c->pixels + (size_t)w * h > RQ_EFFECT_MAX_PIXELS) {
			problem(c, true, SHAPE, "%s: %s: the effect's pictures hold more than %u pixels together (%u MB as the "
			        "game draws them)", where, path, RQ_EFFECT_MAX_PIXELS, RQ_EFFECT_MAX_PIXELS * 4 / (1024 * 1024));
			free(data);
			return -1;
		}
		c->pixels += (size_t)w * h;
		f.data = data;
		f.size = size;
		f.w = w;
		f.h = h;
	} else {
		struct rq_glb_report rep;
		memset(&rep, 0, sizeof rep);
		struct rq_glb *glb = rq_glb_open(data, size, path, gltf_read, (void *)c->host, &rep);
		free(data);
		if (!glb) {
			const char *first = "it is not a model RQ MOD reads";
			for (int i = 0; i < rep.nproblems; i++) {
				if (rep.problems[i].error) {
					first = rep.problems[i].text;
					break;
				}
			}
			problem(c, true, "effect models that are refused", "%s: its model %s is refused: %s", where, path, first);
			rq_glb_report_free(&rep);
			return -1;
		}
		rq_glb_report_free(&rep);
		struct rq_glb_info info;
		rq_glb_info(glb, &info);
		if (info.bones > 0 && info.skinned) {
			problem(c, true, "effect models that are refused", "%s: its model %s has a skin of %d bones: an effect's "
			        "model is drawn still (apply the armature and remove it in Blender)", where, path, info.bones);
			rq_glb_free(glb);
			return -1;
		}
		if (!info.meshes) {
			problem(c, true, "effect models that are refused", "%s: its model %s has no meshes", where, path);
			rq_glb_free(glb);
			return -1;
		}
		if (info.animations)
			problem(c, false, "effect models' animations", "%s: its model %s has %d animations, which an effect does not "
			        "play: the effect turns and moves it", where, path, info.animations);
		f.glb = glb;
		f.size = size;
	}
	f.path = xstrdup(path);
	e->bytes += f.size;
	e->files = xrealloc(e->files, (e->nfiles + 1) * sizeof *e->files);
	e->files[e->nfiles] = f;
	return e->nfiles++;
}

/* ---- objects ---- */

enum { K_BILLBOARD = 1, K_MODEL = 2, K_SHAKE = 4, K_ALL = 7, K_MOVING = 3 };

static const struct {
	const char *key;
	int kinds;
} OBJECT_KEYS[] = {
	{ "name", K_ALL },       { "kind", K_ALL },          { "frames", K_ALL },    { "count", K_MOVING },
	{ "move", K_MOVING },    { "from", K_MOVING },       { "to", K_MOVING },     { "ease", K_MOVING },
	{ "pictures", K_BILLBOARD }, { "picture_frames", K_BILLBOARD }, { "model", K_MODEL },
	{ "size", K_MOVING },    { "sizes", K_MOVING },      { "stretch", K_MOVING }, { "fade_in", K_MOVING },
	{ "fade_out", K_MOVING }, { "turn", K_MOVING },      { "orbit", K_MOVING },  { "arc", K_MOVING },
	{ "blend", K_MOVING },   { "up", K_BILLBOARD },      { "anchor", K_BILLBOARD }, { "emit", K_MOVING },
};

/* What the file gives for an object's size, made into the engine's fields once its pictures are
 * known. */
struct size_spec {
	float size[2];
	float *sizes;
	int nsizes;
	float stretch[2];
	bool stretched;
};

static float *float_list(struct ctx *c, const char *where, const cJSON *v, double lo, double hi, int max, int *n)
{
	if (!cJSON_IsArray(v) || cJSON_GetArraySize(v) < 1 || cJSON_GetArraySize(v) > max) {
		problem(c, true, SHAPE, "%s is a list of 1 to %d numbers, each %g to %g", where, max, lo, hi);
		return NULL;
	}
	int k = cJSON_GetArraySize(v);
	float *out = xcalloc(k, sizeof *out);
	for (int i = 0; i < k; i++) {
		if (!num(cJSON_GetArrayItem(v, i), lo, hi, &out[i])) {
			problem(c, true, SHAPE, "%s[%d] must be a number from %g to %g", where, i, lo, hi);
			free(out);
			return NULL;
		}
	}
	*n = k;
	return out;
}

static bool read_axes(struct ctx *c, const char *where, const cJSON *v, double lim, vec3_range *out)
{
	static const char *const AXES[] = { "x", "y", "z" };
	if (!cJSON_IsObject(v) || !keys_known(c, v, where, AXES, 3, "its keys: x, y, z"))
		goto bad;
	for (int a = 0; a < 3; a++) {
		const cJSON *j = cJSON_GetObjectItemCaseSensitive(v, AXES[a]);
		float p[2];
		if (!j)
			continue;
		if (!pair_of(j, -lim, lim, p)) {
			problem(c, true, SHAPE, "%s.%s is degrees, a number or [from, to], each -%g to %g", where, AXES[a], lim, lim);
			return false;
		}
		out->begin[a] = p[0];
		out->end[a] = p[1];
	}
	return true;
bad:
	if (!cJSON_IsObject(v))
		problem(c, true, SHAPE, "%s is { \"x\": degrees, \"y\": ..., \"z\": ... }, each a number or [from, to]", where);
	return false;
}

static bool read_orbit(struct ctx *c, const char *where, const cJSON *v, struct pae_object *po)
{
	static const char *const AXES[] = { "x", "y", "z" };
	static const char *const OKEYS[] = { "angle", "distance" };
	if (!cJSON_IsObject(v)) {
		problem(c, true, SHAPE, "%s is { \"y\": { \"angle\": [from, to], \"distance\": [from, to] } }, an axis or more",
		        where);
		return false;
	}
	if (!keys_known(c, v, where, AXES, 3, "its keys: x, y, z"))
		return false;
	for (int a = 0; a < 3; a++) {
		const cJSON *j = cJSON_GetObjectItemCaseSensitive(v, AXES[a]);
		char at[200];
		float ang[2] = { 0, 0 }, dist[2] = { 0, 0 };
		if (!j)
			continue;
		snprintf(at, sizeof at, "%s.%s", where, AXES[a]);
		if (!cJSON_IsObject(j) || !keys_known(c, j, at, OKEYS, 2, "its keys: angle, distance")) {
			if (!cJSON_IsObject(j))
				problem(c, true, SHAPE, "%s is { \"angle\": [from, to], \"distance\": [from, to] }", at);
			return false;
		}
		const cJSON *ja = cJSON_GetObjectItemCaseSensitive(j, "angle"), *jd = cJSON_GetObjectItemCaseSensitive(j, "distance");
		if (!ja || !pair_of(ja, -MAX_TURN, MAX_TURN, ang)) {
			problem(c, true, SHAPE, "%s.angle is degrees round the axis, a number or [from, to], each -%g to %g", at,
			        MAX_TURN, MAX_TURN);
			return false;
		}
		if (!ja || !jd || !pair_of(jd, 0, MAX_COORD, dist)) {
			problem(c, true, SHAPE, "%s.distance is metres from the axis, a number or [from, to], each 0 to 100", at);
			return false;
		}
		if (ang[0] == 0 && ang[1] == 0) {
			/* particle.c skips an axis whose angles are both 0 */
			problem(c, false, "orbits that do nothing", "%s: an angle of 0 from start to end leaves it off its orbit",
			        at);
		}
		po->revolution_angle.begin[a] = ang[0];
		po->revolution_angle.end[a] = ang[1];
		po->revolution_distance.begin[a] = dist[0];
		po->revolution_distance.end[a] = dist[1];
	}
	return true;
}

static bool read_emit(struct ctx *c, const char *where, const cJSON *v, struct pae_object *po)
{
	static const char *const EKEYS[] = { "frames", "life", "length", "spread", "inward", "flat" };
	if (!cJSON_IsObject(v)) {
		problem(c, true, SHAPE, "%s is { \"frames\": [from, to], \"life\": frames, \"length\": metres, \"spread\": "
		        "[degrees, degrees] }", where);
		return false;
	}
	if (!keys_known(c, v, where, EKEYS, COUNT(EKEYS), "its keys: frames, life, length, spread, inward, flat"))
		return false;
	const cJSON *jf = cJSON_GetObjectItemCaseSensitive(v, "frames"), *jl = cJSON_GetObjectItemCaseSensitive(v, "life");
	const cJSON *jn = cJSON_GetObjectItemCaseSensitive(v, "length"), *js = cJSON_GetObjectItemCaseSensitive(v, "spread");
	const cJSON *ji = cJSON_GetObjectItemCaseSensitive(v, "inward"), *jt = cJSON_GetObjectItemCaseSensitive(v, "flat");
	int f0, f1, life;
	float len = 1, spread[2] = { 0, 180 };
	if (!cJSON_IsArray(jf) || cJSON_GetArraySize(jf) != 2 || !whole(cJSON_GetArrayItem(jf, 0), 0, RQ_EFFECT_MAX_FRAMES, &f0) ||
	    !whole(cJSON_GetArrayItem(jf, 1), 0, RQ_EFFECT_MAX_FRAMES, &f1) || f1 < f0) {
		problem(c, true, SHAPE, "%s.frames is [from, to], whole frames 0 to %d: the particles are born evenly from the "
		        "first to the second", where, RQ_EFFECT_MAX_FRAMES);
		return false;
	}
	if (!whole(jl, 1, RQ_EFFECT_MAX_FRAMES, &life) || f1 + life > RQ_EFFECT_MAX_FRAMES) {
		problem(c, true, SHAPE, "%s.life is how many frames each particle lives, a whole number from 1, its last frame "
		        "(frames' to and life) at most %d", where, RQ_EFFECT_MAX_FRAMES);
		return false;
	}
	if (jn && !num(jn, -MAX_COORD, MAX_COORD, &len)) {
		problem(c, true, SHAPE, "%s.length is how far each particle goes in its life, in metres, -100 to 100", where);
		return false;
	}
	if (js && !pair_of(js, 0, 180, spread)) {
		problem(c, true, SHAPE, "%s.spread is the angle from the line from \"from\" to \"to\" at which each particle "
		        "leaves, in degrees from 0 (along it) to 180 (back), a number or [from, to]", where);
		return false;
	}
	if ((ji && !cJSON_IsBool(ji)) || (jt && !cJSON_IsBool(jt))) {
		problem(c, true, SHAPE, "%s.%s is true or false", where, ji && !cJSON_IsBool(ji) ? "inward" : "flat");
		return false;
	}
	po->child_create_begin_frame = (float)f0;
	po->child_create_end_frame = (float)f1;
	po->child_frame = life;
	po->child_length = len;
	/* particle.c turns a slope s (up to 1) into (1 + s) 90 degrees */
	po->child_begin_slope = spread[0] / 90.f - 1.f;
	po->child_end_slope = spread[1] / 90.f - 1.f;
	po->child_move_dir_type = ji && cJSON_IsTrue(ji) ? PARTICLE_CHILD_MOVE_DIR_REVERSE : PARTICLE_CHILD_MOVE_DIR_NORMAL;
	po->dir_type = jt && cJSON_IsTrue(jt) ? PARTICLE_DIR_TYPE_XY_PLANE : PARTICLE_DIR_TYPE_NORMAL;
	return true;
}

static bool read_object(struct ctx *c, int index, const cJSON *v, struct pae_object *po, int *model, struct size_spec *ss)
{
	char where[128];
	const cJSON *jname = cJSON_IsObject(v) ? cJSON_GetObjectItemCaseSensitive(v, "name") : NULL;
	if (cJSON_IsString(jname))
		snprintf(where, sizeof where, "objects[%d] (\"%.40s\")", index, jname->valuestring);
	else
		snprintf(where, sizeof where, "objects[%d]", index);
	if (!cJSON_IsObject(v)) {
		problem(c, true, SHAPE, "%s must be an object: { \"kind\": \"billboard\", \"frames\": [0, 30], ... }", where);
		return false;
	}
	if (jname && (!cJSON_IsString(jname) || !jname->valuestring[0] || strlen(jname->valuestring) > MAX_NAME)) {
		problem(c, true, SHAPE, "%s: name is a text of 1 to 64 bytes", where);
		return false;
	}
	po->name = utf2sjis(cJSON_IsString(jname) ? jname->valuestring : "", 0);

	const cJSON *jk = cJSON_GetObjectItemCaseSensitive(v, "kind");
	int kind = K_BILLBOARD;
	if (jk) {
		if (cJSON_IsString(jk) && !strcmp(jk->valuestring, "billboard"))
			kind = K_BILLBOARD;
		else if (cJSON_IsString(jk) && !strcmp(jk->valuestring, "model"))
			kind = K_MODEL;
		else if (cJSON_IsString(jk) && !strcmp(jk->valuestring, "shake"))
			kind = K_SHAKE;
		else {
			problem(c, true, SHAPE, "%s: kind is \"billboard\" (a picture facing the camera), \"model\" or \"shake\"",
			        where);
			return false;
		}
	}
	po->type = kind == K_MODEL ? PARTICLE_TYPE_POLYGON_OBJECT : kind == K_SHAKE ? PARTICLE_TYPE_CAMERA_QUAKE
	         : PARTICLE_TYPE_BILLBOARD;
	for (const cJSON *k = v->child; k; k = k->next) {
		int at = -1;
		for (int i = 0; i < COUNT(OBJECT_KEYS); i++) {
			if (!strcmp(k->string, OBJECT_KEYS[i].key))
				at = i;
		}
		if (at < 0) {
			problem(c, true, "keys an effect does not have", "%s has a key \"%.40s\" RQ MOD does not know (an object's "
			        "keys: name, kind, frames, count, move, from, to, ease, pictures, picture_frames, model, size, sizes, "
			        "stretch, fade_in, fade_out, turn, orbit, arc, blend, up, anchor, emit)", where, k->string);
			return false;
		}
		if (!(OBJECT_KEYS[at].kinds & kind)) {
			problem(c, true, "keys an effect does not have", "%s: a %s takes no %s%s", where,
			        kind == K_MODEL ? "model" : kind == K_SHAKE ? "shake" : "billboard", k->string,
			        kind == K_SHAKE ? " (a shake takes name, kind and frames: its strength is the game's)" : "");
			return false;
		}
	}

	const cJSON *jf = cJSON_GetObjectItemCaseSensitive(v, "frames");
	int f0, f1;
	if (!cJSON_IsArray(jf) || cJSON_GetArraySize(jf) != 2 || !whole(cJSON_GetArrayItem(jf, 0), 0, RQ_EFFECT_MAX_FRAMES, &f0) ||
	    !whole(cJSON_GetArrayItem(jf, 1), 0, RQ_EFFECT_MAX_FRAMES, &f1) || f1 <= f0) {
		problem(c, true, SHAPE, "%s needs frames, [first, end]: whole frames from 0 to %d at 30 a second, the first "
		        "below the end (drawn from the first up to the end)", where, RQ_EFFECT_MAX_FRAMES);
		return false;
	}
	po->begin_frame = f0;
	po->end_frame = f1;
	po->texture_anime_frame = 1.0f;
	po->move_curve = 1.0f;
	po->move_type = PARTICLE_MOVE_LINEAR;
	ss->size[0] = ss->size[1] = 1.f;
	ss->stretch[0] = ss->stretch[1] = 1.f;
	po->nr_particles = 1;   /* a shake draws nothing; one, as particle.c makes each object's */
	if (kind == K_SHAKE)
		return true;

	const cJSON *j;
	if ((j = cJSON_GetObjectItemCaseSensitive(v, "count")) && !whole(j, 1, RQ_EFFECT_MAX_COUNT, &po->nr_particles)) {
		problem(c, true, SHAPE, "%s: count is how many particles, a whole number from 1 to %d", where,
		        RQ_EFFECT_MAX_COUNT);
		return false;
	}
	if ((j = cJSON_GetObjectItemCaseSensitive(v, "move"))) {
		if (cJSON_IsString(j) && !strcmp(j->valuestring, "fixed"))
			po->move_type = PARTICLE_MOVE_FIXED;
		else if (cJSON_IsString(j) && !strcmp(j->valuestring, "straight"))
			po->move_type = PARTICLE_MOVE_LINEAR;
		else if (cJSON_IsString(j) && !strcmp(j->valuestring, "emitted"))
			po->move_type = PARTICLE_MOVE_EMITTER;
		else {
			problem(c, true, SHAPE, "%s: move is \"fixed\" (at from), \"straight\" (from to to) or \"emitted\" (born "
			        "along from to to, each leaving on its own way)", where);
			return false;
		}
	}
	char at[160];
	const cJSON *jfrom = cJSON_GetObjectItemCaseSensitive(v, "from"), *jto = cJSON_GetObjectItemCaseSensitive(v, "to");
	if (jfrom) {
		snprintf(at, sizeof at, "%s.from", where);
		if (!(po->position[0] = read_position(c, at, jfrom)))
			return false;
	} else {
		/* the effect's target's place */
		po->position[0] = xcalloc(1, sizeof *po->position[0]);
		po->position[0]->units[0].type = PARTICLE_POS_UNIT_TARGET;
	}
	if (jto) {
		snprintf(at, sizeof at, "%s.to", where);
		if (!(po->position[1] = read_position(c, at, jto)))
			return false;
	} else if (po->move_type == PARTICLE_MOVE_EMITTER) {
		problem(c, true, SHAPE, "%s: an emitted object needs to: its particles leave at their spread's angle from the line "
		        "from \"from\" to \"to\"", where);
		return false;
	} else {
		po->position[1] = position_copy(po->position[0]);
	}
	if ((j = cJSON_GetObjectItemCaseSensitive(v, "ease")) && !num(j, -8, 8, &po->move_curve)) {
		problem(c, true, SHAPE, "%s: ease is how it goes from from to to, -8 to 8: 1 evenly, 2 slow then fast, -2 fast "
		        "then slow, 0 at to all along", where);
		return false;
	}

	if (kind == K_BILLBOARD) {
		const cJSON *jp = cJSON_GetObjectItemCaseSensitive(v, "pictures");
		int n = cJSON_IsString(jp) ? 1 : cJSON_IsArray(jp) ? cJSON_GetArraySize(jp) : 0;
		if (n < 1 || n > RQ_EFFECT_MAX_FILES) {
			problem(c, true, SHAPE, "%s: a billboard needs pictures, a PNG beside the effect file or a list of 1 to %d, "
			        "shown in turn", where, RQ_EFFECT_MAX_FILES);
			return false;
		}
		po->textures = xcalloc(n, sizeof(char *));
		for (int i = 0; i < n; i++) {
			const cJSON *p = cJSON_IsString(jp) ? jp : cJSON_GetArrayItem(jp, i);
			snprintf(at, sizeof at, "%s.pictures[%d]", where, i);
			if (!cJSON_IsString(p)) {
				problem(c, true, SHAPE, "%s must be a PNG's path from the effect file's folder", at);
				return false;
			}
			int f = add_file(c, at, p->valuestring, false);
			if (f < 0)
				return false;
			po->textures[po->nr_textures++] = xstrdup(c->e->files[f].path);
		}
		if ((j = cJSON_GetObjectItemCaseSensitive(v, "picture_frames")) &&
		    !num(j, 0.01, RQ_EFFECT_MAX_FRAMES, &po->texture_anime_frame)) {
			problem(c, true, SHAPE, "%s: picture_frames is how many frames each picture shows, 0.01 to %d", where,
			        RQ_EFFECT_MAX_FRAMES);
			return false;
		}
	} else {
		const cJSON *jm = cJSON_GetObjectItemCaseSensitive(v, "model");
		if (!cJSON_IsString(jm)) {
			problem(c, true, SHAPE, "%s: a model object needs model, a .glb or .gltf beside the effect file", where);
			return false;
		}
		snprintf(at, sizeof at, "%s.model", where);
		if ((*model = add_file(c, at, jm->valuestring, true)) < 0)
			return false;
	}

	if ((j = cJSON_GetObjectItemCaseSensitive(v, "size")) && !pair_of(j, 0, MAX_SIZE, ss->size)) {
		problem(c, true, SHAPE, "%s: size is %s, 0 to 100, a number or [start, end] over each particle's life", where,
		        kind == K_BILLBOARD ? "the picture's width in metres" : "the model's scale (1: as made)");
		return false;
	}
	if ((j = cJSON_GetObjectItemCaseSensitive(v, "sizes"))) {
		snprintf(at, sizeof at, "%s.sizes", where);
		if (!(ss->sizes = float_list(c, at, j, 0, MAX_SIZE, RQ_EFFECT_MAX_FRAMES + 1, &ss->nsizes)))
			return false;
	}
	if ((j = cJSON_GetObjectItemCaseSensitive(v, "stretch"))) {
		if (!cJSON_IsArray(j) || cJSON_GetArraySize(j) != 2 || !num(cJSON_GetArrayItem(j, 0), 0, MAX_SIZE, &ss->stretch[0]) ||
		    !num(cJSON_GetArrayItem(j, 1), 0, MAX_SIZE, &ss->stretch[1])) {
			problem(c, true, SHAPE, "%s: stretch is [across, up], each 0 to 100: the size times them", where);
			return false;
		}
		ss->stretched = true;
	}
	if ((j = cJSON_GetObjectItemCaseSensitive(v, "fade_in")) && !num(j, 0, RQ_EFFECT_MAX_FRAMES, &po->alpha_fadein_frame)) {
		problem(c, true, SHAPE, "%s: fade_in is how many frames each particle takes to show, 0 to %d", where,
		        RQ_EFFECT_MAX_FRAMES);
		return false;
	}
	if ((j = cJSON_GetObjectItemCaseSensitive(v, "fade_out")) && !num(j, 0, RQ_EFFECT_MAX_FRAMES, &po->alpha_fadeout_frame)) {
		problem(c, true, SHAPE, "%s: fade_out is how many frames before its end each particle starts to fade, 0 to %d",
		        where, RQ_EFFECT_MAX_FRAMES);
		return false;
	}
	if ((j = cJSON_GetObjectItemCaseSensitive(v, "turn"))) {
		snprintf(at, sizeof at, "%s.turn", where);
		if (!read_axes(c, at, j, MAX_TURN, &po->rotation))
			return false;
	}
	if ((j = cJSON_GetObjectItemCaseSensitive(v, "orbit"))) {
		snprintf(at, sizeof at, "%s.orbit", where);
		if (!read_orbit(c, at, j, po))
			return false;
	}
	if ((j = cJSON_GetObjectItemCaseSensitive(v, "arc"))) {
		float a[3];
		if (!vec3_of(j, MAX_COORD, a)) {
			problem(c, true, SHAPE, "%s: arc is [x, y, z], how far in metres the way from from to to bows at its middle, "
			        "each -100 to 100", where);
			return false;
		}
		po->curve_length[0] = a[0] / ARC_PEAK;
		po->curve_length[1] = a[1] / ARC_PEAK;
		po->curve_length[2] = -a[2] / ARC_PEAK;
	}
	/* The engine orbits and bows only a moving object: a fixed one with an orbit or an arc is moved
	 * from its place to its place, held at its end all along (move_curve 0), so a random place is
	 * drawn once and it stays there while it turns round it or hops. */
	if (po->move_type == PARTICLE_MOVE_FIXED &&
	    (cJSON_GetObjectItemCaseSensitive(v, "orbit") || cJSON_GetObjectItemCaseSensitive(v, "arc"))) {
		po->move_type = PARTICLE_MOVE_LINEAR;
		po->move_curve = 0.f;
		if (jto) {
			position_free(po->position[1]);
			po->position[1] = position_copy(po->position[0]);
		}
	}
	if ((j = cJSON_GetObjectItemCaseSensitive(v, "blend"))) {
		if (cJSON_IsString(j) && !strcmp(j->valuestring, "normal"))
			po->blend_type = PARTICLE_BLEND_NORMAL;
		else if (cJSON_IsString(j) && !strcmp(j->valuestring, "add"))
			po->blend_type = PARTICLE_BLEND_ADDITIVE;
		else {
			problem(c, true, SHAPE, "%s: blend is \"normal\" or \"add\" (lightens what is behind, as fire and light)",
			        where);
			return false;
		}
	}
	if ((j = cJSON_GetObjectItemCaseSensitive(v, "up"))) {
		if (cJSON_IsString(j) && !strcmp(j->valuestring, "y"))
			po->up_vector_type = PARTICLE_UP_VECTOR_Y_AXIS;
		else if (cJSON_IsString(j) && !strcmp(j->valuestring, "move"))
			po->up_vector_type = PARTICLE_UP_VECTOR_OBJECT_MOVE;
		else if (cJSON_IsString(j) && !strcmp(j->valuestring, "particle"))
			po->up_vector_type = PARTICLE_UP_VECTOR_INSTANCE_MOVE;
		else {
			problem(c, true, SHAPE, "%s: up is the picture's up: \"y\" (the fight's), \"move\" (along from to to) or "
			        "\"particle\" (along each particle's own way)", where);
			return false;
		}
	}
	if ((j = cJSON_GetObjectItemCaseSensitive(v, "anchor"))) {
		float a[2];
		if (!cJSON_IsArray(j) || cJSON_GetArraySize(j) != 2 || !num(cJSON_GetArrayItem(j, 0), -1, 1, &a[0]) ||
		    !num(cJSON_GetArrayItem(j, 1), -1, 1, &a[1])) {
			problem(c, true, SHAPE, "%s: anchor is the picture's point on its place, [x, y], each -1 to 1: [0, 0] its "
			        "middle, [0, -1] its bottom's middle", where);
			return false;
		}
		po->offset_x = a[0];
		po->offset_y = a[1];
	}
	const cJSON *je = cJSON_GetObjectItemCaseSensitive(v, "emit");
	if (po->move_type == PARTICLE_MOVE_EMITTER) {
		snprintf(at, sizeof at, "%s.emit", where);
		if (!je) {
			problem(c, true, SHAPE, "%s: an emitted object needs emit: { \"frames\": [from, to], \"life\": frames, "
			        "\"length\": metres }", where);
			return false;
		}
		if (!read_emit(c, at, je, po))
			return false;
		if (position_same(po->position[0], po->position[1]))
			problem(c, false, "emitted objects with no way", "%s: from and to are the same place, so its particles have "
			        "no way to leave by and stay where they are born", where);
	} else if (je) {
		problem(c, true, SHAPE, "%s: emit goes with \"move\": \"emitted\"", where);
		return false;
	}
	return true;
}

/* The engine's size fields from what the file gives: a billboard's width halved (its quad is 2
 * across), its height by its first picture's proportions; a stretch other than [1, 1] needs the
 * per-frame list, made from size over the particle's life. */
static void make_sizes(struct rq_effect *e, struct pae_object *po, const struct size_spec *ss)
{
	bool billboard = po->type == PARTICLE_TYPE_BILLBOARD;
	float half = billboard ? 0.5f : 1.f;
	float sx = ss->stretch[0], sy = ss->stretch[1];
	if (billboard && po->nr_textures) {
		for (int i = 0; i < e->nfiles; i++) {
			if (!strcmp(e->files[i].path, po->textures[0])) {
				sy *= (float)e->files[i].h / (float)e->files[i].w;
				break;
			}
		}
	}
	bool stretch = sx != 1.f || sy != 1.f;
	if (ss->nsizes) {
		po->nr_sizes2 = ss->nsizes;
		po->sizes2 = xmalloc(ss->nsizes * sizeof(float));
		for (int i = 0; i < ss->nsizes; i++)
			po->sizes2[i] = ss->sizes[i] * half;
	} else if (stretch) {
		int life = po->move_type == PARTICLE_MOVE_EMITTER ? po->child_frame : po->end_frame - po->begin_frame;
		if (life < 1)
			life = 1;
		po->nr_sizes2 = life + 1;
		po->sizes2 = xmalloc(po->nr_sizes2 * sizeof(float));
		for (int i = 0; i <= life; i++)
			po->sizes2[i] = (ss->size[0] + (ss->size[1] - ss->size[0]) * (float)i / (float)life) * half;
	}
	if (po->nr_sizes2 && stretch) {
		po->nr_sizes_x = po->nr_sizes_y = 1;
		po->sizes_x = xmalloc(sizeof(float));
		po->sizes_y = xmalloc(sizeof(float));
		po->sizes_x[0] = sx;
		po->sizes_y[0] = sy;
	}
	po->size[0] = ss->size[0] * half;
	po->size[1] = ss->size[1] * half;
}

static void object_free(struct pae_object *po)
{
	free(po->name);
	for (int j = 0; j < NR_PARTICLE_POSITIONS; j++)
		position_free(po->position[j]);
	free(po->sizes2);
	free(po->sizes_x);
	free(po->sizes_y);
	for (int j = 0; j < po->nr_textures; j++)
		free(po->textures[j]);
	free(po->textures);
}

static void object_copy(const struct pae_object *src, struct pae_object *dst)
{
	*dst = *src;
	dst->name = xstrdup(src->name);
	for (int j = 0; j < NR_PARTICLE_POSITIONS; j++)
		dst->position[j] = position_copy(src->position[j]);
	if (src->nr_sizes2) {
		dst->sizes2 = xmalloc(src->nr_sizes2 * sizeof(float));
		memcpy(dst->sizes2, src->sizes2, src->nr_sizes2 * sizeof(float));
	}
	if (src->nr_sizes_x) {
		dst->sizes_x = xmalloc(src->nr_sizes_x * sizeof(float));
		memcpy(dst->sizes_x, src->sizes_x, src->nr_sizes_x * sizeof(float));
	}
	if (src->nr_sizes_y) {
		dst->sizes_y = xmalloc(src->nr_sizes_y * sizeof(float));
		memcpy(dst->sizes_y, src->sizes_y, src->nr_sizes_y * sizeof(float));
	}
	if (src->nr_textures) {
		dst->textures = xcalloc(src->nr_textures, sizeof(char *));
		for (int j = 0; j < src->nr_textures; j++)
			dst->textures[j] = xstrdup(src->textures[j]);
	}
	dst->polygon_name = NULL;
	dst->damages = NULL;
	dst->size_types = dst->size_x_types = dst->size_y_types = NULL;
	dst->model = NULL;
}

void rq_effect_free(struct rq_effect *e)
{
	if (!e)
		return;
	for (int i = 0; i < e->nobjects; i++)
		object_free(&e->objects[i]);
	free(e->objects);
	free(e->model_file);
	for (int i = 0; i < e->nfiles; i++) {
		free(e->files[i].path);
		free(e->files[i].data);
		rq_glb_free(e->files[i].glb);
	}
	free(e->files);
	for (int i = 0; i < e->nbones; i++)
		free(e->bones[i]);
	free(e->name);
	free(e);
}

struct rq_effect *rq_effect_read(const void *json, size_t size, const char *name, const struct rq_effect_host *host,
                                 struct rq_glb_report *report)
{
	struct ctx c = { 0 };
	c.report = report;
	c.name = name ? name : "";
	c.host = host;
	c.e = xcalloc(1, sizeof *c.e);
	c.e->name = xstrdup(c.name);
	struct rq_effect *e = c.e;
	cJSON *root = NULL;
	struct size_spec *specs = NULL;

	if (size > RQ_EFFECT_MAX_FILE) {
		problem(&c, true, SHAPE, "the file is %zu bytes: an effect file is at most %u KB", size, RQ_EFFECT_MAX_FILE / 1024);
		goto done;
	}
	{
		char *text = xmalloc(size + 1);
		memcpy(text, json, size);
		text[size] = 0;
		const char *start = text + (size >= 3 && (uint8_t)text[0] == 0xEF && (uint8_t)text[1] == 0xBB &&
		                            (uint8_t)text[2] == 0xBF ? 3 : 0);
		const char *end = NULL;
		root = strlen(start) == size - (size_t)(start - text) ? cJSON_ParseWithOpts(start, &end, 1) : NULL;
		if (!root) {
			int line = 1, col = 1;
			const char *at = end && end >= start && end <= start + strlen(start) ? end : start;
			for (const char *q = start; q < at; q++) {
				if (*q == '\n') {
					line++;
					col = 1;
				} else {
					col++;
				}
			}
			problem(&c, true, SHAPE, "it is not JSON: it breaks at line %d, column %d", line, col);
		}
		free(text);
		if (!root)
			goto done;
	}
	if (!cJSON_IsObject(root)) {
		problem(&c, true, SHAPE, "it must be an object: { \"objects\": [ ... ] }");
		goto done;
	}
	static const char *const TOP[] = { "$schema", "objects" };
	if (!keys_known(&c, root, "the file", TOP, COUNT(TOP), "an effect file's keys: $schema, objects"))
		goto done;
	const cJSON *jo = cJSON_GetObjectItemCaseSensitive(root, "objects");
	int n = cJSON_IsArray(jo) ? cJSON_GetArraySize(jo) : 0;
	if (n < 1 || n > RQ_EFFECT_MAX_OBJECTS) {
		problem(&c, true, SHAPE, "objects must be a list of 1 to %d objects", RQ_EFFECT_MAX_OBJECTS);
		goto done;
	}
	e->objects = xcalloc(n, sizeof *e->objects);
	e->model_file = xmalloc(n * sizeof(int));
	specs = xcalloc(n, sizeof *specs);
	for (int i = 0; i < n; i++) {
		e->model_file[i] = -1;
		e->nobjects = i + 1;
		if (!read_object(&c, i, cJSON_GetArrayItem(jo, i), &e->objects[i], &e->model_file[i], &specs[i]))
			goto done;
		make_sizes(e, &e->objects[i], &specs[i]);
		if (e->objects[i].type != PARTICLE_TYPE_CAMERA_QUAKE)
			e->particles += e->objects[i].nr_particles;
	}
	if (e->particles > RQ_EFFECT_MAX_PARTICLES) {
		problem(&c, true, SHAPE, "its objects have %d particles together: an effect has at most %d", e->particles,
		        RQ_EFFECT_MAX_PARTICLES);
		goto done;
	}
	e->first = INT32_MAX;
	e->last = INT32_MIN;
	for (int i = 0; i < e->nobjects; i++) {
		const struct pae_object *po = &e->objects[i];
		int last = po->end_frame;
		if (po->move_type == PARTICLE_MOVE_EMITTER && po->type != PARTICLE_TYPE_CAMERA_QUAKE &&
		    (int)po->child_create_end_frame + po->child_frame > last)
			last = (int)po->child_create_end_frame + po->child_frame;
		if (po->begin_frame < e->first)
			e->first = po->begin_frame;
		if (last > e->last)
			e->last = last;
	}

done:
	if (specs) {
		for (int i = 0; i < e->nobjects; i++)
			free(specs[i].sizes);
		free(specs);
	}
	cJSON_Delete(root);
	report_rest(&c);
	if (c.nerrors) {
		rq_effect_free(e);
		return NULL;
	}
	return e;
}

void rq_effect_info(const struct rq_effect *e, struct rq_effect_info *out)
{
	memset(out, 0, sizeof *out);
	out->objects = e->nobjects;
	for (int i = 0; i < e->nobjects; i++) {
		switch (e->objects[i].type) {
		case PARTICLE_TYPE_BILLBOARD:
			out->billboards++;
			break;
		case PARTICLE_TYPE_POLYGON_OBJECT:
			out->models++;
			break;
		default:
			out->shakes++;
			break;
		}
	}
	for (int i = 0; i < e->nfiles; i++) {
		if (e->files[i].model)
			out->model_files++;
		else
			out->pictures++;
	}
	out->particles = e->particles;
	out->first = e->first;
	out->last = e->last;
	out->bytes = e->bytes;
	out->play_bone = e->play_bone;
	out->bones = e->nbones;
}

const char *rq_effect_bone(const struct rq_effect *e, int i)
{
	return i >= 0 && i < e->nbones ? e->bones[i] : NULL;
}

/* ---- built for the 3D code ---- */

static GLuint upload(struct cg *cg)
{
	GLuint texture;
	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, cg->metrics.w, cg->metrics.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, cg->pixels);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glGenerateMipmap(GL_TEXTURE_2D);
	glBindTexture(GL_TEXTURE_2D, 0);
	return texture;
}

/* A model file's name under the effect's folder: its stem, in letters, digits, "_" and "-". */
static void model_path(const char *folder, const char *file, int index, char *out, size_t n)
{
	const char *base = strrchr(file, '/');
	base = base ? base + 1 : file;
	const char *dot = strrchr(base, '.');
	size_t len = dot && dot > base ? (size_t)(dot - base) : strlen(base);
	char stem[52];
	if (len > 48)
		len = 48;
	for (size_t i = 0; i < len; i++) {
		char ch = base[i];
		bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-';
		stem[i] = ok ? ch : '_';
	}
	stem[len] = '\0';
	snprintf(out, n, "%s\\%d_%s", folder, index, stem);
}

struct pae *rq_effect_pae(const struct rq_effect *e, struct archive *aar, const char *path, char *why, size_t why_len)
{
	struct pae *pae = xcalloc(1, sizeof *pae);
	pae->path = xstrdup(path);
	pae->textures = ht_create(16);
	pae->nr_objects = e->nobjects;
	pae->rq_places = true;
	pae->objects = xcalloc(e->nobjects, sizeof *pae->objects);
	for (int i = 0; i < e->nobjects; i++)
		object_copy(&e->objects[i], &pae->objects[i]);
	for (int i = 0; i < e->nfiles; i++) {
		const struct effect_file *f = &e->files[i];
		if (f->model)
			continue;
		char wtext[200] = "";
		struct cg *cg = rq_pixels_png(f->data, f->size, RQ_EFFECT_PICTURE_SIDE, wtext, sizeof wtext);
		if (!cg) {
			if (why)
				snprintf(why, why_len, "its picture %s cannot be read: %s", f->path, wtext);
			pae_free(pae);
			return NULL;
		}
		struct billboard_texture *bt = xcalloc(1, sizeof *bt);
		bt->texture = upload(cg);
		bt->has_alpha = cg->metrics.has_alpha;
		ht_put(pae->textures, f->path, bt);
		cg_free(cg);
	}
	for (int i = 0; i < e->nobjects; i++) {
		int k = e->model_file[i];
		if (k < 0)
			continue;
		char mpath[300];
		model_path(path, e->files[k].path, i, mpath, sizeof mpath);
		pae->objects[i].model = model_load_glb(aar, mpath, e->files[k].glb);
		if (!pae->objects[i].model) {
			if (why)
				snprintf(why, why_len, "its model %s cannot be built", e->files[k].path);
			pae_free(pae);
			return NULL;
		}
	}
	return pae;
}
