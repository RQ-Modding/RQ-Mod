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
 * rq_glb (rq_glb.h): a glTF file built into the game's model structures. How its parts become the
 * engine's:
 *
 * - Bones. With a skin, the skin's joints in its order (a .MOT's bones are the .POL's by index), a
 *   joint's parent its nearest ancestor among them. The engine's bone only moves and turns (struct
 *   mot_frame; model.c's inverse bind matrix is a turn times a move), so a joint's place at bind and
 *   in every frame must be a move, a turn and one size on all three axes, the same size at bind and
 *   in the frames: a size the whole skeleton shares, such as an armature at 0.01, cancels out.
 *   Without a skin, when an animation moves a mesh or a node above one, each mesh's node and the
 *   nodes above it are the bones, a mesh following its own node; the node's own size is kept in its
 *   points, so an animation must not change it. In a model with bones, a mesh no bone moves follows
 *   a bone of its own that stays still.
 * - Points. A skinned mesh's points are where the skin's bind puts them. Another mesh's are placed
 *   where the scene puts them at rest, turned and sized with its node, and follow the nearest joint
 *   above them (a part held in a hand).
 * - Animations, sampled at the game's 30 frames a second from their first key, each bone's frame
 *   the move and the turn from its parent bone, as reign.c's update_bones reads them.
 * - Materials and their pictures, under names this file gives ("m0.png", the texture frames
 *   "m0[1].png" model.c looks for, "m0-n.png" for a normal map...), each decoded when model.c loads
 *   it, with the material's colour factor and alpha mode applied. A cut at another alpha than 0.75
 *   is an alpha map of its own ("m0-a.png", from the colour's alpha), as the shader cuts at 0.75 only
 *   a colour's alpha and blends the alpha it keeps. A blend with rq_cut is drawn with the opaque
 *   meshes, cut by such a map where its alpha is under rq_cut and blended by the rest, as the game
 *   draws the leaves of its trees.
 * - The extras Rance Browser's export writes (rq_name, rq_flags, rq_edge, rq_material, rq_frames,
 *   rq_cut, rq_light_map, rq_normal_map, rq_specular, rq_order, rq_motions' txa...) give back what
 *   glTF has no word for, or what Blender drops (an unlit material's normal map). A picture they
 *   name is found with or without its extension, which Blender drops too.
 * - An animations file (rq_glb_open_moves): the bones are the game model's skeleton, each the node
 *   that has its game name and its rq_bone_id, else its name, else its id. A bone's frame is its
 *   node's place times the move from the node's rest to the bone's bind, so a bone deforms the
 *   game's mesh as the file's skin deforms its own: a rest the import changed (Blender's bone
 *   directions) changes nothing. A bone with no node keeps its bind's place from its parent.
 */

#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* JSON's numbers read without the C library's locale, which a decimal comma would break. */
static double rq_glb_atof(const char *s);
#define CGLTF_ATOF(str) rq_glb_atof(str)
#define CGLTF_IMPLEMENTATION
#include "cgltf.h"

#include "cJSON.h"
#include "system4.h"
#include "system4/cg.h"
#include "system4/utfsjis.h"

#include "3d_internal.h"
#include "rq_glb.h"
#include "rq_pixels.h"

#define FPS 30.0
/* How far a size may stray (a part in a hundred) and still be the same size. */
#define SIZE_TOLERANCE 0.01f
/* Problems of one kind written out; the rest are counted. */
#define MAX_PER_KIND 3

enum { MODE_STILL, MODE_SKIN, MODE_NODES, MODE_MOVES };
enum { ROLE_COLOR, ROLE_NORMAL, ROLE_LIGHT, ROLE_SPECULAR, ROLE_ALPHA };

struct glb_image {
	const uint8_t *data;   /* in a buffer of the file, or owned */
	size_t size;
	uint8_t *owned;
	int w, h;
	bool jpeg;
	bool checked, ok;
	/* a picture made at each load in the place of the bytes (rq_glb_image_maker) */
	rq_glb_make_fn make;
	void *make_arg;
	void (*make_done)(void *arg);
};

struct glb_picture {
	char name[24];
	int image;             /* -1: a picture of the colour alone */
	int role;
	float factor[4];       /* the colour's factor, sRGB encoded, and its alpha */
	int alpha_mode;        /* cgltf_alpha_mode */
	float cutoff;
};

struct glb_anim {
	char *name;            /* UTF-8 */
	int frames;
	struct mot *mot;       /* the .POL's bone order */
};

struct rq_glb {
	char *name;
	uint8_t *bytes;
	size_t size;
	cgltf_data *data;
	struct pol *pol;
	struct amt *amt;
	struct glb_anim *anims;
	int nanims;
	struct glb_image *images;
	int nimages;
	struct glb_picture *pics;
	int npics;
	struct rq_glb_info info;
	/* a room (rq_glb_open_room): its markers, its walk mesh as the collider, and each cell's walk
	 * triangle under its centre (-1: none), x + z * RQ_GLB_ROOM_CELLS */
	bool room;
	struct rq_glb_marks marks;
	struct collider *walk;
	int *cell_tri;
};

/* ---- the report ---- */

struct kind {
	const char *what;      /* what the problems are, for the count of the rest */
	bool error;
	int n;
};

struct bone_src {
	const cgltf_node *node;   /* NULL: the bone that stays still (an animations file: held at rest) */
	int parent;
	uint32_t id;              /* the .MOT's id: its index, or the game's (an animations file) */
	float size;               /* the size of its place at bind (an animations file: the node's rest) */
	float pos[3], rot[4];     /* its place at bind, without the size (an animations file: the node's rest) */
	float own[3];             /* without a skin: its node's own size, kept in the points */
	/* an animations file: with a node, the move from the node's rest to the game's bind; without
	 * one, the bind's place from its parent's bind (a bone with no parent: its bind) */
	float dpos[3], drot[4];
	char *name;               /* Shift-JIS, as the engine's */
};

struct build {
	struct rq_glb *glb;
	cgltf_data *d;
	const char *file;
	struct rq_glb_report *report;
	struct kind *kinds;
	int nkinds;
	int nerrors;
	rq_glb_read_fn read;
	void *ctx;

	bool *in_scene;            /* by node */
	float (*rest)[16];         /* by node: its place at rest, in the model */
	const cgltf_node **insts;  /* the scene's nodes with a mesh, in its order */
	int ninsts;

	int mode;
	const cgltf_skin *skin;
	int *bone_of;              /* by node: its bone, or -1 */
	struct bone_src *bones;
	int nbones;
	int still_bone;
	int *order;                /* an animations file: the bones, a parent before its children */
	int matched;               /* an animations file: the bones a node moves */

	int *mat_of;               /* by material (the last: none given): the .POL's, or -1 */
	bool *cut_blend;           /* by material: a blend drawn with the opaque meshes (rq_cut) */
	int nmats;
	int triangles;
	bool walk;

	bool room;                 /* rq_glb_open_room */
	/* the walk mesh's parts, joined: their points in the model (y up), their triangles, and each
	 * triangle's part, whose place the messages give */
	float (*walk_pos)[3];
	int walk_nv;
	uint32_t (*walk_tri)[3];
	int *walk_part;
	int walk_nt;
	struct walk_part {
		char *where;
		int first;             /* its first triangle */
	} *walk_parts;
	int walk_nparts;
};

static void problem(struct build *b, bool error, const char *what, const char *fmt, ...)
{
	if (error)
		b->nerrors++;
	struct kind *k = NULL;
	for (int i = 0; i < b->nkinds; i++) {
		if (!strcmp(b->kinds[i].what, what) && b->kinds[i].error == error)
			k = &b->kinds[i];
	}
	if (!k) {
		b->kinds = xrealloc(b->kinds, (b->nkinds + 1) * sizeof *b->kinds);
		k = &b->kinds[b->nkinds++];
		k->what = what;
		k->error = error;
		k->n = 0;
	}
	if (++k->n > MAX_PER_KIND || !b->report)
		return;
	char text[600];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(text, sizeof text, fmt, ap);
	va_end(ap);
	struct rq_glb_report *r = b->report;
	r->problems = xrealloc(r->problems, (r->nproblems + 1) * sizeof *r->problems);
	r->problems[r->nproblems].error = error;
	r->problems[r->nproblems].text = xstrdup(text);
	r->problems[r->nproblems].what = what;
	r->nproblems++;
	if (error)
		r->nerrors++;
}

/* The count of what was not written out, kind by kind. */
static void report_rest(struct build *b)
{
	for (int i = 0; b->report && i < b->nkinds; i++) {
		struct kind *k = &b->kinds[i];
		if (k->n <= MAX_PER_KIND)
			continue;
		char text[300];
		snprintf(text, sizeof text, "...and %d more %s", k->n - MAX_PER_KIND, k->what);
		struct rq_glb_report *r = b->report;
		r->problems = xrealloc(r->problems, (r->nproblems + 1) * sizeof *r->problems);
		r->problems[r->nproblems].error = k->error;
		r->problems[r->nproblems].text = xstrdup(text);
		r->problems[r->nproblems].what = k->what;
		r->nproblems++;
		if (k->error)
			r->nerrors += k->n - MAX_PER_KIND;
	}
}

void rq_glb_report_free(struct rq_glb_report *report)
{
	if (!report)
		return;
	for (int i = 0; i < report->nproblems; i++)
		free(report->problems[i].text);
	free(report->problems);
	memset(report, 0, sizeof *report);
}

/* ---- numbers, names ---- */

static double rq_glb_atof(const char *s)
{
	double sign = 1;
	if (*s == '-') {
		sign = -1;
		s++;
	} else if (*s == '+') {
		s++;
	}
	uint64_t m = 0;
	int digits = 0, exp10 = 0;
	for (; *s >= '0' && *s <= '9'; s++) {
		if (digits < 18) {
			m = m * 10 + (uint64_t)(*s - '0');
			if (m)
				digits++;
		} else {
			exp10++;
		}
	}
	if (*s == '.') {
		for (s++; *s >= '0' && *s <= '9'; s++) {
			if (digits < 18) {
				m = m * 10 + (uint64_t)(*s - '0');
				if (m)
					digits++;
				exp10--;
			}
		}
	}
	if (*s == 'e' || *s == 'E') {
		s++;
		int es = 1, e = 0;
		if (*s == '-') {
			es = -1;
			s++;
		} else if (*s == '+') {
			s++;
		}
		for (; *s >= '0' && *s <= '9'; s++) {
			if (e < 1000)
				e = e * 10 + (*s - '0');
		}
		exp10 += es * e;
	}
	return sign * (double)m * pow(10.0, exp10);
}

static int hex4(const char *p)
{
	int v = 0;
	for (int i = 0; i < 4; i++) {
		int c = (unsigned char)p[i];
		int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
		      : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
		if (d < 0)
			return -1;
		v = v * 16 + d;
	}
	return v;
}

/* cgltf hands over a string as the JSON spells it, escapes and all, and Blender's export writes
 * every character outside ASCII as \uXXXX: decoded in place to UTF-8, a surrogate pair as one
 * character and a lone half as U+FFFD. The text only gets shorter. */
static void unescape(char *s)
{
	if (!s || !strchr(s, '\\'))
		return;
	char *w = s;
	for (const char *r = s; *r;) {
		if (*r != '\\' || !r[1]) {
			*w++ = *r++;
			continue;
		}
		char e = r[1];
		r += 2;
		long c;
		switch (e) {
		case 'b': *w++ = '\b'; continue;
		case 'f': *w++ = '\f'; continue;
		case 'n': *w++ = '\n'; continue;
		case 'r': *w++ = '\r'; continue;
		case 't': *w++ = '\t'; continue;
		case 'u': break;
		default: *w++ = e; continue;   /* \" \\ \/ */
		}
		c = hex4(r);
		if (c < 0) {
			*w++ = '?';
			continue;
		}
		r += 4;
		if (c >= 0xD800 && c < 0xDC00 && r[0] == '\\' && r[1] == 'u') {
			long lo = hex4(r + 2);
			if (lo >= 0xDC00 && lo < 0xE000) {
				c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
				r += 6;
			}
		}
		if (c >= 0xD800 && c < 0xE000)
			c = 0xFFFD;
		if (c < 0x80) {
			*w++ = (char)c;
		} else if (c < 0x800) {
			*w++ = (char)(0xC0 | (c >> 6));
			*w++ = (char)(0x80 | (c & 0x3F));
		} else if (c < 0x10000) {
			*w++ = (char)(0xE0 | (c >> 12));
			*w++ = (char)(0x80 | ((c >> 6) & 0x3F));
			*w++ = (char)(0x80 | (c & 0x3F));
		} else {
			*w++ = (char)(0xF0 | (c >> 18));
			*w++ = (char)(0x80 | ((c >> 12) & 0x3F));
			*w++ = (char)(0x80 | ((c >> 6) & 0x3F));
			*w++ = (char)(0x80 | (c & 0x3F));
		}
	}
	*w = '\0';
}

/* Every name and URI the converter reads, decoded (the extras go through cJSON, which decodes). */
static void unescape_names(cgltf_data *d)
{
#define EACH(list, count) for (cgltf_size i = 0; i < d->count; i++) unescape(d->list[i].name)
	EACH(meshes, meshes_count);
	EACH(materials, materials_count);
	EACH(images, images_count);
	EACH(textures, textures_count);
	EACH(samplers, samplers_count);
	EACH(nodes, nodes_count);
	EACH(skins, skins_count);
	EACH(animations, animations_count);
	EACH(scenes, scenes_count);
	EACH(buffers, buffers_count);
#undef EACH
	for (cgltf_size i = 0; i < d->buffers_count; i++)
		unescape(d->buffers[i].uri);
	for (cgltf_size i = 0; i < d->images_count; i++)
		unescape(d->images[i].uri);
}

/* A name of the file (UTF-8, maybe broken) in the engine's Shift-JIS: what is not UTF-8, or has no
 * Shift-JIS, becomes "?". */
static char *sjis_name(const char *s, const char *fallback)
{
	if (!s || !s[0])
		s = fallback;
	size_t n = strlen(s);
	char *clean = xmalloc(n + 1);
	size_t o = 0;
	const uint8_t *p = (const uint8_t *)s;
	while (*p) {
		int len = *p < 0x80 ? 1 : (*p & 0xE0) == 0xC0 ? 2 : (*p & 0xF0) == 0xE0 ? 3 : (*p & 0xF8) == 0xF0 ? 4 : 0;
		bool ok = len > 0;
		for (int k = 1; ok && k < len; k++) {
			if ((p[k] & 0xC0) != 0x80)
				ok = false;
		}
		if (!ok || len == 4) {
			clean[o++] = '?';
			p += ok ? len : 1;
			continue;
		}
		memcpy(clean + o, p, len);
		o += len;
		p += len;
	}
	clean[o] = '\0';
	char *r = utf2sjis(clean, 0);
	free(clean);
	return r;
}

/* A name for the messages: the file's own, or what it is and its number. */
static const char *node_label(const struct build *b, const cgltf_node *n, char *buf, size_t len)
{
	if (n->name && n->name[0])
		snprintf(buf, len, "\"%s\"", n->name);
	else
		snprintf(buf, len, "node %d", (int)cgltf_node_index(b->d, n));
	return buf;
}

static const char *mesh_label(const struct build *b, const cgltf_node *n, char *buf, size_t len)
{
	if (n->name && n->name[0])
		snprintf(buf, len, "\"%s\"", n->name);
	else if (n->mesh && n->mesh->name && n->mesh->name[0])
		snprintf(buf, len, "\"%s\"", n->mesh->name);
	else
		snprintf(buf, len, "mesh %d", (int)cgltf_node_index(b->d, n));
	return buf;
}

static const char *image_label(const struct build *b, int i, char *buf, size_t len)
{
	const cgltf_image *im = &b->d->images[i];
	if (im->name && im->name[0])
		snprintf(buf, len, "\"%s\"", im->name);
	else if (im->uri && strncmp(im->uri, "data:", 5))
		snprintf(buf, len, "\"%s\"", im->uri);
	else
		snprintf(buf, len, "%d", i);
	return buf;
}

/* ---- extras ---- */

static cJSON *extras_json(const cgltf_extras *e)
{
	return e && e->data ? cJSON_Parse(e->data) : NULL;
}

static const char *json_string(const cJSON *o, const char *key)
{
	const cJSON *v = o ? cJSON_GetObjectItemCaseSensitive(o, key) : NULL;
	return cJSON_IsString(v) ? v->valuestring : NULL;
}

/* An array of n numbers; false when it is not one. */
static bool json_numbers(const cJSON *o, const char *key, float *out, int n)
{
	const cJSON *v = o ? cJSON_GetObjectItemCaseSensitive(o, key) : NULL;
	if (!cJSON_IsArray(v) || cJSON_GetArraySize(v) != n)
		return false;
	for (int i = 0; i < n; i++) {
		const cJSON *x = cJSON_GetArrayItem(v, i);
		if (!cJSON_IsNumber(x) || !isfinite(x->valuedouble))
			return false;
		out[i] = (float)x->valuedouble;
	}
	return true;
}

static bool json_number(const cJSON *o, const char *key, float *out)
{
	const cJSON *v = o ? cJSON_GetObjectItemCaseSensitive(o, key) : NULL;
	if (!cJSON_IsNumber(v) || !isfinite(v->valuedouble))
		return false;
	*out = (float)v->valuedouble;
	return true;
}

static bool json_true(const cJSON *o, const char *key)
{
	const cJSON *v = o ? cJSON_GetObjectItemCaseSensitive(o, key) : NULL;
	return cJSON_IsTrue(v) || (cJSON_IsNumber(v) && v->valuedouble != 0);
}

static const struct { uint32_t flag; const char *word; } mesh_words[] = {
	{ MESH_NOLIGHTING, "nolighting" }, { MESH_NOMAKESHADOW, "nomakeshadow" }, { MESH_ENVMAP, "env" },
	{ MESH_BOTH, "both" }, { MESH_SPRITE, "sprite" }, { MESH_BLEND_ADDITIVE, "additive" },
	{ MESH_NO_EDGE, "no_edge" }, { MESH_NO_HEIGHT_DETECTION, "no_height_detection" }, { MESH_ALPHA, "alpha" },
	{ MESH_HAS_LIGHT_UV, "light_uv" }, { MESH_NO_ZWRITE, "no_zwrite" }, { MESH_HEIGHT_DETECTION, "height_detection" },
	{ MESH_HAS_SPECULAR_COLOR, "specular_color" }, { MESH_HAS_SPECULAR_POWER, "specular_power" },
	{ MESH_NO_DRAWSHADOW, "no_drawshadow" },
};

static const struct { uint32_t flag; const char *word; } material_words[] = {
	{ MATERIAL_ALPHA, "alpha" }, { MATERIAL_SPRITE, "sprite" },
};

/* The flags an rq_flags string names, by a table of words; a word the table lacks is a note. */
#define parse_flags(b, s, table, where) parse_flags_(b, s, table, sizeof table / sizeof table[0], where)
static uint32_t parse_flags_(struct build *b, const char *s, const void *table_, size_t n, const char *where)
{
	const struct { uint32_t flag; const char *word; } *table = table_;
	uint32_t flags = 0;
	while (s && *s) {
		while (*s == ' ' || *s == ',')
			s++;
		const char *e = s;
		while (*e && *e != ' ' && *e != ',')
			e++;
		if (e == s)
			break;
		bool found = false;
		for (size_t i = 0; i < n; i++) {
			if (strlen(table[i].word) == (size_t)(e - s) && !strncmp(table[i].word, s, e - s)) {
				flags |= table[i].flag;
				found = true;
			}
		}
		if (!found)
			problem(b, false, "unknown flags left out", "%s: rq_flags names \"%.*s\", which the game does not "
			        "have; left out", where, (int)(e - s), s);
		s = e;
	}
	return flags;
}

/* ---- maths on plain arrays: matrices by columns, quaternions x y z w ---- */

static float dot3(const float *a, const float *b)
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static float len3(const float *a)
{
	return sqrtf(dot3(a, a));
}

static void cross3(const float *a, const float *b, float *o)
{
	float x = a[1] * b[2] - a[2] * b[1];
	float y = a[2] * b[0] - a[0] * b[2];
	float z = a[0] * b[1] - a[1] * b[0];
	o[0] = x;
	o[1] = y;
	o[2] = z;
}

static void m4_identity(float m[16])
{
	memset(m, 0, 16 * sizeof(float));
	m[0] = m[5] = m[10] = m[15] = 1;
}

/* o = a b (o may be a or b) */
static void m4_mul(const float a[16], const float b[16], float o[16])
{
	float r[16];
	for (int c = 0; c < 4; c++) {
		for (int i = 0; i < 4; i++)
			r[c * 4 + i] = a[i] * b[c * 4] + a[4 + i] * b[c * 4 + 1] + a[8 + i] * b[c * 4 + 2] + a[12 + i] * b[c * 4 + 3];
	}
	memcpy(o, r, sizeof r);
}

static bool m4_inv(const float m[16], float out[16])
{
	double inv[16];
	inv[0] = (double)m[5] * m[10] * m[15] - (double)m[5] * m[11] * m[14] - (double)m[9] * m[6] * m[15] + (double)m[9] * m[7] * m[14] + (double)m[13] * m[6] * m[11] - (double)m[13] * m[7] * m[10];
	inv[4] = -(double)m[4] * m[10] * m[15] + (double)m[4] * m[11] * m[14] + (double)m[8] * m[6] * m[15] - (double)m[8] * m[7] * m[14] - (double)m[12] * m[6] * m[11] + (double)m[12] * m[7] * m[10];
	inv[8] = (double)m[4] * m[9] * m[15] - (double)m[4] * m[11] * m[13] - (double)m[8] * m[5] * m[15] + (double)m[8] * m[7] * m[13] + (double)m[12] * m[5] * m[11] - (double)m[12] * m[7] * m[9];
	inv[12] = -(double)m[4] * m[9] * m[14] + (double)m[4] * m[10] * m[13] + (double)m[8] * m[5] * m[14] - (double)m[8] * m[6] * m[13] - (double)m[12] * m[5] * m[10] + (double)m[12] * m[6] * m[9];
	inv[1] = -(double)m[1] * m[10] * m[15] + (double)m[1] * m[11] * m[14] + (double)m[9] * m[2] * m[15] - (double)m[9] * m[3] * m[14] - (double)m[13] * m[2] * m[11] + (double)m[13] * m[3] * m[10];
	inv[5] = (double)m[0] * m[10] * m[15] - (double)m[0] * m[11] * m[14] - (double)m[8] * m[2] * m[15] + (double)m[8] * m[3] * m[14] + (double)m[12] * m[2] * m[11] - (double)m[12] * m[3] * m[10];
	inv[9] = -(double)m[0] * m[9] * m[15] + (double)m[0] * m[11] * m[13] + (double)m[8] * m[1] * m[15] - (double)m[8] * m[3] * m[13] - (double)m[12] * m[1] * m[11] + (double)m[12] * m[3] * m[9];
	inv[13] = (double)m[0] * m[9] * m[14] - (double)m[0] * m[10] * m[13] - (double)m[8] * m[1] * m[14] + (double)m[8] * m[2] * m[13] + (double)m[12] * m[1] * m[10] - (double)m[12] * m[2] * m[9];
	inv[2] = (double)m[1] * m[6] * m[15] - (double)m[1] * m[7] * m[14] - (double)m[5] * m[2] * m[15] + (double)m[5] * m[3] * m[14] + (double)m[13] * m[2] * m[7] - (double)m[13] * m[3] * m[6];
	inv[6] = -(double)m[0] * m[6] * m[15] + (double)m[0] * m[7] * m[14] + (double)m[4] * m[2] * m[15] - (double)m[4] * m[3] * m[14] - (double)m[12] * m[2] * m[7] + (double)m[12] * m[3] * m[6];
	inv[10] = (double)m[0] * m[5] * m[15] - (double)m[0] * m[7] * m[13] - (double)m[4] * m[1] * m[15] + (double)m[4] * m[3] * m[13] + (double)m[12] * m[1] * m[7] - (double)m[12] * m[3] * m[5];
	inv[14] = -(double)m[0] * m[5] * m[14] + (double)m[0] * m[6] * m[13] + (double)m[4] * m[1] * m[14] - (double)m[4] * m[2] * m[13] - (double)m[12] * m[1] * m[6] + (double)m[12] * m[2] * m[5];
	inv[3] = -(double)m[1] * m[6] * m[11] + (double)m[1] * m[7] * m[10] + (double)m[5] * m[2] * m[11] - (double)m[5] * m[3] * m[10] - (double)m[9] * m[2] * m[7] + (double)m[9] * m[3] * m[6];
	inv[7] = (double)m[0] * m[6] * m[11] - (double)m[0] * m[7] * m[10] - (double)m[4] * m[2] * m[11] + (double)m[4] * m[3] * m[10] + (double)m[8] * m[2] * m[7] - (double)m[8] * m[3] * m[6];
	inv[11] = -(double)m[0] * m[5] * m[11] + (double)m[0] * m[7] * m[9] + (double)m[4] * m[1] * m[11] - (double)m[4] * m[3] * m[9] - (double)m[8] * m[1] * m[7] + (double)m[8] * m[3] * m[5];
	inv[15] = (double)m[0] * m[5] * m[10] - (double)m[0] * m[6] * m[9] - (double)m[4] * m[1] * m[10] + (double)m[4] * m[2] * m[9] + (double)m[8] * m[1] * m[6] - (double)m[8] * m[2] * m[5];
	double det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
	if (!isfinite(det) || fabs(det) < 1e-30)
		return false;
	for (int i = 0; i < 16; i++)
		out[i] = (float)(inv[i] / det);
	return true;
}

static void m4_point(const float m[16], const float p[3], float o[3])
{
	float r[3];
	for (int i = 0; i < 3; i++)
		r[i] = m[i] * p[0] + m[4 + i] * p[1] + m[8 + i] * p[2] + m[12 + i];
	memcpy(o, r, sizeof r);
}

static float m4_det3(const float m[16])
{
	float c[3];
	cross3(m, m + 4, c);
	return dot3(c, m + 8);
}

/* A normal through m: by the inverse transpose of m's three columns, kept facing out. */
static void m4_normal(const float m[16], const float n[3], float o[3])
{
	float a[3], b[3], c[3];
	cross3(m + 4, m + 8, a);
	cross3(m + 8, m, b);
	cross3(m, m + 4, c);
	float s = m4_det3(m) < 0 ? -1.0f : 1.0f;
	float r[3];
	for (int i = 0; i < 3; i++)
		r[i] = s * (a[i] * n[0] + b[i] * n[1] + c[i] * n[2]);
	float l = len3(r);
	if (l > 0 && isfinite(l)) {
		o[0] = r[0] / l;
		o[1] = r[1] / l;
		o[2] = r[2] / l;
	} else {
		o[0] = 0;
		o[1] = 1;
		o[2] = 0;
	}
}

static void q_normalize(float q[4])
{
	float l = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
	if (l > 0 && isfinite(l)) {
		for (int i = 0; i < 4; i++)
			q[i] /= l;
	} else {
		q[0] = q[1] = q[2] = 0;
		q[3] = 1;
	}
}

static void q_mul(const float a[4], const float b[4], float o[4])
{
	float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
	float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
	float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
	float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
	o[0] = x;
	o[1] = y;
	o[2] = z;
	o[3] = w;
}

static void q_rotate(const float q[4], const float v[3], float o[3])
{
	float tx = 2 * (q[1] * v[2] - q[2] * v[1]);
	float ty = 2 * (q[2] * v[0] - q[0] * v[2]);
	float tz = 2 * (q[0] * v[1] - q[1] * v[0]);
	float r[3] = {
		v[0] + q[3] * tx + (q[1] * tz - q[2] * ty),
		v[1] + q[3] * ty + (q[2] * tx - q[0] * tz),
		v[2] + q[3] * tz + (q[0] * ty - q[1] * tx),
	};
	memcpy(o, r, sizeof r);
}

static void q_slerp(const float a[4], const float b_[4], float t, float o[4])
{
	float b[4] = { b_[0], b_[1], b_[2], b_[3] };
	float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
	if (d < 0) {
		for (int i = 0; i < 4; i++)
			b[i] = -b[i];
		d = -d;
	}
	float wa, wb;
	if (d > 0.9995f) {
		wa = 1 - t;
		wb = t;
	} else {
		float th = acosf(d), sn = sinf(th);
		wa = sinf((1 - t) * th) / sn;
		wb = sinf(t * th) / sn;
	}
	for (int i = 0; i < 4; i++)
		o[i] = wa * a[i] + wb * b[i];
	q_normalize(o);
}

/* A turn from three axes that are a turn (columns of length 1, at right angles). */
static void q_from_axes(const float c0[3], const float c1[3], const float c2[3], float q[4])
{
	float m00 = c0[0], m11 = c1[1], m22 = c2[2];
	float tr = m00 + m11 + m22;
	if (tr > 0) {
		float s = sqrtf(tr + 1.0f) * 2;
		q[3] = 0.25f * s;
		q[0] = (c1[2] - c2[1]) / s;
		q[1] = (c2[0] - c0[2]) / s;
		q[2] = (c0[1] - c1[0]) / s;
	} else if (m00 > m11 && m00 > m22) {
		float s = sqrtf(1.0f + m00 - m11 - m22) * 2;
		q[3] = (c1[2] - c2[1]) / s;
		q[0] = 0.25f * s;
		q[1] = (c1[0] + c0[1]) / s;
		q[2] = (c2[0] + c0[2]) / s;
	} else if (m11 > m22) {
		float s = sqrtf(1.0f + m11 - m00 - m22) * 2;
		q[3] = (c2[0] - c0[2]) / s;
		q[0] = (c1[0] + c0[1]) / s;
		q[1] = 0.25f * s;
		q[2] = (c2[1] + c1[2]) / s;
	} else {
		float s = sqrtf(1.0f + m22 - m00 - m11) * 2;
		q[3] = (c0[1] - c1[0]) / s;
		q[0] = (c2[0] + c0[2]) / s;
		q[1] = (c2[1] + c1[2]) / s;
		q[2] = 0.25f * s;
	}
	q_normalize(q);
}

static void m4_trs(const float t[3], const float q_[4], const float s[3], float m[16])
{
	float q[4] = { q_[0], q_[1], q_[2], q_[3] };
	q_normalize(q);
	float x = q[0], y = q[1], z = q[2], w = q[3];
	m[0] = (1 - 2 * (y * y + z * z)) * s[0];
	m[1] = 2 * (x * y + z * w) * s[0];
	m[2] = 2 * (x * z - y * w) * s[0];
	m[3] = 0;
	m[4] = 2 * (x * y - z * w) * s[1];
	m[5] = (1 - 2 * (x * x + z * z)) * s[1];
	m[6] = 2 * (y * z + x * w) * s[1];
	m[7] = 0;
	m[8] = 2 * (x * z + y * w) * s[2];
	m[9] = 2 * (y * z - x * w) * s[2];
	m[10] = (1 - 2 * (x * x + y * y)) * s[2];
	m[11] = 0;
	m[12] = t[0];
	m[13] = t[1];
	m[14] = t[2];
	m[15] = 1;
}

/* A place as a move, a turn and one size on all three axes. False when it is not one: sizes that
 * differ by axis, a shear, a mirror, a size of 0. axes gets the three sizes. */
static bool split_similar(const float m[16], float pos[3], float rot[4], float *size, float axes[3])
{
	float l[3] = { len3(m), len3(m + 4), len3(m + 8) };
	if (axes)
		memcpy(axes, l, sizeof l);
	pos[0] = m[12];
	pos[1] = m[13];
	pos[2] = m[14];
	float s = (l[0] + l[1] + l[2]) / 3;
	*size = s;
	rot[0] = rot[1] = rot[2] = 0;
	rot[3] = 1;
	if (!isfinite(s) || s < 1e-6f || !isfinite(pos[0]) || !isfinite(pos[1]) || !isfinite(pos[2]))
		return false;
	if (fabsf(m[3]) > 1e-4f || fabsf(m[7]) > 1e-4f || fabsf(m[11]) > 1e-4f || fabsf(m[15] - 1) > 1e-4f)
		return false;
	float c[3][3];
	for (int i = 0; i < 3; i++) {
		if (l[i] < 1e-12f)
			return false;
		for (int k = 0; k < 3; k++)
			c[i][k] = m[i * 4 + k] / l[i];
	}
	bool ok = fabsf(l[0] - s) <= SIZE_TOLERANCE * s && fabsf(l[1] - s) <= SIZE_TOLERANCE * s
	          && fabsf(l[2] - s) <= SIZE_TOLERANCE * s
	          && fabsf(dot3(c[0], c[1])) <= SIZE_TOLERANCE && fabsf(dot3(c[0], c[2])) <= SIZE_TOLERANCE
	          && fabsf(dot3(c[1], c[2])) <= SIZE_TOLERANCE;
	float x[3];
	cross3(c[0], c[1], x);
	if (dot3(x, c[2]) <= 0)
		ok = false;
	/* the turn from the axes made square again */
	float a[3], b2[3], c3[3];
	memcpy(a, c[0], sizeof a);
	cross3(c[2], a, b2);
	float lb = len3(b2);
	if (lb < 1e-6f)
		return false;
	for (int i = 0; i < 3; i++)
		b2[i] /= lb;
	cross3(a, b2, c3);
	q_from_axes(a, b2, c3, rot);
	return ok;
}

/* ---- the scene ---- */

/* A node's place in its parent at rest: its move, turn and size. */
static void node_trs(const cgltf_node *n, float t[3], float r[4], float s[3])
{
	if (n->has_matrix) {
		float size;
		float axes[3];
		split_similar(n->matrix, t, r, &size, axes);
		memcpy(s, axes, sizeof axes);
		return;
	}
	memcpy(t, n->translation, 3 * sizeof(float));
	memcpy(r, n->rotation, 4 * sizeof(float));
	q_normalize(r);
	memcpy(s, n->scale, 3 * sizeof(float));
}

static void node_local(const cgltf_node *n, float m[16])
{
	if (n->has_matrix) {
		memcpy(m, n->matrix, 16 * sizeof(float));
		return;
	}
	m4_trs(n->translation, n->rotation, n->scale, m);
}

static void mark_scene(struct build *b, const cgltf_node *n, int depth)
{
	int i = (int)cgltf_node_index(b->d, n);
	if (b->in_scene[i] || depth > 1000)
		return;
	b->in_scene[i] = true;
	if (n->mesh) {
		b->insts = xrealloc(b->insts, (b->ninsts + 1) * sizeof *b->insts);
		b->insts[b->ninsts++] = n;
	}
	for (cgltf_size k = 0; k < n->children_count; k++)
		mark_scene(b, n->children[k], depth + 1);
}

struct ordered {
	float key;
	int place;
	const cgltf_node *node;
};

static int ordered_cmp(const void *p, const void *q)
{
	const struct ordered *a = p, *b = q;
	if (a->key != b->key)
		return a->key < b->key ? -1 : 1;
	return a->place - b->place;
}

/* The order the engine draws the meshes in, which a blended mesh shows (it draws them in its list's
 * order): the scene's, unless their nodes give rq_order, a number (those with one first, from the
 * smallest; equal numbers, and those without one, in the scene's order). Blender writes a file's
 * meshes in the order of their names; the export writes the game's order as rq_order. */
static void order_meshes(struct build *b)
{
	struct ordered *o = xmalloc(b->ninsts * sizeof *o);
	bool any = false;
	for (int i = 0; i < b->ninsts; i++) {
		cJSON *ex = extras_json(&b->insts[i]->extras);
		if (!ex)
			ex = extras_json(&b->insts[i]->mesh->extras);
		float v = 0;
		o[i].key = INFINITY;
		if (json_number(ex, "rq_order", &v) && isfinite(v)) {
			o[i].key = v;
			any = true;
		}
		o[i].place = i;
		o[i].node = b->insts[i];
		cJSON_Delete(ex);
	}
	if (any) {
		qsort(o, b->ninsts, sizeof *o, ordered_cmp);
		for (int i = 0; i < b->ninsts; i++)
			b->insts[i] = o[i].node;
	}
	free(o);
}

static bool read_scene(struct build *b)
{
	cgltf_data *d = b->d;
	b->in_scene = xcalloc(d->nodes_count + 1, sizeof *b->in_scene);
	b->rest = xcalloc(d->nodes_count + 1, sizeof *b->rest);
	for (cgltf_size i = 0; i < d->nodes_count; i++) {
		/* cgltf_validate refused a loop of parents */
		float m[16], p[16];
		node_local(&d->nodes[i], m);
		for (const cgltf_node *a = d->nodes[i].parent; a; a = a->parent) {
			node_local(a, p);
			m4_mul(p, m, m);
		}
		memcpy(b->rest[i], m, sizeof m);
	}
	const cgltf_scene *scene = d->scene ? d->scene : d->scenes_count ? &d->scenes[0] : NULL;
	if (scene) {
		for (cgltf_size i = 0; i < scene->nodes_count; i++)
			mark_scene(b, scene->nodes[i], 0);
	} else {
		for (cgltf_size i = 0; i < d->nodes_count; i++) {
			if (!d->nodes[i].parent)
				mark_scene(b, &d->nodes[i], 0);
		}
	}
	if (d->scenes_count > 1)
		problem(b, false, "other scenes left out", "the file has %d scenes: only \"%s\" is read", (int)d->scenes_count,
		        scene && scene->name ? scene->name : "the first");
	if (b->mode == MODE_MOVES) {
		/* the game model's own meshes are drawn */
		if (b->ninsts)
			problem(b, false, "meshes left out", "the file's %d mesh%s left out: an animations file moves the game "
			        "model's own", b->ninsts, b->ninsts == 1 ? " is" : "es are");
		return true;
	}
	if (!b->ninsts) {
		problem(b, true, "files with no mesh", "the file has no mesh in its scene: nothing to draw");
		return false;
	}
	order_meshes(b);
	return true;
}

/* The nearest node above n (n itself too when self) that is a bone, or -1. */
static int bone_above(const struct build *b, const cgltf_node *n, bool self)
{
	for (const cgltf_node *a = self ? n : n->parent; a; a = a->parent) {
		int k = b->bone_of[cgltf_node_index(b->d, a)];
		if (k >= 0)
			return k;
	}
	return -1;
}

static bool moves_mesh_chain(const struct build *b, const cgltf_node *target)
{
	/* the target is a mesh's node or above one, in the scene */
	for (int i = 0; i < b->ninsts; i++) {
		for (const cgltf_node *a = b->insts[i]; a; a = a->parent) {
			if (a == target)
				return true;
		}
	}
	return false;
}

static int add_bone(struct build *b, const cgltf_node *node, int parent)
{
	b->bones = xrealloc(b->bones, (b->nbones + 1) * sizeof *b->bones);
	struct bone_src *s = &b->bones[b->nbones];
	memset(s, 0, sizeof *s);
	s->node = node;
	s->parent = parent;
	s->id = (uint32_t)b->nbones;
	s->size = 1;
	s->rot[3] = 1;
	s->own[0] = s->own[1] = s->own[2] = 1;
	if (node) {
		/* the game's name, which an effect finds a bone by, when the export had to rename it */
		char fb[32];
		snprintf(fb, sizeof fb, "bone %d", b->nbones);
		cJSON *ex = extras_json(&node->extras);
		const char *game = json_string(ex, "rq_name");
		s->name = sjis_name(game ? game : node->name, fb);
		cJSON_Delete(ex);
		b->bone_of[cgltf_node_index(b->d, node)] = b->nbones;
	} else {
		s->name = sjis_name("still", "still");
	}
	return b->nbones++;
}

/* Without a skin: the bones in the order of the scene, a node's parent first. */
static void add_node_bones(struct build *b, const cgltf_node *n, bool *needed)
{
	int i = (int)cgltf_node_index(b->d, n);
	if (!needed[i] || b->bone_of[i] >= 0)
		return;
	if (n->parent)
		add_node_bones(b, n->parent, needed);
	add_bone(b, n, n->parent ? b->bone_of[cgltf_node_index(b->d, n->parent)] : -1);
}

static bool read_bones(struct build *b)
{
	cgltf_data *d = b->d;
	char lb[300], lb2[300];
	b->bone_of = xmalloc((d->nodes_count + 1) * sizeof *b->bone_of);
	for (cgltf_size i = 0; i <= d->nodes_count; i++)
		b->bone_of[i] = -1;
	b->still_bone = -1;

	/* the skin the scene's meshes use */
	for (int i = 0; i < b->ninsts; i++) {
		const cgltf_skin *s = b->insts[i]->skin;
		if (!s)
			continue;
		if (b->skin && s != b->skin) {
			problem(b, true, "second skins", "mesh %s uses a second skin (\"%s\"): a model of the game has one skeleton; "
			        "join the armatures in Blender", mesh_label(b, b->insts[i], lb, sizeof lb), s->name ? s->name : "");
			continue;
		}
		b->skin = s;
	}
	if (b->nerrors)
		return false;
	if (b->skin) {
		b->mode = MODE_SKIN;
	} else {
		b->mode = MODE_STILL;
		/* a room's animations are left out: its meshes stay where the scene puts them */
		for (cgltf_size a = 0; !b->room && a < d->animations_count && b->mode == MODE_STILL; a++) {
			for (cgltf_size c = 0; c < d->animations[a].channels_count; c++) {
				const cgltf_animation_channel *ch = &d->animations[a].channels[c];
				if (ch->target_node && ch->target_path != cgltf_animation_path_type_weights
				    && ch->target_path != cgltf_animation_path_type_invalid && moves_mesh_chain(b, ch->target_node)) {
					b->mode = MODE_NODES;
					break;
				}
			}
		}
	}

	if (b->mode == MODE_SKIN) {
		const cgltf_skin *s = b->skin;
		if (s->joints_count == 0) {
			problem(b, true, "skins with no joint", "the skin has no joint");
			return false;
		}
		if (s->joints_count > MAX_BONES) {
			problem(b, true, "skins with too many bones", "the skin has %d bones: the game takes %d at most",
			        (int)s->joints_count, MAX_BONES);
			return false;
		}
		for (cgltf_size j = 0; j < s->joints_count; j++) {
			if (b->bone_of[cgltf_node_index(d, s->joints[j])] >= 0) {
				problem(b, true, "skins with a joint twice", "the skin names node %s twice",
				        node_label(b, s->joints[j], lb, sizeof lb));
				return false;
			}
			add_bone(b, s->joints[j], -1);
		}
		for (cgltf_size j = 0; j < s->joints_count; j++)
			b->bones[j].parent = bone_above(b, s->joints[j], false);
		/* each joint's place at bind */
		for (cgltf_size j = 0; j < s->joints_count; j++) {
			struct bone_src *bs = &b->bones[j];
			float ibm[16], bind[16];
			if (s->inverse_bind_matrices) {
				if (!cgltf_accessor_read_float(s->inverse_bind_matrices, j, ibm, 16)) {
					problem(b, true, "unreadable bind matrices", "the skin's bind matrices do not read");
					return false;
				}
			} else {
				m4_identity(ibm);
			}
			float axes[3];
			if (!m4_inv(ibm, bind) || !split_similar(bind, bs->pos, bs->rot, &bs->size, axes)) {
				problem(b, true, "bones sized unevenly at bind", "bone %s: its place at bind is %s (sizes %.3g, %.3g, %.3g); "
				        "the game's bones only move and turn: apply the armature's scale in Blender (Ctrl+A, "
				        "All Transforms) and export again", node_label(b, s->joints[j], lb, sizeof lb),
				        m4_det3(bind) < 0 ? "mirrored" : "stretched or sheared", axes[0], axes[1], axes[2]);
			}
		}
		/* the scene's size of each joint is its bind's: else the file draws at another size in
		 * Blender than in the game, the bind poses made for a scale the scene no longer has */
		for (cgltf_size j = 0; j < s->joints_count && !b->nerrors; j++) {
			struct bone_src *bs = &b->bones[j];
			float pos[3], rot[4], size, axes[3];
			split_similar(b->rest[cgltf_node_index(d, s->joints[j])], pos, rot, &size, axes);
			if (fabsf(size - bs->size) > SIZE_TOLERANCE * bs->size)
				problem(b, true, "bones sized unevenly at bind", "bone %s: the scene sizes it %.3g, its bind pose %.3g: "
				        "apply the armature's scale in Blender (Ctrl+A, All Transforms) and export again",
				        node_label(b, s->joints[j], lb, sizeof lb), size, bs->size);
		}
		/* a mesh with no joint above it follows a bone that stays still */
		bool still = false;
		for (int i = 0; i < b->ninsts; i++) {
			if (!b->insts[i]->skin && bone_above(b, b->insts[i], true) < 0)
				still = true;
		}
		if (still) {
			if (b->nbones >= MAX_BONES) {
				problem(b, true, "skins with too many bones", "the skin has %d bones and a mesh outside it needs one more: "
				        "the game takes %d at most", b->nbones, MAX_BONES);
				return false;
			}
			b->still_bone = add_bone(b, NULL, -1);
		}
	} else if (b->mode == MODE_NODES) {
		/* the meshes' nodes and the nodes above them */
		bool *needed = xcalloc(d->nodes_count + 1, sizeof *needed);
		for (int i = 0; i < b->ninsts; i++) {
			for (const cgltf_node *a = b->insts[i]; a; a = a->parent)
				needed[cgltf_node_index(d, a)] = true;
		}
		for (int i = 0; i < b->ninsts; i++)
			add_node_bones(b, b->insts[i], needed);
		free(needed);
		if (b->nbones > MAX_BONES) {
			problem(b, true, "skins with too many bones", "the file moves %d nodes: the game takes %d bones at most",
			        b->nbones, MAX_BONES);
			return false;
		}
		for (int k = 0; k < b->nbones; k++) {
			struct bone_src *bs = &b->bones[k];
			int ni = (int)cgltf_node_index(d, bs->node);
			float t[3], r[4], f[16], axes[3];
			node_trs(bs->node, t, r, bs->own);
			if (fabsf(bs->own[0]) < 1e-6f || fabsf(bs->own[1]) < 1e-6f || fabsf(bs->own[2]) < 1e-6f) {
				problem(b, true, "nodes of size 0", "node %s has a size of 0 on an axis: it cannot be drawn",
				        node_label(b, bs->node, lb, sizeof lb));
				continue;
			}
			/* its place without its own size, which its points keep */
			memcpy(f, b->rest[ni], sizeof f);
			for (int c = 0; c < 3; c++) {
				for (int k2 = 0; k2 < 4; k2++)
					f[c * 4 + k2] /= bs->own[c];
			}
			if (!split_similar(f, bs->pos, bs->rot, &bs->size, axes)) {
				problem(b, true, "nodes sized unevenly", "node %s is under %s sized unevenly (sizes %.3g, %.3g, %.3g): "
				        "the game's bones only move and turn: apply the scale in Blender (Ctrl+A, Scale)",
				        node_label(b, bs->node, lb, sizeof lb),
				        bs->node->parent ? node_label(b, bs->node->parent, lb2, sizeof lb2) : "a node",
				        axes[0], axes[1], axes[2]);
			}
		}
	} else if (d->animations_count) {
		/* still, with animations: one bone, so the game can play them */
		b->still_bone = add_bone(b, NULL, -1);
	}
	return !b->nerrors;
}

/* ---- an animations file's bones: the game model's ---- */

/* A node's game name in Shift-JIS (its rq_name, else its name; NULL for none) and its rq_bone_id
 * (-1 for none), as Rance Browser's export writes them. */
static char *node_bone_facts(const cgltf_node *n, int64_t *id)
{
	cJSON *ex = extras_json(&n->extras);
	const char *game = json_string(ex, "rq_name");
	const char *s = game && game[0] ? game : n->name;
	char *name = s && s[0] ? sjis_name(s, "") : NULL;
	const cJSON *v = ex ? cJSON_GetObjectItemCaseSensitive(ex, "rq_bone_id") : NULL;
	*id = cJSON_IsNumber(v) && v->valuedouble >= 0 && v->valuedouble < 4294967296.0
	      && v->valuedouble == floor(v->valuedouble) ? (int64_t)v->valuedouble : -1;
	cJSON_Delete(ex);
	return name;
}

/* "A", "B", "C" (UTF-8) for up to three of the bones in list, and how many more. */
static void bone_names(const struct build *b, const int *list, int n, char *out, size_t len)
{
	out[0] = '\0';
	size_t o = 0;
	for (int i = 0; i < n && i < 3 && o < len; i++) {
		char *u = sjis2utf(b->bones[list[i]].name, 0);
		o += snprintf(out + o, len - o, "%s\"%s\"", i ? ", " : "", u);
		free(u);
	}
	if (n > 3 && o < len)
		snprintf(out + o, len - o, " and %d more", n - 3);
}

static bool read_moves_bones(struct build *b, const struct rq_glb_bone *src, int n)
{
	cgltf_data *d = b->d;
	char lb[300], names[400];
	b->bone_of = xmalloc((d->nodes_count + 1) * sizeof *b->bone_of);
	for (cgltf_size i = 0; i <= d->nodes_count; i++)
		b->bone_of[i] = -1;
	b->still_bone = -1;
	if (!src || n <= 0) {
		problem(b, true, "game models with no bone", "the game model has no bone: it plays no animation");
		return false;
	}
	if (n > MAX_BONES) {
		problem(b, true, "game models with too many bones", "the game model has %d bones: the game takes %d at most", n,
		        MAX_BONES);
		return false;
	}
	b->bones = xcalloc(n, sizeof *b->bones);
	b->nbones = n;
	float (*bpos)[3] = xmalloc(n * sizeof *bpos);
	float (*brot)[4] = xmalloc(n * sizeof *brot);
	for (int k = 0; k < n; k++) {
		struct bone_src *bs = &b->bones[k];
		bs->parent = src[k].parent >= 0 && src[k].parent < n && src[k].parent != k ? src[k].parent : -1;
		bs->id = src[k].id;
		bs->size = 1;
		bs->rot[3] = 1;
		bs->own[0] = bs->own[1] = bs->own[2] = 1;
		bs->name = xstrdup(src[k].name ? src[k].name : "");
		/* the bind: model.c's inverse bind matrix R(rotq) T(pos) undone */
		for (int c = 0; c < 3; c++)
			bpos[k][c] = -src[k].pos[c];
		brot[k][0] = -src[k].rotq[0];
		brot[k][1] = -src[k].rotq[1];
		brot[k][2] = -src[k].rotq[2];
		brot[k][3] = src[k].rotq[3];
		q_normalize(brot[k]);
	}
	/* a parent before its children (a loop of parents, which no model has, cut) */
	int *depth = xcalloc(n, sizeof *depth);
	for (int k = 0; k < n; k++) {
		int steps = 0;
		for (int p = b->bones[k].parent; p >= 0 && steps <= n; p = b->bones[p].parent)
			steps++;
		if (steps > n)
			b->bones[k].parent = -1;
		depth[k] = steps > n ? 0 : steps;
	}
	b->order = xmalloc(n * sizeof *b->order);
	for (int k = 0; k < n; k++) {
		int i = k;
		while (i > 0 && depth[b->order[i - 1]] > depth[k]) {
			b->order[i] = b->order[i - 1];
			i--;
		}
		b->order[i] = k;
	}
	free(depth);

	/* the nodes that can be bones: the scene's, without a mesh */
	char **cname = xcalloc(d->nodes_count + 1, sizeof *cname);
	int64_t *cid = xmalloc((d->nodes_count + 1) * sizeof *cid);
	bool *cand = xcalloc(d->nodes_count + 1, sizeof *cand);
	for (cgltf_size i = 0; i < d->nodes_count; i++) {
		cid[i] = -1;
		if (!b->in_scene[i] || d->nodes[i].mesh)
			continue;
		cand[i] = true;
		cname[i] = node_bone_facts(&d->nodes[i], &cid[i]);
	}
	/* each bone the first free node with its name and its id, then with its name, then with its
	 * id when the file's ids are the model's wherever the names tell */
	int *node_of = xmalloc(n * sizeof *node_of);
	for (int k = 0; k < n; k++)
		node_of[k] = -1;
	for (int pass = 0; pass < 3; pass++) {
		if (pass == 2) {
			bool agree = true;
			for (int k = 0; k < n; k++) {
				if (node_of[k] >= 0 && cid[node_of[k]] >= 0 && cid[node_of[k]] != (int64_t)b->bones[k].id)
					agree = false;
			}
			if (!agree)
				break;
		}
		for (int k = 0; k < n; k++) {
			if (node_of[k] >= 0)
				continue;
			const struct bone_src *bs = &b->bones[k];
			for (cgltf_size i = 0; i < d->nodes_count; i++) {
				if (!cand[i] || b->bone_of[i] >= 0)
					continue;
				bool by_name = cname[i] && !strcmp(cname[i], bs->name);
				bool by_id = cid[i] == (int64_t)bs->id;
				if (pass == 0 ? by_name && by_id : pass == 1 ? by_name : by_id) {
					node_of[k] = (int)i;
					b->bone_of[i] = k;
					break;
				}
			}
		}
	}
	/* a second node of a bone's name moves nothing */
	for (cgltf_size i = 0; i < d->nodes_count; i++) {
		if (!cand[i] || b->bone_of[i] >= 0 || !cname[i])
			continue;
		for (int k = 0; k < n; k++) {
			if (node_of[k] >= 0 && !strcmp(cname[i], b->bones[k].name)) {
				char lb2[300];
				char *u = sjis2utf(b->bones[k].name, 0);
				problem(b, false, "nodes named as a bone twice", "node %s has the name of bone \"%s\", which node %s "
				        "moves: left out", node_label(b, &d->nodes[i], lb, sizeof lb), u,
				        node_label(b, &d->nodes[node_of[k]], lb2, sizeof lb2));
				free(u);
				break;
			}
		}
	}
	for (cgltf_size i = 0; i < d->nodes_count; i++)
		free(cname[i]);
	free(cname);
	free(cid);
	free(cand);

	int *held = xmalloc(n * sizeof *held), nheld = 0;
	for (int k = 0; k < n; k++) {
		struct bone_src *bs = &b->bones[k];
		int ni = node_of[k];
		if (ni < 0) {
			/* held at rest: its bind's place from its parent's */
			held[nheld++] = k;
			int p = bs->parent;
			if (p < 0) {
				memcpy(bs->dpos, bpos[k], sizeof bs->dpos);
				memcpy(bs->drot, brot[k], sizeof bs->drot);
			} else {
				float inv[4] = { -brot[p][0], -brot[p][1], -brot[p][2], brot[p][3] };
				float dp[3] = { bpos[k][0] - bpos[p][0], bpos[k][1] - bpos[p][1], bpos[k][2] - bpos[p][2] };
				q_rotate(inv, dp, bs->dpos);
				q_mul(inv, brot[k], bs->drot);
				q_normalize(bs->drot);
			}
			continue;
		}
		const cgltf_node *node = &d->nodes[ni];
		float axes[3];
		if (!split_similar(b->rest[ni], bs->pos, bs->rot, &bs->size, axes)) {
			problem(b, true, "bones sized unevenly at rest", "bone %s: its place at rest is %s (sizes %.3g, %.3g, %.3g): "
			        "the game's bones only move and turn: apply the armature's scale in Blender (Ctrl+A, All "
			        "Transforms) and export again", node_label(b, node, lb, sizeof lb),
			        m4_det3(b->rest[ni]) < 0 ? "mirrored" : "stretched or sheared", axes[0], axes[1], axes[2]);
			continue;
		}
		bs->node = node;
		b->matched++;
		/* from the node's rest to the bone's bind */
		float inv[4] = { -bs->rot[0], -bs->rot[1], -bs->rot[2], bs->rot[3] };
		float dp[3] = { bpos[k][0] - bs->pos[0], bpos[k][1] - bs->pos[1], bpos[k][2] - bs->pos[2] };
		q_rotate(inv, dp, bs->dpos);
		q_mul(inv, brot[k], bs->drot);
		q_normalize(bs->drot);
		/* The game's mesh follows the bone as the file's own mesh follows it from the file's rest:
		 * a rest turned another way (Blender's bone directions) shows nothing, a joint at another
		 * place bends the game's mesh there. */
		float mm = len3(dp) * 1000;
		if (mm > 1)
			problem(b, false, "bones that rest away from the model's joints", "bone %s rests %.0f mm away from the "
			        "game model's joint: the game's mesh bends about the file's place", node_label(b, node, lb, sizeof lb),
			        mm);
	}
	if (!b->matched && !b->nerrors) {
		int *all = xmalloc(n * sizeof *all);
		for (int k = 0; k < n; k++)
			all[k] = k;
		bone_names(b, all, n, names, sizeof names);
		free(all);
		problem(b, true, "files that name no bone of the model", "no node of the file has the name of a bone of the "
		        "game model (%s): name the bones as the game does, as Rance Browser's export of the model names them",
		        names);
	} else if (nheld && !b->nerrors) {
		bone_names(b, held, nheld, names, sizeof names);
		problem(b, false, "bones held at rest", "the file moves %d of the game model's %d bones: %s, which it lacks, "
		        "keep their places from their parent bones", b->matched, n, names);
	}
	free(held);
	free(node_of);
	free(bpos);
	free(brot);
	return !b->nerrors;
}

/* ---- pictures ---- */

static bool jpeg_size(const uint8_t *d, size_t n, int *w, int *h)
{
	if (n < 4 || d[0] != 0xFF || d[1] != 0xD8)
		return false;
	size_t i = 2;
	while (i + 4 <= n) {
		if (d[i] != 0xFF)
			return false;
		uint8_t m = d[i + 1];
		if (m == 0xFF) {
			i++;
			continue;
		}
		i += 2;
		if (m == 0xD8 || m == 0x01 || (m >= 0xD0 && m <= 0xD7))
			continue;
		if (i + 2 > n)
			return false;
		size_t len = ((size_t)d[i] << 8) | d[i + 1];
		if (len < 2 || i + len > n)
			return false;
		if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) {
			if (len < 7)
				return false;
			*h = (d[i + 3] << 8) | d[i + 4];
			*w = (d[i + 5] << 8) | d[i + 6];
			return *w > 0 && *h > 0;
		}
		i += len;
	}
	return false;
}

/* A path the file names, from the mod's folder: the file's folder and the path, decoded. NULL
 * for a path that leaves the folder. */
static char *file_path(const char *file, const char *uri)
{
	char *u = xstrdup(uri);
	cgltf_decode_uri(u);
	bool bad = !u[0] || u[0] == '/' || u[0] == '\\' || strchr(u, ':');
	for (const char *p = u; !bad && *p; ) {
		const char *e = p;
		while (*e && *e != '/' && *e != '\\')
			e++;
		if (e - p == 2 && p[0] == '.' && p[1] == '.')
			bad = true;
		p = *e ? e + 1 : e;
	}
	if (bad) {
		free(u);
		return NULL;
	}
	const char *s0 = strrchr(file, '/'), *s1 = strrchr(file, '\\');
	const char *slash = s0 && (!s1 || s0 > s1) ? s0 : s1;
	size_t dir = slash ? (size_t)(slash - file + 1) : 0;
	char *path = xmalloc(dir + strlen(u) + 1);
	memcpy(path, file, dir);
	strcpy(path + dir, u);
	free(u);
	return path;
}

static bool check_image(struct build *b, int i)
{
	struct glb_image *im = &b->glb->images[i];
	if (im->checked)
		return im->ok;
	im->checked = true;
	const cgltf_image *ci = &b->d->images[i];
	char lb[300];
	image_label(b, i, lb, sizeof lb);
	if (ci->buffer_view) {
		const uint8_t *data = cgltf_buffer_view_data(ci->buffer_view);
		if (!data || ci->buffer_view->has_meshopt_compression) {
			problem(b, true, "pictures that do not read", "picture %s: its bytes do not read", lb);
			return false;
		}
		im->data = data;
		im->size = ci->buffer_view->size;
	} else if (ci->uri && !strncmp(ci->uri, "data:", 5)) {
		const char *comma = strchr(ci->uri, ',');
		if (!comma || comma - ci->uri < 7 || strncmp(comma - 7, ";base64", 7)) {
			problem(b, true, "pictures that do not read", "picture %s: its data is not base64", lb);
			return false;
		}
		const char *b64 = comma + 1;
		size_t len = strlen(b64);
		if (len % 4 || !len) {
			problem(b, true, "pictures that do not read", "picture %s: its base64 is cut", lb);
			return false;
		}
		size_t n = len / 4 * 3 - (b64[len - 1] == '=') - (b64[len - 2] == '=');
		cgltf_options o;
		memset(&o, 0, sizeof o);
		void *out = NULL;
		if (cgltf_load_buffer_base64(&o, n, b64, &out) != cgltf_result_success) {
			problem(b, true, "pictures that do not read", "picture %s: its base64 does not read", lb);
			return false;
		}
		im->owned = out;
		im->data = out;
		im->size = n;
	} else if (ci->uri) {
		char *path = file_path(b->file, ci->uri);
		if (!path) {
			problem(b, true, "pictures outside the mod", "picture %s: \"%s\" is outside the mod's folder", lb, ci->uri);
			return false;
		}
		size_t n = 0;
		uint8_t *bytes = b->read ? b->read(b->ctx, path, &n) : NULL;
		if (!bytes) {
			problem(b, true, "pictures that do not read", "picture %s: the file \"%s\" is not in the mod's folder", lb, path);
			free(path);
			return false;
		}
		free(path);
		im->owned = bytes;
		im->data = bytes;
		im->size = n;
	} else {
		problem(b, true, "pictures that do not read", "picture %s has no bytes", lb);
		return false;
	}
	if (rq_pixels_is_png(im->data, im->size)) {
		if (!rq_pixels_png_size(im->data, im->size, &im->w, &im->h)) {
			problem(b, true, "pictures that do not read", "picture %s: its PNG header does not read", lb);
			return false;
		}
	} else if (im->size > 3 && im->data[0] == 0xFF && im->data[1] == 0xD8 && im->data[2] == 0xFF) {
		im->jpeg = true;
		if (!jpeg_size(im->data, im->size, &im->w, &im->h)) {
			problem(b, true, "pictures that do not read", "picture %s: its JPEG header does not read", lb);
			return false;
		}
	} else {
		problem(b, true, "pictures in another format", "picture %s is neither PNG nor JPEG: the game reads those two "
		        "(set Blender's export to PNG or JPEG)", lb);
		return false;
	}
	if (im->w > RQ_PIXELS_TEXTURE_SIDE || im->h > RQ_PIXELS_TEXTURE_SIDE) {
		problem(b, true, "pictures too large", "picture %s is %d by %d: the most is %d a side", lb, im->w, im->h,
		        RQ_PIXELS_TEXTURE_SIDE);
		return false;
	}
	im->ok = true;
	return true;
}

/* The picture of a texture of the file, checked: its image, or -1 with an error. */
static int texture_image(struct build *b, const cgltf_texture *t, const char *where)
{
	if (!t)
		return -1;
	if (!t->image) {
		problem(b, true, "pictures in another format", "%s: its picture is %s, which the game does not read: export "
		        "PNG or JPEG", where, t->has_webp ? "WebP" : t->has_basisu ? "KTX2" : "of an unknown kind");
		return -1;
	}
	if (t->sampler && (t->sampler->wrap_s != cgltf_wrap_mode_repeat || t->sampler->wrap_t != cgltf_wrap_mode_repeat))
		problem(b, false, "pictures that do not repeat", "%s: the game repeats every picture past its edges; "
		        "its clamp or mirror is left out", where);
	int i = (int)cgltf_image_index(b->d, t->image);
	return check_image(b, i) ? i : -1;
}

/* The length of a picture's name less its extension (.png, .jpg or .jpeg, in any case). */
static size_t stem_len(const char *name)
{
	static const char *const exts[] = { ".png", ".jpg", ".jpeg" };
	size_t n = strlen(name);
	for (size_t e = 0; e < sizeof exts / sizeof exts[0]; e++) {
		size_t k = strlen(exts[e]), i = 0;
		if (n <= k)
			continue;
		while (i < k && (name[n - k + i] | 0x20) == exts[e][i])
			i++;
		if (i == k)
			return n - k;
	}
	return n;
}

/* The image an extra names (a light map, a texture frame): of that name, else of that name less its
 * extension on either side, as Blender's importer drops a picture's extension from its image's name
 * while the extras keep it. */
static int image_by_name(const struct build *b, const char *name)
{
	if (!name)
		return -1;
	for (cgltf_size i = 0; i < b->d->images_count; i++) {
		if (b->d->images[i].name && !strcmp(b->d->images[i].name, name))
			return (int)i;
	}
	size_t n = stem_len(name);
	for (cgltf_size i = 0; i < b->d->images_count; i++) {
		const char *in = b->d->images[i].name;
		if (in && stem_len(in) == n && !strncmp(in, name, n))
			return (int)i;
	}
	return -1;
}

static float srgb_encode(float c)
{
	if (!(c > 0))
		return 0;
	if (c >= 1)
		return 1;
	return c <= 0.0031308f ? c * 12.92f : 1.055f * powf(c, 1 / 2.4f) - 0.055f;
}

/* Whether a material's alpha is cut through an alpha map: glTF's MASK at another value than the 0.75
 * the shader cuts a colour's alpha at (which keeps the alpha, so a game model's cut comes back as the
 * game drew it). */
static bool cut_by_map(int alpha_mode, float cutoff)
{
	return alpha_mode == cgltf_alpha_mode_mask && !(fabsf(cutoff - 0.75f) < 1e-4f);
}

static const char *add_picture(struct build *b, const char *tag, const char *suffix, int image, int role,
                               const cgltf_material *m)
{
	struct rq_glb *g = b->glb;
	g->pics = xrealloc(g->pics, (g->npics + 1) * sizeof *g->pics);
	struct glb_picture *p = &g->pics[g->npics++];
	memset(p, 0, sizeof *p);
	snprintf(p->name, sizeof p->name, "%s%s.png", tag, suffix);
	p->image = image;
	p->role = role;
	p->factor[0] = p->factor[1] = p->factor[2] = p->factor[3] = 1;
	p->alpha_mode = cgltf_alpha_mode_opaque;
	if ((role == ROLE_COLOR || role == ROLE_ALPHA) && m) {
		const float *f = m->has_pbr_metallic_roughness ? m->pbr_metallic_roughness.base_color_factor : NULL;
		if (f) {
			for (int i = 0; i < 3; i++)
				p->factor[i] = srgb_encode(f[i]);
			p->factor[3] = f[3] < 0 ? 0 : f[3] > 1 ? 1 : f[3];
		}
		p->alpha_mode = m->alpha_mode;
		p->cutoff = m->alpha_cutoff;
	}
	return p->name;
}

/* ---- materials ---- */

static void notes_on_material(struct build *b, const cgltf_material *m, const char *where)
{
	if (m->has_pbr_metallic_roughness && m->pbr_metallic_roughness.metallic_roughness_texture.texture)
		problem(b, false, "pictures the game has no use for", "%s: its metallic and roughness picture is left out: "
		        "the game lights nothing", where);
	if (m->occlusion_texture.texture)
		problem(b, false, "pictures the game has no use for", "%s: its occlusion picture is left out (bake it into the "
		        "colour)", where);
	if (m->emissive_texture.texture || m->emissive_factor[0] > 0 || m->emissive_factor[1] > 0 || m->emissive_factor[2] > 0)
		problem(b, false, "pictures the game has no use for", "%s: its emission is left out (the game's colours are "
		        "already unlit)", where);
	if (m->has_clearcoat || m->has_transmission || m->has_volume || m->has_sheen || m->has_specular || m->has_iridescence
	    || m->has_anisotropy || m->has_diffuse_transmission || m->has_dispersion || m->has_pbr_specular_glossiness)
		problem(b, false, "material settings left out", "%s: its physical settings (clear coat, sheen, glass...) are "
		        "left out", where);
}

static void read_material(struct build *b, struct pol_material *pm, const cgltf_material *m, int index, bool *amt_values,
                          float *specular, float *shadow)
{
	char tag[16], where[300];
	if (m)
		snprintf(tag, sizeof tag, "m%d", index);
	else
		snprintf(tag, sizeof tag, "d");
	if (m)
		snprintf(where, sizeof where, "material \"%s\"", m->name ? m->name : "");
	else
		snprintf(where, sizeof where, "the meshes with no material");
	cJSON *ex = m ? extras_json(&m->extras) : NULL;
	pm->uv_tiling[0] = pm->uv_tiling[1] = 1;   /* the UVs carry their tiling */
	if (m) {
		const char *game = json_string(ex, "rq_material");
		char fb[32];
		snprintf(fb, sizeof fb, "material %d", index);
		pm->name = sjis_name(game ? game : m->name, fb);
		if (game)
			pm->flags = parse_flags(b, json_string(ex, "rq_flags"), material_words, where);
		else if (json_string(ex, "rq_flags"))
			pm->flags = parse_flags(b, json_string(ex, "rq_flags"), material_words, where);
		notes_on_material(b, m, where);
	} else {
		pm->name = sjis_name("default", "default");
	}

	/* the colour, a picture of the colour alone when the material has none */
	int color = -1;
	if (m && m->has_pbr_metallic_roughness)
		color = texture_image(b, m->pbr_metallic_roughness.base_color_texture.texture, where);
	pm->textures[COLOR_MAP] = xstrdup(add_picture(b, tag, "", color, ROLE_COLOR, m));
	/* A cut at another alpha than the shader's 0.75 (reign.f.glsl): an alpha map from the colour's
	 * alpha, which the shader cuts at 0.1 as it cuts the game's, so the edge is where the file puts it
	 * after the texture's filtering; the colour is then solid. */
	if (m && cut_by_map(m->alpha_mode, m->alpha_cutoff))
		pm->textures[ALPHA_MAP] = xstrdup(add_picture(b, tag, "-a", color, ROLE_ALPHA, m));
	/* A blend drawn with the opaque meshes, as the game draws the leaves of its trees (rq_cut): its
	 * meshes are not sorted with the blended ones (derived_mesh_flags), an alpha map from its alpha
	 * cuts it where the alpha is under rq_cut, and the colour keeps its alpha for the blend. */
	float cut = 0;
	if (m && m->alpha_mode == cgltf_alpha_mode_blend && json_number(ex, "rq_cut", &cut)) {
		if (!(cut > 0 && cut < 1))
			problem(b, false, "cuts left out", "%s: its rq_cut is %g, not between 0 and 1: left out", where, cut);
		else if (pm->flags & MATERIAL_ALPHA)
			problem(b, false, "cuts left out", "%s: its rq_cut is left out, as its rq_flags blend it (\"alpha\")", where);
		else {
			pm->textures[ALPHA_MAP] = xstrdup(add_picture(b, tag, "-a", color, ROLE_ALPHA, m));
			b->glb->pics[b->glb->npics - 1].cutoff = cut;
			b->cut_blend[index] = true;
		}
	}
	/* the texture frames a .txa picks */
	const cJSON *frames = ex ? cJSON_GetObjectItemCaseSensitive(ex, "rq_frames") : NULL;
	for (int k = 1; cJSON_IsObject(frames); k++) {
		char key[16], suffix[16];
		snprintf(key, sizeof key, "%d", k);
		const char *name = json_string(frames, key);
		if (!name)
			break;
		int im = image_by_name(b, name);
		if (im < 0) {
			problem(b, false, "texture frames that are missing", "%s: its texture frame %d names a picture \"%s\" the "
			        "file does not have; the frames stop there", where, k, name);
			break;
		}
		if (!check_image(b, im))
			break;
		snprintf(suffix, sizeof suffix, "[%d]", k);
		add_picture(b, tag, suffix, im, ROLE_COLOR, m);
	}
	/* the normal map, else the picture rq_normal_map names: Blender's importer leaves the normal map of
	 * an unlit material out (glTF's unlit has no use for one) and keeps the picture */
	int normal = -1;
	const char *nname = json_string(ex, "rq_normal_map");
	if (m && m->normal_texture.texture) {
		normal = texture_image(b, m->normal_texture.texture, where);
	} else if (nname) {
		normal = image_by_name(b, nname);
		if (normal < 0)
			problem(b, false, "normal maps that are missing", "%s: its normal map names a picture \"%s\" the file does "
			        "not have; left out", where, nname);
		else if (!check_image(b, normal))
			normal = -1;
	}
	if (normal >= 0)
		pm->textures[NORMAL_MAP] = xstrdup(add_picture(b, tag, "-n", normal, ROLE_NORMAL, m));
	const char *light = json_string(ex, "rq_light_map");
	if (light) {
		int im = image_by_name(b, light);
		if (im < 0)
			problem(b, false, "light maps that are missing", "%s: its light map names a picture \"%s\" the file does "
			        "not have; left out", where, light);
		else if (check_image(b, im))
			pm->textures[LIGHT_MAP] = xstrdup(add_picture(b, tag, "-l", im, ROLE_LIGHT, m));
	}
	const char *spec = json_string(ex, "rq_specular_map");
	if (spec) {
		int im = image_by_name(b, spec);
		if (im < 0)
			problem(b, false, "specular maps that are missing", "%s: its specular map names a picture \"%s\" the file "
			        "does not have; left out", where, spec);
		else if (check_image(b, im))
			pm->textures[SPECULAR_MAP] = xstrdup(add_picture(b, tag, "-s", im, ROLE_SPECULAR, m));
	}
	specular[0] = specular[1] = 0;
	*shadow = 1;
	if (json_numbers(ex, "rq_specular", specular, 2))
		*amt_values = true;
	if (json_number(ex, "rq_shadow_darkness", shadow))
		*amt_values = true;
	cJSON_Delete(ex);
}

/* The .POL's materials: the ones the scene's meshes use, in the file's order, then the one for
 * meshes with none. */
static void read_materials(struct build *b, struct pol *pol, float (**spec)[3], bool *amt_values)
{
	cgltf_data *d = b->d;
	b->mat_of = xmalloc((d->materials_count + 1) * sizeof *b->mat_of);
	b->cut_blend = xcalloc(d->materials_count + 1, sizeof *b->cut_blend);
	bool *used = xcalloc(d->materials_count + 1, sizeof *used);
	for (int i = 0; i < b->ninsts; i++) {
		const cgltf_mesh *mesh = b->insts[i]->mesh;
		for (cgltf_size p = 0; p < mesh->primitives_count; p++) {
			const cgltf_material *m = mesh->primitives[p].material;
			used[m ? cgltf_material_index(d, m) : d->materials_count] = true;
		}
	}
	int n = 0;
	for (cgltf_size i = 0; i <= d->materials_count; i++)
		b->mat_of[i] = used[i] ? n++ : -1;
	pol->nr_materials = n;
	pol->materials = xcalloc(n ? n : 1, sizeof *pol->materials);
	*spec = xcalloc(n ? n : 1, sizeof **spec);
	for (cgltf_size i = 0; i <= d->materials_count; i++) {
		if (b->mat_of[i] < 0)
			continue;
		float *sp = (*spec)[b->mat_of[i]];
		read_material(b, &pol->materials[b->mat_of[i]].m, i < d->materials_count ? &d->materials[i] : NULL, (int)i,
		              amt_values, sp, &sp[2]);
	}
	/* two materials of one name would share one .amt row */
	for (int i = 0; i < n; i++) {
		for (int k = 0; k < i; k++) {
			if (!strcmp(pol->materials[i].m.name, pol->materials[k].m.name)) {
				size_t len = strlen(pol->materials[i].m.name);
				char *s = xmalloc(len + 16);
				snprintf(s, len + 16, "%s#%d", pol->materials[i].m.name, i);
				free(pol->materials[i].m.name);
				pol->materials[i].m.name = s;
				break;
			}
		}
	}
	free(used);
	b->nmats = n;
}

/* ---- meshes ---- */

static float *read_floats(struct build *b, const cgltf_accessor *a, int ncomp, cgltf_size count, const char *what,
                          const char *where)
{
	if (!a)
		return NULL;
	if ((int)cgltf_num_components(a->type) != ncomp && !(ncomp == 4 && a->type == cgltf_type_vec3)) {
		problem(b, true, "attributes of the wrong kind", "%s: its %s are not %d numbers a point", where, what, ncomp);
		return NULL;
	}
	if (a->count != count) {
		problem(b, true, "attributes of the wrong count", "%s: it has %d points but %d %s", where, (int)count,
		        (int)a->count, what);
		return NULL;
	}
	int have = (int)cgltf_num_components(a->type);
	float *raw = xmalloc((count ? count : 1) * have * sizeof(float));
	if (count && cgltf_accessor_unpack_floats(a, raw, count * have) != count * have) {
		problem(b, true, "attributes that do not read", "%s: its %s do not read", where, what);
		free(raw);
		return NULL;
	}
	if (have == ncomp)
		return raw;
	/* colours of three numbers, alpha 1 */
	float *out = xmalloc((count ? count : 1) * 4 * sizeof(float));
	for (cgltf_size i = 0; i < count; i++) {
		memcpy(&out[i * 4], &raw[i * 3], 3 * sizeof(float));
		out[i * 4 + 3] = 1;
	}
	free(raw);
	return out;
}

/* The triangles of a primitive as corner indices, three a triangle. */
static uint32_t *triangles(struct build *b, const cgltf_primitive *pr, cgltf_size nv, int *ntris, const char *where)
{
	cgltf_size ni = nv;
	uint32_t *idx;
	if (pr->indices) {
		if (pr->indices->is_sparse) {
			problem(b, true, "indices that do not read", "%s: its indices are sparse, which glTF does not allow", where);
			return NULL;
		}
		ni = pr->indices->count;
		idx = xmalloc((ni ? ni : 1) * sizeof *idx);
		if (ni && cgltf_accessor_unpack_indices(pr->indices, idx, sizeof *idx, ni) != ni) {
			problem(b, true, "indices that do not read", "%s: its indices do not read", where);
			free(idx);
			return NULL;
		}
		for (cgltf_size i = 0; i < ni; i++) {
			if (idx[i] >= nv) {
				problem(b, true, "indices out of range", "%s: index %d names point %u of %d", where, (int)i, idx[i], (int)nv);
				free(idx);
				return NULL;
			}
		}
	} else {
		idx = xmalloc((ni ? ni : 1) * sizeof *idx);
		for (cgltf_size i = 0; i < ni; i++)
			idx[i] = (uint32_t)i;
	}
	uint32_t *t = NULL;
	int n = 0;
	switch (pr->type) {
	case cgltf_primitive_type_triangles:
		n = (int)(ni / 3);
		t = xmalloc((n ? n : 1) * 3 * sizeof *t);
		memcpy(t, idx, (size_t)n * 3 * sizeof *t);
		break;
	case cgltf_primitive_type_triangle_strip:
		n = ni >= 3 ? (int)ni - 2 : 0;
		t = xmalloc((n ? n : 1) * 3 * sizeof *t);
		for (int i = 0; i < n; i++) {
			t[i * 3] = idx[i];
			t[i * 3 + 1] = idx[i + 1 + i % 2];
			t[i * 3 + 2] = idx[i + 2 - i % 2];
		}
		break;
	case cgltf_primitive_type_triangle_fan:
		n = ni >= 3 ? (int)ni - 2 : 0;
		t = xmalloc((n ? n : 1) * 3 * sizeof *t);
		for (int i = 0; i < n; i++) {
			t[i * 3] = idx[i + 1];
			t[i * 3 + 1] = idx[i + 2];
			t[i * 3 + 2] = idx[0];
		}
		break;
	default:
		break;
	}
	free(idx);
	*ntris = n;
	return t;
}

static void uv_transform(const cgltf_texture_view *v, float *uv, cgltf_size n)
{
	if (!v->has_transform)
		return;
	const cgltf_texture_transform *t = &v->transform;
	float c = cosf(t->rotation), s = sinf(t->rotation);
	for (cgltf_size i = 0; i < n; i++) {
		float u = uv[i * 2] * t->scale[0], w = uv[i * 2 + 1] * t->scale[1];
		uv[i * 2] = t->offset[0] + c * u - s * w;
		uv[i * 2 + 1] = t->offset[1] + s * u + c * w;
	}
}

/* Where a node's mesh goes: its points through m, following bone (-1: none) unless skinned. */
struct placing {
	float m[16];
	bool skinned;
	int bone;
};

static void place_mesh(struct build *b, const cgltf_node *n, struct placing *pl)
{
	int ni = (int)cgltf_node_index(b->d, n);
	pl->skinned = false;
	pl->bone = -1;
	if (b->mode == MODE_SKIN && n->skin == b->skin) {
		m4_identity(pl->m);
		pl->skinned = true;
		return;
	}
	memcpy(pl->m, b->rest[ni], sizeof pl->m);
	if (b->mode == MODE_SKIN) {
		int j = bone_above(b, n, true);
		if (j >= 0) {
			/* a part held by joint j: placed where the bind puts the joint */
			const struct bone_src *bs = &b->bones[j];
			float bind[16], inv[16], s[3] = { bs->size, bs->size, bs->size };
			m4_trs(bs->pos, bs->rot, s, bind);
			int jn = (int)cgltf_node_index(b->d, bs->node);
			if (m4_inv(b->rest[jn], inv)) {
				m4_mul(inv, pl->m, pl->m);
				m4_mul(bind, pl->m, pl->m);
			}
			pl->bone = j;
		} else {
			pl->bone = b->still_bone;
		}
	} else if (b->mode == MODE_NODES) {
		pl->bone = b->bone_of[ni];
	} else {
		pl->bone = b->still_bone;
	}
}

static uint32_t derived_mesh_flags(const struct build *b, const cgltf_material *m)
{
	uint32_t f = 0;
	if (m && m->double_sided)
		f |= MESH_BOTH;
	if (m && m->alpha_mode == cgltf_alpha_mode_blend && !b->cut_blend[cgltf_material_index(b->d, m)])
		f |= MESH_ALPHA;
	return f;
}

/* ---- the walk mesh ---- */

/* Points of a walk mesh closer than this, in metres, are one. */
#define WELD 0.001
/* A walk triangle of less area than this, in square metres, has none. */
#define WALK_NO_AREA 1e-6
/* A room's walk triangle steeper than this stands, in degrees (the game's walk meshes slope 78 at
 * the most). */
#define WALK_STEEPEST 85.0
/* How far a corner must be across an edge, in metres, for two walk triangles to cross. */
#define WALK_ACROSS 1e-4
/* The drawn triangles past which a room is heavy (the game's largest room draws 28,268). */
#define ROOM_HEAVY 50000
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int ascii_lower(int c)
{
	return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}

/* s is word, in any ASCII case, maybe with Blender's ".001" after it. */
static bool named(const char *s, const char *word)
{
	if (!s)
		return false;
	for (; *word; s++, word++) {
		if (ascii_lower((unsigned char)*s) != *word)
			return false;
	}
	if (!*s)
		return true;
	if (*s++ != '.' || !*s)
		return false;
	for (; *s; s++) {
		if (*s < '0' || *s > '9')
			return false;
	}
	return true;
}

/* Whether node n's mesh is the walk mesh: its extras (ex) say rq_walk_mesh, or the node or its
 * mesh is named "collision", or in a room "walk". */
static bool is_walk(const struct build *b, const cgltf_node *n, const cJSON *ex)
{
	if (json_true(ex, "rq_walk_mesh"))
		return true;
	const char *names[2] = { n->name, n->mesh->name };
	for (int i = 0; i < 2; i++) {
		if (named(names[i], "collision") || (b->room && named(names[i], "walk")))
			return true;
	}
	return false;
}

/* A part of the walk mesh, placed in the model, joined to the others. */
static void add_walk(struct build *b, const struct placing *pl, const char *where, const float *pos, cgltf_size nv,
                     const uint32_t *tri, int ntris)
{
	bool flip = m4_det3(pl->m) < 0;
	int base = b->walk_nv;
	b->walk_pos = xrealloc(b->walk_pos, ((size_t)b->walk_nv + nv + 1) * sizeof *b->walk_pos);
	for (cgltf_size i = 0; i < nv; i++)
		m4_point(pl->m, &pos[i * 3], b->walk_pos[b->walk_nv + i]);
	b->walk_nv += (int)nv;
	b->walk_tri = xrealloc(b->walk_tri, ((size_t)b->walk_nt + ntris + 1) * sizeof *b->walk_tri);
	b->walk_part = xrealloc(b->walk_part, ((size_t)b->walk_nt + ntris + 1) * sizeof *b->walk_part);
	for (int t = 0; t < ntris; t++) {
		uint32_t *c = b->walk_tri[b->walk_nt + t];
		c[0] = (uint32_t)base + tri[t * 3];
		c[1] = (uint32_t)base + tri[t * 3 + (flip ? 2 : 1)];
		c[2] = (uint32_t)base + tri[t * 3 + (flip ? 1 : 2)];
		b->walk_part[b->walk_nt + t] = b->walk_nparts;
	}
	b->walk_parts = xrealloc(b->walk_parts, (b->walk_nparts + 1) * sizeof *b->walk_parts);
	b->walk_parts[b->walk_nparts].where = xstrdup(where);
	b->walk_parts[b->walk_nparts].first = b->walk_nt;
	b->walk_nparts++;
	b->walk_nt += ntris;
	b->walk = true;
}

/* A walk triangle's place for the messages: its part and number there, and where it lies in
 * Blender's terms (X east, Y north) with its cell. */
static const char *walk_place(const struct build *b, int t, const float (*pos)[3], const uint32_t c[3], char *buf,
                              size_t len)
{
	const struct walk_part *p = &b->walk_parts[b->walk_part[t]];
	double x = (pos[c[0]][0] + pos[c[1]][0] + pos[c[2]][0]) / 3.0;
	double y = -(pos[c[0]][2] + pos[c[1]][2] + pos[c[2]][2]) / 3.0;
	snprintf(buf, len, "the walk mesh %s, triangle %d at X %.1f, Y %.1f (cell %d,%d)", p->where + 5, t - p->first + 1,
	         x, y, (int)floor(x / 4), (int)floor(y / 4));
	return buf;
}

/* The points welded: map[i] is the point i is one with, the first of the points within WELD of
 * each other (i itself when none before it is). A point that is not a number stays its own. */
struct weld_cell {
	int64_t k[3];
	int first;             /* the first point kept in this cubic millimetre, -1: none */
};

static uint64_t weld_hash(const int64_t k[3])
{
	uint64_t h = (uint64_t)k[0] * 0x9E3779B97F4A7C15ull ^ (uint64_t)k[1] * 0xC2B2AE3D27D4EB4Full
	             ^ (uint64_t)k[2] * 0x165667B19E3779F9ull;
	return h ^ (h >> 31);
}

static struct weld_cell *weld_cell(struct weld_cell *cells, size_t cap, const int64_t k[3], bool add)
{
	for (size_t i = (size_t)weld_hash(k) & (cap - 1);; i = (i + 1) & (cap - 1)) {
		struct weld_cell *c = &cells[i];
		if (c->first < 0) {
			if (!add)
				return NULL;
			memcpy(c->k, k, sizeof c->k);
			return c;
		}
		if (c->k[0] == k[0] && c->k[1] == k[1] && c->k[2] == k[2])
			return c;
	}
}

static int weld_points(const float (*pos)[3], int n, int *map)
{
	size_t cap = 16;
	while (cap < (size_t)n * 2 + 16)
		cap *= 2;
	struct weld_cell *cells = xmalloc(cap * sizeof *cells);
	for (size_t i = 0; i < cap; i++)
		cells[i].first = -1;
	int *next = xmalloc((n ? n : 1) * sizeof *next);   /* the next point kept in the same cell */
	int joined = 0;
	for (int i = 0; i < n; i++) {
		const float *p = pos[i];
		map[i] = i;
		next[i] = -1;
		if (!isfinite(p[0]) || !isfinite(p[1]) || !isfinite(p[2]) || fabsf(p[0]) > 1e9f || fabsf(p[1]) > 1e9f
		    || fabsf(p[2]) > 1e9f)
			continue;
		int64_t k[3];
		for (int a = 0; a < 3; a++)
			k[a] = (int64_t)floor((double)p[a] / WELD);
		int best = -1;
		for (int dx = -1; dx <= 1; dx++) {
			for (int dy = -1; dy <= 1; dy++) {
				for (int dz = -1; dz <= 1; dz++) {
					int64_t q[3] = { k[0] + dx, k[1] + dy, k[2] + dz };
					struct weld_cell *c = weld_cell(cells, cap, q, false);
					for (int r = c ? c->first : -1; r >= 0; r = next[r]) {
						double d = 0;
						for (int a = 0; a < 3; a++)
							d += ((double)pos[r][a] - p[a]) * ((double)pos[r][a] - p[a]);
						if (d <= WELD * WELD && (best < 0 || r < best))
							best = r;
					}
				}
			}
		}
		if (best >= 0) {
			map[i] = best;
			joined++;
			continue;
		}
		struct weld_cell *c = weld_cell(cells, cap, k, true);
		next[i] = c->first;
		c->first = i;
	}
	free(next);
	free(cells);
	return joined;
}

static double tri_normal(const float *a, const float *b, const float *c, double n[3])
{
	double e1[3], e2[3];
	for (int k = 0; k < 3; k++) {
		e1[k] = (double)b[k] - a[k];
		e2[k] = (double)c[k] - a[k];
	}
	n[0] = e1[1] * e2[2] - e1[2] * e2[1];
	n[1] = e1[2] * e2[0] - e1[0] * e2[2];
	n[2] = e1[0] * e2[1] - e1[1] * e2[0];
	return sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
}

/* How far p lies from the line a to b in x and z, in metres: below 0 on the side the walk test
 * takes as a triangle's inside (collision.c's in_triangle, for a triangle facing up). */
static double across(const float *a, const float *b, const double p[2])
{
	double ux = (double)b[0] - a[0], uz = (double)b[2] - a[2];
	double len = sqrt(ux * ux + uz * uz);
	return len > 0 ? (ux * (p[1] - a[2]) - uz * (p[0] - a[0])) / len : 0;
}

/* Two walk triangles facing up, which share no edge, cover the same floor: an edge of one crosses
 * an edge of the other, or one's centre is inside the other. */
static bool walk_over(const float (*pos)[3], const uint32_t a[3], const uint32_t b[3])
{
	for (int i = 0; i < 3; i++) {
		const float *p0 = pos[a[i]], *p1 = pos[a[(i + 1) % 3]];
		for (int j = 0; j < 3; j++) {
			const float *q0 = pos[b[j]], *q1 = pos[b[(j + 1) % 3]];
			double s0[2] = { q0[0], q0[2] }, s1[2] = { q1[0], q1[2] };
			double r0[2] = { p0[0], p0[2] }, r1[2] = { p1[0], p1[2] };
			double d1 = across(p0, p1, s0), d2 = across(p0, p1, s1);
			double d3 = across(q0, q1, r0), d4 = across(q0, q1, r1);
			if (((d1 > WALK_ACROSS && d2 < -WALK_ACROSS) || (d1 < -WALK_ACROSS && d2 > WALK_ACROSS))
			    && ((d3 > WALK_ACROSS && d4 < -WALK_ACROSS) || (d3 < -WALK_ACROSS && d4 > WALK_ACROSS)))
				return true;
		}
	}
	for (int s = 0; s < 2; s++) {
		const uint32_t *in = s ? b : a, *out = s ? a : b;
		double c[2] = { (pos[in[0]][0] + pos[in[1]][0] + pos[in[2]][0]) / 3.0,
		                (pos[in[0]][2] + pos[in[1]][2] + pos[in[2]][2]) / 3.0 };
		bool inside = true;
		for (int i = 0; i < 3 && inside; i++)
			inside = across(pos[out[i]], pos[out[(i + 1) % 3]], c) < -WALK_ACROSS;
		if (inside)
			return true;
	}
	return false;
}

/* The cells of a room under x0..x1 and z0..z1 in the file (north is z's negative side): x from, z
 * from, x to, z to, within the grid. */
static void cells_under(double x0, double z0, double x1, double z1, int r[4])
{
	r[0] = (int)floor(x0 / 4);
	r[1] = (int)floor(-z1 / 4);
	r[2] = (int)floor(x1 / 4);
	r[3] = (int)floor(-z0 / 4);
	for (int i = 0; i < 4; i++)
		r[i] = r[i] < 0 ? 0 : r[i] >= RQ_GLB_ROOM_CELLS ? RQ_GLB_ROOM_CELLS - 1 : r[i];
}

/* Two of a room's walk triangles facing up over each other: each pair that shares no edge, tested
 * in the first of the cells both lie over. */
static void check_over(struct build *b, const float (*pos)[3], const uint32_t (*kt)[3], const int *korig,
                       const bool *up, int nk)
{
	const int NC = RQ_GLB_ROOM_CELLS * RQ_GLB_ROOM_CELLS;
	int (*range)[4] = xmalloc((nk ? nk : 1) * sizeof *range);
	int *count = xcalloc(NC + 1, sizeof *count);
	for (int t = 0; t < nk; t++) {
		if (!up[t])
			continue;
		double x0 = INFINITY, z0 = INFINITY, x1 = -INFINITY, z1 = -INFINITY;
		for (int k = 0; k < 3; k++) {
			x0 = fmin(x0, pos[kt[t][k]][0]);
			x1 = fmax(x1, pos[kt[t][k]][0]);
			z0 = fmin(z0, pos[kt[t][k]][2]);
			z1 = fmax(z1, pos[kt[t][k]][2]);
		}
		cells_under(x0, z0, x1, z1, range[t]);
		for (int cz = range[t][1]; cz <= range[t][3]; cz++)
			for (int cx = range[t][0]; cx <= range[t][2]; cx++)
				count[cx + cz * RQ_GLB_ROOM_CELLS + 1]++;
	}
	for (int i = 0; i < NC; i++)
		count[i + 1] += count[i];
	int *list = xmalloc((count[NC] ? count[NC] : 1) * sizeof *list);
	int *fill = xmalloc(NC * sizeof *fill);
	memcpy(fill, count, NC * sizeof *fill);
	for (int t = 0; t < nk; t++) {
		if (!up[t])
			continue;
		for (int cz = range[t][1]; cz <= range[t][3]; cz++)
			for (int cx = range[t][0]; cx <= range[t][2]; cx++)
				list[fill[cx + cz * RQ_GLB_ROOM_CELLS]++] = t;
	}
	for (int cell = 0; cell < NC; cell++) {
		int cx = cell % RQ_GLB_ROOM_CELLS, cz = cell / RQ_GLB_ROOM_CELLS;
		for (int i = count[cell]; i < count[cell + 1]; i++) {
			for (int j = i + 1; j < count[cell + 1]; j++) {
				int ta = list[i], tb = list[j];
				int fx = range[ta][0] > range[tb][0] ? range[ta][0] : range[tb][0];
				int fz = range[ta][1] > range[tb][1] ? range[ta][1] : range[tb][1];
				if (fx != cx || fz != cz)
					continue;
				int shared = 0;
				for (int p = 0; p < 3; p++)
					for (int q = 0; q < 3; q++)
						shared += kt[ta][p] == kt[tb][q];
				if (shared >= 2 || !walk_over(pos, kt[ta], kt[tb]))
					continue;
				char pa[300], pb[300];
				walk_place(b, korig[ta], pos, kt[ta], pa, sizeof pa);
				walk_place(b, korig[tb], pos, kt[tb], pb, sizeof pb);
				problem(b, true, "walk triangles over each other", "%s and %s lie over each other: the party walks "
				        "on one floor at each point", pa, pb + 4);
			}
		}
	}
	free(range);
	free(count);
	free(list);
	free(fill);
}

/* A room's walk mesh against the game's rules: each triangle facing up and not standing, each point
 * inside the room's square and above 0, no two triangles over each other. A triangle is named once,
 * by its first point outside the square, else by its lowest at or under 0. */
static void check_walk(struct build *b, const float (*pos)[3], const uint32_t (*kt)[3], const int *korig, int nk)
{
	char where[300];
	int outside = 0;
	for (int t = 0; t < nk; t++) {
		const float *out = NULL, *low = NULL;
		for (int k = 0; k < 3; k++) {
			const float *p = pos[kt[t][k]];
			if (!(p[0] >= 0 && p[0] <= 200 && -p[2] >= 0 && -p[2] <= 200)) {
				if (!out)
					out = p;
			} else if (!(p[1] > 0) && (!low || p[1] < low[1])) {
				low = p;
			}
		}
		if (out) {
			outside++;
			problem(b, true, "walk triangles outside the room's square", "%s has a point at X %.2f, Y %.2f, outside "
			        "the room's square: the cells lie 0 to 200 m on X and Y", walk_place(b, korig[t], pos, kt[t], where,
			        sizeof where), out[0], -out[2]);
		} else if (low) {
			problem(b, true, "walk triangles at or under 0", "%s has a point at Z %.3f: the floor must lie above 0 (the "
			        "game takes a height of 0 or less as no floor, and places the party and the objects wrong); "
			        "raise the room", walk_place(b, korig[t], pos, kt[t], where, sizeof where), low[1]);
		}
	}
	bool *up = xcalloc(nk ? nk : 1, sizeof *up);
	double steep = cos(WALK_STEEPEST * M_PI / 180.0);
	for (int t = 0; t < nk; t++) {
		double n[3];
		double len = tri_normal(pos[kt[t][0]], pos[kt[t][1]], pos[kt[t][2]], n);
		double cy = n[1] / len;
		if (fabs(cy) < steep) {
			problem(b, true, "standing walk triangles", "%s stands at %.0f degrees: a wall is not floor (the most is %.0f)",
			        walk_place(b, korig[t], pos, kt[t], where, sizeof where), acos(fabs(cy)) * 180.0 / M_PI,
			        WALK_STEEPEST);
		} else if (cy < 0) {
			problem(b, true, "walk triangles facing down", "%s faces down, so the party cannot walk on it: flip it (in "
			        "Blender, Mesh > Normals > Flip)", walk_place(b, korig[t], pos, kt[t], where, sizeof where));
		} else {
			up[t] = true;
		}
	}
	if (!outside)
		check_over(b, pos, kt, korig, up, nk);
	free(up);
}

/* The walk mesh's parts as one mesh named "collision": its points welded, its triangles of no area
 * left out, its rules checked in a room; at the end of the model's meshes. */
static void build_walk(struct build *b, struct pol *pol)
{
	const float (*pos)[3] = (const float (*)[3])b->walk_pos;
	int nv = b->walk_nv, nt = b->walk_nt;
	int *map = xmalloc((nv ? nv : 1) * sizeof *map);
	int joined = weld_points(pos, nv, map);
	uint32_t (*kt)[3] = xmalloc((nt ? nt : 1) * sizeof *kt);
	int *korig = xmalloc((nt ? nt : 1) * sizeof *korig);
	int nk = 0, dropped = 0, nan = 0;
	for (int t = 0; t < nt; t++) {
		uint32_t c[3];
		bool bad = false;
		for (int k = 0; k < 3; k++) {
			c[k] = (uint32_t)map[b->walk_tri[t][k]];
			bad |= !isfinite(pos[c[k]][0]) || !isfinite(pos[c[k]][1]) || !isfinite(pos[c[k]][2]);
		}
		if (bad) {
			if (!nan++)
				problem(b, true, "walk points that are not numbers", "the walk mesh %s, triangle %d: a point of it is "
				        "not a number", b->walk_parts[b->walk_part[t]].where + 5, t - b->walk_parts[b->walk_part[t]].first + 1);
			continue;
		}
		double n[3];
		if (c[0] == c[1] || c[1] == c[2] || c[0] == c[2]
		    || !(tri_normal(pos[c[0]], pos[c[1]], pos[c[2]], n) / 2 >= WALK_NO_AREA)) {
			dropped++;
			continue;
		}
		memcpy(kt[nk], c, sizeof c);
		korig[nk++] = t;
	}
	if (dropped)
		problem(b, false, "walk triangles of no area left out", "%d of the walk mesh's triangles have no area (two "
		        "corners within a millimetre, or the three on a line): left out", dropped);
	if (!nk && !nan)
		problem(b, true, "walk meshes of no triangle", "the walk mesh has no triangle with an area: the party has no "
		        "floor");
	if (nk > RQ_GLB_WALK_TRIANGLES)
		problem(b, true, "walk meshes with too many triangles", "the walk mesh has %d triangles: the most is %d", nk,
		        RQ_GLB_WALK_TRIANGLES);
	else if (b->room && nk)
		check_walk(b, pos, (const uint32_t (*)[3])kt, korig, nk);

	/* its points, in the order its triangles first name them */
	int *to = xmalloc((nv ? nv : 1) * sizeof *to);
	for (int i = 0; i < nv; i++)
		to[i] = -1;
	int np = 0;
	for (int t = 0; t < nk; t++)
		for (int k = 0; k < 3; k++)
			if (to[kt[t][k]] < 0)
				to[kt[t][k]] = np++;
	struct pol_mesh *pm = xcalloc(1, sizeof *pm);
	pm->name = xstrdup("collision");
	pm->nr_vertices = (uint32_t)np;
	pm->vertices = xcalloc(np ? np : 1, sizeof *pm->vertices);
	for (int i = 0; i < nv; i++)
		if (to[i] >= 0)
			memcpy(pm->vertices[to[i]].pos, pos[i], sizeof pm->vertices[to[i]].pos);
	pm->nr_triangles = (uint32_t)nk;
	pm->triangles = xcalloc(nk ? nk : 1, sizeof *pm->triangles);
	for (int t = 0; t < nk; t++) {
		struct pol_triangle *pt = &pm->triangles[t];
		double n[3];
		double len = tri_normal(pos[kt[t][0]], pos[kt[t][1]], pos[kt[t][2]], n);
		for (int k = 0; k < 3; k++) {
			pt->vert_index[k] = (uint32_t)to[kt[t][k]];
			for (int a = 0; a < 3; a++)
				pt->normals[k][a] = (float)(n[a] / len);
		}
	}
	pol->meshes = xrealloc(pol->meshes, (pol->nr_meshes + 1) * sizeof *pol->meshes);
	pol->meshes[pol->nr_meshes++] = pm;
	struct rq_glb_info *info = &b->glb->info;
	info->walk_triangles = nk;
	info->walk_points = np;
	info->walk_joined = joined;
	info->walk_dropped = dropped;
	free(to);
	free(map);
	free(kt);
	free(korig);
}

static void add_primitive(struct build *b, struct pol *pol, const cgltf_node *n, int pi, const struct placing *pl,
                          const cJSON *ex, bool walk)
{
	const cgltf_primitive *pr = &n->mesh->primitives[pi];
	char lb[300], where[400];
	mesh_label(b, n, lb, sizeof lb);
	if (n->mesh->primitives_count > 1)
		snprintf(where, sizeof where, "mesh %s, part %d", lb, pi + 1);
	else
		snprintf(where, sizeof where, "mesh %s", lb);

	if (pr->type != cgltf_primitive_type_triangles && pr->type != cgltf_primitive_type_triangle_strip
	    && pr->type != cgltf_primitive_type_triangle_fan) {
		problem(b, false, "lines and points left out", "%s is made of %s, not triangles: left out", where,
		        pr->type == cgltf_primitive_type_points ? "points" : "lines");
		return;
	}
	if (pr->has_draco_mesh_compression) {
		problem(b, true, "compressed meshes", "%s is compressed (Draco): export without compression", where);
		return;
	}
	if (pr->targets_count)
		problem(b, false, "shape keys left out", "%s: its %d shape keys are left out: the game's models have none", where,
		        (int)pr->targets_count);
	const cgltf_accessor *apos = cgltf_find_accessor(pr, cgltf_attribute_type_position, 0);
	if (!apos) {
		problem(b, true, "meshes without points", "%s has no POSITION", where);
		return;
	}
	cgltf_size nv = apos->count;
	if (walk) {
		/* only its points and triangles: the collider takes no more */
		float *wpos = read_floats(b, apos, 3, nv, "points", where);
		int nwt = 0;
		uint32_t *wtri = wpos ? triangles(b, pr, nv, &nwt, where) : NULL;
		if (wpos && wtri && !b->nerrors)
			add_walk(b, pl, where, wpos, nv, wtri, nwt);
		free(wpos);
		free(wtri);
		return;
	}
	const cgltf_material *mat = pr->material;
	int texcoord = 0;
	const cgltf_texture_view *color_view = NULL;
	if (mat && mat->has_pbr_metallic_roughness && mat->pbr_metallic_roughness.base_color_texture.texture) {
		color_view = &mat->pbr_metallic_roughness.base_color_texture;
		texcoord = color_view->has_transform && color_view->transform.has_texcoord ? color_view->transform.texcoord
		                                                                            : color_view->texcoord;
	}
	if (mat && mat->normal_texture.texture && mat->normal_texture.texcoord != texcoord)
		problem(b, false, "normal maps on other UVs", "%s: its normal map is read with the colour's UVs", where);

	float *pos = read_floats(b, apos, 3, nv, "points", where);
	float *nrm = read_floats(b, cgltf_find_accessor(pr, cgltf_attribute_type_normal, 0), 3, nv, "normals", where);
	float *uv = read_floats(b, cgltf_find_accessor(pr, cgltf_attribute_type_texcoord, texcoord), 2, nv, "UVs", where);
	float *luv = NULL;
	int mi = b->mat_of[mat ? cgltf_material_index(b->d, mat) : b->d->materials_count];
	bool light = mi >= 0 && pol->materials[mi].m.textures[LIGHT_MAP];
	if (light) {
		luv = read_floats(b, cgltf_find_accessor(pr, cgltf_attribute_type_texcoord, 1), 2, nv, "light UVs", where);
		if (!luv)
			problem(b, false, "light maps without their UVs", "%s: its material's light map needs TEXCOORD_1; left out",
			        where);
	}
	const cgltf_accessor *acol = cgltf_find_accessor(pr, cgltf_attribute_type_color, 0);
	float *col = read_floats(b, acol, 4, nv, "colours", where);
	float *joints = NULL, *weights = NULL;
	if (pl->skinned) {
		joints = read_floats(b, cgltf_find_accessor(pr, cgltf_attribute_type_joints, 0), 4, nv, "joints", where);
		weights = read_floats(b, cgltf_find_accessor(pr, cgltf_attribute_type_weights, 0), 4, nv, "weights", where);
		if (!joints || !weights)
			problem(b, true, "skinned meshes without weights", "%s follows the skin but has no JOINTS_0 and WEIGHTS_0", where);
		const cgltf_accessor *w1 = cgltf_find_accessor(pr, cgltf_attribute_type_weights, 1);
		if (w1 && w1->count == nv) {
			float *more = read_floats(b, w1, 4, nv, "second weights", where);
			for (cgltf_size i = 0; more && i < nv; i++) {
				float s = more[i * 4] + more[i * 4 + 1] + more[i * 4 + 2] + more[i * 4 + 3];
				if (s > 1e-4f)
					problem(b, true, "points that follow more than 4 bones", "%s, point %d follows more than 4 bones: "
					        "the game takes 4 (in Blender's export, Limit to 4 bones a point)", where, (int)i);
			}
			free(more);
		}
	}
	int ntris = 0;
	uint32_t *tri = pos ? triangles(b, pr, nv, &ntris, where) : NULL;
	if (!pos || !tri || !ntris || (pl->skinned && (!joints || !weights)) || b->nerrors) {
		free(pos);
		free(nrm);
		free(uv);
		free(luv);
		free(col);
		free(joints);
		free(weights);
		free(tri);
		return;
	}
	if (color_view && uv)
		uv_transform(color_view, uv, nv);

	struct pol_mesh *pm = xcalloc(1, sizeof *pm);
	const char *game_name = json_string(ex, "rq_name");
	char fb[32];
	snprintf(fb, sizeof fb, "mesh %d", pol->nr_meshes);
	pm->name = sjis_name(game_name ? game_name : n->name && n->name[0] ? n->name : n->mesh->name, fb);
	const char *flags = json_string(ex, "rq_flags");
	float edge[4];
	bool has_edge = json_numbers(ex, "rq_edge", edge, 4);
	if (game_name || flags)
		pm->flags = parse_flags(b, flags, mesh_words, where);
	else
		pm->flags = derived_mesh_flags(b, mat);
	/* a room's meshes, as the game's rooms, have no outline unless the file gives one */
	if (b->room && !has_edge)
		pm->flags |= MESH_NO_EDGE;
	pm->material = mi >= 0 ? (uint32_t)mi : 0;
	if (has_edge) {
		pm->edge_color.r = (uint8_t)lroundf(fminf(fmaxf(edge[0], 0), 1) * 255);
		pm->edge_color.g = (uint8_t)lroundf(fminf(fmaxf(edge[1], 0), 1) * 255);
		pm->edge_color.b = (uint8_t)lroundf(fminf(fmaxf(edge[2], 0), 1) * 255);
		pm->edge_color.a = 255;
		pm->edge_size = edge[3] > 0 ? edge[3] : 0;
	}
	json_numbers(ex, "rq_uv_scroll", pm->uv_scroll, 2);
	json_numbers(ex, "rq_specular_color", pm->specular_color, 3);
	json_number(ex, "rq_specular_power", &pm->specular_power);

	float det = m4_det3(pl->m);
	bool flip = det < 0;
	pm->nr_vertices = (uint32_t)nv;
	pm->vertices = xcalloc(nv ? nv : 1, sizeof *pm->vertices);
	pm->nr_uvs = (uint32_t)nv;
	pm->uvs = xcalloc(nv ? nv : 1, sizeof *pm->uvs);
	for (cgltf_size i = 0; i < nv; i++) {
		struct pol_vertex *v = &pm->vertices[i];
		m4_point(pl->m, &pos[i * 3], v->pos);
		if (uv) {
			pm->uvs[i][0] = uv[i * 2];
			pm->uvs[i][1] = uv[i * 2 + 1];
		}
		if (pl->skinned) {
			v->weights = xcalloc(4, sizeof *v->weights);
			float total = 0;
			for (int k = 0; k < 4; k++) {
				float w = weights[i * 4 + k];
				float j = joints[i * 4 + k];
				if (!(w > 0))
					continue;
				if (j < 0 || j >= (float)b->skin->joints_count || j != floorf(j)) {
					problem(b, true, "points that follow a joint the skin lacks", "%s, point %d follows joint %g; the skin "
					        "has %d", where, (int)i, j, (int)b->skin->joints_count);
					continue;
				}
				v->weights[v->nr_weights].bone = (uint32_t)j;
				v->weights[v->nr_weights].weight = w;
				v->nr_weights++;
				total += w;
			}
			if (!(total > 1e-6f))
				problem(b, true, "points that follow no bone", "%s, point %d follows no bone (its weights add up to 0): "
				        "weight it in Blender", where, (int)i);
		} else if (pl->bone >= 0) {
			v->weights = xcalloc(1, sizeof *v->weights);
			v->weights[0].bone = (uint32_t)pl->bone;
			v->weights[0].weight = 1;
			v->nr_weights = 1;
		}
		for (int c = 0; c < 3; c++) {
			if (v->pos[c] < b->glb->info.min[c])
				b->glb->info.min[c] = v->pos[c];
			if (v->pos[c] > b->glb->info.max[c])
				b->glb->info.max[c] = v->pos[c];
		}
	}
	if (luv) {
		pm->nr_light_uvs = (uint32_t)nv;
		pm->light_uvs = xcalloc(nv ? nv : 1, sizeof *pm->light_uvs);
		for (cgltf_size i = 0; i < nv; i++) {
			pm->light_uvs[i][0] = luv[i * 2];
			pm->light_uvs[i][1] = luv[i * 2 + 1];
		}
	}
	if (col) {
		pm->nr_colors = (uint32_t)nv;
		pm->colors = xcalloc(nv ? nv : 1, sizeof *pm->colors);
		bool alphas = acol && acol->type == cgltf_type_vec4;
		if (alphas) {
			pm->nr_alphas = (uint32_t)nv;
			pm->alphas = xcalloc(nv ? nv : 1, sizeof *pm->alphas);
		}
		for (cgltf_size i = 0; i < nv; i++) {
			for (int c = 0; c < 3; c++)
				pm->colors[i][c] = srgb_encode(col[i * 4 + c]);
			if (alphas)
				pm->alphas[i] = fminf(fmaxf(col[i * 4 + 3], 0), 1);
		}
	}
	pm->nr_triangles = (uint32_t)ntris;
	pm->triangles = xcalloc(ntris ? ntris : 1, sizeof *pm->triangles);
	for (int t = 0; t < ntris; t++) {
		struct pol_triangle *pt = &pm->triangles[t];
		uint32_t c[3] = { tri[t * 3], tri[t * 3 + 1], tri[t * 3 + 2] };
		if (flip) {
			uint32_t x = c[1];
			c[1] = c[2];
			c[2] = x;
		}
		float flat[3] = { 0, 1, 0 };
		if (!nrm) {
			float e1[3], e2[3];
			for (int k = 0; k < 3; k++) {
				e1[k] = pm->vertices[c[1]].pos[k] - pm->vertices[c[0]].pos[k];
				e2[k] = pm->vertices[c[2]].pos[k] - pm->vertices[c[0]].pos[k];
			}
			cross3(e1, e2, flat);
			float l = len3(flat);
			if (l > 0 && isfinite(l)) {
				for (int k = 0; k < 3; k++)
					flat[k] /= l;
			} else {
				flat[0] = 0;
				flat[1] = 1;
				flat[2] = 0;
			}
		}
		for (int k = 0; k < 3; k++) {
			pt->vert_index[k] = pt->uv_index[k] = pt->light_uv_index[k] = c[k];
			pt->color_index[k] = pt->alpha_index[k] = pt->blend_uv_index[k] = pt->blend_weight_index[k] = c[k];
			if (nrm)
				m4_normal(pl->m, &nrm[c[k] * 3], pt->normals[k]);
			else
				memcpy(pt->normals[k], flat, sizeof flat);
		}
		pt->material_group_index = 0;
	}
	free(pos);
	free(nrm);
	free(uv);
	free(luv);
	free(col);
	free(joints);
	free(weights);
	free(tri);

	b->triangles += ntris;
	b->glb->info.meshes++;
	pol->meshes = xrealloc(pol->meshes, (pol->nr_meshes + 1) * sizeof *pol->meshes);
	pol->meshes[pol->nr_meshes++] = pm;
}

static void read_meshes(struct build *b, struct pol *pol)
{
	struct rq_glb_info *info = &b->glb->info;
	for (int c = 0; c < 3; c++) {
		info->min[c] = INFINITY;
		info->max[c] = -INFINITY;
	}
	for (int i = 0; i < b->ninsts && !b->nerrors; i++) {
		const cgltf_node *n = b->insts[i];
		struct placing pl;
		place_mesh(b, n, &pl);
		cJSON *ex = extras_json(&n->extras);
		if (!ex)
			ex = extras_json(&n->mesh->extras);
		if (n->weights_count || n->mesh->weights_count) {
			char lb[300];
			problem(b, false, "shape keys left out", "mesh %s: its shape keys' weights are left out",
			        mesh_label(b, n, lb, sizeof lb));
		}
		bool walk = is_walk(b, n, ex);
		for (cgltf_size p = 0; p < n->mesh->primitives_count && !b->nerrors; p++)
			add_primitive(b, pol, n, (int)p, &pl, ex, walk);
		cJSON_Delete(ex);
	}
	if (b->nerrors)
		return;
	if (b->walk)
		build_walk(b, pol);
	if (b->nerrors)
		return;
	if (!info->meshes) {
		problem(b, true, "files with no mesh", "the file has no mesh of triangles to draw");
		return;
	}
	if (b->triangles > RQ_GLB_MAX_TRIANGLES)
		problem(b, true, "models with too many triangles", "the model has %d triangles: the game takes %d at most",
		        b->triangles, RQ_GLB_MAX_TRIANGLES);
}

/* ---- animations ---- */

struct channel {
	const cgltf_node *node;
	int path;
	int interp;
	float *times;
	float *values;
	int nkeys;
	int ncomp;
};

/* A channel's value at t: the keys' first before them, their last after. */
static void sample(const struct channel *c, float t, float *out)
{
	int n = c->nkeys, nc = c->ncomp;
	bool cubic = c->interp == cgltf_interpolation_type_cubic_spline;
	int stride = cubic ? 3 * nc : nc, off = cubic ? nc : 0;
	if (n == 1 || t <= c->times[0]) {
		memcpy(out, &c->values[off], nc * sizeof(float));
		return;
	}
	if (t >= c->times[n - 1]) {
		memcpy(out, &c->values[(n - 1) * stride + off], nc * sizeof(float));
		return;
	}
	int lo = 0, hi = n - 1;
	while (hi - lo > 1) {
		int mid = (lo + hi) / 2;
		if (c->times[mid] <= t)
			lo = mid;
		else
			hi = mid;
	}
	float t0 = c->times[lo], t1 = c->times[hi], dt = t1 - t0;
	float s = dt > 0 ? (t - t0) / dt : 0;
	const float *a = &c->values[lo * stride + off], *bv = &c->values[hi * stride + off];
	if (c->interp == cgltf_interpolation_type_step) {
		memcpy(out, a, nc * sizeof(float));
	} else if (cubic) {
		const float *out_tan = &c->values[lo * stride + 2 * nc], *in_tan = &c->values[hi * stride];
		float s2 = s * s, s3 = s2 * s;
		for (int i = 0; i < nc; i++)
			out[i] = (2 * s3 - 3 * s2 + 1) * a[i] + (s3 - 2 * s2 + s) * dt * out_tan[i] + (-2 * s3 + 3 * s2) * bv[i]
			         + (s3 - s2) * dt * in_tan[i];
		if (c->path == cgltf_animation_path_type_rotation)
			q_normalize(out);
	} else if (c->path == cgltf_animation_path_type_rotation) {
		q_slerp(a, bv, s, out);
	} else {
		for (int i = 0; i < nc; i++)
			out[i] = a[i] + (bv[i] - a[i]) * s;
	}
}

/* The texture frames Rance Browser's export keeps for an animation (root extras rq_motions). */
static void read_txa(struct build *b, const char *anim, struct mot *mot)
{
	cgltf_data *d = b->d;
	for (cgltf_size i = 0; i < d->nodes_count; i++) {
		if (d->nodes[i].parent || !d->nodes[i].extras.data || !strstr(d->nodes[i].extras.data, "rq_motions"))
			continue;
		cJSON *ex = extras_json(&d->nodes[i].extras);
		const cJSON *mots = ex ? cJSON_GetObjectItemCaseSensitive(ex, "rq_motions") : NULL;
		const cJSON *o;
		cJSON_ArrayForEach(o, mots) {
			const char *a = json_string(o, "animation");
			const cJSON *txa = cJSON_GetObjectItemCaseSensitive(o, "txa");
			if (!a || strcmp(a, anim) || !cJSON_IsArray(txa))
				continue;
			int n = cJSON_GetArraySize(txa);
			if (n <= 0)
				continue;
			mot->texture_indices = xcalloc(n, sizeof *mot->texture_indices);
			mot->nr_texture_indices = (uint32_t)n;
			for (int k = 0; k < n; k++) {
				const cJSON *x = cJSON_GetArrayItem(txa, k);
				double v = cJSON_IsNumber(x) ? x->valuedouble : 0;
				mot->texture_indices[k] = v >= 0 && v < 1e6 ? (uint32_t)v : 0;
			}
			break;
		}
		cJSON_Delete(ex);
		if (mot->texture_indices)
			return;
	}
}

static struct mot *new_mot(const struct build *b, const char *name, int frames)
{
	struct mot *mot = xcalloc(1, sizeof(struct mot) + b->nbones * sizeof(struct mot_bone *));
	mot->name = xstrdup(name);
	mot->nr_frames = (uint32_t)frames;
	mot->nr_bones = (uint32_t)b->nbones;
	for (int k = 0; k < b->nbones; k++) {
		struct mot_bone *mb = xcalloc(1, sizeof(struct mot_bone) + sizeof(struct mot_frame) * frames);
		int p = b->bones[k].parent;
		mb->name = xstrdup(b->bones[k].name);
		mb->id = b->bones[k].id;
		mb->parent = p < 0 ? (uint32_t)-1 : b->bones[p].id;
		mot->motions[k] = mb;
	}
	return mot;
}

static void read_animation(struct build *b, const cgltf_animation *an, int index, int *bone_frames)
{
	cgltf_data *d = b->d;
	char name[256], lb[300];
	if (an->name && an->name[0])
		snprintf(name, sizeof name, "%s", an->name);
	else
		snprintf(name, sizeof name, "animation %d", index + 1);
	/* the game names a motion in Shift-JIS: two names that are one there are one name */
	char *sjis = sjis_name(name, "animation");
	for (int i = 0; i < b->glb->nanims; i++) {
		if (!strcmp(b->glb->anims[i].mot->name, sjis)) {
			char again[256];
			snprintf(again, sizeof again, "%.200s (%d)", name, index + 1);
			problem(b, false, "animations of one name", "two animations are named \"%s\" for the game: the second is "
			        "\"%s\"", name, again);
			snprintf(name, sizeof name, "%s", again);
			free(sjis);
			sjis = sjis_name(name, "animation");
			break;
		}
	}

	/* the nodes whose places make the bones': each bone's node and those above it, parents first */
	bool *need = xcalloc(d->nodes_count + 1, sizeof *need);
	for (int k = 0; k < b->nbones; k++) {
		for (const cgltf_node *a = b->bones[k].node; a; a = a->parent)
			need[cgltf_node_index(d, a)] = true;
	}
	int *order = xmalloc((d->nodes_count + 1) * sizeof *order), norder = 0;
	int *depth = xcalloc(d->nodes_count + 1, sizeof *depth);
	for (cgltf_size i = 0; i < d->nodes_count; i++) {
		if (!need[i])
			continue;
		for (const cgltf_node *a = d->nodes[i].parent; a; a = a->parent)
			depth[i]++;
		order[norder++] = (int)i;
	}
	for (int i = 1; i < norder; i++) {
		int x = order[i], k = i;
		while (k > 0 && depth[order[k - 1]] > depth[x]) {
			order[k] = order[k - 1];
			k--;
		}
		order[k] = x;
	}

	/* its channels on those nodes */
	struct channel *ch = xcalloc(an->channels_count + 1, sizeof *ch);
	int nch = 0;
	float t_first = INFINITY, t_last = -INFINITY;
	bool left_out = false;
	for (cgltf_size c = 0; c < an->channels_count; c++) {
		const cgltf_animation_channel *src = &an->channels[c];
		if (!src->target_node || !src->sampler)
			continue;
		if (src->target_path == cgltf_animation_path_type_weights) {
			problem(b, false, "shape keys left out", "animation \"%s\" moves shape keys: left out", name);
			continue;
		}
		if (src->target_path != cgltf_animation_path_type_translation && src->target_path != cgltf_animation_path_type_rotation
		    && src->target_path != cgltf_animation_path_type_scale)
			continue;
		if (!need[cgltf_node_index(d, src->target_node)]) {
			if (!left_out)
				problem(b, false, "animated nodes that are no bone", "animation \"%s\" moves %s, %s: left out", name,
				        node_label(b, src->target_node, lb, sizeof lb), b->mode == MODE_SKIN
				        ? "which is no bone of the skin (with a skin, only its bones move)"
				        : b->mode == MODE_MOVES ? "which has no bone's name of the game model"
				        : "which moves no point of the model");
			left_out = true;
			continue;
		}
		const cgltf_accessor *in = src->sampler->input, *out = src->sampler->output;
		int nc = src->target_path == cgltf_animation_path_type_rotation ? 4 : 3;
		bool cubic = src->sampler->interpolation == cgltf_interpolation_type_cubic_spline;
		if (!in || !out || !in->count || cgltf_num_components(in->type) != 1
		    || (int)cgltf_num_components(out->type) != nc || out->count != in->count * (cubic ? 3 : 1)) {
			problem(b, true, "animations that do not read", "animation \"%s\": a channel of %s does not read", name,
			        node_label(b, src->target_node, lb, sizeof lb));
			continue;
		}
		struct channel *k = &ch[nch];
		k->node = src->target_node;
		k->path = src->target_path;
		k->interp = src->sampler->interpolation;
		k->nkeys = (int)in->count;
		k->ncomp = nc;
		k->times = xmalloc(in->count * sizeof(float));
		k->values = xmalloc(out->count * nc * sizeof(float));
		if (cgltf_accessor_unpack_floats(in, k->times, in->count) != in->count
		    || cgltf_accessor_unpack_floats(out, k->values, out->count * nc) != out->count * nc) {
			problem(b, true, "animations that do not read", "animation \"%s\": a channel of %s does not read", name,
			        node_label(b, src->target_node, lb, sizeof lb));
			free(k->times);
			free(k->values);
			continue;
		}
		bool sorted = true;
		for (int i = 0; i < k->nkeys; i++) {
			if (!isfinite(k->times[i]) || (i && k->times[i] < k->times[i - 1]))
				sorted = false;
		}
		if (!sorted) {
			problem(b, true, "animations whose times go back", "animation \"%s\": the keys of %s are not in order of time",
			        name, node_label(b, src->target_node, lb, sizeof lb));
			free(k->times);
			free(k->values);
			continue;
		}
		if (k->times[0] < t_first)
			t_first = k->times[0];
		if (k->times[k->nkeys - 1] > t_last)
			t_last = k->times[k->nkeys - 1];
		nch++;
	}
	int frames = 1;
	if (nch) {
		double len = (double)t_last - t_first;
		if (len * FPS > RQ_GLB_MAX_FRAMES) {
			problem(b, true, "animations too long", "animation \"%s\" is %.1f seconds: the most is %d frames (%d seconds)",
			        name, len, RQ_GLB_MAX_FRAMES, RQ_GLB_MAX_FRAMES / 30);
			nch = -nch;
		} else {
			frames = (int)floor(len * FPS + 0.5) + 1;
		}
	} else {
		t_first = 0;
	}
	*bone_frames += frames * b->nbones;
	if (nch < 0 || b->nerrors) {
		for (int i = 0; i < (nch < 0 ? -nch : nch); i++) {
			free(ch[i].times);
			free(ch[i].values);
		}
		free(ch);
		free(need);
		free(order);
		free(depth);
		free(sjis);
		return;
	}

	struct mot *mot = new_mot(b, sjis, frames);
	free(sjis);
	/* the nodes a channel moves, whose matrix (if they have one) gives way to their keys */
	bool *animated = xcalloc(d->nodes_count + 1, sizeof *animated);
	for (int i = 0; i < nch; i++)
		animated[cgltf_node_index(d, ch[i].node)] = true;
	float (*trs_t)[3] = xmalloc((d->nodes_count + 1) * sizeof *trs_t);
	float (*trs_r)[4] = xmalloc((d->nodes_count + 1) * sizeof *trs_r);
	float (*trs_s)[3] = xmalloc((d->nodes_count + 1) * sizeof *trs_s);
	float (*world)[16] = xmalloc((d->nodes_count + 1) * sizeof *world);
	float (*gpos)[3] = xmalloc((b->nbones + 1) * sizeof *gpos);
	float (*grot)[4] = xmalloc((b->nbones + 1) * sizeof *grot);
	/* each bone's size from its place at bind (at rest for an animations file's node), and its size
	 * from its parent at each frame, bone after bone; kept only when one is not 1 (2.89.0) */
	float *gsize = xmalloc((b->nbones + 1) * sizeof *gsize);
	float *lsize = xmalloc(((size_t)b->nbones * frames + 1) * sizeof *lsize);
	bool sized = false;
	bool *told = xcalloc(b->nbones + 1, sizeof *told);
	for (int f = 0; f < frames; f++) {
		float t = (float)(t_first + f / FPS);
		for (int i = 0; i < norder; i++)
			node_trs(&d->nodes[order[i]], trs_t[order[i]], trs_r[order[i]], trs_s[order[i]]);
		for (int i = 0; i < nch; i++) {
			int ni = (int)cgltf_node_index(d, ch[i].node);
			float *dst = ch[i].path == cgltf_animation_path_type_translation ? trs_t[ni]
			           : ch[i].path == cgltf_animation_path_type_rotation ? trs_r[ni] : trs_s[ni];
			sample(&ch[i], t, dst);
		}
		for (int i = 0; i < norder; i++) {
			int ni = order[i];
			const cgltf_node *n = &d->nodes[ni];
			float local[16];
			if (n->has_matrix && !animated[ni])
				memcpy(local, n->matrix, sizeof local);
			else
				m4_trs(trs_t[ni], trs_r[ni], trs_s[ni], local);
			if (n->parent)
				m4_mul(world[cgltf_node_index(d, n->parent)], local, world[ni]);
			else
				memcpy(world[ni], local, sizeof local);
		}
		for (int k = 0; k < b->nbones; k++) {
			const struct bone_src *bs = &b->bones[k];
			float size = 1, axes[3];
			gsize[k] = 1;
			if (!bs->node) {
				/* an animations file's bone held at rest: from its parent, below */
				gpos[k][0] = gpos[k][1] = gpos[k][2] = 0;
				grot[k][0] = grot[k][1] = grot[k][2] = 0;
				grot[k][3] = 1;
				continue;
			}
			int ni = (int)cgltf_node_index(d, bs->node);
			float place[16];
			memcpy(place, world[ni], sizeof place);
			bool ok = true;
			if (b->mode == MODE_NODES) {
				for (int c = 0; c < 3; c++) {
					if (fabsf(trs_s[ni][c] - bs->own[c]) > SIZE_TOLERANCE * fabsf(bs->own[c]))
						ok = false;
					for (int r = 0; r < 4; r++)
						place[c * 4 + r] /= bs->own[c];
				}
			}
			bool even = split_similar(place, gpos[k], grot[k], &size, axes);
			if (!even || (b->mode == MODE_NODES && fabsf(size - bs->size) > SIZE_TOLERANCE * bs->size))
				ok = false;
			if (!ok && !told[k]) {
				told[k] = true;
				if (b->mode == MODE_NODES)
					problem(b, true, "animations that change a bone's size", "animation \"%s\" at %.2f s: node %s "
					        "changes its size (%.3g, %.3g, %.3g against %.3g): a model without a skin only moves and "
					        "turns its parts", name, t, node_label(b, bs->node, lb, sizeof lb), axes[0], axes[1],
					        axes[2], bs->size);
				else
					problem(b, true, "animations that size a bone unevenly", "animation \"%s\" at %.2f s: bone %s is "
					        "sized unevenly (%.3g, %.3g, %.3g against %.3g): a bone may grow or shrink, the same "
					        "on its three axes (in Blender, scale it with S alone, not S and an axis)", name, t,
					        node_label(b, bs->node, lb, sizeof lb), axes[0], axes[1], axes[2], bs->size);
			}
			/* a skin's bone grows or shrinks evenly (2.89.0): its size from its bind's */
			if (even && b->mode != MODE_NODES) {
				gsize[k] = size / bs->size;
				if (gsize[k] < 0.01f || gsize[k] > 100.0f) {
					if (!told[k])
						problem(b, true, "animations that size a bone too far", "animation \"%s\" at %.2f s: bone %s "
						        "is %.3g times its size: a bone may be a hundredth to a hundred times its size", name,
						        t, node_label(b, bs->node, lb, sizeof lb), gsize[k]);
					told[k] = true;
					gsize[k] = 1;
				}
			}
			if (b->mode == MODE_MOVES) {
				/* the node's place times the move from its rest to the game's bind */
				float dp[3];
				q_rotate(grot[k], bs->dpos, dp);
				for (int c = 0; c < 3; c++)
					gpos[k][c] += dp[c] * gsize[k];
				q_mul(grot[k], bs->drot, grot[k]);
				q_normalize(grot[k]);
			}
		}
		for (int i = 0; b->mode == MODE_MOVES && i < b->nbones; i++) {
			/* a bone the file lacks: its bind's place from its parent */
			int k = b->order[i], p = b->bones[k].parent;
			const struct bone_src *bs = &b->bones[k];
			if (bs->node)
				continue;
			if (p < 0) {
				memcpy(gpos[k], bs->dpos, sizeof gpos[k]);
				memcpy(grot[k], bs->drot, sizeof grot[k]);
				continue;
			}
			float dp[3];
			q_rotate(grot[p], bs->dpos, dp);
			for (int c = 0; c < 3; c++)
				gpos[k][c] = gpos[p][c] + dp[c] * gsize[p];
			gsize[k] = gsize[p];
			q_mul(grot[p], bs->drot, grot[k]);
			q_normalize(grot[k]);
		}
		for (int k = 0; k < b->nbones; k++) {
			struct mot_frame *fr = &mot->motions[k]->frames[f];
			int p = b->bones[k].parent;
			float rot[4];
			if (p < 0) {
				memcpy(fr->pos, gpos[k], 3 * sizeof(float));
				memcpy(rot, grot[k], sizeof rot);
				lsize[(size_t)k * frames + f] = gsize[k];
			} else {
				float inv[4] = { -grot[p][0], -grot[p][1], -grot[p][2], grot[p][3] };
				float dpos[3] = { (gpos[k][0] - gpos[p][0]) / gsize[p], (gpos[k][1] - gpos[p][1]) / gsize[p],
				                  (gpos[k][2] - gpos[p][2]) / gsize[p] };
				q_rotate(inv, dpos, fr->pos);
				q_mul(inv, grot[k], rot);
				q_normalize(rot);
				lsize[(size_t)k * frames + f] = gsize[k] / gsize[p];
			}
			if (fabsf(lsize[(size_t)k * frames + f] - 1) > 1e-4f)
				sized = true;
			if (f > 0) {
				const float *prev = mot->motions[k]->frames[f - 1].rotq;
				if (prev[0] * rot[0] + prev[1] * rot[1] + prev[2] * rot[2] + prev[3] * rot[3] < 0) {
					for (int i = 0; i < 4; i++)
						rot[i] = -rot[i];
				}
			}
			memcpy(fr->rotq, rot, sizeof rot);
		}
	}
	read_txa(b, name, mot);

	struct rq_glb *g = b->glb;
	g->anims = xrealloc(g->anims, (g->nanims + 1) * sizeof *g->anims);
	g->anims[g->nanims].name = xstrdup(name);
	g->anims[g->nanims].frames = frames;
	g->anims[g->nanims].mot = mot;
	g->nanims++;

	for (int i = 0; i < nch; i++) {
		free(ch[i].times);
		free(ch[i].values);
	}
	free(ch);
	free(need);
	free(order);
	free(depth);
	free(animated);
	free(trs_t);
	free(trs_r);
	free(trs_s);
	free(world);
	if (sized && !b->nerrors)
		mot->rq_sizes = lsize;
	else
		free(lsize);
	free(gsize);
	free(gpos);
	free(grot);
	free(told);
}

static void read_animations(struct build *b)
{
	int bone_frames = 0;
	for (cgltf_size a = 0; a < b->d->animations_count && !b->nerrors; a++)
		read_animation(b, &b->d->animations[a], (int)a, &bone_frames);
	if (!b->nerrors && b->nbones && bone_frames > RQ_GLB_MAX_BONE_FRAMES)
		problem(b, true, "models with too much animation", "the animations hold %d bone frames (frames times bones): "
		        "the most is %d", bone_frames, RQ_GLB_MAX_BONE_FRAMES);
}

/* ---- the file ---- */

static const char *result_text(cgltf_result r)
{
	switch (r) {
	case cgltf_result_data_too_short: return "the file is cut off";
	case cgltf_result_unknown_format: return "the file is not glTF (a .glb, or a .gltf)";
	case cgltf_result_invalid_json: return "its JSON does not read";
	case cgltf_result_invalid_gltf: return "it breaks glTF's rules";
	case cgltf_result_file_not_found: return "a file it names is not in the mod's folder";
	case cgltf_result_io_error: return "a file it names does not read";
	case cgltf_result_out_of_memory: return "it is too large to read";
	case cgltf_result_legacy_gltf: return "it is glTF 1.0: export it as glTF 2.0";
	default: return "it does not read";
	}
}

struct read_ctx {
	rq_glb_read_fn read;
	void *ctx;
};

static cgltf_result file_read(const struct cgltf_memory_options *mo, const struct cgltf_file_options *fo, const char *path,
                              cgltf_size *size, void **data)
{
	(void)mo;
	const struct read_ctx *rc = fo->user_data;
	if (!rc || !rc->read)
		return cgltf_result_file_not_found;
	size_t n = 0;
	uint8_t *bytes = rc->read(rc->ctx, path, &n);
	if (!bytes)
		return cgltf_result_file_not_found;
	if (*size && n < *size) {
		free(bytes);
		return cgltf_result_data_too_short;
	}
	*size = n;
	*data = bytes;
	return cgltf_result_success;
}

static void file_release(const struct cgltf_memory_options *mo, const struct cgltf_file_options *fo, void *data)
{
	(void)mo;
	(void)fo;
	free(data);
}

/* A .glb's header, or the brace a .gltf's JSON starts with: cgltf reads any other file as JSON and
 * says only that its JSON does not read. */
static bool looks_like_gltf(const uint8_t *p, size_t n)
{
	if (n >= 4 && !memcmp(p, "glTF", 4))
		return true;
	size_t i = 0;
	while (i < n && (p[i] == ' ' || p[i] == '\t' || p[i] == '\r' || p[i] == '\n'))
		i++;
	return i < n && p[i] == '{';
}

static bool extension_known(const char *e)
{
	static const char *const known[] = { "KHR_texture_transform", "KHR_materials_unlit", "KHR_mesh_quantization" };
	for (size_t i = 0; i < sizeof known / sizeof known[0]; i++) {
		if (!strcmp(e, known[i]))
			return true;
	}
	return false;
}

static struct amt *make_amt(const struct pol *pol, float (*spec)[3])
{
	int n = (int)pol->nr_materials;
	struct amt *amt = xcalloc(1, sizeof(struct amt) + n * sizeof(struct amt_material *));
	amt->version = 4;
	amt->nr_materials = n;
	for (int i = 0; i < n; i++) {
		struct amt_material *m = xcalloc(1, sizeof(struct amt_material) + 7 * sizeof(float));
		m->name = xstrdup(pol->materials[i].m.name);
		m->fields[AMT_SPECULAR_STRENGTH] = spec[i][0];
		m->fields[AMT_SPECULAR_SHININESS] = spec[i][1];
		m->fields[AMT_SHADOW_DARKNESS] = spec[i][2];
		amt->materials[i] = m;
	}
	return amt;
}

static void free_build(struct build *b)
{
	free(b->kinds);
	free(b->in_scene);
	free(b->rest);
	free(b->insts);
	free(b->bone_of);
	for (int i = 0; i < b->nbones; i++)
		free(b->bones[i].name);
	free(b->bones);
	free(b->order);
	free(b->mat_of);
	free(b->cut_blend);
	free(b->walk_pos);
	free(b->walk_tri);
	free(b->walk_part);
	for (int i = 0; i < b->walk_nparts; i++)
		free(b->walk_parts[i].where);
	free(b->walk_parts);
}

/* The file read as glTF and checked as one (its size, its JSON, the extensions it needs, its
 * buffers, glTF's rules): b->glb holds it. False with the problem in the report (b->glb may be
 * NULL); the caller frees b and b->glb either way. */
static bool open_file(struct build *b, const void *data, size_t size, const char *name, rq_glb_read_fn read, void *ctx,
                      struct rq_glb_report *report)
{
	memset(b, 0, sizeof *b);
	if (report)
		memset(report, 0, sizeof *report);
	b->report = report;
	b->file = name && name[0] ? name : "model.glb";
	b->read = read;
	b->ctx = ctx;
	if (!data || !size) {
		problem(b, true, "empty files", "the file is empty");
		return false;
	}
	if (size > RQ_GLB_MAX_FILE) {
		problem(b, true, "files too large", "the file is %.1f MB: the most is %u MB", size / 1048576.0,
		        RQ_GLB_MAX_FILE / 1048576u);
		return false;
	}

	struct rq_glb *g = xcalloc(1, sizeof *g);
	b->glb = g;
	g->name = xstrdup(b->file);
	g->bytes = xmalloc(size);
	memcpy(g->bytes, data, size);
	g->size = size;
	struct read_ctx rc = { read, ctx };
	cgltf_options opts;
	memset(&opts, 0, sizeof opts);
	opts.file.read = file_read;
	opts.file.release = file_release;
	opts.file.user_data = &rc;

	cgltf_result res = cgltf_parse(&opts, g->bytes, size, &g->data);
	if (res != cgltf_result_success) {
		if (res == cgltf_result_invalid_json && !looks_like_gltf(g->bytes, size))
			res = cgltf_result_unknown_format;
		problem(b, true, "files that do not read", "%s", result_text(res));
		return false;
	}
	b->d = g->data;
	unescape_names(b->d);
	for (cgltf_size i = 0; i < b->d->extensions_required_count; i++) {
		const char *e = b->d->extensions_required[i];
		if (!strcmp(e, "KHR_draco_mesh_compression") || !strcmp(e, "EXT_meshopt_compression")
		    || !strcmp(e, "KHR_meshopt_compression"))
			problem(b, true, "compressed files", "the file is compressed (%s): export without compression", e);
		else if (!extension_known(e))
			problem(b, true, "extensions the game does not read", "the file needs the extension %s, which the game "
			        "does not read: export without it", e);
	}
	for (cgltf_size i = 0; i < b->d->buffers_count; i++) {
		const char *uri = b->d->buffers[i].uri;
		if (uri && strncmp(uri, "data:", 5)) {
			char *path = file_path(b->file, uri);
			if (!path)
				problem(b, true, "files outside the mod", "the file names \"%s\", outside the mod's folder", uri);
			free(path);
		}
	}
	if (b->nerrors)
		return false;
	res = cgltf_load_buffers(&opts, g->data, b->file);
	g->data->file.user_data = NULL;
	if (res != cgltf_result_success) {
		problem(b, true, "files that do not read", "its data: %s", result_text(res));
		return false;
	}
	res = cgltf_validate(g->data);
	if (res != cgltf_result_success) {
		/* cgltf_validate says too short for a count or an index past its data, else invalid */
		problem(b, true, "files that do not read", "%s", res == cgltf_result_data_too_short
		        ? "a count or an index goes past its data (it breaks glTF's rules)" : result_text(res));
		return false;
	}
	g->nimages = (int)b->d->images_count;
	g->images = xcalloc(g->nimages + 1, sizeof *g->images);
	return true;
}

static void read_markers(struct build *b);
static void room_floor(struct rq_glb *g);

static struct rq_glb *open_model(const void *data, size_t size, const char *name, rq_glb_read_fn read, void *ctx,
                                 struct rq_glb_report *report, bool room)
{
	struct build b;
	struct pol *pol = NULL;
	float (*spec)[3] = NULL;
	if (!open_file(&b, data, size, name, read, ctx, report))
		goto fail;
	struct rq_glb *g = b.glb;
	b.room = g->room = room;
	if (!read_scene(&b))
		goto fail;
	if (room)
		read_markers(&b);
	if (b.nerrors || !read_bones(&b))
		goto fail;
	pol = xcalloc(1, sizeof *pol);
	pol->version = 1;
	bool amt_values = false;
	read_materials(&b, pol, &spec, &amt_values);
	if (b.nerrors)
		goto fail;
	read_meshes(&b, pol);
	if (b.nerrors)
		goto fail;
	if (room && !b.walk)
		problem(&b, true, RQ_GLB_NO_WALK, "the room has no walk mesh, the floor the party walks on: a mesh "
		        "named walk, or one whose object has the custom property rq_walk_mesh set to 1 (Blender's export "
		        "writes custom properties only with Include > Custom Properties on)");
	if (room && b.triangles > ROOM_HEAVY)
		problem(&b, false, "heavy rooms", "the room draws %d triangles: the game's largest draws 28,268, and past "
		        "%d the map may slow down", b.triangles, ROOM_HEAVY);
	if (b.nerrors)
		goto fail;
	pol->nr_bones = (uint32_t)b.nbones;
	pol->bones = xcalloc(b.nbones ? b.nbones : 1, sizeof *pol->bones);
	for (int k = 0; k < b.nbones; k++) {
		struct pol_bone *pb = &pol->bones[k];
		const struct bone_src *bs = &b.bones[k];
		pb->name = xstrdup(bs->name);
		pb->id = (uint32_t)k;
		pb->parent = bs->parent;
		/* model.c's inverse bind matrix R(rotq) T(pos): the bind's turn and move undone */
		pb->pos[0] = -bs->pos[0];
		pb->pos[1] = -bs->pos[1];
		pb->pos[2] = -bs->pos[2];
		pb->rotq[0] = -bs->rot[0];
		pb->rotq[1] = -bs->rot[1];
		pb->rotq[2] = -bs->rot[2];
		pb->rotq[3] = bs->rot[3];
	}
	g->pol = pol;
	pol = NULL;
	if (amt_values)
		g->amt = make_amt(g->pol, spec);
	if (room && b.d->animations_count)
		problem(&b, false, "animations left out", "the room's %d animation%s left out: a room does not move (a "
		        "texture's rq_uv_scroll does)", (int)b.d->animations_count, b.d->animations_count == 1 ? " is" : "s are");
	else
		read_animations(&b);
	if (b.nerrors)
		goto fail;

	struct rq_glb_info *info = &g->info;
	info->bones = b.nbones;
	info->skinned = b.mode == MODE_SKIN;
	info->triangles = b.triangles;
	info->materials = b.nmats;
	for (int i = 0; i < g->nimages; i++)
		info->pictures += g->images[i].ok;
	info->animations = g->nanims;
	info->walk_mesh = b.walk;
	if (room) {
		for (uint32_t i = 0; i < g->pol->nr_meshes && !g->walk; i++) {
			if (g->pol->meshes[i] && !strcmp(g->pol->meshes[i]->name, "collision"))
				g->walk = collider_create(g->pol->meshes[i]);
		}
		room_floor(g);
	}
	free(spec);
	report_rest(&b);
	free_build(&b);
	return g;
fail:
	if (pol)
		pol_free(pol);
	free(spec);
	report_rest(&b);
	free_build(&b);
	rq_glb_free(b.glb);
	return NULL;
}

struct rq_glb *rq_glb_open(const void *data, size_t size, const char *name, rq_glb_read_fn read, void *ctx,
                           struct rq_glb_report *report)
{
	return open_model(data, size, name, read, ctx, report, false);
}

struct rq_glb_bone *rq_glb_pol_bones(const struct pol *pol, int *n)
{
	struct rq_glb_bone *bones = xcalloc(pol->nr_bones ? pol->nr_bones : 1, sizeof *bones);
	for (uint32_t i = 0; i < pol->nr_bones; i++) {
		const struct pol_bone *pb = &pol->bones[i];
		bones[i].name = pb->name;
		bones[i].id = pb->id;
		bones[i].parent = -1;
		for (uint32_t j = 0; pb->parent >= 0 && j < pol->nr_bones; j++) {
			if (pol->bones[j].id == (uint32_t)pb->parent) {
				bones[i].parent = (int)j;
				break;
			}
		}
		memcpy(bones[i].pos, pb->pos, sizeof bones[i].pos);
		memcpy(bones[i].rotq, pb->rotq, sizeof bones[i].rotq);
	}
	*n = (int)pol->nr_bones;
	return bones;
}

struct rq_glb *rq_glb_open_moves(const void *data, size_t size, const char *name, rq_glb_read_fn read, void *ctx,
                                 const struct rq_glb_bone *bones, int nbones, struct rq_glb_report *report)
{
	struct build b;
	if (!open_file(&b, data, size, name, read, ctx, report))
		goto fail;
	b.mode = MODE_MOVES;
	if (!read_scene(&b))
		goto fail;
	if (!b.d->animations_count)
		problem(&b, true, "files with no animation", "the file has no animation: an animations file gives the game "
		        "model its moves");
	if (!read_moves_bones(&b, bones, nbones) || b.nerrors)
		goto fail;
	read_animations(&b);
	if (b.nerrors)
		goto fail;
	struct rq_glb_info *info = &b.glb->info;
	info->bones = b.nbones;
	info->moved = b.matched;
	info->animations = b.glb->nanims;
	report_rest(&b);
	free_build(&b);
	return b.glb;
fail:
	report_rest(&b);
	free_build(&b);
	rq_glb_free(b.glb);
	return NULL;
}

/* ---- a room ---- */

static const char SIDES[] = "NSEW";
static const char *const SIDE_NAMES[4] = { "north", "south", "east", "west" };

enum { MARK_NONE, MARK_START, MARK_EXIT, MARK_SPOT, MARK_WIDE, MARK_ALMOST };

/* What an empty's name marks: start or start.N, .E, .S, .W (*letter its facing, S by default),
 * exit.N, .S, .E, .W (*letter its side), a name that begins with spot or wide; in any case, with
 * ".", "_", "-" or " " before the letter, and Blender's ".001" after any of them. MARK_ALMOST: a
 * name that begins as a start's or an exit's but is neither. */
static int mark_kind(const char *name, char *letter)
{
	char s[64];
	size_t n = 0;
	for (; name[n] && n < sizeof s - 1; n++)
		s[n] = (char)ascii_lower((unsigned char)name[n]);
	s[n] = '\0';
	/* Blender's .001 */
	size_t d = n;
	while (d > 0 && s[d - 1] >= '0' && s[d - 1] <= '9')
		d--;
	if (d > 0 && d + 3 <= n && s[d - 1] == '.')
		s[d - 1] = '\0';
	if (!strncmp(s, "spot", 4))
		return MARK_SPOT;
	if (!strncmp(s, "wide", 4))
		return MARK_WIDE;
	bool start = !strncmp(s, "start", 5), exit = !strncmp(s, "exit", 4);
	if (!start && !exit)
		return MARK_NONE;
	const char *rest = s + (start ? 5 : 4);
	if (start && !*rest) {
		*letter = 'S';
		return MARK_START;
	}
	if (strchr("._- ", rest[0]) && rest[0] && rest[1] && strchr("nesw", rest[1]) && !rest[2]) {
		*letter = (char)(rest[1] - 'a' + 'A');
		return start ? MARK_START : MARK_EXIT;
	}
	return MARK_ALMOST;
}

static int mark_cmp(const void *p, const void *q)
{
	const struct rq_glb_mark *a = p, *b = q;
	for (size_t i = 0;; i++) {
		int x = ascii_lower((unsigned char)a->name[i]), y = ascii_lower((unsigned char)b->name[i]);
		if (x != y || !x)
			return x - y;
	}
}

/* The markers of a room's scene: each empty (a node with no mesh, camera or light) named as one,
 * at the cell under it. */
static void read_markers(struct build *b)
{
	struct rq_glb_marks *m = &b->glb->marks;
	m->facing = 'S';
	for (cgltf_size i = 0; i < b->d->nodes_count; i++) {
		const cgltf_node *n = &b->d->nodes[i];
		char letter = 0;
		if (!b->in_scene[i] || !n->name || !n->name[0] || n->camera || n->light)
			continue;
		int kind = mark_kind(n->name, &letter);
		if (kind == MARK_NONE)
			continue;
		if (n->mesh) {
			if (kind != MARK_ALMOST)
				problem(b, false, "meshes named as markers", "the mesh \"%s\" is named as a marker, which is an "
				        "empty (in Blender, Add > Empty): it is drawn, and marks nothing", n->name);
			continue;
		}
		if (kind == MARK_ALMOST) {
			problem(b, false, "empties named almost as markers", "the empty \"%s\" marks nothing: a start is start, "
			        "start.N, start.E, start.S or start.W, an exit exit.N, exit.S, exit.E or exit.W", n->name);
			continue;
		}
		const float *at = &b->rest[i][12];
		double x = at[0], y = -(double)at[2];
		if (!(x >= 0 && x < 200 && y >= 0 && y < 200)) {
			problem(b, true, "markers outside the room's square", "the empty \"%s\" is at X %.1f, Y %.1f, outside the "
			        "room's square: the cells lie 0 to 200 m on X and Y", n->name, x, y);
			continue;
		}
		struct rq_glb_mark mk;
		memset(&mk, 0, sizeof mk);
		snprintf(mk.name, sizeof mk.name, "%s", n->name);
		mk.x = (int)floor(x / 4);
		mk.z = (int)floor(y / 4);
		mk.empty = true;
		if (kind == MARK_START) {
			if (m->has_start) {
				problem(b, true, "rooms with two starts", "the empties \"%s\" and \"%s\" are both a start: a room "
				        "has one", m->start.name, mk.name);
				continue;
			}
			m->has_start = true;
			m->start = mk;
			m->facing = letter;
		} else if (kind == MARK_EXIT) {
			int side = (int)(strchr(SIDES, letter) - SIDES);
			if (m->has_exit[side]) {
				problem(b, true, "rooms with two exits on a side", "the empties \"%s\" and \"%s\" are both the %s "
				        "exit: a room has one a side", m->exits[side].name, mk.name, SIDE_NAMES[side]);
				continue;
			}
			m->has_exit[side] = true;
			m->exits[side] = mk;
		} else {
			bool spot = kind == MARK_SPOT;
			struct rq_glb_mark **list = spot ? &m->spots : &m->wide;
			int *count = spot ? &m->nspots : &m->nwide;
			*list = xrealloc(*list, (*count + 1) * sizeof **list);
			(*list)[(*count)++] = mk;
		}
	}
	if (m->nspots > 1)
		qsort(m->spots, m->nspots, sizeof *m->spots, mark_cmp);
	if (m->nwide > 1)
		qsort(m->wide, m->nwide, sizeof *m->wide, mark_cmp);
}

/* Each cell's walk triangle under its centre, as the walk test finds it: the first in the walk
 * mesh's order that holds the centre (the triangles over a cell's box are tried in that order). */
static void room_floor(struct rq_glb *g)
{
	const int NC = RQ_GLB_ROOM_CELLS * RQ_GLB_ROOM_CELLS;
	g->cell_tri = xmalloc(NC * sizeof *g->cell_tri);
	for (int i = 0; i < NC; i++)
		g->cell_tri[i] = -1;
	g->info.floor = 0;
	if (!g->walk)
		return;
	int nt = g->walk->nr_triangles;
	int (*range)[4] = xmalloc((nt ? nt : 1) * sizeof *range);
	int *count = xcalloc(NC + 1, sizeof *count);
	for (int t = 0; t < nt; t++) {
		float box[4];
		collider_box(g->walk, t, box);
		cells_under(box[0], box[1], box[2], box[3], range[t]);
		for (int cz = range[t][1]; cz <= range[t][3]; cz++)
			for (int cx = range[t][0]; cx <= range[t][2]; cx++)
				count[cx + cz * RQ_GLB_ROOM_CELLS + 1]++;
	}
	for (int i = 0; i < NC; i++)
		count[i + 1] += count[i];
	int *list = xmalloc((count[NC] ? count[NC] : 1) * sizeof *list);
	int *fill = xmalloc(NC * sizeof *fill);
	memcpy(fill, count, NC * sizeof *fill);
	for (int t = 0; t < nt; t++)
		for (int cz = range[t][1]; cz <= range[t][3]; cz++)
			for (int cx = range[t][0]; cx <= range[t][2]; cx++)
				list[fill[cx + cz * RQ_GLB_ROOM_CELLS]++] = t;
	for (int cell = 0; cell < NC; cell++) {
		int cx = cell % RQ_GLB_ROOM_CELLS, cz = cell / RQ_GLB_ROOM_CELLS;
		vec2 c = { 4.f * cx + 2.f, -(4.f * cz + 2.f) };
		for (int i = count[cell]; i < count[cell + 1]; i++) {
			if (collider_holds(g->walk, list[i], c)) {
				g->cell_tri[cell] = list[i];
				g->info.floor++;
				break;
			}
		}
	}
	free(range);
	free(count);
	free(list);
	free(fill);
}

struct rq_glb *rq_glb_open_room(const void *data, size_t size, const char *name, rq_glb_read_fn read, void *ctx,
                                struct rq_glb_report *report)
{
	return open_model(data, size, name, read, ctx, report, true);
}

const struct rq_glb_marks *rq_glb_room_marks(const struct rq_glb *glb)
{
	return glb && glb->room ? &glb->marks : NULL;
}

/* A marker for the room's checks: its name, its cell, what it is (the arrival of an exit when
 * arrival). */
struct checked {
	const struct rq_glb_mark *m;
	int x, z;
	bool arrival;
	int side;
};

/* A marker as the messages name it: the file's empty, or the call's field. */
static const char *mark_label(const struct rq_glb_mark *m, char *buf, size_t len)
{
	snprintf(buf, len, m->empty ? "the empty \"%s\"" : "%s", m->name);
	return buf;
}

/* The walk triangles the start of m reaches over the walk mesh's links: a new array of a flag a
 * triangle, all false when the start is on no triangle; the start's triangle in *start_t, or -1. */
static bool *room_reach(const struct rq_glb *glb, const struct rq_glb_marks *m, int *start_t)
{
	const int N = RQ_GLB_ROOM_CELLS;
	int nt = glb->walk->nr_triangles;
	bool *reached = xcalloc(nt ? nt : 1, sizeof *reached);
	*start_t = -1;
	if (m->has_start && m->start.x >= 0 && m->start.x < N && m->start.z >= 0 && m->start.z < N)
		*start_t = glb->cell_tri[m->start.x + m->start.z * N];
	if (*start_t >= 0) {
		int *queue = xmalloc(nt * sizeof *queue);
		int qh = 0, qt = 0;
		reached[*start_t] = true;
		queue[qt++] = *start_t;
		while (qh < qt) {
			int nb[3];
			collider_neighbors(glb->walk, queue[qh++], nb);
			for (int k = 0; k < 3; k++) {
				if (nb[k] >= 0 && !reached[nb[k]]) {
					reached[nb[k]] = true;
					queue[qt++] = nb[k];
				}
			}
		}
		free(queue);
	}
	return reached;
}

bool rq_glb_room_cells(const struct rq_glb *glb, const struct rq_glb_marks *m, uint8_t *cells, float *height)
{
	const int N = RQ_GLB_ROOM_CELLS;
	if (!glb || !glb->room || !glb->walk || !glb->cell_tri)
		return false;
	if (!m)
		m = &glb->marks;
	int start_t;
	bool *reached = room_reach(glb, m, &start_t);
	for (int i = 0; i < N * N; i++) {
		int t = glb->cell_tri[i];
		cells[i] = t < 0 ? RQ_GLB_CELL_OFF : reached[t] ? RQ_GLB_CELL_REACHED : RQ_GLB_CELL_FLOOR;
		if (!height)
			continue;
		height[i] = 0;
		if (t < 0)
			continue;
		/* the triangle's plane at the cell's centre, as the walk test's height is */
		float k[3][3];
		collider_corners(glb->walk, t, k);
		float px = 4.f * (i % N) + 2.f, pz = -(4.f * (i / N) + 2.f);
		float d = (k[1][2] - k[2][2]) * (k[0][0] - k[2][0]) + (k[2][0] - k[1][0]) * (k[0][2] - k[2][2]);
		if (fabsf(d) < 1e-12f) {
			height[i] = (k[0][1] + k[1][1] + k[2][1]) / 3;
			continue;
		}
		float a = ((k[1][2] - k[2][2]) * (px - k[2][0]) + (k[2][0] - k[1][0]) * (pz - k[2][2])) / d;
		float b = ((k[2][2] - k[0][2]) * (px - k[2][0]) + (k[0][0] - k[2][0]) * (pz - k[2][2])) / d;
		height[i] = a * k[0][1] + b * k[1][1] + (1 - a - b) * k[2][1];
	}
	free(reached);
	return true;
}

int rq_glb_room_check(const struct rq_glb *glb, const struct rq_glb_marks *m, struct rq_glb_report *report,
                      int *floor_out, int *reached_out)
{
	struct build b;
	memset(&b, 0, sizeof b);
	if (report)
		memset(report, 0, sizeof *report);
	b.report = report;
	b.glb = (struct rq_glb *)glb;
	const int N = RQ_GLB_ROOM_CELLS;
	int floor = 0, reached_floor = 0;
	if (!glb || !glb->room || !glb->walk || !glb->cell_tri) {
		problem(&b, true, RQ_GLB_NO_WALK, "the room has no walk mesh, the floor the party walks on");
		goto done;
	}
	for (int i = 0; i < N * N; i++)
		floor += glb->cell_tri[i] >= 0;
	if (!m->has_start)
		problem(&b, true, "rooms with no start", "the room has no start: an empty named start (start.N, start.E, "
		        "start.S or start.W for the way the party faces), or the call's start");
	if (m->nspots > RQ_GLB_ROOM_SPOTS)
		problem(&b, true, "rooms with too many spots", "the room has %d spots: the game takes %d", m->nspots,
		        RQ_GLB_ROOM_SPOTS);
	if (m->nwide > RQ_GLB_ROOM_WIDE)
		problem(&b, true, "rooms with too many wide spots", "the room has %d wide spots: the game takes %d", m->nwide,
		        RQ_GLB_ROOM_WIDE);
	/* the markers in the game's order (start, exits, wide spots, spots), then each exit's arrival */
	int nm = 0, cap = 1 + 4 + m->nwide + m->nspots + 4;
	struct checked *list = xmalloc(cap * sizeof *list);
	if (m->has_start)
		list[nm++] = (struct checked){ &m->start, m->start.x, m->start.z, false, -1 };
	for (int s = 0; s < 4; s++)
		if (m->has_exit[s])
			list[nm++] = (struct checked){ &m->exits[s], m->exits[s].x, m->exits[s].z, false, s };
	for (int i = 0; i < m->nwide; i++)
		list[nm++] = (struct checked){ &m->wide[i], m->wide[i].x, m->wide[i].z, false, -1 };
	for (int i = 0; i < m->nspots; i++)
		list[nm++] = (struct checked){ &m->spots[i], m->spots[i].x, m->spots[i].z, false, -1 };
	int nmarks = nm;
	static const int dx[4] = { 0, 0, -1, 1 }, dz[4] = { -1, 1, 0, 0 };   /* N, S, E, W: toward the room */
	for (int s = 0; s < 4; s++)
		if (m->has_exit[s])
			list[nm++] = (struct checked){ &m->exits[s], m->exits[s].x + dx[s], m->exits[s].z + dz[s], true, s };
	/* one marker a cell */
	for (int i = 0; i < nmarks; i++) {
		for (int j = 0; j < i; j++) {
			if (list[i].x == list[j].x && list[i].z == list[j].z) {
				char la[96], lb[96];
				problem(&b, true, "markers on one cell", "%s and %s are both on cell %d,%d: one marker a cell (the "
				        "party, a warp and an object never share one)", mark_label(list[j].m, la, sizeof la),
				        mark_label(list[i].m, lb, sizeof lb), list[i].x, list[i].z);
				break;
			}
		}
	}
	/* on the walk mesh, and reached from the start over its triangles */
	int start_t;
	bool *reached = room_reach(glb, m, &start_t);
	for (int i = 0; i < nm; i++) {
		const struct checked *c = &list[i];
		bool in = c->x >= 0 && c->x < N && c->z >= 0 && c->z < N;
		int t = in ? glb->cell_tri[c->x + c->z * N] : -1;
		char what[200], lb[96];
		if (c->arrival)
			snprintf(what, sizeof what, "%s (cell %d,%d): the party arrives by it on cell %d,%d, which",
			         mark_label(c->m, lb, sizeof lb), c->m->x, c->m->z, c->x, c->z);
		else
			snprintf(what, sizeof what, "%s (cell %d,%d)", mark_label(c->m, lb, sizeof lb), c->x, c->z);
		if (!in) {
			problem(&b, true, c->arrival ? "exits whose arrival is off the room" : "markers off the room", "%s is "
			        "outside the room's 50 by 50 cells", what);
		} else if (t < 0) {
			problem(&b, true, c->arrival ? "exits whose arrival is off the walk mesh" : "markers off the walk mesh",
			        "%s is off the walk mesh: the centre of %s cell, X %d, Y %d, is over no walk triangle", what,
			        c->arrival ? "that" : "its", 4 * c->x + 2, 4 * c->z + 2);
		} else if (start_t >= 0 && !reached[t]) {
			problem(&b, true, c->arrival ? "exits whose arrival the start does not reach" : "markers the start does "
			        "not reach", "%s cannot be reached from the start over the walk mesh", what);
		}
	}
	free(list);
	int unreached = 0, first = -1;
	for (int i = 0; i < N * N; i++) {
		int t = glb->cell_tri[i];
		if (t < 0)
			continue;
		if (start_t < 0 || reached[t]) {
			reached_floor++;
		} else if (!unreached++) {
			first = i;
		}
	}
	free(reached);
	if (!m->has_exit[0] && !m->has_exit[1] && !m->has_exit[2] && !m->has_exit[3])
		problem(&b, false, "rooms with no exit", "the room has no exit (an empty exit.N, exit.S, exit.E or exit.W, or "
		        "the call's exits): the party leaves it only by an object of its quest");
	if (start_t >= 0 && unreached)
		problem(&b, false, "floor the start does not reach", "%d of the room's %d floor cells cannot be reached from "
		        "the start (the first, cell %d,%d at X %d, Y %d): the party never stands there", unreached, floor,
		        first % N, first / N, 4 * (first % N) + 2, 4 * (first / N) + 2);
	if (start_t < 0)
		reached_floor = 0;
done:
	report_rest(&b);
	free(b.kinds);
	if (floor_out)
		*floor_out = floor;
	if (reached_out)
		*reached_out = reached_floor;
	return b.nerrors;
}

void rq_glb_free(struct rq_glb *glb)
{
	if (!glb)
		return;
	free(glb->marks.spots);
	free(glb->marks.wide);
	if (glb->walk)
		collider_free(glb->walk);
	free(glb->cell_tri);
	if (glb->pol)
		pol_free(glb->pol);
	if (glb->amt)
		amt_free(glb->amt);
	for (int i = 0; i < glb->nanims; i++) {
		free(glb->anims[i].name);
		mot_free(glb->anims[i].mot);
	}
	free(glb->anims);
	for (int i = 0; i < glb->nimages; i++) {
		free(glb->images[i].owned);
		if (glb->images[i].make_done)
			glb->images[i].make_done(glb->images[i].make_arg);
	}
	free(glb->images);
	free(glb->pics);
	if (glb->data)
		cgltf_free(glb->data);
	free(glb->bytes);
	free(glb->name);
	free(glb);
}

/* ---- a fight background's check ---- */

const float rq_glb_fight_places[RQ_GLB_FIGHT_PLACES][2] = {
	{ -1.f, 0.f }, { -0.65f, -1.f }, { 0.f, 0.f }, { 0.65f, -1.f }, { 1.f, 0.f }
};

/* How far before the fight's camera a point lies, along its view. */
static float fight_depth(const float *p)
{
	float a = RQ_GLB_FIGHT_PITCH * 0.017453293f;
	return (p[1] - RQ_GLB_FIGHT_CAMERA_Y) * -sinf(a) + (p[2] - RQ_GLB_FIGHT_CAMERA_Z) * -cosf(a);
}

/* The height of the triangle a b c at x, z, when the point lies over it (seen from above). */
static bool height_over(const float *a, const float *b, const float *c, float x, float z, float *y)
{
	float d = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]);
	if (fabsf(d) < 1e-9f)
		return false;
	float u = ((b[2] - c[2]) * (x - c[0]) + (c[0] - b[0]) * (z - c[2])) / d;
	float v = ((c[2] - a[2]) * (x - c[0]) + (a[0] - c[0]) * (z - c[2])) / d;
	float w = 1.f - u - v;
	if (u < -1e-5f || v < -1e-5f || w < -1e-5f)
		return false;
	*y = u * a[1] + v * b[1] + w * c[1];
	return true;
}

int rq_glb_background_check(const struct rq_glb *glb, struct rq_glb_report *report,
                            bool floor_out[RQ_GLB_FIGHT_PLACES])
{
	/* a kind for each place, so each is named (a kind gives MAX_PER_KIND lines) */
	static const char *const no_floor[RQ_GLB_FIGHT_PLACES] = {
		"backgrounds with no floor under place 1", "backgrounds with no floor under place 2",
		"backgrounds with no floor under place 3", "backgrounds with no floor under place 4",
		"backgrounds with no floor under place 5",
	};
	struct build b;
	memset(&b, 0, sizeof b);
	if (report)
		memset(report, 0, sizeof *report);
	b.report = report;
	b.glb = (struct rq_glb *)glb;
	bool floor[RQ_GLB_FIGHT_PLACES] = { false };
	bool seen = false;
	int far = 0;
	const struct pol *pol = glb ? glb->pol : NULL;

	if (!pol) {
		problem(&b, true, "backgrounds with nothing to draw", "the file has nothing to draw");
		goto done;
	}
	for (uint32_t m = 0; m < pol->nr_meshes; m++) {
		const struct pol_mesh *pm = pol->meshes[m];
		if (!pm)
			continue;
		for (uint32_t t = 0; t < pm->nr_triangles; t++) {
			const float *p[3];
			int past = 0;
			for (int k = 0; k < 3; k++) {
				uint32_t vi = pm->triangles[t].vert_index[k];
				p[k] = vi < pm->nr_vertices ? pm->vertices[vi].pos : NULL;
			}
			if (!p[0] || !p[1] || !p[2])
				continue;
			for (int k = 0; k < 3; k++) {
				float d = fight_depth(p[k]);
				if (d > 0.5f)
					seen = true;
				if (d > RQ_GLB_FIGHT_FAR)
					past++;
			}
			if (past == 3)
				far++;
			for (int i = 0; i < RQ_GLB_FIGHT_PLACES; i++) {
				float y;
				if (!floor[i] && height_over(p[0], p[1], p[2], rq_glb_fight_places[i][0], rq_glb_fight_places[i][1], &y)
				    && fabsf(y) <= 0.5f)
					floor[i] = true;
			}
		}
	}
	if (!seen) {
		problem(&b, true, "backgrounds behind the camera", "every point of the file lies behind the fight's camera, so "
		        "a fight shows none of it: the camera stands 3.4 m south of the middle place (Blender's -Y), 0.7 m "
		        "up, and looks north (Blender's +Y)");
		goto done;
	}
	for (int i = 0; i < RQ_GLB_FIGHT_PLACES; i++) {
		if (!floor[i])
			problem(&b, false, no_floor[i], "no floor within 0.5 m of 0 m under the monsters' place %d (%.2f m east, "
			        "%.0f m north of the middle place; in Blender X %.2f, Y %.0f): a monster there stands on air", i + 1,
			        rq_glb_fight_places[i][0], 0.f - rq_glb_fight_places[i][1], rq_glb_fight_places[i][0],
			        0.f - rq_glb_fight_places[i][1]);
	}
	if (far)
		problem(&b, false, "backgrounds past the view's end", "%d triangles lie wholly past 50 m from the fight's "
		        "camera, where its view ends: they are never drawn", far);
	if (glb->info.bones > 0 || glb->info.animations > 0)
		problem(&b, false, "backgrounds that move", "a fight background is drawn still: its %d bones and %d "
		        "animations are not played, its meshes drawn as they stand at rest", glb->info.bones,
		        glb->info.animations);
done:
	report_rest(&b);
	free(b.kinds);
	if (floor_out)
		memcpy(floor_out, floor, sizeof floor);
	return b.nerrors;
}

/* ---- copies for model.c ---- */

static void *dup_array(const void *src, size_t n, size_t each)
{
	if (!src)
		return NULL;
	void *p = xmalloc(n ? n * each : 1);
	if (n)
		memcpy(p, src, n * each);
	return p;
}

struct pol *rq_glb_pol(const struct rq_glb *glb)
{
	const struct pol *s = glb->pol;
	if (!s)
		return NULL;
	struct pol *p = xcalloc(1, sizeof *p);
	p->version = s->version;
	p->nr_materials = s->nr_materials;
	p->materials = xcalloc(s->nr_materials ? s->nr_materials : 1, sizeof *p->materials);
	for (uint32_t i = 0; i < s->nr_materials; i++) {
		const struct pol_material *a = &s->materials[i].m;
		struct pol_material *m = &p->materials[i].m;
		m->name = xstrdup(a->name);
		m->flags = a->flags;
		for (int k = 0; k < MAX_TEXTURE_TYPE; k++)
			m->textures[k] = a->textures[k] ? xstrdup(a->textures[k]) : NULL;
		m->uv_tiling[0] = a->uv_tiling[0];
		m->uv_tiling[1] = a->uv_tiling[1];
	}
	p->nr_meshes = s->nr_meshes;
	p->meshes = xcalloc(s->nr_meshes ? s->nr_meshes : 1, sizeof *p->meshes);
	for (uint32_t i = 0; i < s->nr_meshes; i++) {
		const struct pol_mesh *a = s->meshes[i];
		struct pol_mesh *m = xmalloc(sizeof *m);
		*m = *a;
		m->name = xstrdup(a->name);
		m->vertices = dup_array(a->vertices, a->nr_vertices, sizeof *a->vertices);
		for (uint32_t v = 0; v < a->nr_vertices; v++)
			m->vertices[v].weights = dup_array(a->vertices[v].weights, a->vertices[v].nr_weights, sizeof *a->vertices[v].weights);
		m->uvs = dup_array(a->uvs, a->nr_uvs, sizeof *a->uvs);
		m->light_uvs = dup_array(a->light_uvs, a->nr_light_uvs, sizeof *a->light_uvs);
		m->colors = dup_array(a->colors, a->nr_colors, sizeof *a->colors);
		m->alphas = dup_array(a->alphas, a->nr_alphas, sizeof *a->alphas);
		m->blend_uvs = dup_array(a->blend_uvs, a->nr_blend_uvs, sizeof *a->blend_uvs);
		m->blend_weights = dup_array(a->blend_weights, a->nr_blend_weights, sizeof *a->blend_weights);
		m->triangles = dup_array(a->triangles, a->nr_triangles, sizeof *a->triangles);
		p->meshes[i] = m;
	}
	p->nr_bones = s->nr_bones;
	p->bones = dup_array(s->bones, s->nr_bones, sizeof *s->bones);
	if (!p->bones)
		p->bones = xcalloc(1, sizeof *p->bones);
	for (uint32_t i = 0; i < s->nr_bones; i++)
		p->bones[i].name = xstrdup(s->bones[i].name);
	return p;
}

struct amt *rq_glb_amt(const struct rq_glb *glb)
{
	const struct amt *s = glb->amt;
	if (!s)
		return NULL;
	struct amt *a = xcalloc(1, sizeof(struct amt) + s->nr_materials * sizeof(struct amt_material *));
	a->version = s->version;
	a->nr_materials = s->nr_materials;
	for (int i = 0; i < s->nr_materials; i++) {
		struct amt_material *m = xcalloc(1, sizeof(struct amt_material) + 7 * sizeof(float));
		m->name = xstrdup(s->materials[i]->name);
		memcpy(m->fields, s->materials[i]->fields, 7 * sizeof(float));
		a->materials[i] = m;
	}
	return a;
}

int rq_glb_animations(const struct rq_glb *glb)
{
	return glb->nanims;
}

const char *rq_glb_animation_name(const struct rq_glb *glb, int i)
{
	return i >= 0 && i < glb->nanims ? glb->anims[i].name : NULL;
}

int rq_glb_animation_frames(const struct rq_glb *glb, int i)
{
	return i >= 0 && i < glb->nanims ? glb->anims[i].frames : 0;
}

const char *rq_glb_animation_mot_name(const struct rq_glb *glb, int i)
{
	return i >= 0 && i < glb->nanims ? glb->anims[i].mot->name : NULL;
}

int rq_glb_animation_find(const struct rq_glb *glb, const char *name)
{
	for (int i = 0; name && i < glb->nanims; i++) {
		if (!strcmp(glb->anims[i].name, name))
			return i;
	}
	return -1;
}

/* a and b the same but for ASCII's case (a name outside ASCII as it is) */
static bool same_ascii_nocase(const char *a, const char *b)
{
	for (;; a++, b++) {
		int ca = (unsigned char)*a, cb = (unsigned char)*b;
		if (ca >= 'A' && ca <= 'Z')
			ca += 'a' - 'A';
		if (cb >= 'A' && cb <= 'Z')
			cb += 'a' - 'A';
		if (ca != cb)
			return false;
		if (!ca)
			return true;
	}
}

/* name ends in "_" and moment ("gokiburi_taiki" for "taiki"), but for ASCII's case */
static bool ends_in_moment(const char *name, const char *moment)
{
	size_t n = strlen(name), m = strlen(moment);
	return n > m + 1 && name[n - m - 1] == '_' && same_ascii_nocase(name + n - m, moment);
}

int rq_glb_animation_for(const struct rq_glb *glb, const char *moment, int *others)
{
	int found = -1, more = 0;
	if (moment && moment[0]) {
		for (int i = 0; i < glb->nanims && found < 0; i++)
			if (same_ascii_nocase(glb->anims[i].name, moment))
				found = i;
		for (int i = 0; i < glb->nanims; i++) {
			if (i == found || !ends_in_moment(glb->anims[i].name, moment))
				continue;
			if (found < 0)
				found = i;
			else
				more++;
		}
	}
	if (others)
		*others = more;
	return found;
}

struct mot *rq_glb_mot(const struct rq_glb *glb, int i)
{
	if (i < 0 || i >= glb->nanims)
		return NULL;
	const struct mot *s = glb->anims[i].mot;
	struct mot *m = xcalloc(1, sizeof(struct mot) + s->nr_bones * sizeof(struct mot_bone *));
	m->name = xstrdup(s->name);
	m->nr_frames = s->nr_frames;
	m->nr_bones = s->nr_bones;
	for (uint32_t k = 0; k < s->nr_bones; k++) {
		size_t sz = sizeof(struct mot_bone) + sizeof(struct mot_frame) * s->nr_frames;
		struct mot_bone *mb = xmalloc(sz);
		memcpy(mb, s->motions[k], sz);
		mb->name = xstrdup(s->motions[k]->name);
		m->motions[k] = mb;
	}
	if (s->nr_texture_indices) {
		m->nr_texture_indices = s->nr_texture_indices;
		m->texture_indices = dup_array(s->texture_indices, s->nr_texture_indices, sizeof *s->texture_indices);
	}
	if (s->rq_sizes)
		m->rq_sizes = dup_array(s->rq_sizes, (size_t)s->nr_bones * s->nr_frames, sizeof *s->rq_sizes);
	return m;
}

int rq_glb_join(struct rq_glb *glb, const char *name, int first, int then)
{
	const struct mot *a = first >= 0 && first < glb->nanims ? glb->anims[first].mot : NULL;
	const struct mot *b = then >= 0 && then < glb->nanims ? glb->anims[then].mot : NULL;
	if ((!a && !b) || !name || !*name || (a && b && a->nr_bones != b->nr_bones))
		return -1;
	for (int i = 0; i < glb->nanims; i++) {
		if (!strcmp(glb->anims[i].name, name) || !strcmp(glb->anims[i].mot->name, name))
			return -1;
	}
	const struct mot *s = a ? a : b;
	uint32_t na = a ? a->nr_frames : 0, nb = b ? b->nr_frames : 0;
	struct mot *m = xcalloc(1, sizeof(struct mot) + s->nr_bones * sizeof(struct mot_bone *));
	m->name = xstrdup(name);
	m->nr_frames = na + nb;
	m->nr_bones = s->nr_bones;
	for (uint32_t k = 0; k < s->nr_bones; k++) {
		struct mot_bone *mb = xmalloc(sizeof(struct mot_bone) + sizeof(struct mot_frame) * (na + nb));
		mb->name = xstrdup(s->motions[k]->name);
		mb->id = s->motions[k]->id;
		mb->parent = s->motions[k]->parent;
		if (na)
			memcpy(mb->frames, a->motions[k]->frames, na * sizeof(struct mot_frame));
		if (nb)
			memcpy(mb->frames + na, b->motions[k]->frames, nb * sizeof(struct mot_frame));
		m->motions[k] = mb;
	}
	/* the texture frames of each part, 0 for a part without them (update_motion's own default) */
	if ((a && a->nr_texture_indices) || (b && b->nr_texture_indices)) {
		m->nr_texture_indices = na + nb;
		m->texture_indices = xcalloc(na + nb, sizeof *m->texture_indices);
		if (a && a->nr_texture_indices)
			memcpy(m->texture_indices, a->texture_indices,
			       (a->nr_texture_indices < na ? a->nr_texture_indices : na) * sizeof *m->texture_indices);
		if (b && b->nr_texture_indices)
			memcpy(m->texture_indices + na, b->texture_indices,
			       (b->nr_texture_indices < nb ? b->nr_texture_indices : nb) * sizeof *m->texture_indices);
	}
	/* the bones' sizes of each part, 1 for a part that keeps them */
	if ((a && a->rq_sizes) || (b && b->rq_sizes)) {
		uint32_t n = na + nb;
		m->rq_sizes = xmalloc((size_t)s->nr_bones * n * sizeof *m->rq_sizes);
		for (uint32_t k = 0; k < s->nr_bones; k++) {
			for (uint32_t f = 0; f < n; f++) {
				const struct mot *part = f < na ? a : b;
				uint32_t pf = f < na ? f : f - na;
				m->rq_sizes[k * n + f] = part->rq_sizes ? part->rq_sizes[k * part->nr_frames + pf] : 1.0f;
			}
		}
	}
	glb->anims = xrealloc(glb->anims, (glb->nanims + 1) * sizeof *glb->anims);
	glb->anims[glb->nanims].name = xstrdup(name);
	glb->anims[glb->nanims].frames = (int)(na + nb);
	glb->anims[glb->nanims].mot = m;
	return glb->nanims++;
}

/* ---- pictures, decoded when model.c loads them ---- */

static struct cg *solid_picture(const float c[4])
{
	struct cg *cg = xcalloc(1, sizeof *cg);
	cg->metrics.w = cg->metrics.h = 4;
	cg->metrics.bpp = 24;
	cg->metrics.has_pixel = true;
	cg->metrics.pixel_pitch = 3;
	cg->metrics.alpha_pitch = 1;
	uint8_t *px = xmalloc(4 * 4 * 4);
	for (int i = 0; i < 16; i++) {
		for (int k = 0; k < 4; k++)
			px[i * 4 + k] = (uint8_t)lroundf(fminf(fmaxf(c[k], 0), 1) * 255);
	}
	cg->pixels = px;
	return cg;
}

/* An alpha of 0 to 255 as the alpha map's red for a cut at byte k (the alpha kept from k up): below k
 * to 0..25, from k up to 26..255, so the shader's cut at 0.1 (25.5 of 255) falls between k - 1 and
 * k. A cut at 0.1 itself (k 26, as the export writes a game model's alpha map) keeps the alpha as it
 * is. */
static uint8_t map_red(int a, int k)
{
	if (k <= 0)
		return 255;
	if (a < k)
		return k > 1 ? (uint8_t)((a * 25 + (k - 1) / 2) / (k - 1)) : 0;
	if (k >= 255)
		return 26;
	return (uint8_t)(26 + ((a - k) * 229 + (255 - k) / 2) / (255 - k));
}

struct cg *rq_glb_picture(const struct rq_glb *glb, const char *name)
{
	const struct glb_picture *p = NULL;
	for (int i = 0; name && i < glb->npics; i++) {
		if (!strcmp(glb->pics[i].name, name))
			p = &glb->pics[i];
	}
	if (!p)
		return NULL;
	struct cg *cg = NULL;
	bool decoded = false;
	if (p->image >= 0 && p->image < glb->nimages && glb->images[p->image].ok) {
		const struct glb_image *im = &glb->images[p->image];
		char why[200] = "";
		if (im->make)
			cg = im->make(im->make_arg);
		else if (im->jpeg)
			cg = cg_load_buffer((uint8_t *)im->data, im->size);
		else
			cg = rq_pixels_png(im->data, im->size, RQ_PIXELS_TEXTURE_SIDE, why, sizeof why);
		if (cg && (!cg->pixels || cg->metrics.w <= 0 || cg->metrics.h <= 0)) {
			cg_free(cg);
			cg = NULL;
		}
		if (!cg)
			WARNING("%s: picture %s does not decode%s%s: drawn in its material's colour", glb->name, p->name,
			        why[0] ? ": " : "", why);
		decoded = cg != NULL;
	}
	float white[4] = { 1, 1, 1, 1 };
	if (!cg)
		cg = solid_picture(p->role == ROLE_COLOR || p->role == ROLE_ALPHA ? p->factor : white);
	size_t n = (size_t)cg->metrics.w * cg->metrics.h;
	uint8_t *px = cg->pixels;
	bool alpha = false;
	if (p->role == ROLE_COLOR) {
		bool tint = decoded && (p->factor[0] != 1 || p->factor[1] != 1 || p->factor[2] != 1 || p->factor[3] != 1);
		/* opaque, or cut by the alpha map made from it: solid */
		bool solid = p->alpha_mode == cgltf_alpha_mode_opaque || cut_by_map(p->alpha_mode, p->cutoff);
		for (size_t i = 0; i < n; i++) {
			uint8_t *q = &px[i * 4];
			if (tint) {
				for (int k = 0; k < 4; k++)
					q[k] = (uint8_t)lroundf(q[k] * p->factor[k]);
			}
			if (solid)
				q[3] = 255;
		}
		alpha = p->alpha_mode != cgltf_alpha_mode_opaque;
	} else if (p->role == ROLE_ALPHA) {
		/* the colour's alpha (times the colour factor's) as the red the shader cuts at 0.1 */
		float fa = decoded ? p->factor[3] : 1;
		int k = (int)ceil((double)p->cutoff * 255.0 - 1e-3);
		for (size_t i = 0; i < n; i++) {
			uint8_t *q = &px[i * 4];
			int a = fa != 1 ? (int)lroundf(q[3] * fa) : q[3];
			q[0] = q[1] = q[2] = map_red(a, k);
			q[3] = 255;
		}
	} else if (p->role == ROLE_NORMAL) {
		for (size_t i = 0; i < n; i++) {
			px[i * 4 + 1] = 255 - px[i * 4 + 1];
			px[i * 4 + 3] = 255;
		}
	}
	cg->metrics.has_alpha = alpha;
	return cg;
}

int rq_glb_picture_alpha(const struct rq_glb *glb, const char *name)
{
	const struct glb_picture *p = NULL;
	for (int i = 0; name && i < glb->npics; i++) {
		if (!strcmp(glb->pics[i].name, name))
			p = &glb->pics[i];
	}
	if (!p)
		return -1;
	return p->role == ROLE_COLOR && p->alpha_mode != cgltf_alpha_mode_opaque;
}

int rq_glb_check_pictures(const struct rq_glb *glb, struct rq_glb_report *report)
{
	struct build b;
	memset(&b, 0, sizeof b);
	b.report = report;
	b.d = glb->data;
	int bad = 0;
	for (int i = 0; i < glb->nimages; i++) {
		const struct glb_image *im = &glb->images[i];
		bool used = false;
		for (int k = 0; k < glb->npics && !used; k++)
			used = glb->pics[k].image == i;
		if (!used || !im->ok)
			continue;
		char why[200] = "";
		struct cg *cg = im->make ? im->make(im->make_arg)
		              : im->jpeg ? cg_load_buffer((uint8_t *)im->data, im->size)
		                         : rq_pixels_png(im->data, im->size, RQ_PIXELS_TEXTURE_SIDE, why, sizeof why);
		bool ok = cg && cg->pixels && cg->metrics.w > 0 && cg->metrics.h > 0;
		if (cg)
			cg_free(cg);
		if (ok)
			continue;
		bad++;
		char lb[300];
		image_label(&b, i, lb, sizeof lb);
		problem(&b, false, "pictures that do not decode", "picture %s does not decode%s%s%s: the game draws its "
		        "material's colour in its place", lb, why[0] ? " (" : "", why, why[0] ? ")" : "");
	}
	report_rest(&b);
	free(b.kinds);
	return bad;
}

struct cg *rq_glb_image(const struct rq_glb *glb, const char *image)
{
	for (int i = 0; glb && image && i < glb->nimages && (cgltf_size)i < glb->data->images_count; i++) {
		const char *in = glb->data->images[i].name;
		if (!in || strcmp(in, image))
			continue;
		const struct glb_image *im = &glb->images[i];
		if (!im->ok)
			return NULL;
		char why[200] = "";
		struct cg *cg = im->make ? im->make(im->make_arg)
		              : im->jpeg ? cg_load_buffer((uint8_t *)im->data, im->size)
		                         : rq_pixels_png(im->data, im->size, RQ_PIXELS_TEXTURE_SIDE, why, sizeof why);
		if (cg && (!cg->pixels || cg->metrics.w <= 0 || cg->metrics.h <= 0)) {
			cg_free(cg);
			cg = NULL;
		}
		return cg;
	}
	return NULL;
}

bool rq_glb_image_maker(struct rq_glb *glb, const char *image, rq_glb_make_fn make, void *arg, void (*done)(void *arg))
{
	for (int i = 0; glb && image && i < glb->nimages && (cgltf_size)i < glb->data->images_count; i++) {
		const char *in = glb->data->images[i].name;
		if (!in || strcmp(in, image))
			continue;
		struct glb_image *im = &glb->images[i];
		if (im->make_done)
			im->make_done(im->make_arg);
		im->make = make;
		im->make_arg = arg;
		im->make_done = done;
		return true;
	}
	return false;
}

void rq_glb_info(const struct rq_glb *glb, struct rq_glb_info *out)
{
	*out = glb->info;
}
