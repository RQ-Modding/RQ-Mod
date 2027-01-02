/* Copyright (C) 2026 Rance Quest modding fork
 *
 * Skill hover: wrap スキル_説明文１ so Lua can append lines (rq.skill).
 */

#ifdef RQ_MODLOADER

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "lua.h"
#include "lauxlib.h"

#include "system4.h"
#include "system4/ain.h"
#include "system4/buffer.h"
#include "system4/instructions.h"
#include "system4/string.h"
#include "system4/utfsjis.h"

#include "modloader.h"
#include "modloader_priv.h"
#include "vm.h"
#include "vm/heap.h"
#include "vm/page.h"

static int g_on;
static int g_boot;
static int g_boot_done;
static int g_sort_on;
#define SKILL_SORT_MAX 1024 /* every mod's together, one a skill; 32 before 2.91.8 */
static int g_sort_id[SKILL_SORT_MAX];
static int g_sort_as[SKILL_SORT_MAX];
static int g_sort_n;
static void skill_sort_args(void);
static int g_describe_refs[RQ_CB_MAX];
static int g_ndescribe;
/* 2.71.0: 1024 defines and patches together, every mod's (128 before). */
#define SKILL_DEF_MAX 1024
static int g_def_refs[SKILL_DEF_MAX];
static int g_def_patch_id[SKILL_DEF_MAX]; /* 0 = define, else the skill id a patch edits */
static int g_def_n;
/* Who defined each skill number (2.71.0): another mod's define of a number taken, or a text id
 * on a number taken, is an error naming both; before, the second overwrote the first. */
#define SKILL_NO_MAX 1000
struct skill_owner {
	char mod[48];
	char text[64]; /* the text id, or "" for a number */
	int def;       /* index + 1 of its define in g_def_refs */
	int stand_in;  /* the loader's own, for a skill whose mod is missing (2.92.0): any mod's define
	                * of the number takes it */
};
static struct skill_owner g_owner[SKILL_NO_MAX + 1];
static int g_mods_loaded; /* priv.skills_defined was asked: a later define is told to Lua */

/* The game's registers for each kind (構造体／スキル.jaf: Ｓ物理登録, Ｓ魔法登録, Ｓ特殊登録,
 * Ｓ補助登録, Ｓ能力登録, Ｓ能力Ｚ登録), with the defaults for the fields a define leaves out. */
static const struct skill_kind {
	const char *name;
	int type, action, panel, target, bairitsu, basic;
} k_kinds[] = {
	{ "physical", 10, 1, 100, 1, 100, 1 },
	{ "magic", 10, 2, 100, 2, 100, 0 },
	{ "special", 10, 3, 100, 2, 0, 0 },
	{ "support", 10, 4, 101, 11, 0, 0 },
	{ "ability", 20, 0, 102, 0, 0, 0 },
	{ "knowledge", 30, 0, 105, 0, 0, 0 },
};
#define NKINDS ((int)(sizeof k_kinds / sizeof k_kinds[0]))

static const struct skill_kind *kind_of(const char *name)
{
	int i;
	for (i = 0; name && i < NKINDS; i++) {
		if (!strcmp(k_kinds[i].name, name))
			return &k_kinds[i];
	}
	return NULL;
}

/* Fields a define writes straight into the skill's row, after the register's (2.71.0). */
static const char *const k_def_page_fields[] = {
	"element", "big", "locked", "no_first_turn", "once_per_battle", "needs_charge", "efa", "efb",
};
/* Text ids ("mymod:slash") hash into 700..999. Vanilla uses up to about 600. */
#define SKILL_TEXT_BASE 700
#define SKILL_TEXT_SPAN 300
static char g_text_id[SKILL_TEXT_SPAN][64];
static int gi_skill = -2;

static const struct { const char *alias; const char *jp; } k_sfields[] = {
	{ "basic", "基本技" }, { "big", "大技" }, { "kinou", "機能" },
	{ "kouka", "効果" }, { "kouka2", "効果２" }, { "kouka3", "効果３" },
	{ "kouka4", "効果４" }, { "locked", "削除不可" }, { "type", "タイプ" },
	{ "action", "行動種類" }, { "panel", "パネル色" }, { "target", "対象" },
	{ "bairitsu", "倍率" }, { "cap", "ダメージ上限" }, { "element", "属性" },
	{ "flat", "付与ダメージ" }, { "no_first_turn", "初ターン使用禁止技" },
	{ "once_per_battle", "同一戦闘一度のみ技" }, { "needs_charge", "要溜め" },
	{ "efa", "ＥＦＡ" }, { "efb", "ＥＦＢ" }, { "weapon", "発動条件／武器" },
};
#define NSFIELDS ((int)(sizeof k_sfields / sizeof k_sfields[0]))
static int g_f_init = -1;
static int g_f_flavor = -1;
static int g_f_type = -1;
static int g_f_act = -1;
static int g_f_panel = -1;
static int g_f_flat = -1;
static int g_f_cap = -1;
static int g_f_basic = -1;
static int g_f_weapon = -1;
static int g_f_ef = -1;
static int g_f_kouka2 = -1;
static int g_f_kouka3 = -1;
static int g_f_kouka4 = -1;
static int g_fno_name = -1;
static int g_fno_kinou = -1;
static int g_fno_bairitsu = -1;
static int g_fno_target = -1;
static int g_fno_desc1 = -1;
static int g_fno_koudou = -1;
static int g_fno_kouka = -1;

static void emit0(struct buffer *out, enum opcode op)
{
	buffer_write_int16(out, (uint16_t)op);
}

static void emit1(struct buffer *out, enum opcode op, int32_t arg)
{
	buffer_write_int16(out, (uint16_t)op);
	buffer_write_int32(out, (uint32_t)arg);
}

static int find_fn(struct ain *ain, const char *utf8)
{
	char *sjis = rq_utf2sjis(utf8, 0);
	int fno;
	if (!sjis)
		return -1;
	fno = ain_get_function(ain, sjis);
	free(sjis);
	return fno;
}

static void commit_wrap(struct ain *ain, int fno, struct buffer *out)
{
	ain->functions[fno].address = (uint32_t)(ain->code_size + 6);
	ain->code = xrealloc(ain->code, ain->code_size + out->index);
	memcpy(ain->code + ain->code_size, out->buf, out->index);
	ain->code_size += out->index;
}

static int call_ii(int fno, int a, int b)
{
	int r;
	if (fno < 0)
		return 0;
	stack_push(a);
	stack_push(b);
	vm_call(fno, -1);
	r = stack_pop().i;
	return r;
}

/* String getter: Ｓ名前(id, "") etc. Returns new UTF-8 (caller frees) or "". */
static char *call_get_utf(int fno, int id)
{
	int empty_slot, ret_slot;
	struct string *sj;
	char *utf;

	if (fno < 0)
		return strdup("");
	empty_slot = vm_string_ref(string_ref(&EMPTY_STRING));
	stack_push(id);
	stack_push(empty_slot);
	vm_call(fno, -1);
	ret_slot = stack_pop().i;
	sj = heap_get_string(ret_slot);
	utf = rq_sjis2utf(sj && sj->text ? sj->text : "", 0);
	heap_unref(ret_slot);
	if (!utf)
		return strdup("");
	return utf;
}

static int wrap_describe(struct ain *ain, int fno)
{
	int dup = ain_dup_function(ain, fno);
	struct buffer out;

	buffer_init(&out, NULL, 0);
	emit1(&out, FUNC, fno);
	emit1(&out, SH_LOCALREF, 0);
	emit1(&out, CALLFUNC, dup);
	emit1(&out, CALLSYS, VM_XSYS_SKILL_DESCRIBE);
	emit0(&out, RETURN);
	emit1(&out, ENDFUNC, fno);
	commit_wrap(ain, fno, &out);
	rq_log("skill: wrapped スキル_説明文１ (dup=%d)", dup);
	return 1;
}

static void skill_describe(void)
{
	int base_slot = stack_pop().i;
	int skill_no = local_get(0).i;
	struct string *base_sj;
	char *base_utf = NULL;
	char *out_utf = NULL;
	char *out_sjis = NULL;
	struct string *out_s;
	lua_State *L = rq_lua();

	base_sj = heap_get_string(base_slot);
	base_utf = rq_sjis2utf(base_sj && base_sj->text ? base_sj->text : "", 0);
	if (!base_utf)
		base_utf = strdup("");

	out_utf = base_utf;
	base_utf = NULL;

	/* Each callback gets the text the one before left. */
	for (int i = 0; L && i < g_ndescribe; i++) {
		lua_rawgeti(L, LUA_REGISTRYINDEX, g_describe_refs[i]);
		lua_pushinteger(L, skill_no);
		lua_pushstring(L, out_utf);
		if (lua_pcall(L, 2, 1, 0) != LUA_OK) {
			rq_log("skill on_describe error: %s", lua_tostring(L, -1));
			lua_pop(L, 1);
		} else if (lua_isstring(L, -1)) {
			const char *ret = lua_tostring(L, -1);
			free(out_utf);
			out_utf = strdup(ret ? ret : "");
			lua_pop(L, 1);
		} else {
			lua_pop(L, 1);
		}
	}

	out_sjis = rq_utf2sjis(out_utf ? out_utf : "", 0);
	free(out_utf);
	heap_unref(base_slot);

	if (!out_sjis) {
		stack_push(vm_string_ref(string_ref(&EMPTY_STRING)));
		return;
	}
	out_s = make_string(out_sjis, strlen(out_sjis));
	free(out_sjis);
	if (!out_s) {
		stack_push(vm_string_ref(string_ref(&EMPTY_STRING)));
		return;
	}
	{
		int slot = heap_alloc_slot(VM_STRING);
		heap[slot].s = out_s;
		stack_push(slot);
	}
}

static int call_ints(int fno, const int *args, int n)
{
	int i;

	if (fno < 0)
		return 0;
	for (i = 0; i < n; i++)
		stack_push(args[i]);
	vm_call(fno, -1);
	if (ain->functions[fno].return_type.data == AIN_VOID)
		return 0;
	return stack_pop().i;
}

static void call_str(int fno, int id, const char *utf)
{
	char *sj;
	struct string *s;
	int slot, ret;

	if (fno < 0)
		return;
	sj = rq_utf2sjis(utf ? utf : "", 0);
	if (!sj)
		sj = strdup("");
	s = make_string(sj, strlen(sj));
	free(sj);
	if (!s) {
		stack_push(id);
		stack_push(vm_string_ref(string_ref(&EMPTY_STRING)));
	} else {
		slot = heap_alloc_slot(VM_STRING);
		heap[slot].s = s;
		stack_push(id);
		stack_push(slot);
	}
	vm_call(fno, -1);
	if (ain->functions[fno].return_type.data == AIN_VOID)
		return;
	ret = stack_pop().i;
	if (ain->functions[fno].return_type.data == AIN_STRING)
		heap_unref(ret);
}

static int field_int(lua_State *L, const char *key, int def)
{
	int v = def;
	lua_getfield(L, -1, key);
	if (lua_isnumber(L, -1))
		v = (int)lua_tointeger(L, -1);
	lua_pop(L, 1);
	return v;
}

static char *field_strdup(lua_State *L, const char *key)
{
	char *out;
	lua_getfield(L, -1, key);
	if (lua_isstring(L, -1)) {
		const char *s = lua_tostring(L, -1);
		out = strdup(s ? s : "");
	} else {
		out = strdup("");
	}
	lua_pop(L, 1);
	return out ? out : strdup("");
}

static struct page *spage(int id)
{
	struct page *arr;
	int slot;

	if (gi_skill == -2) {
		char *sj = rq_utf2sjis("Ｓ", 0);
		gi_skill = sj ? ain_get_global(ain, sj) : -1;
		free(sj);
	}
	if (!ain || gi_skill < 0 || gi_skill >= ain->nr_globals || !heap || !heap_size || !heap[0].page)
		return NULL;
	slot = global_get(gi_skill).i;
	if (!page_index_valid(slot))
		return NULL;
	arr = heap_get_page(slot);
	if (!arr || arr->type != ARRAY_PAGE || id <= 0 || id >= arr->nr_vars)
		return NULL;
	slot = arr->values[id].i;
	return page_index_valid(slot) ? heap_get_page(slot) : NULL;
}

static int smemb(struct page *p, const char *jp)
{
	struct ain_struct *s;
	char *sj;
	int i, m = -1;

	if (!p || p->type != STRUCT_PAGE || !ain || p->index < 0 || p->index >= ain->nr_structures)
		return -1;
	sj = rq_utf2sjis(jp, 0);
	if (!sj)
		return -1;
	s = &ain->structures[p->index];
	for (i = 0; i < s->nr_members && i < p->nr_vars; i++) {
		if (s->members[i].name && !strcmp(s->members[i].name, sj)) {
			m = i;
			break;
		}
	}
	free(sj);
	return m;
}

static const char *salias_jp(const char *alias)
{
	int i;
	for (i = 0; i < NSFIELDS; i++) {
		if (!strcmp(k_sfields[i].alias, alias))
			return k_sfields[i].jp;
	}
	return NULL;
}

/* Number, or text id hashed into the mod range. Errors on a collision. */
static int skill_id_at(lua_State *L, int idx, int define)
{
	if (lua_type(L, idx) == LUA_TNUMBER) {
		int id = (int)lua_tointeger(L, idx);
		/* The game's Ｓ has 1001 entries, and a number past it is a fatal VM error. */
		if (id < 0 || id > 1000)
			return luaL_error(L, "no skill number %d", id);
		return id;
	}
	if (lua_type(L, idx) == LUA_TSTRING) {
		const char *s = lua_tostring(L, idx);
		uint32_t h = 2166136261u;
		const char *c;
		int slot;

		if (strlen(s) >= sizeof g_text_id[0])
			return luaL_error(L, "skill id is too long");
		for (c = s; *c; c++) {
			h ^= (uint8_t)*c;
			h *= 16777619u;
		}
		slot = (int)(h % SKILL_TEXT_SPAN);
		if (g_text_id[slot][0] && strcmp(g_text_id[slot], s)) {
			if (define)
				return luaL_error(L, "skill id '%s' collides with '%s' (same number %d); pick another id",
						  s, g_text_id[slot], SKILL_TEXT_BASE + slot);
		} else if (define && !g_text_id[slot][0]) {
			snprintf(g_text_id[slot], sizeof g_text_id[slot], "%s", s);
		}
		return SKILL_TEXT_BASE + slot;
	}
	return luaL_error(L, "skill id must be a number or a text id");
}

/* Write only the fields that are present (table on the stack top). */
static void apply_patch(lua_State *L, int id)
{
	struct page *p = spage(id);
	int t = lua_gettop(L);

	if (!p) {
		rq_log("skill.patch: no skill %d", id);
		return;
	}
	lua_pushnil(L);
	while (lua_next(L, t)) {
		if (lua_type(L, -2) == LUA_TSTRING) {
			const char *k = lua_tostring(L, -2);
			const char *jp = salias_jp(k);
			if (jp) {
				int m = smemb(p, jp);
				if (m >= 0 && (lua_isnumber(L, -1) || lua_isboolean(L, -1)))
					page_set_var(p, m, lua_isboolean(L, -1) ? lua_toboolean(L, -1) : (int)lua_tointeger(L, -1));
			} else if (lua_isstring(L, -1)) {
				const char *v = lua_tostring(L, -1);
				if (!strcmp(k, "name"))
					call_str(g_fno_name, id, v);
				else if (!strcmp(k, "flavor"))
					call_str(g_f_flavor, id, v);
				else if (!strcmp(k, "desc"))
					call_str(g_fno_desc1, id, v);
				else if (!strcmp(k, "ef"))
					call_str(g_f_ef, id, v);
				else
					rq_log("skill.patch: unknown field '%s'", k);
			} else {
				rq_log("skill.patch: unknown field '%s'", k);
			}
		}
		lua_pop(L, 1);
	}
	rq_log("skill.patch: id %d", id);
}

/* Fill one S[id] the way the game's register for its kind does. Table is on the stack. */
static void apply_define(lua_State *L)
{
	int id, args[2], i;
	const struct skill_kind *k;

	lua_getfield(L, -1, "kind");
	k = kind_of(lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : NULL);
	lua_pop(L, 1);
	if (!k) {
		rq_log("skill.define: no such kind");
		return;
	}
	id = field_int(L, "__id", 0);
	if (id < 1 || id > 1000) {
		rq_log("skill.define: id %d out of range", id);
		return;
	}

	args[0] = id;
	call_ints(g_f_init, args, 1);
	{
		char *name = field_strdup(L, "name");
		char *flavor = field_strdup(L, "flavor");
		char *desc = field_strdup(L, "desc");
		char *ef = field_strdup(L, "ef");
		call_str(g_fno_name, id, name);
		call_str(g_f_flavor, id, flavor);
		call_str(g_fno_desc1, id, desc);
		free(name);
		free(flavor);
		free(desc);
		/* ef applied after the int fields; keep the pointer alive */
		args[0] = id;
		args[1] = k->type;
		call_ints(g_f_type, args, 2);
		args[1] = k->action;
		call_ints(g_f_act, args, 2);
		args[1] = k->panel;
		call_ints(g_f_panel, args, 2);
		args[1] = field_int(L, "target", k->target);
		call_ints(g_fno_target, args, 2);
		args[1] = field_int(L, "bairitsu", k->bairitsu);
		call_ints(g_fno_bairitsu, args, 2);
		args[1] = field_int(L, "flat", 0);
		call_ints(g_f_flat, args, 2);
		args[1] = field_int(L, "kinou", 0);
		call_ints(g_fno_kinou, args, 2);
		args[1] = field_int(L, "kouka", 0);
		call_ints(g_fno_kouka, args, 2);
		args[1] = field_int(L, "kouka2", 0);
		call_ints(g_f_kouka2, args, 2);
		args[1] = field_int(L, "kouka3", 0);
		call_ints(g_f_kouka3, args, 2);
		args[1] = field_int(L, "kouka4", 0);
		call_ints(g_f_kouka4, args, 2);
		args[1] = field_int(L, "cap", 0);
		call_ints(g_f_cap, args, 2);
		args[1] = field_int(L, "basic", k->basic);
		call_ints(g_f_basic, args, 2);
		args[1] = field_int(L, "weapon", 0);
		call_ints(g_f_weapon, args, 2);
		call_str(g_f_ef, id, ef);
		free(ef);
	}
	{
		struct page *p = spage(id);
		for (i = 0; p && i < (int)(sizeof k_def_page_fields / sizeof k_def_page_fields[0]); i++) {
			int m;
			lua_getfield(L, -1, k_def_page_fields[i]);
			m = lua_isnil(L, -1) ? -1 : smemb(p, salias_jp(k_def_page_fields[i]));
			if (m >= 0 && (lua_isnumber(L, -1) || lua_isboolean(L, -1)))
				page_set_var(p, m, lua_isboolean(L, -1) ? lua_toboolean(L, -1) : (int)lua_tointeger(L, -1));
			lua_pop(L, 1);
		}
	}
	rq_log("skill.define: id %d %s", id, k->name);
}

static void skill_boot(void)
{
	lua_State *L = rq_lua();
	int i;

	if (!L)
		return;
	for (i = 0; i < g_def_n; i++) {
		lua_rawgeti(L, LUA_REGISTRYINDEX, g_def_refs[i]);
		if (lua_istable(L, -1)) {
			if (g_def_patch_id[i])
				apply_patch(L, g_def_patch_id[i]);
			else
				apply_define(L);
		}
		lua_pop(L, 1);
	}
	g_boot_done = 1;
	rq_log("skill: applied %d define(s) after boot register", g_def_n);
}

int rq_skill_syscall(int code)
{
	switch ((enum vm_extra_syscall)code) {
	case VM_XSYS_SKILL_DESCRIBE:
		skill_describe();
		return 1;
	case VM_XSYS_SKILL_BOOT:
		skill_boot();
		return 1;
	case VM_XSYS_SKILL_SORT:
		skill_sort_args();
		return 1;
	default:
		return 0;
	}
}

static int wrap_boot(struct ain *ain, int fno)
{
	int dup = ain_dup_function(ain, fno);
	struct buffer out;

	buffer_init(&out, NULL, 0);
	emit1(&out, FUNC, fno);
	emit1(&out, CALLFUNC, dup);
	emit1(&out, CALLSYS, VM_XSYS_SKILL_BOOT);
	emit0(&out, RETURN);
	emit1(&out, ENDFUNC, fno);
	commit_wrap(ain, fno, &out);
	rq_log("skill: wrapped Ｓ起動時登録 tail (define flush)");
	return 1;
}

static int sort_key(int id)
{
	int i;
	for (i = 0; i < g_sort_n; i++) {
		if (g_sort_id[i] == id)
			return g_sort_as[i];
	}
	return id;
}

/* compSkill compares panel color, then skill id. Map stand-in ids so a
 * rewritten attack keeps Melee's place in the known and potential lists. */
static void skill_sort_args(void)
{
	int b = stack_pop().i;
	int a = stack_pop().i;
	stack_push(sort_key(a));
	stack_push(sort_key(b));
}

static int wrap_sort(struct ain *ain, int fno)
{
	int dup = ain_dup_function(ain, fno);
	struct buffer out;

	buffer_init(&out, NULL, 0);
	emit1(&out, FUNC, fno);
	emit1(&out, SH_LOCALREF, 0);
	emit1(&out, SH_LOCALREF, 1);
	emit1(&out, CALLSYS, VM_XSYS_SKILL_SORT);
	emit1(&out, CALLFUNC, dup);
	emit0(&out, RETURN);
	emit1(&out, ENDFUNC, fno);
	commit_wrap(ain, fno, &out);
	rq_log("skill: wrapped compSkill (sort_as)");
	return 1;
}

int rq_skill_install(struct ain *ain)
{
	int f_desc, f_boot;

	if (!ain)
		return 0;
	if (g_on && g_boot)
		return 1;

	if (!g_on) {
	f_desc = find_fn(ain, "スキル_説明文１");
	g_fno_name = find_fn(ain, "Ｓ名前");
	g_fno_kinou = find_fn(ain, "Ｓ機能");
	g_fno_bairitsu = find_fn(ain, "Ｓ倍率");
	g_fno_target = find_fn(ain, "Ｓ対象");
	g_fno_desc1 = find_fn(ain, "Ｓ説明文１");
	g_fno_koudou = find_fn(ain, "Ｓ行動種類");
	g_fno_kouka = find_fn(ain, "Ｓ効果");

	if (f_desc < 0) {
		rq_log("skill: スキル_説明文１ not found");
		return 0;
	}
	if (!wrap_describe(ain, f_desc))
		return 0;

	g_on = 1;
	rq_log("skill: describe wrap on; getters name=%d kinou=%d bairitsu=%d target=%d desc1=%d koudou=%d kouka=%d",
	       g_fno_name, g_fno_kinou, g_fno_bairitsu, g_fno_target, g_fno_desc1,
	       g_fno_koudou, g_fno_kouka);
	}

	if (!g_boot) {
		f_boot = find_fn(ain, "Ｓ起動時登録");
		g_f_init = find_fn(ain, "Ｓ初期化");
		g_f_flavor = find_fn(ain, "Ｓ表示文");
		g_f_type = find_fn(ain, "Ｓタイプ");
		g_f_act = find_fn(ain, "Ｓ行動種類");
		g_f_panel = find_fn(ain, "Ｓパネル色");
		g_f_flat = find_fn(ain, "Ｓ付与ダメージ");
		g_f_cap = find_fn(ain, "Ｓダメージ上限");
		g_f_basic = find_fn(ain, "Ｓ基本技");
		g_f_weapon = find_fn(ain, "Ｓ発動条件／武器");
		g_f_ef = find_fn(ain, "ＳＥＦ");
		g_f_kouka2 = find_fn(ain, "Ｓ効果２");
		g_f_kouka3 = find_fn(ain, "Ｓ効果３");
		g_f_kouka4 = find_fn(ain, "Ｓ効果４");
		if (f_boot < 0 || g_f_init < 0 || g_f_flavor < 0 || g_f_type < 0
		    || g_f_act < 0 || g_f_panel < 0 || g_f_flat < 0 || g_f_cap < 0
		    || g_f_basic < 0 || g_f_weapon < 0 || g_f_ef < 0
		    || g_fno_name < 0 || g_fno_desc1 < 0 || g_fno_target < 0
		    || g_fno_bairitsu < 0 || g_fno_kinou < 0 || g_fno_kouka < 0
		    || g_f_kouka2 < 0 || g_f_kouka3 < 0 || g_f_kouka4 < 0) {
			rq_log("skill: boot/define getters missing (boot=%d init=%d)",
			       f_boot, g_f_init);
			return 0;
		}
		if (!wrap_boot(ain, f_boot))
			return 0;
		g_boot = 1;
	}
	if (!g_sort_on) {
		int f_cmp = find_fn(ain, "compSkill");
		if (f_cmp < 0) {
			rq_log("skill: compSkill not found");
		} else if (wrap_sort(ain, f_cmp)) {
			g_sort_on = 1;
		}
	}
	return 1;
}

/* "'mymod:slash'" or "number 650", for the collision error. */
static const char *owner_name(lua_State *L, const char *text, int id)
{
	return text[0] ? lua_pushfstring(L, "'%s'", text) : lua_pushfstring(L, "number %d", id);
}

int rq_lua_skill_define(lua_State *L)
{
	int id, at;
	const char *text = "", *mod;
	struct skill_owner *o;

	luaL_checktype(L, 1, LUA_TTABLE);
	lua_getfield(L, 1, "kind");
	if (!kind_of(lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : NULL))
		return luaL_error(L, "skill.define: kind must be physical, magic, special, support, ability or "
		                  "knowledge");
	lua_pop(L, 1);
	lua_getfield(L, 1, "id");
	if (lua_isnil(L, -1))
		return luaL_error(L, "skill.define needs id");
	id = skill_id_at(L, lua_gettop(L), 0);
	if (lua_type(L, -1) == LUA_TSTRING)
		text = lua_tostring(L, -1);
	if (id < 1)
		return luaL_error(L, "skill.define: no skill number 0");
	mod = rq_lua_caller_mod(L);
	if (!mod || !mod[0])
		mod = "_";
	o = &g_owner[id];
	if (o->def && !o->stand_in && (strcmp(o->mod, mod) || strcmp(o->text, text))) {
		const char *a = owner_name(L, text, id), *b = owner_name(L, o->text, id);
		return luaL_error(L, "skill.define: %s (mod %s) and %s (mod %s) take skill number %d; give one "
		                  "another number", a, mod, b, o->mod, id);
	}
	if (o->def) {
		at = o->def - 1;
		luaL_unref(L, LUA_REGISTRYINDEX, g_def_refs[at]);
	} else {
		if (g_def_n >= SKILL_DEF_MAX)
			return luaL_error(L, "rq.skill: more than %d defines and patches", SKILL_DEF_MAX);
		at = g_def_n++;
		g_def_patch_id[at] = 0;
		o->def = at + 1;
	}
	if (!o->mod[0]) {
		snprintf(o->mod, sizeof o->mod, "%s", mod);
		snprintf(o->text, sizeof o->text, "%s", text);
		o->stand_in = 0;
		if (text[0])
			snprintf(g_text_id[id - SKILL_TEXT_BASE], sizeof g_text_id[0], "%s", text);
	}
	lua_pop(L, 1);
	lua_pushinteger(L, id);
	lua_setfield(L, 1, "__id");
	lua_pushvalue(L, 1);
	g_def_refs[at] = luaL_ref(L, LUA_REGISTRYINDEX);
	if (g_boot_done) {
		lua_rawgeti(L, LUA_REGISTRYINDEX, g_def_refs[at]);
		apply_define(L);
		lua_pop(L, 1);
	}
	if (g_mods_loaded) {
		rq_private_push(L);
		lua_getfield(L, -1, "skill_defined");
		lua_pushinteger(L, id);
		lua_pushstring(L, o->mod);
		lua_getfield(L, 1, "kind");
		lua_getfield(L, 1, "name");
		if (lua_pcall(L, 4, 0, 0) != LUA_OK) {
			rq_log("skills: %s", lua_tostring(L, -1));
			lua_pop(L, 1);
		}
		lua_pop(L, 1);
	}
	lua_pushinteger(L, id);
	return 1;
}

/* priv.skills_defined() (2.92.0), once after the mods loaded: number -> { mod, kind, name } of each
 * skill they defined; from then on a define is told to priv.skill_defined. */
int rq_lua_skills_defined(lua_State *L)
{
	int id;

	g_mods_loaded = 1;
	lua_newtable(L);
	for (id = 1; id <= SKILL_NO_MAX; id++) {
		if (!g_owner[id].def || g_owner[id].stand_in)
			continue;
		lua_createtable(L, 0, 3);
		lua_pushstring(L, g_owner[id].mod);
		lua_setfield(L, -2, "mod");
		lua_rawgeti(L, LUA_REGISTRYINDEX, g_def_refs[g_owner[id].def - 1]);
		lua_getfield(L, -1, "kind");
		lua_setfield(L, -3, "kind");
		lua_getfield(L, -1, "name");
		lua_setfield(L, -3, "name");
		lua_pop(L, 1);
		lua_rawseti(L, -2, id);
	}
	return 1;
}

/* priv.skill_stand_in(def) (2.92.0): the loader's own skill at the number of one whose mod is
 * missing (lua/missing_skills.lua). It belongs to no mod, so the number stays free for a define. */
int rq_lua_skill_stand_in(lua_State *L)
{
	struct skill_owner *o;
	int id;

	luaL_checktype(L, 1, LUA_TTABLE);
	lua_getfield(L, 1, "id");
	id = (int)luaL_checkinteger(L, -1);
	lua_pop(L, 1);
	if (id < 1 || id > SKILL_NO_MAX)
		return luaL_error(L, "skill_stand_in: no skill number %d", id);
	o = &g_owner[id];
	if (o->def || g_def_n >= SKILL_DEF_MAX) {
		lua_pushboolean(L, 0);
		return 1;
	}
	lua_pushinteger(L, id);
	lua_setfield(L, 1, "__id");
	lua_pushvalue(L, 1);
	g_def_patch_id[g_def_n] = 0;
	g_def_refs[g_def_n++] = luaL_ref(L, LUA_REGISTRYINDEX);
	o->def = g_def_n;
	o->stand_in = 1;
	lua_pushboolean(L, 1);
	return 1;
}

/* rq.skill.patch(id, fields): change a skill that already exists, field by field. */
int rq_lua_skill_patch(lua_State *L)
{
	int id = skill_id_at(L, 1, 0);

	luaL_checktype(L, 2, LUA_TTABLE);
	if (g_def_n >= SKILL_DEF_MAX)
		return luaL_error(L, "rq.skill: more than %d defines and patches", SKILL_DEF_MAX);
	lua_pushvalue(L, 2);
	g_def_patch_id[g_def_n] = id;
	g_def_refs[g_def_n++] = luaL_ref(L, LUA_REGISTRYINDEX);
	if (g_boot_done) {
		lua_rawgeti(L, LUA_REGISTRYINDEX, g_def_refs[g_def_n - 1]);
		apply_patch(L, id);
		lua_pop(L, 1);
	}
	return 0;
}

int rq_lua_skill_sort_as(lua_State *L)
{
	int id = skill_id_at(L, 1, 0);
	int as_id = skill_id_at(L, 2, 0);
	int i;

	if (!g_sort_on) {
		lua_pushboolean(L, 0);
		return 1;
	}
	for (i = 0; i < g_sort_n; i++) {
		if (g_sort_id[i] != id)
			continue;
		if (as_id <= 0 || as_id == id) {
			g_sort_id[i] = g_sort_id[g_sort_n - 1];
			g_sort_as[i] = g_sort_as[g_sort_n - 1];
			g_sort_n--;
		} else {
			g_sort_as[i] = as_id;
		}
		lua_pushboolean(L, 1);
		return 1;
	}
	if (as_id <= 0 || as_id == id) {
		lua_pushboolean(L, 1);
		return 1;
	}
	if (g_sort_n >= SKILL_SORT_MAX)
		return luaL_error(L, "too many skill.sort_as");
	g_sort_id[g_sort_n] = id;
	g_sort_as[g_sort_n] = as_id;
	g_sort_n++;
	lua_pushboolean(L, 1);
	return 1;
}

int rq_lua_skill_on_describe(lua_State *L)
{
	luaL_checktype(L, 1, LUA_TFUNCTION);
	if (g_ndescribe >= RQ_CB_MAX)
		return luaL_error(L, "too many on_describe callbacks registered");
	lua_pushvalue(L, 1);
	g_describe_refs[g_ndescribe++] = luaL_ref(L, LUA_REGISTRYINDEX);
	return 0;
}

int rq_lua_skill_get(lua_State *L)
{
	int id = skill_id_at(L, 1, 0);
	char *name, *desc1;

	lua_newtable(L);
	lua_pushinteger(L, id);
	lua_setfield(L, -2, "id");

	name = call_get_utf(g_fno_name, id);
	lua_pushstring(L, name);
	lua_setfield(L, -2, "name");
	free(name);

	lua_pushinteger(L, call_ii(g_fno_kinou, id, -1));
	lua_setfield(L, -2, "kinou");

	lua_pushinteger(L, call_ii(g_fno_bairitsu, id, -1));
	lua_setfield(L, -2, "bairitsu");

	lua_pushinteger(L, call_ii(g_fno_target, id, -1));
	lua_setfield(L, -2, "target");

	/* 行動種類: 1 physical, 2 magic, 3 special, 4 support, 0 ability */
	lua_pushinteger(L, call_ii(g_fno_koudou, id, -1));
	lua_setfield(L, -2, "koudou");

	lua_pushinteger(L, call_ii(g_fno_kouka, id, -1));
	lua_setfield(L, -2, "kouka");

	desc1 = call_get_utf(g_fno_desc1, id);
	lua_pushstring(L, desc1);
	lua_setfield(L, -2, "desc1");
	free(desc1);

	/* The mod a stand-in's skill is from (2.92.0). */
	if (g_owner[id].stand_in) {
		lua_rawgeti(L, LUA_REGISTRYINDEX, g_def_refs[g_owner[id].def - 1]);
		lua_getfield(L, -1, "mod");
		lua_setfield(L, -3, "missing");
		lua_pop(L, 1);
	}

	/* Every int field under its patch name (type, action, element, kouka2, ...). */
	{
		struct page *p = spage(id);
		int i;
		if (p) {
			for (i = 0; i < NSFIELDS; i++) {
				int m = smemb(p, k_sfields[i].jp);
				if (m >= 0) {
					lua_pushinteger(L, p->values[m].i);
					lua_setfield(L, -2, k_sfields[i].alias);
				}
			}
		}
	}

	return 1;
}

#endif /* RQ_MODLOADER */
