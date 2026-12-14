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

/* Language packs (loader 2.90.0): rq.lang.
 *
 * A pack is a folder of JSON files in a mod, declared at the top level of its init.lua by
 * rq.lang.pack. Each file holds one of the game's scenes' lines ("scene", the function's name, and
 * "lines") or the code's shown texts ("texts"), each by its key: the FNV-1a 64-bit hash of the
 * English text in the game's bytes, written as 16 hexadecimal digits, so a pack holds no English.
 *
 * After the mods load, the language WindowSetting.json names is read (every pack of that code, a
 * later pack's text over an earlier one's) and applied through the texts walk (modloader_texts.c):
 * each line the language has becomes its text, and each place of the code the walk sees shown and
 * never a name is pointed at a string of its text. A line or place a mod changed with
 * rq.game.replace_text keeps the mod's. A line or text whose format codes (%d, %s) differ from the
 * English is refused. Nothing is read or walked when the language is English.
 *
 * The strings the game holds (the characters, items, quests and skills a save keeps, the name
 * plates) are changed by the dictionaries where the walk sees their variables shown and never a
 * name (rq_texts_remap): at each load, before each save (put back into English, so a save keeps
 * the game's own text) and after it, and at a switch. lang.lua then has the game build its items'
 * and characters' texts again as it does at each load.
 *
 * The mods' own texts (2.91.0): a pack's file with "mod" holds that mod's texts by name ("texts")
 * and its scene files' texts by key ("scenes", each file by its path in the mod), and a mod's own
 * lang/<code>.json the same, which wins; a file for a mod not loaded is left out. They go into the
 * dictionary's table of the mods' texts (struct mtable), kept in UTF-8. Each mod's lang/en.json is
 * read when it first asks (en_of), RQ MOD's own ("rqmod") from the exe (dist/xsystem4/lang/en.json,
 * built in by meson). lang.lua's rq.lang.text and scene_file.lua's lines ask them through priv.
 *
 * Costs: nothing for English. With a language, its files read and the walk at the start, the
 * dictionary kept (each text in the game's bytes), the held strings looked up at each load and
 * save. */

#ifdef RQ_MODLOADER

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <ctype.h>
#include <stdarg.h>

#include <SDL.h>

#include "lua.h"
#include "lauxlib.h"

#include "system4.h"
#include "system4/ain.h"
#include "system4/string.h"

#include "cJSON.h"
#include "modloader.h"
#include "modloader_priv.h"
#include "vm.h"

#ifdef _WIN32
#include <windows.h>
#endif

#define LANG_FILE_MAX (16 * 1024 * 1024)
#define LANG_PACKS_MAX 64
#define LANG_CODE_MAX 36
#define LANG_LOG_MAX 20

/* ---- the key ---- */

static uint64_t fnv(const char *text, size_t n)
{
	uint64_t h = 0xcbf29ce484222325ull;
	for (size_t i = 0; i < n; i++) {
		h ^= (unsigned char)text[i];
		h *= 0x100000001b3ull;
	}
	return h;
}

static uint64_t fnv_str(const struct string *s)
{
	return fnv(s->text, (size_t)s->size);
}

static bool parse_key(const char *k, uint64_t *out)
{
	uint64_t v = 0;
	int n = 0;
	for (; k[n]; n++) {
		int c = (unsigned char)k[n], d;
		if (c >= '0' && c <= '9')
			d = c - '0';
		else if (c >= 'a' && c <= 'f')
			d = c - 'a' + 10;
		else if (c >= 'A' && c <= 'F')
			d = c - 'A' + 10;
		else
			return false;
		v = (v << 4) | (uint64_t)d;
	}
	if (n != 16)
		return false;
	*out = v;
	return true;
}

/* ---- the packs ---- */

struct pack {
	char code[LANG_CODE_MAX];
	char name[192];
	char credits[640];
	char mod[96];
	char folder[RQ_PATH_MAX];
};

static struct pack g_packs[LANG_PACKS_MAX];
static int g_npacks;
static bool g_open = true; /* packs are taken while the mods load */

/* ---- mods' texts (2.91.0) ----
 *
 * A mod's texts by its own keys (rq.lang.text) and its scene files' lines by the game's keys, in
 * the mod's own text (UTF-8): from a pack's file that names the mod ("mod") and from the mod's own
 * lang/<code>.json, which wins; the English from its lang/en.json, read when the mod first asks. RQ
 * MOD's own texts are the mod "rqmod", their English the file built into the exe. A scene file's
 * line is kept under "\1<file>\1<key>" and the file itself under "\1<file>", so a scene file with
 * no lines in the language costs one look. */

#define MOD_KEY_MAX 128

struct mtext {
	uint64_t h;
	char *mod, *key, *text;
};

struct mtable {
	struct mtext *e;
	uint32_t cap, n;
};

static uint64_t mt_hash(const char *mod, const char *key)
{
	uint64_t h = fnv(mod, strlen(mod));
	h ^= 0xff;
	h *= 0x100000001b3ull;
	for (const char *p = key; *p; p++) {
		h ^= (unsigned char)*p;
		h *= 0x100000001b3ull;
	}
	return h;
}

static struct mtext *mt_find(struct mtable *t, const char *mod, const char *key)
{
	if (!t || !t->cap)
		return NULL;
	uint64_t h = mt_hash(mod, key);
	for (uint32_t i = (uint32_t)(h ^ (h >> 31)) & (t->cap - 1);; i = (i + 1) & (t->cap - 1)) {
		struct mtext *e = &t->e[i];
		if (!e->mod)
			return NULL;
		if (e->h == h && !strcmp(e->mod, mod) && !strcmp(e->key, key))
			return e;
	}
}

/* true when it took the place of a text with the same key */
static bool mt_put(struct mtable *t, const char *mod, const char *key, const char *text)
{
	if ((t->n + 1) * 2 > t->cap) {
		uint32_t cap = t->cap ? t->cap * 2 : 64;
		struct mtext *old = t->e;
		uint32_t ocap = t->cap;
		t->e = xcalloc(cap, sizeof *t->e);
		t->cap = cap;
		for (uint32_t i = 0; i < ocap; i++) {
			if (!old[i].mod)
				continue;
			uint32_t j = (uint32_t)(old[i].h ^ (old[i].h >> 31)) & (cap - 1);
			while (t->e[j].mod)
				j = (j + 1) & (cap - 1);
			t->e[j] = old[i];
		}
		free(old);
	}
	uint64_t h = mt_hash(mod, key);
	uint32_t i = (uint32_t)(h ^ (h >> 31)) & (t->cap - 1);
	while (t->e[i].mod && !(t->e[i].h == h && !strcmp(t->e[i].mod, mod) && !strcmp(t->e[i].key, key)))
		i = (i + 1) & (t->cap - 1);
	struct mtext *e = &t->e[i];
	if (e->mod) {
		free(e->text);
		e->text = xstrdup(text);
		return true;
	}
	e->h = h;
	e->mod = xstrdup(mod);
	e->key = xstrdup(key);
	e->text = xstrdup(text);
	t->n++;
	return false;
}

static void mt_free(struct mtable *t)
{
	for (uint32_t i = 0; i < t->cap; i++) {
		if (!t->e[i].mod)
			continue;
		free(t->e[i].mod);
		free(t->e[i].key);
		free(t->e[i].text);
	}
	free(t->e);
	memset(t, 0, sizeof *t);
}

/* A scene file's path as a mod gives it, in one form: "/" between folders, no "./" in front, the
 * letters A to Z small (Windows finds a file either way). */
static void norm_file(const char *in, char *out, size_t n)
{
	while (in[0] == '.' && (in[1] == '/' || in[1] == '\\'))
		in += 2;
	size_t i = 0;
	for (; in[i] && i + 1 < n; i++) {
		char c = in[i];
		out[i] = c == '\\' ? '/' : (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
	}
	out[i] = 0;
}

static bool mod_loaded(const char *id)
{
	if (!strcmp(id, "rqmod"))
		return true;
	for (int i = 0; i < rq_mod_count(); i++)
		if (!strcmp(rq_mod_id(i), id))
			return true;
	return false;
}

static const char *mod_dir_of(const char *id)
{
	for (int i = 0; i < rq_mod_count(); i++)
		if (!strcmp(rq_mod_id(i), id))
			return rq_mod_dir(i);
	return NULL;
}

/* ---- the dictionary ---- */

struct entry {
	uint64_t key;
	int32_t fn;        /* the scene's function for a line, -1 for a text */
	int32_t slot;      /* a text's string among the code's strings while placed, else -1 */
	struct string *s;  /* the text in the game's bytes (held) */
	uint8_t used, named, refused;
};

struct dict {
	char code[LANG_CODE_MAX];
	struct entry *e;
	uint32_t cap, n;
	int files, lines, texts, bad, scenes_unknown, twice;
	/* the reverse of the texts placed: a text's hash -> its key */
	uint64_t *rhash, *rkey;
	uint8_t *ramb;
	uint32_t rcap;
	bool reversed;
	/* 2.91.0: the mods' texts and their scene files' lines in this language */
	struct mtable mt;
	int mod_texts, mod_lines, mods_absent;
};

static struct dict *g_dict;       /* the language applied; NULL for English */
static char g_lang[LANG_CODE_MAX] = "en";

static uint32_t slot_of(uint64_t key, int32_t fn, uint32_t cap)
{
	uint64_t h = key ^ ((uint64_t)(uint32_t)(fn + 1) * 0x9e3779b97f4a7c15ull);
	h ^= h >> 29;
	return (uint32_t)h & (cap - 1);
}

static struct entry *dict_find(struct dict *d, int32_t fn, uint64_t key)
{
	if (!d || !d->cap)
		return NULL;
	for (uint32_t i = slot_of(key, fn, d->cap);; i = (i + 1) & (d->cap - 1)) {
		struct entry *e = &d->e[i];
		if (!e->s)
			return NULL;
		if (e->key == key && e->fn == fn)
			return e;
	}
}

static void dict_grow(struct dict *d)
{
	uint32_t cap = d->cap ? d->cap * 2 : 1u << 12;
	struct entry *old = d->e;
	uint32_t ocap = d->cap;
	d->e = xcalloc(cap, sizeof *d->e);
	d->cap = cap;
	for (uint32_t i = 0; i < ocap; i++) {
		if (!old[i].s)
			continue;
		uint32_t j = slot_of(old[i].key, old[i].fn, cap);
		while (d->e[j].s)
			j = (j + 1) & (cap - 1);
		d->e[j] = old[i];
	}
	free(old);
}

/* A later text over an earlier one with the same key (a fix pack over a pack). */
static void dict_put(struct dict *d, int32_t fn, uint64_t key, const char *sjis, size_t n)
{
	if ((d->n + 1) * 2 > d->cap)
		dict_grow(d);
	uint32_t i = slot_of(key, fn, d->cap);
	while (d->e[i].s && !(d->e[i].key == key && d->e[i].fn == fn))
		i = (i + 1) & (d->cap - 1);
	struct entry *e = &d->e[i];
	if (e->s) {
		free_string(e->s);
		d->twice++;
	} else {
		d->n++;
		if (fn < 0)
			d->texts++;
		else
			d->lines++;
	}
	e->key = key;
	e->fn = fn;
	e->slot = -1;
	e->used = e->named = e->refused = 0;
	e->s = make_string(sjis, n);
}

static void dict_free(struct dict *d)
{
	if (!d)
		return;
	for (uint32_t i = 0; i < d->cap; i++)
		if (d->e[i].s)
			free_string(d->e[i].s);
	free(d->e);
	free(d->rhash);
	free(d->rkey);
	free(d->ramb);
	mt_free(&d->mt);
	free(d);
}

/* ---- reading a language ---- */

struct reading {
	struct dict *d;
	const char *mod;
	int logged;
	const char *own_code; /* a pack in its mod's lang folder: lang/en.json and lang/<code>.json skipped */
};

static void read_note(struct reading *r, const char *fmt, ...)
{
	char buf[1024];
	va_list ap;
	r->d->bad++;
	if (r->logged++ >= LANG_LOG_MAX) {
		if (r->logged == LANG_LOG_MAX + 1)
			rq_log("rq.lang: %s: more problems, not each named", r->d->code);
		return;
	}
	va_start(ap, fmt);
	vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	rq_log("rq.lang: %s (%s): %s", r->d->code, r->mod, buf);
}

/* A text from the file in the game's bytes, or NULL when it holds a character they cannot: the
 * conversion writes '?' for one (never a byte of a two-byte character), so the '?' are counted. */
static char *game_bytes(const char *utf, size_t *n)
{
	size_t len = strlen(utf), asked = 0, got = 0;
	char *sjis = rq_utf2sjis(utf, len);
	if (!sjis)
		return NULL;
	for (const char *p = utf; *p; p++)
		asked += *p == '?';
	for (const char *p = sjis; *p; p++)
		got += *p == '?';
	if (got != asked) {
		free(sjis);
		return NULL;
	}
	*n = strlen(sjis);
	return sjis;
}

/* A file of a mod's texts and scene files' lines: in a pack, it names the mod ("mod"); the mod's own
 * lang/<code>.json is its own (own, the mod's id). A pack's file for a mod that is not loaded is
 * counted, not a problem: a pack may carry every mod of the catalog. */
static void read_mod_file(struct reading *r, cJSON *root, const char *rel, const char *own)
{
	cJSON *jm = cJSON_GetObjectItem(root, "mod");
	const char *mod = own;
	struct dict *d = r->d;
	for (cJSON *k = root->child; k; k = k->next) {
		if (strcmp(k->string, "$schema") && strcmp(k->string, "format") && strcmp(k->string, "mod")
		    && strcmp(k->string, "texts") && strcmp(k->string, "scenes"))
			read_note(r, "%s: unknown key \"%s\" in a mod's file, left out", rel, k->string);
	}
	if (jm) {
		if (!cJSON_IsString(jm) || !jm->valuestring[0]) {
			read_note(r, "%s: \"mod\" must be a mod's id", rel);
			return;
		}
		if (own && strcmp(own, jm->valuestring)) {
			read_note(r, "%s: \"mod\" names %s, not this mod (%s)", rel, jm->valuestring, own);
			return;
		}
		mod = jm->valuestring;
	}
	if (!own && !mod_loaded(mod)) {
		d->mods_absent++;
		return;
	}
	cJSON *texts = cJSON_GetObjectItem(root, "texts");
	cJSON *scenes = cJSON_GetObjectItem(root, "scenes");
	if (texts && !cJSON_IsObject(texts)) {
		read_note(r, "%s: \"texts\" must be an object of keys and texts", rel);
		texts = NULL;
	}
	if (scenes && !cJSON_IsObject(scenes)) {
		read_note(r, "%s: \"scenes\" must be an object of scene files and their lines", rel);
		scenes = NULL;
	}
	if (!texts && !scenes && !cJSON_GetObjectItem(root, "texts") && !cJSON_GetObjectItem(root, "scenes"))
		read_note(r, "%s: a mod's file needs \"texts\" or \"scenes\"", rel);
	for (cJSON *k = texts ? texts->child : NULL; k; k = k->next) {
		size_t kn = strlen(k->string);
		bool ok = kn > 0 && kn <= MOD_KEY_MAX;
		for (size_t i = 0; ok && i < kn; i++)
			ok = (unsigned char)k->string[i] >= 0x20;
		if (!ok) {
			read_note(r, "%s: \"%s\" is not a key (1 to %d bytes, no control character)", rel, k->string, MOD_KEY_MAX);
			continue;
		}
		if (!cJSON_IsString(k) || !k->valuestring) {
			read_note(r, "%s: %s's text is not a text", rel, k->string);
			continue;
		}
		if (mt_put(&d->mt, mod, k->string, k->valuestring)) {
			if (!own)
				d->twice++;
		} else {
			d->mod_texts++;
		}
	}
	for (cJSON *f = scenes ? scenes->child : NULL; f; f = f->next) {
		char file[RQ_PATH_MAX], key[RQ_PATH_MAX + 24];
		if (!f->string[0] || !cJSON_IsObject(f)) {
			read_note(r, "%s: scenes' \"%s\" must be a scene file's path and an object of keys and lines", rel, f->string);
			continue;
		}
		norm_file(f->string, file, sizeof file);
		snprintf(key, sizeof key, "\1%s", file);
		mt_put(&d->mt, mod, key, "");
		for (cJSON *k = f->child; k; k = k->next) {
			uint64_t lk;
			size_t n;
			if (!parse_key(k->string, &lk)) {
				read_note(r, "%s: %s: \"%s\" is not a key (16 hexadecimal digits)", rel, f->string, k->string);
				continue;
			}
			if (!cJSON_IsString(k) || !k->valuestring) {
				read_note(r, "%s: %s: %s's line is not a text", rel, f->string, k->string);
				continue;
			}
			/* a scene file's line is shown by the game's message window, in its bytes */
			char *sjis = game_bytes(k->valuestring, &n);
			if (!sjis) {
				read_note(r, "%s: %s: %s's line holds a character the game's text cannot hold", rel, f->string, k->string);
				continue;
			}
			free(sjis);
			snprintf(key, sizeof key, "\1%s\1%016llx", file, (unsigned long long)lk);
			if (mt_put(&d->mt, mod, key, k->valuestring)) {
				if (!own)
					d->twice++;
			} else {
				d->mod_lines++;
			}
		}
	}
}

static void read_text(struct reading *r, const char *text, const char *rel, const char *own)
{
	cJSON *root = cJSON_Parse(text);
	if (!root || !cJSON_IsObject(root)) {
		read_note(r, "%s is not a JSON object", rel);
		cJSON_Delete(root);
		return;
	}
	r->d->files++;
	cJSON *fmt = cJSON_GetObjectItem(root, "format");
	cJSON *scene = cJSON_GetObjectItem(root, "scene");
	cJSON *lines = cJSON_GetObjectItem(root, "lines");
	cJSON *texts = cJSON_GetObjectItem(root, "texts");
	int32_t fn = -1;
	cJSON *list;
	if (!fmt || !cJSON_IsNumber(fmt) || fmt->valuedouble != 1) {
		read_note(r, "%s: \"format\" must be 1", rel);
		goto done;
	}
	if (own || cJSON_GetObjectItem(root, "mod")) {
		read_mod_file(r, root, rel, own);
		goto done;
	}
	for (cJSON *k = root->child; k; k = k->next) {
		if (strcmp(k->string, "$schema") && strcmp(k->string, "format") && strcmp(k->string, "scene")
		    && strcmp(k->string, "lines") && strcmp(k->string, "texts"))
			read_note(r, "%s: unknown key \"%s\", left out", rel, k->string);
	}
	if (scene) {
		if (!cJSON_IsString(scene) || !scene->valuestring[0]) {
			read_note(r, "%s: \"scene\" must be a scene's name", rel);
			goto done;
		}
		char *name = rq_utf2sjis(scene->valuestring, strlen(scene->valuestring));
		fn = name ? ain_get_function(ain, name) : -1;
		free(name);
		if (fn < 0) {
			r->d->scenes_unknown++;
			read_note(r, "%s: the game has no scene named %s", rel, scene->valuestring);
			goto done;
		}
		if (texts)
			read_note(r, "%s: \"texts\" in a file of a scene's lines, left out", rel);
		list = lines;
		if (!list || !cJSON_IsObject(list)) {
			read_note(r, "%s: a scene's file needs \"lines\", an object of keys and texts", rel);
			goto done;
		}
	} else {
		if (lines)
			read_note(r, "%s: \"lines\" without \"scene\", left out", rel);
		list = texts;
		if (!list || !cJSON_IsObject(list)) {
			read_note(r, "%s: needs \"texts\" (or \"scene\" and \"lines\", or \"mod\")", rel);
			goto done;
		}
	}
	for (cJSON *k = list->child; k; k = k->next) {
		uint64_t key;
		size_t n;
		if (!parse_key(k->string, &key)) {
			read_note(r, "%s: \"%s\" is not a key (16 hexadecimal digits)", rel, k->string);
			continue;
		}
		if (!cJSON_IsString(k) || !k->valuestring) {
			read_note(r, "%s: %s's text is not a text", rel, k->string);
			continue;
		}
		char *sjis = game_bytes(k->valuestring, &n);
		if (!sjis) {
			read_note(r, "%s: %s's text holds a character the game's text cannot hold", rel, k->string);
			continue;
		}
		dict_put(r->d, fn, key, sjis, n);
		free(sjis);
	}
done:
	cJSON_Delete(root);
}

/* own: the mod's id for its own lang/<code>.json, NULL for a pack's file */
static void read_file(struct reading *r, const char *path, const char *rel, const char *own)
{
	FILE *f = rq_fopen(path, "rb");
	if (!f) {
		read_note(r, "%s cannot be read", rel);
		return;
	}
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (size < 0 || size > LANG_FILE_MAX) {
		fclose(f);
		read_note(r, "%s %s", rel, size < 0 ? "cannot be read" : "is larger than 16 MB");
		return;
	}
	char *buf = xmalloc((size_t)size + 1);
	if (fread(buf, 1, (size_t)size, f) != (size_t)size) {
		fclose(f);
		free(buf);
		read_note(r, "%s cannot be read", rel);
		return;
	}
	fclose(f);
	buf[size] = 0;
	const char *text = buf;
	if (size >= 3 && (unsigned char)buf[0] == 0xEF && (unsigned char)buf[1] == 0xBB && (unsigned char)buf[2] == 0xBF)
		text += 3;
	read_text(r, text, rel, own);
	free(buf);
}

static bool ends_json(const char *name)
{
	size_t n = strlen(name);
	return n > 5 && !_stricmp(name + n - 5, ".json");
}

static void read_dir(struct reading *r, const char *dir, const char *rel, int depth)
{
#ifdef _WIN32
	char pattern[RQ_PATH_MAX];
	wchar_t wide[RQ_PATH_MAX];
	WIN32_FIND_DATAW fd;
	snprintf(pattern, sizeof pattern, "%s\\*", dir);
	if (!rq_wpath(pattern, wide, RQ_PATH_MAX))
		return;
	HANDLE h = FindFirstFileW(wide, &fd);
	if (h == INVALID_HANDLE_VALUE)
		return;
	do {
		char name[RQ_PATH_MAX], path[RQ_PATH_MAX], sub[RQ_PATH_MAX];
		if (fd.cFileName[0] == L'.' || !rq_utf8_name(fd.cFileName, name, (int)sizeof name))
			continue;
		snprintf(path, sizeof path, "%s\\%s", dir, name);
		snprintf(sub, sizeof sub, "%s%s%s", rel, rel[0] ? "/" : "", name);
		if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
			if (depth < 8)
				read_dir(r, path, sub, depth + 1);
		} else if (ends_json(name)) {
			/* 2.91.0: the mod's own texts beside a pack in its lang folder are not the pack's */
			char ownf[LANG_CODE_MAX + 8];
			snprintf(ownf, sizeof ownf, "%s.json", r->own_code ? r->own_code : "");
			if (depth == 0 && r->own_code && (!_stricmp(name, "en.json") || !_stricmp(name, ownf)))
				continue;
			read_file(r, path, sub, NULL);
		}
	} while (FindNextFileW(h, &fd));
	FindClose(h);
#else
	(void)r; (void)dir; (void)rel; (void)depth;
#endif
}

/* Two paths of one folder: either slash, any case, no slash at the end. */
static bool same_path(const char *a, const char *b)
{
	size_t na = strlen(a), nb = strlen(b);
	while (na && (a[na - 1] == '/' || a[na - 1] == '\\'))
		na--;
	while (nb && (b[nb - 1] == '/' || b[nb - 1] == '\\'))
		nb--;
	if (na != nb)
		return false;
	for (size_t i = 0; i < na; i++) {
		char x = a[i] == '/' ? '\\' : (char)tolower((unsigned char)a[i]);
		char y = b[i] == '/' ? '\\' : (char)tolower((unsigned char)b[i]);
		if (x != y)
			return false;
	}
	return true;
}

static bool has_pack(const char *code)
{
	for (int i = 0; i < g_npacks; i++)
		if (!strcmp(g_packs[i].code, code))
			return true;
	return false;
}

static struct dict *read_language(const char *code, int *ms)
{
	uint32_t t0 = SDL_GetTicks();
	struct dict *d = xcalloc(1, sizeof *d);
	snprintf(d->code, sizeof d->code, "%s", code);
	char mods[512] = "";
	int packs = 0;
	for (int i = 0; i < g_npacks; i++) {
		if (strcmp(g_packs[i].code, code))
			continue;
		struct reading r = { d, g_packs[i].mod, 0, NULL };
		const char *dir = mod_dir_of(g_packs[i].mod);
		char lang_dir[RQ_PATH_MAX];
		if (dir) {
			snprintf(lang_dir, sizeof lang_dir, "%s\\lang", dir);
			if (same_path(lang_dir, g_packs[i].folder))
				r.own_code = code;
		}
		int before = d->files;
		read_dir(&r, g_packs[i].folder, "", 0);
		if (d->files == before)
			rq_log("rq.lang: %s (%s): no .json file in its folder", code, g_packs[i].mod);
		snprintf(mods + strlen(mods), sizeof mods - strlen(mods), "%s%s", packs ? ", " : "", g_packs[i].mod);
		packs++;
	}
	/* 2.91.0: each mod's own lang/<code>.json, over the packs' texts for it */
	int own = 0;
#ifdef _WIN32
	for (int i = 0; i < rq_mod_count(); i++) {
		char path[RQ_PATH_MAX], rel[64];
		snprintf(path, sizeof path, "%s\\lang\\%s.json", rq_mod_dir(i), code);
		unsigned long attrs = rq_file_attrs(path);
		if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY))
			continue;
		snprintf(rel, sizeof rel, "lang/%s.json", code);
		struct reading r = { d, rq_mod_id(i), 0, NULL };
		read_file(&r, path, rel, rq_mod_id(i));
		own++;
	}
#endif
	*ms = (int)(SDL_GetTicks() - t0);
	rq_log("rq.lang: %s read from %d pack%s (%s) in %d ms: %d files, %d lines, %d texts%s",
	       code, packs, packs == 1 ? "" : "s", mods, *ms, d->files, d->lines, d->texts,
	       d->twice ? ", some keys given again by a later file or pack" : "");
	if (d->mod_texts || d->mod_lines || d->mods_absent || own)
		rq_log("rq.lang: %s: the mods' own: %d texts, %d lines of scene files, %d from a mod's own lang/%s.json; "
		       "%d file%s for mods not loaded, left out",
		       code, d->mod_texts, d->mod_lines, own, code, d->mods_absent, d->mods_absent == 1 ? "" : "s");
	return d;
}

/* ---- the mods' English (2.91.0) ---- */

/* lang/en.json of each mod that asked, and RQ MOD's built into the exe; a mod's is read when it first
 * asks (a marker "\2" for a mod read, with a file or not). While the mods load, a mod's folder is
 * found from the calling mod (L), as the list of loaded mods is made after them. */
static struct dict *g_endict;

extern const char rq_lang_en_json[];
extern const unsigned rq_lang_en_json_len;

static struct mtable *en_of(lua_State *L, const char *mod)
{
	if (!g_endict) {
		g_endict = xcalloc(1, sizeof *g_endict);
		snprintf(g_endict->code, sizeof g_endict->code, "en");
	}
	struct mtable *t = &g_endict->mt;
	if (mt_find(t, mod, "\2"))
		return t;
	struct reading r = { g_endict, mod, 0, NULL };
	if (!strcmp(mod, "rqmod")) {
		mt_put(t, mod, "\2", "");
		read_text(&r, rq_lang_en_json, "xsystem4/lang/en.json", mod);
		return t;
	}
#ifdef _WIN32
	char path[RQ_PATH_MAX];
	const char *dir = mod_dir_of(mod);
	const char *caller = L ? rq_lua_caller_mod(L) : NULL;
	if (dir)
		snprintf(path, sizeof path, "%s\\lang\\en.json", dir);
	else if (!caller || strcmp(caller, mod) || !rq_sandbox_resolve(L, "lang/en.json", path, (int)sizeof path))
		return t;   /* not known yet: asked again later */
	mt_put(t, mod, "\2", "");
	unsigned long attrs = rq_file_attrs(path);
	if (attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY))
		read_file(&r, path, "lang/en.json", mod);
#endif
	return t;
}

/* The English read again when it is next asked for (rqmod-ctl lang reload). */
static void en_forget(void)
{
	dict_free(g_endict);
	g_endict = NULL;
}

/* ---- applying a language ---- */

/* "90% with" is prose. Keep isolated conversions such as "% d", widths,
 * and all codes without a preceding digit. A word may start with an
 * accented letter (UTF-8 in the editor, game bytes at runtime). */
static bool percent_in_prose(const char *start, const char *pct)
{
	if (pct == start || pct[-1] < '0' || pct[-1] > '9' || pct[1] != ' ')
		return false;
	const unsigned char *word = (const unsigned char *)pct + 2;
	return (isalpha(word[0]) || word[0] >= 128)
	    && (isalpha(word[1]) || word[1] >= 128);
}

/* The format codes of a text (%d, %s, %5.2f: a % with flags, a width and a letter) the same in
 * the English and in a pack's text, in order. */
static bool compare_codes(const struct string *a, const struct string *b, bool prose)
{
	const char *p = a->text, *q = b->text;
	for (;;) {
		char ca = 0, cb = 0;
		while (*p) {
			if (*p++ != '%')
				continue;
			if (*p == '%') {
				p++;
				continue;
			}
			if (prose && percent_in_prose(a->text, p - 1))
				continue;
			const char *x = p;
			while (*x && strchr("-+ #0123456789.", *x))
				x++;
			if (isalpha((unsigned char)*x)) {
				ca = *x;
				p = x + 1;
				break;
			}
		}
		while (*q) {
			if (*q++ != '%')
				continue;
			if (*q == '%') {
				q++;
				continue;
			}
			if (prose && percent_in_prose(b->text, q - 1))
				continue;
			const char *x = q;
			while (*x && strchr("-+ #0123456789.", *x))
				x++;
			if (isalpha((unsigned char)*x)) {
				cb = *x;
				q = x + 1;
				break;
			}
		}
		if (ca != cb)
			return false;
		if (!ca)
			return true;
	}
}

static bool same_codes(const struct string *a, const struct string *b)
{
	return compare_codes(a, b, false) || compare_codes(a, b, true);
}

/* The code's strings RQ MOD added for packs' texts, reused at each apply. */
static int32_t *g_pool;
static int g_npool, g_capool, g_pool_used;

static int32_t pool_take(struct string *s)
{
	if (g_pool_used < g_npool) {
		int32_t idx = g_pool[g_pool_used++];
		struct string *old = ain->strings[idx];
		ain->strings[idx] = string_ref(s);
		if (old)
			free_string(old);
		return idx;
	}
	if (g_npool == g_capool) {
		g_capool = g_capool ? g_capool * 2 : 1024;
		g_pool = xrealloc(g_pool, (size_t)g_capool * sizeof *g_pool);
	}
	int32_t idx = rq_texts_add_string(string_ref(s));
	g_pool[g_npool++] = idx;
	g_pool_used++;
	return idx;
}

/* The pool's strings no place uses now let go. */
static void pool_trim(void)
{
	for (int i = g_pool_used; i < g_npool; i++) {
		struct string *old = ain->strings[g_pool[i]];
		if (old && old->size) {
			ain->strings[g_pool[i]] = make_string("", 0);
			free_string(old);
		}
	}
}

struct applied {
	int lines, texts, missing, refused, unused, named, mod_lines, mod_texts;
	int walk_ms, read_ms, apply_ms;
};

static struct applied g_last;

/* The scenes a language names, with how many of their lines it lacks (for the log). */
struct scene_count {
	int32_t fn;
	int lines, missing;
};

static void apply(struct dict *d, struct applied *a)
{
	memset(a, 0, sizeof *a);
	uint32_t t0 = SDL_GetTicks();
	rq_texts_walk();
	a->walk_ms = rq_texts_walk_ms();
	uint32_t t1 = SDL_GetTicks();
	if (d) {
		for (uint32_t i = 0; i < d->cap; i++) {
			d->e[i].slot = -1;
			d->e[i].used = d->e[i].named = d->e[i].refused = 0;
		}
		d->reversed = false;
	}
	/* The scenes the language names, to count what each lacks. */
	struct scene_count *scenes = NULL;
	int nscenes = 0;
	uint8_t *named_fn = NULL;
	if (d && d->lines) {
		named_fn = xcalloc((size_t)ain->nr_functions + 1, 1);
		for (uint32_t i = 0; i < d->cap; i++)
			if (d->e[i].s && d->e[i].fn >= 0 && d->e[i].fn < ain->nr_functions)
				named_fn[d->e[i].fn] = 1;
		for (int f = 0; f < ain->nr_functions; f++)
			if (named_fn[f])
				nscenes++;
		scenes = xcalloc((size_t)nscenes + 1, sizeof *scenes);
		nscenes = 0;
		for (int f = 0; f < ain->nr_functions; f++)
			if (named_fn[f]) {
				named_fn[f] = (uint8_t)(nscenes < 255 ? nscenes + 1 : 0);
				scenes[nscenes++].fn = f;
			}
	}
	int logged = 0;
	for (int i = 0; i < ain->nr_messages; i++) {
		int st = rq_texts_line_state(i);
		if (st == 2) {
			a->mod_lines++;
			continue;
		}
		const struct string *o = rq_texts_line_orig(i);
		if (!o)
			continue;
		int32_t fn = rq_texts_line_fn(i);
		struct entry *e = d ? dict_find(d, fn, fnv_str(o)) : NULL;
		if (e && !same_codes(o, e->s)) {
			a->refused++;
			if (logged++ < LANG_LOG_MAX)
				rq_log("rq.lang: %s: line %016llx's format codes (%%d, %%s) differ from the game's: left in English",
				       d->code, (unsigned long long)e->key);
			e = NULL;
		}
		struct scene_count *sc = named_fn && fn >= 0 && fn < ain->nr_functions && named_fn[fn]
			? &scenes[named_fn[fn] - 1] : NULL;
		if (sc)
			sc->lines++;
		if (e) {
			rq_texts_line_set(i, e->s);
			e->used = 1;
			a->lines++;
		} else {
			if (st == 1)
				rq_texts_line_set(i, NULL);
			if (d) {
				a->missing++;
				if (sc)
					sc->missing++;
			}
		}
	}
	g_pool_used = 0;
	int np = rq_texts_places();
	for (int i = 0; i < np; i++) {
		int st = rq_texts_place_state(i);
		if (st == 2) {
			a->mod_texts++;
			continue;
		}
		const struct string *o = ain->strings[rq_texts_place_orig(i)];
		struct entry *e = d && o ? dict_find(d, -1, fnv_str(o)) : NULL;
		if (st == -1) {
			if (e)
				e->named = 1;
			continue;
		}
		if (e && !same_codes(o, e->s)) {
			if (!e->refused) {
				a->refused++;
				if (logged++ < LANG_LOG_MAX)
					rq_log("rq.lang: %s: text %016llx's format codes (%%d, %%s) differ from the game's: left in English",
					       d->code, (unsigned long long)e->key);
			}
			e->refused = 1; /* counted once */
			e = NULL;
		}
		if (e) {
			if (e->slot < 0)
				e->slot = pool_take(e->s);
			rq_texts_place_set(i, e->slot);
			e->used = 1;
			a->texts++;
		} else if (st == 1) {
			rq_texts_place_set(i, -1);
		}
	}
	pool_trim();
	if (d) {
		for (uint32_t i = 0; i < d->cap; i++) {
			if (!d->e[i].s || d->e[i].used || d->e[i].refused)
				continue;
			if (d->e[i].fn < 0 && d->e[i].named)
				a->named++;
			else
				a->unused++;
		}
		for (int k = 0, shown = 0; k < nscenes; k++) {
			if (!scenes[k].missing)
				continue;
			if (shown++ >= LANG_LOG_MAX)
				break;
			char *name = rq_sjis2utf(ain->functions[scenes[k].fn].name, strlen(ain->functions[scenes[k].fn].name));
			rq_log("rq.lang: %s: %s: %d of %d lines left in English", d->code, name ? name : "?",
			       scenes[k].missing, scenes[k].lines);
			free(name);
		}
	}
	free(scenes);
	free(named_fn);
	a->apply_ms = (int)(SDL_GetTicks() - t1);
	(void)t0;
}

static void log_applied(const char *code, const struct applied *a)
{
	if (!strcmp(code, "en")) {
		rq_log("rq.lang: English: the game's own lines and texts back in %d ms", a->apply_ms);
		return;
	}
	rq_log("rq.lang: %s applied in %d ms (the walk %d ms): %d lines, %d texts; %d lines left in English; "
	       "%d texts the game uses as names or never shows, left in English; %d keys found nowhere; "
	       "%d refused for their format codes%s",
	       code, a->apply_ms, a->walk_ms, a->lines, a->texts, a->missing, a->named, a->unused, a->refused,
	       a->mod_lines || a->mod_texts ? "; lines and texts a mod changed kept as the mod's" : "");
}

/* ---- the strings the game holds ---- */

/* The English of every text placed shown: its key -> its string among the code's strings. */
static uint64_t *g_en_key;
static int32_t *g_en_str;
static uint32_t g_en_cap;

static void en_build(void)
{
	if (g_en_cap)
		return;
	rq_texts_walk();
	int np = rq_texts_places();
	g_en_cap = 1u << 12;
	while (g_en_cap < (uint32_t)np * 2)
		g_en_cap <<= 1;
	g_en_key = xcalloc(g_en_cap, sizeof *g_en_key);
	g_en_str = xmalloc(g_en_cap * sizeof *g_en_str);
	for (uint32_t i = 0; i < g_en_cap; i++)
		g_en_str[i] = -1;
	for (int i = 0; i < np; i++) {
		if (rq_texts_place_state(i) < 0)
			continue;
		int32_t orig = rq_texts_place_orig(i);
		const struct string *s = ain->strings[orig];
		if (!s || !s->size)
			continue;
		uint64_t k = fnv_str(s);
		uint32_t j = slot_of(k, -1, g_en_cap);
		while (g_en_str[j] >= 0 && g_en_key[j] != k)
			j = (j + 1) & (g_en_cap - 1);
		g_en_key[j] = k;
		g_en_str[j] = orig;
	}
}

static int32_t en_find(uint64_t k)
{
	for (uint32_t j = slot_of(k, -1, g_en_cap);; j = (j + 1) & (g_en_cap - 1)) {
		if (g_en_str[j] < 0)
			return -1;
		if (g_en_key[j] == k)
			return g_en_str[j];
	}
}

/* A language's texts placed, by their own hash; two keys with one text are ambiguous. */
static void reverse_build(struct dict *d)
{
	if (d->reversed)
		return;
	d->reversed = true;
	uint32_t cap = 1u << 10;
	while (cap < (uint32_t)d->texts * 2 + 2)
		cap <<= 1;
	free(d->rhash);
	free(d->rkey);
	free(d->ramb);
	d->rhash = xcalloc(cap, sizeof *d->rhash);
	d->rkey = xcalloc(cap, sizeof *d->rkey);
	d->ramb = xcalloc(cap, 2);  /* 0 empty, 1 one key, 2 ambiguous */
	d->rcap = cap;
	for (uint32_t i = 0; i < d->cap; i++) {
		struct entry *e = &d->e[i];
		if (!e->s || e->fn >= 0 || e->slot < 0)
			continue;
		uint64_t h = fnv_str(e->s);
		uint32_t j = slot_of(h, -1, cap);
		while (d->ramb[j] && d->rhash[j] != h)
			j = (j + 1) & (cap - 1);
		if (d->ramb[j] && d->rkey[j] != e->key)
			d->ramb[j] = 2;
		else if (!d->ramb[j]) {
			d->ramb[j] = 1;
			d->rhash[j] = h;
			d->rkey[j] = e->key;
		}
	}
}

/* 1 found, 0 not, -1 ambiguous */
static int reverse_find(struct dict *d, uint64_t h, uint64_t *key)
{
	for (uint32_t j = slot_of(h, -1, d->rcap);; j = (j + 1) & (d->rcap - 1)) {
		if (!d->ramb[j])
			return 0;
		if (d->rhash[j] == h) {
			*key = d->rkey[j];
			return d->ramb[j] == 1 ? 1 : -1;
		}
	}
}

struct held {
	struct dict *from, *to;  /* the language the strings may be in besides English, the target */
	int ambiguous;
};

static struct string *held_map(const struct string *v, void *ctx)
{
	struct held *h = ctx;
	uint64_t hash = fnv_str(v), key;
	bool found = false;
	if (h->from) {
		int r = reverse_find(h->from, hash, &key);
		if (r == 1)
			found = true;
		else if (r < 0)
			h->ambiguous++;
	}
	if (!found) {
		if (en_find(hash) < 0)
			return NULL;
		key = hash;
	}
	struct string *t = NULL;
	struct entry *e = h->to ? dict_find(h->to, -1, key) : NULL;
	if (e && e->slot >= 0)
		t = e->s;
	if (!t) {
		int32_t s = en_find(key);
		if (s < 0)
			return NULL;
		t = ain->strings[s];
	}
	if (!t || t == v || (t->size == v->size && !memcmp(t->text, v->text, (size_t)v->size)))
		return NULL;
	return t;
}

/* The held strings from one language into another (NULL: English). */
static int remap_held(struct dict *from, struct dict *to, int *seen, int *ambiguous, int *ms)
{
	uint32_t t0 = SDL_GetTicks();
	en_build();
	if (from)
		reverse_build(from);
	struct held h = { from, to, 0 };
	int changed = rq_texts_remap(held_map, &h, seen);
	*ambiguous = h.ambiguous;
	*ms = (int)(SDL_GetTicks() - t0);
	return changed;
}

/* ---- the switch ---- */

static int g_held_changed, g_held_seen, g_held_ms;

static bool lang_switch(const char *code, bool again, char *why, size_t whyn)
{
	if (!again && !strcmp(code, g_lang))
		return true;
	struct dict *nd = NULL;
	int read_ms = 0;
	if (strcmp(code, "en")) {
		if (!has_pack(code)) {
			snprintf(why, whyn, "no language pack has the code %s", code);
			return false;
		}
		nd = read_language(code, &read_ms);
	}
	struct dict *old = g_dict;
	struct applied a;
	apply(nd, &a);
	a.read_ms = read_ms;
	int seen = 0, amb = 0, ms = 0;
	int changed = remap_held(old, nd, &seen, &amb, &ms);
	g_dict = nd;
	snprintf(g_lang, sizeof g_lang, "%s", code);
	dict_free(old);
	g_last = a;
	g_held_changed = changed;
	g_held_seen = seen;
	g_held_ms = ms;
	log_applied(code, &a);
	if (seen)
		rq_log("rq.lang: %s: %d of the %d texts the game holds changed in %d ms%s", code, changed, seen, ms,
		       amb ? " (some a pack gives two keys the same text: left as they were)" : "");
	return true;
}

/* After the mods loaded: the language WindowSetting.json names, applied before the game's code
 * runs. */
void rq_lang_start(void)
{
	char why[256];
	g_open = false;
	const char *code = rq_window_language();
	if (!strcmp(code, "en"))
		return;
	if (!has_pack(code)) {
		rq_log("rq.lang: the language picked, %s, has no pack installed: the game's English", code);
		return;
	}
	if (!lang_switch(code, false, why, sizeof why))
		rq_log("rq.lang: %s", why);
}

/* ---- Lua: rq.lang's private calls (lua/lang.lua) ---- */

static bool valid_code(const char *c)
{
	size_t n = strlen(c);
	if (n < 2 || n >= LANG_CODE_MAX)
		return false;
	for (size_t i = 0; i < n; i++)
		if (!isalnum((unsigned char)c[i]) && c[i] != '-')
			return false;
	return isalpha((unsigned char)c[0]) && c[n - 1] != '-';
}

/* lang_pack(code, name, folder, credits, mod): a pack of the calling mod; errors in rq.lang.pack's
 * words. */
static int l_pack(lua_State *L)
{
	const char *code = luaL_checkstring(L, 1);
	const char *name = luaL_checkstring(L, 2);
	const char *folder = luaL_checkstring(L, 3);
	const char *credits = luaL_optstring(L, 4, "");
	const char *mod = luaL_checkstring(L, 5);
	char full[RQ_PATH_MAX];
	if (!g_open)
		return luaL_error(L, "rq.lang.pack: call it at the top level of init.lua, while the mods load");
	if (!valid_code(code))
		return luaL_error(L, "rq.lang.pack: code %s is not a language's code (letters, digits and -, as pt-BR)", code);
	if (!_stricmp(code, "en"))
		return luaL_error(L, "rq.lang.pack: en is the game's own English; give a pack of English fixes a code of its own, as en-US");
	if (g_npacks >= LANG_PACKS_MAX)
		return luaL_error(L, "rq.lang.pack: %d packs at most", LANG_PACKS_MAX);
	if (!rq_sandbox_resolve(L, folder, full, (int)sizeof full))
		return luaL_error(L, "rq.lang.pack: folder %s is not a folder inside the mod", folder);
#ifdef _WIN32
	unsigned long attrs = rq_file_attrs(full);
	if (attrs == INVALID_FILE_ATTRIBUTES || !(attrs & FILE_ATTRIBUTE_DIRECTORY))
		return luaL_error(L, "rq.lang.pack: the mod has no folder %s", folder);
#endif
	for (int i = 0; i < g_npacks; i++)
		if (!strcmp(g_packs[i].code, code) && !strcmp(g_packs[i].folder, full))
			return luaL_error(L, "rq.lang.pack: folder %s is already a pack of %s", folder, code);
	struct pack *p = &g_packs[g_npacks++];
	snprintf(p->code, sizeof p->code, "%s", code);
	snprintf(p->name, sizeof p->name, "%s", name);
	snprintf(p->credits, sizeof p->credits, "%s", credits);
	snprintf(p->mod, sizeof p->mod, "%s", mod);
	snprintf(p->folder, sizeof p->folder, "%s", full);
	for (int i = 0; i < g_npacks - 1; i++)
		if (!strcmp(g_packs[i].code, code)) {
			rq_log("rq.lang: %s's pack of %s read after %s's: its texts over the other's", mod, code, g_packs[i].mod);
			break;
		}
	return 0;
}

static int l_current(lua_State *L)
{
	lua_pushstring(L, g_lang);
	lua_pushstring(L, rq_window_language());
	return 2;
}

static void set_int(lua_State *L, const char *k, int v)
{
	lua_pushinteger(L, v);
	lua_setfield(L, -2, k);
}

/* lang_list() -> rows: English, then each language by its first pack, its mods and, for the one
 * applied, its counts. */
static int l_list(lua_State *L)
{
	lua_newtable(L);
	lua_createtable(L, 0, 4);
	lua_pushstring(L, "en");
	lua_setfield(L, -2, "code");
	lua_pushstring(L, "English");
	lua_setfield(L, -2, "name");
	lua_rawseti(L, -2, 1);
	int row = 1;
	for (int i = 0; i < g_npacks; i++) {
		bool first = true;
		for (int j = 0; j < i; j++)
			if (!strcmp(g_packs[j].code, g_packs[i].code))
				first = false;
		if (!first)
			continue;
		struct pack *p = &g_packs[i];
		lua_createtable(L, 0, 10);
		lua_pushstring(L, p->code);
		lua_setfield(L, -2, "code");
		lua_pushstring(L, p->name);
		lua_setfield(L, -2, "name");
		lua_pushstring(L, p->mod);
		lua_setfield(L, -2, "mod");
		if (p->credits[0]) {
			lua_pushstring(L, p->credits);
			lua_setfield(L, -2, "credits");
		}
		lua_newtable(L);
		for (int j = i, n = 0; j < g_npacks; j++)
			if (!strcmp(g_packs[j].code, p->code)) {
				lua_pushstring(L, g_packs[j].mod);
				lua_rawseti(L, -2, ++n);
			}
		lua_setfield(L, -2, "mods");
		if (g_dict && !strcmp(g_dict->code, p->code)) {
			set_int(L, "lines", g_last.lines);
			set_int(L, "texts", g_last.texts);
			set_int(L, "missing", g_last.missing);
			set_int(L, "refused", g_last.refused);
			set_int(L, "unused", g_last.unused);
			set_int(L, "named", g_last.named);
			set_int(L, "mod_texts", g_dict->mod_texts);
			set_int(L, "mod_lines", g_dict->mod_lines);
		}
		lua_rawseti(L, -2, ++row);
	}
	return 1;
}

/* lang_set(code[, again]) -> true, or nil and why; the pick kept in WindowSetting.json. */
static int l_set(lua_State *L)
{
	const char *code = luaL_checkstring(L, 1);
	bool again = lua_toboolean(L, 2);
	char why[256] = "";
	if (!lang_switch(code, again, why, sizeof why)) {
		lua_pushnil(L);
		lua_pushstring(L, why);
		return 2;
	}
	rq_set_window_language(code);
	lua_pushboolean(L, 1);
	return 1;
}

/* lang_held(mode) -> changed, seen, ms: "load" (from English), "save" (into English) or "saved"
 * (back from English), with the language applied; nothing for English. */
static int l_held(lua_State *L)
{
	const char *mode = luaL_checkstring(L, 1);
	if (!g_dict) {
		lua_pushinteger(L, 0);
		lua_pushinteger(L, 0);
		lua_pushinteger(L, 0);
		return 3;
	}
	bool save = !strcmp(mode, "save");
	int seen = 0, amb = 0, ms = 0;
	int changed = remap_held(save ? g_dict : NULL, save ? NULL : g_dict, &seen, &amb, &ms);
	g_held_changed = changed;
	g_held_seen = seen;
	g_held_ms = ms;
	lua_pushinteger(L, changed);
	lua_pushinteger(L, seen);
	lua_pushinteger(L, ms);
	return 3;
}

/* lang_stats() -> the last apply's counts and times, the held strings' last pass. */
static int l_stats(lua_State *L)
{
	lua_createtable(L, 0, 16);
	lua_pushstring(L, g_lang);
	lua_setfield(L, -2, "code");
	set_int(L, "lines", g_last.lines);
	set_int(L, "texts", g_last.texts);
	set_int(L, "missing", g_last.missing);
	set_int(L, "refused", g_last.refused);
	set_int(L, "unused", g_last.unused);
	set_int(L, "named", g_last.named);
	set_int(L, "read_ms", g_last.read_ms);
	set_int(L, "walk_ms", g_last.walk_ms);
	set_int(L, "apply_ms", g_last.apply_ms);
	set_int(L, "held_changed", g_held_changed);
	set_int(L, "held_seen", g_held_seen);
	set_int(L, "held_ms", g_held_ms);
	if (g_dict) {
		set_int(L, "files", g_dict->files);
		set_int(L, "bad", g_dict->bad);
		set_int(L, "keys_lines", g_dict->lines);
		set_int(L, "keys_texts", g_dict->texts);
		set_int(L, "mod_texts", g_dict->mod_texts);
		set_int(L, "mod_lines", g_dict->mod_lines);
		set_int(L, "mods_absent", g_dict->mods_absent);
	}
	return 1;
}

/* lang_key(text) -> the key of a text in the game's bytes, for agents and the Lab. */
static int l_key(lua_State *L)
{
	size_t n;
	const char *utf = luaL_checklstring(L, 1, &n);
	char *sjis = rq_utf2sjis(utf, n);
	if (!sjis)
		return luaL_error(L, "the text holds a character the game's text cannot hold");
	char buf[20];
	snprintf(buf, sizeof buf, "%016llx", (unsigned long long)fnv(sjis, strlen(sjis)));
	free(sjis);
	lua_pushstring(L, buf);
	return 1;
}

/* lang_text(mod, key) -> the text in the language applied or nil, the mod's English or nil
 * (2.91.0). */
static int l_text(lua_State *L)
{
	const char *mod = luaL_checkstring(L, 1);
	const char *key = luaL_checkstring(L, 2);
	struct mtext *e = g_dict ? mt_find(&g_dict->mt, mod, key) : NULL;
	if (e)
		lua_pushstring(L, e->text);
	else
		lua_pushnil(L);
	struct mtext *en = key[0] == '\1' || key[0] == '\2' ? NULL : mt_find(en_of(L, mod), mod, key);
	if (en)
		lua_pushstring(L, en->text);
	else
		lua_pushnil(L);
	return 2;
}

/* lang_scene(mod, file) -> true when the language applied has lines for that scene file. */
static int l_scene(lua_State *L)
{
	const char *mod = luaL_checkstring(L, 1);
	const char *file = luaL_checkstring(L, 2);
	char key[RQ_PATH_MAX + 4];
	if (!g_dict || !g_dict->mt.n) {
		lua_pushboolean(L, 0);
		return 1;
	}
	key[0] = '\1';
	norm_file(file, key + 1, sizeof key - 1);
	lua_pushboolean(L, mt_find(&g_dict->mt, mod, key) != NULL);
	return 1;
}

/* lang_scene_text(mod, file, text) -> a scene file's line in the language applied, by its key (the
 * English as written, in the game's bytes), or nil. */
static int l_scene_text(lua_State *L)
{
	const char *mod = luaL_checkstring(L, 1);
	const char *file = luaL_checkstring(L, 2);
	size_t n;
	const char *utf = luaL_checklstring(L, 3, &n);
	char norm[RQ_PATH_MAX], key[RQ_PATH_MAX + 24];
	if (!g_dict || !g_dict->mt.n)
		return 0;
	char *sjis = rq_utf2sjis(utf, n);
	if (!sjis)
		return 0;
	uint64_t k = fnv(sjis, strlen(sjis));
	free(sjis);
	norm_file(file, norm, sizeof norm);
	snprintf(key, sizeof key, "\1%s\1%016llx", norm, (unsigned long long)k);
	struct mtext *e = mt_find(&g_dict->mt, mod, key);
	if (!e)
		return 0;
	lua_pushstring(L, e->text);
	return 1;
}

/* lang_game_text(text) -> the language's text for one of the game's own texts, by its key, or nil:
 * for RQ MOD's copies of the game's words (the vault's filter titles, the dialogs' Yes and No), so a
 * pack that translates the game's word translates RQ MOD's copy. */
static int l_game_text(lua_State *L)
{
	size_t n;
	const char *utf = luaL_checklstring(L, 1, &n);
	if (!g_dict || !g_dict->texts)
		return 0;
	char *sjis = rq_utf2sjis(utf, n);
	if (!sjis)
		return 0;
	struct entry *e = dict_find(g_dict, -1, fnv(sjis, strlen(sjis)));
	free(sjis);
	if (!e || e->refused)
		return 0;
	char *out = rq_sjis2utf(e->s->text, (size_t)e->s->size);
	if (!out)
		return 0;
	lua_pushstring(L, out);
	free(out);
	return 1;
}

static int l_en_forget(lua_State *L)
{
	(void)L;
	en_forget();
	return 0;
}

void rq_lang_private(lua_State *L, int priv)
{
	lua_pushcfunction(L, l_text);
	lua_setfield(L, priv, "lang_text");
	lua_pushcfunction(L, l_scene);
	lua_setfield(L, priv, "lang_scene");
	lua_pushcfunction(L, l_scene_text);
	lua_setfield(L, priv, "lang_scene_text");
	lua_pushcfunction(L, l_en_forget);
	lua_setfield(L, priv, "lang_en_forget");
	lua_pushcfunction(L, l_game_text);
	lua_setfield(L, priv, "lang_game_text");
	lua_pushcfunction(L, l_pack);
	lua_setfield(L, priv, "lang_pack");
	lua_pushcfunction(L, l_current);
	lua_setfield(L, priv, "lang_current");
	lua_pushcfunction(L, l_list);
	lua_setfield(L, priv, "lang_list");
	lua_pushcfunction(L, l_set);
	lua_setfield(L, priv, "lang_set");
	lua_pushcfunction(L, l_held);
	lua_setfield(L, priv, "lang_held");
	lua_pushcfunction(L, l_stats);
	lua_setfield(L, priv, "lang_stats");
	lua_pushcfunction(L, l_key);
	lua_setfield(L, priv, "lang_key");
}

#endif /* RQ_MODLOADER */
